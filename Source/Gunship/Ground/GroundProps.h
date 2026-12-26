#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/GunshipTypes.h"
#include "GroundProps.generated.h"

class UBoxComponent;

/** Sandbags, crates and barriers along the way, so that there is something to hide behind. Shells from the plane clear them away. */
UCLASS()
class AGroundProps : public AActor
{
	GENERATED_BODY()

public:
	AGroundProps();

	/** Puts some along the way between these, not closer than Clear to Eye. */
	void Line(const FVector& From, const FVector& To, const FVector& Eye, float Clear);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	bool Put(const FVector& Where, double Yaw, int32 Kind);
	void HandleBlast(const FBlast& Blast);

	/** The box stops people and bullets, its child is the model. */
	UPROPERTY() TArray<TObjectPtr<UBoxComponent>> Props;
	FRandomStream Random;
};
