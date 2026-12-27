#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "Shared/GunshipBases.h"
#include "World/PlaceData.h"
#include "World/PlaceGrid.h"
#include "PlaceWorld.generated.h"

class UInstancedStaticMeshComponent;
class UPlaceMeshComponent;
class UStaticMesh;

/** A place while it is made in the background, and afterwards. */
struct FPlaceBuilt
{
	FPlaceData Data;
	FPlaceGrid Grid;
	//~ Emptied as they are shown
	TArray<UE::Geometry::FDynamicMesh3> Ground;
	TArray<UE::Geometry::FDynamicMesh3> Hills;
	TArray<UE::Geometry::FDynamicMesh3> Roads;
	TArray<UE::Geometry::FDynamicMesh3> Houses;
};

/** The town: ground, houses that come down, roads, water, trees, cars, and the ways between them. */
UCLASS()
class APlaceWorld : public APlaceBase
{
	GENERATED_BODY()

public:
	APlaceWorld();

	//~ APlaceBase
	virtual void LoadPlace(FName Id) override;
	virtual void SetHouse(int32 Index, uint8 Damage, bool bLoud) override;
	virtual bool IsReady() const override { return Step == EStep::Ready; }
	virtual FText GetPlaceName() const override { return PlaceName; }
	virtual FString GetStreet(const FVector& Near) const override;
	virtual float GetExtent() const override;
	virtual bool WaterSurface(const FVector& At, double& Z) const override;
	virtual bool WaterUnder(const FVector& At, double& Z) const override;
	virtual float GroundZ(double X, double Y) const override;
	/** The first point is where From stands, the last is To or the nearest place to it that can be reached. */
	virtual bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath, bool bPreferRoads = false) const override;
	virtual bool IsOpen(const FVector& Where) const override;
	virtual bool FindOpenPoint(const FVector& Near, float MinDistance, float MaxDistance, FRandomStream& Random, FVector& OutPoint) const override;
	virtual bool FindDoor(const FVector& Near, float MinDistance, float MaxDistance, FRandomStream& Random, FVector& OutInside, FVector& OutDoor) const override;
	virtual bool FindRoadPoint(const FVector& Near, float MinDistance, float MaxDistance, FRandomStream& Random, FVector& OutPoint) const override;

	/** Null until it is ready. */
	const FPlaceData* GetData() const { return Built ? &Built->Data : nullptr; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	enum class EStep : uint8
	{
		Nothing,
		/** In the background. */
		Making,
		/** A few pieces each tick. */
		Showing,
		/** Waits for the ground's collision. */
		Cooking,
		Ready
	};
	using FBuiltPointer = TSharedPtr<FPlaceBuilt, ESPMode::ThreadSafe>;
	using FMeshPointer = TSharedPtr<UE::Geometry::FDynamicMesh3, ESPMode::ThreadSafe>;
	struct FRebuild
	{
		int32 Chunk = 0;
		TFuture<FMeshPointer> Mesh;
	};
	struct FCrater
	{
		FVector2D Where = FVector2D::ZeroVector;
		double Radius = 0.0;
		int32 Seed = 0;
	};

	struct FTankFire
	{
		int32 Stage = 0;
		/** Seconds until it goes off, below 0 if it is not about to. */
		float Fuse = -1.f;
		float SinceLeak = 10.f;
		/** Whose shell started it. */
		FBlast Cause;
	};

	static FBuiltPointer Make(const FString& File, bool bNight);
	void Clear();
	/** True when everything is there. */
	bool ShowSome();
	void ShowTreesAndCars();
	UPlaceMeshComponent* AddPiece(bool bSolid, bool bShadow);
	UInstancedStaticMeshComponent* AddCopies(UStaticMesh* Mesh, bool bShadow);

	virtual bool FindFuelTank(const FVector& Near, FVector& OutPoint) const override;
	void HandleBlast(const FBlast& Blast);
	void HurtHouses(const FBlast& Blast);
	/** Tells the others what a fuel tank does now, and lets it blow up a moment later. */
	void HurtTank(int32 Index, const FBlast& Blast);
	/** Burning tanks get weaker by themselves, then go off and heat their neighbours. */
	void BurnTanks(float DeltaSeconds);
	void HurtTreesAndCars(const FBlast& Blast);
	void AddCrater(const FBlast& Blast);
	void RebuildSome();

	EStep Step = EStep::Nothing;
	FText PlaceName;
	FBuiltPointer Built;
	TFuture<FBuiltPointer> Making;
	double StartTime = 0.0;
	double CookStart = 0.0;
	int32 NextPiece = 0;

	/** The ground first, one for each chunk. */
	UPROPERTY() TArray<TObjectPtr<UPlaceMeshComponent>> Pieces;
	/** Null where nobody lives. */
	UPROPERTY() TArray<TObjectPtr<UPlaceMeshComponent>> HousePieces;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> TreePieces;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> CarPieces;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Wrecks;
	UPROPERTY() TObjectPtr<UPlaceMeshComponent> CraterPiece;

	/** By house. */
	TMap<int32, FTankFire> TankFires;
	TArray<int32> ChunksToRebuild;
	TArray<FRebuild> Rebuilds;
	TArray<FCrater> Craters;
	bool bCratersChanged = false;
};
