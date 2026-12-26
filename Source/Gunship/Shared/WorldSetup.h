#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/** Puts the parts that every player's machine has on the empty map. The host does it for a mission, a guest does it for what the host plays. */
namespace WorldSetup
{
	/** By class name, so that nobody has to know the classes. Null and an error in the log if it does not work. */
	AActor* SpawnByName(UWorld& World, const TCHAR* Name);
	/** Place (which starts loading), sky, effects, sounds and units. False if there is no place. */
	bool MakeWorld(UWorld& World, FName PlaceId);
}
