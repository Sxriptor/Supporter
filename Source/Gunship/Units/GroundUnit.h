#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Shared/GunshipBases.h"
#include "GroundUnit.generated.h"

class AUnitForce;
class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** Who it is. Never changes. */
USTRUCT()
struct FUnitIdentity
{
	GENERATED_BODY()

	UPROPERTY() EUnitKind Kind = EUnitKind::Rifleman;
	UPROPERTY() ETeam Team = ETeam::Hostile;
	UPROPERTY() int32 Number = INDEX_NONE;
};

/** What a guest needs to draw it, several times a second. */
USTRUCT()
struct FUnitState
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize At = FVector::ZeroVector;
	UPROPERTY() uint16 Pitch = 0;
	UPROPERTY() uint16 Yaw = 0;
	UPROPERTY() uint16 Roll = 0;
	UPROPERTY() uint16 Turret = 0;
	/** In 16 cm/s. */
	UPROPERTY() uint8 Speed = 0;
	/** 255 is unhurt. */
	UPROPERTY() uint8 Health = 255;
	/** Means what the kind of unit wants. */
	UPROPERTY() uint8 Flags = 0;
};

/** How it died, so that the body flies the same way over there. */
USTRUCT()
struct FUnitDeath
{
	GENERATED_BODY()

	UPROPERTY() bool bDead = false;
	UPROPERTY() bool bByPlayer = false;
	UPROPERTY() ETeam Team = ETeam::Friendly;
	UPROPERTY() EGunWeapon Weapon = EGunWeapon::Ground;
	UPROPERTY() float Radius = 0.f;
	UPROPERTY() FVector_NetQuantize At = FVector::ZeroVector;
};

/** What all units share: health, a path to follow, a box to be hit, being dead. The force steps them, they do not tick. */
UCLASS(Abstract)
class AGroundUnit : public AUnitBase
{
	GENERATED_BODY()

public:
	AGroundUnit();

	/** Right after the spawn. Makes the model. */
	virtual void Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber);
	void Step(float Dt);
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	/** On a guest's machine: builds what the host spawned. */
	void Adopt(AUnitForce& InForce);
	virtual void TakeBlast(const FBlast& Blast);
	void Hurt(float Damage, const FBlast& Cause);
	/** A bullet from a player on the ground. */
	virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* By, AActor* Causer) override;
	/** A bullet went by. */
	virtual void NearMiss() {}
	/** Where to aim at it. */
	virtual FVector GetChest() const;
	/** How easy it is to hit: 1 is a man standing in the open. */
	virtual float GetExposure() const { return 1.f; }
	/** From its middle to its side, for the infected who want to get at it, cm. */
	virtual float GetGirth() const { return 0.f; }
	/** Can be shot at by others. */
	virtual bool IsTarget() const { return bAlive; }
	void GivePath(bool bFound, TArray<FVector>& Points);

	/** Straight to nothing, without being killed. */
	void Retire();
	bool IsGone() const { return bGone; }
	float GetDeadTime() const { return DeadFor; }
	int32 GetNumber() const { return Number; }

	//~ AUnitBase
	virtual bool IsAlive() const override { return bAlive; }
	virtual float GetHealth() const override { return bAlive ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f; }

protected:
	/** A few times a second. Gap is the time since the last one. */
	virtual void Think(float Gap) {}
	virtual void Live(float Dt) {}
	virtual void Dead(float Dt) {}
	virtual void Die(const FBlast& Cause) {}
	virtual void PathFailed() {}
	//~ Online: the host packs, a guest unpacks and only draws
	virtual void Pack(FUnitState& Out) const {}
	virtual void Unpack(const FUnitState& In) {}
	virtual void Mime(float Dt) {}

	UStaticMeshComponent* AddPart(USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Where, float Warmth, bool bShadow);
	void SetBox(const FVector& HalfSize);
	bool HasPath() const { return Path.IsValidIndex(PathAt); }
	void DropPath() { Path.Reset(); PathAt = 0; }
	void AskPath(const FVector& To, bool bRoads);
	AUnitForce& GetForce() const { return *Force; }
	float Roll(float Min, float Max) const;

	UPROPERTY() TObjectPtr<USceneComponent> Base;
	UPROPERTY() TObjectPtr<UBoxComponent> Box;
	UPROPERTY() TObjectPtr<AUnitForce> Force;

	TArray<FVector> Path;
	int32 PathAt = 0;
	bool bAsking = false;
	/** Given at spawn, unique. */
	int32 Number = 0;
	/** A guest's copy. */
	bool bMime = false;
	float Health = 30.f;
	float MaxHealth = 30.f;
	float Clock = 0.f;
	float DeadFor = 0.f;
	float Yaw = 0.f;
	float Speed = 0.f;
	bool bAlive = true;
	bool bGone = false;

private:
	void Share();
	void Follow(float Dt);
	UFUNCTION() void OnRep_State();
	UFUNCTION() void OnRep_Death();

	UPROPERTY(Replicated) FUnitIdentity Identity;
	UPROPERTY(ReplicatedUsing = OnRep_State) FUnitState State;
	UPROPERTY(ReplicatedUsing = OnRep_Death) FUnitDeath Death;
	//~ Glides from one state to the next
	FVector ShownAt = FVector::ZeroVector;
	FQuat ShownTurn = FQuat::Identity;
	double LastState = 0.0;
	float Since = 0.f;
	float Span = 0.1f;

	float ThinkIn = 0.f;
	float ThinkGap = 0.f;
};
