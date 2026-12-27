#include "Drive/VanProps.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"
#include "Units/UnitForce.h"

AVanProp::AVanProp()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Shape = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shape"));
	Shape->SetupAttachment(RootComponent);
	Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Solid = CreateDefaultSubobject<UBoxComponent>(TEXT("Solid"));
	Solid->SetupAttachment(RootComponent);
	// People on foot and vans both stop at it
	Solid->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Solid->SetCollisionObjectType(ECC_WorldStatic);
	Solid->SetCollisionResponseToAllChannels(ECR_Block);
	Solid->SetCanEverAffectNavigation(false);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetCastShadows(false);
	Light->SetIntensityUnits(ELightUnits::Candelas);
}

void AVanProp::MakeBlock(double Width)
{
	bFire = true;
	const double Half = FMath::Max(Width * .5 + 260.0, 620.0);
	const FName Name(*FString::Printf(TEXT("VanBlock%d"), FMath::RoundToInt32(Half / 50.0)));
	Shape->SetStaticMesh(LowPoly::GetMesh(Name, [Half](FLowPoly& M)
	{
		const FLinearColor Burnt(.05f, .035f, .028f), Black(.015f, .014f, .013f), Rust(.20f, .08f, .03f), Ember(1.f, .32f, .05f, .15f);
		// Lies across the street, on its wheels
		M.AddBox({0, 0, 165}, {240, 1080, 210}, Burnt, FRotator(0, 7, 3));
		M.AddBox({0, 0, 205}, {250, 980, 74}, Black, FRotator(0, 7, 3));
		M.AddBox({0, 0, 274}, {200, 1000, 12}, Rust, FRotator(0, 7, 3));
		for (int32 Side = -4; Side <= 4; ++Side)
		{
			M.AddBox({Side * -14.0, Side * 105.0, 205}, {252, 10, 78}, Burnt, FRotator(0, 7, 3));
		}
		M.AddBox({10, 120, 190}, {180, 300, 60}, Ember, FRotator(0, 7, 0));
		for (const double Y : {-350.0, 350.0})
		{
			M.AddBar({-125, Y, 44}, {125, Y, 44}, 46, 46, Black, 8);
		}
		// What the bus does not reach is closed with junk
		for (double Y = 600.0; Y < Half; Y += 130.0)
		{
			for (const double Side : {-1.0, 1.0})
			{
				M.AddBox({FMath::Sin(Y) * 40.0, Side * Y, 55}, {90, 120, 110}, Rust, FRotator(0, Y, 0));
			}
		}
	}));
	Heat::Set(Shape, .9f);
	Solid->SetBoxExtent(FVector(140, Half, 150));
	Solid->SetRelativeLocation(FVector(0, 0, 150));
	Light->SetRelativeLocation(FVector(-220, 60, 330));
	Light->SetLightColor(FLinearColor(1.f, .42f, .12f));
	Light->SetIntensity(700.f);
	Light->SetAttenuationRadius(3500.f);
}

void AVanProp::MakeCar()
{
	Shape->SetStaticMesh(LowPoly::GetMesh(TEXT("VanGetaway"), [](FLowPoly& M)
	{
		const FLinearColor Paint(.05f, .16f, .20f), Glass(.03f, .05f, .07f), Dark(.03f, .03f, .03f), Lamp(1.f, .9f, .6f, .5f);
		M.AddBox({0, 0, 66}, {430, 176, 56}, Paint);
		M.AddBox({-20, 0, 118}, {220, 156, 54}, Glass);
		M.AddBox({-20, 0, 147}, {190, 150, 8}, Paint);
		for (const double Side : {-1.0, 1.0})
		{
			M.AddBox({216, Side * 62, 72}, {4, 30, 16}, Lamp);
			for (const double X : {-135.0, 135.0})
			{
				M.AddBar({X, Side * 66, 36}, {X, Side * 92, 36}, 36, 36, Dark, 8);
			}
		}
	}));
	Heat::Set(Shape, .6f);
	Solid->SetBoxExtent(FVector(215, 88, 75));
	Solid->SetRelativeLocation(FVector(0, 0, 75));
	Light->SetRelativeLocation(FVector(0, 0, 230));
	Light->SetLightColor(FLinearColor(.35f, 1.f, .7f));
	Light->SetIntensity(260.f);
	Light->SetAttenuationRadius(2600.f);
}

void AVanProp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Time = GetWorld()->GetTimeSeconds();
	if (!bFire)
	{
		// Blinks, to be told from the parked ones
		Light->SetVisibility(FMath::Fmod(Time, 1.4) < .7);
		return;
	}
	Light->SetIntensity(700.f + 260.f * FMath::PerlinNoise1D(static_cast<float>(FMath::Fmod(Time * 5.0, 1000.0))));
	PuffIn -= DeltaSeconds;
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	AUnitForce* Force = Hub ? Cast<AUnitForce>(Hub->Force.Get()) : nullptr;
	if (PuffIn <= 0.f && Force)
	{
		PuffIn = .28f;
		const FVector At = GetActorTransform().TransformPosition(FVector(Force->Roll(-60.f, 60.f), Force->Roll(-380.f, 380.f), 270));
		Force->PuffFire(At, FVector(0, 0, 150), Force->Roll(1.2f, 2.4f), .8f);
		Force->PuffSmoke(At + FVector(0, 0, 80), FVector(60, 0, 330), Force->Roll(2.5f, 4.5f), 5.f);
	}
}
