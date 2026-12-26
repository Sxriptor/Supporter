#include "World/PlaceModels.h"

#include "Shared/LowPoly.h"

namespace PlaceModelsLocal
{
	/** Darker or lighter. Alpha is glow and stays. */
	static FLinearColor Shade(const FLinearColor& Color, double By)
	{
		const float Factor = static_cast<float>(By);
		return FLinearColor(Color.R * Factor, Color.G * Factor, Color.B * Factor, Color.A);
	}

	static FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, double T)
	{
		const float Part = static_cast<float>(FMath::Clamp(T, 0.0, 1.0));
		return FLinearColor(FMath::Lerp(A.R, B.R, Part), FMath::Lerp(A.G, B.G, Part), FMath::Lerp(A.B, B.B, Part), 1.f);
	}

	/** The part of an outline where X * NormalX + Y * NormalY >= Limit. */
	using FOutline = TArray<FVector2D, TInlineAllocator<16>>;
	static void Clip(const FOutline& In, FOutline& Out, double NormalX, double NormalY, double Limit)
	{
		Out.Reset();
		for (int32 Index = 0; Index < In.Num(); ++Index)
		{
			const FVector2D& A = In[Index];
			const FVector2D& B = In[(Index + 1) % In.Num()];
			const double SideA = A.X * NormalX + A.Y * NormalY - Limit, SideB = B.X * NormalX + B.Y * NormalY - Limit;
			if (SideA >= 0.0)
			{
				Out.Add(A);
			}
			if ((SideA >= 0.0) != (SideB >= 0.0))
			{
				Out.Add(A + (B - A) * (SideA / (SideA - SideB)));
			}
		}
	}

	/** Lays a counter-clockwise, convex shape on the fine ground: cut along the ground's own triangles, so nothing sticks through. */
	static void Drape(FLowPoly& Out, const FPlaceData& Data, TConstArrayView<FVector2D> Shape, double Lift, const FLinearColor& Color, double LowestZ)
	{
		const FPlaceHeights& Ground = Data.Near;
		const double Step = Ground.Step;
		FVector2D Low(UE_DOUBLE_BIG_NUMBER, UE_DOUBLE_BIG_NUMBER), High(-UE_DOUBLE_BIG_NUMBER, -UE_DOUBLE_BIG_NUMBER);
		for (const FVector2D& Point : Shape)
		{
			Low = FVector2D(FMath::Min(Low.X, Point.X), FMath::Min(Low.Y, Point.Y));
			High = FVector2D(FMath::Max(High.X, Point.X), FMath::Max(High.Y, Point.Y));
		}
		const int32 Row0 = FMath::Max(FMath::FloorToInt32((Low.X + Ground.Half) / Step), 0), Row1 = FMath::Min(FMath::FloorToInt32((High.X + Ground.Half) / Step), Ground.Num - 2);
		const int32 Column0 = FMath::Max(FMath::FloorToInt32((Low.Y + Ground.Half) / Step), 0), Column1 = FMath::Min(FMath::FloorToInt32((High.Y + Ground.Half) / Step), Ground.Num - 2);
		FOutline A, B, Strip, Square;
		A.Append(Shape.GetData(), Shape.Num());
		for (int32 Row = Row0; Row <= Row1; ++Row)
		{
			const double X = Row * Step - Ground.Half;
			Clip(A, B, 1.0, 0.0, X);
			Clip(B, Strip, -1.0, 0.0, -(X + Step));
			if (Strip.Num() < 3)
			{
				continue;
			}
			for (int32 Column = Column0; Column <= Column1; ++Column)
			{
				const double Y = Column * Step - Ground.Half;
				Clip(Strip, B, 0.0, 1.0, Y);
				Clip(B, Square, 0.0, -1.0, -(Y + Step));
				for (int32 Half = 0; Half < 2 && Square.Num() >= 3; ++Half)
				{
					const double Sign = Half == 0 ? 1.0 : -1.0;
					Clip(Square, B, Sign, -Sign, (X - Y) * Sign);
					FVector First = FVector::ZeroVector, Last = FVector::ZeroVector;
					for (int32 Index = 0; Index < B.Num(); ++Index)
					{
						const FVector Point(B[Index], FMath::Max(Ground.Sample(B[Index].X, B[Index].Y) + Lift, LowestZ));
						if (Index == 0)
						{
							First = Point;
						}
						else if (Index > 1 && FVector2D::CrossProduct(B[Index - 1] - B[0], B[Index] - B[0]) > 1.0)
						{
							Out.AddTri(First, Last, Point, Color);
						}
						Last = Point;
					}
				}
			}
		}
	}

	struct FGroundPaint
	{
		FLinearColor Cover[7];
		FLinearColor Rock;
	};

	static const FGroundPaint& GroundPaint(EPlaceBiome Biome)
	{
		// ground, grass, forest, farm, sand, rock, yard, then steep places
		static const FGroundPaint Paints[4] = {
			{{{0.42f, 0.27f, 0.15f}, {0.22f, 0.24f, 0.09f}, {0.17f, 0.19f, 0.07f}, {0.25f, 0.24f, 0.09f}, {0.54f, 0.41f, 0.24f}, {0.3f, 0.19f, 0.12f}, {0.46f, 0.31f, 0.18f}}, {0.27f, 0.16f, 0.09f}},
			{{{0.6f, 0.66f, 0.73f}, {0.48f, 0.5f, 0.46f}, {0.42f, 0.45f, 0.4f}, {0.5f, 0.5f, 0.44f}, {0.2f, 0.2f, 0.2f}, {0.2f, 0.2f, 0.21f}, {0.46f, 0.5f, 0.55f}}, {0.17f, 0.165f, 0.17f}},
			{{{0.12f, 0.19f, 0.055f}, {0.15f, 0.26f, 0.065f}, {0.045f, 0.11f, 0.03f}, {0.2f, 0.24f, 0.075f}, {0.58f, 0.49f, 0.33f}, {0.2f, 0.2f, 0.18f}, {0.27f, 0.2f, 0.12f}}, {0.08f, 0.12f, 0.045f}},
			{{{0.15f, 0.21f, 0.075f}, {0.14f, 0.25f, 0.065f}, {0.065f, 0.12f, 0.045f}, {0.32f, 0.29f, 0.11f}, {0.46f, 0.4f, 0.27f}, {0.21f, 0.2f, 0.19f}, {0.24f, 0.22f, 0.19f}}, {0.18f, 0.17f, 0.14f}}};
		return Paints[static_cast<int32>(Biome)];
	}

	static FLinearColor PaintGround(const FPlaceData& Data, int32 Cover, const FVector& A, const FVector& B, const FVector& C)
	{
		const FGroundPaint& Paint = GroundPaint(Data.Biome);
		const FVector Middle = (A + B + C) / 3.0;
		const double Up = FVector::CrossProduct(B - A, C - A).GetSafeNormal().Z;
		FLinearColor Color = Paint.Cover[Cover];
		if (Data.bSea && Middle.Z < Data.Sea + 30.0)
		{
			Color = Mix(Paint.Cover[4], FLinearColor(0.02f, 0.05f, 0.07f), 0.6);
		}
		else if (Cover != 6)
		{
			Color = Mix(Color, Paint.Rock, (0.9 - Up) / 0.12);
		}
		const float Wide = FMath::PerlinNoise2D(FVector2D(Middle.X, Middle.Y) / 21000.0), Fine = FMath::PerlinNoise2D(FVector2D(Middle.X, Middle.Y) / 2700.0 + FVector2D(40.3, 7.7));
		return Shade(Color, 1.0 + Wide * 0.22 + Fine * 0.16);
	}

	static FVector HeightPoint(const FPlaceHeights& Heights, int32 Row, int32 Column)
	{
		return FVector(Row * Heights.Step - Heights.Half, Column * Heights.Step - Heights.Half, Heights.At(Row, Column));
	}

	struct FHousePaint
	{
		FLinearColor Wall;
		FLinearColor Roof;
		FLinearColor Trim;
	};

	static FHousePaint HousePaint(EPlaceBiome Biome, EPlaceHouse Kind, FRandomStream& Random)
	{
		static const FLinearColor DesertWalls[6] = {{0.5f, 0.27f, 0.16f}, {0.56f, 0.34f, 0.2f}, {0.6f, 0.42f, 0.27f}, {0.46f, 0.23f, 0.14f}, {0.62f, 0.47f, 0.33f}, {0.53f, 0.31f, 0.21f}};
		static const FLinearColor SnowWalls[7] = {{0.4f, 0.06f, 0.04f}, {0.5f, 0.3f, 0.05f}, {0.08f, 0.2f, 0.1f}, {0.07f, 0.15f, 0.27f}, {0.5f, 0.17f, 0.04f}, {0.48f, 0.42f, 0.28f}, {0.2f, 0.1f, 0.06f}};
		static const FLinearColor JungleWalls[7] = {{0.68f, 0.66f, 0.6f}, {0.72f, 0.7f, 0.66f}, {0.6f, 0.6f, 0.56f}, {0.66f, 0.5f, 0.2f}, {0.3f, 0.45f, 0.5f}, {0.62f, 0.4f, 0.3f}, {0.68f, 0.64f, 0.5f}};
		static const FLinearColor MildWalls[6] = {{0.52f, 0.47f, 0.37f}, {0.34f, 0.13f, 0.08f}, {0.42f, 0.4f, 0.37f}, {0.55f, 0.5f, 0.44f}, {0.3f, 0.2f, 0.12f}, {0.38f, 0.17f, 0.11f}};
		static const FLinearColor Boxes[6] = {{0.4f, 0.07f, 0.04f}, {0.05f, 0.14f, 0.3f}, {0.08f, 0.22f, 0.1f}, {0.5f, 0.23f, 0.04f}, {0.35f, 0.35f, 0.35f}, {0.45f, 0.36f, 0.08f}};
		FHousePaint Paint;
		Paint.Trim = FLinearColor(0.12f, 0.06f, 0.03f);
		switch (Biome)
		{
		case EPlaceBiome::Desert:
			Paint.Wall = DesertWalls[Random.RandHelper(6)];
			Paint.Roof = Mix(Paint.Wall, FLinearColor(0.62f, 0.52f, 0.4f), 0.55);
			Paint.Trim = Random.FRand() < 0.5f ? FLinearColor(0.05f, 0.13f, 0.2f) : Paint.Trim;
			break;
		case EPlaceBiome::Snow:
			Paint.Wall = SnowWalls[Random.RandHelper(7)];
			Paint.Roof = Random.FRand() < 0.65f ? FLinearColor(0.68f, 0.74f, 0.82f) : FLinearColor(0.1f, 0.1f, 0.115f);
			Paint.Trim = FLinearColor(0.6f, 0.6f, 0.58f);
			break;
		case EPlaceBiome::Jungle:
			Paint.Wall = JungleWalls[Random.RandHelper(7)];
			Paint.Roof = Mix(FLinearColor(0.42f, 0.14f, 0.065f), FLinearColor(0.3f, 0.12f, 0.07f), Random.FRand());
			Paint.Trim = Random.FRand() < 0.5f ? FLinearColor(0.04f, 0.13f, 0.27f) : FLinearColor(0.06f, 0.2f, 0.1f);
			break;
		default:
			Paint.Wall = MildWalls[Random.RandHelper(6)];
			Paint.Roof = Random.FRand() < 0.5f ? FLinearColor(0.17f, 0.075f, 0.05f) : FLinearColor(0.1f, 0.095f, 0.1f);
			break;
		}
		switch (Kind)
		{
		case EPlaceHouse::Industrial:
			Paint.Wall = Mix(Random.FRand() < 0.4f ? FLinearColor(0.16f, 0.24f, 0.3f) : FLinearColor(0.4f, 0.4f, 0.38f), Paint.Wall, 0.25);
			Paint.Roof = Biome == EPlaceBiome::Snow ? Paint.Roof : FLinearColor(0.3f, 0.31f, 0.32f);
			break;
		case EPlaceHouse::Public:
			Paint.Wall = Mix(Paint.Wall, FLinearColor(0.6f, 0.58f, 0.53f), 0.5);
			break;
		case EPlaceHouse::Religious:
			Paint.Wall = Mix(Paint.Wall, FLinearColor(0.72f, 0.68f, 0.6f), 0.7);
			break;
		case EPlaceHouse::Tank:
			Paint.Wall = Random.FRand() < 0.7f ? FLinearColor(0.58f, 0.58f, 0.56f) : FLinearColor(0.36f, 0.4f, 0.4f);
			Paint.Roof = Shade(Paint.Wall, 0.85);
			Paint.Trim = FLinearColor(0.4f, 0.1f, 0.04f);
			break;
		case EPlaceHouse::Wall:
			Paint.Wall = Paint.Roof = FLinearColor(0.36f, 0.35f, 0.33f);
			break;
		case EPlaceHouse::Container:
			Paint.Wall = Boxes[Random.RandHelper(6)];
			Paint.Roof = Shade(Paint.Wall, 1.15);
			break;
		default:
			break;
		}
		Paint.Wall = Shade(Paint.Wall, Random.FRandRange(0.88, 1.1));
		Paint.Roof = Shade(Paint.Roof, Random.FRandRange(0.88, 1.1));
		return Paint;
	}

	/** Four square corners and not too deep: can carry a pitched roof. First says which side is the long one. */
	static bool CanHavePitchedRoof(const FPlaceHouse& House, EPlaceBiome Biome, int32& First)
	{
		if (Biome == EPlaceBiome::Desert || House.Foot.Num() != 4 || !(House.Kind == EPlaceHouse::House || House.Kind == EPlaceHouse::Public || House.Kind == EPlaceHouse::Religious))
		{
			return false;
		}
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FVector2D In = (House.Foot[(Corner + 1) % 4] - House.Foot[Corner]).GetSafeNormal(), Next = (House.Foot[(Corner + 2) % 4] - House.Foot[(Corner + 1) % 4]).GetSafeNormal();
			if (FMath::Abs(FVector2D::DotProduct(In, Next)) > 0.28)
			{
				return false;
			}
		}
		const double Side0 = FVector2D::Distance(House.Foot[0], House.Foot[1]), Side1 = FVector2D::Distance(House.Foot[1], House.Foot[2]);
		First = Side0 >= Side1 ? 0 : 1;
		const double Deep = FMath::Min(Side0, Side1);
		return Deep > 250.0 && Deep < 1700.0;
	}

	static void AddRubble(FLowPoly& Out, const FPlaceHouse& House, const FHousePaint& Paint, FRandomStream& Random)
	{
		const FLinearColor Dust = Shade(Mix(Paint.Wall, FLinearColor(0.3f, 0.27f, 0.24f), 0.5), 0.55), Dark = Shade(Dust, 0.45);
		const double Height = House.Top - House.Ground;
		TArray<double> Tops;
		for (int32 Corner = 0; Corner < House.Foot.Num(); ++Corner)
		{
			Tops.Add(House.Ground + Random.FRandRange(25.0, 90.0));
		}
		for (const UE::Geometry::FIndex3i& Triangle : House.Triangles)
		{
			Out.AddTri(FVector(House.Foot[Triangle.A], Tops[Triangle.A]), FVector(House.Foot[Triangle.B], Tops[Triangle.B]), FVector(House.Foot[Triangle.C], Tops[Triangle.C]), Random.FRand() < 0.5f ? Dust : Dark);
		}
		for (int32 Corner = 0; Corner < House.Foot.Num(); ++Corner)
		{
			const int32 Next = (Corner + 1) % House.Foot.Num();
			const FVector2D& A = House.Foot[Corner];
			const FVector2D& B = House.Foot[Next];
			Out.AddQuad(FVector(A, House.Base - 50.0), FVector(B, House.Base - 50.0), FVector(B, Tops[Next]), FVector(A, Tops[Corner]), Dark);
			if (House.Kind != EPlaceHouse::Wall && FVector2D::Distance(A, B) > 300.0 && Random.FRand() < 0.35f)
			{
				// A piece of wall still stands
				const FVector2D C = FMath::Lerp(A, B, Random.FRandRange(0.25, 0.6));
				const double Stub = House.Ground + FMath::Min(Height * 0.45, 320.0) * Random.FRandRange(0.5, 1.0);
				const FLinearColor Color = Shade(Paint.Wall, 0.45);
				const FVector P0(A, House.Base), P1(C, House.Base), P2(C, House.Ground + 60.0), P3(A, Stub);
				Out.AddQuad(P0, P1, P2, P3, Color);
				Out.AddQuad(P1, P0, P3, P2, Color);
			}
		}
		const int32 Blocks = House.Kind == EPlaceHouse::Wall || House.Kind == EPlaceHouse::Container ? 3 : FMath::Clamp(static_cast<int32>(House.Area / 14.0), 4, 18);
		for (int32 Block = 0; Block < Blocks && House.Triangles.Num() > 0; ++Block)
		{
			const UE::Geometry::FIndex3i& Triangle = House.Triangles[Random.RandHelper(House.Triangles.Num())];
			double U = Random.FRand(), V = Random.FRand();
			if (U + V > 1.0)
			{
				U = 1.0 - U;
				V = 1.0 - V;
			}
			const FVector2D Place = House.Foot[Triangle.A] * (1.0 - U - V) + House.Foot[Triangle.B] * U + House.Foot[Triangle.C] * V;
			const FVector Size(Random.FRandRange(60.0, 260.0), Random.FRandRange(50.0, 170.0), Random.FRandRange(25.0, 110.0));
			Out.AddBox(FVector(Place, House.Ground + Random.FRandRange(50.0, 130.0)), Size, Random.FRand() < 0.3f ? Shade(Paint.Roof, 0.5) : Random.FRand() < 0.5f ? Dust : Shade(Paint.Wall, 0.6),
				FRotator(Random.FRandRange(-30.0, 30.0), Random.FRandRange(0.0, 360.0), Random.FRandRange(-30.0, 30.0)));
		}
	}

	/** Windows and a door for the wall from A to B. */
	static void AddOpenings(FLowPoly& Out, const FPlaceData& Data, const FPlaceHouse& House, const FHousePaint& Paint, const FVector2D& A, const FVector2D& B, bool bDoor, double WindowChance, FRandomStream& Random)
	{
		const double Length = FVector2D::Distance(A, B);
		if (Length < 220.0)
		{
			return;
		}
		const bool bHall = House.Kind == EPlaceHouse::Industrial;
		const bool bDark = House.Damage != EPlaceDamage::Whole;
		const FVector2D Along = (B - A) / Length, Away(Along.Y, -Along.X);
		const auto Panel = [&](double From, double To, double Low, double High, const FLinearColor& Color)
		{
			const FVector2D P = A + Along * From + Away * 7.0, Q = A + Along * To + Away * 7.0;
			Out.AddQuad(FVector(P, Low), FVector(Q, Low), FVector(Q, High), FVector(P, High), Color);
		};
		const double Storey = bHall ? 450.0 : 300.0, Every = bHall ? 600.0 : 340.0;
		const int32 Storeys = FMath::Max(1, FMath::FloorToInt32((House.Top - House.Ground + 40.0) / Storey));
		const int32 Columns = FMath::Max(1, FMath::FloorToInt32(Length / Every));
		const int32 DoorColumn = bDoor ? Columns / 2 : INDEX_NONE;
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			const double Middle = Length * (Column + 0.5) / Columns;
			if (Column == DoorColumn)
			{
				const FVector2D Step = A + Along * Middle;
				const double Floor = Data.GroundZ(Step.X, Step.Y), Wide = FMath::Min(bHall ? 190.0 : 52.0, Length * 0.4);
				Panel(Middle - Wide, Middle + Wide, Floor - 20.0, FMath::Min(Floor + (bHall ? 400.0 : 210.0), House.Top - 20.0), bDark ? Shade(Paint.Trim, 0.4) : Paint.Trim);
			}
			for (int32 Level = Column == DoorColumn ? 1 : 0; Level < Storeys; ++Level)
			{
				if (Random.FRand() > WindowChance)
				{
					continue;
				}
				const double Low = House.Ground + Level * Storey + (bHall ? 280.0 : 100.0), High = Low + (bHall ? 90.0 : 115.0);
				const FVector2D Under = A + Along * Middle;
				if (High > House.Top - 15.0 || Low < Data.GroundZ(Under.X, Under.Y) + 30.0)
				{
					continue;
				}
				const double Wide = bHall ? 150.0 : 50.0;
				FLinearColor Glass(0.035f, 0.05f, 0.065f);
				if (bDark)
				{
					Glass = FLinearColor(0.008f, 0.007f, 0.006f);
				}
				else if (Data.bNight && Random.FRand() < 0.2f)
				{
					Glass = FLinearColor(0.95f, 0.62f, 0.25f, Random.FRand() < 0.5f ? 0.72f : 0.8f);
				}
				Panel(Middle - Wide, Middle + Wide, Low, High, Glass);
			}
		}
	}
}

int32 PlaceModels::NumGroundChunks(const FPlaceData& Data)
{
	return FMath::Max(1, FMath::DivideAndRoundUp(Data.Near.Num - 1, 20));
}

void PlaceModels::AddGround(FLowPoly& Out, const FPlaceData& Data, int32 ChunkRow, int32 ChunkColumn)
{
	using namespace PlaceModelsLocal;
	const FPlaceHeights& Heights = Data.Near;
	const int32 Cells = Heights.Num - 1;
	for (int32 Row = ChunkRow * 20; Row < FMath::Min(Cells, (ChunkRow + 1) * 20); ++Row)
	{
		for (int32 Column = ChunkColumn * 20; Column < FMath::Min(Cells, (ChunkColumn + 1) * 20); ++Column)
		{
			const int32 Cover = Data.Cover[Row * Cells + Column];
			const FVector A = HeightPoint(Heights, Row, Column), B = HeightPoint(Heights, Row + 1, Column), C = HeightPoint(Heights, Row + 1, Column + 1), D = HeightPoint(Heights, Row, Column + 1);
			Out.AddTri(A, B, C, PaintGround(Data, Cover, A, B, C));
			Out.AddTri(A, C, D, PaintGround(Data, Cover, A, C, D));
		}
	}
}

void PlaceModels::AddHills(FLowPoly& Out, const FPlaceData& Data)
{
	using namespace PlaceModelsLocal;
	const FPlaceHeights& Heights = Data.Far;
	const auto Cover = [&](const FVector& At)
	{
		const float Patch = FMath::PerlinNoise2D(FVector2D(At.X, At.Y) / 90000.0);
		switch (Data.Biome)
		{
		case EPlaceBiome::Jungle:
			return Patch < 0.3f ? 2 : 1;
		case EPlaceBiome::Temperate:
			return Patch < 0.05f ? 2 : Patch < 0.3f ? 1 : 3;
		default:
			return 0;
		}
	};
	for (int32 Row = 0; Row < Heights.Num - 1; ++Row)
	{
		for (int32 Column = 0; Column < Heights.Num - 1; ++Column)
		{
			const FVector A = HeightPoint(Heights, Row, Column), B = HeightPoint(Heights, Row + 1, Column), C = HeightPoint(Heights, Row + 1, Column + 1), D = HeightPoint(Heights, Row, Column + 1);
			const FVector Middle = (A + C) * 0.5;
			if (FMath::Max(FMath::Abs(Middle.X), FMath::Abs(Middle.Y)) < Data.Near.Half)
			{
				continue;
			}
			const int32 Kind = Cover(Middle);
			Out.AddTri(A, B, C, PaintGround(Data, Kind, A, B, C));
			Out.AddTri(A, C, D, PaintGround(Data, Kind, A, C, D));
		}
	}
	// The rim goes on level, out into the haze
	const auto Outward = [&](const FVector& Point) { return FVector(Point.X * 4.0, Point.Y * 4.0, Point.Z); };
	const int32 Last = Heights.Num - 1;
	for (int32 At = 0; At < Last; ++At)
	{
		const FVector Pairs[4][2] = {
			{HeightPoint(Heights, 0, At), HeightPoint(Heights, 0, At + 1)}, {HeightPoint(Heights, Last, At + 1), HeightPoint(Heights, Last, At)},
			{HeightPoint(Heights, At + 1, 0), HeightPoint(Heights, At, 0)}, {HeightPoint(Heights, At, Last), HeightPoint(Heights, At + 1, Last)}};
		for (const FVector (&Pair)[2] : Pairs)
		{
			const FVector A = Pair[0], B = Pair[1], C = Outward(B), D = Outward(A);
			const FLinearColor Color = PaintGround(Data, Cover(A), A, A + FVector(1.0, 0.0, 0.0), A + FVector(0.0, 1.0, 0.0));
			// Either way round, it has to look up
			if (FVector::CrossProduct(B - A, C - A).Z > 0.0)
			{
				Out.AddQuad(A, B, C, D, Color);
			}
			else
			{
				Out.AddQuad(D, C, B, A, Color);
			}
		}
	}
}

void PlaceModels::AddSea(FLowPoly& Out, const FPlaceData& Data)
{
	const double Half = Data.Far.Half;
	const int32 Squares = 24;
	const double Step = Half * 2.0 / Squares;
	const auto Patch = [&](double X0, double Y0, double X1, double Y1, double Shade)
	{
		Out.AddQuad(FVector(X0, Y0, Data.Sea), FVector(X1, Y0, Data.Sea), FVector(X1, Y1, Data.Sea), FVector(X0, Y1, Data.Sea),
			PlaceModelsLocal::Shade(Data.Biome == EPlaceBiome::Snow ? FLinearColor(0.025f, 0.065f, 0.1f) : FLinearColor(0.02f, 0.115f, 0.17f), Shade));
	};
	FRandomStream Random(11);
	for (int32 Row = 0; Row < Squares; ++Row)
	{
		for (int32 Column = 0; Column < Squares; ++Column)
		{
			Patch(Row * Step - Half, Column * Step - Half, (Row + 1) * Step - Half, (Column + 1) * Step - Half, Random.FRandRange(0.94, 1.06));
		}
	}
	const double Rim = Half * 4.0;
	Patch(Half, -Rim, Rim, Rim, 1.0);
	Patch(-Rim, -Rim, -Half, Rim, 1.0);
	Patch(-Half, Half, Half, Rim, 1.0);
	Patch(-Half, -Rim, Half, -Half, 1.0);
}

void PlaceModels::AddRoads(TArray<FLowPoly>& Out, int32 Parts, const FPlaceData& Data)
{
	using namespace PlaceModelsLocal;
	const double Half = Data.Near.Half;
	const double AboveSea = Data.bSea ? Data.Sea + 40.0 : -UE_DOUBLE_BIG_NUMBER;
	const auto PartAt = [&](const FVector2D& Where) -> FLowPoly&
	{
		const int32 Row = FMath::Clamp(FMath::FloorToInt32((Where.X + Half) / (Half * 2.0) * Parts), 0, Parts - 1), Column = FMath::Clamp(FMath::FloorToInt32((Where.Y + Half) / (Half * 2.0) * Parts), 0, Parts - 1);
		return Out[Row * Parts + Column];
	};

	const FLinearColor River = Data.Biome == EPlaceBiome::Snow ? FLinearColor(0.09f, 0.16f, 0.21f) : Data.Biome == EPlaceBiome::Desert ? FLinearColor(0.06f, 0.14f, 0.15f) : FLinearColor(0.04f, 0.12f, 0.13f);
	for (int32 Index = 0; Index + 2 < Data.Water.Num(); Index += 3)
	{
		const FVector2D Triangle[3] = {Data.Water[Index], Data.Water[Index + 1], Data.Water[Index + 2]};
		Drape(PartAt((Triangle[0] + Triangle[1] + Triangle[2]) / 3.0), Data, Triangle, 5.0, River, -UE_DOUBLE_BIG_NUMBER);
	}

	FLinearColor Paints[3] = {FLinearColor(0.25f, 0.2f, 0.14f), FLinearColor(0.085f, 0.08f, 0.078f), FLinearColor(0.052f, 0.052f, 0.056f)};
	if (Data.Biome == EPlaceBiome::Desert)
	{
		Paints[0] = FLinearColor(0.35f, 0.24f, 0.14f);
		Paints[1] = FLinearColor(0.14f, 0.11f, 0.09f);
	}
	else if (Data.Biome == EPlaceBiome::Snow)
	{
		Paints[0] = FLinearColor(0.4f, 0.43f, 0.47f);
		Paints[1] = FLinearColor(0.17f, 0.18f, 0.2f);
	}
	const double Lifts[3] = {8.0, 11.0, 14.0};
	for (const FPlaceRoad& Road : Data.Roads)
	{
		const int32 Count = Road.Points.Num();
		TArray<FVector2D> Directions, Sides;
		for (int32 Index = 0; Index + 1 < Count; ++Index)
		{
			Directions.Add((Road.Points[Index + 1] - Road.Points[Index]).GetSafeNormal());
		}
		// Which way is left at each point, longer in bends so that the edges stay parallel
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D In = Directions[FMath::Max(Index - 1, 0)], Next = Directions[FMath::Min(Index, Count - 2)];
			const FVector2D Left(-In.Y, In.X), Both = Left + FVector2D(-Next.Y, Next.X);
			const double Bend = FVector2D::DotProduct(Both, Left);
			Sides.Add((Bend > 0.6 ? Both / Bend : Left) * Road.Width * 0.5);
		}
		for (int32 Index = 0; Index + 1 < Count; ++Index)
		{
			FVector2D A = Road.Points[Index], B = Road.Points[Index + 1];
			// The ends reach into the crossing
			A -= Index == 0 ? Directions[Index] * Road.Width * 0.3 : FVector2D::ZeroVector;
			B += Index + 2 == Count ? Directions[Index] * Road.Width * 0.3 : FVector2D::ZeroVector;
			const FVector2D SideA = Sides[Index], SideB = Sides[Index + 1];
			const double Length = FVector2D::Distance(A, B);
			const int32 Pieces = FMath::Max(1, FMath::CeilToInt32(Length / 6000.0));
			for (int32 Piece = 0; Piece < Pieces; ++Piece)
			{
				const double T0 = static_cast<double>(Piece) / Pieces, T1 = static_cast<double>(Piece + 1) / Pieces;
				const FVector2D P = FMath::Lerp(A, B, T0), Q = FMath::Lerp(A, B, T1), SideP = FMath::Lerp(SideA, SideB, T0), SideQ = FMath::Lerp(SideA, SideB, T1);
				const FVector2D Quad[4] = {P - SideP, Q - SideQ, Q + SideQ, P + SideP};
				Drape(PartAt((P + Q) * 0.5), Data, Quad, Lifts[Road.Class], Paints[Road.Class], AboveSea);
			}
			if (Road.Class == 2)
			{
				const FVector2D Left(-Directions[Index].Y * 11.0, Directions[Index].X * 11.0);
				for (double At = 450.0; At + 750.0 < Length; At += 1100.0)
				{
					const FVector2D P = A + Directions[Index] * At, Q = P + Directions[Index] * 330.0;
					const FVector2D Quad[4] = {P - Left, Q - Left, Q + Left, P + Left};
					Drape(PartAt(P), Data, Quad, 17.0, FLinearColor(0.5f, 0.48f, 0.42f), AboveSea);
				}
			}
		}
	}
}

void PlaceModels::AddHouse(FLowPoly& Out, const FPlaceData& Data, const FPlaceHouse& House)
{
	using namespace PlaceModelsLocal;
	FRandomStream Random(House.Seed);
	FHousePaint Paint = HousePaint(Data.Biome, House.Kind, Random);
	if (House.Damage == EPlaceDamage::Rubble)
	{
		AddRubble(Out, House, Paint, Random);
		return;
	}
	const bool bRuin = House.Damage == EPlaceDamage::Ruin;
	if (House.Damage != EPlaceDamage::Whole)
	{
		const double Dark = bRuin ? 0.3 : 0.5;
		Paint.Wall = Shade(Paint.Wall, Dark);
		Paint.Roof = Shade(Paint.Roof, Dark);
	}

	const int32 Corners = House.Foot.Num();
	const double Height = House.Top - House.Ground;
	int32 First = 0;
	const bool bCanPitch = CanHavePitchedRoof(House, Data.Biome, First);
	const bool bPitched = bCanPitch && !bRuin;
	const bool bParapet = !bCanPitch && House.Area > 28.0 && (House.Kind == EPlaceHouse::House || House.Kind == EPlaceHouse::Public || House.Kind == EPlaceHouse::Religious) && Data.Biome != EPlaceBiome::Snow;
	const double RoofZ = bRuin ? House.Ground + Height * 0.35 : House.Top;
	const double Rim = bParapet ? Random.FRandRange(45.0, 75.0) : House.Kind == EPlaceHouse::Tank ? 35.0 : 0.0;

	TArray<double, TInlineAllocator<16>> Tops;
	for (int32 Corner = 0; Corner < Corners; ++Corner)
	{
		// Bitten off
		Tops.Add(bRuin ? House.Ground + Height * Random.FRandRange(0.42, 1.0) : House.Top + Rim);
	}

	// Walls
	double LongestSide = 0.0;
	int32 Longest = 0;
	double Around = 0.0;
	for (int32 Corner = 0; Corner < Corners; ++Corner)
	{
		const int32 Next = (Corner + 1) % Corners;
		const FVector2D& A = House.Foot[Corner];
		const FVector2D& B = House.Foot[Next];
		Out.AddQuad(FVector(A, House.Base - 50.0), FVector(B, House.Base - 50.0), FVector(B, Tops[Next]), FVector(A, Tops[Corner]), Paint.Wall);
		if (bRuin || Rim > 0.0)
		{
			// The inside of the same wall
			Out.AddQuad(FVector(B, RoofZ), FVector(A, RoofZ), FVector(A, Tops[Corner]), FVector(B, Tops[Next]), Shade(Paint.Wall, 0.7));
		}
		const double Length = FVector2D::Distance(A, B);
		Around += Length;
		if (Length > LongestSide)
		{
			LongestSide = Length;
			Longest = Corner;
		}
	}

	// Roof
	if (bPitched)
	{
		const FVector2D P0 = House.Foot[First], P1 = House.Foot[(First + 1) % 4], P2 = House.Foot[(First + 2) % 4], P3 = House.Foot[(First + 3) % 4];
		const double Deep = FVector2D::Distance(P1, P2);
		const double Rise = Deep * (Data.Biome == EPlaceBiome::Snow ? 0.42 : Data.Biome == EPlaceBiome::Jungle ? 0.26 : 0.36);
		const FVector2D Along = ((P1 - P0) + (P2 - P3)).GetSafeNormal(), Right = ((P0 - P3) + (P1 - P2)).GetSafeNormal();
		const FVector2D RidgeB = (P1 + P2) * 0.5, RidgeA = (P3 + P0) * 0.5;
		const double Eave = 38.0, EaveZ = House.Top - Eave * Rise * 2.0 / Deep + 4.0, RidgeZ = House.Top + Rise + 4.0;
		Out.AddTri(FVector(P1, House.Top), FVector(P2, House.Top), FVector(RidgeB, House.Top + Rise), Paint.Wall);
		Out.AddTri(FVector(P3, House.Top), FVector(P0, House.Top), FVector(RidgeA, House.Top + Rise), Paint.Wall);
		const FVector TopA(RidgeA - Along * Eave, RidgeZ), TopB(RidgeB + Along * Eave, RidgeZ);
		Out.AddQuad(FVector(P0 - Along * Eave + Right * Eave, EaveZ), FVector(P1 + Along * Eave + Right * Eave, EaveZ), TopB, TopA, Paint.Roof);
		Out.AddQuad(FVector(P2 + Along * Eave - Right * Eave, EaveZ), FVector(P3 - Along * Eave - Right * Eave, EaveZ), TopA, TopB, Shade(Paint.Roof, 0.88));
		if (House.Kind == EPlaceHouse::House && House.Area > 45.0 && Data.Biome != EPlaceBiome::Jungle && Random.FRand() < 0.6f)
		{
			Out.AddBox(FVector(FMath::Lerp(RidgeA, RidgeB, 0.3), RidgeZ + 25.0), FVector(65.0, 65.0, 150.0), Shade(FLinearColor(0.25f, 0.13f, 0.1f), House.Damage == EPlaceDamage::Whole ? 1.0 : 0.4), FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)), 0.0));
		}
	}
	else
	{
		const FLinearColor Color = bRuin ? FLinearColor(0.02f, 0.017f, 0.015f) : Paint.Roof;
		for (const UE::Geometry::FIndex3i& Triangle : House.Triangles)
		{
			Out.AddTri(FVector(House.Foot[Triangle.A], RoofZ), FVector(House.Foot[Triangle.B], RoofZ), FVector(House.Foot[Triangle.C], RoofZ), Color);
		}
	}

	const bool bLivedIn = House.Kind == EPlaceHouse::House || House.Kind == EPlaceHouse::Public || House.Kind == EPlaceHouse::Industrial || House.Kind == EPlaceHouse::Religious;
	if (bLivedIn && !bRuin)
	{
		// Only so many, or the big blocks cost too much
		const double Wanted = Around / 340.0 * FMath::Max(1.0, FMath::Floor(Height / 300.0)), Most = House.Kind == EPlaceHouse::House ? 9.0 : 30.0;
		const double Chance = FMath::Min(0.85, Most / FMath::Max(Wanted, 1.0));
		for (int32 Corner = 0; Corner < Corners; ++Corner)
		{
			AddOpenings(Out, Data, House, Paint, House.Foot[Corner], House.Foot[(Corner + 1) % Corners], Corner == Longest, Chance, Random);
		}
	}

	const FVector2D LongAlong = (House.Foot[(Longest + 1) % Corners] - House.Foot[Longest]).GetSafeNormal();
	const double Turn = FMath::RadiansToDegrees(FMath::Atan2(LongAlong.Y, LongAlong.X));
	if (!bPitched && !bRuin && bLivedIn && House.Area > 45.0)
	{
		// Things on the roof
		const int32 Things = House.Kind == EPlaceHouse::House ? Random.RandHelper(3) : FMath::Clamp(static_cast<int32>(House.Area / 160.0), 1, 5);
		for (int32 Thing = 0; Thing < Things; ++Thing)
		{
			const UE::Geometry::FIndex3i& Triangle = House.Triangles[Random.RandHelper(House.Triangles.Num())];
			const FVector2D Middle = (House.Foot[Triangle.A] + House.Foot[Triangle.B] + House.Foot[Triangle.C]) / 3.0;
			// Stairs to the roof, or a tank or a fan
			const bool bStairs = Thing == 0 && House.Kind != EPlaceHouse::Industrial && Data.Biome == EPlaceBiome::Desert;
			const FVector Size = bStairs ? FVector(260.0, 220.0, 210.0) : FVector(Random.FRandRange(90.0, 170.0), Random.FRandRange(80.0, 130.0), Random.FRandRange(60.0, 120.0));
			if (House.DistanceSquaredToEdge(Middle) > FMath::Square(Size.X * 0.6))
			{
				Out.AddBox(FVector(Middle, RoofZ + Size.Z * 0.5 - 2.0), Size, bStairs ? Shade(Paint.Wall, 1.08) : FLinearColor(0.35f, 0.36f, 0.37f), FRotator(0.0, Turn, 0.0));
			}
		}
	}
	if (House.Kind == EPlaceHouse::Religious && House.Area > 60.0)
	{
		// A minaret or a steeple in the first corner
		const FVector2D Corner = House.Foot[0] + (House.Middle - House.Foot[0]).GetSafeNormal() * 260.0;
		const double Tip = bRuin ? House.Top : House.Top + 900.0;
		const FLinearColor Color = Shade(Paint.Wall, 1.05);
		Out.AddBox(FVector(Corner, (House.Base + Tip) * 0.5), FVector(360.0, 360.0, Tip - House.Base), Color, FRotator(0.0, Turn, 0.0));
		if (!bRuin)
		{
			if (Data.Biome == EPlaceBiome::Desert)
			{
				Out.AddBox(FVector(Corner, Tip + 25.0), FVector(440.0, 440.0, 50.0), Shade(Color, 0.8), FRotator(0.0, Turn, 0.0));
				Out.AddBox(FVector(Corner, Tip + 170.0), FVector(190.0, 190.0, 240.0), Color, FRotator(0.0, Turn, 0.0));
			}
			else
			{
				Out.AddBar(FVector(Corner, Tip), FVector(Corner, Tip + 600.0), 270.0, 0.0, Paint.Roof, 4);
			}
		}
	}
	if (House.Kind == EPlaceHouse::Tank && !bRuin)
	{
		// A painted band
		for (int32 Corner = 0; Corner < Corners; ++Corner)
		{
			const FVector2D A = House.Middle + (House.Foot[Corner] - House.Middle) * 1.008, B = House.Middle + (House.Foot[(Corner + 1) % Corners] - House.Middle) * 1.008;
			Out.AddQuad(FVector(A, House.Top - 160.0), FVector(B, House.Top - 160.0), FVector(B, House.Top - 80.0), FVector(A, House.Top - 80.0), Paint.Trim);
		}
	}
}

void PlaceModels::AddCrater(FLowPoly& Out, const FPlaceData& Data, const FVector2D& Where, double Radius, int32 Seed)
{
	FRandomStream Random(Seed);
	const double LowestZ = Data.bSea ? Data.Sea - 100.0 : -UE_DOUBLE_BIG_NUMBER;
	for (int32 Ring = 0; Ring < 2; ++Ring)
	{
		// The scorched rim, then the hole
		const int32 Points = 9;
		FVector2D Rim[Points];
		for (int32 Point = 0; Point < Points; ++Point)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Point / Points, Far = Radius * (Ring == 0 ? 1.0 : 0.55) * Random.FRandRange(0.75, 1.1);
			Rim[Point] = Where + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Far;
		}
		for (int32 Point = 0; Point < Points; ++Point)
		{
			const FVector2D Slice[3] = {Where, Rim[Point], Rim[(Point + 1) % Points]};
			PlaceModelsLocal::Drape(Out, Data, Slice, Ring == 0 ? 20.0 : 23.0, Ring == 0 ? FLinearColor(0.045f, 0.035f, 0.028f) : FLinearColor(0.012f, 0.01f, 0.009f), LowestZ);
		}
	}
}

UStaticMesh* PlaceModels::GetTree(EPlaceBiome Biome, int32 Kind)
{
	const FName Name(*FString::Printf(TEXT("PlaceTree_%d_%d"), static_cast<int32>(Biome), Kind));
	return LowPoly::GetMesh(Name, [Biome, Kind](FLowPoly& Model)
	{
		const FLinearColor Bark(0.13f, 0.075f, 0.04f);
		const bool bSnow = Biome == EPlaceBiome::Snow;
		if (Kind == 3)
		{
			Model.AddBall(FVector(0.0, 0.0, 30.0), FVector(120.0, 90.0, 85.0), bSnow ? FLinearColor(0.23f, 0.23f, 0.24f) : FLinearColor(0.28f, 0.25f, 0.21f), 0.3, 5);
		}
		else if (Kind == 2)
		{
			Model.AddBall(FVector(0.0, 0.0, 55.0), FVector(105.0, 95.0, 80.0), bSnow ? FLinearColor(0.28f, 0.27f, 0.18f) : Biome == EPlaceBiome::Desert ? FLinearColor(0.17f, 0.19f, 0.08f) : FLinearColor(0.08f, 0.16f, 0.045f), 0.25, 8);
		}
		else if (Kind == 1 && (Biome == EPlaceBiome::Desert || Biome == EPlaceBiome::Jungle))
		{
			// Palm
			const FVector Crown(70.0, 0.0, 720.0);
			Model.AddBar(FVector(0.0, 0.0, -30.0), Crown, 24.0, 14.0, FLinearColor(0.2f, 0.13f, 0.07f), 4);
			for (int32 Leaf = 0; Leaf < 7; ++Leaf)
			{
				const double Angle = UE_DOUBLE_TWO_PI * Leaf / 7.0;
				const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0), Side(-Out.Y * 48.0, Out.X * 48.0, 0.0);
				const FVector Knee = Crown + Out * 170.0 + FVector(0.0, 0.0, 45.0), Tip = Crown + Out * 330.0 - FVector(0.0, 0.0, 90.0);
				const FLinearColor Color = Leaf % 2 ? FLinearColor(0.09f, 0.19f, 0.045f) : FLinearColor(0.12f, 0.23f, 0.06f);
				Model.AddTri(Crown, Knee - Side, Knee + Side, Color);
				Model.AddTri(Tip, Knee + Side, Knee - Side, Color);
			}
		}
		else if (Kind == 1 || bSnow)
		{
			// Fir
			const FLinearColor Needles(0.035f, 0.1f, 0.045f), Tip = bSnow ? FLinearColor(0.6f, 0.66f, 0.72f) : FLinearColor(0.05f, 0.13f, 0.055f);
			Model.AddBar(FVector(0.0, 0.0, -30.0), FVector(0.0, 0.0, 200.0), 24.0, 20.0, Bark, 4);
			Model.AddBar(FVector(0.0, 0.0, 130.0), FVector(0.0, 0.0, 560.0), 210.0, 0.0, Needles, 6);
			Model.AddBar(FVector(0.0, 0.0, 400.0), FVector(0.0, 0.0, 860.0), 145.0, 0.0, Tip, 6);
		}
		else
		{
			const bool bWild = Biome == EPlaceBiome::Jungle;
			const FLinearColor Leaves = bWild ? FLinearColor(0.055f, 0.15f, 0.035f) : Biome == EPlaceBiome::Desert ? FLinearColor(0.14f, 0.19f, 0.07f) : FLinearColor(0.1f, 0.2f, 0.05f);
			const double Tall = bWild ? 620.0 : 430.0;
			Model.AddBar(FVector(0.0, 0.0, -30.0), FVector(0.0, 0.0, Tall), 30.0, 18.0, Bark, 4);
			Model.AddBall(FVector(0.0, 0.0, Tall + 60.0), FVector(bWild ? 330.0 : 230.0, bWild ? 300.0 : 220.0, bWild ? 170.0 : 200.0), Leaves, 0.18, 3);
			Model.AddBall(FVector(110.0, -80.0, Tall + 190.0), FVector(180.0, 170.0, 130.0), PlaceModelsLocal::Shade(Leaves, 1.3), 0.18, 4);
		}
	});
}

UStaticMesh* PlaceModels::GetCar(int32 Model)
{
	const FName Name(*FString::Printf(TEXT("PlaceCar_%d"), Model));
	return LowPoly::GetMesh(Name, [Model](FLowPoly& Car)
	{
		static const FLinearColor Paints[4] = {{0.5f, 0.49f, 0.46f}, {0.36f, 0.05f, 0.035f}, {0.05f, 0.12f, 0.24f}, {0.4f, 0.31f, 0.14f}};
		const FLinearColor Paint = Paints[FMath::Clamp(Model, 0, 3)], Glass(0.03f, 0.04f, 0.05f), Tyre(0.015f, 0.015f, 0.015f);
		const bool bVan = Model == 3;
		Car.AddBox(FVector(0.0, 0.0, 65.0), FVector(430.0, 180.0, 65.0), Paint);
		Car.AddBox(FVector(bVan ? -40.0 : -20.0, 0.0, 122.0), FVector(bVan ? 330.0 : 210.0, 165.0, 55.0), Glass);
		Car.AddBox(FVector(bVan ? -40.0 : -20.0, 0.0, 154.0), FVector(bVan ? 320.0 : 190.0, 160.0, 12.0), Paint);
		for (int32 Wheel = 0; Wheel < 4; ++Wheel)
		{
			Car.AddBox(FVector(Wheel & 1 ? 135.0 : -135.0, Wheel & 2 ? 85.0 : -85.0, 32.0), FVector(66.0, 26.0, 64.0), Tyre);
		}
	});
}

UStaticMesh* PlaceModels::GetWreck()
{
	return LowPoly::GetMesh(TEXT("PlaceCarWreck"), [](FLowPoly& Car)
	{
		const FLinearColor Burnt(0.025f, 0.02f, 0.018f), Rust(0.09f, 0.04f, 0.022f);
		Car.AddBox(FVector(0.0, 0.0, 42.0), FVector(420.0, 178.0, 55.0), Burnt, FRotator(4.0, 0.0, 5.0));
		Car.AddBox(FVector(-30.0, 8.0, 84.0), FVector(190.0, 150.0, 34.0), Rust, FRotator(-7.0, 6.0, 9.0));
		Car.AddBox(FVector(250.0, 120.0, 16.0), FVector(120.0, 90.0, 10.0), Rust, FRotator(8.0, 35.0, 0.0));
	});
}
