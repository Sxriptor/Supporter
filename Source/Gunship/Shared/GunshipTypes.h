#pragma once

#include "CoreMinimal.h"
#include "GunshipTypes.generated.h"

/** What the sensor shows. */
UENUM()
enum class EVision : uint8
{
	/** Plain colour camera. */
	Day,
	/** Green image intensifier. */
	Night,
	/** Thermal, hot is white. */
	WhiteHot,
	/** Thermal, hot is black. */
	BlackHot
};

UENUM()
enum class EGunWeapon : uint8
{
	/** 25 mm rotary cannon: a stream of small rounds. */
	Gun25,
	/** 40 mm autocannon: slow thumps, small blasts. */
	Gun40,
	/** 105 mm howitzer: one huge shell, long reload. */
	Gun105,
	/** Fired by somebody on the ground. */
	Ground
};

UENUM()
enum class ETeam : uint8
{
	Friendly,
	Hostile,
	Civilian
};

UENUM()
enum class EUnitKind : uint8
{
	Rifleman,
	/** Carries a rocket launcher, dangerous to vehicles and buildings. */
	Rocketeer,
	/** Fires missiles at the plane. */
	MissileTeam,
	/** Pickup with a mounted gun. */
	Technical,
	/** Truck that brings riflemen. */
	Truck,
	/** Takes several 40 mm hits. */
	Armor,
	/** The friendly pick-up at the end. */
	Helicopter,
	Dinghy
};

UENUM()
enum class EMissionPhase : uint8
{
	/** Behind the main menu: the plane circles by itself. */
	Menu,
	Loading,
	Briefing,
	Playing,
	Won,
	Lost
};

/** Something went off. Buildings, units, effects and sounds all react to it. */
struct FBlast
{
	FVector Location = FVector::ZeroVector;
	/** cm. Full damage at the middle, none at the rim. */
	float Radius = 100.f;
	float Damage = 10.f;
	EGunWeapon Weapon = EGunWeapon::Gun25;
	/** Whose fault it is. */
	ETeam Team = ETeam::Friendly;
	/** A bullet from a player on the ground, not from the squad's own people. */
	bool bByPlayer = false;

	float DamageAt(const FVector& Place) const
	{
		return Damage * FMath::Clamp(1.f - static_cast<float>(FVector::Dist(Place, Location)) / FMath::Max(Radius, 1.f), 0.f, 1.f);
	}
};

/** A fuel tank was hit, or its fire got worse. */
struct FTankHurt
{
	/** The same number each time for the same tank. */
	int32 Id = 0;
	/** 1 leaks and smokes, 2 burns, 3 blew up. */
	int32 Stage = 1;
	/** On the ground. */
	FVector Middle = FVector::ZeroVector;
	/** cm */
	float Radius = 1500.f;
	float Height = 1000.f;
	/** Where the shell went in, and away from the tank there. */
	FVector Leak = FVector::ZeroVector;
	FVector Out = FVector::UpVector;
};

/** One round of a plane's gun, for the other players to see. */
struct FGunRound
{
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
	EGunWeapon Weapon = EGunWeapon::Gun25;
	/** Goes off at To even if nothing is there. */
	bool bBurstAtTo = false;
	/** Player id. */
	int32 Shooter = INDEX_NONE;
};

/** For the HUD. */
struct FSensorView
{
	EVision Vision = EVision::WhiteHot;
	EGunWeapon Weapon = EGunWeapon::Gun25;
	/** Rounds left before a reload, and in a full load. */
	int32 Rounds = 0;
	int32 RoundsFull = 0;
	/** 1 is ready, less is reloading. For all three guns, in the order of EGunWeapon. */
	float Ready[3] = {1.f, 1.f, 1.f};
	/** Degrees across, and 0 (wide) to 1 (tight). */
	float Fov = 40.f;
	float Zoom = 0.f;
	/** Degrees. */
	float PlaneHeading = 0.f;
	float LookAzimuth = 0.f;
	float LookElevation = 0.f;
	/** cm */
	float Altitude = 0.f;
	float SlantRange = 0.f;
	FVector Aim = FVector::ZeroVector;
	/** 1 is unhurt. */
	float Hull = 1.f;
	int32 Flares = 0;
	bool bMissileComing = false;
};
