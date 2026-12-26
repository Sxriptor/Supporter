#pragma once

#include "CoreMinimal.h"

class UAudioComponent;

enum class EGroundSound : uint8
{
	Shot,
	/** Magazine out, magazine in, bolt. */
	MagOut,
	MagIn,
	Bolt,
	Step,
	/** A bullet that goes by. */
	Whiz,
	/** A bullet that does not. */
	Hurt,
	HitMark,
	Count
};

/**
 * Close sounds the plane's side has no use for. Made from noise when first needed, so there is no asset to import or cook.
 * Everything else comes from Audio/.
 */
class FGroundSounds
{
public:
	void Play(const UObject* Context, EGroundSound Sound, float Volume = 1.f, float Pitch = 1.f);
	/** A generated sound does not know when it is over, so somebody has to stop it. */
	void Step(float DeltaSeconds);
	void StopAll();

private:
	struct FPlaying
	{
		TWeakObjectPtr<UAudioComponent> Sound;
		float Left = 0.f;
	};

	static const TArray<int16>& GetSamples(EGroundSound Sound);

	TArray<FPlaying> Playing;
};
