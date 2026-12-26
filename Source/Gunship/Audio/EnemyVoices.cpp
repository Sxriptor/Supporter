#include "Audio/EnemyVoices.h"

#include "Audio/GameAudio.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gunship.h"
#include "Shared/GunshipBases.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"

namespace EnemyVoicesPrivate
{
	struct FShout
	{
		const TCHAR* Who;
		const TCHAR* Topic;
		const TCHAR* Sound;
	};

	const FShout Shouts[] =
	{
#include "Audio/ShoutLines.inl"
	};

	/** cm. Further away it is only noise. */
	constexpr float Earshot = 9000.f;

	/** The same man always sounds the same. */
	const TCHAR* VoiceOf(const AUnitBase& Man)
	{
		// One language in one place, or they could not talk to each other
		const UGunshipSettings* Settings = UGunshipSettings::Get(&Man);
		if (!Settings || Settings->PlaceId != FName(TEXT("ouarzazate")))
		{
			return TEXT("Patrol");
		}
		const TCHAR* const Voices[] = {TEXT("Lookout"), TEXT("Rifleman"), TEXT("Leader")};
		return Voices[Man.GetUniqueID() % UE_ARRAY_COUNT(Voices)];
	}

	bool FindEar(const AActor& Owner, FVector& Out)
	{
		const APlayerController* Player = Owner.GetWorld()->GetFirstPlayerController();
		if (!Player || !Player->PlayerCameraManager || !UGunshipHub::IsOnFoot(&Owner))
		{
			return false;
		}
		Out = Player->PlayerCameraManager->GetCameraLocation();
		return true;
	}
}

void FEnemyVoices::GetSounds(TArray<FName>& Out)
{
	for (const EnemyVoicesPrivate::FShout& Shout : EnemyVoicesPrivate::Shouts)
	{
		Out.Add(Shout.Sound);
	}
}

AUnitBase* FEnemyVoices::FindMan(const UGunshipHub& Hub, const FVector& Near, float Within, const AUnitBase* Not)
{
	TArray<AUnitBase*> Units;
	if (Hub.Force)
	{
		Hub.Force->GetUnits(ETeam::Hostile, Units);
	}
	AUnitBase* Best = nullptr;
	double BestSquared = FMath::Square(static_cast<double>(Within));
	for (AUnitBase* Unit : Units)
	{
		if (!IsValid(Unit) || Unit == Not || !Unit->IsAlive() || Unit->Kind > EUnitKind::MissileTeam)
		{
			continue;
		}
		const double Squared = FVector::DistSquared(Unit->GetActorLocation(), Near);
		if (Squared < BestSquared)
		{
			BestSquared = Squared;
			Best = Unit;
		}
	}
	return Best;
}

bool FEnemyVoices::Shout(AActor& Owner, const UGunshipHub& Hub, const AUnitBase& Man, std::initializer_list<const TCHAR*> Topics, double Time, double Quiet)
{
	FVector Ear;
	if (Hub.bZombies || Time < NextAny || !EnemyVoicesPrivate::FindEar(Owner, Ear) || FVector::Dist(Ear, Man.GetActorLocation()) > EnemyVoicesPrivate::Earshot)
	{
		return false;
	}
	if (const double* Last = LastByMan.Find(FObjectKey(&Man)); Last && Time - *Last < 6.0)
	{
		return false;
	}
	const TCHAR* Voice = EnemyVoicesPrivate::VoiceOf(Man);
	for (const TCHAR* Topic : Topics)
	{
		TArray<FName, TInlineAllocator<8>> Choices;
		for (const EnemyVoicesPrivate::FShout& Known : EnemyVoicesPrivate::Shouts)
		{
			if (FCString::Strcmp(Known.Who, Voice) == 0 && FCString::Strcmp(Known.Topic, Topic) == 0)
			{
				Choices.Add(Known.Sound);
			}
		}
		if (Choices.Num() > 1)
		{
			Choices.Remove(LastSound);
		}
		if (Choices.Num() > 0)
		{
			LastSound = Choices[FMath::RandRange(0, Choices.Num() - 1)];
			LastByMan.Add(FObjectKey(&Man), Time);
			NextAny = Time + Quiet;
			UE_LOG(LogGunship, Log, TEXT("Shout: %s, %.0f m away"), *LastSound.ToString(), FVector::Dist(Ear, Man.GetActorLocation()) / 100.0);
			GameAudio::PlayAt(&Owner, LastSound, Man.GetActorLocation() + FVector(0.0, 0.0, 60.0), 0.9f, EnemyVoicesPrivate::Earshot);
			return true;
		}
	}
	return false;
}

void FEnemyVoices::Tick(AActor& Owner, const UGunshipHub& Hub, double Time)
{
	if (Time < NextIdle)
	{
		return;
	}
	NextIdle = Time + FMath::FRandRange(7.0, 14.0);
	FVector Ear;
	if (Hub.Phase != EMissionPhase::Playing || !EnemyVoicesPrivate::FindEar(Owner, Ear))
	{
		return;
	}
	if (LastByMan.Num() > 200)
	{
		LastByMan.Reset();
	}
	if (const AUnitBase* Man = FindMan(Hub, Ear, 6000.f))
	{
		Shout(Owner, Hub, *Man, {TEXT("move"), TEXT("reply"), TEXT("spot"), TEXT("taunt")}, Time, 3.0);
	}
}

void FEnemyVoices::HearBlast(AActor& Owner, const UGunshipHub& Hub, const FBlast& Blast, double Time)
{
	// Their own bullets and rockets do not scare them
	if (Blast.Team == ETeam::Hostile || Time < NextAny)
	{
		return;
	}
	const bool bFromPlane = Blast.Weapon != EGunWeapon::Ground;
	if (const AUnitBase* Man = FindMan(Hub, Blast.Location, bFromPlane ? 3000.f : 800.f))
	{
		if (bFromPlane && FMath::RandBool())
		{
			Shout(Owner, Hub, *Man, {TEXT("air"), TEXT("cover"), TEXT("startle")}, Time, 2.0);
		}
		else
		{
			Shout(Owner, Hub, *Man, {TEXT("cover"), TEXT("startle"), TEXT("air")}, Time, 2.0);
		}
	}
}

void FEnemyVoices::HearShot(AActor& Owner, const UGunshipHub& Hub, const FVector& From, double Time)
{
	if (Time < NextAny || FMath::FRand() > 0.12f)
	{
		return;
	}
	if (const AUnitBase* Man = FindMan(Hub, From, 300.f))
	{
		Shout(Owner, Hub, *Man, {TEXT("spot"), TEXT("taunt"), TEXT("move")}, Time, 3.5);
	}
}

void FEnemyVoices::HearDeath(AActor& Owner, const UGunshipHub& Hub, const AUnitBase* Dead, double Time)
{
	if (!IsValid(Dead) || Dead->Team != ETeam::Hostile || Dead->Kind > EUnitKind::MissileTeam)
	{
		return;
	}
	// A cry of his own now and then, otherwise somebody next to him
	if (FMath::FRand() < 0.35f && Shout(Owner, Hub, *Dead, {TEXT("panic"), TEXT("startle")}, Time, 1.5))
	{
		return;
	}
	if (const AUnitBase* Man = FindMan(Hub, Dead->GetActorLocation(), 2500.f, Dead))
	{
		Shout(Owner, Hub, *Man, {TEXT("help"), TEXT("check"), TEXT("cover")}, Time, 2.5);
	}
}
