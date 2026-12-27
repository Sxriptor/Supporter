#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Ground/GroundSounds.h"
#include "Shared/GunshipTypes.h"
#include "GroundPawn.generated.h"

class AGroundGunner;
class AUnitBase;
enum class EStrikeAnswer : uint8;
class UCameraComponent;
class UCapsuleComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/** What the ground HUD shows. */
struct FGroundView
{
	float Health = 1.f;
	int32 Rounds = 0;
	int32 RoundsFull = 0;
	/** 0 to 1 while reloading, else below 0. */
	float Reload = -1.f;
	/** Degrees from the middle a bullet may go. */
	float Spread = 1.f;
	float Aim = 0.f;
	float Fov = 85.f;
	int32 StrikeGun = 0;
	/** Seconds since the player last picked or called a strike. */
	float StrikeAge = 100.f;
	bool bDown = false;
	bool bAboard = false;
	bool bNightVision = false;
	bool bCrouched = false;
	int32 Kills = 0;
	/** Seconds since these happened. */
	float SinceHit = 100.f;
	float SinceKill = 100.f;
	float SinceHurt = 100.f;
	/** World direction the last bullet that hit came from. */
	FVector HurtFrom = FVector::ZeroVector;
	/** 0 to 1, bullets going by. */
	float Suppressed = 0.f;
	FString Note;
	float NoteAge = 100.f;
};

/**
 * The player as one of the squad. The enemies, the mission and the pick-up only know units, so this pawn borrows a real squad member:
 * the unit is hidden, carried along, and takes the hits. When it dies the player goes on as the next one.
 */
UCLASS()
class AGroundPawn : public ACharacter
{
	GENERATED_BODY()

public:
	AGroundPawn();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	const AUnitBase* HelmetUnit() const { return StandIn.IsValid() ? StandIn.Get() : HelmetLink.Get(); }

	/** Host: this one belongs to a player at another PC. */
	bool IsForGuest() const;
	/** Host: another player is this squad member already. */
	static bool IsTaken(const AUnitBase& Unit, const AGroundPawn* But = nullptr);
	void SetGunner(AGroundGunner* InGunner) { Gunner = InGunner; }
	/** Goes on as this squad member. */
	void Become(AUnitBase* Unit);
	/** After everybody has moved: puts the unit where the player is. Called by UGroundGame. */
	void AfterMove(float DeltaSeconds);
	FGroundView GetView() const;
	FVector GetFeet() const;
	/** The borrowed unit, for those who list the squad. */
	const AUnitBase* GetStandIn() const { return StandIn.Get(); }

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

private:
	struct FPuff
	{
		FVector Drift = FVector::ZeroVector;
		float Age = 100.f;
		float Life = 0.4f;
		float Size = 0.2f;
	};

	//~ Every frame
	void ReadKeys(float Dt);
	void Walk(float Dt);
	void Shoot(float Dt);
	void MoveView(float Dt);
	void StepPuffs(float Dt);

	void FireRound();
	void HitUnit(AUnitBase& Unit, const FHitResult& Hit, const FVector& Way);
	/** Two in the body, one in the head. */
	static float GetDamage(const AUnitBase& Unit, bool bHead, bool bFromPistol);
	void ShowAnswer(EStrikeAnswer Answer, int32 Gun);

	//~ Online. A guest walks and aims on their own PC, the host believes where they are and decides what is hit
	UFUNCTION(Server, Reliable) void ServerRound(FVector_NetQuantize From, FVector_NetQuantize To, AUnitBase* Struck, bool bHead, bool bFromPistol);
	UFUNCTION(Server, Reliable) void ServerStrike(uint8 Gun, FVector_NetQuantize Where);
	/** The guest stands where this soldier stood: from now on the soldier is carried along. */
	UFUNCTION(Server, Reliable) void ServerHere(AUnitBase* Unit);
	UFUNCTION(Client, Reliable) void ClientAnswer(uint8 Answer, uint8 Gun);
	UFUNCTION(Client, Reliable) void ClientKill();
	/** Guest: the town is still being built when we join, and without it we would fall. */
	bool HasFloor(const AUnitBase& Unit) const;
	/** Host: not carried before the guest is there. */
	bool bWaitsForGuest = false;
	/** Host: rounds this guest may still fire, so that nobody fires a thousand a second. */
	float Allowance = 10.f;
	void Puff(const FVector& Where, const FVector& Out);
	void Die();
	void Ride();
	AUnitBase* FindNext() const;
	void ShowStandIn(bool bShow) const;
	void Note(const FString& Words);
	bool CanAct() const;
	float GetSpread() const;

	//~ Keys
	void OnMouseX(float Value);
	void OnMouseY(float Value);
	void OnFire();
	void OnReload();
	void OnCrouch();
	void OnPadRun();
	void OnNightVision();
	void OnStrike1();
	void OnStrike2();
	void OnStrike3();
	void OnNextStrike();
	void OnLastStrike();
	void OnCallStrike();
	void Turn(float Yaw, float Pitch);
	/** Turn by hand: the rifle lags behind. Degrees, right and up. */
	void Look(const FVector2D& Way);

	//~ What others do
	void HandleGroundShot(const FVector& From, const FVector& To, ETeam Team);
	void HandleBlast(const FBlast& Blast);

	//~ -GroundBot: plays by itself, for tests
	void RunBot(float Dt);
	/** A picture of a moment that matters, into Saved/Tour. Only with -GroundBot. */
	void Snap(const TCHAR* What);

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	/** Moves with recoil, breath and aim. */
	UPROPERTY() TObjectPtr<USceneComponent> Hands;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> RiflePart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> SlidePart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> MagazinePart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LeftPart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> RightPart;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> FlashPart;
	UPROPERTY() TObjectPtr<UPointLightComponent> FlashLight;
	/** Keeps the borrowed unit blind, see the constructor. */
	UPROPERTY() TObjectPtr<UCapsuleComponent> Blindfold;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> PuffParts;
	UPROPERTY() TObjectPtr<AGroundGunner> Gunner;

	TWeakObjectPtr<AUnitBase> StandIn;
	UPROPERTY(Replicated) TWeakObjectPtr<AUnitBase> HelmetLink;
	TWeakObjectPtr<AUnitBase> Helicopter;
	TArray<FPuff> Puffs;
	int32 NextPuff = 0;
	FGroundSounds Sounds;

	//~ What the keys (or the bot) want
	FVector2D WishMove = FVector2D::ZeroVector;
	bool bWishFire = false;
	bool bWishAim = false;
	bool bWishSprint = false;
	/** So that a short click is never lost. */
	bool bPressed = false;
	bool bPistol = false;
	int32 SpareRounds = 15;
	void SwapWeapon();
	void FitWeapon();

	//~ Rifle
	int32 Rounds = 30;
	float ReloadLeft = 0.f;
	int32 ReloadStep = 0;
	float ShotIn = 0.f;
	/** 0 at the hip, 1 at the eye. */
	float Aim = 0.f;
	/** Grows with every shot. */
	float Bloom = 0.f;
	float FlashLeft = 0.f;
	/** Degrees that the view still sinks back after shots. */
	float Climb = 0.f;

	//~ Body
	float EyeHeight = 190.f;
	float Stride = 0.f;
	float Clock = 0.f;
	float Kick = 0.f;
	float Shake = 0.f;
	float Sprint = 0.f;
	FVector2D Sway = FVector2D::ZeroVector;
	bool bCrouchKey = false;
	bool bPadRun = false;
	bool bDown = false;
	bool bAboard = false;
	float DownFor = 0.f;
	float LastHealth = 1.f;

	//~ For the HUD
	int32 StrikeGun = 0;
	/** When the player last did something about a strike. */
	double StrikeAt = -100.0;
	int32 Kills = 0;
	bool bNightVision = false;
	float Suppressed = 0.f;
	double HitAt = -100.0;
	double KillAt = -100.0;
	double HurtAt = -100.0;
	FVector HurtFrom = FVector::ZeroVector;
	FString NoteWords;
	double NoteAt = -100.0;

	//~ -GroundBot
	bool bBot = false;
	TArray<FVector> BotPath;
	int32 BotAt = 0;
	float BotPathIn = 0.f;
	float BotLookIn = 0.f;
	float BotStrikeIn = 10.f;
	float BotFightFor = 0.f;
	TWeakObjectPtr<AUnitBase> BotTarget;

	//~ For the log
	int32 ShotsFired = 0;
	int32 ShotsHit = 0;
	bool bWarnedNoDamage = false;
	bool bFiring = false;
	/** Shots the borrowed unit fired by itself: has to stay 0. */
	int32 Leaks = 0;
	int32 ShotsAtMe = 0;
	int32 TimesHit = 0;
	int32 Snaps = 0;
	double SnapAt = -100.0;
};
