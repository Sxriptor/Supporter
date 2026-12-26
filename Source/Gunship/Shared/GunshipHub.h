#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Shared/GunshipBases.h"
#include "GunshipHub.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnHubEvent);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnBlast, const FBlast&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnShot, EGunWeapon, const FVector& /*Muzzle*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnUnitKilled, AUnitBase*, const FBlast& /*Cause*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnGroundShot, const FVector& /*From*/, const FVector& /*To*/, ETeam);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnVision, EVision);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPlace, const FVector&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnWhat, FName);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnTank, const FTankHurt&);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnCaption, const FText& /*Speaker*/, const FText& /*Words*/, float /*Seconds*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPhase, EMissionPhase);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPickup, bool /*bLeft: false when it landed, true when it flew off with the squad*/);

/** How the systems find and tell each other things. One for each world, never null in a game world. */
UCLASS()
class UGunshipHub : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UGunshipHub* Get(const UObject* Context);

	//~ Set by the things themselves in BeginPlay. May be null at any time.
	UPROPERTY() TObjectPtr<APlaceBase> Place;
	UPROPERTY() TObjectPtr<APlaneBase> Plane;
	UPROPERTY() TObjectPtr<AForceBase> Force;

	//~ Mission state: written by Mission/ only (through SetPhase and friends), read by all
	EMissionPhase Phase = EMissionPhase::Loading;
	bool bNight = true;
	FText Objective;
	/** Where the squad is headed, for the marker. Zero if nowhere. */
	FVector ObjectivePlace = FVector::ZeroVector;
	int32 Kills = 0;
	int32 VehicleKills = 0;
	int32 Score = 0;
	int32 SquadAlive = 0;
	int32 SquadTotal = 0;
	/** Seconds in play. */
	float MissionTime = 0.f;
	/** Why it was lost. */
	FText EndReason;

	//~ Events
	FOnHubEvent OnPlaceReady;
	/** Use Explode() to send it. */
	FOnBlast OnBlast;
	/** One of the plane's guns fired. */
	FOnShot OnShot;
	/** Somebody on the ground fired a rifle or machine gun: tracers and distant cracks. */
	FOnGroundShot OnGroundShot;
	FOnUnitKilled OnUnitKilled;
	FOnVision OnVision;
	/** A house came down. */
	FOnPlace OnCollapse;
	/** Fuel tanks: leaking, burning, blowing up. */
	FOnTank OnTank;
	/** Launched at the plane from here. */
	FOnPlace OnMissile;
	FOnHubEvent OnFlares;
	/** Say something on the radio by line id, see Docs/RADIO.md. Audio/ plays it and sends OnCaption. */
	FOnWhat OnRadio;
	FOnCaption OnCaption;
	FOnPhase OnPhase;
	FOnPickup OnPickup;
	/** Interface sounds and small feedback: "click", "hover", "switch", "dry". */
	FOnWhat OnUiSound;

	void Explode(const FBlast& Blast) { OnBlast.Broadcast(Blast); }
	void Radio(FName Line) { OnRadio.Broadcast(Line); }
	void SetPhase(EMissionPhase New);
};
