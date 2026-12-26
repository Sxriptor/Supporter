#pragma once

#include "CoreMinimal.h"
#include "Units/GroundUnit.h"
#include "VehicleUnit.generated.h"

/** Technical, truck and armor. */
UCLASS()
class AVehicleUnit : public AGroundUnit
{
	GENERATED_BODY()

public:
	virtual void Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber) override;
	/** Trucks: brings them near InTarget, then drives home and is gone. */
	void LoadRiders(const FVector& InTarget, int32 Count);
	virtual float GetExposure() const override { return 1.5f; }

	virtual void OrderMove(const FVector& Where) override;
	virtual void OrderHold() override;
	virtual bool HasArrived() const override { return !bOrder; }

protected:
	virtual void Think(float Gap) override;
	virtual void Live(float Dt) override;
	virtual void Dead(float Dt) override;
	virtual void Die(const FBlast& Cause) override;
	virtual void PathFailed() override;
	virtual void Pack(FUnitState& Out) const override;
	virtual void Unpack(const FUnitState& In) override;
	virtual void Mime(float Dt) override;

private:
	void ThinkTruck(float Gap);
	void PickGoal(const FVector& Enemy);
	void GoTo(const FVector& Where);
	void Drive(float Dt);
	/** Wheels and dust. */
	void RollAlong(float Dt);
	void Fight(float Dt);
	void SetWarmth(float Body, float Engine);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> BodyPart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> EnginePart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> TurretPart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> RidersPart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> AxleFront;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> AxleRear;

	enum class ETrip : uint8 { Coming, Unloading, Leaving };
	ETrip Trip = ETrip::Coming;
	TWeakObjectPtr<AGroundUnit> Target;
	float Distance = 0.f;
	bool bSees = false;
	bool bOrder = false;
	bool bHold = false;
	bool bHalt = false;
	bool bBlocked = false;
	int32 Riders = 0;
	int32 Fails = 0;
	int32 BurstLeft = 0;
	FVector Goal = FVector::ZeroVector;
	FVector Home = FVector::ZeroVector;
	FQuat Tilt = FQuat::Identity;
	FVector HalfSize = FVector(270, 95, 100);
	float TopSpeed = 1300.f;
	float WheelTurn = 0.f;
	float TurretYaw = 0.f;
	float WantTurret = 0.f;
	float RiderIn = 0.f;
	float LeavingFor = 0.f;
	float AskIn = 0.f;
	float StayFor = 0.f;
	float ShotIn = 0.f;
	float BurstIn = 2.f;
	float PuffIn = 0.f;
	float CoolIn = 0.f;
	//~ The jump when it is hit
	float HopSpeed = 0.f;
	float HopHeight = 0.f;
	float HopRoll = 0.f;
};
