#pragma once

#include "CoreMinimal.h"
#include "Audio/EnemyVoices.h"
#include "GameFramework/Actor.h"
#include "Shared/GunshipTypes.h"
#include "SoundDirector.generated.h"

class AUnitBase;
class UAudioComponent;
class UGunshipHub;
class USoundWave;

/** Turns what happens in the hub into sound: guns, distant blasts, the plane, warnings, music and the radio. */
UCLASS()
class ASoundDirector : public AActor
{
	GENERATED_BODY()

public:
	ASoundDirector();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	/** A sound on its way up from the ground. */
	struct FLateSound
	{
		double Time = 0.0;
		FName Sound;
		FVector Where = FVector::ZeroVector;
		float Volume = 1.f;
		float Pitch = 1.f;
	};

	struct FRadioCall
	{
		FName Id;
		int32 Priority = 0;
		/** Not worth saying after this. */
		double Expires = 0.0;
	};

	enum class ERadioState : uint8 { Silent, Opening, Talking };

	void HandleShot(EGunWeapon Weapon, const FVector& Muzzle);
	void HandleBlast(const FBlast& Blast);
	void HandleGroundShot(const FVector& From, const FVector& To, ETeam Team);
	void HandleCollapse(const FVector& Where);
	void HandleMissile(const FVector& From);
	void HandleFlares();
	void HandleUnitKilled(AUnitBase* Unit, const FBlast& Cause);
	void HandleUiSound(FName What);
	void HandlePhase(EMissionPhase Phase);
	void HandleRadio(FName Id);

	double Now() const;
	/** After a part of the real travel time, and quieter the further it is from where the camera looks. */
	void PlayFromGround(FName Sound, const FVector& Where, float Volume, float Pitch, float Floor);
	void PlayLateSounds();
	/** A guest's own crew. The host's is in Mission/. */
	void SayOwn(FName Line, double Pause);
	void HandleVision(EVision Vision);
	void DropCasing(FName Sound, double Delay, float Volume, float Pitch);
	void WatchPlane();
	void SetWarning(bool bOn);
	void StopGun25(bool bTail);
	void StopLoop(TObjectPtr<UAudioComponent>& Loop, float Seconds);
	void UpdateLevels(float DeltaSeconds);

	void UpdateRadio();
	void StartTalking();
	/** Ends the line on the air. */
	void CutRadio();

	UPROPERTY() TObjectPtr<UAudioComponent> PlaneLoop;
	UPROPERTY() TObjectPtr<UAudioComponent> WindLoop;
	UPROPERTY() TObjectPtr<UAudioComponent> Gun25Loop;
	UPROPERTY() TObjectPtr<UAudioComponent> WarningLoop;
	UPROPERTY() TObjectPtr<UAudioComponent> Music;
	UPROPERTY() TObjectPtr<UAudioComponent> Voice;
	/** Keeps every sound in memory, so nothing is loaded in the middle of a fight. */
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Loaded;

	TArray<FLateSound> LateSounds;
	double LastShot25 = -10.0;
	double LastShot40 = -10.0;
	double LastBlast25 = -10.0;
	double LastBlast40 = -10.0;
	double LastCrack = -10.0;
	double LastCollapse = -10.0;
	/** When the crew starts to load the 105, below 0 if not. */
	double ReloadSoundAt = -1.0;
	/** Spent brass on its way to the floor. */
	struct FCasing
	{
		double Time = 0.0;
		FName Sound;
		float Volume = 1.f;
		float Pitch = 1.f;
	};
	TArray<FCasing> Casings;
	double FirstShot25 = -10.0;
	FEnemyVoices EnemyVoices;
	TMap<FName, double> OwnSaid;
	EGunWeapon OwnGun = EGunWeapon::Gun25;
	EVision OwnVision = EVision::Day;
	bool bOwnMissile = false;
	double WarningEnds = 0.0;
	bool bGun25 = false;
	bool bWarning = false;
	bool bMissileSeen = false;
	bool bInMenu = false;
	float LastHull = 1.f;
	float LastReady[3] = {1.f, 1.f, 1.f};
	float AppliedVolume = -1.f;
	/** 1, less while somebody talks. */
	float Duck = 1.f;

	/** Places in the table of lines, by id. */
	TMap<FName, TArray<int32>> Takes;
	TMap<FName, int32> LastTake;
	TMap<FName, double> LastSaid;
	TArray<FRadioCall> Queue;
	FRadioCall OnAir;
	ERadioState RadioState = ERadioState::Silent;
	/** When the present step of the radio is over. */
	double RadioNext = 0.0;
};
