#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VanProps.generated.h"

class UBoxComponent;
class UPointLightComponent;

/** The burned-out bus across the street, or a car that waits to take the recording away. */
UCLASS()
class AVanProp : public AActor
{
	GENERATED_BODY()

public:
	AVanProp();
	/** Lies across a street this wide, cm. */
	void MakeBlock(double Width);
	void MakeCar();
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Shape;
	UPROPERTY() TObjectPtr<UBoxComponent> Solid;
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	bool bFire = false;
	float PuffIn = 0.f;
};
