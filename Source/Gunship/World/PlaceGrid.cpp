#include "World/PlaceGrid.h"

#include "Algo/Reverse.h"
#include "World/PlaceData.h"

int32 FPlaceGrid::IndexAt(const FVector2D& Where) const
{
	const int32 Row = FMath::FloorToInt32((Where.X + Half) / Cell), Column = FMath::FloorToInt32((Where.Y + Half) / Cell);
	return Row >= 0 && Column >= 0 && Row < Num && Column < Num ? Row * Num + Column : INDEX_NONE;
}

bool FPlaceGrid::WaterSurface(const FPlaceData& Data, const FVector2D& P, double& Z, bool bUnderBridges) const
{
	const int32 CellIndex = IndexAt(P);
	if (CellIndex == INDEX_NONE || (Flags[CellIndex] & (bUnderBridges ? InHouse : Road | Footpath | InHouse))) return false;
	const double Bed = Data.GroundZ(P.X, P.Y);
	if (Data.bSea && Bed < Data.Sea)
	{
		Z = Data.Sea;
		return true;
	}
	// Match the triangles draped by PlaceModels, including partially wet shoreline cells.
	for (auto It = WaterTriangles.CreateConstKeyIterator((CellIndex / Num / 8) * Num + (CellIndex % Num) / 8); It; ++It)
	{
		const FVector2D* T = &Data.Water[It.Value()];
		if (FVector2D::CrossProduct(T[1]-T[0], P-T[0]) >= 0.0 &&
			FVector2D::CrossProduct(T[2]-T[1], P-T[1]) >= 0.0 &&
			FVector2D::CrossProduct(T[0]-T[2], P-T[2]) >= 0.0)
		{
			Z = Bed + 5.0;
			return true;
		}
	}
	return false;
}

void FPlaceGrid::Raster(const FPlaceData& Data, int32 House)
{
	const FPlaceHouse& It = Data.Houses[House];
	// Room for shoulders. Walls are thinner than a square, they need more to have no gaps
	const double Margin = It.Kind == EPlaceHouse::Wall ? 230.0 : 120.0;
	const double Reach = It.Reach + Margin;
	const int32 Row0 = FMath::Clamp(FMath::FloorToInt32((It.Middle.X - Reach + Half) / Cell), 0, Num - 1), Row1 = FMath::Clamp(FMath::FloorToInt32((It.Middle.X + Reach + Half) / Cell), 0, Num - 1);
	const int32 Column0 = FMath::Clamp(FMath::FloorToInt32((It.Middle.Y - Reach + Half) / Cell), 0, Num - 1), Column1 = FMath::Clamp(FMath::FloorToInt32((It.Middle.Y + Reach + Half) / Cell), 0, Num - 1);
	const auto Take = [&](int32 Index, bool bInside)
	{
		if ((Flags[Index] & (Road | Footpath)) && !bInside)
		{
			// Streets stay open, however narrow
			return;
		}
		Flags[Index] = (Flags[Index] | Blocked | (bInside ? InHouse : 0)) & ~Rubble;
		HouseOf[Index] = House;
	};
	for (int32 Row = Row0; Row <= Row1; ++Row)
	{
		for (int32 Column = Column0; Column <= Column1; ++Column)
		{
			const int32 Index = Row * Num + Column;
			const FVector2D Point = MiddleOf(Index);
			const bool bInside = It.Contains(Point);
			if (bInside || It.DistanceSquaredToEdge(Point) < Margin * Margin)
			{
				Take(Index, bInside);
			}
		}
	}
	// Something small may stand between the middles
	const int32 Own = IndexAt(It.Middle);
	if (Own != INDEX_NONE && It.Contains(It.Middle))
	{
		Take(Own, false);
	}
}

void FPlaceGrid::Build(const FPlaceData& Data)
{
	Town = Data.Extent;
	Half = FMath::Min(Data.Extent + 20000.0, Data.Near.Half);
	Num = FMath::FloorToInt32(Half * 2.0 / Cell);
	Half = Num * Cell * 0.5;
	WaterTriangles.Reset();
	Flags.Init(0, Num * Num);
	HouseOf.Init(INDEX_NONE, Num * Num);
	Cost.SetNumZeroed(Num * Num);
	Parent.Init(INDEX_NONE, Num * Num);
	Stamp.SetNumZeroed(Num * Num);
	Done.SetNumZeroed(Num * Num);

	for (int32 Index = 0; Index < Flags.Num(); ++Index)
	{
		const FVector2D Point = MiddleOf(Index);
		const double Z = Data.GroundZ(Point.X, Point.Y);
		if (Data.bSea && Z < Data.Sea + 15.0)
		{
			Flags[Index] |= Water;
			continue;
		}
		const double SlopeX = Data.GroundZ(Point.X + 200.0, Point.Y) - Data.GroundZ(Point.X - 200.0, Point.Y);
		const double SlopeY = Data.GroundZ(Point.X, Point.Y + 200.0) - Data.GroundZ(Point.X, Point.Y - 200.0);
		if (FMath::Square(SlopeX) + FMath::Square(SlopeY) > FMath::Square(400.0 * 0.8))
		{
			Flags[Index] |= Blocked;
		}
	}

	TArray<uint8> Sea = Flags;
	for (int32 Corner = 0; Corner + 2 < Data.Water.Num(); Corner += 3)
	{
		const FVector2D& A = Data.Water[Corner];
		const FVector2D& B = Data.Water[Corner + 1];
		const FVector2D& C = Data.Water[Corner + 2];
		const int32 Row0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min3(A.X, B.X, C.X) + Half) / Cell), 0, Num - 1), Row1 = FMath::Clamp(FMath::FloorToInt32((FMath::Max3(A.X, B.X, C.X) + Half) / Cell), 0, Num - 1);
		const int32 Column0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min3(A.Y, B.Y, C.Y) + Half) / Cell), 0, Num - 1), Column1 = FMath::Clamp(FMath::FloorToInt32((FMath::Max3(A.Y, B.Y, C.Y) + Half) / Cell), 0, Num - 1);
		for (int32 Row = Row0; Row <= Row1; ++Row)
		{
			for (int32 Column = Column0; Column <= Column1; ++Column)
			{
				// One entry per 32 m block, even for triangles spanning thousands of cells.
				if ((Row == Row0 || Row % 8 == 0) && (Column == Column0 || Column % 8 == 0))
					WaterTriangles.Add((Row / 8) * Num + Column / 8, Corner);
				const FVector2D P = MiddleOf(Row * Num + Column);
				if (FVector2D::CrossProduct(B - A, P - A) >= 0.0 && FVector2D::CrossProduct(C - B, P - B) >= 0.0 && FVector2D::CrossProduct(A - C, P - C) >= 0.0)
				{
					Flags[Row * Num + Column] |= Water;
				}
			}
		}
	}

	for (int32 House = 0; House < Data.Houses.Num(); ++House)
	{
		Raster(Data, House);
	}

	for (const FPlaceRoad& Line : Data.Roads)
	{
		const uint8 Mark = Line.Class > 0 ? Road : Footpath;
		// Wide enough that the squares of a street always touch
		const double Reach = FMath::Max(Line.Width * 0.5, 290.0);
		for (int32 Point = 1; Point < Line.Points.Num(); ++Point)
		{
			const FVector2D A = Line.Points[Point - 1], Along = Line.Points[Point] - A;
			const double Length = Along.SizeSquared();
			const FVector2D B = Line.Points[Point];
			const int32 Row0 = FMath::FloorToInt32((FMath::Min(A.X, B.X) - Reach + Half) / Cell), Row1 = FMath::FloorToInt32((FMath::Max(A.X, B.X) + Reach + Half) / Cell);
			const int32 Column0 = FMath::FloorToInt32((FMath::Min(A.Y, B.Y) - Reach + Half) / Cell), Column1 = FMath::FloorToInt32((FMath::Max(A.Y, B.Y) + Reach + Half) / Cell);
			for (int32 Row = FMath::Max(Row0, 0); Row <= FMath::Min(Row1, Num - 1); ++Row)
			{
				for (int32 Column = FMath::Max(Column0, 0); Column <= FMath::Min(Column1, Num - 1); ++Column)
				{
					const int32 Index = Row * Num + Column;
					const FVector2D P = MiddleOf(Index);
					const double T = Length > 0.0 ? FMath::Clamp(FVector2D::DotProduct(P - A, Along) / Length, 0.0, 1.0) : 0.0;
					// Not over the sea and not through houses, but over rivers: there are bridges
					if (FVector2D::DistSquared(P, A + Along * T) <= Reach * Reach && !(Flags[Index] & InHouse) && !(Sea[Index] & Water))
					{
						Flags[Index] = (Flags[Index] | Mark) & ~(Blocked | Water);
						HouseOf[Index] = INDEX_NONE;
					}
				}
			}
		}
	}

	// The part of the town that hangs together: the first big one around the middle
	TArray<int32> Best, Found;
	TArray<bool> Seen;
	Seen.Init(false, Flags.Num());
	for (int32 Ring = 0; Ring < Num / 2 && Best.Num() < Flags.Num() / 20; ++Ring)
	{
		for (int32 Row = Num / 2 - Ring; Row <= Num / 2 + Ring && Best.Num() < Flags.Num() / 20; ++Row)
		{
			const bool bWhole = FMath::Abs(Row - Num / 2) == Ring;
			for (int32 Column = Num / 2 - Ring; Column <= Num / 2 + Ring; Column += bWhole ? 1 : FMath::Max(1, Ring * 2))
			{
				if (Row < 0 || Column < 0 || Row >= Num || Column >= Num)
				{
					continue;
				}
				const int32 Index = Row * Num + Column;
				if (Free(Index) && !Seen[Index])
				{
					Flood(Index, Found);
					for (const int32 Each : Found)
					{
						Seen[Each] = true;
					}
					if (Found.Num() > Best.Num())
					{
						Swap(Best, Found);
					}
				}
			}
		}
	}
	for (const int32 Index : Best)
	{
		Flags[Index] |= Main;
	}
}

int32 FPlaceGrid::Flood(int32 Start, TArray<int32>& Found) const
{
	Found.Reset();
	TBitArray<> Seen(false, Flags.Num());
	Found.Add(Start);
	Seen[Start] = true;
	for (int32 At = 0; At < Found.Num(); ++At)
	{
		const int32 Index = Found[At], Row = Index / Num, Column = Index % Num;
		const int32 Next[4] = {Row > 0 ? Index - Num : INDEX_NONE, Row < Num - 1 ? Index + Num : INDEX_NONE, Column > 0 ? Index - 1 : INDEX_NONE, Column < Num - 1 ? Index + 1 : INDEX_NONE};
		for (const int32 Other : Next)
		{
			if (Other != INDEX_NONE && !Seen[Other] && Free(Other))
			{
				Seen[Other] = true;
				Found.Add(Other);
			}
		}
	}
	return Found.Num();
}

void FPlaceGrid::Open(const FPlaceData& Data, int32 House)
{
	const FPlaceHouse& It = Data.Houses[House];
	const double Reach = It.Reach + 300.0;
	const int32 Row0 = FMath::Clamp(FMath::FloorToInt32((It.Middle.X - Reach + Half) / Cell), 0, Num - 1), Row1 = FMath::Clamp(FMath::FloorToInt32((It.Middle.X + Reach + Half) / Cell), 0, Num - 1);
	const int32 Column0 = FMath::Clamp(FMath::FloorToInt32((It.Middle.Y - Reach + Half) / Cell), 0, Num - 1), Column1 = FMath::Clamp(FMath::FloorToInt32((It.Middle.Y + Reach + Half) / Cell), 0, Num - 1);
	TArray<int32> Freed;
	for (int32 Row = Row0; Row <= Row1; ++Row)
	{
		for (int32 Column = Column0; Column <= Column1; ++Column)
		{
			const int32 Index = Row * Num + Column;
			if (HouseOf[Index] == House)
			{
				HouseOf[Index] = INDEX_NONE;
				Flags[Index] = (Flags[Index] & ~(Blocked | InHouse)) | Rubble;
				Freed.Add(Index);
			}
		}
	}
	// Neighbours may stand on the same squares
	for (int32 Other = 0; Other < Data.Houses.Num(); ++Other)
	{
		const FPlaceHouse& Neighbour = Data.Houses[Other];
		if (Other != House && Neighbour.Damage != EPlaceDamage::Rubble && FVector2D::DistSquared(Neighbour.Middle, It.Middle) < FMath::Square(Neighbour.Reach + Reach + 300.0))
		{
			Raster(Data, Other);
		}
	}
	// What it opened belongs to the town now
	bool bAgain = true;
	while (bAgain)
	{
		bAgain = false;
		for (const int32 Index : Freed)
		{
			if (!Free(Index) || (Flags[Index] & Main))
			{
				continue;
			}
			const int32 Row = Index / Num, Column = Index % Num;
			if ((Row > 0 && (Flags[Index - Num] & Main)) || (Row < Num - 1 && (Flags[Index + Num] & Main)) || (Column > 0 && (Flags[Index - 1] & Main)) || (Column < Num - 1 && (Flags[Index + 1] & Main)))
			{
				TArray<int32> Joined;
				Joined.Add(Index);
				Flags[Index] |= Main;
				for (int32 At = 0; At < Joined.Num(); ++At)
				{
					const int32 R = Joined[At] / Num, C = Joined[At] % Num;
					const int32 Next[4] = {R > 0 ? Joined[At] - Num : INDEX_NONE, R < Num - 1 ? Joined[At] + Num : INDEX_NONE, C > 0 ? Joined[At] - 1 : INDEX_NONE, C < Num - 1 ? Joined[At] + 1 : INDEX_NONE};
					for (const int32 Each : Next)
					{
						if (Each != INDEX_NONE && Free(Each) && !(Flags[Each] & Main))
						{
							Flags[Each] |= Main;
							Joined.Add(Each);
						}
					}
				}
				bAgain = true;
			}
		}
	}
}

bool FPlaceGrid::IsOpen(const FVector2D& Where) const
{
	const int32 Index = IndexAt(Where);
	return Index != INDEX_NONE && Free(Index);
}

bool FPlaceGrid::IsReachable(const FVector2D& Where) const
{
	const int32 Index = IndexAt(Where);
	return Index != INDEX_NONE && Free(Index) && (Flags[Index] & Main) && !(Flags[Index] & Rubble);
}

int32 FPlaceGrid::NearestMain(int32 Index) const
{
	if (Index == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	if (Free(Index) && (Flags[Index] & Main))
	{
		return Index;
	}
	const int32 Row = Index / Num, Column = Index % Num;
	int32 Best = INDEX_NONE, BestDistance = MAX_int32;
	for (int32 Ring = 1; Ring <= 20 && Ring * Ring <= BestDistance; ++Ring)
	{
		for (int32 R = -Ring; R <= Ring; ++R)
		{
			for (int32 C = -Ring; C <= Ring; C += FMath::Abs(R) == Ring ? 1 : Ring * 2)
			{
				if (Row + R < 0 || Column + C < 0 || Row + R >= Num || Column + C >= Num)
				{
					continue;
				}
				const int32 Other = (Row + R) * Num + Column + C;
				if (R * R + C * C < BestDistance && Free(Other) && (Flags[Other] & Main))
				{
					BestDistance = R * R + C * C;
					Best = Other;
				}
			}
		}
	}
	return Best;
}

bool FPlaceGrid::Clear(const FVector2D& From, const FVector2D& To, uint8 Needed) const
{
	const FVector2D Along = To - From;
	const double Length = Along.Size();
	if (Length < 1.0)
	{
		return true;
	}
	const FVector2D Step = Along / Length, Side(-Step.Y * 90.0, Step.X * 90.0);
	const int32 Steps = FMath::CeilToInt32(Length / 120.0);
	for (int32 At = 0; At <= Steps; ++At)
	{
		const FVector2D Point = From + Along * (static_cast<double>(At) / Steps);
		for (int32 Turn = -1; Turn <= 1; Turn += 2)
		{
			const int32 Index = IndexAt(Point + Side * Turn);
			if (Index == INDEX_NONE || !Free(Index) || (Needed && !(Flags[Index] & Needed)))
			{
				return false;
			}
		}
	}
	return true;
}

bool FPlaceGrid::FindWay(const FVector2D& From, const FVector2D& To, bool bRoads, TArray<FVector2D>& Out)
{
	Out.Reset();
	if (Num == 0)
	{
		return false;
	}
	const int32 Start = NearestMain(IndexAt(From)), Goal = NearestMain(IndexAt(To));
	if (Start == INDEX_NONE || Goal == INDEX_NONE)
	{
		return false;
	}
	const FVector2D End = Goal == IndexAt(To) ? To : MiddleOf(Goal);
	if (Start == Goal || (!bRoads && Start == IndexAt(From) && Clear(From, End, 0)))
	{
		Out.Add(End);
		return true;
	}

	if (++Search == 0)
	{
		// Went once around
		FMemory::Memzero(Stamp.GetData(), Stamp.Num() * sizeof(uint32));
		FMemory::Memzero(Done.GetData(), Done.Num() * sizeof(uint32));
		Search = 1;
	}
	const int32 GoalRow = Goal / Num, GoalColumn = Goal % Num;
	const auto Guess = [&](int32 Index)
	{
		const float Rows = FMath::Abs(Index / Num - GoalRow), Columns = FMath::Abs(Index % Num - GoalColumn);
		// A little greedy: nearly the shortest way, much sooner
		return (FMath::Max(Rows, Columns) + 0.4142f * FMath::Min(Rows, Columns)) * 1.15f;
	};
	const auto Price = [&](int32 Index)
	{
		const uint8 Flag = Flags[Index];
		const float Extra = Flag & Rubble ? 1.5f : 0.f;
		if (Flag & Road)
		{
			return 1.f + Extra;
		}
		return (bRoads ? (Flag & Footpath ? 2.5f : 4.f) : (Flag & Footpath ? 1.f : 1.15f)) + Extra;
	};
	const auto Sooner = [](const FOpen& A, const FOpen& B) { return A.Guess < B.Guess; };

	Heap.Reset();
	Cost[Start] = 0.f;
	Parent[Start] = INDEX_NONE;
	Stamp[Start] = Search;
	Heap.HeapPush(FOpen{Guess(Start), Start}, Sooner);
	bool bFound = false;
	while (Heap.Num() > 0)
	{
		FOpen Now;
		Heap.HeapPop(Now, Sooner, EAllowShrinking::No);
		if (Done[Now.Index] == Search)
		{
			continue;
		}
		Done[Now.Index] = Search;
		if (Now.Index == Goal)
		{
			bFound = true;
			break;
		}
		const int32 Row = Now.Index / Num, Column = Now.Index % Num;
		for (int32 R = -1; R <= 1; ++R)
		{
			for (int32 C = -1; C <= 1; ++C)
			{
				if ((R == 0 && C == 0) || Row + R < 0 || Column + C < 0 || Row + R >= Num || Column + C >= Num)
				{
					continue;
				}
				const int32 Next = Now.Index + R * Num + C;
				if (!Free(Next) || Done[Next] == Search)
				{
					continue;
				}
				const bool bDiagonal = R != 0 && C != 0;
				if (bDiagonal && (!Free(Now.Index + R * Num) || !Free(Now.Index + C)))
				{
					continue;
				}
				const float NewCost = Cost[Now.Index] + Price(Next) * (bDiagonal ? 1.4142f : 1.f);
				if (Stamp[Next] != Search || NewCost < Cost[Next])
				{
					Stamp[Next] = Search;
					Cost[Next] = NewCost;
					Parent[Next] = Now.Index;
					Heap.HeapPush(FOpen{NewCost + Guess(Next), Next}, Sooner);
				}
			}
		}
	}
	if (!bFound)
	{
		return false;
	}

	TArray<int32> Squares;
	for (int32 Index = Goal; Index != INDEX_NONE; Index = Parent[Index])
	{
		Squares.Add(Index);
	}
	Algo::Reverse(Squares);
	// Pull it straight
	int32 Anchor = 0;
	while (Anchor < Squares.Num() - 1)
	{
		int32 Best = Anchor + 1;
		for (int32 Try = Anchor + 2; Try < Squares.Num() && Try - Anchor < 60; ++Try)
		{
			uint8 Needed = 0;
			if (bRoads)
			{
				if (Flags[Squares[Anchor]] & Flags[Squares[Try]] & Road)
				{
					Needed = Road;
				}
				else if (Try - Anchor > 8)
				{
					break;
				}
			}
			if (!Clear(MiddleOf(Squares[Anchor]), MiddleOf(Squares[Try]), Needed))
			{
				break;
			}
			Best = Try;
		}
		Anchor = Best;
		Out.Add(MiddleOf(Squares[Anchor]));
	}
	if (Out.Num() > 0)
	{
		Out.Last() = End;
	}
	return Out.Num() > 0;
}

bool FPlaceGrid::FindPoint(const FVector2D& Near, double Least, double Most, bool bRoad, FRandomStream& Random, FVector2D& Out) const
{
	if (Num == 0)
	{
		return false;
	}
	const uint8 Needed = Main | (bRoad ? Road : 0);
	// Rubble is a bad place to stand or to drive
	const uint8 Unwanted = Blocked | Water | Rubble;
	const auto Good = [&](int32 Index)
	{
		if (Index == INDEX_NONE || (Flags[Index] & Needed) != Needed || (Flags[Index] & Unwanted))
		{
			return false;
		}
		const FVector2D Point = MiddleOf(Index);
		const double Distance = FVector2D::Distance(Point, Near);
		return Distance >= Least && Distance <= Most && FMath::Max(FMath::Abs(Point.X), FMath::Abs(Point.Y)) <= Town;
	};
	const double Inner = FMath::Square(FMath::Max(Least, 0.0)), Outer = FMath::Square(FMath::Max(Most, Least));
	for (int32 Try = 0; Try < 300; ++Try)
	{
		const double Angle = Random.FRand() * UE_DOUBLE_TWO_PI, Distance = FMath::Sqrt(FMath::Lerp(Inner, Outer, static_cast<double>(Random.FRand())));
		const int32 Index = IndexAt(Near + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance);
		if (Good(Index))
		{
			Out = MiddleOf(Index);
			return true;
		}
	}
	// Rare: look everywhere, in a mixed up order
	const int32 Total = Flags.Num();
	int32 Index = Random.RandHelper(Total);
	for (int32 Step = 0; Step < Total; ++Step)
	{
		Index = static_cast<int32>((static_cast<int64>(Index) + 99991) % Total);
		if (Good(Index))
		{
			Out = MiddleOf(Index);
			return true;
		}
	}
	return false;
}
