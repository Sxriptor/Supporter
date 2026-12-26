#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shared/GunshipTypes.h"
#include "GunshipShells.generated.h"

class UInstancedStaticMeshComponent;

/** One round on its way. */
struct FGunshipShell
{
	FVector From = FVector::ZeroVector;
	/** What the crosshair was on when it was fired. */
	FVector To = FVector::ZeroVector;
	/** Seconds from From to To. */
	float Flight = 1.f;
	/** How far the path rises above the straight line, cm. */
	float Arc = 0.f;
	/** The aim found no collision: go off at To anyway. */
	bool bBurstAtTo = false;
	float HitRadius = 25.f;
	float BlastRadius = 300.f;
	float Damage = 40.f;
	EGunWeapon Weapon = EGunWeapon::Gun25;
	/** Half the width of the picture is 1. */
	float DrawSize = 0.003f;

	float Age = 0.f;
	FVector Last = FVector::ZeroVector;

	FVector At(float Time) const;
};

/** All rounds and burning flares of the plane: moved here, drawn as one instanced mesh. The pawn steps it after its camera moved. */
UCLASS()
class UGunshipShells : public UActorComponent
{
	GENERATED_BODY()

public:
	UGunshipShells();

	/** Glow draws the rounds. It has to stay at the world's origin. */
	void Setup(UInstancedStaticMeshComponent* InGlow);
	/** Head: seconds it has been on its way already. */
	void Fire(const FGunshipShell& Shell, float Head = 0.f);
	void DropFlare(const FVector& Where, const FVector& Velocity, float Seconds);
	/** HalfWidth is the tangent of half the view angle: keeps far tracers a few pixels wide. */
	void Step(float DeltaSeconds, const FVector& Camera, float HalfWidth);

private:
	struct FFlareBit
	{
		FVector Where;
		FVector Velocity;
		float Left;
		float Full;
	};

	void Draw(const FVector& Camera, float HalfWidth);

	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Glow;
	TArray<FGunshipShell> Shells;
	TArray<FFlareBit> Bits;
	TArray<FTransform> Places;
	bool bDrawnEmpty = false;
};
