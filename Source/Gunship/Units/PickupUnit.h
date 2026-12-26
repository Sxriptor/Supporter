#pragma once

#include "CoreMinimal.h"
#include "Units/GroundUnit.h"
#include "PickupUnit.generated.h"

/** The helicopter that takes the squad home. Cannot be shot down: the mission would have no end. */
UCLASS()
class APickupUnit : public AGroundUnit
{
	GENERATED_BODY()

public:
	virtual void Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber) override;
	void FlyTo(const FVector& InLand);
	virtual void TakeBlast(const FBlast& Blast) override {}
	virtual bool IsTarget() const override { return false; }
	virtual bool HasArrived() const override { return Leg == ELeg::Down; }

protected:
	virtual void Live(float Dt) override;
	virtual void Mime(float Dt) override { TurnRotors(Dt); }

private:
	void TurnRotors(float Dt);
	void FlyIn(float Dt);
	void Board(float Dt);
	void FlyOff(float Dt);
	void Place(const FVector& Here, float Pitch, float Dt);

	enum class ELeg : uint8 { In, Down, Off };
	ELeg Leg = ELeg::In;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Rotor;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> TailRotor;
	FVector Land = FVector::ZeroVector;
	float DownFor = 0.f;
	float OffFor = 0.f;
	float BoardIn = 0.f;
	float Climb = 0.f;
	float Nose = 0.f;
	float RotorTurn = 0.f;
};
