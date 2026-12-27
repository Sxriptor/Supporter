#pragma once

#include "CoreMinimal.h"
#include "Shared/GunshipBases.h"
#include "DriveVan.generated.h"

class AVanUnit;
class FVanNavigator;
class SVanHud;
class UAudioComponent;
class UCameraComponent;
class UStaticMeshComponent;
struct FVanInput;

/** The driver's seat of the radio van: the camera, the cab around it, the keys. The van itself is an AVanUnit. */
UCLASS()
class ADriveVan : public APlaneBase
{
	GENERATED_BODY()

public:
	ADriveVan();
	/** The player at this screen sits in a van or a boat. */
	static bool IsDriving(const UObject* Context);
	/** The inside of the van, for whoever sits in front. */
	static UStaticMesh* GetCabMesh();

	void Begin(AVanUnit& InVan, TSharedPtr<FVanNavigator> InNavigator);
	AVanUnit* GetVan() const { return Van; }
	const FVanNavigator* GetNavigator() const { return Navigator.Get(); }
	/** The driver has had enough of it: held E while it stood. */
	bool WantsOut() const { return OutHeld > 1.f; }
	bool IsMapOpen() const { return bMap; }
	bool AreKeysShown() const { return bKeys || Driven < 22.f; }
	bool IsBot() const { return bBot; }
	FString GetSaid() const;

	//~ APlaneBase
	virtual FSensorView GetView() const override;
	virtual void SetVision(EVision Vision) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	FVanInput Controls(APlayerController& Player, float Dt);
	FVanInput Auto(float Dt);
	void MoveCamera(float Dt);
	void StepSound();
	void Caption(const FText& Speaker, const FText& Words, float Seconds);

	UPROPERTY() TObjectPtr<UCameraComponent> Lens;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Cab;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Rim;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Arms;
	UPROPERTY() TObjectPtr<AVanUnit> Van;
	UPROPERTY() TObjectPtr<UAudioComponent> Engine;
	UPROPERTY() TObjectPtr<UAudioComponent> Wind;
	TSharedPtr<FVanNavigator> Navigator;
	TSharedPtr<SVanHud> Hud;
	EVision Shown = EVision::Day;
	FRotator Head = FRotator::ZeroRotator;
	FQuat Chase = FQuat::Identity;
	FString Said;
	double SaidUntil = 0.0;
	float MouseIdle = 10.f;
	float OutHeld = 0.f;
	float Driven = 0.f;
	float SteerNow = 0.f;
	float Stuck = 0.f;
	float Backing = 0.f;
	float LastPace = 0.f;
	double Nod = 0.0;
	bool bOutside = false;
	bool bMap = false;
	bool bKeys = false;
	bool bLamps = false;
	bool bBot = false;
	bool bSoundTried = false;
};
