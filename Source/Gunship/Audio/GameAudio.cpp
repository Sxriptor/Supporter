#include "Audio/GameAudio.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "Gunship.h"
#include "UObject/SoftObjectPath.h"

namespace GameAudioPrivate
{
	/** The world, if anybody can hear something in it. */
	UWorld* FindAudibleWorld(const UObject* Context)
	{
		UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
		const bool bAudible = World && World->IsGameWorld() && !World->bIsTearingDown && World->GetNetMode() != NM_DedicatedServer && World->GetAudioDeviceRaw();
		return bAudible ? World : nullptr;
	}

	USoundAttenuation* FindAttenuation(float Reach)
	{
		// Weak: a sound that is playing keeps its own alive
		static TMap<int32, TWeakObjectPtr<USoundAttenuation>> Known;
		const int32 Key = FMath::Clamp(FMath::RoundToInt32(Reach), 100, 1000000);
		TWeakObjectPtr<USoundAttenuation>& Entry = Known.FindOrAdd(Key);
		if (USoundAttenuation* Old = Entry.Get())
		{
			return Old;
		}
		USoundAttenuation* Made = NewObject<USoundAttenuation>();
		FSoundAttenuationSettings& Settings = Made->Attenuation;
		const float Range = static_cast<float>(Key);
		const float Near = Range * 0.08f;
		Settings.bAttenuate = true;
		Settings.bSpatialize = true;
		Settings.AttenuationShape = EAttenuationShape::Sphere;
		Settings.AttenuationShapeExtents = FVector(Near, 0.0, 0.0);
		Settings.FalloffDistance = Range - Near;
		// Far things sound dull as well as quiet
		Settings.bAttenuateWithLPF = true;
		Settings.LPFRadiusMin = Range * 0.25f;
		Settings.LPFRadiusMax = Range;
		Settings.LPFFrequencyAtMin = 20000.f;
		Settings.LPFFrequencyAtMax = 2500.f;
		Entry = Made;
		return Made;
	}

	/** For sounds that must end by themselves. */
	USoundWave* FindOneShot(FName Sound)
	{
		USoundWave* Wave = GameAudio::Find(Sound);
		if (Wave && Wave->bLooping)
		{
			UE_LOG(LogGunship, Warning, TEXT("Sound %s loops, so it needs AttachLoop"), *Sound.ToString());
			return nullptr;
		}
		return Wave;
	}
}

bool GameAudio::IsLoop(FName Sound)
{
	const FString Name = Sound.ToString();
	return Name.EndsWith(TEXT("_loop")) || Name.StartsWith(TEXT("music_")) || Name.StartsWith(TEXT("amb_"));
}

USoundWave* GameAudio::Find(FName Sound)
{
	check(IsInGameThread());
	// Looked for once, so a sound that was never made costs nothing
	static TSet<FName> Missing;
	if (Sound.IsNone() || Missing.Contains(Sound))
	{
		return nullptr;
	}
	const FString Name = Sound.ToString();
	USoundWave* Wave = Cast<USoundWave>(FSoftObjectPath(FString::Printf(TEXT("/Game/Gunship/Sounds/%s.%s"), *Name, *Name)).TryLoad());
	if (!Wave)
	{
		Missing.Add(Sound);
		UE_LOG(LogGunship, Warning, TEXT("No sound called %s"), *Name);
		return nullptr;
	}
	if (IsLoop(Sound))
	{
		Wave->bLooping = true;
		// Otherwise a loop that starts out of earshot would never be heard
		Wave->VirtualizationMode = Name.EndsWith(TEXT("_loop")) ? EVirtualizationMode::Restart : EVirtualizationMode::PlayWhenSilent;
	}
	return Wave;
}

void GameAudio::PlayAt(const UObject* WorldContext, FName Sound, const FVector& Location, float Volume, float Reach)
{
	UWorld* World = GameAudioPrivate::FindAudibleWorld(WorldContext);
	USoundWave* Wave = World ? GameAudioPrivate::FindOneShot(Sound) : nullptr;
	if (Wave && Volume > 0.f)
	{
		// The world as context, or the sound would belong to an actor that may be about to go
		UGameplayStatics::SpawnSoundAtLocation(World, Wave, Location, FRotator::ZeroRotator, Volume, FMath::FRandRange(0.93f, 1.07f), 0.f, GameAudioPrivate::FindAttenuation(Reach));
	}
}

void GameAudio::Play2D(const UObject* WorldContext, FName Sound, float Volume)
{
	UWorld* World = GameAudioPrivate::FindAudibleWorld(WorldContext);
	USoundWave* Wave = World ? GameAudioPrivate::FindOneShot(Sound) : nullptr;
	if (Wave && Volume > 0.f)
	{
		// Less than in the world: most of these are notes
		UGameplayStatics::PlaySound2D(World, Wave, Volume, FMath::FRandRange(0.985f, 1.015f));
	}
}

UAudioComponent* GameAudio::AttachLoop(USceneComponent* To, FName Sound, float Volume, float Reach)
{
	USoundWave* Wave = GameAudioPrivate::FindAudibleWorld(To) ? Find(Sound) : nullptr;
	if (!Wave)
	{
		return nullptr;
	}
	if (!Wave->bLooping)
	{
		Wave->bLooping = true;
		Wave->VirtualizationMode = EVirtualizationMode::Restart;
	}
	return UGameplayStatics::SpawnSoundAttached(Wave, To, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true,
		Volume, FMath::FRandRange(0.96f, 1.04f), 0.f, GameAudioPrivate::FindAttenuation(Reach), nullptr, false);
}

UAudioComponent* GameAudio::Start(const UObject* WorldContext, FName Sound, float Volume, float Pitch, bool bKeep, bool bInPause)
{
	UWorld* World = GameAudioPrivate::FindAudibleWorld(WorldContext);
	USoundWave* Wave = World ? Find(Sound) : nullptr;
	UAudioComponent* Made = Wave ? UGameplayStatics::CreateSound2D(World, Wave, Volume, Pitch, 0.f, nullptr, false, !bKeep) : nullptr;
	if (Made)
	{
		Made->SetUISound(bInPause);
		Made->Play();
	}
	return Made;
}

void GameAudio::PlayToward(const UObject* WorldContext, FName Sound, const FVector& Location, float Volume, float Pitch)
{
	UWorld* World = GameAudioPrivate::FindAudibleWorld(WorldContext);
	USoundWave* Wave = World ? GameAudioPrivate::FindOneShot(Sound) : nullptr;
	if (!Wave || Volume <= 0.f)
	{
		return;
	}
	static TWeakObjectPtr<USoundAttenuation> Known;
	USoundAttenuation* Everywhere = Known.Get();
	if (!Everywhere)
	{
		Everywhere = NewObject<USoundAttenuation>();
		Everywhere->Attenuation.bAttenuate = false;
		Everywhere->Attenuation.bSpatialize = true;
		// Still used to decide whether a sound is worth starting
		Everywhere->Attenuation.AttenuationShapeExtents = FVector(10000000.0, 0.0, 0.0);
		Known = Everywhere;
	}
	UGameplayStatics::SpawnSoundAtLocation(World, Wave, Location, FRotator::ZeroRotator, Volume, Pitch, 0.f, Everywhere);
}
