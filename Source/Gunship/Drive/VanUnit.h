#pragma once

#include "CoreMinimal.h"
#include "Units/GroundUnit.h"
#include "VanUnit.generated.h"

class USpotLightComponent;

/** What the driver's hands and feet do. */
struct FVanInput
{
	/** -1 (left) to 1. */
	float Steer = 0.f;
	/** 1 forward, -1 brake and then reverse. */
	float Gas = 0.f;
	bool bHandbrake = false;
};

/** The radio van. A friendly unit, so everybody down there shoots at it. ADriveVan sits in it and tells it what to do. */
UCLASS()
class AVanUnit : public AGroundUnit
{
	GENERATED_BODY()

public:
	virtual void Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber) override;
	virtual float GetExposure() const override { return 1.5f; }
	virtual float GetGirth() const override { return 130.f; }
	virtual void NearMiss() override { ++ShotsPast; }
	int32 ShotsPast = 0;

	/** Before it drives off. */
	void Face(float NewYaw);
	void Drive(const FVanInput& Input, float Dt);
	/** Off for the one who sits in it, who has a cab around the head instead. */
	void ShowShell(bool bShow);
	void SetLamps(bool bOn);

	/** cm/s, below 0 in reverse. */
	float GetSpeed() const { return static_cast<float>(FVector2D::DotProduct(Motion, Forward())); }
	/** How much it slides sideways, cm/s. */
	float GetSlip() const { return static_cast<float>(FVector2D::CrossProduct(Forward(), Motion)); }
	/** Degrees, of the front wheels. */
	float GetWheel() const { return Wheel; }
	bool IsOffRoad() const { return bOffRoad; }
	void SetOffRoad(bool bOff) { bOffRoad = bOff; }
	/** 0 to 1, full tank is 1. */
	float Fuel = 1.f;
	/** How far a full tank goes, cm. */
	double Range = 300000.0;
	/** The last knock, for the camera: goes down by itself. */
	float Knock = 0.f;
	int32 RunOver = 0;

protected:
	virtual void Live(float Dt) override;
	virtual void Dead(float Dt) override;
	virtual void Die(const FBlast& Cause) override;

private:
	FVector2D Forward() const { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))); }
	void Step1(const FVanInput& Input, float Dt);
	void Collide(const FVector& Old, FVector& At);
	void HitPeople();
	void Settle(FVector At, float Dt);
	void Bang(float Into, const TCHAR* What);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> BodyPart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> EnginePart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Axles[2];
	UPROPERTY() TObjectPtr<USpotLightComponent> Lamps[2];
	FVector2D Motion = FVector2D::ZeroVector;
	FQuat Tilt = FQuat::Identity;
	float Wheel = 0.f;
	float WheelTurn = 0.f;
	float Left = 0.f;
	float PuffIn = 0.f;
	double BangAt = -10.0;
	bool bOffRoad = false;
};
