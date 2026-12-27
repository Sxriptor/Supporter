#pragma once

#include "CoreMinimal.h"
#include "Ground/GroundSounds.h"
#include "Shared/GunshipBases.h"
#include "DriveBoat.generated.h"

class ABoatUnit;
class FBoatChart;
class SBoatHud;
class UAudioComponent;
class UCameraComponent;
struct FBoatInput;

/** The player in the boat: the camera behind it, the keys, the trigger. The boat itself is an ABoatUnit. */
UCLASS()
class ADriveBoat : public APlaneBase
{
	GENERATED_BODY()

public:
	ADriveBoat();
	void Begin(ABoatUnit& InBoat, TSharedPtr<FBoatChart> InChart);
	ABoatUnit* GetBoat() const { return Boat; }
	const FBoatChart* GetChart() const { return Chart.Get(); }
	bool AreKeysShown() const { return bKeys || Driven < 20.f; }
	/** Seconds since a round last hit somebody. */
	double GetSinceHit() const;
	FString GetSaid() const;

	/** Where to go, for the display and the test driver. Set by the mission. */
	TArray<FVector> Line;
	/** All that is left to fish out. */
	TArray<FVector> Marks;

	//~ APlaneBase
	virtual FSensorView GetView() const override;
	virtual void SetVision(EVision Vision) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	FBoatInput Controls(APlayerController& Player, float Dt);
	/** Drives and shoots by itself, for tests: -BoatBot. */
	FBoatInput Auto(float Dt);
	void MoveCamera(float Dt);
	void StepGun(float Dt);
	void StepSound(float Dt);
	void Caption(const FText& Speaker, const FText& Words, float Seconds);

	UPROPERTY() TObjectPtr<UCameraComponent> Lens;
	UPROPERTY() TObjectPtr<ABoatUnit> Boat;
	UPROPERTY() TObjectPtr<UAudioComponent> Engine;
	UPROPERTY() TObjectPtr<UAudioComponent> Wind;
	TSharedPtr<FBoatChart> Chart;
	TSharedPtr<SBoatHud> Hud;
	FGroundSounds Sounds;
	EVision Shown = EVision::Day;
	/** From the bow. */
	FRotator Head = FRotator::ZeroRotator;
	double ChaseYaw = 0.0;
	FString Said;
	double SaidUntil = 0.0, HitAt = -100.0;
	float LookIdle = 10.f;
	float Driven = 0.f;
	float ShotIn = 0.f;
	float Kick = 0.f;
	float Stuck = 0.f, Backing = 0.f;
	bool bFire = false;
	bool bBack = false;
	bool bKeys = false;
	bool bLamp = false;
	bool bBot = false;
	bool bSoundTried = false;
};
