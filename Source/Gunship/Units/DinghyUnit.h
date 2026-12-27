#pragma once

#include "Units/GroundUnit.h"
#include "DinghyUnit.generated.h"

/** A crewed outboard. Origin is the loaded waterline at midships. */
UCLASS()
class ADinghyUnit : public AGroundUnit
{
	GENERATED_BODY()
public:
	static bool CanFloat(const APlaceBase& Place, const FVector& At, double Heading, double& Z);
	virtual void Setup(AUnitForce& OwnerForce, EUnitKind Type, ETeam Side, int32 Id) override;
protected:
	virtual void Think(float Gap) override;
	virtual void Live(float Dt) override;
	virtual void Dead(float Dt) override;
	virtual void Pack(FUnitState& Out) const override;
	virtual void Unpack(const FUnitState& In) override;
	virtual void Mime(float Dt) override;
	/** Floats on the water for one small step: heave, trim and heel. Lift raises it above its usual line, cm. */
	void Bob(const APlaceBase& Place, FVector& P, double Level, double Lift, double H);
	void Pose(float Dt);
	void Wake(float Dt);
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Foam;
	int32 NextFoam = 0;
	float WakeIn = 0;
	float FoamBorn[24] = {};
	TWeakObjectPtr<AGroundUnit> Target;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Motor;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Gunners;
	double Course = 0, TurnRate = 0, Rise = 0, Heel = 0, Trim = 0;
	float AimYaw = 0, ShotIn = 1, AvoidFor = 0;
	int32 NextGun = 0;
};
