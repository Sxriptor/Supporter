#include "Mission/GunshipGameMode.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gunship.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Mission/GunshipPlayerController.h"
#include "Mission/MissionDirector.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "UI/SettingsStore.h"

namespace GameModeLocal
{
	/** Only once in a run: after that the menu decides. */
	static void ReadSwitches(UGunshipSettings& Settings)
	{
		static bool bDone = false;
		if (bDone)
		{
			return;
		}
		bDone = true;
		SettingsStore::Load(Settings);
		const TCHAR* Line = FCommandLine::Get();
		FString Place;
		if (FParse::Value(Line, TEXT("-Place="), Place) && !Place.IsEmpty())
		{
			Settings.PlaceId = FName(*Place);
		}
		if (FParse::Param(Line, TEXT("Day")))
		{
			Settings.bNight = false;
		}
		if (FParse::Param(Line, TEXT("Night")))
		{
			Settings.bNight = true;
		}
		if (FParse::Param(Line, TEXT("AutoStart")))
		{
			Settings.bStartMission = true;
		}
	}
}

AGunshipGameMode::AGunshipGameMode()
{
	PlayerControllerClass = AGunshipPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	SpectatorClass = nullptr;
}

AActor* AGunshipGameMode::SpawnByName(const TCHAR* Name)
{
	UClass* Class = StaticLoadClass(AActor::StaticClass(), nullptr, *FString::Printf(TEXT("/Script/Gunship.%s"), Name));
	if (!Class || Class->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogGunship, Error, TEXT("There is no class called %s, going on without it"), Name);
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(Class, FTransform::Identity, Params);
	if (!Actor)
	{
		UE_LOG(LogGunship, Error, TEXT("%s did not spawn"), Name);
	}
	return Actor;
}

void AGunshipGameMode::StartPlay()
{
	Super::StartPlay();

	UGunshipHub* Hub = UGunshipHub::Get(this);
	UGunshipSettings* Settings = UGunshipSettings::Get(this);
	if (!Hub || !Settings)
	{
		UE_LOG(LogGunship, Error, TEXT("No hub or no settings: nothing can start"));
		return;
	}
	GameModeLocal::ReadSwitches(*Settings);
	bMission = Settings->bStartMission;
	Settings->bStartMission = false;
	Hub->bNight = Settings->bNight;
	UE_LOG(LogGunship, Log, TEXT("Place %s, %s, difficulty %d, %s"), *Settings->PlaceId.ToString(), Settings->bNight ? TEXT("night") : TEXT("day"), Settings->Difficulty, bMission ? TEXT("mission") : TEXT("menu"));

	Hub->OnPlaceReady.AddUObject(this, &AGunshipGameMode::OnPlaceReady);
	if (APlaceBase* Place = Cast<APlaceBase>(SpawnByName(TEXT("PlaceWorld"))))
	{
		if (!Hub->Place)
		{
			Hub->Place = Place;
		}
		Place->LoadPlace(Settings->PlaceId);
	}
	else
	{
		bPlaceReady = true;
	}
	SpawnByName(TEXT("SkyRig"));
	SpawnByName(TEXT("Effects"));
	SpawnByName(TEXT("SoundDirector"));
	SpawnByName(TEXT("UnitForce"));
	SpawnByName(TEXT("GunshipPawn"));
	Director = GetWorld()->SpawnActor<AMissionDirector>();
	HandOverPlane();

	bAllSpawned = true;
	bPlaceReady = bPlaceReady || (Hub->Place && Hub->Place->IsReady());
	Begin();
}

void AGunshipGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	HandOverPlane();
}

void AGunshipGameMode::HandOverPlane()
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	APlaneBase* Plane = Hub ? Hub->Plane.Get() : nullptr;
	if (!Plane || Plane->GetController())
	{
		return;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Player = It->Get();
		if (Player && !Player->GetPawn())
		{
			Player->Possess(Plane);
			return;
		}
	}
}

void AGunshipGameMode::OnPlaceReady()
{
	bPlaceReady = true;
	Begin();
}

void AGunshipGameMode::Begin()
{
	// The place may be ready before the rest is there
	if (bBegun || !bPlaceReady || !bAllSpawned || !Director)
	{
		return;
	}
	bBegun = true;
	if (bMission)
	{
		Director->StartMission();
	}
	else
	{
		Director->StartMenu();
	}
}
