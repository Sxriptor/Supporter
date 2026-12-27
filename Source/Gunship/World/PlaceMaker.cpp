#include "World/PlaceMaker.h"

#include "Algo/Reverse.h"
#include "Dom/JsonObject.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Internationalization/Regex.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/PlaceData.h"

// Metres here, X = north, Y = east, the address at 0,0. The file has outlines in decimetres and heights in centimetres.
namespace PlaceMakerLocal
{
	using FLine = TArray<FVector2D>;

	static constexpr double MetresPerDegree = 111320.0;
	static constexpr double Half = 800.0;
	static constexpr double NearHalf = 1200.0;
	static constexpr double NearStep = 20.0;
	static constexpr double FarHalf = 9600.0;
	static constexpr double FarStep = 200.0;
	static constexpr int32 MostHouses = 4500;
	static constexpr int32 MostTrees = 36000;
	/** The same numbers as COVER in Tools/Places/lib.js. */
	enum ECover : uint8 { Ground, Grass, Forest, Farm, Sand, Rock, Yard };

	static double Smooth(double A, double B, double V)
	{
		const double T = FMath::Clamp((V - A) / (B - A), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	// ---- Outlines and lines

	static double Area(const FLine& P)
	{
		double Sum = 0.0;
		for (int32 I = 0; I < P.Num(); ++I)
		{
			Sum += FVector2D::CrossProduct(P[I], P[(I + 1) % P.Num()]);
		}
		return Sum * 0.5;
	}

	static bool Inside(const FLine& P, const FVector2D& At)
	{
		bool bOdd = false;
		for (int32 I = 0, J = P.Num() - 1; I < P.Num(); J = I++)
		{
			if ((P[I].Y > At.Y) != (P[J].Y > At.Y) && At.X < (P[J].X - P[I].X) * (At.Y - P[I].Y) / (P[J].Y - P[I].Y) + P[I].X)
			{
				bOdd = !bOdd;
			}
		}
		return bOdd;
	}

	static double ToSegment(const FVector2D& At, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D Along = B - A;
		const double Length = Along.SizeSquared();
		const double T = Length > 0.0 ? FMath::Clamp(FVector2D::DotProduct(At - A, Along) / Length, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(At, A + Along * T);
	}

	/** Fewer points, none farther off than this. */
	static FLine Thin(TConstArrayView<FVector2D> P, double Tolerance)
	{
		if (P.Num() < 3)
		{
			return FLine(P);
		}
		double Far = 0.0;
		int32 At = 0;
		for (int32 I = 1; I < P.Num() - 1; ++I)
		{
			const double Off = ToSegment(P[I], P[0], P.Last());
			if (Off > Far)
			{
				Far = Off;
				At = I;
			}
		}
		if (Far <= Tolerance)
		{
			return {P[0], P.Last()};
		}
		FLine Out = Thin(P.Left(At + 1), Tolerance);
		Out.Pop();
		Out.Append(Thin(P.RightChop(At), Tolerance));
		return Out;
	}

	/** Closed, few corners, counter-clockwise. False if nothing is left. */
	static bool Outline(FLine P, double Tolerance, int32 Most, FLine& Out)
	{
		if (P.Num() > 1 && FVector2D::Distance(P[0], P.Last()) < 0.3)
		{
			P.Pop();
		}
		if (P.Num() < 3)
		{
			return false;
		}
		FVector2D Middle = FVector2D::ZeroVector;
		for (const FVector2D& Point : P)
		{
			Middle += Point / P.Num();
		}
		// The corner farthest from the middle always stays
		int32 First = 0;
		for (int32 I = 1; I < P.Num(); ++I)
		{
			if (FVector2D::Distance(P[I], Middle) > FVector2D::Distance(P[First], Middle))
			{
				First = I;
			}
		}
		FLine Turned;
		for (int32 I = 0; I < P.Num(); ++I)
		{
			Turned.Add(P[(First + I) % P.Num()]);
		}
		int32 Opposite = 0;
		for (int32 I = 1; I < Turned.Num(); ++I)
		{
			if (FVector2D::Distance(Turned[I], Turned[0]) > FVector2D::Distance(Turned[Opposite], Turned[0]))
			{
				Opposite = I;
			}
		}
		if (Opposite == 0)
		{
			return false;
		}
		Turned.Add(FVector2D(Turned[0]));
		const TConstArrayView<FVector2D> All(Turned);
		do
		{
			Out = Thin(All.Left(Opposite + 1), Tolerance);
			Out.Pop();
			Out.Append(Thin(All.RightChop(Opposite), Tolerance));
			Out.Pop();
			Tolerance *= 1.5;
		} while (Out.Num() > Most);
		if (Out.Num() < 3 || FMath::Abs(Area(Out)) < 1.0)
		{
			return false;
		}
		if (Area(Out) < 0.0)
		{
			Algo::Reverse(Out);
		}
		return true;
	}

	/** The part of an outline inside a square. */
	static bool Cut(FLine& P, double H)
	{
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const auto Room = [Side, H](const FVector2D& Q) { return Side == 0 ? Q.X + H : Side == 1 ? H - Q.X : Side == 2 ? Q.Y + H : H - Q.Y; };
			FLine Out;
			for (int32 I = 0; I < P.Num(); ++I)
			{
				const FVector2D &A = P[I], &B = P[(I + 1) % P.Num()];
				const double Da = Room(A), Db = Room(B);
				if (Da >= 0.0)
				{
					Out.Add(A);
				}
				if ((Da >= 0.0) != (Db >= 0.0))
				{
					Out.Add(A + (B - A) * (Da / (Da - Db)));
				}
			}
			P = MoveTemp(Out);
			if (P.Num() < 3)
			{
				return false;
			}
		}
		return true;
	}

	static bool Crosses(const FVector2D& A, const FVector2D& B, const FLine& P)
	{
		for (int32 I = 0; I < P.Num(); ++I)
		{
			const FVector2D &C = P[I], &D = P[(I + 1) % P.Num()];
			// Those that begin or end where the line does only touch it
			if (C.Equals(A) || D.Equals(A) || C.Equals(B) || D.Equals(B))
			{
				continue;
			}
			if (FVector2D::CrossProduct(B - A, C - A) * FVector2D::CrossProduct(B - A, D - A) <= 0.0 && FVector2D::CrossProduct(D - C, A - C) * FVector2D::CrossProduct(D - C, B - C) <= 0.0)
			{
				return true;
			}
		}
		return false;
	}

	/** Takes a hole out of an outline that has only one line around it: a slit as wide as a hand leads to the hole. Both counter-clockwise. */
	static bool Punch(FLine& P, const FLine& Hole)
	{
		double Best = 1.e18;
		int32 From = INDEX_NONE, To = INDEX_NONE;
		for (int32 I = 0; I < P.Num(); ++I)
		{
			for (int32 J = 0; J < Hole.Num(); ++J)
			{
				const double Way = FVector2D::DistSquared(P[I], Hole[J]);
				if (Way < Best && !Crosses(P[I], Hole[J], P) && !Crosses(P[I], Hole[J], Hole))
				{
					Best = Way;
					From = I;
					To = J;
				}
			}
		}
		if (From == INDEX_NONE)
		{
			return false;
		}
		const FVector2D Start = P[From], Next = P[(From + 1) % P.Num()];
		const FVector2D In = Hole[To], Last = Hole[(To + 1) % Hole.Num()];
		FLine Way;
		// Round the hole the other way, and back beside the slit
		for (int32 K = 0; K < Hole.Num(); ++K)
		{
			Way.Add(Hole[(To - K + Hole.Num()) % Hole.Num()]);
		}
		Way.Add(In + (Last - In).GetSafeNormal() * FMath::Min(0.3, FVector2D::Distance(In, Last) * 0.4));
		Way.Add(Start + (Next - Start).GetSafeNormal() * FMath::Min(0.3, FVector2D::Distance(Start, Next) * 0.4));
		P.Insert(Way, From + 1);
		return true;
	}

	/** Pieces of a line inside a square. */
	static TArray<FLine> CutLine(const FLine& P, double H)
	{
		TArray<FLine> Out;
		bool bOpen = false;
		for (int32 I = 1; I < P.Num(); ++I)
		{
			const FVector2D &A = P[I - 1], &B = P[I];
			double T0 = 0.0, T1 = 1.0;
			const double Sides[4][2] = {{A.X + H, B.X - A.X}, {H - A.X, A.X - B.X}, {A.Y + H, B.Y - A.Y}, {H - A.Y, A.Y - B.Y}};
			for (const double* Side : Sides)
			{
				if (FMath::Abs(Side[1]) < 1.e-9)
				{
					T1 = Side[0] < 0.0 ? -1.0 : T1;
				}
				else if (Side[1] > 0.0)
				{
					T0 = FMath::Max(T0, -Side[0] / Side[1]);
				}
				else
				{
					T1 = FMath::Min(T1, -Side[0] / Side[1]);
				}
			}
			if (T0 >= T1)
			{
				bOpen = false;
				continue;
			}
			if (!bOpen || T0 > 0.0)
			{
				Out.AddDefaulted_GetRef().Add(A + (B - A) * T0);
				bOpen = true;
			}
			Out.Last().Add(A + (B - A) * T1);
			bOpen = T1 >= 1.0;
		}
		return Out;
	}

	// ---- Heights

	struct FGrid
	{
		double Reach, Step;
		int32 Num;
		TArray<double> Z;

		FGrid(double InReach, double InStep, TFunctionRef<double(double, double)> Height) : Reach(InReach), Step(InStep), Num(FMath::RoundToInt32(InReach * 2.0 / InStep) + 1)
		{
			Z.SetNumUninitialized(Num * Num);
			for (int32 I = 0; I < Num; ++I)
			{
				for (int32 J = 0; J < Num; ++J)
				{
					Z[I * Num + J] = Height(At(I), At(J));
				}
			}
		}
		double At(int32 I) const { return -Reach + I * Step; }
		double Sample(double X, double Y) const
		{
			const double U = FMath::Clamp((X + Reach) / Step, 0.0, Num - 1.000001), V = FMath::Clamp((Y + Reach) / Step, 0.0, Num - 1.000001);
			const int32 I = FMath::FloorToInt32(U), J = FMath::FloorToInt32(V), Index = I * Num + J;
			return FMath::Lerp(FMath::Lerp(Z[Index], Z[Index + 1], V - J), FMath::Lerp(Z[Index + Num], Z[Index + Num + 1], V - J), U - I);
		}
		void Blur(double Sigma)
		{
			const int32 Wide = FMath::CeilToInt32(Sigma * 2.5 / Step);
			TArray<double> Weights;
			for (int32 D = -Wide; D <= Wide; ++D)
			{
				Weights.Add(FMath::Exp(-0.5 * FMath::Square(D * Step / Sigma)));
			}
			for (int32 Way = 0; Way < 2; ++Way)
			{
				const TArray<double> Old = Z;
				for (int32 I = 0; I < Num; ++I)
				{
					for (int32 J = 0; J < Num; ++J)
					{
						double Sum = 0.0, Weight = 0.0;
						for (int32 D = -Wide; D <= Wide; ++D)
						{
							const int32 Row = Way ? I + D : I, Column = Way ? J : J + D;
							if (Row >= 0 && Column >= 0 && Row < Num && Column < Num)
							{
								Sum += Old[Row * Num + Column] * Weights[D + Wide];
								Weight += Weights[D + Wide];
							}
						}
						Z[I * Num + J] = Sum / Weight;
					}
				}
			}
		}
	};

	/** Metres to a pixel at zoom 0. */
	static int32 ZoomFor(double Lat, double Want)
	{
		return FMath::Clamp(FMath::RoundToInt32(FMath::Log2(156543.03 * FMath::Cos(FMath::DegreesToRadians(Lat)) / Want)), 6, 14);
	}
	static FVector2D PixelAt(double Lat, double Lon, int32 Zoom)
	{
		const double N = FMath::Pow(2.0, static_cast<double>(Zoom)) * 256.0, T = FMath::Tan(FMath::DegreesToRadians(Lat));
		return FVector2D((Lon + 180.0) / 360.0 * N, (1.0 - FMath::Loge(T + FMath::Sqrt(T * T + 1.0)) / UE_DOUBLE_PI) * 0.5 * N);
	}
	static double LonMetres(double Lat)
	{
		return MetresPerDegree * FMath::Cos(FMath::DegreesToRadians(Lat));
	}
	struct FLayer { double Reach, Want; };
	static constexpr FLayer Fine = {NearHalf + 100.0, 14.0}, Coarse = {FarHalf + 200.0, 70.0};

	/** Height above the sea, from the tiles. */
	class FHeights
	{
	public:
		FHeights(const FPlaceOrder& Order, const FLayer& Layer) : Lat(Order.Lat), Lon(Order.Lon), Zoom(ZoomFor(Order.Lat, Layer.Want))
		{
			for (const TPair<FIntVector, TArray<uint8>>& Tile : Order.Tiles)
			{
				FImage Picture;
				if (Tile.Key.X == Zoom && FImageUtils::DecompressImage(Tile.Value.GetData(), Tile.Value.Num(), Picture) && Picture.SizeX == 256 && Picture.SizeY == 256)
				{
					Picture.ChangeFormat(ERawImageFormat::BGRA8, Picture.GammaSpace);
					Pictures.Add(FIntPoint(Tile.Key.Y, Tile.Key.Z), MoveTemp(Picture));
				}
			}
		}
		double operator()(double X, double Y) const
		{
			const FVector2D At = PixelAt(Lat + X / MetresPerDegree, Lon + Y / LonMetres(Lat), Zoom) - FVector2D(0.5);
			const int32 U = FMath::FloorToInt32(At.X), V = FMath::FloorToInt32(At.Y);
			return FMath::Lerp(FMath::Lerp(Pixel(U, V), Pixel(U + 1, V), At.X - U), FMath::Lerp(Pixel(U, V + 1), Pixel(U + 1, V + 1), At.X - U), At.Y - V);
		}

	private:
		double Pixel(int32 U, int32 V) const
		{
			const FImage* Picture = Pictures.Find(FIntPoint(U >> 8, V >> 8));
			if (!Picture)
			{
				return 0.0;
			}
			const FColor Color = Picture->AsBGRA8()[(V & 255) * 256 + (U & 255)];
			return Color.R * 256.0 + Color.G + Color.B / 256.0 - 32768.0;
		}
		double Lat, Lon;
		int32 Zoom;
		TMap<FIntPoint, FImage> Pictures;
	};

	// ---- What stands where, in squares of 2 m

	class FTaken
	{
	public:
		FTaken() { Map.Init(0, Num * Num); }
		uint8 Get(const FVector2D& At) const
		{
			const int32 Index = IndexAt(At);
			return Index < 0 ? 0 : Map[Index];
		}
		void Fill(const FLine& P, uint8 Value, double Grow)
		{
			const FBox2D Box = FBox2D(P).ExpandBy(Grow);
			for (double X = Box.Min.X; X <= Box.Max.X; X += 1.5)
			{
				for (double Y = Box.Min.Y; Y <= Box.Max.Y; Y += 1.5)
				{
					const FVector2D At(X, Y);
					const int32 Index = IndexAt(At);
					if (Index >= 0 && Map[Index] != Value && (Inside(P, At) || IsNear(P, At, Grow)))
					{
						Map[Index] = Value;
					}
				}
			}
		}
		void Line(const FLine& P, double Width, uint8 Value)
		{
			const double Side = Width * 0.5 + 0.5;
			for (int32 K = 1; K < P.Num(); ++K)
			{
				const FVector2D Way = P[K] - P[K - 1], Along = Way.GetSafeNormal(), Across(-Along.Y, Along.X);
				for (double D = 0.0; D <= Way.Size(); D += 1.5)
				{
					for (double S = -Side; S <= Side; S += 1.5)
					{
						const int32 Index = IndexAt(P[K - 1] + Along * D + Across * S);
						if (Index >= 0 && Map[Index] == 0)
						{
							Map[Index] = Value;
						}
					}
				}
			}
		}

	private:
		static constexpr int32 Num = static_cast<int32>(NearHalf);
		static bool IsNear(const FLine& P, const FVector2D& At, double Grow)
		{
			for (int32 K = 0; K < P.Num(); ++K)
			{
				if (ToSegment(At, P[K], P[(K + 1) % P.Num()]) < Grow)
				{
					return true;
				}
			}
			return false;
		}
		static int32 IndexAt(const FVector2D& At)
		{
			const int32 I = FMath::FloorToInt32((At.X + NearHalf) * 0.5), J = FMath::FloorToInt32((At.Y + NearHalf) * 0.5);
			return I < 0 || J < 0 || I >= Num || J >= Num ? -1 : I * Num + J;
		}
		TArray<uint8> Map;
	};

	// ---- The map

	struct FThing
	{
		bool bNode = false;
		int64 Id = 0;
		TMap<FString, FString> Tags;
		/** Open lines or closed rings, in metres. */
		TArray<FLine> Rings;
		/** Closed too: clearings in a wood, islands in a lake. */
		TArray<FLine> Holes;

		FString Tag(const TCHAR* Key) const
		{
			const FString* Found = Tags.Find(Key);
			return Found ? *Found : FString();
		}
		bool Has(const TCHAR* Key) const { return Tags.Contains(Key); }
	};

	static bool ReadLine(const TSharedPtr<FJsonObject>& From, const TFunctionRef<FVector2D(double, double)> Local, FLine& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
		if (!From->TryGetArrayField(TEXT("geometry"), Points))
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Points)
		{
			const TSharedPtr<FJsonObject>* Point = nullptr;
			double Lat, Lon;
			// null where it leaves the box
			if (Value.IsValid() && Value->Type == EJson::Object && Value->TryGetObject(Point) && (*Point)->TryGetNumberField(TEXT("lat"), Lat) && (*Point)->TryGetNumberField(TEXT("lon"), Lon))
			{
				Out.Add(Local(Lat, Lon));
			}
		}
		return Out.Num() > 1;
	}

	/** The rings of a multipolygon, put together from its pieces. */
	static void JoinRings(TArray<FLine>& Parts, TArray<FLine>& Out)
	{
		const auto Same = [](const FVector2D& A, const FVector2D& B) { return FVector2D::DistSquared(A, B) < 0.0001; };
		while (!Parts.IsEmpty())
		{
			FLine Ring = Parts.Pop();
			for (bool bFound = true; bFound && !Same(Ring[0], Ring.Last());)
			{
				bFound = false;
				for (int32 I = 0; I < Parts.Num(); ++I)
				{
					const bool bAhead = Same(Parts[I][0], Ring.Last());
					if (!bAhead && !Same(Parts[I].Last(), Ring.Last()))
					{
						continue;
					}
					if (!bAhead)
					{
						Algo::Reverse(Parts[I]);
					}
					Ring.Append(Parts[I].GetData() + 1, Parts[I].Num() - 1);
					Parts.RemoveAt(I);
					bFound = true;
					break;
				}
			}
			if (Ring.Num() > 3)
			{
				Out.Add(MoveTemp(Ring));
			}
		}
	}

	static bool ReadThings(const FPlaceOrder& Order, TArray<FThing>& Out)
	{
		TSharedPtr<FJsonObject> Root;
		const TArray<TSharedPtr<FJsonValue>>* Elements = nullptr;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Order.Map), Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("elements"), Elements))
		{
			return false;
		}
		const double Across = LonMetres(Order.Lat);
		const auto Local = [&Order, Across](double Lat, double Lon) { return FVector2D((Lat - Order.Lat) * MetresPerDegree, (Lon - Order.Lon) * Across); };
		for (const TSharedPtr<FJsonValue>& Value : *Elements)
		{
			const TSharedPtr<FJsonObject>* Element = nullptr;
			if (!Value.IsValid() || Value->Type != EJson::Object || !Value->TryGetObject(Element))
			{
				continue;
			}
			FThing Thing;
			FString Type;
			(*Element)->TryGetStringField(TEXT("type"), Type);
			(*Element)->TryGetNumberField(TEXT("id"), Thing.Id);
			const TSharedPtr<FJsonObject>* Tags = nullptr;
			if ((*Element)->TryGetObjectField(TEXT("tags"), Tags))
			{
				for (const auto& Tag : (*Tags)->Values)
				{
					FString Text;
					if (Tag.Value.IsValid() && Tag.Value->TryGetString(Text))
					{
						Thing.Tags.Add(FString(*Tag.Key), Text);
					}
				}
			}
			if (Type == TEXT("node"))
			{
				double Lat, Lon;
				if (!(*Element)->TryGetNumberField(TEXT("lat"), Lat) || !(*Element)->TryGetNumberField(TEXT("lon"), Lon))
				{
					continue;
				}
				Thing.bNode = true;
				Thing.Rings.AddDefaulted_GetRef().Add(Local(Lat, Lon));
			}
			else if (Type == TEXT("way"))
			{
				FLine Line;
				if (!ReadLine(*Element, Local, Line))
				{
					continue;
				}
				Thing.Rings.Add(MoveTemp(Line));
			}
			else
			{
				const TArray<TSharedPtr<FJsonValue>>* Members = nullptr;
				TArray<FLine> Parts, Inner;
				if ((*Element)->TryGetArrayField(TEXT("members"), Members))
				{
					for (const TSharedPtr<FJsonValue>& Each : *Members)
					{
						const TSharedPtr<FJsonObject>* Member = nullptr;
						FString Role;
						FLine Line;
						if (Each.IsValid() && Each->TryGetObject(Member) && ReadLine(*Member, Local, Line))
						{
							(*Member)->TryGetStringField(TEXT("role"), Role);
							(Role == TEXT("inner") ? Inner : Parts).Add(MoveTemp(Line));
						}
					}
				}
				JoinRings(Parts, Thing.Rings);
				JoinRings(Inner, Thing.Holes);
			}
			if (!Thing.Rings.IsEmpty())
			{
				Out.Add(MoveTemp(Thing));
			}
		}
		return true;
	}

	static bool Matches(const FString& Text, const TCHAR* Words)
	{
		FRegexMatcher Matcher(FRegexPattern(Words), Text);
		return Matcher.FindNext();
	}

	struct FRoadKind { int32 Class; double Width; };
	static bool GetRoad(FString Highway, FRoadKind& Out)
	{
		static const TMap<FString, FRoadKind> Kinds = {
			{TEXT("motorway"), {2, 14.0}}, {TEXT("trunk"), {2, 12.0}}, {TEXT("primary"), {2, 10.0}}, {TEXT("secondary"), {2, 9.0}}, {TEXT("tertiary"), {1, 7.5}},
			{TEXT("residential"), {1, 6.0}}, {TEXT("unclassified"), {1, 6.0}}, {TEXT("living_street"), {1, 5.0}}, {TEXT("pedestrian"), {1, 5.0}}, {TEXT("service"), {1, 4.5}},
			{TEXT("road"), {1, 5.0}}, {TEXT("track"), {0, 3.5}}, {TEXT("footway"), {0, 2.0}}, {TEXT("path"), {0, 1.8}}, {TEXT("steps"), {0, 2.0}}, {TEXT("cycleway"), {0, 2.4}}, {TEXT("bridleway"), {0, 2.0}}};
		Highway.RemoveFromEnd(TEXT("_link"));
		const FRoadKind* Found = Kinds.Find(Highway);
		if (Found)
		{
			Out = *Found;
		}
		return Found != nullptr;
	}

	static EPlaceHouse KindOf(const FThing& Thing)
	{
		const FString Words = Thing.Tag(TEXT("building")) + TEXT(" ") + Thing.Tag(TEXT("amenity")) + TEXT(" ") + Thing.Tag(TEXT("man_made"));
		if (Matches(Words, TEXT("mosque|church|chapel|cathedral|temple|synagogue|place_of_worship|monastery|minaret")))
		{
			return EPlaceHouse::Religious;
		}
		if (Matches(Words, TEXT("storage_tank|silo")))
		{
			return EPlaceHouse::Tank;
		}
		if (Matches(Words, TEXT("industrial|warehouse|hangar|garage|carport|shed|depot|farm_auxiliary|barn|greenhouse|service|power|factory")))
		{
			return EPlaceHouse::Industrial;
		}
		if (Matches(Words, TEXT("retail|commercial|office|hotel|school|hospital|university|public|civic|government|kindergarten|supermarket|train_station|apartments|dormitory"))
			|| Thing.Has(TEXT("shop")) || Thing.Has(TEXT("tourism")) || Thing.Has(TEXT("office")) || Thing.Has(TEXT("amenity")))
		{
			return EPlaceHouse::Public;
		}
		return EPlaceHouse::House;
	}

	static double HeightOf(const FThing& Thing, EPlaceHouse Kind, double Size, const FString& Biome, FRandomStream& Random)
	{
		const double Tall = FCString::Atod(*Thing.Tag(TEXT("height"))), Levels = FCString::Atod(*Thing.Tag(TEXT("building:levels")));
		if (Tall > 2.0)
		{
			// The gunship circles at 1000 m, but nobody else wants to meet a skyscraper
			return FMath::Min(Tall, 150.0);
		}
		if (Levels >= 1.0)
		{
			return FMath::Min(Levels * 3.1 + 0.7, 150.0);
		}
		if (Kind == EPlaceHouse::Religious)
		{
			return 8.0 + FMath::Min(Size / 80.0, 5.0);
		}
		if (Kind == EPlaceHouse::Industrial)
		{
			return Size > 250.0 ? 6.0 + Random.FRand() * 3.0 : 3.2 + Random.FRand();
		}
		if (Size < 25.0)
		{
			return 2.6 + Random.FRand() * 0.5;
		}
		const double Up = Random.FRand() + (Kind == EPlaceHouse::Public ? 0.35 : 0.0) + (Size > 400.0 ? 0.15 : 0.0);
		const int32 Floors = Biome == TEXT("desert") ? (Up > 0.92 ? 3 : Up > 0.4 ? 2 : 1) : Biome == TEXT("jungle") ? (Up > 0.62 ? 2 : 1) : Up > 0.95 ? 3 : Up > 0.3 ? 2 : 1;
		return Floors * 3.0 + 0.6 + Random.FRand() * 0.7;
	}

	/** The look of the land, by where it is. Rough boxes: it only has to feel right. */
	static FString GuessBiome(double Lat, double Lon, double Height)
	{
		struct FBox { double South, North, West, East; };
		static const FBox Deserts[] = {
			{15.0, 32.5, -17.0, 35.0}, {13.0, 33.5, 35.0, 60.0}, {24.0, 34.0, 60.0, 73.0}, {36.0, 45.0, 52.0, 66.0}, {37.0, 45.0, 76.0, 110.0},
			{31.0, 37.5, -117.0, -103.5}, {24.0, 31.0, -114.5, -101.5}, {36.0, 41.5, -119.5, -111.5}, {-30.0, -5.0, -81.0, -68.5}, {-30.0, -17.0, 11.5, 22.0}, {-32.0, -19.0, 114.0, 144.0}};
		const double North = FMath::Abs(Lat);
		if (North >= 62.0 || (Height > 2300.0 && North > 38.0))
		{
			return TEXT("snow");
		}
		for (const FBox& Box : Deserts)
		{
			if (Lat >= Box.South && Lat <= Box.North && Lon >= Box.West && Lon <= Box.East)
			{
				return TEXT("desert");
			}
		}
		const bool bFlorida = Lat > 24.0 && Lat < 28.0 && Lon > -83.5 && Lon < -79.5;
		return (North < 23.5 && Height < 1800.0) || bFlorida ? TEXT("jungle") : TEXT("temperate");
	}

	struct FHouse { int32 Kind; double Height; FLine P; };
	struct FRoad { int32 Class; double Width; FLine P; };
	/** A wood, a field, a park. Each is the ground one tree has for itself, 0 for no trees. */
	struct FPatch
	{
		uint8 Kind;
		double Each, Size;
		FLine P;
		TArray<FLine> Holes;

		bool Has(const FVector2D& At) const
		{
			return Inside(P, At) && !Holes.ContainsByPredicate([&At](const FLine& Hole) { return Inside(Hole, At); });
		}
	};
	struct FStreet { FString Name; FVector2D At; };
	struct FTree { FVector2D At; double Size; int32 Kind; };
	struct FCar { FVector2D At; double Yaw; int32 Model; };

	static void AddNumbers(FString& Out, const FLine& P, bool bFirst)
	{
		for (const FVector2D& Point : P)
		{
			Out.Appendf(TEXT("%s%d,%d"), bFirst ? TEXT("") : TEXT(","), FMath::RoundToInt32(Point.X * 10.0), FMath::RoundToInt32(Point.Y * 10.0));
			bFirst = false;
		}
	}
	static void AddGrid(FString& Out, const FGrid& Grid)
	{
		Out.Appendf(TEXT("{\"half\":%d,\"step\":%d,\"n\":%d,\"z\":["), FMath::RoundToInt32(Grid.Reach), FMath::RoundToInt32(Grid.Step), Grid.Num);
		for (int32 I = 0; I < Grid.Z.Num(); ++I)
		{
			Out.Appendf(TEXT("%s%d"), I ? TEXT(",") : TEXT(""), FMath::RoundToInt32(Grid.Z[I] * 100.0));
		}
		Out += TEXT("]");
	}
}

FString PlaceMaker::GetQuery(double Lat, double Lon)
{
	using namespace PlaceMakerLocal;
	const auto Box = [Lat, Lon](double Reach)
	{
		const double A = Reach / MetresPerDegree, B = Reach / LonMetres(Lat);
		return FString::Printf(TEXT("(%.5f,%.5f,%.5f,%.5f)"), Lat - A, Lon - B, Lat + A, Lon + B);
	};
	const FString Land = TEXT("^(forest|grass|meadow|farmland|orchard|farmyard|recreation_ground|village_green|cemetery|vineyard|plant_nursery|allotments)$");
	const FString Near = Box(NearHalf), Town = Box(Half), Wide = Box(FarHalf);
	return TEXT("[out:json][timeout:90];(way[building]") + Town + TEXT(";relation[building][type=multipolygon]") + Town + TEXT(";way[highway]") + Near
		+ TEXT(";way[natural~\"^(water|wood|tree_row|scrub|heath|beach|sand|bare_rock|scree|wetland|grassland)$\"]") + Near
		+ TEXT(";relation[natural~\"^(water|wood|scrub|heath|beach|sand|bare_rock|scree|wetland|grassland)$\"]") + Near
		+ TEXT(";way[waterway~\"^(riverbank|river|stream|canal)$\"]") + Near + TEXT(";way[landuse~\"") + Land + TEXT("\"]") + Near + TEXT(";relation[landuse~\"") + Land + TEXT("\"]") + Near
		+ TEXT(";way[leisure~\"^(park|garden|pitch|golf_course)$\"]") + Near + TEXT(";relation[leisure~\"^(park|garden|golf_course)$\"]") + Near
		+ TEXT(";node[natural=tree]") + Near + TEXT(";way[natural=coastline]") + Wide + TEXT(";);out geom;");
}

TArray<FIntVector> PlaceMaker::GetTiles(double Lat, double Lon)
{
	using namespace PlaceMakerLocal;
	TArray<FIntVector> Out;
	for (const FLayer& Layer : {Fine, Coarse})
	{
		const int32 Zoom = ZoomFor(Lat, Layer.Want);
		const double A = Layer.Reach / MetresPerDegree, B = Layer.Reach / LonMetres(Lat);
		const FVector2D Low = PixelAt(Lat + A, Lon - B, Zoom) - 2.0, High = PixelAt(Lat - A, Lon + B, Zoom) + 2.0;
		for (int32 X = FMath::FloorToInt32(Low.X / 256.0); X <= FMath::FloorToInt32(High.X / 256.0); ++X)
		{
			for (int32 Y = FMath::FloorToInt32(Low.Y / 256.0); Y <= FMath::FloorToInt32(High.Y / 256.0); ++Y)
			{
				Out.AddUnique(FIntVector(Zoom, X, Y));
			}
		}
	}
	return Out;
}

FPlaceAnswer PlaceMaker::Make(const FPlaceOrder& Order)
{
	using namespace PlaceMakerLocal;
	FPlaceAnswer Answer;
	TArray<FThing> Things;
	if (!ReadThings(Order, Things))
	{
		Answer.Problem = TEXT("THE MAP SERVER SENT SOMETHING STRANGE. TRY AGAIN");
		return Answer;
	}

	// The ground
	const FHeights FineHeights(Order, Fine), CoarseHeights(Order, Coarse);
	FGrid Near(NearHalf, NearStep, FineHeights), Far(FarHalf, FarStep, CoarseHeights);
	Near.Blur(45.0);
	Far.Blur(120.0);
	const FString Biome = GuessBiome(Order.Lat, Order.Lon, Near.Sample(0.0, 0.0));
	Answer.Biome = Biome;
	const bool bDesert = Biome == TEXT("desert"), bJungle = Biome == TEXT("jungle"), bSnow = Biome == TEXT("snow");

	// The sea is on the right of a coastline
	bool bSea = false;
	TArray<TPair<FVector2D, FVector2D>> Coast;
	for (const FThing& Thing : Things)
	{
		if (Thing.Tag(TEXT("natural")) == TEXT("coastline"))
		{
			for (const FLine& Line : Thing.Rings)
			{
				for (int32 I = 1; I < Line.Num(); ++I)
				{
					Coast.Emplace(Line[I - 1], Line[I]);
				}
			}
		}
	}
	if (!Coast.IsEmpty())
	{
		const auto Shore = [&Coast](const FVector2D& At, double Reach, double& Out)
		{
			double Best = 1.e9, Side = 0.0;
			for (const TPair<FVector2D, FVector2D>& Piece : Coast)
			{
				const FVector2D &A = Piece.Key, &B = Piece.Value;
				if (FMath::Min(A.X, B.X) - At.X > Reach || At.X - FMath::Max(A.X, B.X) > Reach || FMath::Min(A.Y, B.Y) - At.Y > Reach || At.Y - FMath::Max(A.Y, B.Y) > Reach)
				{
					continue;
				}
				const double Off = ToSegment(At, A, B);
				const double Here = FVector2D::CrossProduct(B - A, At - A) / FMath::Max(FVector2D::Distance(A, B), 0.001);
				// Near a corner two lines are equally near: the one that is more side-on knows better
				if (Off < Best - 0.01)
				{
					Best = Off;
					Side = Here;
				}
				else if (Off < Best + 0.01 && FMath::Abs(Here) > FMath::Abs(Side))
				{
					Side = Here;
				}
			}
			Out = Side > 0.0 ? -Best : Best;
			return Best < 1.e8;
		};
		struct FPass { FGrid* Grid; double Reach, Slope; };
		for (const FPass& Pass : {FPass{&Near, 700.0, 0.07}, FPass{&Far, 1500.0, 0.02}})
		{
			FGrid& Grid = *Pass.Grid;
			for (int32 I = 0; I < Grid.Num; ++I)
			{
				for (int32 J = 0; J < Grid.Num; ++J)
				{
					double& Z = Grid.Z[I * Grid.Num + J];
					double Off = 0.0;
					if (!Shore(FVector2D(Grid.At(I), Grid.At(J)), Pass.Reach, Off))
					{
						Z = Z < 1.0 ? -12.0 : Z;
					}
					else
					{
						Z = Off < 0.0 ? FMath::Max(-12.0, Off * Pass.Slope * 2.0) : FMath::Max(Z * Smooth(0.0, 70.0, Off), FMath::Min(Off * Pass.Slope, 1.4));
					}
					bSea |= Z < -1.0;
				}
			}
		}
	}
	// The fine ground turns into the coarse one at its rim
	for (int32 I = 0; I < Near.Num; ++I)
	{
		for (int32 J = 0; J < Near.Num; ++J)
		{
			const double X = Near.At(I), Y = Near.At(J), T = Smooth(NearHalf - 200.0, NearHalf, FMath::Max(FMath::Abs(X), FMath::Abs(Y)));
			double& Z = Near.Z[I * Near.Num + J];
			Z = FMath::Lerp(Z, Far.Sample(X, Y), T);
		}
	}
	double Zero = 0.0;
	for (int32 X = -5; X <= 5; ++X)
	{
		for (int32 Y = -5; Y <= 5; ++Y)
		{
			Zero += Near.Sample(X * 20.0, Y * 20.0) / 121.0;
		}
	}
	for (FGrid* Grid : {&Near, &Far})
	{
		for (double& Z : Grid->Z)
		{
			Z -= Zero;
		}
	}
	const double Sea = -Zero;
	const auto Wet = [&](const FVector2D& At) { return bSea && Near.Sample(At.X, At.Y) < Sea + 0.15; };

	// What is on the map
	const int32 Cells = Near.Num - 1;
	TArray<uint8> Cover;
	Cover.Init(Ground, Cells * Cells);
	const auto CellOf = [Cells](double V) { return FMath::Clamp(FMath::FloorToInt32((V + NearHalf) / NearStep), 0, Cells - 1); };
	TArray<FHouse> Houses;
	TArray<FRoad> Roads;
	TArray<FStreet> Streets;
	TArray<FLine> Water;
	TArray<FPatch> Patches;
	TArray<FLine> TreeRows;
	const TUniquePtr<FTaken> Taken = MakeUnique<FTaken>();
	for (const FThing& Thing : Things)
	{
		if (Thing.bNode || Thing.Tag(TEXT("natural")) == TEXT("coastline"))
		{
			continue;
		}
		const FString Building = Thing.Tag(TEXT("building")), Highway = Thing.Tag(TEXT("highway")), Waterway = Thing.Tag(TEXT("waterway"));
		if (!Building.IsEmpty())
		{
			if (Building == TEXT("no") || Building == TEXT("roof") || Thing.Tag(TEXT("location")) == TEXT("underground"))
			{
				continue;
			}
			for (const FLine& Ring : Thing.Rings)
			{
				FLine P;
				if (!Outline(Ring, 0.7, FMath::Abs(Area(Ring)) > 8000.0 ? 48 : 16, P))
				{
					continue;
				}
				FVector2D Middle = FVector2D::ZeroVector;
				for (const FVector2D& Corner : P)
				{
					Middle += Corner / P.Num();
				}
				const double Size = Area(P);
				if (Size < 9.0 || Size > 250000.0 || Middle.GetAbsMax() > Half || (bSea && Near.Sample(Middle.X, Middle.Y) < Sea - 1.0))
				{
					continue;
				}
				FRandomStream Random(GetTypeHash(Thing.Id));
				const EPlaceHouse Kind = KindOf(Thing);
				Taken->Fill(P, 1, 1.0);
				Houses.Add({static_cast<int32>(Kind), HeightOf(Thing, Kind, Size, Biome, Random), MoveTemp(P)});
			}
		}
		else if (!Highway.IsEmpty())
		{
			FRoadKind Kind;
			if (!GetRoad(Highway, Kind) || Thing.Tag(TEXT("area")) == TEXT("yes") || Thing.Tag(TEXT("tunnel")) == TEXT("yes"))
			{
				continue;
			}
			const double Given = FCString::Atod(*Thing.Tag(TEXT("width"))), Width = Given > 1.0 && Given < 25.0 ? FMath::Max(Given, Kind.Width * 0.7) : Kind.Width;
			FString Name = Thing.Has(TEXT("name:en")) ? Thing.Tag(TEXT("name:en")) : Thing.Tag(TEXT("name"));
			for (const TCHAR Letter : Name)
			{
				// Only what the fonts of the display have
				if (Letter < 32 || Letter > 0x17f || Letter == TEXT('"') || Letter == TEXT('\\'))
				{
					Name.Reset();
					break;
				}
			}
			for (const FLine& Piece : CutLine(Thing.Rings[0], NearHalf - 2.0))
			{
				FLine P = Thin(Piece, 0.5);
				double Since = 60.0;
				for (int32 K = 1; !Name.IsEmpty() && Kind.Class > 0 && K < P.Num() && Streets.Num() < 1500; ++K)
				{
					const double Way = FVector2D::Distance(P[K - 1], P[K]);
					for (double D = FMath::Max(0.0, 80.0 - Since); D < Way; D += 80.0)
					{
						Streets.Add({Name, FMath::Lerp(P[K - 1], P[K], D / Way)});
						Since = -D;
					}
					Since += Way;
				}
				if (P.Num() > 1)
				{
					Roads.Add({Kind.Class, Width, MoveTemp(P)});
				}
			}
		}
		else if (!Waterway.IsEmpty() && Waterway != TEXT("riverbank"))
		{
			if (Thing.Tag(TEXT("tunnel")) == TEXT("yes") || Thing.Tag(TEXT("tunnel")) == TEXT("culvert") || (bDesert && Thing.Tag(TEXT("intermittent")) == TEXT("yes")))
			{
				continue;
			}
			// A line: make it a ribbon
			const double Given = FCString::Atod(*Thing.Tag(TEXT("width"))), Width = Given > 0.5 ? FMath::Min(Given, 200.0) : Waterway == TEXT("river") ? 12.0 : Waterway == TEXT("canal") ? 5.0 : 2.2;
			for (const FLine& Piece : CutLine(Thing.Rings[0], NearHalf - 10.0))
			{
				const FLine Q = Thin(Piece, 1.5);
				for (int32 I = 1; I < Q.Num(); ++I)
				{
					const FVector2D Along = (Q[I] - Q[I - 1]).GetSafeNormal() * Width * 0.5, Across(-Along.Y, Along.X), Over = Along * 0.4;
					FLine P;
					if (FVector2D::Distance(Q[I], Q[I - 1]) > 0.5 && Outline({Q[I - 1] - Over + Across, Q[I - 1] - Over - Across, Q[I] + Over - Across, Q[I] + Over + Across}, 0.1, 16, P))
					{
						Water.Add(MoveTemp(P));
					}
				}
			}
		}
		else
		{
			const FString What = Thing.Tag(TEXT("natural")) + TEXT(" ") + Thing.Tag(TEXT("landuse")) + TEXT(" ") + Thing.Tag(TEXT("leisure"));
			if (Matches(What, TEXT("tree_row")))
			{
				TreeRows.Append(CutLine(Thing.Rings[0], NearHalf - 3.0));
				continue;
			}
			TArray<FLine> Holes;
			for (FLine Ring : Thing.Holes)
			{
				FLine P;
				if (Cut(Ring, NearHalf - 1.5) && Outline(MoveTemp(Ring), 1.5, 60, P) && Area(P) > 60.0)
				{
					Holes.Add(MoveTemp(P));
				}
			}
			for (FLine Ring : Thing.Rings)
			{
				FLine P;
				if (!Cut(Ring, NearHalf - 1.0) || !Outline(MoveTemp(Ring), 1.5, 120, P))
				{
					continue;
				}
				const auto Lay = [&](ECover Kind, double Each)
				{
					Patches.Add({static_cast<uint8>(Kind), Each, Area(P), P, Holes});
				};
				if (Matches(What, TEXT("\\bwater\\b")) || Waterway == TEXT("riverbank"))
				{
					if (!bDesert || Thing.Tag(TEXT("intermittent")) != TEXT("yes"))
					{
						for (const FLine& Hole : Holes)
						{
							if (Inside(P, Hole[0]))
							{
								Punch(P, Hole);
							}
						}
						Water.Add(P);
					}
				}
				else if (Matches(What, TEXT("wood|forest"))) { Lay(Forest, 80.0); }
				else if (Matches(What, TEXT("scrub"))) { Lay(Grass, 260.0); }
				else if (Matches(What, TEXT("orchard|plant_nursery"))) { Lay(Farm, 110.0); }
				else if (Matches(What, TEXT("farm|vineyard|allotments"))) { Lay(Farm, 0.0); }
				else if (Matches(What, TEXT("park|garden|cemetery"))) { Lay(Grass, 350.0); }
				else if (Matches(What, TEXT("grass|meadow|pitch|recreation|golf|village_green|heath|wetland"))) { Lay(Grass, 0.0); }
				else if (Matches(What, TEXT("beach|sand"))) { Lay(Sand, 0.0); }
				else if (Matches(What, TEXT("rock|scree"))) { Lay(Rock, 0.0); }
			}
		}
	}
	// The large ones first: a copse in a field and a pitch in a park lie on top. Owner says whose ground a square is
	Patches.Sort([](const FPatch& A, const FPatch& B) { return A.Size > B.Size; });
	TArray<int32> Owner;
	Owner.Init(INDEX_NONE, Cells * Cells);
	for (int32 Index = 0; Index < Patches.Num(); ++Index)
	{
		const FPatch& Patch = Patches[Index];
		const FBox2D Box(Patch.P);
		for (int32 I = CellOf(Box.Min.X); I <= CellOf(Box.Max.X); ++I)
		{
			for (int32 J = CellOf(Box.Min.Y); J <= CellOf(Box.Max.Y); ++J)
			{
				if (Patch.Has(FVector2D(-NearHalf + I * NearStep + 10.0, -NearHalf + J * NearStep + 10.0)))
				{
					Cover[I * Cells + J] = Patch.Kind;
					Owner[I * Cells + J] = Index;
				}
			}
		}
	}
	for (const FRoad& Road : Roads)
	{
		Taken->Line(Road.P, Road.Width, 2);
	}
	for (const FLine& P : Water)
	{
		Taken->Fill(P, 3, 0.5);
	}

	FRandomStream Random(GetTypeHash(FMath::RoundToInt32(Order.Lat * 10000.0)) ^ GetTypeHash(FMath::RoundToInt32(Order.Lon * 10000.0)));

	// Only houses that are on the map. Where nobody has drawn any, there are none
	if (Houses.Num() > MostHouses)
	{
		// A big city: those nearest to the address
		Houses.Sort([](const FHouse& A, const FHouse& B) { return A.P[0].SizeSquared() < B.P[0].SizeSquared(); });
		Houses.SetNum(MostHouses);
	}
	if (Roads.Num() < 3)
	{
		Answer.Problem = TEXT("THERE ARE NO ROADS HERE. TRY ANOTHER ADDRESS");
		return Answer;
	}

	// Yards around houses, sand at the shore
	for (const FHouse& House : Houses)
	{
		for (const FVector2D& Corner : House.P)
		{
			uint8& Cell = Cover[CellOf(Corner.X) * Cells + CellOf(Corner.Y)];
			Cell = Cell == Forest ? Cell : static_cast<uint8>(Yard);
		}
	}
	for (int32 I = 0; bSea && I < Cells; ++I)
	{
		for (int32 J = 0; J < Cells; ++J)
		{
			if (Near.Sample(-NearHalf + I * NearStep + 10.0, -NearHalf + J * NearStep + 10.0) < Sea + 0.9)
			{
				Cover[I * Cells + J] = Sand;
			}
		}
	}

	// Trees: the real ones, then woods and parks, then a few where the map says nothing
	TArray<FTree> Trees;
	const auto Grow = [&](const FVector2D& At, int32 Kind)
	{
		if (At.GetAbsMax() < NearHalf - 3.0 && !Taken->Get(At) && !Wet(At))
		{
			Trees.Add({At, 0.75 + Random.FRand() * 0.6, Kind});
		}
	};
	const auto Usual = [&]() -> int32
	{
		const float Dice = Random.FRand();
		return bDesert ? (Dice < 0.6f ? 1 : 2) : bJungle ? (Dice < 0.3f ? 1 : 0) : bSnow ? (Dice < 0.5f ? 3 : 2) : Dice < 0.4f ? 1 : 0;
	};
	for (const FThing& Thing : Things)
	{
		if (Thing.bNode && Trees.Num() < MostTrees / 2)
		{
			Grow(Thing.Rings[0][0], bDesert ? 1 : 0);
		}
	}
	for (const FLine& Row : TreeRows)
	{
		double Next = 0.0;
		for (int32 K = 1; K < Row.Num() && Trees.Num() < MostTrees / 2; ++K)
		{
			const double Way = FVector2D::Distance(Row[K - 1], Row[K]);
			for (; Next < Way; Next += 9.0)
			{
				Grow(FMath::Lerp(Row[K - 1], Row[K], Next / Way), Usual());
			}
			Next -= Way;
		}
	}
	// If there is more wood than trees, all of it gets thinner, and most of all outside the town
	constexpr double Outer = 0.45;
	const auto IsOuter = [](const FVector2D& At) { return At.GetAbsMax() > Half + 60.0; };
	double Need = 0.0;
	for (int32 Index = 0; Index < Owner.Num(); ++Index)
	{
		if (Owner[Index] != INDEX_NONE && Patches[Owner[Index]].Each > 0.0)
		{
			const FVector2D At(-NearHalf + (Index / Cells) * NearStep, -NearHalf + (Index % Cells) * NearStep);
			Need += NearStep * NearStep / Patches[Owner[Index]].Each * (IsOuter(At) ? Outer : 1.0);
		}
	}
	const double Thinner = FMath::Max(1.0, Need / (MostTrees * 0.9 - Trees.Num()));
	for (int32 Index = 0; Index < Patches.Num(); ++Index)
	{
		const FPatch& Patch = Patches[Index];
		if (Patch.Each <= 0.0)
		{
			continue;
		}
		const FBox2D Box(Patch.P);
		const double Spread = FMath::Sqrt(Patch.Each * Thinner);
		for (double X = Box.Min.X; X < Box.Max.X; X += Spread)
		{
			for (double Y = Box.Min.Y; Y < Box.Max.Y && Trees.Num() < MostTrees; Y += Spread)
			{
				const FVector2D At(X + (Random.FRand() - 0.5) * Spread, Y + (Random.FRand() - 0.5) * Spread);
				// Not where something smaller lies on top
				if ((IsOuter(At) && Random.FRand() > Outer) || Owner[CellOf(At.X) * Cells + CellOf(At.Y)] > Index || !Patch.Has(At))
				{
					continue;
				}
				Grow(At, Usual());
			}
		}
	}
	// Fields and meadows stay empty: only where the map is blank, and in the yards
	const int32 Wild = bDesert ? 900 : bSnow ? 500 : bJungle ? 5000 : 1200;
	for (int32 I = 0; I < Wild && Trees.Num() < MostTrees; ++I)
	{
		const FVector2D At((Random.FRand() * 2.0 - 1.0) * NearHalf, (Random.FRand() * 2.0 - 1.0) * NearHalf);
		const int32 Cell = CellOf(At.X) * Cells + CellOf(At.Y);
		const uint8 Here = Cover[Cell];
		if (Owner[Cell] != INDEX_NONE || (Here == Sand && !bJungle) || (Here == Yard && Random.FRand() > 0.5f))
		{
			continue;
		}
		Grow(At, Here == Sand ? 1 : Usual());
	}

	// Parked cars along the streets
	TArray<FCar> Cars;
	for (const FRoad& Road : Roads)
	{
		for (int32 K = 1; Road.Class > 0 && K < Road.P.Num(); ++K)
		{
			const FVector2D Way = Road.P[K] - Road.P[K - 1], Along = Way.GetSafeNormal();
			for (double D = 6.0; D < Way.Size() - 6.0 && Cars.Num() < 450; D += 9.0)
			{
				if (Random.FRand() > 0.05f)
				{
					continue;
				}
				const double Side = Random.FRand() < 0.5f ? -1.0 : 1.0;
				const FVector2D At = Road.P[K - 1] + Along * D + FVector2D(-Along.Y, Along.X) * (Side * (Road.Width * 0.5 + 0.6));
				const bool bCrowded = Cars.ContainsByPredicate([&At](const FCar& Car) { return FVector2D::Distance(Car.At, At) < 6.0; });
				if (At.GetAbsMax() > Half || Wet(At) || bCrowded || Taken->Get(At) == 1 || Taken->Get(At + Along * 2.0) == 1 || Taken->Get(At - Along * 2.0) == 1)
				{
					continue;
				}
				Cars.Add({At, FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)) + (Side < 0.0 ? 180.0 : 0.0) + (Random.FRand() - 0.5) * 8.0, Random.RandHelper(4)});
			}
		}
	}

	// The file. No address and no coordinates in it: it goes to friends who join
	FString& Json = Answer.Json;
	Json.Reserve(700000);
	const FString Name = Order.Name.Replace(TEXT("\\"), TEXT("")).Replace(TEXT("\""), TEXT("'"));
	Json = FString::Printf(TEXT("{\"name\":\"%s\",\"biome\":\"%s\",\"real\":true,\"home\":true,\"attribution\":\"Map data (c) OpenStreetMap contributors\",\"half\":%d,\"sea\":%s,\"near\":"),
		*Name, *Biome, FMath::RoundToInt32(Half), bSea ? *FString::FromInt(FMath::RoundToInt32(Sea * 100.0)) : TEXT("null"));
	AddGrid(Json, Near);
	Json += TEXT(",\"cover\":\"");
	for (const uint8 Cell : Cover)
	{
		Json.AppendChar(static_cast<TCHAR>(TEXT('0') + Cell));
	}
	Json += TEXT("\"},\"far\":");
	AddGrid(Json, Far);
	Json += TEXT("},\"houses\":[");
	for (int32 I = 0; I < Houses.Num(); ++I)
	{
		Json.Appendf(TEXT("%s[%d,%d"), I ? TEXT(",") : TEXT(""), Houses[I].Kind, FMath::RoundToInt32(Houses[I].Height * 10.0));
		AddNumbers(Json, Houses[I].P, false);
		Json += TEXT("]");
	}
	Json += TEXT("],\"roads\":[");
	for (int32 I = 0; I < Roads.Num(); ++I)
	{
		Json.Appendf(TEXT("%s[%d,%d"), I ? TEXT(",") : TEXT(""), Roads[I].Class, FMath::RoundToInt32(Roads[I].Width * 10.0));
		AddNumbers(Json, Roads[I].P, false);
		Json += TEXT("]");
	}
	Json += TEXT("],\"streets\":[");
	for (int32 I = 0; I < Streets.Num(); ++I)
	{
		Json.Appendf(TEXT("%s[\"%s\",%d,%d]"), I ? TEXT(",") : TEXT(""), *Streets[I].Name, FMath::RoundToInt32(Streets[I].At.X * 10.0), FMath::RoundToInt32(Streets[I].At.Y * 10.0));
	}
	Json += TEXT("],\"water\":[");
	for (int32 I = 0; I < Water.Num(); ++I)
	{
		Json += I ? TEXT(",[") : TEXT("[");
		AddNumbers(Json, Water[I], true);
		Json += TEXT("]");
	}
	Json += TEXT("],\"trees\":[");
	for (int32 I = 0; I < Trees.Num(); ++I)
	{
		Json.Appendf(TEXT("%s%d,%d,%d,%d"), I ? TEXT(",") : TEXT(""), FMath::RoundToInt32(Trees[I].At.X * 10.0), FMath::RoundToInt32(Trees[I].At.Y * 10.0), FMath::RoundToInt32(Trees[I].Size * 100.0), Trees[I].Kind);
	}
	Json += TEXT("],\"cars\":[");
	for (int32 I = 0; I < Cars.Num(); ++I)
	{
		Json.Appendf(TEXT("%s%d,%d,%d,%d"), I ? TEXT(",") : TEXT(""), FMath::RoundToInt32(Cars[I].At.X * 10.0), FMath::RoundToInt32(Cars[I].At.Y * 10.0), FMath::RoundToInt32(Cars[I].Yaw), Cars[I].Model);
	}
	Json += TEXT("]}");
	Answer.Houses = Houses.Num();
	Answer.Roads = Roads.Num();
	Answer.Trees = Trees.Num();
	return Answer;
}
