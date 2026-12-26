#pragma once

#include "CoreMinimal.h"
#include "World/PlaceData.h"

class FLowPoly;
class UStaticMesh;

/** Turns the data of a place into triangles. All but the shared meshes at the end may run on any thread. */
namespace PlaceModels
{
	/** Squares of ground that are drawn as one thing: along one side. */
	int32 NumGroundChunks(const FPlaceData& Data);
	void AddGround(FLowPoly& Out, const FPlaceData& Data, int32 Row, int32 Column);
	/** Everything beyond the fine ground. */
	void AddHills(FLowPoly& Out, const FPlaceData& Data);
	void AddSea(FLowPoly& Out, const FPlaceData& Data);
	/** Roads, rivers and ponds lie on the ground. One model for each part, Parts x Parts of them. */
	void AddRoads(TArray<FLowPoly>& Out, int32 Parts, const FPlaceData& Data);
	void AddHouse(FLowPoly& Out, const FPlaceData& Data, const FPlaceHouse& House);
	void AddCrater(FLowPoly& Out, const FPlaceData& Data, const FVector2D& Where, double Radius, int32 Seed);

	UStaticMesh* GetTree(EPlaceBiome Biome, int32 Kind);
	UStaticMesh* GetCar(int32 Model);
	UStaticMesh* GetWreck();
}
