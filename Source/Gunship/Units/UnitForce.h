#pragma once

#include "CoreMinimal.h"
#include "Shared/GunshipBases.h"
#include "UnitForce.generated.h"

class AAirFlight;
class ABoatUnit;
class AVanUnit;
class AGroundUnit;
class APickupUnit;
class UGunshipHub;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** Makes and steps all units, and does what they share: paths, sight, bullets, rockets, missiles, puffs of smoke. */
UCLASS()
class AUnitForce : public AForceBase
{
	GENERATED_BODY()

public:
	AUnitForce();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	//~ AForceBase
	virtual AUnitBase* SpawnUnit(EUnitKind Kind, ETeam Team, const FVector& Where) override;
	virtual AUnitBase* SpawnTruck(const FVector& Where, const FVector& Target, int32 Riders) override;
	virtual void GetUnits(ETeam Team, TArray<AUnitBase*>& Out) const override;
	virtual int32 CountAlive(ETeam Team) const override;
	virtual void CallPickup(const FVector& Where) override;
	virtual void ClearAll() override;
	virtual void ShowRocket(const FVector& From, const FVector& To, float Speed) override;
	virtual void ShowMissile(const FVector& From, APlaneBase* Prey, const FVector& PreyAt) override;

	/** The radio van of Wrong Turn, right there and not somewhere near. */
	AVanUnit* SpawnVan(const FVector& Where);
	/** The player's boat, on water that its chart has found. */
	ABoatUnit* SpawnBoat(const FVector& Where);
	/** A guest's: takes in a unit that the host sent. */
	void Adopt(AGroundUnit& Unit);

	//~ For the units
	UGunshipHub* GetHub() const;
	/** Null until it has ground. */
	APlaceBase* FindPlace() const;
	APlaneBase* FindPlane() const;
	/** Height of the ground, or the height of Near if nobody knows. */
	double Ground(const FVector& Near) const;
	bool IsOpen(const FVector& Where) const;
	float Roll(float Min, float Max) { return static_cast<float>(Random.FRandRange(Min, Max)); }
	FRandomStream& GetRandom() { return Random; }
	void AskPath(AGroundUnit& Unit, const FVector& To, bool bRoads);
	AGroundUnit* FindEnemy(const AGroundUnit& Of, float& OutDistance) const;
	/** Other units do not block it. */
	bool CanSee(const FVector& From, const FVector& To, const AActor* Ignored) const;
	/** Speed that keeps people apart, cm/s. */
	FVector GetPush(const AGroundUnit& Unit, float Room) const;
	/** A living vehicle right in front of this one that should go first. */
	bool IsBlocked(const AGroundUnit& Vehicle, const FVector& Ahead) const;
	/** Open, with a view of Enemy, near a house and not where others stand already. */
	bool FindAttackSpot(const AGroundUnit& Unit, const FVector& Enemy, float MinRange, float MaxRange, FVector& Out);
	/** Average way that friendly soldiers with an order still have to go, cm. */
	float GetSquadWay() const { return SquadWay; }
	/** Difficulty, for shots at friendly units. */
	float GetDanger() const;
	/** One bullet: the hit is a roll of the dice. */
	void FireBullet(AGroundUnit& Shooter, const FVector& Muzzle, AGroundUnit& Victim, float Chance, float Damage);
	/** Somebody of the squad would get hurt there. */
	bool IsNearSquad(const FVector& Where, float Distance) const;
	void FireRocket(AGroundUnit& Shooter, const FVector& From, const FVector& To, float FlySpeed);
	void FireMissile(const FVector& From);
	/** The nearest enemy jet or helicopter in the air, or null. */
	AAirFlight* FindAircraft(const FVector& From, float Range) const;
	bool CanSeeAircraft(const FVector& From, const AAirFlight& Aircraft) const;
	/** From the squad, at the aircraft: the gunship cannot shoot upwards. */
	void FireAirMissile(const FVector& From);
	/** One rifle bullet at it. */
	void FireAirBullet(AGroundUnit& Shooter, const FVector& Muzzle, AAirFlight& Victim);
	/** Goes off later, in Tick. Things that blow up because something blew up must use it. */
	void QueueBlast(const FBlast& Blast, float Delay);
	void PuffSmoke(const FVector& Where, const FVector& Drift, float Size, float Seconds) { AddBit(Smoke, Where, Drift, Size, Seconds); }
	void PuffFire(const FVector& Where, const FVector& Drift, float Size, float Seconds) { AddBit(Fire, Where, Drift, Size, Seconds); }

private:
	struct FPathWish
	{
		TWeakObjectPtr<AGroundUnit> Unit;
		FVector To = FVector::ZeroVector;
		bool bRoads = false;
	};

	struct FFlyer
	{
		bool bMissile = false;
		bool bAstray = false;
		/** From the squad. */
		bool bOurs = false;
		bool bMisses = false;
		/** In FlyerMeshes, or -1 if all were taken. */
		int32 Mesh = INDEX_NONE;
		FVector At = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		float Age = 0.f;
		float Life = 5.f;
		float SinceSmoke = 0.f;
		ETeam Team = ETeam::Hostile;
		TWeakObjectPtr<AActor> Shooter;
		/** What a missile is after. A guest does not have the planes of others, only the place. */
		TWeakObjectPtr<APlaneBase> Prey;
		FVector PreyAt = FVector::ZeroVector;
	};

	struct FBit
	{
		FVector At = FVector::ZeroVector;
		FVector Drift = FVector::ZeroVector;
		float Age = 0.f;
		float Life = 0.f;
		float Size = 0.f;
	};

	struct FBitPool
	{
		TArray<FBit> Bits;
		int32 Next = 0;
		bool bBusy = false;
	};

	struct FLateBlast
	{
		FBlast Blast;
		float In = 0.f;
	};

	void HandleBlast(const FBlast& Blast);
	/** One of the players' planes. */
	APlaneBase* PickPrey();
	void AddRocket(AActor* Shooter, ETeam Team, const FVector& From, const FVector& To, float FlySpeed);
	bool bGuest = false;
	bool HasRoom(ETeam Team) const;
	AGroundUnit* Spawn(UClass* Class, EUnitKind Kind, ETeam Team, const FVector& Where);
	/** A nearby open point if Where is in a house. False if there is none. */
	bool FindSpawnPoint(const FVector& Where, FVector& Out);
	UInstancedStaticMeshComponent* MakeBits(UStaticMesh* Mesh, int32 Count, float Warmth, FBitPool& Pool);
	void StepPaths();
	void StepFlyers(float Dt);
	void StepBlasts(float Dt);
	void StepBits(FBitPool& Pool, UInstancedStaticMeshComponent* Mesh, float Dt);
	void AddBit(FBitPool& Pool, const FVector& Where, const FVector& Drift, float Size, float Seconds);
	int32 TakeFlyerMesh(bool bMissile);
	/** Picks the man of the squad who takes the launcher. */
	void StepAirDefence(float Dt);
	float AirDefenceIn = 6.f;
	float AirWordIn = 0.f;
	void FreeFlyerMesh(int32 Index);
	void MeasureSquad();
	void TidyBodies();

	UPROPERTY() TArray<TObjectPtr<AGroundUnit>> Units;
	UPROPERTY() TObjectPtr<APickupUnit> Pickup;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> FlyerMeshes;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SmokeMesh;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FireMesh;

	TArray<FPathWish> Wishes;
	TArray<FFlyer> Flyers;
	TArray<FLateBlast> LateBlasts;
	TArray<FTransform> BitPlaces;
	FBitPool Smoke;
	FBitPool Fire;
	FRandomStream Random;
	int32 NextNumber = 0;
	float SquadWay = 0.f;
	float MeasureIn = 0.f;
};
