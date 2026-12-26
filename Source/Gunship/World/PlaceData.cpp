#include "World/PlaceData.h"

#include "CompGeom/PolygonTriangulation.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Gunship.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace PlaceDataLocal
{
	using FJsonArray = TArray<TSharedPtr<FJsonValue>>;

	static double Number(const FJsonArray& From, int32 Index)
	{
		return From.IsValidIndex(Index) && From[Index].IsValid() ? From[Index]->AsNumber() : 0.0;
	}

	/** Decimetres in the file. */
	static void ReadPoints(const FJsonArray& From, int32 First, TArray<FVector2D>& Out)
	{
		Out.Reserve((From.Num() - First) / 2);
		for (int32 Index = First; Index + 1 < From.Num(); Index += 2)
		{
			Out.Add(FVector2D(Number(From, Index) * 10.0, Number(From, Index + 1) * 10.0));
		}
	}

	static bool ReadHeights(const FJsonObject& From, FPlaceHeights& Out)
	{
		const FJsonArray* Z = nullptr;
		double Half = 0.0, Step = 0.0;
		if (!From.TryGetNumberField(TEXT("half"), Half) || !From.TryGetNumberField(TEXT("step"), Step) || !From.TryGetNumberField(TEXT("n"), Out.Num) || !From.TryGetArrayField(TEXT("z"), Z)
			|| Out.Num < 2 || Out.Num > 4000 || Half <= 0.0 || Step <= 0.0 || Z->Num() != Out.Num * Out.Num)
		{
			return false;
		}
		Out.Half = Half * 100.0;
		Out.Step = Step * 100.0;
		Out.Z.SetNumUninitialized(Z->Num());
		for (int32 Index = 0; Index < Z->Num(); ++Index)
		{
			Out.Z[Index] = static_cast<float>(Number(*Z, Index));
		}
		return true;
	}

	static double Cross(const FVector2D& A, const FVector2D& B, const FVector2D& C)
	{
		return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
	}

	static void Fill(const TArray<FVector2D>& Outline, TArray<UE::Geometry::FIndex3i>& Out)
	{
		PolygonTriangulation::TriangulateSimplePolygon<double>(Outline, Out, false);
		for (UE::Geometry::FIndex3i& Triangle : Out)
		{
			if (Cross(Outline[Triangle.A], Outline[Triangle.B], Outline[Triangle.C]) < 0.0)
			{
				Swap(Triangle.B, Triangle.C);
			}
		}
	}

	static void FillPlain(FPlaceHeights& Out, double Half, double Step)
	{
		Out.Half = Half;
		Out.Step = Step;
		Out.Num = FMath::RoundToInt32(Half * 2.0 / Step) + 1;
		Out.Z.Init(0.f, Out.Num * Out.Num);
	}
}

bool FPlaceHouse::Contains(const FVector2D& Point) const
{
	bool bOdd = false;
	for (int32 Index = 0, Last = Foot.Num() - 1; Index < Foot.Num(); Last = Index++)
	{
		const FVector2D& A = Foot[Index];
		const FVector2D& B = Foot[Last];
		if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
		{
			bOdd = !bOdd;
		}
	}
	return bOdd;
}

double FPlaceHouse::DistanceSquaredToEdge(const FVector2D& Point) const
{
	double Best = UE_DOUBLE_BIG_NUMBER;
	for (int32 Index = 0, Last = Foot.Num() - 1; Index < Foot.Num(); Last = Index++)
	{
		const FVector2D Along = Foot[Index] - Foot[Last];
		const double Length = Along.SizeSquared();
		const double T = Length > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - Foot[Last], Along) / Length, 0.0, 1.0) : 0.0;
		Best = FMath::Min(Best, FVector2D::DistSquared(Point, Foot[Last] + Along * T));
	}
	return Best;
}

double FPlaceHeights::Sample(double X, double Y) const
{
	if (Num < 2)
	{
		return 0.0;
	}
	const double RowAt = FMath::Clamp((X + Half) / Step, 0.0, static_cast<double>(Num - 1));
	const double ColumnAt = FMath::Clamp((Y + Half) / Step, 0.0, static_cast<double>(Num - 1));
	const int32 Row = FMath::Min(FMath::FloorToInt32(RowAt), Num - 2);
	const int32 Column = FMath::Min(FMath::FloorToInt32(ColumnAt), Num - 2);
	const double U = RowAt - Row, V = ColumnAt - Column;
	const double A = At(Row, Column), B = At(Row + 1, Column), C = At(Row + 1, Column + 1), D = At(Row, Column + 1);
	return U >= V ? A + (B - A) * U + (C - B) * V : A + (C - D) * U + (D - A) * V;
}

double FPlaceData::GroundZ(double X, double Y) const
{
	return FMath::Max(FMath::Abs(X), FMath::Abs(Y)) <= Near.Half ? Near.Sample(X, Y) : Far.Sample(X, Y);
}

void FPlaceData::MakePlain()
{
	*this = FPlaceData();
	Name = TEXT("Nowhere");
	PlaceDataLocal::FillPlain(Near, 120000.0, 2000.0);
	PlaceDataLocal::FillPlain(Far, 960000.0, 20000.0);
	Cover.Init(0, (Near.Num - 1) * (Near.Num - 1));
}

bool FPlaceData::Load(const FString& File)
{
	using namespace PlaceDataLocal;
	const bool bWasNight = bNight;
	const auto Fail = [&](const TCHAR* Why)
	{
		UE_LOG(LogGunship, Error, TEXT("Place %s: %s"), *File, Why);
		MakePlain();
		bNight = bWasNight;
		return false;
	};

	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File))
	{
		return Fail(TEXT("no such file"));
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return Fail(TEXT("not JSON"));
	}
	const TSharedPtr<FJsonObject>* NearObject = nullptr;
	const TSharedPtr<FJsonObject>* FarObject = nullptr;
	if (!Root->TryGetObjectField(TEXT("near"), NearObject) || !Root->TryGetObjectField(TEXT("far"), FarObject) || !ReadHeights(**NearObject, Near) || !ReadHeights(**FarObject, Far))
	{
		return Fail(TEXT("no heights"));
	}

	FString Word;
	Root->TryGetStringField(TEXT("name"), Name);
	Root->TryGetStringField(TEXT("biome"), Word);
	Biome = Word == TEXT("desert") ? EPlaceBiome::Desert : Word == TEXT("snow") ? EPlaceBiome::Snow : Word == TEXT("jungle") ? EPlaceBiome::Jungle : EPlaceBiome::Temperate;
	double Half = 800.0;
	Root->TryGetNumberField(TEXT("half"), Half);
	// Never larger than its ground
	Extent = FMath::Clamp(Half * 100.0, 10000.0, FMath::Max(Near.Half, 10000.0));
	// null if there is none
	bSea = Root->HasTypedField<EJson::Number>(TEXT("sea")) && Root->TryGetNumberField(TEXT("sea"), Sea);

	FString Digits;
	(*NearObject)->TryGetStringField(TEXT("cover"), Digits);
	Cover.Init(0, (Near.Num - 1) * (Near.Num - 1));
	for (int32 Index = 0; Index < FMath::Min(Digits.Len(), Cover.Num()); ++Index)
	{
		Cover[Index] = static_cast<uint8>(FMath::Clamp(static_cast<int32>(Digits[Index] - TEXT('0')), 0, 6));
	}

	const FJsonArray* List = nullptr;
	const int32 Chunks = NumHouseChunks();
	if (Root->TryGetArrayField(TEXT("houses"), List))
	{
		Houses.Reserve(List->Num());
		for (int32 Index = 0; Index < List->Num(); ++Index)
		{
			const FJsonArray* Values = nullptr;
			if (!(*List)[Index].IsValid() || !(*List)[Index]->TryGetArray(Values) || Values->Num() < 8)
			{
				continue;
			}
			FPlaceHouse House;
			House.Kind = static_cast<EPlaceHouse>(FMath::Clamp(static_cast<int32>(Number(*Values, 0)), 0, 6));
			ReadPoints(*Values, 2, House.Foot);
			Fill(House.Foot, House.Triangles);
			double Low = UE_DOUBLE_BIG_NUMBER;
			for (const UE::Geometry::FIndex3i& Triangle : House.Triangles)
			{
				const double Part = Cross(House.Foot[Triangle.A], House.Foot[Triangle.B], House.Foot[Triangle.C]) * 0.5;
				House.Area += Part;
				House.Middle += (House.Foot[Triangle.A] + House.Foot[Triangle.B] + House.Foot[Triangle.C]) / 3.0 * Part;
			}
			if (House.Area < 1.0)
			{
				continue;
			}
			House.Middle /= House.Area;
			House.Area /= 10000.0;
			for (const FVector2D& Corner : House.Foot)
			{
				House.Reach = FMath::Max(House.Reach, FVector2D::Distance(Corner, House.Middle));
				Low = FMath::Min(Low, GroundZ(Corner.X, Corner.Y));
			}
			House.Ground = GroundZ(House.Middle.X, House.Middle.Y);
			House.Base = FMath::Min(Low, House.Ground);
			House.Top = House.Ground + Number(*Values, 1) * 10.0;
			House.Seed = static_cast<int32>(HashCombineFast(GetTypeHash(FMath::RoundToInt32(House.Middle.X)), GetTypeHash(FMath::RoundToInt32(House.Middle.Y))) & 0x7fffffff);
			House.FullHealth = House.Kind == EPlaceHouse::Wall ? 220.f : House.Kind == EPlaceHouse::Container ? 260.f
				: House.Kind == EPlaceHouse::Tank ? 500.f : FMath::Clamp(200.f + static_cast<float>(House.Area) * 2.6f, 300.f, 3000.f);
			House.Health = House.FullHealth;
			const int32 Row = FMath::Clamp(FMath::FloorToInt32((House.Middle.X + Extent) / HouseChunk), 0, Chunks - 1);
			const int32 Column = FMath::Clamp(FMath::FloorToInt32((House.Middle.Y + Extent) / HouseChunk), 0, Chunks - 1);
			House.Chunk = Row * Chunks + Column;
			Houses.Add(MoveTemp(House));
		}
	}
	if (Root->TryGetArrayField(TEXT("roads"), List))
	{
		Roads.Reserve(List->Num());
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			const FJsonArray* Values = nullptr;
			if (Value.IsValid() && Value->TryGetArray(Values) && Values->Num() >= 6)
			{
				FPlaceRoad& Road = Roads.AddDefaulted_GetRef();
				Road.Class = FMath::Clamp(static_cast<int32>(Number(*Values, 0)), 0, 2);
				Road.Width = Number(*Values, 1) * 10.0;
				ReadPoints(*Values, 2, Road.Points);
			}
		}
	}
	if (Root->TryGetArrayField(TEXT("streets"), List))
	{
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			const FJsonArray* Values = nullptr;
			FString Street;
			if (Value.IsValid() && Value->TryGetArray(Values) && Values->Num() == 3 && (*Values)[0].IsValid() && (*Values)[0]->TryGetString(Street))
			{
				Streets.Add({Street.Left(44), FVector2D(Number(*Values, 1), Number(*Values, 2)) * 10.0});
			}
		}
	}
	if (Root->TryGetArrayField(TEXT("water"), List))
	{
		TArray<UE::Geometry::FIndex3i> Triangles;
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			const FJsonArray* Values = nullptr;
			if (Value.IsValid() && Value->TryGetArray(Values) && Values->Num() >= 6)
			{
				TArray<FVector2D> Outline;
				ReadPoints(*Values, 0, Outline);
				Fill(Outline, Triangles);
				for (const UE::Geometry::FIndex3i& Triangle : Triangles)
				{
					Water.Add(Outline[Triangle.A]);
					Water.Add(Outline[Triangle.B]);
					Water.Add(Outline[Triangle.C]);
				}
			}
		}
	}
	if (Root->TryGetArrayField(TEXT("trees"), List))
	{
		Trees.Reserve(List->Num() / 4);
		for (int32 Index = 0; Index + 3 < List->Num(); Index += 4)
		{
			FPlaceTree& Tree = Trees.AddDefaulted_GetRef();
			const double X = Number(*List, Index) * 10.0, Y = Number(*List, Index + 1) * 10.0;
			Tree.Location = FVector(X, Y, GroundZ(X, Y));
			Tree.Scale = static_cast<float>(Number(*List, Index + 2) / 100.0);
			Tree.Kind = FMath::Clamp(static_cast<int32>(Number(*List, Index + 3)), 0, 3);
		}
	}
	if (Root->TryGetArrayField(TEXT("cars"), List))
	{
		for (int32 Index = 0; Index + 3 < List->Num(); Index += 4)
		{
			FPlaceCar& Car = Cars.AddDefaulted_GetRef();
			const double X = Number(*List, Index) * 10.0, Y = Number(*List, Index + 1) * 10.0;
			Car.Location = FVector(X, Y, GroundZ(X, Y));
			Car.Yaw = static_cast<float>(Number(*List, Index + 2));
			Car.Model = FMath::Clamp(static_cast<int32>(Number(*List, Index + 3)), 0, 3);
		}
	}
	return true;
}
