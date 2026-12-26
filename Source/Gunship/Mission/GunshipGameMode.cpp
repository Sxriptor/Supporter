#include "Mission/GunshipGameMode.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gunship.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Mission/GunshipPlayerController.h"
#include "Mission/MissionDirector.h"
#include "Online/NetLink.h"
#include "Online/OnlineGame.h"
#include "Plane/GunshipPawn.h"
#include "TimerManager.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "Shared/WorldSetup.h"
#include "World/PlaceFinder.h"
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
		if (FParse::Param(Line, TEXT("Zombies")))
		{
			Settings.bZombies = true;
		}
		FParse::Value(Line, TEXT("-FieldOp="), Settings.FieldOp);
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

bool AGunshipGameMode::GoOnline()
{
	static bool bDone = false;
	UOnlineGame* Online = UOnlineGame::Get(this);
	if (bDone || !Online || GetNetMode() != NM_Standalone)
	{
		return false;
	}
	bDone = true;
	FString Address;
	if (FParse::Param(FCommandLine::Get(), TEXT("Host")))
	{
		// bStartMission stays set for the level that opens now
		Online->Host();
		return true;
	}
	return FParse::Value(FCommandLine::Get(), TEXT("-Join="), Address) && Online->Join(Address);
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
	if (GoOnline())
	{
		return;
	}
	static bool bRestarted = false;
	float RestartAfter = 0.f;
	if (!bRestarted && FParse::Value(FCommandLine::Get(), TEXT("-RestartAfter="), RestartAfter))
	{
		// For tests: what RESTART in the menu does
		bRestarted = true;
		FTimerHandle Timer;
		GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this, [this]
		{
			if (UGunshipSettings* Mine = UGunshipSettings::Get(this))
			{
				Mine->bStartMission = true;
			}
			if (UOnlineGame* Online = UOnlineGame::Get(this))
			{
				Online->Restart();
			}
		}), RestartAfter, false);
	}
	static bool bAddressDone = false;
	FString Address;
	if (!bAddressDone && FParse::Value(FCommandLine::Get(), TEXT("-Address="), Address))
	{
		// For tests: what the player does in the menu, then a mission there
		bAddressDone = true;
		if (UPlaceFinder* Finder = UPlaceFinder::Get(this))
		{
			Finder->OnFound.AddWeakLambda(this, [this](FName Id)
			{
				UGunshipSettings* Mine = UGunshipSettings::Get(this);
				UOnlineGame* Online = UOnlineGame::Get(this);
				if (Mine && Online)
				{
					Mine->PlaceId = Id;
					Mine->bStartMission = true;
					FParse::Param(FCommandLine::Get(), TEXT("AddressHost")) ? Online->Host() : Online->Leave();
				}
			});
			Finder->Find(Address);
		}
	}
	bMission = Settings->bStartMission;
	Settings->bStartMission = false;
	Hub->bZombies = bMission && Settings->bZombies;
	Hub->bNight = Hub->bZombies || Settings->bNight;
	UE_LOG(LogGunship, Log, TEXT("Place %s, %s, difficulty %d, %s"), *Settings->PlaceId.ToString(), Hub->bNight ? TEXT("night") : TEXT("day"), Settings->Difficulty, bMission ? TEXT("mission") : TEXT("menu"));

	Hub->OnPlaceReady.AddUObject(this, &AGunshipGameMode::OnPlaceReady);
	if (GetNetMode() != NM_Standalone)
	{
		if (ANetLink* Link = GetWorld()->SpawnActor<ANetLink>())
		{
			Link->Setup(Settings->PlaceId, Hub->bNight, Hub->bZombies);
		}
	}
	bPlaceReady = !WorldSetup::MakeWorld(*GetWorld(), Settings->PlaceId);
	WorldSetup::SpawnByName(*GetWorld(), TEXT("GunshipPawn"));
	Director = GetWorld()->SpawnActor<AMissionDirector>();
	bAllSpawned = true;
	HandOverPlane();

	bPlaceReady = bPlaceReady || (Hub->Place && Hub->Place->IsReady());
	Begin();
}

void AGunshipGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty() && GetNumPlayers() >= UOnlineGame::MaxPlayers)
	{
		ErrorMessage = TEXT("The game is full");
	}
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
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Player = It->Get();
		if (!Player || Player->GetPawn())
		{
			continue;
		}
		if (!Player->IsLocalController())
		{
			if (bAllSpawned)
			{
				SeatGuest(*Player);
			}
		}
		else if (Plane && !Plane->GetController())
		{
			Player->Possess(Plane);
		}
	}
}

void AGunshipGameMode::SeatGuest(APlayerController& Guest)
{
	FActorSpawnParameters Params;
	// The plane looks at its owner to know that it is a guest's
	Params.Owner = &Guest;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.CustomPreSpawnInitialization = [this](AActor* Actor)
	{
		if (AGunshipPawn* Plane = Cast<AGunshipPawn>(Actor))
		{
			const UGunshipHub* Hub = UGunshipHub::Get(this);
			Plane->TakeSeat(Hub ? Hub->Planes.Num() : 1);
		}
	};
	AGunshipPawn* Plane = GetWorld()->SpawnActor<AGunshipPawn>(AGunshipPawn::StaticClass(), FTransform::Identity, Params);
	if (!Plane)
	{
		UE_LOG(LogGunship, Error, TEXT("No plane for a guest"));
		return;
	}
	Guest.Possess(Plane);
	if (Director)
	{
		Director->Welcome(*Plane);
	}
	UE_LOG(LogGunship, Log, TEXT("A guest is here, %d players"), GetNumPlayers());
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
