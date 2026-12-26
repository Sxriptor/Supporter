#pragma once

#include "CoreMinimal.h"
#include "Shared/GunshipBases.h"
#include "GroundGunner.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

enum class EStrikeAnswer : uint8
{
	OnItsWay,
	/** This gun is not ready. */
	Busy,
	/** Own people are too near. Asking again soon means yes. */
	DangerClose,
	/** No mission right now. */
	NotNow,
	/** A player is at the guns: they see the mark and decide themselves. */
	Marked
};

/**
 * Sits in the plane while the player is on the ground. It takes the plane's place in the hub and passes everything on to it,
 * but keeps the guns and flares for itself: it fires where the player asks, covers the squad on its own and decoys missiles.
 * That way the plane does not have to know that nobody is flying it.
 */
UCLASS()
class AGroundGunner : public APlaneBase
{
	GENERATED_BODY()

public:
	AGroundGunner();

	/** Becomes Hub->Plane. Without a real one it is a guest's: a plane to look at, that shows what others fire. */
	void TakeOver(APlaneBase* InReal);
	/** Another player sits at the guns of a gunship: this one holds fire. */
	void SetQuiet(bool bOn) { bQuiet = bOn; }
	/** Guest: the host's crew fires for us, so that the display knows when the gun is ready again. */
	void NoteStrike(int32 Gun);
	/** Gun is 0 to 2: 25, 40, 105 mm. */
	EStrikeAnswer AskStrike(int32 Gun, const FVector& Where);
	/** 1 is ready. */
	float GetReady(int32 Gun) const;
	/** Seconds until the last strike that was asked for hits, below 0 if there is none. */
	float GetTimeToImpact() const;
	/** Sounds are mixed for what the plane looks at: that is where the player is. */
	void SetListener(const FVector& Where) { Listener = Where; }

	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	//~ APlaneBase
	virtual FSensorView GetView() const override;
	virtual void SetOrbitCenter(const FVector& Center) override;
	virtual void SetInControl(bool bOn) override;
	virtual void SetVision(EVision New) override;
	virtual void TakeMissileHit() override;
	virtual bool AreFlaresOut() const override;
	virtual void ShowRound(const FGunRound& Round) override;

private:
	struct FRound
	{
		int32 Gun = 0;
		FVector From = FVector::ZeroVector;
		FVector To = FVector::ZeroVector;
		/** Seconds until it leaves the barrel. */
		float Wait = 0.f;
		float Age = 0.f;
		float Flight = 1.f;
		bool bFired = false;
		bool bAsked = false;
		/** The player asked twice, although friends are close. */
		bool bInsisted = false;
		/** Fired by somebody else: no blast. */
		bool bShown = false;
	};
	/** Circles by itself, there is no plane to follow. */
	void Circle(float Dt);
	bool bQuiet = false;
	bool bShowOnly = false;
	double CircleAngle = 0.0;

	void AddRounds(int32 Gun, const FVector& Where, int32 Count, float Wait, bool bAsked, bool bInsisted = false);
	void StepRounds(float Dt);
	void DrawRounds();
	void StepFlares(float Dt);
	/** Shoots at what is far enough from everybody that matters. */
	void CoverSquad(float Dt);
	double NearestFriend(const FVector& Where) const;
	void HandleMissile(const FVector& From);
	void HandleKill(AUnitBase* Unit, const FBlast& Cause);
	int32 HeldBack = 0;
	bool IsPlaying() const;

	UPROPERTY() TObjectPtr<USceneComponent> Base;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Tracers;
	UPROPERTY() TObjectPtr<APlaneBase> Real;

	TArray<FRound> Rounds;
	TArray<FTransform> Places;
	/** Seconds until each gun may be asked again. */
	float Cooling[3] = {0.f, 0.f, 0.f};
	int32 LastGun = 0;
	float CoverIn = 6.f;
	FVector Listener = FVector::ZeroVector;
	EVision Vision = EVision::Day;

	/** What was refused last, and for how long a second request counts as a yes. */
	int32 DangerGun = INDEX_NONE;
	FVector DangerPlace = FVector::ZeroVector;
	float DangerFor = 0.f;

	int32 Flares = 6;
	float FlareRecharge = 0.f;
	/** Seconds until the crew reacts, below 0 if nothing is coming. */
	float FlareIn = -1.f;
	float FlaresFor = 0.f;
	float MissileFor = 0.f;
};
