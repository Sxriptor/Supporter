#include "Mission/GunshipPlayerController.h"

#include "Air/AirFlight.h"
#include "Components/InputComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Ground/GroundGame.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Online/OnlineGame.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "Shared/PadInput.h"
#include "TimerManager.h"
#include "UI/SGunshipHud.h"
#include "UI/SGunshipMenu.h"
#include "World/PlaceFinder.h"
#include "Gunship.h"
#include "Mission/SquadHelmet.inl"
#include "Mission/PadScript.inl"

namespace PlaceParts
{
	/** Sent for one request: enough to be quick, too few to fill the line. */
	static constexpr int32 AtOnce = 16;
}

void AGunshipPlayerController::BeginPlay()
{
	Super::BeginPlay();
	UGunshipHub* Hub = UGunshipHub::Get(this);
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!IsLocalController() || !Hub || !Viewport)
	{
		return;
	}
#if !UE_BUILD_SHIPPING
	PadScript::Begin(*this);
#endif
	Hud = SNew(SGunshipHud).Player(TWeakObjectPtr<APlayerController>(this));
	Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 10);
	Hub->OnPhase.AddUObject(this, &AGunshipPlayerController::HandlePhase);
	HandlePhase(Hub->Phase);
}

void AGunshipPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	RemoveMenu();
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (Viewport && Hud.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
	}
	Helmet.Reset();
	Hud.Reset();
	Super::EndPlay(Reason);
}

void AGunshipPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (Helmet) Helmet->Tick(*this, DeltaTime, Menu.IsValid());
	// Chosen in the menu of a guest, while waiting for the host
	if (GetNetMode() == NM_Client && IsLocalController())
	{
		const int32 Wish = UGroundGame::IsWanted(this) ? 3 : UAirSession::GetWish();
		if (Wish != SentWish)
		{
			SentWish = Wish;
			ServerWish(static_cast<uint8>(SentWish));
		}
	}
}

void AGunshipPlayerController::FetchPlace(FName Id)
{
	const UPlaceFinder* Finder = UPlaceFinder::Get(this);
	const int32 Next = Finder ? Finder->GetWanted(Id) : 0;
	if (Finder && (AskedPart == INDEX_NONE || Next >= AskedPart + PlaceParts::AtOnce))
	{
		AskedPart = Next;
		ServerPlace(Next);
	}
}

void AGunshipPlayerController::ServerPlace_Implementation(int32 First)
{
	UPlaceFinder* Finder = UPlaceFinder::Get(this);
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Finder || !Hub || First < 0)
	{
		return;
	}
	// Only the one that is played, whatever the guest asks for
	const TArray<uint8>& All = Finder->GetPacked(Hub->PlaceId);
	for (int32 Index = First; Index < First + PlaceParts::AtOnce && static_cast<int64>(Index) * UPlaceFinder::PartSize < All.Num(); ++Index)
	{
		const int32 From = Index * UPlaceFinder::PartSize;
		ClientPlace(Hub->PlaceId, Index, All.Num(), TArray<uint8>(All.GetData() + From, FMath::Min(UPlaceFinder::PartSize, All.Num() - From)));
	}
}

void AGunshipPlayerController::ClientPlace_Implementation(FName Id, int32 Index, int32 Total, const TArray<uint8>& Bytes)
{
	if (UPlaceFinder* Finder = UPlaceFinder::Get(this))
	{
		Finder->TakePart(Id, Index, Total, Bytes);
	}
}

void AGunshipPlayerController::ServerWish_Implementation(uint8 Wish)
{
	AirWish = FMath::Min<uint8>(Wish, 3);
	if (UAirSession* Air = GetWorld()->GetSubsystem<UAirSession>())
	{
		// For somebody who comes in the middle of the mission. Soldiers are UGroundGame's business
		Air->SeatPlayer(*this);
	}
}

void AGunshipPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (InputComponent)
	{
		InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AGunshipPlayerController::OnPauseKey);
		InputComponent->BindKey(EKeys::P, IE_Pressed, this, &AGunshipPlayerController::OnPauseKey);
		InputComponent->BindKey(EKeys::LeftBracket, IE_Pressed, this, &AGunshipPlayerController::ToggleHelmet);
		InputComponent->BindKey(EKeys::RightBracket, IE_Pressed, this, &AGunshipPlayerController::ToggleHelmet);
		InputComponent->BindKey(EKeys::M, IE_Pressed, this, &AGunshipPlayerController::OnMarksKey);
		InputComponent->BindKey(EKeys::Gamepad_Special_Right, IE_Pressed, this, &AGunshipPlayerController::OnPauseKey);
		InputComponent->BindKey(EKeys::Gamepad_DPad_Left, IE_Pressed, this, &AGunshipPlayerController::ToggleHelmet);
		InputComponent->BindKey(EKeys::Gamepad_DPad_Right, IE_Pressed, this, &AGunshipPlayerController::ToggleHelmet);
		InputComponent->BindKey(EKeys::Gamepad_DPad_Down, IE_Pressed, this, &AGunshipPlayerController::OnMarksKey);
	}
}

bool AGunshipPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	PadInput::Saw(Params.Key, Params.AmountDepressed);
	return Super::InputKey(Params);
}

void AGunshipPlayerController::ToggleHelmet(FKey Key)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!IsLocalController() || Menu || !Hub || Hub->Phase != EMissionPhase::Playing) return;
	const bool bLeft = Key == EKeys::LeftBracket || Key == EKeys::Gamepad_DPad_Left;
	if (Helmet && Helmet->IsLeft() == bLeft) Helmet.Reset();
	else if (Helmet) Helmet->Move(bLeft);
	else if (UGameViewportClient* View = GetWorld()->GetGameViewport())
		Helmet = MakeShared<FSquadHelmet>(*this, *View, bLeft);
}

void AGunshipPlayerController::HandlePhase(EMissionPhase Phase)
{
	if (Phase != EMissionPhase::Playing) Helmet.Reset();
	// For pictures in tests
	else if (!Helmet && FParse::Param(FCommandLine::Get(), TEXT("Helmet"))) ToggleHelmet(EKeys::LeftBracket);
	GetWorldTimerManager().ClearTimer(EndTimer);
	if (Phase == EMissionPhase::Menu)
	{
		OpenMenu(EMenuPage::Main);
	}
	else
	{
		CloseMenu();
		if (Phase == EMissionPhase::Won || Phase == EMissionPhase::Lost)
		{
			// First let them see and hear what happened
			GetWorldTimerManager().SetTimer(EndTimer, this, &AGunshipPlayerController::ShowEnd, 4.5f, false);
		}
	}
}

void AGunshipPlayerController::ShowEnd()
{
	OpenMenu(EMenuPage::End);
}

void AGunshipPlayerController::OpenMenu(EMenuPage Page)
{
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport)
	{
		return;
	}
	RemoveMenu();
	Menu = SNew(SGunshipMenu)
		.Player(TWeakObjectPtr<APlayerController>(this))
		.Page(Page)
		.OnChoice(FOnMenuChoice::CreateUObject(this, &AGunshipPlayerController::HandleChoice));
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 20);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Menu);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	SetShowMouseCursor(true);
}

void AGunshipPlayerController::RemoveMenu()
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (Viewport && Menu.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
	}
	Menu.Reset();
}

void AGunshipPlayerController::CloseMenu()
{
	RemoveMenu();
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
}

void AGunshipPlayerController::OnPauseKey()
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub || Menu.IsValid())
	{
		return;
	}
	if (Hub->Phase == EMissionPhase::Won || Hub->Phase == EMissionPhase::Lost)
	{
		// Enough of the ending
		GetWorldTimerManager().ClearTimer(EndTimer);
		ShowEnd();
		return;
	}
	// A place that is still loading needs its ticks, and others play on
	if (Hub->Phase != EMissionPhase::Loading && GetNetMode() == NM_Standalone)
	{
		SetPause(true);
	}
	OpenMenu(EMenuPage::Pause);
}

void AGunshipPlayerController::OnMarksKey()
{
	if (Hud.IsValid())
	{
		Hud->ToggleMarks();
	}
}

void AGunshipPlayerController::HandleChoice(EMenuChoice Choice)
{
	switch (Choice)
	{
	case EMenuChoice::Resume:
		SetPause(false);
		CloseMenu();
		break;

	case EMenuChoice::Quit:
		UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
		break;

	default:
		if (UGunshipSettings* Settings = UGunshipSettings::Get(this))
		{
			Settings->bStartMission = Choice == EMenuChoice::Play;
		}
		SetPause(false);
		if (UOnlineGame* Online = UOnlineGame::Get(this))
		{
			if (Choice == EMenuChoice::Host)
			{
				Online->Host();
			}
			else if (Choice != EMenuChoice::Leave && Online->IsHosting())
			{
				Online->Restart();
			}
			else
			{
				Online->Leave();
			}
		}
		break;
	}
}
