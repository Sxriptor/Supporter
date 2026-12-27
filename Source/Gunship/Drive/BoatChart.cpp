#include "Drive/BoatChart.h"

#include "Algo/Reverse.h"
#include "Shared/GunshipBases.h"

namespace BoatChartLocal
{
	/** Shorter than this is a pond. */
	static constexpr int32 FewestSteps = 50, FewestCells = 90;
	/** Missions stay this close to a bank: the open sea has nothing to look at. In squares. */
	static constexpr int32 Offshore = 26;
	/** Not further than this from the start, in squares of the way. */
	static constexpr int32 Longest = 170;

	template <typename FDo>
	static void Around(int32 Index, int32 Num, FDo Do)
	{
		const int32 Row = Index / Num, Column = Index % Num;
		if (Row > 0) Do(Index - Num);
		if (Row < Num - 1) Do(Index + Num);
		if (Column > 0) Do(Index - 1);
		if (Column < Num - 1) Do(Index + 1);
	}
}

bool FBoatChart::CanGo(const APlaceBase& Place, const FVector& At, double& Z)
{
	if (!Place.WaterUnder(At, Z))
	{
		return false;
	}
	for (int32 Side = 0; Side < 8; ++Side)
	{
		const double Angle = Side * UE_DOUBLE_PI / 4.0;
		double Level;
		// Rivers lie on the terrain and may run downhill
		if (!Place.WaterUnder(At + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * 170.0, Level) || FMath::Abs(Level - Z) > 90.0)
		{
			return false;
		}
	}
	return true;
}

bool FBoatChart::Build(const APlaceBase& Place)
{
	Half = Place.GetExtent();
	Num = FMath::FloorToInt32(Half * 2.0 / Cell);
	Half = Num * Cell * .5;
	const int32 All = Num * Num;
	Wet.Init(false, All);
	Height.Init(0.f, All);
	Room.Init(0, All);
	Main.Reset();
	InMain.Init(false, All);
	for (int32 Index = 0; Index < All; ++Index)
	{
		double Z;
		if (CanGo(Place, MiddleOf(Index), Z))
		{
			Wet[Index] = true;
			Height[Index] = static_cast<float>(Z);
		}
	}

	// How far from the banks: ring by ring. The rim of the map is no bank
	TArray<int32> Ring, Next;
	for (int32 Index = 0; Index < All; ++Index)
	{
		if (!Wet[Index])
		{
			Ring.Add(Index);
		}
	}
	TBitArray<> Reached;
	Reached.Init(false, All);
	for (int32 Far = 1; !Ring.IsEmpty(); ++Far)
	{
		Next.Reset();
		for (const int32 Index : Ring)
		{
			BoatChartLocal::Around(Index, Num, [&](int32 Other)
			{
				if (Wet[Other] && !Reached[Other])
				{
					Reached[Other] = true;
					Room[Other] = static_cast<uint8>(FMath::Min(Far, 255));
					Next.Add(Other);
				}
			});
		}
		Swap(Ring, Next);
	}

	TBitArray<> Seen;
	Seen.Init(false, All);
	TArray<int32> Found;
	for (int32 Index = 0; Index < All; ++Index)
	{
		if (!Wet[Index] || Seen[Index])
		{
			continue;
		}
		Found.Reset();
		Found.Add(Index);
		Seen[Index] = true;
		for (int32 At = 0; At < Found.Num(); ++At)
		{
			const int32 Here = Found[At];
			BoatChartLocal::Around(Here, Num, [&](int32 Other)
			{
				if (!Seen[Other] && Joins(Here, Other))
				{
					Seen[Other] = true;
					Found.Add(Other);
				}
			});
		}
		if (Found.Num() > Main.Num())
		{
			Swap(Main, Found);
		}
	}
	for (const int32 Index : Main)
	{
		InMain[Index] = true;
	}
	return Main.Num() >= BoatChartLocal::FewestCells;
}

int32 FBoatChart::IndexAt(const FVector& Where) const
{
	const int32 Row = FMath::FloorToInt32((Where.X + Half) / Cell), Column = FMath::FloorToInt32((Where.Y + Half) / Cell);
	return Row >= 0 && Column >= 0 && Row < Num && Column < Num ? Row * Num + Column : INDEX_NONE;
}

int32 FBoatChart::Nearest(const FVector& Where) const
{
	const int32 Row = FMath::FloorToInt32((Where.X + Half) / Cell), Column = FMath::FloorToInt32((Where.Y + Half) / Cell);
	int32 Best = INDEX_NONE;
	double Gap = UE_BIG_NUMBER;
	constexpr int32 Reach = 4;
	for (int32 R = FMath::Max(0, Row - Reach); R <= FMath::Min(Num - 1, Row + Reach); ++R)
	{
		for (int32 C = FMath::Max(0, Column - Reach); C <= FMath::Min(Num - 1, Column + Reach); ++C)
		{
			const int32 Index = R * Num + C;
			const double Way = FVector::DistSquared2D(MiddleOf(Index), Where);
			if (InMain[Index] && Way < Gap)
			{
				Gap = Way;
				Best = Index;
			}
		}
	}
	return Best;
}

void FBoatChart::Spread(int32 Start, TArray<int32>& Steps, TArray<int32>& Order, const TBitArray<>* Allowed) const
{
	Steps.Init(INDEX_NONE, Num * Num);
	Order.Reset();
	Order.Add(Start);
	Steps[Start] = 0;
	for (int32 At = 0; At < Order.Num(); ++At)
	{
		const int32 Here = Order[At];
		BoatChartLocal::Around(Here, Num, [&](int32 Other)
		{
			if (Steps[Other] == INDEX_NONE && Joins(Here, Other) && (!Allowed || (*Allowed)[Other]))
			{
				Steps[Other] = Steps[Here] + 1;
				Order.Add(Other);
			}
		});
	}
}

bool FBoatChart::Plan(int32 Count, FRandomStream& Random, FVector& OutStart, TArray<FVector>& Out) const
{
	using namespace BoatChartLocal;
	Out.Reset();
	// Near the middle of the town, where there is most to see, with a little room if the river has any
	TBitArray<> Coast;
	Coast.Init(false, Num * Num);
	for (const int32 Index : Main)
	{
		Coast[Index] = Room[Index] > 0 && Room[Index] <= Offshore;
	}
	TArray<int32> Steps, Order, BestOrder, BestSteps;
	int32 Start = INDEX_NONE;
	double Best = UE_BIG_NUMBER;
	for (const int32 Index : Main)
	{
		const double Score = MiddleOf(Index).Size2D() - FMath::Min<int32>(Room[Index], 3) * 4000.0;
		if (Coast[Index] && Score < Best)
		{
			Best = Score;
			Start = Index;
		}
	}
	if (Start == INDEX_NONE)
	{
		return false;
	}
	Spread(Start, Steps, Order, &Coast);
	const int32 Farthest = FMath::Min(Steps[Order.Last()], Longest);
	if (Farthest < FewestSteps)
	{
		return false;
	}
	OutStart = MiddleOf(Start);
	// Each as far as possible from the start and from the ones before, seen along the water
	TArray<int32> Gap = Steps;
	for (int32 Number = 0; Number < Count; ++Number)
	{
		int32 Pick = INDEX_NONE;
		double Score = -1.0;
		for (int32 Try = 0; Try < 500; ++Try)
		{
			const int32 Index = Order[Random.RandHelper(Order.Num())];
			if (Steps[Index] > Farthest || Gap[Index] < 12)
			{
				continue;
			}
			const double Worth = Gap[Index] * (.6 + .4 * FMath::Min<int32>(Room[Index], 3) / 3.0);
			if (Worth > Score)
			{
				Score = Worth;
				Pick = Index;
			}
		}
		if (Pick == INDEX_NONE)
		{
			break;
		}
		Out.Add(MiddleOf(Pick));
		TArray<int32> From, Unused;
		Spread(Pick, From, Unused, &Coast);
		for (int32 Index = 0; Index < Gap.Num(); ++Index)
		{
			Gap[Index] = FMath::Min(Gap[Index], From[Index]);
		}
	}
	return Out.Num() == Count;
}

bool FBoatChart::IsClear(int32 A, int32 B) const
{
	const FVector From = MiddleOf(A), To = MiddleOf(B);
	const int32 Count = FMath::CeilToInt32(FVector::Dist2D(From, To) / (Cell * .5));
	for (int32 Step = 1; Step < Count; ++Step)
	{
		const int32 Index = IndexAt(FMath::Lerp(From, To, static_cast<double>(Step) / Count));
		// Not along the bank either, if the ends have more room than that
		if (Index == INDEX_NONE || !InMain[Index] || Room[Index] < FMath::Min3<int32>(Room[A], Room[B], 3))
		{
			return false;
		}
	}
	return true;
}

bool FBoatChart::FindWay(const FVector& From, const FVector& To, TArray<FVector>& Out) const
{
	Out.Reset();
	const int32 A = Nearest(From), B = Nearest(To);
	if (A == INDEX_NONE || B == INDEX_NONE)
	{
		return false;
	}
	TArray<int32> Steps, Order, Way;
	Spread(B, Steps, Order);
	if (Steps[A] == INDEX_NONE)
	{
		return false;
	}
	for (int32 Here = A; Here != B;)
	{
		Way.Add(Here);
		int32 Next = INDEX_NONE;
		BoatChartLocal::Around(Here, Num, [&](int32 Other)
		{
			if (Steps[Other] == Steps[Here] - 1 && Joins(Here, Other) && (Next == INDEX_NONE || Room[Other] > Room[Next]))
			{
				Next = Other;
			}
		});
		if (Next == INDEX_NONE)
		{
			return false;
		}
		Here = Next;
	}
	Way.Add(B);
	Out.Add(FVector(From.X, From.Y, MiddleOf(A).Z));
	for (int32 At = 0; At + 1 < Way.Num();)
	{
		int32 Next = At + 1;
		for (int32 Try = FMath::Min(At + 40, Way.Num() - 1); Try > Next; Try -= 2)
		{
			if (IsClear(Way[At], Way[Try]))
			{
				Next = Try;
				break;
			}
		}
		At = Next;
		Out.Add(MiddleOf(Way[At]));
	}
	return true;
}

bool FBoatChart::FindSpot(const FVector& Near, double Least, double Most, FRandomStream& Random, FVector& Out) const
{
	for (int32 Try = 0; Try < 300; ++Try)
	{
		const int32 Index = Main[Random.RandHelper(Main.Num())];
		const double Gap = FVector::Dist2D(MiddleOf(Index), Near);
		if (Gap >= Least && Gap <= Most && Room[Index] != 1)
		{
			Out = MiddleOf(Index);
			return true;
		}
	}
	return false;
}

void FBoatChart::GetRuns(const FVector& Near, double Reach, TArray<FVector>& Out) const
{
	Out.Reset();
	const int32 Row0 = FMath::Clamp(FMath::FloorToInt32((Near.X - Reach + Half) / Cell), 0, Num), Row1 = FMath::Clamp(FMath::CeilToInt32((Near.X + Reach + Half) / Cell), 0, Num);
	const int32 Column0 = FMath::Clamp(FMath::FloorToInt32((Near.Y - Reach + Half) / Cell), 0, Num), Column1 = FMath::Clamp(FMath::CeilToInt32((Near.Y + Reach + Half) / Cell), 0, Num);
	for (int32 Row = Row0; Row < Row1; ++Row)
	{
		int32 Begin = INDEX_NONE;
		for (int32 Column = Column0; Column <= Column1; ++Column)
		{
			const bool bIn = Column < Column1 && InMain[Row * Num + Column];
			if (bIn && Begin == INDEX_NONE)
			{
				Begin = Column;
			}
			else if (!bIn && Begin != INDEX_NONE)
			{
				Out.Add(FVector((Row + .5) * Cell - Half, Begin * Cell - Half, Column * Cell - Half));
				Begin = INDEX_NONE;
			}
		}
	}
}
