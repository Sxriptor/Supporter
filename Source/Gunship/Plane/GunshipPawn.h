#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Shared/GunshipBases.h"
#include "GunshipPawn.generated.h"

class UCameraComponent;
class UGunshipShells;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
struct FGunshipShell;

/** One round on its way from a guest to the host. */
USTRUCT()
struct FSentRound
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize To = FVector::ZeroVector;
	UPROPERTY() uint8 Gun = 0;
	UPROPERTY() bool bBurstAtTo = false;
};

/** Keeps the circle of a guest's plane the same on both sides. */
USTRUCT()
struct FSentOrbit
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize Center = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize Wanted = FVector::ZeroVector;
	UPROPERTY() float Angle = 0.f;
	/** 0 until the host filled it in. */
	UPROPERTY() uint8 Count = 0;
};

/** The plane and its gunner: circles the town and shows the sensor camera on its left side. */
UCLASS()
class AGunshipPawn : public APlaneBase
{
	GENERATED_BODY()

public:
	AGunshipPawn();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

	//~ APlaneBase
	virtual FSensorView GetView() const override;
	virtual void SetOrbitCenter(const FVector& Center) override;
	virtual void SetInControl(bool bOn) override;
	virtual void SetVision(EVision New) override;
	virtual void TakeMissileHit() override;
	virtual bool AreFlaresOut() const override;
	virtual void ShowRound(const FGunRound& Round) override;

	/** Half a circle away from the first plane, for the second player and so on. */
	void TakeSeat(int32 Seat);
	/** Also for others who want to draw it. */
	static FGunshipShell MakeShell(const FGunRound& Round);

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

	//~ Online. The gunner's own machine aims, loads and flies; the host flies along and decides what is hit
	/** This is the host's copy of a guest's plane. */
	bool IsForGuest() const;
	int32 GetPlayerNumber() const;
	void TickForGuest(float DeltaSeconds);
	void SendOrbit();
	UFUNCTION(Server, Reliable) void ServerFire(const TArray<FSentRound>& Rounds);
	UFUNCTION(Server, Reliable) void ServerFlare();
	UFUNCTION() void OnRep_Orbit();
	UFUNCTION() void OnRep_Control();
	UFUNCTION() void OnRep_Hull();

	UPROPERTY(ReplicatedUsing = OnRep_Orbit) FSentOrbit SentOrbit;
	UPROPERTY(ReplicatedUsing = OnRep_Control) bool bSentControl = false;
	UPROPERTY(ReplicatedUsing = OnRep_Hull) float SentHull = 1.f;
	TArray<FSentRound> ToSend;
	float OrbitIn = 0.f;
	/** Radians the circle is behind, caught up slowly. */
	double AngleOff = 0.0;
	bool bOrbitKnown = false;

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
	/** The controller: a held stick keeps turning, so this needs the time. */
	void ReadStick(float DeltaSeconds);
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
