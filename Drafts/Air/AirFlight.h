#pragma once

#include "CoreMinimal.h"
#include "Shared/GunshipHub.h"
#include "AirFlight.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class SWidget;

struct FAirCommand
{
	float Forward = 0, Side = 0, Lift = 0, Turn = 0, Pitch = 0;
	bool bBoost = false, bSeek = false;
	bool bFire = false, bRocket = false, bFlare = false, bView = false, bNight = false;
	FVector Aim = FVector::ZeroVector;
};

UCLASS()
class AAirFlight : public APlaneBase
{
	GENERATED_BODY()
public:
	AAirFlight();
	void Launch(bool bAutomatic, bool bEnemy = false, bool bFast = false);
	bool bHostile = false;
	virtual void Tick(float Seconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual FSensorView GetView() const override { return Display; }
	virtual void SetVision(EVision Mode) override;
	virtual void TakeMissileHit() override { Pending += 35; }
	virtual bool AreFlaresOut() const override { return Burn > 0; }
	virtual float TakeDamage(float Amount, const FDamageEvent&, AController*, AActor*) override;

private:
	UPROPERTY() TObjectPtr<UCameraComponent> Lens;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Motor;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Blades;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Panel;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Sparks;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Beacon;
	TSharedPtr<SWidget> Readout;
	FSensorView Display;
	FVector Motion = FVector::ZeroVector;
	TWeakObjectPtr<APlaneBase> Quarry;
	float Extend = 0;
	FAirCommand Intercept(UGunshipHub& H, float Dt);
	float Attack = 8, Fuse = 0;
	bool bPlaneRun = false, bCredited = false;
	FVector Mark = FVector::ZeroVector;
	TWeakObjectPtr<APlaneBase> Locked;
	void Raid(float Dt, UGunshipHub& H);
	bool bJet = false;
	float Throttle = .5f, SeekTime = 0;
	FString LockText;
	void JetModel();
	void FlyJet(const FAirCommand& I, float Dt, FRotator& R, const FVector& At);
	void Seek(const FAirCommand& I, float Dt);
	void IntegrateFlight(const FAirCommand& I, float Dt, FRotator& R, FVector& At, APlaceBase* Place);
	void FlyRotor(const FAirCommand& I, float Dt, FRotator& R, const FVector& At);
	double PitchRate = 0, RollRate = 0, YawRate = 0;
	double RotorTrim = 0, Collective = 1, EnginePower = .5, Airspeed = 14500;
	double Clearance = 0;
	bool bReturning = false;
	float Pending = 0, Burn = 0, Warn = 0, Reload = 0, Rack = 0, Cycle = 0, Angle = 0;
	struct FRound
	{
		FVector At, Velocity;
		float Life = 4;
		TWeakObjectPtr<AAirFlight> HeatTarget;
		bool bGuided = false;
		FRound(FVector From, FVector Speed) : At(From), Velocity(Speed) {}
	};
	TArray<FRound> Flying;
	int32 Rockets = 12;
	bool bBot = false, bOutside = false;
	void Blast(const FBlast& Hit);
	void Warning(const FVector&);
	void Model();
	void Camera();
	void RefreshPilot();
	bool bLocalSeat = false;
	FString Bearing;
	void Step(const FAirCommand& Input, float Dt, UGunshipHub& Hub);
	FAirCommand Controls(APlayerController& Pilot, float Dt);
	FAirCommand Auto(UGunshipHub& Hub, float Dt);
	FText Status() const;
};

UCLASS()
class UAirSession : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
private:
	TWeakObjectPtr<APlaneBase> Original;
	TWeakObjectPtr<AAirFlight> Seat;
	void Wave(int32 Index);
	void ClearSupport();
	void Phase(EMissionPhase State);
};
