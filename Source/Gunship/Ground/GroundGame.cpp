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
#include "Misc/Parse.h"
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
		if (bSquadIsThere && IsWanted())
		{
			Begin();
		}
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
	// One machine, one player for now. With co-op this becomes a question for the server
	APlayerController* Player = World->GetFirstPlayerController();
	AUnitBase* Body = nullptr;
	if (Hub->Force)
	{
		TArray<AUnitBase*> Squad;
		Hub->Force->GetUnits(ETeam::Friendly, Squad);
		for (AUnitBase* Unit : Squad)
		{
			// The one with the rocket launcher is worth more as an AI
			if (Unit && (!Body || Body->Kind != EUnitKind::Rifleman))
			{
				Body = Unit;
			}
		}
	}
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
	Props = World->SpawnActor<AGroundProps>(AGroundProps::StaticClass(), FTransform::Identity, Params);

	if (UGameViewportClient* Viewport = World->GetGameViewport())
	{
		Hud = SNew(SGroundHud).Pawn(TWeakObjectPtr<AGroundPawn>(Pawn)).Gunner(TWeakObjectPtr<AGroundGunner>(Gunner));
		Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 11);
	}
	HideGunnerHud();
	UE_LOG(LogGunship, Log, TEXT("Ground: playing with the squad"));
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
