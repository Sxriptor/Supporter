#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Units/DinghyUnit.h"
#include "BoatUnit.generated.h"

class UPointLightComponent;
class USpotLightComponent;

/** What the hand on the tiller does. */
struct FBoatInput
{
	/** -1 (left) to 1. */
	float Steer = 0.f;
	/** 1 forward, -1 brake and then reverse. */
	float Gas = 0.f;
	bool bBoost = false;
};

/** The player's boat: the patrol's hull in other colours. ADriveBoat sits in it and tells it what to do. */
UCLASS()
class ABoatUnit : public ADinghyUnit
{
	GENERATED_BODY()

public:
	virtual void Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber) override;
	virtual void NearMiss() override { ++ShotsPast; }
	/** Three people and a big orange tube. */
	virtual float GetExposure() const override { return 2.2f; }

	void Face(float NewYaw);
	void Drive(const FBoatInput& Input, float Dt);
	/** One round from the nearer of the two gunners, to where the player looks. True if it hit an enemy. */
	bool Shoot(const FVector& Eye, const FVector& Way, bool bHelp);
	void Aim(float WorldYaw) { AimYaw = WorldYaw - Yaw; }
	void SetLamp(bool bOn);
	void Mend(float Part) { Health = FMath::Min(MaxHealth, Health + MaxHealth * Part); }

	/** cm/s, below 0 in reverse. */
	float GetSpeed() const { return Speed; }
	bool IsBoosting() const { return bBoosting; }
	/** 0 to 1, comes back by itself. */
	float Boost = 1.f;
	/** The last knock, for the camera: goes down by itself. */
	float Knock = 0.f;
	int32 ShotsPast = 0;
	int32 Rounds = 0, Hits = 0;

protected:
	virtual void Think(float Gap) override {}
	virtual void Live(float Dt) override {}

private:
	void Ram();
	void Bang(float Into);

	UPROPERTY() TObjectPtr<USpotLightComponent> Lamp;
	FVector2D Motion = FVector2D::ZeroVector;
	double BangAt = -10.0;
	bool bBoosting = false;
};

/** Floats and can be seen from afar: a crate to fish out, or the buoy at the landing. */
UCLASS()
class ABoatProp : public AActor
{
	GENERATED_BODY()

public:
	ABoatProp();
	void Make(bool bBuoy);
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Shape;
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	double Level = 0.0;
	float PuffIn = 0.f;
	bool bLanding = false;
};
