#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

/** Everything the ground player sees from close by. Real size, +X is ahead. */
namespace GroundModels
{
	/** Where the rifle's things are, seen from its own origin: the top of the grip. */
	inline const FVector RifleMuzzle(69.0, 0.0, 1.0);
	/** Middle of the red dot sight. */
	inline const FVector RifleSight(5.0, 0.0, 10.0);

	UStaticMesh* Rifle();
	UStaticMesh* Pistol();
	UStaticMesh* PistolSlide();
	UStaticMesh* PistolMagazine();
	/** Its own part, so that it can be taken out. Same origin as the rifle. */
	UStaticMesh* Magazine();
	/** The hand under the barrel and the hand at the grip, same origin as the rifle. */
	UStaticMesh* LeftArm();
	UStaticMesh* RightArm();
	/** Soft ball of 1 m across that glows. */
	UStaticMesh* Flash();
	/** Dull ball of 1 m across, for dust. */
	UStaticMesh* Dust();
	/** The gunship as it looks from below. */
	UStaticMesh* Plane();

	/** Things to hide behind. */
	inline constexpr int32 PropKinds = 4;
	/** Origin on the ground, in the middle. OutHalf is half of the box that stops bullets. */
	UStaticMesh* Prop(int32 Kind, FVector& OutHalf);
}
