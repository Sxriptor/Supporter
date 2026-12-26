#pragma once

#include "CoreMinimal.h"
#include "Shared/GunshipBases.h"
#include "GunshipPawn.generated.h"

class UCameraComponent;
class UGunshipShells;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

/** The plane and its gunner: circles the town and shows the sensor camera on its left side. */
UCLASS()
class AGunshipPawn : public APlaneBase
{
	GENERATED_BODY()

public:
	AGunshipPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

	//~ APlaneBase
	virtual FSensorView GetView() const override;
	virtual void SetOrbitCenter(const FVector& Center) override;
	virtual void SetInControl(bool bOn) override;
	virtual void SetVision(EVision New) override;
	virtual void TakeMissileHit() override;
	virtual bool AreFlaresOut() const override;

private:
	struct FGunState
	{
		int32 Rounds = 0;
		/** Seconds until the next round may leave. */
		float Wait = 0.f;
		/** Seconds of a full reload left, 0 if loaded. */
		float Reload = 0.f;
		float Idle = 0.f;
		/** Part of a round put back while idle. */
		float TopUp = 0.f;
	};

	//~ Every frame, in this order
	void MovePlane(float DeltaSeconds);
	void RunGuns(float DeltaSeconds);
	void Aim(float DeltaSeconds);
	void PlaceCamera(float DeltaSeconds);
	void Shoot(float DeltaSeconds);

	void FireRound();
	void ChooseGun(int32 Index);
	void Flare();
	float WantedAltitude() const;
	double GroundAt(const FVector& Where) const;
	/** Along the view. Always finds something: far ground is worked out if there is no collision. */
	FVector FindAim(const FVector& Direction, bool& bSolid) const;
	bool IsPlaying() const;

	//~ -AutoFire
	void AutoAim(float DeltaSeconds);
	void PickAutoTarget();
	double NearestFriend(const FVector& Where) const;

	//~ Keys
	bool CanUseKeys() const;
	void OnMouseX(float Value);
	void OnMouseY(float Value);
	void OnFire();
	void OnFireEnd();
	void OnZoom();
	void OnGun1();
	void OnGun2();
	void OnGun3();
	void OnNextGun();
	void OnLastGun();
	void OnVisionKey();
	void OnNightKey();
	void OnThermalKey();
	void OnFlareKey();

	void OnMissile(const FVector& From);

	UPROPERTY() TObjectPtr<USceneComponent> Body;
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Glow;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Flash;
	UPROPERTY() TObjectPtr<UGunshipShells> Shells;

	//~ Flight
	FVector OrbitCenter = FVector::ZeroVector;
	FVector WantedCenter = FVector::ZeroVector;
	FVector CenterVelocity = FVector::ZeroVector;
	/** Compass bearing from the middle to the plane, radians. */
	double OrbitAngle = 0.8;
	float FlyHeight = 100000.f;
	bool bHeightKnown = false;
	float PlaneYaw = 0.f;
	/** Runs with the game, for all the wobbling. */
	float Clock = 0.f;

	//~ Camera
	FVector Eye = FVector::ZeroVector;
	/** The spot the gyro holds. */
	FVector Track = FVector::ZeroVector;
	/** Where a round would land now. */
	FVector AimHit = FVector::ZeroVector;
	bool bAimSolid = false;
	float LostTrack = 0.f;
	float LookYaw = 0.f;
	float LookPitch = -40.f;
	/** Degrees still to turn, for a little weight. */
	FVector2D Mouse = FVector2D::ZeroVector;
	float Fov = 36.f;
	float Zoom = 0.f;
	bool bTight = false;
	/** 1 is a howitzer shot. */
	float Kick = 0.f;
	float Rattle = 0.f;

	//~ Weapons
	FGunState Guns[3];
	int32 Gun = 0;
	bool bTrigger = false;
	/** So that a short click is never lost. */
	bool bPressed = false;
	float FlashLeft = 0.f;

	//~ State
	bool bInControl = false;
	bool bVisionChosen = false;
	EVision Vision = EVision::WhiteHot;
	EVision LastHot = EVision::WhiteHot;
	float Hull = 1.f;
	int32 Flares = 6;
	float FlareRecharge = 0.f;
	double FlaresUntil = -1.0;
	/** When each missile on its way should have arrived. */
	TArray<double> Missiles;
	float AutoFlare = 0.f;

	//~ -AutoFire
	bool bAutoFire = false;
	TWeakObjectPtr<AUnitBase> AutoTarget;
	FVector AutoLast = FVector::ZeroVector;
	FVector AutoVelocity = FVector::ZeroVector;
	float AutoTime = 0.f;
	int32 AutoTurn = 0;
	bool bAutoShoot = false;
};
