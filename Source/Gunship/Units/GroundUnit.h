#pragma once

#include "CoreMinimal.h"
#include "Shared/GunshipBases.h"
#include "GroundUnit.generated.h"

class AUnitForce;
class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;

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
	virtual void TakeBlast(const FBlast& Blast);
	void Hurt(float Damage, const FBlast& Cause);
	/** A bullet went by. */
	virtual void NearMiss() {}
	/** Where to aim at it. */
	virtual FVector GetChest() const;
	/** How easy it is to hit: 1 is a man standing in the open. */
	virtual float GetExposure() const { return 1.f; }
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
	float Health = 30.f;
	float MaxHealth = 30.f;
	float Clock = 0.f;
	float DeadFor = 0.f;
	float Yaw = 0.f;
	float Speed = 0.f;
	bool bAlive = true;
	bool bGone = false;

private:
	float ThinkIn = 0.f;
	float ThinkGap = 0.f;
};
