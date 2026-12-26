#pragma once

#include "CoreMinimal.h"
#include "Units/GroundUnit.h"
#include "SoldierUnit.generated.h"

/** Everybody on foot: squad, riflemen, rocketeers, missile teams, civilians. Moved and animated in code. */
UCLASS()
class ASoldierUnit : public AGroundUnit
{
	GENERATED_BODY()

public:
	virtual void Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber) override;
	virtual void TakeBlast(const FBlast& Blast) override;
	virtual void NearMiss() override;
	virtual float GetExposure() const override;
	virtual bool IsTarget() const override { return bAlive && !bAboard && !bIndoors; }

	virtual void OrderMove(const FVector& Where) override;
	virtual void OrderHold() override;
	virtual bool HasArrived() const override;
	virtual void LeaveHouse(const FVector& Inside, const FVector& Door, float Delay) override;

	bool HasOrder() const { return bOrder; }
	/** cm, as the crow flies. */
	float GetWayLeft() const;

	/** Runs there whatever happens. */
	void GoAboard(const FVector& Door);
	void StopBoarding() { bBoarding = false; }
	/** In the helicopter: alive, but out of sight and out of reach. */
	void SetAboard();
	FTransform HelmetPose() const;
	bool IsAboard() const { return bAboard; }
	/** A player is this soldier and moves it, so the legs go by that. */
	virtual void Carry(float InSpeed) override { CarriedSpeed = InSpeed; CarriedFor = 0.3f; }
	/** One of the squad stops, aims and sends a missile after an enemy aircraft. */
	bool CanTakeLauncher() const { return AimFor <= 0.f && DiveFor <= 0.f && !bBoarding; }
	void TakeLauncher() { AimFor = 2.2f; }

protected:
	virtual void Think(float Gap) override;
	virtual void Live(float Dt) override;
	virtual void Dead(float Dt) override;
	virtual void Die(const FBlast& Cause) override;
	virtual void PathFailed() override;
	virtual void Pack(FUnitState& Out) const override;
	virtual void Unpack(const FUnitState& In) override;
	virtual void Mime(float Dt) override { Pose(Dt); }

private:
	bool bZombie = false;
	float CarriedSpeed = 0.f, CarriedFor = 0.f;
	UPROPERTY() TObjectPtr<class USpotLightComponent> Headlamp;
	void ThinkSquad();
	void ThinkHostile(float Gap);
	void ThinkMissile();
	void ThinkCivilian();
	/** Asks for a path to the order if there is none. */
	void FollowOrder();
	void Scatter(const FVector& From, float Seconds, float MinWay, float MaxWay);
	void Walk(float Dt);
	void Fight(float Dt);
	/** Rifles at a helicopter, if there is nothing on the ground to shoot at. */
	void FightAircraft(float Dt);
	/** What a launcher points at. */
	const APlaneBase* FindAirTarget() const;
	void Pose(float Dt);
	/** Body turned by this much around its middle. -90 is face down, 90 on the back. */
	void SetBodyPitch(float Pitch, float Sink);
	FVector GetMuzzle() const;

	UPROPERTY() TObjectPtr<USceneComponent> Body;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> TorsoPart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ArmsPart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LegLeft;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LegRight;
	/** Strobe of the squad, glint of a missile team. */
	UPROPERTY() TObjectPtr<UStaticMeshComponent> GlowPart;

	TWeakObjectPtr<AGroundUnit> Target;
	float Distance = 0.f;
	bool bSees = false;

	//~ Orders
	bool bOrder = false;
	bool bReached = false;
	bool bHold = false;
	bool bBoarding = false;
	bool bAboard = false;
	/** Still in the house it came from. */
	bool bIndoors = false;
	float LeaveIn = 0.f;
	FVector Doorstep = FVector::ZeroVector;
	FVector OrderPlace = FVector::ZeroVector;
	FVector Goal = FVector::ZeroVector;
	/** Path wanted again after this. */
	float AskIn = 0.f;
	int32 Fails = 0;

	//~ What it is doing. Timers in seconds, over at 0.
	bool bHalt = true;
	bool bScatterAsk = false;
	float WantSpeed = 300.f;
	float DiveFor = 0.f;
	float ScatterFor = 0.f;
	float StandFor = 0.f;
	float AdvanceFor = 0.f;
	float CalmFor = 0.f;
	float WanderIn = 0.f;
	float SpotIn = 0.f;
	float RelocateIn = 10.f;
	float HaltAt = 6000.f;
	FVector SpotEnemy = FVector::ZeroVector;
	/** Bullets close by, wears off. */
	float Stress = 0.f;
	FVector Push = FVector::ZeroVector;

	//~ Weapon
	int32 BurstLeft = 0;
	float ShotIn = 0.f;
	float BurstIn = 1.f;
	float MissileIn = 8.f;
	float AimFor = 0.f;

	//~ Looks
	float Stride = 0.f;
	float Crouch = 0.f;
	float Prone = 0.f;
	float ArmPitch = -35.f;
	float BodyPitch = 0.f;
	float Warmth = 0.8f;
	bool bFlying = false;
	FVector Fling = FVector::ZeroVector;
	float Spin = 0.f;
	float FallTo = 90.f;
};
