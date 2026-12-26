#include "Look/Effects.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Gunship.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"

namespace EffectsLocal
{
	/** Pieces of each kind, in the order of EPool. */
	static constexpr int32 Room[] = {360, 560, 220, 64, 110, 6, 90, 110};
	static constexpr int32 CraterRoom = 32;
	static constexpr int32 LightRoom = 8;
	static constexpr int32 BurningRoom = 12;
	static constexpr int32 TankRoom = 14;
	/** Free pieces wait at this size: nothing to see, but no singular matrix either. */
	static constexpr double Tiny = 0.0001;
	/** cm/s */
	static const FVector Wind(140.0, 70.0, 0.0);

	static float Range(float Min, float Max)
	{
		return FMath::FRandRange(Min, Max);
	}

	/** Any direction in the upper half. */
	static FVector UpperHalf()
	{
		FVector Way = FMath::VRand();
		Way.Z = FMath::Abs(Way.Z);
		return Way;
	}

	static UStaticMesh* PuffMesh()
	{
		return LowPoly::GetMesh(TEXT("FxPuff"), [](FLowPoly& Model)
		{
			Model.AddBall(FVector::ZeroVector, FVector(100.0), FLinearColor::White, 0.16, 11);
		});
	}

	static UStaticMesh* BallMesh()
	{
		return LowPoly::GetMesh(TEXT("FxBall"), [](FLowPoly& Model)
		{
			Model.AddBall(FVector::ZeroVector, FVector(100.0), FLinearColor::White, 0.0, 0);
		});
	}

	static UStaticMesh* LumpMesh()
	{
		return LowPoly::GetMesh(TEXT("FxLump"), [](FLowPoly& Model)
		{
			Model.AddBall(FVector::ZeroVector, FVector(100.0), FLinearColor(0.13f, 0.085f, 0.05f), 0.35, 5);
		});
	}

	static UStaticMesh* BarMesh()
	{
		return LowPoly::GetMesh(TEXT("FxBar"), [](FLowPoly& Model)
		{
			Model.AddBar(FVector(-100.0, 0.0, 0.0), FVector(100.0, 0.0, 0.0), 60.0, 100.0, FLinearColor::White, 4);
		});
	}

	static UStaticMesh* RingMesh()
	{
		return LowPoly::GetMesh(TEXT("FxRing"), [](FLowPoly& Model)
		{
			constexpr int32 Sides = 24;
			const auto Rim = [](int32 Side, double Radius)
			{
				const double Angle = UE_DOUBLE_TWO_PI * Side / Sides;
				return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * Radius;
			};
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				Model.AddQuad(Rim(Side, 86.0), Rim(Side, 100.0), Rim(Side + 1, 100.0), Rim(Side + 1, 86.0), FLinearColor::White);
			}
		});
	}

	/** Upright, 1 m in radius and in height, on the ground. */
	static UStaticMesh* TankMesh()
	{
		return LowPoly::GetMesh(TEXT("FxTank"), [](FLowPoly& Model)
		{
			Model.AddBar(FVector::ZeroVector, FVector(0.0, 0.0, 100.0), 100.0, 100.0, FLinearColor::Gray, 12);
		});
	}

	static UStaticMesh* CraterMesh()
	{
		return LowPoly::GetMesh(TEXT("FxCrater"), [](FLowPoly& Model)
		{
			constexpr int32 Sides = 11;
			FRandomStream Random(3);
			TArray<FVector> Outer, Rim;
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				const double Angle = UE_DOUBLE_TWO_PI * Side / Sides;
				const FVector Way(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
				Outer.Add(Way * Random.FRandRange(82.f, 118.f) + FVector(0.0, 0.0, -14.0));
				Rim.Add(Way * Random.FRandRange(50.f, 64.f) + FVector(0.0, 0.0, 13.0));
			}
			const FLinearColor Earth(0.075f, 0.052f, 0.035f), Soot(0.012f, 0.010f, 0.009f);
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				const int32 Other = (Side + 1) % Sides;
				Model.AddQuad(Rim[Side], Outer[Side], Outer[Other], Rim[Other], Earth);
				Model.AddTri(FVector(0.0, 0.0, 3.0), Rim[Side], Rim[Other], Soot);
			}
		});
	}
}

AEffects::AEffects()
{
	PrimaryActorTick.bCanEverTick = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	static_assert(UE_ARRAY_COUNT(EffectsLocal::Room) == PoolCount);
	for (int32 Kind = 0; Kind < PoolCount; ++Kind)
	{
		UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("Pool%d"), Kind));
		Mesh->SetupAttachment(Root);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Meshes.Add(Mesh);
	}
	for (int32 Index = 0; Index < EffectsLocal::CraterRoom; ++Index)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Crater%d"), Index));
		Mesh->SetupAttachment(Root);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->SetVisibility(false);
		CraterMeshes.Add(Mesh);
	}
	for (int32 Index = 0; Index < EffectsLocal::TankRoom; ++Index)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("TankSkin%d"), Index));
		Mesh->SetupAttachment(Root);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bRenderInMainPass = false;
		Mesh->bRenderInDepthPass = false;
		Mesh->SetVisibility(false);
		TankSkins.Add(Mesh);
	}
	Meshes[PlumeHot]->bRenderInMainPass = Meshes[PlumeWarm]->bRenderInMainPass = false;
	Meshes[PlumeHot]->bRenderInDepthPass = Meshes[PlumeWarm]->bRenderInDepthPass = false;
	for (int32 Index = 0; Index < EffectsLocal::LightRoom; ++Index)
	{
		UPointLightComponent* Light = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("Light%d"), Index));
		Light->SetupAttachment(Root);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->SetVisibility(false);
		Lights.Add(Light);
	}
}

void AEffects::BeginPlay()
{
	Super::BeginPlay();

	UStaticMesh* Shapes[PoolCount] = {EffectsLocal::PuffMesh(), EffectsLocal::PuffMesh(), EffectsLocal::LumpMesh(), EffectsLocal::BallMesh(), EffectsLocal::BarMesh(), EffectsLocal::RingMesh(), EffectsLocal::PuffMesh(), EffectsLocal::PuffMesh()};
	static const TCHAR* Paints[PoolCount] = {TEXT("M_Fire"), TEXT("M_Smoke"), nullptr, TEXT("M_Glow"), TEXT("M_Glow"), TEXT("M_Glow"), nullptr, nullptr};
	for (int32 Kind = 0; Kind < PoolCount; ++Kind)
	{
		UInstancedStaticMeshComponent* Mesh = Meshes[Kind];
		const int32 Count = EffectsLocal::Room[Kind];
		Mesh->SetStaticMesh(Shapes[Kind]);
		if (Paints[Kind])
		{
			if (UMaterialInterface* Parent = LowPoly::FindMaterial(Paints[Kind]))
			{
				UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Parent, this);
				Mesh->SetMaterial(0, Paint);
				if (Kind == Smoke)
				{
					SmokePaint = Paint;
				}
				else if (Kind == Glow)
				{
					Paint->SetScalarParameterValue(TEXT("Soft"), 1.6f);
				}
			}
			else
			{
				// Grey balls would be worse than nothing
				Mesh->SetVisibility(false);
			}
		}
		Mesh->SetNumCustomDataFloats(4);
		TArray<FTransform> Start;
		Start.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(EffectsLocal::Tiny)), Count);
		Mesh->AddInstances(Start, false, false, false);
		Pools[Kind].Bits.SetNum(Count);
	}
	Heat::Set(Meshes[Fire], 1.f);
	Heat::Set(Meshes[Dirt], 0.4f);
	Heat::Set(Meshes[PlumeHot], 0.62f);
	Heat::Set(Meshes[PlumeWarm], 0.27f);
	for (UStaticMeshComponent* Skin : TankSkins)
	{
		Skin->SetStaticMesh(EffectsLocal::TankMesh());
	}

	for (UStaticMeshComponent* Mesh : CraterMeshes)
	{
		Mesh->SetStaticMesh(EffectsLocal::CraterMesh());
	}
	Craters.SetNum(CraterMeshes.Num());
	Flashes.SetNum(Lights.Num());

	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnBlast.AddUObject(this, &AEffects::OnBlast);
		Hub->OnCollapse.AddUObject(this, &AEffects::OnCollapse);
		Hub->OnUnitKilled.AddUObject(this, &AEffects::OnUnitKilled);
		Hub->OnGroundShot.AddUObject(this, &AEffects::OnGroundShot);
		Hub->OnMissile.AddUObject(this, &AEffects::OnMissile);
		Hub->OnTank.AddUObject(this, &AEffects::OnTank);
	}
}

void AEffects::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const int32 Night = Hub && !Hub->bNight ? 0 : 1;
	if (Night != ShownNight)
	{
		ShownNight = Night;
		if (SmokePaint)
		{
			SmokePaint->SetScalarParameterValue(TEXT("Light"), Night ? 0.05f : 1.f);
		}
	}

	for (int32 Index = Fires.Num() - 1; Index >= 0; --Index)
	{
		FBurning& Burning = Fires[Index];
		Burning.Left -= DeltaSeconds;
		if (Burning.Left <= 0.f)
		{
			Fires.RemoveAtSwap(Index);
			continue;
		}
		if (const AActor* Wreck = Burning.Wreck.Get())
		{
			// A helicopter still falls. A jump means that it is used for something else by now
			const FVector Now = Wreck->GetActorLocation();
			if (FVector::DistSquared(Now, Burning.Place) < FMath::Square(1500.0))
			{
				Burning.Place = Now;
			}
			else
			{
				Burning.Wreck = nullptr;
			}
		}
		const float Strong = FMath::Clamp(Burning.Left / 8.f, 0.25f, 1.f) * Burning.Size;
		Burning.NextFire -= DeltaSeconds;
		if (Burning.NextFire <= 0.f)
		{
			Burning.NextFire = 0.16f;
			const FVector Off(EffectsLocal::Range(-130.f, 130.f), EffectsLocal::Range(-130.f, 130.f), EffectsLocal::Range(60.f, 160.f));
			AddFire(Burning.Place + Off * Strong, FVector(0.0, 0.0, 350.0) + EffectsLocal::Wind, EffectsLocal::Range(0.9f, 1.6f) * Strong, EffectsLocal::Range(0.5f, 0.9f), 0.85f);
		}
		Burning.NextSmoke -= DeltaSeconds;
		if (Burning.NextSmoke <= 0.f)
		{
			Burning.NextSmoke = 0.42f;
			AddSmoke(Burning.Place + FVector(0.0, 0.0, 280.0), FVector(EffectsLocal::Range(-60.f, 60.f), EffectsLocal::Range(-60.f, 60.f), EffectsLocal::Range(480.f, 640.f)) + EffectsLocal::Wind,
				1.6 * Strong, EffectsLocal::Range(6.f, 8.f) * Strong, EffectsLocal::Range(6.f, 8.f), 0.6f, 0.06f, 0.35f);
			AddPlume(Burning.Place + FVector(0.0, 0.0, 250.0), 1.7 * Strong, 520.f);
		}
	}

	for (int32 Index = 0; Index < Tanks.Num(); ++Index)
	{
		RunTank(Tanks[Index], TankSkins[Index], DeltaSeconds);
	}

	for (int32 Kind = 0; Kind < PoolCount; ++Kind)
	{
		MovePool(Kind, DeltaSeconds);
	}

	for (int32 Index = 0; Index < Flashes.Num(); ++Index)
	{
		FFlash& Flash = Flashes[Index];
		if (Flash.Life > 0.f)
		{
			Flash.Age += DeltaSeconds;
			const float Left = 1.f - Flash.Age / Flash.Life;
			if (Left <= 0.f)
			{
				Flash.Life = 0.f;
				Lights[Index]->SetVisibility(false);
			}
			else
			{
				Lights[Index]->SetIntensity(Flash.Peak * Left * Left);
			}
		}
	}

	CraterClock += DeltaSeconds;
	if (CraterClock > 0.5f)
	{
		for (int32 Index = 0; Index < Craters.Num(); ++Index)
		{
			FCrater& Crater = Craters[Index];
			if (Crater.Heat > 0.f)
			{
				Crater.Heat = FMath::Max(Crater.Heat - Crater.Cooling * CraterClock, 0.f);
				if (Crater.Heat <= 0.f || FMath::Abs(Crater.Heat - Crater.Shown) > 0.015f)
				{
					Crater.Shown = Crater.Heat;
					Heat::Set(CraterMeshes[Index], Crater.Heat);
				}
			}
		}
		CraterClock = 0.f;
	}
}

void AEffects::MovePool(int32 Kind, float DeltaSeconds)
{
	FPool& Pool = Pools[Kind];
	if (Pool.Alive <= 0)
	{
		return;
	}
	UInstancedStaticMeshComponent* Mesh = Meshes[Kind];
	Pool.Alive = 0;
	for (int32 Index = 0; Index < Pool.Bits.Num(); ++Index)
	{
		FEffectBit& Bit = Pool.Bits[Index];
		if (Bit.Life <= 0.f)
		{
			continue;
		}
		Bit.Age += DeltaSeconds;
		if (Bit.Age >= Bit.Life)
		{
			Bit.Life = 0.f;
			Mesh->UpdateInstanceTransform(Index, FTransform(FQuat::Identity, Bit.Place, FVector(EffectsLocal::Tiny)), true, false, true);
			continue;
		}
		++Pool.Alive;
		if (Bit.Age < 0.f)
		{
			// Took the place of an older one that must not stand still meanwhile
			Mesh->UpdateInstanceTransform(Index, FTransform(FQuat::Identity, Bit.Place, FVector(EffectsLocal::Tiny)), true, false, true);
			continue;
		}

		Bit.Velocity.Z -= Bit.Gravity * DeltaSeconds;
		Bit.Velocity *= FMath::Exp(-Bit.Drag * DeltaSeconds);
		Bit.Place += Bit.Velocity * DeltaSeconds;
		if (Bit.Place.Z < Bit.Floor)
		{
			Bit.Place.Z = Bit.Floor;
			Bit.Velocity = FVector::ZeroVector;
		}

		const float T = Bit.Age / Bit.Life;
		const float Quick = 1.f - FMath::Square(1.f - T);
		FVector Scale = FMath::Lerp(Bit.From, Bit.To, static_cast<double>(Quick));
		float Data[4] = {Bit.Data[0], Bit.Data[1], Bit.Data[2], Bit.Data[3]};
		switch (Kind)
		{
		case Fire:
			// Swells at once, then burns down to a black lump and is gone
			Scale *= FMath::Min(0.45f + T * 4.f, 1.f) * (1.f - FMath::SmoothStep(0.55f, 1.f, T));
			Data[0] *= 1.f - 0.95f * FMath::Pow(T, 1.3f);
			break;
		case Smoke:
			Data[0] *= FMath::Min(T * 12.f, 1.f) * FMath::Pow(1.f - T, 1.1f);
			Data[2] *= FMath::Square(1.f - T);
			break;
		case Dirt:
			Scale *= 1.f - FMath::SmoothStep(0.8f, 1.f, T);
			break;
		case PlumeHot:
		case PlumeWarm:
			// Cools to nothing instead of going out
			Scale *= 1.f - FMath::SmoothStep(0.45f, 1.f, T);
			break;
		case Glow:
		case Ring:
			Data[3] *= FMath::Square(1.f - T);
			break;
		default:
			break;
		}
		Scale = Scale.ComponentMax(FVector(EffectsLocal::Tiny));
		Mesh->UpdateInstanceTransform(Index, FTransform(Bit.Turn, Bit.Place, Scale), true, false, true);
		Mesh->SetCustomData(Index, MakeArrayView(static_cast<const float*>(Data), 4), false);
	}
}

FEffectBit& AEffects::Add(EPool Kind, const FVector& Place, const FVector& Velocity, double From, double To, float Life)
{
	FPool& Pool = Pools[Kind];
	FEffectBit& Bit = Pool.Bits[Pool.Next];
	Pool.Next = (Pool.Next + 1) % Pool.Bits.Num();
	++Pool.Alive;
	Bit = FEffectBit();
	Bit.Place = Place;
	Bit.Velocity = Velocity;
	Bit.From = FVector(From);
	Bit.To = FVector(To);
	Bit.Life = Life;
	return Bit;
}

void AEffects::AddFire(const FVector& Place, const FVector& Velocity, double Size, float Life, float Temperature, float Delay)
{
	FEffectBit& Bit = Add(Fire, Place, Velocity, Size * 0.6, Size, Life);
	Bit.Turn = FRotator(EffectsLocal::Range(0.f, 360.f), EffectsLocal::Range(0.f, 360.f), 0.f).Quaternion();
	Bit.Data[0] = Temperature;
	Bit.Drag = 2.2f;
	Bit.Age = -Delay;
}

void AEffects::AddSmoke(const FVector& Place, const FVector& Velocity, double From, double To, float Life, float Opacity, float Pale, float Warm, float Delay)
{
	// Never turned: the soft rim in M_Smoke counts on it
	FEffectBit& Bit = Add(Smoke, Place, Velocity, From, To, Life);
	const FVector Shape(EffectsLocal::Range(0.8f, 1.2f), EffectsLocal::Range(0.8f, 1.2f), EffectsLocal::Range(0.75f, 1.f));
	Bit.From *= Shape;
	Bit.To *= Shape;
	Bit.Data[0] = Opacity;
	Bit.Data[1] = Pale;
	Bit.Data[2] = Warm;
	Bit.Drag = 0.35f;
	Bit.Age = -Delay;
}

void AEffects::AddDirt(const FVector& Place, const FVector& Velocity, double Size, float Life, float Floor)
{
	FEffectBit& Bit = Add(Dirt, Place, Velocity, Size, Size, Life);
	Bit.Turn = FRotator(EffectsLocal::Range(0.f, 360.f), EffectsLocal::Range(0.f, 360.f), 0.f).Quaternion();
	Bit.Gravity = 1300.f;
	Bit.Drag = 0.15f;
	Bit.Floor = Floor;
}

void AEffects::AddGlow(const FVector& Place, double From, double To, float Life, const FLinearColor& Color, float Power)
{
	FEffectBit& Bit = Add(Glow, Place, FVector::ZeroVector, From, To, Life);
	Bit.Data[0] = Color.R;
	Bit.Data[1] = Color.G;
	Bit.Data[2] = Color.B;
	Bit.Data[3] = Power;
}

float AEffects::GroundUnder(const FVector& Place) const
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const APlaceBase* Ground = Hub ? Hub->Place.Get() : nullptr;
	return Ground && Ground->IsReady() ? Ground->GroundZ(Place.X, Place.Y) : static_cast<float>(Place.Z);
}

void AEffects::AddCrater(const FVector& Place, double Radius, float Heat, float Seconds)
{
	const float GroundZ = GroundUnder(Place);
	// On a roof or in the air
	if (Craters.Num() == 0 || FMath::Abs(Place.Z - GroundZ) > 350.0)
	{
		return;
	}
	int32 Index = INDEX_NONE;
	for (int32 Other = 0; Other < Craters.Num(); ++Other)
	{
		// A second hit warms the old one up again
		if (Craters[Other].Shown >= 0.f && FVector::DistSquaredXY(Craters[Other].Place, Place) < FMath::Square(Radius * 60.0)
			&& CraterMeshes[Other]->GetRelativeScale3D().X >= Radius * 0.7)
		{
			Craters[Other].Heat = FMath::Max(Craters[Other].Heat, Heat);
			Craters[Other].Cooling = Heat / Seconds;
			return;
		}
	}
	Index = NextCrater;
	NextCrater = (NextCrater + 1) % Craters.Num();

	// Lies on the slope
	const double Step = Radius * 70.0;
	const double SlopeX = (GroundUnder(Place + FVector(Step, 0.0, 0.0)) - GroundUnder(Place - FVector(Step, 0.0, 0.0))) / (2.0 * Step);
	const double SlopeY = (GroundUnder(Place + FVector(0.0, Step, 0.0)) - GroundUnder(Place - FVector(0.0, Step, 0.0))) / (2.0 * Step);
	const FVector Normal = FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal();
	const FQuat Turn = FQuat::FindBetweenNormals(FVector::UpVector, Normal) * FQuat(FVector::UpVector, EffectsLocal::Range(0.f, UE_TWO_PI));

	FCrater& Crater = Craters[Index];
	Crater.Place = FVector(Place.X, Place.Y, GroundZ);
	Crater.Heat = Heat;
	Crater.Shown = Heat;
	Crater.Cooling = Heat / Seconds;
	UStaticMeshComponent* Mesh = CraterMeshes[Index];
	Mesh->SetWorldTransform(FTransform(Turn, Crater.Place + Normal * 12.0, FVector(Radius, Radius, FMath::Min(Radius, 3.5))));
	Mesh->SetVisibility(true);
	::Heat::Set(Mesh, Heat);
}

void AEffects::AddLight(const FVector& Place, float Candelas, float Radius, float Life)
{
	// By day the sun drowns it
	if (ShownNight == 0 || Lights.Num() == 0)
	{
		return;
	}
	const int32 Index = NextFlash;
	NextFlash = (NextFlash + 1) % Lights.Num();
	Flashes[Index].Peak = Candelas;
	Flashes[Index].Age = 0.f;
	Flashes[Index].Life = Life;
	UPointLightComponent* Light = Lights[Index];
	Light->SetWorldLocation(Place);
	Light->SetAttenuationRadius(Radius);
	Light->SetLightColor(FLinearColor(1.f, 0.62f, 0.28f));
	Light->SetIntensity(Candelas);
	Light->SetVisibility(true);
}

void AEffects::AddBurning(const FVector& Place, AActor* Wreck, float Seconds, float Size)
{
	if (Fires.Num() >= EffectsLocal::BurningRoom)
	{
		Fires.RemoveAt(0);
	}
	FBurning& Burning = Fires.AddDefaulted_GetRef();
	Burning.Place = Place;
	Burning.Wreck = Wreck;
	Burning.Left = Seconds;
	Burning.Size = Size;
}

void AEffects::OnBlast(const FBlast& Blast)
{
	switch (Blast.Weapon)
	{
	case EGunWeapon::Gun25:
		Spark(Blast);
		break;
	case EGunWeapon::Gun40:
		Burst(Blast.Location, 1.f);
		break;
	case EGunWeapon::Gun105:
		BigBurst(Blast.Location);
		break;
	default:
		Burst(Blast.Location, FMath::Clamp(Blast.Radius / 900.f, 0.35f, 1.3f));
		break;
	}
}

void AEffects::Spark(const FBlast& Blast)
{
	const FVector Place = Blast.Location;
	AddGlow(Place + FVector(0.0, 0.0, 40.0), 1.1, 1.9, 0.11f, FLinearColor(1.f, 0.72f, 0.35f), 1.6f);
	AddFire(Place + FVector(0.0, 0.0, 40.0), FVector(0.0, 0.0, 200.0), EffectsLocal::Range(0.55f, 0.85f), 0.22f, 1.f);
	AddSmoke(Place + FVector(0.0, 0.0, 50.0), FVector(EffectsLocal::Range(-80.f, 80.f), EffectsLocal::Range(-80.f, 80.f), EffectsLocal::Range(220.f, 380.f)), 0.7, EffectsLocal::Range(2.f, 2.8f), EffectsLocal::Range(0.8f, 1.2f), 0.55f, 0.85f);
	const float Floor = static_cast<float>(Place.Z) - 20.f;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		AddDirt(Place, EffectsLocal::UpperHalf() * FVector(450.0, 450.0, 900.0), EffectsLocal::Range(0.12f, 0.22f), 0.7f, Floor);
	}
}

void AEffects::Burst(const FVector& Place, float Size)
{
	const FVector Middle = Place + FVector(0.0, 0.0, 120.0 * Size);
	AddGlow(Middle, 5.0 * Size, 9.0 * Size, 0.16f, FLinearColor(1.f, 0.8f, 0.5f), 1.8f);
	AddLight(Place + FVector(0.0, 0.0, 400.0), 2600.f * Size, 6000.f, 0.35f);
	for (int32 Index = 0; Index < 7; ++Index)
	{
		const FVector Way = EffectsLocal::UpperHalf();
		AddFire(Middle + Way * 110.0 * Size, Way * FVector(700.0, 700.0, 900.0) * Size, EffectsLocal::Range(1.3f, 2.5f) * Size, EffectsLocal::Range(0.4f, 0.8f), EffectsLocal::Range(0.8f, 1.f));
	}
	for (int32 Index = 0; Index < 5; ++Index)
	{
		const FVector Way = EffectsLocal::UpperHalf();
		AddSmoke(Middle + Way * 150.0 * Size, Way * FVector(260.0, 260.0, 420.0) * Size + EffectsLocal::Wind * 0.6, 1.8 * Size, EffectsLocal::Range(4.f, 6.f) * Size, EffectsLocal::Range(2.2f, 3.8f), 0.55f, EffectsLocal::Range(0.45f, 0.8f), 0.6f, 0.08f);
	}
	const float Floor = GroundUnder(Place) - 10.f;
	for (int32 Index = 0; Index < 9; ++Index)
	{
		AddDirt(Place, EffectsLocal::UpperHalf() * FVector(900.0, 900.0, 1700.0) * FMath::Sqrt(Size), EffectsLocal::Range(0.18f, 0.42f) * Size, EffectsLocal::Range(1.3f, 2.f), Floor);
	}
	AddCrater(Place, 2.6 * Size, 0.6f, 14.f);
}

void AEffects::BigBurst(const FVector& Place)
{
	const FVector Middle = Place + FVector(0.0, 0.0, 350.0);
	// The flash fills a tight picture for a moment
	AddGlow(Middle, 26.0, 46.0, 0.22f, FLinearColor(1.f, 0.93f, 0.8f), 2.4f);
	AddGlow(Middle, 12.0, 20.0, 0.5f, FLinearColor(1.f, 0.6f, 0.25f), 1.4f);
	AddLight(Place + FVector(0.0, 0.0, 1400.0), 26000.f, 22000.f, 0.9f);

	FEffectBit& Wave = Add(Ring, Place + FVector(0.0, 0.0, 130.0), FVector::ZeroVector, 5.0, 46.0, 0.55f);
	Wave.Data[0] = 1.f;
	Wave.Data[1] = 0.86f;
	Wave.Data[2] = 0.68f;
	Wave.Data[3] = 0.12f;

	for (int32 Index = 0; Index < 20; ++Index)
	{
		const FVector Way = EffectsLocal::UpperHalf();
		AddFire(Middle + Way * 420.0, Way * FVector(2100.0, 2100.0, 2300.0) * EffectsLocal::Range(0.5f, 1.f), EffectsLocal::Range(3.6f, 6.8f), EffectsLocal::Range(0.8f, 1.6f), EffectsLocal::Range(0.8f, 1.f), Index < 12 ? 0.f : EffectsLocal::Range(0.03f, 0.15f));
	}
	const float Floor = GroundUnder(Place) - 20.f;
	for (int32 Index = 0; Index < 34; ++Index)
	{
		AddDirt(Place, EffectsLocal::UpperHalf() * FVector(1700.0, 1700.0, 4200.0) * EffectsLocal::Range(0.5f, 1.f), EffectsLocal::Range(0.35f, 1.15f), EffectsLocal::Range(2.4f, 4.2f), Floor);
	}
	// The column
	for (int32 Index = 0; Index < 9; ++Index)
	{
		AddSmoke(Place + FVector(EffectsLocal::Range(-250.f, 250.f), EffectsLocal::Range(-250.f, 250.f), 200.0 + Index * 130.0),
			FVector(EffectsLocal::Range(-90.f, 90.f), EffectsLocal::Range(-90.f, 90.f), 500.0 + Index * 210.0), 4.0, EffectsLocal::Range(8.f, 11.f), EffectsLocal::Range(3.5f, 6.f), 0.7f, EffectsLocal::Range(0.35f, 0.7f), 0.8f, 0.1f);
	}
	// The skirt of dust that runs outward and then hangs there
	for (int32 Index = 0; Index < 12; ++Index)
	{
		const double Angle = UE_DOUBLE_TWO_PI * Index / 12.0 + EffectsLocal::Range(-0.2f, 0.2f);
		const FVector Way(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
		AddSmoke(Place + Way * 500.0 + FVector(0.0, 0.0, 180.0), Way * EffectsLocal::Range(500.f, 900.f) + EffectsLocal::Wind * 0.7 + FVector(0.0, 0.0, 60.0), 4.0, EffectsLocal::Range(9.f, 13.f), EffectsLocal::Range(8.f, 14.f), 0.42f, EffectsLocal::Range(0.6f, 0.9f), 0.2f, 0.05f);
	}
	for (int32 Index = 0; Index < 5; ++Index)
	{
		AddPlume(Middle + EffectsLocal::UpperHalf() * 400.0, EffectsLocal::Range(3.5f, 5.f), EffectsLocal::Range(500.f, 1200.f));
	}
	AddCrater(Place, 9.0, 0.9f, 35.f);
}

void AEffects::OnCollapse(const FVector& Where)
{
	const FVector Place(Where.X, Where.Y, FMath::Max(Where.Z, static_cast<double>(GroundUnder(Where))));
	for (int32 Index = 0; Index < 18; ++Index)
	{
		const double Angle = UE_DOUBLE_TWO_PI * Index / 18.0 + EffectsLocal::Range(-0.2f, 0.2f);
		const FVector Way(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
		const bool bLow = Index % 3 != 0;
		AddSmoke(Place + Way * EffectsLocal::Range(200.f, 600.f) + FVector(0.0, 0.0, bLow ? 200.0 : 600.0), Way * (bLow ? 520.0 : 160.0) + FVector(0.0, 0.0, bLow ? 60.0 : 340.0) + EffectsLocal::Wind * 0.8,
			4.0, EffectsLocal::Range(9.f, 14.f), EffectsLocal::Range(6.f, 11.f), 0.6f, EffectsLocal::Range(0.75f, 1.f), 0.f, EffectsLocal::Range(0.f, 0.35f));
	}
	for (int32 Index = 0; Index < 16; ++Index)
	{
		AddDirt(Place + FVector(0.0, 0.0, 300.0), EffectsLocal::UpperHalf() * FVector(1000.0, 1000.0, 1300.0), EffectsLocal::Range(0.3f, 0.8f), EffectsLocal::Range(1.6f, 2.6f), static_cast<float>(Place.Z) - 10.f);
	}
	// Something in there always burns for a while
	AddBurning(Place + FVector(0.0, 0.0, 120.0), nullptr, EffectsLocal::Range(20.f, 32.f), 1.5f);
}

void AEffects::AddPlume(const FVector& Place, double Size, float Rise)
{
	const auto Puff = [&](EPool Kind, double Up, double From, double To, float Life)
	{
		const FVector Side(EffectsLocal::Range(-90.f, 90.f), EffectsLocal::Range(-90.f, 90.f), Rise);
		FEffectBit& Bit = Add(Kind, Place + FVector(0.0, 0.0, Up), Side + EffectsLocal::Wind, From, To, Life);
		Bit.Turn = FRotator(EffectsLocal::Range(0.f, 360.f), EffectsLocal::Range(0.f, 360.f), 0.f).Quaternion();
		Bit.Drag = 0.25f;
	};
	Puff(PlumeHot, 0.0, Size * 0.7, Size, EffectsLocal::Range(0.8f, 1.3f));
	Puff(PlumeWarm, Size * 120.0, Size * 0.9, Size * 1.9, EffectsLocal::Range(2.6f, 4.2f));
}

void AEffects::OnTank(const FTankHurt& Hurt)
{
	int32 Index = Tanks.IndexOfByPredicate([&Hurt](const FTankSite& Each) { return Each.Hurt.Id == Hurt.Id; });
	if (Index == INDEX_NONE)
	{
		if (Tanks.Num() < TankSkins.Num())
		{
			Index = Tanks.AddDefaulted();
		}
		else
		{
			// The coldest one is missed least
			Index = 0;
			for (int32 Other = 1; Other < Tanks.Num(); ++Other)
			{
				Index = Tanks[Other].Heat < Tanks[Index].Heat ? Other : Index;
			}
			Tanks[Index] = FTankSite();
		}
	}
	FTankSite& Site = Tanks[Index];
	const bool bWorse = Hurt.Stage > Site.Hurt.Stage;
	Site.Hurt = Hurt;
	if (bWorse || Hurt.Stage == 1)
	{
		Site.Age = 0.f;
	}
	if (Site.Leaks.Num() >= 4)
	{
		Site.Leaks.RemoveAt(0);
		Site.Ways.RemoveAt(0);
	}
	Site.Leaks.Add(Hurt.Leak);
	Site.Ways.Add(Hurt.Out);

	// Burnt fuel leaves a low hot floor, a standing tank is hot up to its roof
	const double Height = Hurt.Stage == 3 ? 160.0 : Hurt.Height + 45.0;
	const double Wide = Hurt.Radius * (Hurt.Stage == 3 ? 1.12 : 1.015);
	TankSkins[Index]->SetWorldTransform(FTransform(FQuat::Identity, Hurt.Middle, FVector(Wide, Wide, Height) / 100.0));
	TankSkins[Index]->SetVisibility(true);

	if (Hurt.Stage == 3 && bWorse)
	{
		// The fireball that rolls up
		const FVector Middle = Hurt.Middle + FVector(0.0, 0.0, 600.0);
		AddGlow(Middle, 30.0, 60.0, 0.4f, FLinearColor(1.f, 0.7f, 0.35f), 2.f);
		AddLight(Middle + FVector(0.0, 0.0, 1500.0), 34000.f, 26000.f, 2.2f);
		for (int32 Ball = 0; Ball < 34; ++Ball)
		{
			const FVector Way = EffectsLocal::UpperHalf();
			AddFire(Middle + Way * FVector(900.0, 900.0, 700.0), Way * FVector(1500.0, 1500.0, 1400.0) + FVector(0.0, 0.0, EffectsLocal::Range(900.f, 3600.f)), EffectsLocal::Range(5.f, 10.f), EffectsLocal::Range(1.2f, 2.8f), EffectsLocal::Range(0.85f, 1.f), EffectsLocal::Range(0.f, 0.35f));
		}
		for (int32 Puff = 0; Puff < 14; ++Puff)
		{
			AddSmoke(Middle + EffectsLocal::UpperHalf() * 900.0, EffectsLocal::UpperHalf() * 300.0 + FVector(0.0, 0.0, EffectsLocal::Range(900.f, 2000.f)) + EffectsLocal::Wind, 7.0, EffectsLocal::Range(15.f, 22.f), EffectsLocal::Range(9.f, 14.f), 0.8f, 0.02f, 0.3f, EffectsLocal::Range(0.5f, 1.4f));
		}
		for (int32 Puff = 0; Puff < 10; ++Puff)
		{
			AddPlume(Middle + EffectsLocal::UpperHalf() * 1000.0, EffectsLocal::Range(6.f, 9.f), EffectsLocal::Range(900.f, 2200.f));
		}
	}
}

void AEffects::RunTank(FTankSite& Site, UStaticMeshComponent* Skin, float DeltaSeconds)
{
	const FTankHurt& Hurt = Site.Hurt;
	Site.Age += DeltaSeconds;

	// The metal follows the fire slowly, up and down
	const float FireTime = Hurt.Stage == 1 ? 45.f : Hurt.Stage == 2 ? 1.0e6f : 40.f;
	const bool bAlight = Site.Age < FireTime;
	const float Wanted = !bAlight ? 0.f : Hurt.Stage == 1 ? 0.42f : 0.88f;
	if (Hurt.Stage == 3 && Site.Age < 0.2f)
	{
		Site.Heat = 0.95f;
	}
	Site.Heat = Wanted > Site.Heat ? FMath::Min(Site.Heat + DeltaSeconds * 0.13f, Wanted) : FMath::Max(Site.Heat - DeltaSeconds * 0.012f, Wanted);
	if (FMath::Abs(Site.Heat - Site.ShownHeat) > 0.012f)
	{
		Site.ShownHeat = Site.Heat;
		::Heat::Set(Skin, Site.Heat);
	}
	if (!bAlight)
	{
		return;
	}

	Site.NextFire -= DeltaSeconds;
	Site.NextJet -= DeltaSeconds;
	Site.NextSmoke -= DeltaSeconds;
	Site.NextPlume -= DeltaSeconds;
	Site.NextLight -= DeltaSeconds;
	const FVector Up(0.0, 0.0, 1.0);

	// Out of the holes
	if (Hurt.Stage < 3 && Site.NextJet <= 0.f)
	{
		Site.NextJet = Hurt.Stage == 1 ? 0.13f : 0.09f;
		const float Strong = Hurt.Stage == 1 ? 1.f : 1.9f;
		const int32 Hole = FMath::RandHelper(Site.Leaks.Num());
		AddFire(Site.Leaks[Hole] + Site.Ways[Hole] * 60.0, Site.Ways[Hole] * EffectsLocal::Range(700.f, 1300.f) * Strong + Up * 260.0, EffectsLocal::Range(0.8f, 1.4f) * Strong, EffectsLocal::Range(0.45f, 0.85f), 0.95f);
	}
	if (Hurt.Stage == 1)
	{
		const int32 Hole = FMath::RandHelper(Site.Leaks.Num());
		if (Site.NextSmoke <= 0.f)
		{
			Site.NextSmoke = 0.3f;
			AddSmoke(Site.Leaks[Hole] + Site.Ways[Hole] * 200.0, Up * EffectsLocal::Range(420.f, 620.f) + EffectsLocal::Wind, 1.4, EffectsLocal::Range(5.f, 7.f), EffectsLocal::Range(5.f, 8.f), 0.68f, 0.03f, 0.1f);
		}
		if (Site.NextPlume <= 0.f)
		{
			Site.NextPlume = 0.35f;
			AddPlume(Site.Leaks[Hole] + Site.Ways[Hole] * 200.0 + Up * 150.0, 1.5, 480.f);
		}
		return;
	}

	// The whole roof, or the pool of fuel on the ground that burns down
	const float Strong = Hurt.Stage == 2 ? FMath::Min(0.5f + Site.Age * 0.12f, 1.f) : FMath::Clamp((FireTime - Site.Age) / 18.f, 0.25f, 1.f);
	const FVector Bed = Hurt.Middle + Up * (Hurt.Stage == 2 ? Hurt.Height + 60.f : 90.f);
	const double Angle = EffectsLocal::Range(0.f, UE_TWO_PI), Away = Hurt.Radius * 0.85 * FMath::Sqrt(FMath::FRand());
	const FVector Spot = Bed + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * Away;
	if (Site.NextFire <= 0.f)
	{
		Site.NextFire = 0.055f;
		AddFire(Spot, Up * EffectsLocal::Range(700.f, 1300.f) + EffectsLocal::Wind, EffectsLocal::Range(2.6f, 4.8f) * Strong, EffectsLocal::Range(0.7f, 1.2f), EffectsLocal::Range(0.85f, 1.f));
	}
	if (Site.NextSmoke <= 0.f)
	{
		Site.NextSmoke = 0.28f;
		AddSmoke(Bed + (Spot - Bed) * 0.4 + Up * 500.0, Up * EffectsLocal::Range(800.f, 1100.f) + EffectsLocal::Wind * 1.4, 4.5 * Strong, EffectsLocal::Range(12.f, 17.f) * Strong, EffectsLocal::Range(8.f, 11.f), 0.78f, 0.02f, 0.12f);
	}
	if (Site.NextPlume <= 0.f)
	{
		Site.NextPlume = 0.22f;
		AddPlume(Bed + (Spot - Bed) * 0.5 + Up * 550.0, 4.2 * Strong, 950.f);
	}
	if (Site.NextLight <= 0.f)
	{
		Site.NextLight = 0.45f;
		AddLight(Bed + Up * 1200.0, 9000.f * Strong, 12000.f, 0.9f);
	}
}

void AEffects::OnUnitKilled(AUnitBase* Unit, const FBlast& Cause)
{
	if (!IsValid(Unit))
	{
		return;
	}
	switch (Unit->Kind)
	{
	case EUnitKind::Technical:
	case EUnitKind::Truck:
	case EUnitKind::Armor:
	case EUnitKind::Helicopter:
	{
		const FVector Place = Unit->GetActorLocation();
		const float Size = Unit->Kind == EUnitKind::Technical ? 1.f : 1.35f;
		Burst(Place + FVector(0.0, 0.0, 100.0), Size * 1.25f);
		AddBurning(Place, Unit, EffectsLocal::Range(27.f, 33.f), Size);
		break;
	}
	default:
		break;
	}
}

void AEffects::OnGroundShot(const FVector& From, const FVector& To, ETeam Team)
{
	const FVector Path = To - From;
	const double Length = Path.Size();
	const FVector Way = Path.GetSafeNormal();
	if (Way.IsZero())
	{
		return;
	}
	const bool bOurs = Team == ETeam::Friendly;
	const FLinearColor Color = bOurs ? FLinearColor(1.f, 0.22f, 0.08f) : FLinearColor(0.25f, 1.f, 0.25f);
	AddGlow(From + Way * 60.0, 0.5, 0.9, 0.06f, FLinearColor(1.f, 0.75f, 0.4f), 1.2f);

	// Slower than a real bullet, or nobody would see it. Never sticks out at either end
	constexpr double Speed = 42000.0;
	const double Half = FMath::Min(550.0, Length * 0.4);
	const double Travel = Length - 2.0 * Half;
	FEffectBit& Bit = Add(Tracer, From + Way * Half, Way * Speed, 1.0, 1.0, static_cast<float>(FMath::Max(Travel / Speed, 0.04)));
	Bit.From = Bit.To = FVector(Half / 100.0, 0.16, 0.16);
	Bit.Turn = FRotationMatrix::MakeFromX(Way).ToQuat();
	Bit.Data[0] = Color.R;
	Bit.Data[1] = Color.G;
	Bit.Data[2] = Color.B;
	Bit.Data[3] = 1.4f;
	if (Travel / Speed < 0.04)
	{
		Bit.Velocity = FVector::ZeroVector;
	}
}

void AEffects::OnMissile(const FVector& Where)
{
	AddGlow(Where + FVector(0.0, 0.0, 150.0), 2.0, 4.0, 0.3f, FLinearColor(1.f, 0.8f, 0.5f), 1.8f);
	AddLight(Where + FVector(0.0, 0.0, 300.0), 1500.f, 4000.f, 0.5f);
	for (int32 Index = 0; Index < 6; ++Index)
	{
		AddSmoke(Where + FVector(0.0, 0.0, 80.0 + Index * 120.0), EffectsLocal::UpperHalf() * 200.0 + EffectsLocal::Wind, 0.8, EffectsLocal::Range(2.5f, 4.f), EffectsLocal::Range(2.5f, 4.5f), 0.6f, 1.f, 0.5f, Index * 0.05f);
	}
}
