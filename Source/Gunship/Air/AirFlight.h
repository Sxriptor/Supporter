#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Shared/GunshipHub.h"
#include "AirFlight.generated.h"

class AAirFlight;
class APlayerController;
class UAudioComponent;
class UCameraComponent;
class UGunshipShells;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class SWidget;

struct FAirCommand
{
	float Forward = 0, Side = 0, Lift = 0, Turn = 0, Pitch = 0;
	/** Degrees in this frame, for a helicopter flown by a player. */
	float Bank = 0;
	bool bBoost = false, bSeek = false;
	bool bFire = false, bRocket = false, bFlare = false, bView = false;
	FVector Aim = FVector::ZeroVector;
};

/** Where an aircraft is, for those who do not fly it. */
USTRUCT()
struct FAirState
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize At = FVector::ZeroVector;
	/** cm a second */
	UPROPERTY() FVector_NetQuantize Motion = FVector::ZeroVector;
	UPROPERTY() FRotator Turn = FRotator::ZeroRotator;
	/** 1 flares out, 2 full power */
	UPROPERTY() uint8 Flags = 0;
};

/** A gun round of a guest, on its way to the host. */
USTRUCT()
struct FAirShot
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	/** On Struck if there is one, else in the world. */
	UPROPERTY() FVector_NetQuantize To = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<AAirFlight> Struck;
	UPROPERTY() bool bHit = false;
};

UCLASS()
class AAirFlight : public APlaneBase
{
	GENERATED_BODY()
public:
	AAirFlight();
	void Launch(bool bAutomatic, bool bEnemy = false, bool bFast = false);
	UPROPERTY(Replicated) bool bHostile = false;
	bool IsJet() const { return bJet; }
	/** Flown into something, not shot down. Known at the host. */
	bool HasCrashed() const { return bCrashed; }
	bool IsUp() const { return SentHull > 0.f; }
	/** Rough air. A guest's own PC flies the guest's aircraft, so it does nothing there. */
	void Gust(const FVector& Push) { if (IsFlownHere()) Motion += Push; }
	/** How much the mouse does, 1 is normal, and whether up is down. Kept between games. */
	static float GetFeel();
	static bool IsInverted();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void Tick(float Seconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual FSensorView GetView() const override { return Display; }
	virtual void SetVision(EVision Mode) override;
	virtual void TakeMissileHit() override { Pending += 35; }
	virtual void ShowRound(const FGunRound& Round) override;
	virtual bool AreFlaresOut() const override { return Burn > 0; }
	virtual float TakeDamage(float Amount, const FDamageEvent&, AController*, AActor*) override;

private:
	friend class SAirHud;

	//~ The view, in AirCockpit.cpp
	/** Of the pilot, in the aircraft. */
	FVector GetEye() const { return bJet ? FVector(200,0,80) : FVector(190,0,50); }
	void DressCockpit();
	void MoveCamera(float Dt);
	void StepSound(float Dt);
	void StopSound();
	/** Corners of a screen on the board and of the glass, in the world: left up, right up, right down, left down. */
	void GetPane(int32 Index, FVector (&Out)[4]) const;
	void GetGlass(FVector (&Out)[4]) const;
	/** The hull as others see it. */
	UPROPERTY() TObjectPtr<UStaticMesh> Skin;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> GripPart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HandlePart;
	UPROPERTY() TObjectPtr<UAudioComponent> EngineSound;
	UPROPERTY() TObjectPtr<UAudioComponent> WindSound;
	bool bSoundTried = false;
	/** Where the pilot looks, apart from ahead. */
	FRotator HeadTurn = FRotator::ZeroRotator, Peek = FRotator::ZeroRotator;
	FVector Sway = FVector::ZeroVector;
	FVector2D Hand = FVector2D::ZeroVector;
	FQuat Chase = FQuat::Identity;
	bool bChaseSet = false;
	float Rumble = 0, Reach = 1700;

	//~ The player's controls
	/** Of a jet: X rolls, Y pulls, -1 to 1. The mouse moves it and it comes back by itself. */
	FVector2D Stick = FVector2D::ZeroVector, MouseStick = FVector2D::ZeroVector, KeyStick = FVector2D::ZeroVector;
	/** Of a helicopter: degrees of pitch and roll the hand asked for that are not flown yet. */
	FVector2D Owed = FVector2D::ZeroVector;
	/** Holds place and height. The pilot switches it on, any tilt switches it off. */
	bool bHover = false;
	float HoverPush = 0;
	double GForce = 1;
	/** Degrees a second a helicopter comes round because it is banked. */
	double Bended = 0;
	float AirBrake = 0, Flown = 0;
	bool bStalled = false, bPullUp = false, bKeysAsked = false;
	TWeakObjectPtr<AAirFlight> Locked;
	/** A player's jet: the stick turns it as far and as often as they like. */
	void FlyStick(const FAirCommand& I, float Dt, FRotator& R, const FVector& At);

	bool bCrashed = false;
	UPROPERTY() TObjectPtr<UCameraComponent> Lens;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Motor;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Blades;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Panel;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Sparks;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Beacon;
	TSharedPtr<SWidget> Readout;
	FSensorView Display;
	FVector Motion = FVector::ZeroVector;
	TWeakObjectPtr<APlaneBase> Quarry;
	float Extend = 0;
	FAirCommand Intercept(UGunshipHub& H, float Dt);
	float Attack = 8, Fuse = 0;
	bool bPlaneRun = false, bCredited = false;
	/** Missiles an enemy still has. Without any it goes home: a gunner cannot reach a jet at his own height. */
	int32 Missiles = 3;
	bool bGoingHome = false;
	void GoHome(float Dt);
	FVector Mark = FVector::ZeroVector;
	void Raid(float Dt, UGunshipHub& H);
	UPROPERTY(Replicated) bool bJet = false;

	//~ Online, in AirOnline.cpp
	/** The host's copy of what a guest flies. */
	bool IsForGuest() const;
	/** By the player at this PC, or by the computer if this is the host. */
	bool IsFlownHere() const { return HasAuthority() ? !IsForGuest() : bLocalSeat; }
	int32 GetPlayerNumber() const;
	FAirState Report() const;
	void Share(float Dt);
	void Follow(float Dt);
	void FireGun(const FVector& From, const FVector& To, bool bHit, AAirFlight* Struck, UGunshipHub& H);
	void FireRocket(const FVector& From, const FVector& Velocity, AAirFlight* Target);
	void AddRocket(const FVector& From, const FVector& Velocity, AAirFlight* Target, float Head);
	void StepRockets(float Dt, UGunshipHub& H);
	void StepFriendShells(float Dt);
	UFUNCTION(Server, Unreliable) void ServerFly(const FAirState& New);
	UFUNCTION(Server, Reliable) void ServerGun(const TArray<FAirShot>& Shots);
	UFUNCTION(Server, Reliable) void ServerRocket(FVector_NetQuantize From, FVector_NetQuantize Velocity, AAirFlight* Target);
	UFUNCTION(Server, Reliable) void ServerFlare();
	UFUNCTION(Server, Reliable) void ServerCrash(float Damage);
	UFUNCTION(NetMulticast, Reliable) void SendRocket(FVector_NetQuantize From, FVector_NetQuantize Velocity, AAirFlight* Target);
	UFUNCTION() void OnRep_State();
	UFUNCTION() void OnRep_Hull();
	UPROPERTY(ReplicatedUsing = OnRep_State) FAirState State;
	UPROPERTY(ReplicatedUsing = OnRep_Hull) float SentHull = 1.f;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> RocketGlow;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FriendGlow;
	UPROPERTY() TObjectPtr<UGunshipShells> FriendShells;
	TArray<FTransform> RocketPlaces;
	TArray<FAirShot> ToSend;
	FVector ReportedAt = FVector::ZeroVector;
	float ReportIn = 0.f;
	bool bReported = false;

	/** Damage since the last frame. True if there is nothing left to fly. */
	bool TakeHits(UGunshipHub& H);
	void Look(float Dt);
	void Dress();
	void Caption(const FText& Speaker, const FText& Words, float Seconds);
	FString Mission() const;
	FString Spoken() const;
	FString Said;
	double SaidUntil = 0;
	/** -Tour: the same moment on every PC, to compare. */
	void Log(const UGunshipHub& H);
	int32 Logged = 0;
	float Throttle = .5f, SeekTime = 0;
	FString LockText;
	void JetModel();
	void FlyJet(const FAirCommand& I, float Dt, FRotator& R, const FVector& At);
	void Seek(const FAirCommand& I, float Dt);
	void IntegrateFlight(const FAirCommand& I, float Dt, FRotator& R, FVector& At, APlaceBase* Place);
	/** A player's helicopter: turns at the rate that is asked for and stays like that. Nothing levels it. */
	void FlyAcro(const FAirCommand& I, float Dt, FRotator& R, const FVector& At);
	/** What a player hits on the way from Old to At: lands, breaks something or crashes. True if that was the end. */
	bool Touch(const FVector& Old, FVector& At, FRotator& R, float Dt, UGunshipHub& H);
	void Crash(float Damage, const TCHAR* Into);
	/** -AirTest: flies a fixed programme with the player's controls. */
	FAirCommand TestFlight(float Dt);
	/** -HandTest: sends mouse moves and keys through the game's own input, as a hand would. */
	void HandTest(APlayerController& P, float Dt);
	float TestTime = 0, TestRest = 0;
	/** The collective lever, 0 to 1. Stays where it is put. Half holds the height when level. */
	float Lever = .5f;
	float SkidTime = 0;
	bool bWrecked = false, bLanded = false;
	bool IsHandFlown() const { return !bBot && GetController(); }
	void FlyRotor(const FAirCommand& I, float Dt, FRotator& R, const FVector& At);
	double PitchRate = 0, RollRate = 0, YawRate = 0;
	double RotorTrim = 0, Collective = 1, EnginePower = .5, Airspeed = 14500;
	double Clearance = 0;
	bool bReturning = false;
	float Pending = 0, Burn = 0, Warn = 0, Reload = 0, Rack = 0, Cycle = 0, Angle = 0;
	struct FRound
	{
		FVector At, Velocity;
		float Life = 4;
		TWeakObjectPtr<AAirFlight> HeatTarget;
		bool bGuided = false;
		/** Seconds it was on its way before we heard of it. */
		float Head = 0;
		FRound(FVector From, FVector Speed) : At(From), Velocity(Speed) {}
	};
	TArray<FRound> Flying;
	int32 Rockets = 12;
	bool bBot = false, bOutside = false;
	void Blast(const FBlast& Hit);
	void Warning(const FVector& From);
	void Model();
	void Camera();
	void RefreshPilot();
	bool bLocalSeat = false;
	void Step(const FAirCommand& Input, float Dt, UGunshipHub& Hub);
	FAirCommand Controls(APlayerController& Pilot, float Dt);
	FAirCommand Auto(UGunshipHub& Hub, float Dt);
};

UCLASS()
class UAirSession : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
	/** What the player at this PC wants to fly: 0 the gunship, 1 helicopter, 2 jet. */
	static int32 GetWish();
	/** Host: out of the gunship and into what they wished for, if there is a mission on. */
	void SeatPlayer(APlayerController& Player);
private:
	void Wave(int32 Index);
	void ClearSupport();
	void Phase(EMissionPhase State);
};
