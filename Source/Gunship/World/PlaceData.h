#pragma once

#include "CoreMinimal.h"
#include "IndexTypes.h"

/** What Content/Places/<id>.json holds, in cm. Plain data: read on any thread. */

enum class EPlaceBiome : uint8
{
	Desert,
	Snow,
	Jungle,
	Temperate
};

/** The same numbers as in Tools/Places/lib.js. */
enum class EPlaceHouse : uint8
{
	House,
	Industrial,
	Public,
	Religious,
	Tank,
	Wall,
	Container
};

enum class EPlaceDamage : uint8
{
	Whole,
	/** Dark. */
	Burnt,
	/** No roof, broken walls. */
	Ruin,
	Rubble
};

struct FPlaceHouse
{
	/** Counter-clockwise in X, Y. */
	TArray<FVector2D> Foot;
	/** Fills Foot, the same way round. */
	TArray<UE::Geometry::FIndex3i> Triangles;
	FVector2D Middle = FVector2D::ZeroVector;
	/** From the middle to the farthest corner. */
	double Reach = 0.0;
	/** Square metres. */
	double Area = 0.0;
	/** The lowest ground under it, the ground at its middle, the top of its walls. */
	double Base = 0.0;
	double Ground = 0.0;
	double Top = 0.0;
	float Health = 300.f;
	float FullHealth = 300.f;
	EPlaceHouse Kind = EPlaceHouse::House;
	EPlaceDamage Damage = EPlaceDamage::Whole;
	int32 Chunk = 0;
	int32 Seed = 0;

	bool Contains(const FVector2D& Point) const;
	/** Squared, to the outline. */
	double DistanceSquaredToEdge(const FVector2D& Point) const;
};

struct FPlaceRoad
{
	/** 0 footpath, 1 street, 2 main road. */
	int32 Class = 1;
	double Width = 600.0;
	TArray<FVector2D> Points;
};

struct FPlaceHeights
{
	double Half = 0.0;
	double Step = 1.0;
	/** Points along one side. Row by row: rows go north (X), columns east (Y). */
	int32 Num = 0;
	TArray<float> Z;

	float At(int32 Row, int32 Column) const { return Z[Row * Num + Column]; }
	/** On the two triangles that the mesh has here. */
	double Sample(double X, double Y) const;
};

struct FPlaceTree
{
	FVector Location = FVector::ZeroVector;
	float Scale = 1.f;
	/** 0 the usual one here, 1 palm or fir, 2 bush, 3 rock */
	int32 Kind = 0;
	int32 Component = INDEX_NONE;
	int32 Instance = INDEX_NONE;
	bool bDown = false;
};

struct FPlaceCar
{
	FVector Location = FVector::ZeroVector;
	float Yaw = 0.f;
	int32 Model = 0;
	float Health = 90.f;
	int32 Instance = INDEX_NONE;
};

/** A point on a street with a name. */
struct FPlaceStreet
{
	FString Name;
	FVector2D At = FVector2D::ZeroVector;
};

struct FPlaceData
{
	FString Name;
	TArray<FPlaceStreet> Streets;
	EPlaceBiome Biome = EPlaceBiome::Temperate;
	bool bNight = true;
	/** Half of the town. */
	double Extent = 80000.0;
	bool bSea = false;
	double Sea = 0.0;
	/** Fine in and around the town, coarse for the hills beyond it. */
	FPlaceHeights Near;
	FPlaceHeights Far;
	/** One for each cell of Near, see COVER in Tools/Places/lib.js. */
	TArray<uint8> Cover;
	TArray<FPlaceHouse> Houses;
	TArray<FPlaceRoad> Roads;
	/** Triangles, three points each, counter-clockwise. */
	TArray<FVector2D> Water;
	TArray<FPlaceTree> Trees;
	TArray<FPlaceCar> Cars;

	/** False, and an empty plain, if the file is not there or broken. */
	bool Load(const FString& File);
	double GroundZ(double X, double Y) const;
	/** Side of a square of houses that is drawn as one thing, and how many there are along the town. */
	static constexpr double HouseChunk = 10000.0;
	int32 NumHouseChunks() const { return FMath::Max(1, FMath::CeilToInt32(Extent * 2.0 / HouseChunk)); }

private:
	void MakePlain();
};
