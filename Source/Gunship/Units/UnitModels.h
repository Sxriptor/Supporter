#pragma once

#include "CoreMinimal.h"
#include "Shared/GunshipTypes.h"

class UStaticMesh;

/** All low poly models of units, made once. They face +X. People are 1.25 times life size, to be readable from the plane. */
namespace UnitModels
{
	inline constexpr float ManScale = 1.25f;
	/** Above the feet, cm, with the scale. */
	inline constexpr float HipHeight = 80.f * ManScale;
	inline constexpr float ShoulderHeight = 130.f * ManScale;
	inline constexpr float ManHeight = 178.f * ManScale;

	/** Origin between the feet. */
	UStaticMesh* Infected(int32 Look, bool bArms);
	UStaticMesh* Torso(ETeam Team, int32 Look);
	/** Origin at the hip. */
	UStaticMesh* Leg(ETeam Team, int32 Look);
	/** Origin between the shoulders. Holds the weapon along +X; the arms of civilians hang down. */
	UStaticMesh* Arms(ETeam Team, EUnitKind Kind, int32 Look);
	/** Small glowing ball: the strobe and the glint of a launcher. */
	UStaticMesh* Glow();

	UStaticMesh* VehicleBody(EUnitKind Kind, bool bWreck);
	UStaticMesh* VehicleEngine(EUnitKind Kind, bool bWreck);
	/** Gun and gunner of the technical, turret of the armor. Origin on the turning axis. */
	UStaticMesh* VehicleTurret(EUnitKind Kind, bool bWreck);
	/** Two wheels, origin in the middle of the axle. */
	UStaticMesh* Axle();
	UStaticMesh* TruckRiders();

	UStaticMesh* PickupBody();
	UStaticMesh* PickupEngine();
	UStaticMesh* PickupRotor();
	UStaticMesh* PickupTailRotor();

	UStaticMesh* Rocket();
	UStaticMesh* Missile();
	/** Balls of 1 m across, scaled by whoever shows them. */
	UStaticMesh* SmokeBit();
	UStaticMesh* FireBit();
}
