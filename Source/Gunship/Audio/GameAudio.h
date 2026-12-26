#pragma once

#include "CoreMinimal.h"

class UAudioComponent;
class USceneComponent;
class USoundWave;

/**
 * Plays /Game/Gunship/Sounds/<name> on this machine only, so call it on every machine that should hear it.
 * Safe to call at any time: a missing sound, a world without audio or a dedicated server means silence.
 */
namespace GameAudio
{
	/** Once, in the world. Reach is how far it can be heard, cm. Outlives WorldContext, so a breaking rock may use it. */
	GUNSHIP_API void PlayAt(const UObject* WorldContext, FName Sound, const FVector& Location, float Volume = 1.f, float Reach = 4000.f);
	/** Once, for this player only, such as a button. */
	GUNSHIP_API void Play2D(const UObject* WorldContext, FName Sound, float Volume = 1.f);
	/**
	 * Goes on until it is stopped or the component's owner is gone. Null if there is nothing to hear.
	 * It does not destroy itself: FadeOut and FadeIn it as often as needed.
	 */
	GUNSHIP_API UAudioComponent* AttachLoop(USceneComponent* To, FName Sound, float Volume = 1.f, float Reach = 4000.f);

	/**
	 * For this player only, with a handle to stop it, change it or ask IsPlaying. Loops are welcome. Null if there is nothing to hear.
	 * Unlike Play2D it stands still while the game is paused, unless bInPause. Kept, it can be stopped and played again.
	 */
	GUNSHIP_API UAudioComponent* Start(const UObject* WorldContext, FName Sound, float Volume = 1.f, float Pitch = 1.f, bool bKeep = false, bool bInPause = false);
	/** Once, equally loud from any distance, but heard from the direction of Location. For mono sounds. */
	GUNSHIP_API void PlayToward(const UObject* WorldContext, FName Sound, const FVector& Location, float Volume = 1.f, float Pitch = 1.f);

	/** Null if there is no such sound. A name that is meant to loop always comes back looping. */
	GUNSHIP_API USoundWave* Find(FName Sound);
	/** By name: *_loop, music_* and amb_*. */
	GUNSHIP_API bool IsLoop(FName Sound);
}
