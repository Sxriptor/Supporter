#pragma once

#include "CoreMinimal.h"

struct FPlaceData;

/** Where one can walk and drive: a grid of small squares over the town, with a way finder. */
class FPlaceGrid
{
public:
	static constexpr double Cell = 400.0;

	void Build(const FPlaceData& Data);
	/** The house came down: people climb over it now. */
	void Open(const FPlaceData& Data, int32 House);

	bool WaterSurface(const FPlaceData& Data, const FVector2D& P, double& Z, bool bUnderBridges = false) const;
	bool IsOpen(const FVector2D& Where) const;
	/** Open, and connected to the middle of the town. */
	bool IsReachable(const FVector2D& Where) const;
	/** Corners of the way, without the start. False if there is none. Game thread only, it keeps its notes for the next call. */
	bool FindWay(const FVector2D& From, const FVector2D& To, bool bRoads, TArray<FVector2D>& Out);
	/** Somewhere that can be reached from the middle of the town. */
	bool FindPoint(const FVector2D& Near, double Least, double Most, bool bRoad, FRandomStream& Random, FVector2D& Out) const;

private:
	enum EFlag : uint8
	{
		/** In a house or right beside one. */
		Blocked = 1,
		InHouse = 2,
		Water = 4,
		Road = 8,
		Footpath = 16,
		Rubble = 32,
		/** Connected to the middle of the town. */
		Main = 64
	};

	int32 IndexAt(const FVector2D& Where) const;
	FVector2D MiddleOf(int32 Index) const { return FVector2D((Index / Num + 0.5) * Cell - Half, (Index % Num + 0.5) * Cell - Half); }
	bool Free(int32 Index) const { return (Flags[Index] & (Blocked | Water)) == 0; }
	void Raster(const FPlaceData& Data, int32 House);
	int32 Flood(int32 Start, TArray<int32>& Found) const;
	int32 NearestMain(int32 Index) const;
	bool Clear(const FVector2D& From, const FVector2D& To, uint8 Needed) const;

	int32 Num = 0;
	double Half = 0.0;
	double Town = 0.0;
	TArray<uint8> Flags;
	TMultiMap<int32, int32> WaterTriangles;
	TArray<int32> HouseOf;

	//~ Notes of the way finder. Stamp says for which search a square's notes are.
	struct FOpen
	{
		float Guess;
		int32 Index;
	};
	TArray<FOpen> Heap;
	TArray<float> Cost;
	TArray<int32> Parent;
	TArray<uint32> Stamp;
	TArray<uint32> Done;
	uint32 Search = 0;
};
