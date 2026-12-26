#include "Ground/GroundProps.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Ground/GroundModels.h"
#include "Gunship.h"
#include "Shared/GunshipHub.h"

namespace GroundPropsLocal
{
	constexpr int32 MostProps = 170;
	/** Along the way, cm. */
	constexpr double Gap = 1100.0;
	constexpr double Apart = 650.0;
}

AGroundProps::AGroundProps()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Base")));
}

void AGroundProps::BeginPlay()
{
	Super::BeginPlay();
	Random.Initialize(FMath::Rand());
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnBlast.AddUObject(this, &AGroundProps::HandleBlast);
	}
}

void AGroundProps::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnBlast.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

void AGroundProps::Line(const FVector& From, const FVector& To, const FVector& Eye, float Clear)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const APlaceBase* Place = Hub ? Hub->Place.Get() : nullptr;
	TArray<FVector> Path;
	if (!Place || !Place->FindPath(From, To, Path))
	{
		return;
	}
	int32 Made = 0;
	double Left = 600.0;
	const auto TryAt = [&](const FVector& Spot, const FVector& Way)
	{
		if (FVector::Dist2D(Spot, Eye) < Clear)
		{
			return;
		}
		// To one side: the squad walks in the middle and does not go around things
		const FVector Side = FVector(-Way.Y, Way.X, 0.0) * (Random.FRand() < 0.5f ? 1.0 : -1.0);
		for (double Off = Random.FRandRange(520.0, 760.0); Off > 250.0; Off -= 110.0)
		{
			if (Put(Spot + Side * Off, Way.Rotation().Yaw + Random.FRandRange(-20.0, 20.0), Random.RandRange(0, GroundModels::PropKinds - 1)))
			{
				++Made;
				return;
			}
		}
	};
	for (int32 Index = 1; Index < Path.Num(); ++Index)
	{
		const FVector Step = Path[Index] - Path[Index - 1];
		const double Length = Step.Size2D();
		const FVector Way = Step.GetSafeNormal2D();
		while (Left < Length)
		{
			TryAt(Path[Index - 1] + Way * Left, Way);
			Left += GroundPropsLocal::Gap * Random.FRandRange(0.6, 1.4);
		}
		Left -= Length;
	}
	// The place they are going to has to be held for a while
	for (int32 Index = 0; Index < 14; ++Index)
	{
		const double Angle = Index * 2.399963;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
		const FVector Spot = To + Out * Random.FRandRange(900.0, 2600.0);
		if (FVector::Dist2D(Spot, Eye) > Clear && Put(Spot, Out.Rotation().Yaw, Random.RandRange(0, GroundModels::PropKinds - 1)))
		{
			++Made;
		}
	}
	UE_LOG(LogGunship, Log, TEXT("Ground: %d things to hide behind"), Made);
}

bool AGroundProps::Put(const FVector& Where, double Yaw, int32 Kind)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const APlaceBase* Place = Hub ? Hub->Place.Get() : nullptr;
	if (!Place || Props.Num() >= GroundPropsLocal::MostProps)
	{
		return false;
	}
	for (const UBoxComponent* Old : Props)
	{
		if (Old && FVector::Dist2D(Old->GetComponentLocation(), Where) < GroundPropsLocal::Apart)
		{
			return false;
		}
	}
	const FRotator Turn(0.0, Yaw, 0.0);
	double Lowest = UE_DOUBLE_BIG_NUMBER, Highest = -UE_DOUBLE_BIG_NUMBER;
	for (const FVector& Corner : {FVector(120, 170, 0), FVector(-120, 170, 0), FVector(120, -170, 0), FVector(-120, -170, 0), FVector::ZeroVector})
	{
		const FVector Spot = Where + Turn.RotateVector(Corner);
		if (!Place->IsOpen(Spot))
		{
			return false;
		}
		const double Z = Place->GroundZ(Spot.X, Spot.Y);
		Lowest = FMath::Min(Lowest, Z);
		Highest = FMath::Max(Highest, Z);
	}
	// Not on a steep slope
	if (Highest - Lowest > 60.0)
	{
		return false;
	}
	FVector Half;
	UStaticMesh* Mesh = GroundModels::Prop(Kind, Half);
	UBoxComponent* Box = NewObject<UBoxComponent>(this);
	Box->SetBoxExtent(Half, false);
	Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Box->SetGenerateOverlapEvents(false);
	Box->SetCanEverAffectNavigation(false);
	Box->SetupAttachment(GetRootComponent());
	Box->SetWorldLocationAndRotation(FVector(Where.X, Where.Y, (Lowest + Highest) * 0.5 + Half.Z), Turn);
	Box->RegisterComponent();
	UStaticMeshComponent* Model = NewObject<UStaticMeshComponent>(this);
	Model->SetStaticMesh(Mesh);
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Model->SetCanEverAffectNavigation(false);
	Model->SetupAttachment(Box);
	Model->SetRelativeLocation(FVector(0.0, 0.0, -Half.Z));
	Model->RegisterComponent();
	Props.Add(Box);
	return true;
}

void AGroundProps::HandleBlast(const FBlast& Blast)
{
	if (Blast.Weapon != EGunWeapon::Gun40 && Blast.Weapon != EGunWeapon::Gun105)
	{
		return;
	}
	for (int32 Index = Props.Num() - 1; Index >= 0; --Index)
	{
		UBoxComponent* Box = Props[Index];
		if (Box && Blast.DamageAt(Box->GetComponentLocation()) > 60.f)
		{
			TArray<USceneComponent*> Models;
			Box->GetChildrenComponents(true, Models);
			for (USceneComponent* Model : Models)
			{
				Model->DestroyComponent();
			}
			Box->DestroyComponent();
			Props.RemoveAtSwap(Index);
		}
	}
}
