#include "Ground/GroundGame.h"

#include "Components/DirectionalLightComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Ground/GroundGunner.h"
#include "Ground/GroundPawn.h"
#include "Ground/GroundProps.h"
#include "Ground/SGroundHud.h"
#include "Gunship.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Engine/DamageEvents.h"
#include "Misc/Parse.h"
#include "Mission/GunshipPlayerController.h"
#include "Air/AirFlight.h"
#include "Drive/DriveVan.h"
#include "Drive/VanPassenger.h"
#include "Plane/GunshipPawn.h"
#include "Shared/GunshipSettings.h"
#include "Shared/GunshipHub.h"
#include "Widgets/SViewport.h"

namespace GroundGameLocal
{
	static TAutoConsoleVariable<int32> Role(TEXT("Gunship.Ground"), 0, TEXT("1: the next mission is played on the ground with the squad. 0: from the plane."));

	/** Far enough for a street, near enough for sharp edges. */
	constexpr float ShadowDistance = 14000.f;

	TSharedPtr<SWidget> FindWidget(const TSharedRef<SWidget>& In, const FString& Type, int32 Depth)
	{
		if (In->GetTypeAsString() == Type)
		{
			return In;
		}
		FChildren* Children = Depth > 0 ? In->GetChildren() : nullptr;
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (TSharedPtr<SWidget> Found = FindWidget(Children->GetChildAt(Index), Type, Depth - 1))
			{
				return Found;
			}
		}
		return nullptr;
	}
}

bool UGroundGame::IsWanted()
{
	static const bool bAlways = FParse::Param(FCommandLine::Get(), TEXT("Ground"));
	return bAlways || GroundGameLocal::Role.GetValueOnGameThread() != 0;
}

bool UGroundGame::IsWanted(const UObject* Context)
{
	const UGunshipSettings* Settings = UGunshipHub::IsGuest(Context) ? UGunshipSettings::Get(Context) : nullptr;
	return IsWanted() || (Settings && Settings->bSquad && UAirSession::GetWish() == 0);
}

bool UGroundGame::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGroundGame::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGroundGame, STATGROUP_Tickables);
}

void UGroundGame::Deinitialize()
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (Viewport && Hud.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
	}
	if (Viewport && bPicturesOff)
	{
		// The viewport outlives the level, and the plane needs its sensor back
		Viewport->EngineShowFlags.SetPostProcessMaterial(true);
	}
	Hud.Reset();
	Super::Deinitialize();
}

void UGroundGame::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub || bFailed)
	{
		return;
	}
	if (!Pawn)
	{
		const bool bSquadIsThere = Hub->Phase == EMissionPhase::Briefing || Hub->Phase == EMissionPhase::Playing;
		const APlayerController* Player = GetWorld()->GetFirstPlayerController();
		if (UGunshipHub::IsGuest(this))
		{
			if (AGroundPawn* Mine = Player ? Cast<AGroundPawn>(Player->GetPawn()) : nullptr)
			{
				BeginAsGuest(*Mine);
			}
		}
		else if (bSquadIsThere && IsWanted() && !ADriveVan::IsDriving(this))
		{
			Begin();
		}
	}
	if (GetWorld()->GetNetMode() == NM_ListenServer)
	{
		SeatGuests();
		if (Gunner)
		{
			Gunner->SetQuiet(HasHumanGunner());
		}
		for (TActorIterator<AGroundPawn> It(GetWorld()); It; ++It)
		{
			if (*It != Pawn)
			{
				It->AfterMove(DeltaTime);
				float Every = 0.f;
				AUnitBase* Body = const_cast<AUnitBase*>(It->HelmetUnit());
				if (FParse::Value(FCommandLine::Get(), TEXT("GroundDie="), Every) && Body && Body->IsAlive() && (DieIn += DeltaTime) > Every)
				{
					DieIn = 0.f;
					Body->TakeDamage(1000.f, FDamageEvent(), nullptr, nullptr);
				}
			}
		}
	}
	if (!Pawn)
	{
		return;
	}
	Pawn->AfterMove(DeltaTime);
	FitLook();
	if (Props && !Hub->ObjectivePlace.IsZero() && FVector::Dist2D(Goal, Hub->ObjectivePlace) > 3000.0)
	{
		// Out of sight, or things would pop up in front of the player
		Props->Line(Goal.IsZero() ? Pawn->GetFeet() : Goal, Hub->ObjectivePlace, Pawn->GetFeet(), Goal.IsZero() ? 500.f : 4500.f);
		Goal = Hub->ObjectivePlace;
	}
}

void UGroundGame::Begin()
{
	UWorld* World = GetWorld();
	UGunshipHub* Hub = UGunshipHub::Get(this);
	APlayerController* Player = World->GetFirstPlayerController();
	AUnitBase* Body = FindBody();
	if (!Player || !Body)
	{
		bFailed = true;
		UE_LOG(LogGunship, Error, TEXT("Ground: nobody to be, staying in the plane"));
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APlaneBase* Real = Hub->Plane;
	Gunner = World->SpawnActor<AGroundGunner>(AGroundGunner::StaticClass(), FTransform::Identity, Params);
	Gunner->TakeOver(Real);
	Pawn = World->SpawnActor<AGroundPawn>(AGroundPawn::StaticClass(), FTransform(Body->GetActorLocation() + FVector(0, 0, 100)), Params);
	Pawn->SetGunner(Gunner);
	Player->Possess(Pawn);
	Pawn->Become(Body);
	if (World->GetNetMode() == NM_Standalone)
	{
		// Things to hide behind. Not online: every PC would put them somewhere else
		Props = World->SpawnActor<AGroundProps>(AGroundProps::StaticClass(), FTransform::Identity, Params);
	}
	ShowHud();
	UE_LOG(LogGunship, Log, TEXT("Ground: playing with the squad"));
}

AUnitBase* UGroundGame::FindBody() const
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	AUnitBase* Body = nullptr;
	TArray<AUnitBase*> Squad;
	if (Hub && Hub->Force)
	{
		Hub->Force->GetUnits(ETeam::Friendly, Squad);
	}
	for (AUnitBase* Unit : Squad)
	{
		// The one with the rocket launcher is worth more as an AI
		if (Unit && Unit->IsAlive() && !Unit->IsHidden() && Unit->Kind != EUnitKind::Helicopter && !AGroundPawn::IsTaken(*Unit)
			&& (!Body || Body->Kind != EUnitKind::Rifleman))
		{
			Body = Unit;
		}
	}
	return Body;
}

// ---- Online

void UGroundGame::SeatGuests()
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (Hub->Phase != EMissionPhase::Briefing && Hub->Phase != EMissionPhase::Playing)
	{
		return;
	}
	TArray<APlayerController*> Asking;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const AGunshipPlayerController* Player = Cast<AGunshipPlayerController>(It->Get());
		if (Player && !Player->IsLocalController() && Player->GetAirWish() == 3 && (Cast<AGunshipPawn>(Player->GetPawn()) || AVanPassenger::IsWaiting(Player->GetPawn())))
		{
			Asking.Add(It->Get());
		}
	}
	for (APlayerController* Player : Asking)
	{
		SeatGuest(*Player);
	}
}

bool UGroundGame::SeatGuest(APlayerController& Guest)
{
	if (AVanPassenger::SeatIn(Guest))
	{
		return true;
	}
	AUnitBase* Body = FindBody();
	if (!Body)
	{
		// They stay at the guns
		return false;
	}
	APawn* Old = Guest.GetPawn();
	FActorSpawnParameters Params;
	Params.Owner = &Guest;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AGroundPawn* New = GetWorld()->SpawnActor<AGroundPawn>(AGroundPawn::StaticClass(), FTransform(Body->GetActorLocation() + FVector(0, 0, 100)), Params);
	if (!New)
	{
		return false;
	}
	Guest.Possess(New);
	New->Become(Body);
	if (Old)
	{
		Old->Destroy();
	}
	UE_LOG(LogGunship, Log, TEXT("Ground: a guest plays with the squad"));
	return true;
}

void UGroundGame::BeginAsGuest(AGroundPawn& Mine)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Pawn = &Mine;
	Gunner = GetWorld()->SpawnActor<AGroundGunner>(AGroundGunner::StaticClass(), FTransform::Identity, Params);
	Gunner->TakeOver(nullptr);
	Pawn->SetGunner(Gunner);
	ShowHud();
	UE_LOG(LogGunship, Log, TEXT("Ground: playing with the host's squad"));
}

bool UGroundGame::HasHumanGunner() const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		if (Player && Cast<AGunshipPawn>(Player->GetPawn()))
		{
			return true;
		}
	}
	return false;
}

EStrikeAnswer UGroundGame::AskStrike(int32 Gun, const FVector& Where)
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub || Hub->Phase != EMissionPhase::Playing)
	{
		return EStrikeAnswer::NotNow;
	}
	if (Gunner && !HasHumanGunner())
	{
		return Gunner->AskStrike(Gun, Where);
	}
	Hub->Mark(Where);
	UE_LOG(LogGunship, Log, TEXT("Ground: target marked for the gunner at %s"), *Where.ToCompactString());
	return EStrikeAnswer::Marked;
}

void UGroundGame::ShowHud()
{
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		Hud = SNew(SGroundHud).Pawn(TWeakObjectPtr<AGroundPawn>(Pawn)).Gunner(TWeakObjectPtr<AGroundGunner>(Gunner));
		Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 11);
	}
	HideGunnerHud();
}

void UGroundGame::HideGunnerHud()
{
	const UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	const TSharedPtr<SViewport> Root = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
	const TSharedPtr<SWidget> Other = Root ? GroundGameLocal::FindWidget(Root.ToSharedRef(), TEXT("SGunshipHud"), 24) : nullptr;
	if (Other)
	{
		Other->SetVisibility(EVisibility::Collapsed);
	}
	else if (Viewport)
	{
		UE_LOG(LogGunship, Warning, TEXT("Ground: did not find the gunner's overlay to hide it"));
	}
}

void UGroundGame::FitLook()
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		UDirectionalLightComponent* Sun = It->FindComponentByClass<UDirectionalLightComponent>();
		if (Sun)
		{
			// The sky sets it again whenever its own idea of the view changes
			if (Sun->DynamicShadowDistanceMovableLight != GroundGameLocal::ShadowDistance)
			{
				Sun->DynamicShadowDistanceMovableLight = GroundGameLocal::ShadowDistance;
				Sun->DynamicShadowCascades = 3;
				Sun->CascadeDistributionExponent = 3.f;
				Sun->MarkRenderStateDirty();
			}
			break;
		}
	}
	const bool bOff = !Pawn->GetView().bNightVision;
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport(); Viewport && bOff != bPicturesOff)
	{
		// Eyes are no TV camera. The goggles are a picture of their own
		bPicturesOff = bOff;
		Viewport->EngineShowFlags.SetPostProcessMaterial(!bOff);
	}
}
