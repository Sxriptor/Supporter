#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Shared/GunshipBases.h"
#include "GunshipHub.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnHubEvent);
#define GUNSHIP_AIR_EVENTS 1
DECLARE_MULTICAST_DELEGATE_OneParam(FOnAirWave, int32);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnAirKill, bool);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnBlast, const FBlast&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnShot, EGunWeapon, const FVector& /*Muzzle*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnUnitKilled, AUnitBase*, const FBlast& /*Cause*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnGroundShot, const FVector& /*From*/, const FVector& /*To*/, ETeam);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnVision, EVision);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPlace, const FVector&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnSquadMissile, const FVector& /*From*/, APlaneBase* /*Prey*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnWhat, FName);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnTank, const FTankHurt&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRound, const FGunRound&);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnRocket, const FVector& /*From*/, const FVector& /*To*/, float /*Speed*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnHouse, int32 /*Index*/, uint8 /*Damage*/);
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
	/** The player at this screen is down there with the squad instead of at the plane's camera. For pictures and sounds only. */
	static bool IsOnFoot(const UObject* Context);
	/** A guest in somebody else's game: shows things, decides nothing. */
	static bool IsGuest(const UObject* Context);

	//~ Set by the things themselves in BeginPlay. May be null at any time.
	UPROPERTY() TObjectPtr<APlaceBase> Place;
	/** The one of the player at this screen. */
	UPROPERTY() TObjectPtr<APlaneBase> Plane;
	/** Of all players, that one too. Only the host has them all. */
	UPROPERTY() TArray<TObjectPtr<APlaneBase>> Planes;
	UPROPERTY() TObjectPtr<AForceBase> Force;

	//~ Mission state: written by Mission/ only (through SetPhase and friends), read by all
	EMissionPhase Phase = EMissionPhase::Loading;
	bool bNight = true;
	bool bZombies = false;
	/** Id of the place, on a guest's PC the host's. */
	FName PlaceId;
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

	/** Whom the last missile is after, set just before OnMissile. */
	TWeakObjectPtr<AActor> MissilePrey;
	bool IsMissileForMe() const { return !MissilePrey.IsValid() || MissilePrey.Get() == Plane; }
	/** What a player on the ground wants shot, and the world time when they said so. */
	FVector MarkPlace = FVector::ZeroVector;
	double MarkAt = -100.0;
	void Mark(const FVector& Where);
	/** Online: the player whose tracer OnGroundShot is about, set just around it. */
	int32 Shooter = INDEX_NONE;

	//~ Events
	FOnHubEvent OnPlaceReady;
	/** Use Explode() to send it. */
	FOnBlast OnBlast;
	FOnAirWave OnAirWave;
	FOnAirKill OnAirKill;
	FOnHubEvent OnClearAir;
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
	/** The squad's answer to an enemy jet or helicopter. */
	FOnSquadMissile OnSquadMissile;
	/** When the squad last hit an enemy aircraft, to know whose kill it is. */
	double SquadAirHit = -100.0;
	FOnHubEvent OnFlares;
	//~ For the online link: every round of every plane, rockets on the ground, houses that look different now
	FOnRound OnRound;
	FOnRocket OnRocket;
	FOnHouse OnHouse;
	/** Say something on the radio by line id, see Docs/RADIO.md. Audio/ plays it and sends OnCaption. */
	FOnWhat OnRadio;
	FOnCaption OnCaption;
	/** For the online link. */
	FOnCaption OnSay;
	FOnPhase OnPhase;
	FOnPickup OnPickup;
	/** Use Mark() to send it. */
	FOnPlace OnMark;
	/** Interface sounds and small feedback: "click", "hover", "switch", "dry". */
	FOnWhat OnUiSound;

	void Explode(const FBlast& Blast) { OnBlast.Broadcast(Blast); }
	void Radio(FName Line) { OnRadio.Broadcast(Line); }
	/** Words without a recording, on every player's screen. What goes through Radio() has its own. */
	void Say(const FText& Speaker, const FText& Words, float Seconds);
	void SetPhase(EMissionPhase New);
};
