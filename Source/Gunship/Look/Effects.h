#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/GunshipTypes.h"
#include "Effects.generated.h"

class AUnitBase;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/** One flying piece of an effect: an instance in one of the pools. */
struct FEffectBit
{
	FVector Place = FVector::ZeroVector;
	/** cm/s */
	FVector Velocity = FVector::ZeroVector;
	/** The meshes are 1 m in radius, so a scale is metres. */
	FVector From = FVector::OneVector;
	FVector To = FVector::OneVector;
	FQuat Turn = FQuat::Identity;
	/** What the material reads. The meaning differs from kind to kind. */
	float Data[4] = {1.f, 1.f, 1.f, 1.f};
	/** cm/s2 */
	float Gravity = 0.f;
	/** Part of the speed lost each second. */
	float Drag = 0.f;
	/** Does not fall below this. */
	float Floor = -1.0e9f;
	/** Below 0: waits. */
	float Age = 0.f;
	/** 0 is free. */
	float Life = 0.f;
};

/**
 * Explosions, smoke, dust, tracers, fires. Every kind is one instanced mesh with a fixed number of pieces,
 * so a whole battle is a handful of draw calls. When a pool is full the oldest piece goes.
 */
UCLASS()
class AEffects : public AActor
{
	GENERATED_BODY()

public:
	AEffects();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	enum EPool : int32
	{
		/** Data: temperature */
		Fire,
		/** Data: opacity, pale (0 soot, 1 dust), warm */
		Smoke,
		/** Lumps of earth */
		Dirt,
		/** Data: colour and power. Soft balls */
		Glow,
		/** The same with hard edges */
		Tracer,
		Ring,
		/** Hot gas: only thermal sees it. One pool has one heat, so there are two */
		PlumeHot,
		PlumeWarm,
		PoolCount
	};

	struct FPool
	{
		TArray<FEffectBit> Bits;
		int32 Next = 0;
		int32 Alive = 0;
	};

	struct FBurning
	{
		FVector Place = FVector::ZeroVector;
		TWeakObjectPtr<AActor> Wreck;
		float Left = 0.f;
		float NextFire = 0.f;
		float NextSmoke = 0.f;
		float Size = 1.f;
	};

	/** A fuel tank that leaks, burns or did blow up. */
	struct FTankSite
	{
		FTankHurt Hurt;
		float Age = 0.f;
		float Heat = 0.f;
		float ShownHeat = -1.f;
		/** The newest holes. */
		TArray<FVector, TInlineAllocator<4>> Leaks, Ways;
		float NextFire = 0.f, NextJet = 0.f, NextSmoke = 0.f, NextPlume = 0.f, NextLight = 0.f;
	};

	struct FCrater
	{
		FVector Place = FVector::ZeroVector;
		float Heat = 0.f;
		float Shown = -1.f;
		/** Heat lost each second. */
		float Cooling = 0.f;
	};

	struct FFlash
	{
		float Peak = 0.f;
		float Age = 0.f;
		float Life = 0.f;
	};

	void OnBlast(const FBlast& Blast);
	void OnCollapse(const FVector& Where);
	void OnUnitKilled(AUnitBase* Unit, const FBlast& Cause);
	void OnGroundShot(const FVector& From, const FVector& To, ETeam Team);
	void OnMissile(const FVector& Where);
	void OnTank(const FTankHurt& Hurt);
	void RunTank(FTankSite& Site, UStaticMeshComponent* Skin, float DeltaSeconds);
	/** Hot gas from a fire of this size in metres. */
	void AddPlume(const FVector& Place, double Size, float Rise);

	FEffectBit& Add(EPool Kind, const FVector& Place, const FVector& Velocity, double From, double To, float Life);
	void AddFire(const FVector& Place, const FVector& Velocity, double Size, float Life, float Temperature = 1.f, float Delay = 0.f);
	void AddSmoke(const FVector& Place, const FVector& Velocity, double From, double To, float Life, float Opacity, float Pale, float Warm = 0.f, float Delay = 0.f);
	void AddDirt(const FVector& Place, const FVector& Velocity, double Size, float Life, float Floor);
	void AddGlow(const FVector& Place, double From, double To, float Life, const FLinearColor& Color, float Power);
	void AddCrater(const FVector& Place, double Radius, float Heat, float Seconds);
	void AddLight(const FVector& Place, float Candelas, float Radius, float Life);
	void AddBurning(const FVector& Place, AActor* Wreck, float Seconds, float Size);

	void Spark(const FBlast& Blast);
	void Burst(const FVector& Place, float Size);
	void BigBurst(const FVector& Place);

	void MovePool(int32 Kind, float DeltaSeconds);
	float GroundUnder(const FVector& Place) const;

	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> CraterMeshes;
	/** What thermal sees of a tank that gets hot: never in the normal picture. */
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TankSkins;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lights;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SmokePaint;

	FPool Pools[PoolCount];
	TArray<FCrater> Craters;
	int32 NextCrater = 0;
	TArray<FFlash> Flashes;
	int32 NextFlash = 0;
	TArray<FBurning> Fires;
	/** In the order of TankSkins. */
	TArray<FTankSite> Tanks;
	/** -1 before the first look at the hub. */
	int32 ShownNight = -1;
	float CraterClock = 0.f;
};
