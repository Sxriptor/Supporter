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
	virtual void SetupInputComponent() override;

private:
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
