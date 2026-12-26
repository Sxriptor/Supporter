#pragma once

#include "CoreMinimal.h"
#include "Shared/GunshipTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "GroundGame.generated.h"

class AGroundGunner;
class AGroundPawn;
class AGroundProps;
class SGroundHud;
class SWidget;

/**
 * Playing on the ground. Asleep unless the role is chosen: with -Ground, or by setting the console variable Gunship.Ground to 1 before
 * the mission starts. Then it waits for the squad, puts the player in it and an AI in the plane. No other folder has to know about it.
 */
UCLASS()
class UGroundGame : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static bool IsWanted();

	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Begin();
	/** The gunner's overlay makes no sense down here. */
	void HideGunnerHud();
	/** The light and the sensor picture are set up for a camera 1.5 km away. */
	void FitLook();

	UPROPERTY() TObjectPtr<AGroundPawn> Pawn;
	UPROPERTY() TObjectPtr<AGroundGunner> Gunner;
	UPROPERTY() TObjectPtr<AGroundProps> Props;
	TSharedPtr<SGroundHud> Hud;
	FVector Goal = FVector::ZeroVector;
	bool bPicturesOff = false;
	bool bFailed = false;
};
