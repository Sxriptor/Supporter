#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GunshipSettings.generated.h"

/** What the player picked in the menu. Outlives level changes. */
UCLASS()
class UGunshipSettings : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UGunshipSettings* Get(const UObject* Context);

	/** File name in Content/Places without .json. */
	FName PlaceId = TEXT("ouarzazate");
	bool bNight = true;
	bool bZombies = false;
	/** 0 hold every checkpoint, 1 scout the places ahead, 2 guard the radio team, 3 air operations, 4 the role's own mission, 5 the boat */
	int32 FieldOp = 0;
	/** With the squad on the ground instead of at the guns. */
	bool bSquad = false;
	/** 0 easy, 1 normal, 2 hard */
	int32 Difficulty = 1;
	/** Whose game was joined last. */
	FString LastAddress;
	/** What the player typed to make a town of. Only as long as the game runs, never saved. */
	FString HomeAddress;
	float MouseSpeed = 1.f;
	/** Of the controller, for looking and aiming. */
	float StickSpeed = 1.f;
	float Volume = 1.f;
	/** Set by the menu just before the level is opened again. */
	bool bStartMission = false;
};
