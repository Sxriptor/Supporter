#include "Ground/GroundSounds.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"

namespace GroundSoundsLocal
{
	constexpr int32 Rate = 44100;
	constexpr int32 MostAtOnce = 14;

	/** Noise through a simple low pass (0 to 1, 1 is all of it), fading at Decay per second. */
	void AddNoise(TArray<float>& Out, float Start, float Loud, float Decay, float Open, int32 Seed)
	{
		FRandomStream Random(Seed);
		float Low = 0.f;
		const int32 First = FMath::RoundToInt32(Start * Rate);
		for (int32 Index = First; Index < Out.Num(); ++Index)
		{
			const float Time = static_cast<float>(Index - First) / Rate;
			Low += (Random.FRandRange(-1.f, 1.f) - Low) * Open;
			// A millisecond to rise, or it only clicks
			Out[Index] += Low * Loud * FMath::Exp(-Decay * Time) * FMath::Min(Time * 1000.f, 1.f);
		}
	}

	/** A tone that slides from one pitch to the other. */
	void AddTone(TArray<float>& Out, float Start, float Loud, float Decay, float From, float To)
	{
		float Phase = 0.f;
		const int32 First = FMath::RoundToInt32(Start * Rate);
		for (int32 Index = First; Index < Out.Num(); ++Index)
		{
			const float Time = static_cast<float>(Index - First) / Rate;
			Phase += UE_TWO_PI * (To + (From - To) * FMath::Exp(-Decay * Time)) / Rate;
			Out[Index] += FMath::Sin(Phase) * Loud * FMath::Exp(-Decay * Time) * FMath::Min(Time * 1000.f, 1.f);
		}
	}

	TArray<int16> Make(EGroundSound Sound)
	{
		TArray<float> Mix;
		const auto Length = [&Mix](float Seconds) { Mix.SetNumZeroed(FMath::RoundToInt32(Seconds * Rate)); };
		float Peak = 0.8f;
		switch (Sound)
		{
		case EGroundSound::Shot:
			Length(0.55f);
			AddNoise(Mix, 0.f, 1.2f, 55.f, 0.9f, 1);
			AddNoise(Mix, 0.f, 2.2f, 17.f, 0.22f, 2);
			AddNoise(Mix, 0.05f, 1.f, 8.f, 0.06f, 3);
			AddTone(Mix, 0.f, 0.9f, 26.f, 190.f, 55.f);
			Peak = 0.92f;
			break;
		case EGroundSound::MagOut:
			Length(0.2f);
			AddNoise(Mix, 0.f, 0.8f, 70.f, 0.5f, 4);
			AddNoise(Mix, 0.05f, 0.5f, 30.f, 0.25f, 5);
			Peak = 0.4f;
			break;
		case EGroundSound::MagIn:
			Length(0.22f);
			AddNoise(Mix, 0.f, 0.5f, 60.f, 0.3f, 6);
			AddNoise(Mix, 0.07f, 1.f, 60.f, 0.6f, 7);
			AddTone(Mix, 0.07f, 0.5f, 60.f, 420.f, 260.f);
			Peak = 0.5f;
			break;
		case EGroundSound::Bolt:
			Length(0.25f);
			AddNoise(Mix, 0.f, 0.7f, 60.f, 0.8f, 8);
			AddNoise(Mix, 0.1f, 1.f, 65.f, 0.7f, 9);
			AddTone(Mix, 0.1f, 0.3f, 50.f, 1500.f, 1100.f);
			Peak = 0.45f;
			break;
		case EGroundSound::Step:
			Length(0.16f);
			AddNoise(Mix, 0.f, 1.f, 42.f, 0.1f, 10);
			AddNoise(Mix, 0.02f, 0.25f, 40.f, 0.6f, 11);
			Peak = 0.3f;
			break;
		case EGroundSound::Whiz:
			Length(0.2f);
			AddNoise(Mix, 0.f, 0.9f, 80.f, 1.f, 12);
			AddTone(Mix, 0.f, 0.35f, 18.f, 3200.f, 900.f);
			Peak = 0.5f;
			break;
		case EGroundSound::Hurt:
			Length(0.3f);
			AddNoise(Mix, 0.f, 1.f, 22.f, 0.12f, 13);
			AddTone(Mix, 0.f, 0.9f, 16.f, 130.f, 60.f);
			Peak = 0.75f;
			break;
		default:
			Length(0.07f);
			AddTone(Mix, 0.f, 1.f, 60.f, 1900.f, 1700.f);
			Peak = 0.3f;
			break;
		}
		float Highest = 0.001f;
		for (const float Value : Mix)
		{
			Highest = FMath::Max(Highest, FMath::Abs(Value));
		}
		TArray<int16> Samples;
		Samples.Reserve(Mix.Num());
		const int32 Fade = Rate / 100;
		for (int32 Index = 0; Index < Mix.Num(); ++Index)
		{
			const float End = FMath::Min(static_cast<float>(Mix.Num() - Index) / Fade, 1.f);
			Samples.Add(static_cast<int16>(FMath::Clamp(Mix[Index] / Highest * Peak * End, -1.f, 1.f) * 32000.f));
		}
		return Samples;
	}
}

const TArray<int16>& FGroundSounds::GetSamples(EGroundSound Sound)
{
	check(IsInGameThread());
	static TArray<int16> Known[static_cast<int32>(EGroundSound::Count)];
	TArray<int16>& Samples = Known[static_cast<int32>(Sound)];
	if (Samples.IsEmpty())
	{
		Samples = GroundSoundsLocal::Make(Sound);
	}
	return Samples;
}

void FGroundSounds::Play(const UObject* Context, EGroundSound Sound, float Volume, float Pitch)
{
	UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
	if (!World || !World->GetAudioDeviceRaw() || Volume <= 0.f || Playing.Num() >= GroundSoundsLocal::MostAtOnce)
	{
		return;
	}
	const TArray<int16>& Samples = GetSamples(Sound);
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>();
	Wave->SetSampleRate(GroundSoundsLocal::Rate);
	Wave->NumChannels = 1;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Effects;
	Wave->bLooping = false;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * sizeof(int16));
	if (UAudioComponent* Made = UGameplayStatics::CreateSound2D(World, Wave, Volume, Pitch))
	{
		Made->Play();
		FPlaying& New = Playing.AddDefaulted_GetRef();
		New.Sound = Made;
		New.Left = static_cast<float>(Samples.Num()) / GroundSoundsLocal::Rate / FMath::Max(Pitch, 0.1f) + 0.1f;
	}
}

void FGroundSounds::Step(float DeltaSeconds)
{
	for (int32 Index = Playing.Num() - 1; Index >= 0; --Index)
	{
		Playing[Index].Left -= DeltaSeconds;
		if (Playing[Index].Left <= 0.f)
		{
			if (UAudioComponent* Sound = Playing[Index].Sound.Get())
			{
				Sound->Stop();
			}
			Playing.RemoveAtSwap(Index);
		}
	}
}

void FGroundSounds::StopAll()
{
	Step(1000.f);
}
