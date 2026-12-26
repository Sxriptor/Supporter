#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GunshipGameMode.generated.h"

class AMissionDirector;

/** Puts the world together on an empty map: place, light, effects, sounds, units, plane. Then the menu or the mission begins. */
UCLASS()
class AGunshipGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGunshipGameMode();

	virtual void StartPlay() override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	/** Nobody walks around here: the plane is the only pawn and StartPlay hands it over. */
	virtual void RestartPlayer(AController* NewPlayer) override {}

private:
	void HandOverPlane();
	/** Guests fly planes of their own. */
	void SeatGuest(APlayerController& Guest);
	/** -Host and -Join=, for tests. True if another level is on its way. */
	bool GoOnline();
	void OnPlaceReady();
	void Begin();

	UPROPERTY() TObjectPtr<AMissionDirector> Director;
	bool bMission = false;
	bool bPlaceReady = false;
	bool bAllSpawned = false;
	bool bBegun = false;
};
