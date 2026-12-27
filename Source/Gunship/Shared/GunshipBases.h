#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Shared/GunshipTypes.h"
#include "GunshipBases.generated.h"

/** The ground: a real place or a made up one. Real class: APlaceWorld in World/. */
UCLASS(Abstract)
class APlaceBase : public AActor
{
	GENERATED_BODY()

public:
	/** Starts loading Content/Places/<Id>.json. Broadcasts UGunshipHub::OnPlaceReady when there is ground with collision. */
	virtual void LoadPlace(FName Id) {}
	virtual bool IsReady() const { return false; }
	/** Such as "OUARZAZATE, MOROCCO". */
	virtual FText GetPlaceName() const { return FText::GetEmpty(); }
	/** Name of the street here, empty if nobody knows it. */
	virtual FString GetStreet(const FVector& Near) const { return FString(); }
	/** The town is a square from -Extent to +Extent, cm. Terrain goes on far beyond it. */
	virtual float GetExtent() const { return 80000.f; }
	/** True only over mapped water outside bridges. Elevation in cm. */
	virtual bool WaterSurface(const FVector& At, double& Z) const { return false; }
	/** The same, and under bridges too: they lie flat on the water, and a boat with a player in it has to get past them. */
	virtual bool WaterUnder(const FVector& At, double& Z) const { return WaterSurface(At, Z); }
	virtual float GroundZ(double X, double Y) const { return 0.f; }
	/** Around houses and water. Points are on the ground. False if there is no way. */
	virtual bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath, bool bPreferRoads = false) const { return false; }
	/** Not in a house or in water. */
	virtual bool IsOpen(const FVector& Where) const { return true; }
	/** Open ground between these distances from Near, reachable from the middle of the town. */
	virtual bool FindOpenPoint(const FVector& Near, float MinDistance, float MaxDistance, FRandomStream& Random, FVector& OutPoint) const { return false; }
	/** Online, for a guest: the host says what a house looks like now (0 whole to 3 rubble). Loud: with dust and noise. */
	virtual void SetHouse(int32 Index, uint8 Damage, bool bLoud) {}
	/** The nearest fuel tank that still stands: its middle, on the ground. */
	virtual bool FindFuelTank(const FVector& Near, FVector& OutPoint) const { return false; }
	/** The same on a road. */
	/** A standing house that people can come out of: a point inside it and the open ground in front of it. */
	virtual bool FindDoor(const FVector& Near, float MinDistance, float MaxDistance, FRandomStream& Random, FVector& OutInside, FVector& OutDoor) const { return false; }
	virtual bool FindRoadPoint(const FVector& Near, float MinDistance, float MaxDistance, FRandomStream& Random, FVector& OutPoint) const { return false; }
};

/** The player's plane. Real class: AGunshipPawn in Plane/. */
UCLASS(Abstract)
class APlaneBase : public APawn
{
	GENERATED_BODY()

public:
	virtual FSensorView GetView() const { return FSensorView(); }
	/** Where the plane circles around. It drifts there slowly. */
	virtual void SetOrbitCenter(const FVector& Center) {}
	/** Off behind the menu: no guns, no input, a slow camera. */
	virtual void SetInControl(bool bOn) {}
	virtual void SetVision(EVision Vision) {}
	/** A missile got through. */
	virtual void TakeMissileHit() {}
	/** True for a few seconds after flares went out: missiles in the air lose the plane. */
	virtual bool AreFlaresOut() const { return false; }
	/** Another player's round, only to look at. */
	virtual void ShowRound(const FGunRound& Round) {}
};

/** Anybody or anything alive on the ground. Real classes in Units/. */
UCLASS(Abstract)
class AUnitBase : public AActor
{
	GENERATED_BODY()

public:
	ETeam Team = ETeam::Hostile;
	EUnitKind Kind = EUnitKind::Rifleman;

	virtual bool IsAlive() const { return true; }
	/** 0 to 1 */
	virtual float GetHealth() const { return 1.f; }
	/** Goes there by itself, fighting on the way. */
	virtual void OrderMove(const FVector& Where) {}
	virtual void OrderHold() {}
	virtual bool HasArrived() const { return true; }
	/** Right after the spawn: waits inside, then comes out through the wall at the door. */
	virtual void LeaveHouse(const FVector& Inside, const FVector& Door, float Delay) {}
	/** Every frame while a player is this soldier: how fast they walk, for the legs that others see. */
	virtual void Carry(float Speed) {}
};

/** Makes and keeps all units. Real class: AUnitForce in Units/. */
UCLASS(Abstract)
class AForceBase : public AActor
{
	GENERATED_BODY()

public:
	/** Null if there is no room. */
	virtual AUnitBase* SpawnUnit(EUnitKind Kind, ETeam Team, const FVector& Where) { return nullptr; }
	/** A truck and similar: when it is close it stops and lets Riders riflemen out. */
	virtual AUnitBase* SpawnTruck(const FVector& Where, const FVector& Target, int32 Riders) { return nullptr; }
	/** Alive ones only. */
	virtual void GetUnits(ETeam Team, TArray<AUnitBase*>& Out) const {}
	virtual int32 CountAlive(ETeam Team) const { return 0; }
	/** The pick-up lands at Where, waits until every living friendly soldier is in, leaves. Broadcasts OnPickup. */
	virtual void CallPickup(const FVector& Where) {}
	virtual void ClearAll() {}
	//~ Online, for a guest: what flies over there, only to look at. No prey: after somebody else, who was at PreyAt
	virtual void ShowRocket(const FVector& From, const FVector& To, float Speed) {}
	virtual void ShowMissile(const FVector& From, APlaneBase* Prey, const FVector& PreyAt) {}
};
