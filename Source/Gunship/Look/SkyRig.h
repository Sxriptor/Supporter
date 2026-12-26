#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/GunshipTypes.h"
#include "SkyRig.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;

/**
 * Sun or moon, sky, haze, and the picture of the sensor for each vision mode.
 * Exposure is fixed at 1 by day and by night: only the lights change, so a glow of 10 is a glow of 10 at any time.
 */
UCLASS()
class ASkyRig : public AActor
{
	GENERATED_BODY()

public:
	ASkyRig();
	/** By day: 0 as always, 1 the sun is nearly down. */
	void SetDusk(float Part);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void ApplyTime(bool bNight);
	void ApplyVision(EVision Vision);
	/** Puts the shadow cascade where the ground is: the camera sees nothing but air for the first kilometre. */
	void FitShadows();
	UMaterialInstanceDynamic* MakeScreen(const TCHAR* Name);

	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<USkyAtmosphereComponent> Air;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Lens;

	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Thermal;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ThermalScreen;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> NightVision;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DayCamera;

	/** The picture of the TV camera belongs to the plane only. */
	bool bShownOnFoot = false;
	EVision Shown = EVision::Day;
	bool bShownNight = true;
	float FitNear = 0.f;
	float FitFar = 0.f;
};
