#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Shared/GunshipTypes.h"
#include "GunshipPlayerController.generated.h"

class SGunshipHud;
class SGunshipMenu;
enum class EMenuChoice : uint8;
enum class EMenuPage : uint8;

/** Shows the HUD and the menus, and decides who gets the mouse. The guns are the plane's business. */
UCLASS()
class AGunshipPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void SetupInputComponent() override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	/** Host: what this guest wants to be: 1 and 2 see UAirSession::GetWish, 3 a soldier. */
	int32 GetAirWish() const { return AirWish; }
	/** Guest: the host plays a town of his own, get it. Call it until UPlaceFinder::HasGiven. */
	void FetchPlace(FName Id);

private:
	TSharedPtr<class FSquadHelmet> Helmet;
	void ToggleHelmet(FKey Key);
	UFUNCTION(Server, Reliable) void ServerWish(uint8 Wish);
	/** Send the next parts from this one on. */
	UFUNCTION(Server, Reliable) void ServerPlace(int32 First);
	UFUNCTION(Client, Reliable) void ClientPlace(FName Id, int32 Index, int32 Total, const TArray<uint8>& Bytes);
	/** First part of the last request, to ask again only when those are here. */
	int32 AskedPart = INDEX_NONE;
	uint8 AirWish = 0;
	/** What the host knows. */
	int32 SentWish = 0;

	void HandlePhase(EMissionPhase Phase);
	void HandleChoice(EMenuChoice Choice);
	void OpenMenu(EMenuPage Page);
	void CloseMenu();
	void RemoveMenu();
	void ShowEnd();
	void OnPauseKey();
	void OnMarksKey();

	TSharedPtr<SGunshipHud> Hud;
	TSharedPtr<SGunshipMenu> Menu;
	FTimerHandle EndTimer;
};
