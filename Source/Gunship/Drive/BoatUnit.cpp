#include "Drive/BoatUnit.h"

#include "Audio/GameAudio.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Drive/BoatChart.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Gunship.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"
#include "Units/UnitForce.h"

namespace BoatUnitLocal
{
	/** cm/s: 58 km/h, and 85 for a while. */
	static constexpr double Top = 1600.0, BoostTop = 2350.0, Reverse = 450.0;
	static constexpr double Range = 40000.0;

	static float DamageTo(EUnitKind Kind)
	{
		switch (Kind)
		{
		case EUnitKind::Armor: return 0.f;
		case EUnitKind::Dinghy: return 9.f;
		case EUnitKind::Technical:
		case EUnitKind::Truck:
		case EUnitKind::Helicopter: return 6.f;
		default: return 18.f;
		}
	}
}

void ABoatUnit::Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber)
{
	Super::Setup(InForce, InKind, InTeam, InNumber);
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	Health = MaxHealth = 170.f;
	Lamp = NewObject<USpotLightComponent>(this);
	Lamp->SetupAttachment(Base);
	Lamp->SetRelativeLocationAndRotation(FVector(235, 0, 75), FRotator(-4, 0, 0));
	Lamp->SetIntensityUnits(ELightUnits::Candelas);
	Lamp->SetIntensity(9000.f);
	Lamp->SetLightColor(FLinearColor(1.f, .93f, .78f));
	Lamp->SetAttenuationRadius(9000.f);
	Lamp->SetInnerConeAngle(12.f);
	Lamp->SetOuterConeAngle(32.f);
	Lamp->SetCastShadows(false);
	Lamp->RegisterComponent();
	SetLamp(Hub && Hub->bNight);
}

void ABoatUnit::SetLamp(bool bOn)
{
	Lamp->SetVisibility(bOn);
}

void ABoatUnit::Face(float NewYaw)
{
	Yaw = NewYaw;
	SetActorRotation(FRotator(0, Yaw, 0));
}

void ABoatUnit::Drive(const FBoatInput& Input, float Dt)
{
	using namespace BoatUnitLocal;
	const APlaceBase* Place = GetForce().FindPlace();
	if (!Place || !IsAlive())
	{
		return;
	}
	Knock = FMath::FInterpTo(Knock, 0.f, Dt, 5.f);
	// Empty, it has to come back some way before it helps again
	bBoosting = Input.bBoost && Input.Gas > .1f && Boost > (bBoosting ? 0.f : .15f);
	Boost = FMath::Clamp(Boost + (bBoosting ? -Dt / 4.5f : Dt / 11.f), 0.f, 1.f);
	FVector P = GetActorLocation();
	for (double Left = Dt; Left > 1.e-7;)
	{
		const double H = FMath::Min(Left, 1. / 60.);
		Left -= H;
		const auto Nose = [this] { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))); };
		const double Pace = FVector2D::DotProduct(Motion, Nose());
		// The motor pushes the stern round: hardly anything without way on, less at full speed
		const double Grip = FMath::Clamp(FMath::Abs(Pace) / 350.0 + FMath::Abs(Input.Gas) * .3, 0.0, 1.0) * (1.0 - .3 * FMath::Clamp(Pace / BoostTop, 0.0, 1.0));
		const double Turn = Input.Steer * 80.0 * Grip * (Pace < -20.0 ? -1.0 : 1.0);
		TurnRate += (Turn - TurnRate) * (1.0 - FMath::Exp(-4.0 * H));
		Yaw = static_cast<float>(FRotator::NormalizeAxis(Yaw + TurnRate * H));

		const FVector2D Ahead = Nose(), Beam(-Ahead.Y, Ahead.X);
		double Along = FVector2D::DotProduct(Motion, Ahead), Across = FVector2D::DotProduct(Motion, Beam);
		const double Want = Input.Gas > 0.f ? Input.Gas * (bBoosting ? BoostTop : Top) : Input.Gas * Reverse;
		const double Rate = Input.Gas > 0.f ? (bBoosting ? 1.1 : .8) : Input.Gas < 0.f && Along > 0.0 ? 1.7 : .45;
		Along += (Want - Along) * (1.0 - FMath::Exp(-Rate * H));
		// It slides through a bend and then bites
		Across *= FMath::Exp(-1.7 * H);
		Motion = Ahead * Along + Beam * Across;

		double Level = P.Z;
		const FVector Next = P + FVector(Motion, 0) * H;
		if (FBoatChart::CanGo(*Place, Next, Level))
		{
			P = FVector(Next.X, Next.Y, P.Z);
		}
		else
		{
			// Along the bank, if it leads anywhere
			const double Hit = Motion.Size();
			bool bSlid = false;
			for (const double Off : {7., -7., 20., -20., 40., -40., 60., -60., 80., -80.})
			{
				const FVector2D Way = Motion.GetSafeNormal().GetRotated(Off) * (Hit * FMath::Cos(FMath::DegreesToRadians(Off)));
				const FVector Side = P + FVector(Way, 0) * H;
				if (Hit > 1.0 && FBoatChart::CanGo(*Place, Side, Level))
				{
					Bang(static_cast<float>(Hit * FMath::Sin(FMath::DegreesToRadians(FMath::Abs(Off)))));
					Motion = Way * FMath::Exp(-.5 * H);
					P = FVector(Side.X, Side.Y, P.Z);
					// The bank pushes the bow round, or it would grind along until somebody steers
					Yaw = static_cast<float>(FRotator::NormalizeAxis(Yaw + (Pace < 0.0 ? 0.0 : FMath::Sign(Off) * 45.0 * H)));
					bSlid = true;
					break;
				}
			}
			if (!bSlid)
			{
				Bang(static_cast<float>(Hit));
				Motion *= -.3;
				if (!FBoatChart::CanGo(*Place, P, Level))
				{
					Level = P.Z;
				}
			}
		}
		Speed = static_cast<float>(FVector2D::DotProduct(Motion, Ahead));
		// Bridges are flat on the water here: it hops over them
		double Open;
		const bool bBridge = !Place->WaterSurface(P, Open);
		Bob(*Place, P, Level, bBridge ? 45.0 : 0.0, H);
	}
	SetActorLocationAndRotation(P, FRotator(Trim, Yaw, Heel));
	Ram();
	Pose(Dt);
}

void ABoatUnit::Bang(float Into)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Into < 250.f || Now - BangAt < .5)
	{
		return;
	}
	BangAt = Now;
	Knock = FMath::Min(1.f, Into / 1500.f);
	GameAudio::Play2D(this, TEXT("plane_hit"), .08f + Knock * .3f);
	if (Into > 700.f)
	{
		FBlast Cause;
		Cause.Location = GetActorLocation();
		Cause.Radius = 1.f;
		Cause.Team = ETeam::Hostile;
		// Scratches, never the end of it
		Hurt(FMath::Min((Into - 700.f) * .02f, FMath::Max(Health - 1.f, 0.f)), Cause);
	}
}

void ABoatUnit::Ram()
{
	TArray<AUnitBase*> Others;
	GetForce().GetUnits(ETeam::Hostile, Others);
	for (AUnitBase* Unit : Others)
	{
		AGroundUnit* Other = Unit->Kind == EUnitKind::Dinghy ? Cast<AGroundUnit>(Unit) : nullptr;
		if (!Other)
		{
			continue;
		}
		const FVector2D Way(Other->GetActorLocation() - GetActorLocation());
		const double Into = FVector2D::DotProduct(Motion, Way.GetSafeNormal());
		if (Way.Size() > 360.0 || Into < 120.0)
		{
			continue;
		}
		FBlast Cause;
		Cause.Location = Other->GetActorLocation();
		Cause.Radius = 1.f;
		Cause.Team = ETeam::Friendly;
		Cause.bByPlayer = true;
		Other->Hurt(static_cast<float>(Into) * .06f, Cause);
		Motion -= Way.GetSafeNormal() * (Into * 1.35);
		Bang(static_cast<float>(Into));
	}
}

bool ABoatUnit::Shoot(const FVector& Eye, const FVector& Way, bool bHelp)
{
	using namespace BoatUnitLocal;
	UGunshipHub* Hub = UGunshipHub::Get(this);
	const APlaceBase* Place = GetForce().FindPlace();
	if (!Hub || !Place || !IsAlive())
	{
		return false;
	}
	FVector Aimed = Way;
	if (bHelp)
	{
		// A thumb is no mouse: what is almost in the cross is meant
		TArray<AUnitBase*> Others;
		GetForce().GetUnits(ETeam::Hostile, Others);
		double Best = FMath::Cos(FMath::DegreesToRadians(3.5));
		for (const AUnitBase* Unit : Others)
		{
			const AGroundUnit* Other = Cast<AGroundUnit>(Unit);
			const FVector To = Other ? Other->GetChest() - Eye : FVector::ZeroVector;
			const double Near = FVector::DotProduct(To.GetSafeNormal(), Way);
			if (Other && Near > Best && To.Size() < Range && GetForce().CanSee(Eye, Other->GetChest(), this))
			{
				Best = Near;
				Aimed = To.GetSafeNormal();
			}
		}
	}
	++Rounds;
	Aimed = FMath::VRandCone(Aimed, FMath::DegreesToRadians(.35f));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BoatGun), false, this);
	FHitResult Hit;
	FVector Stop = Eye + Aimed * Range;
	AUnitBase* Struck = nullptr;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Stop, ECC_Visibility, Params))
	{
		Stop = Hit.ImpactPoint;
		Struck = Cast<AUnitBase>(Hit.GetActor());
	}
	// The water itself stops nothing in the traces
	const double Level = GetActorLocation().Z;
	if (!Struck && Aimed.Z < -.001)
	{
		const FVector Splash = Eye + Aimed * ((Level - Eye.Z) / Aimed.Z);
		double Z;
		if (FVector::DistSquared(Eye, Splash) < FVector::DistSquared(Eye, Stop) && Place->WaterUnder(Splash, Z) && FMath::Abs(Z - Level) < 100.0)
		{
			Stop = Splash;
			GetForce().PuffSmoke(Splash, FVector(0, 0, 160), .5f, .45f);
		}
	}
	const FVector Local = GetActorTransform().InverseTransformPosition(Stop);
	const FTransform Gun = Gunners[Local.Y < 0.0 ? 0 : 1]->GetComponentTransform();
	const FVector Muzzle = Gun.TransformPosition(FVector(95, 10, 54));
	// The flash is made to be seen from the plane: a little ahead, or it fills the picture
	const FVector Line = Stop - Muzzle;
	Hub->OnGroundShot.Broadcast(Muzzle + Line.GetSafeNormal() * FMath::Min(900.0, Line.Size() * .5), Stop, ETeam::Friendly);
	GetForce().PuffFire(Muzzle + Line.GetSafeNormal() * 25.0, FVector(Motion, 0), .22f, .05f);
	if (!Struck || Struck->Team != ETeam::Hostile || !Struck->IsAlive())
	{
		return false;
	}
	++Hits;
	const float Damage = DamageTo(Struck->Kind);
	if (Damage > 0.f)
	{
		Struck->TakeDamage(Damage, FPointDamageEvent(Damage, Hit, Aimed, UDamageType::StaticClass()), GetWorld()->GetFirstPlayerController(), this);
	}
	return true;
}

// ---- What floats about

ABoatProp::ABoatProp()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Shape = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shape"));
	Shape->SetupAttachment(RootComponent);
	Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetCastShadows(false);
	Light->SetIntensityUnits(ELightUnits::Candelas);
}

void ABoatProp::Make(bool bBuoy)
{
	bLanding = bBuoy;
	Level = GetActorLocation().Z;
	Shape->SetStaticMesh(LowPoly::GetMesh(bBuoy ? TEXT("BoatBuoy") : TEXT("BoatCrate"), [bBuoy](FLowPoly& M)
	{
		const FLinearColor Orange(.75f, .20f, .02f), White(.75f, .75f, .72f), Wood(.36f, .22f, .10f), Dark(.12f, .07f, .035f), Blue(.03f, .16f, .5f);
		if (bBuoy)
		{
			M.AddBar({0, 0, -30}, {0, 0, 50}, 95, 95, Orange, 12);
			M.AddBar({0, 0, 50}, {0, 0, 210}, 60, 22, White, 8);
			M.AddBar({0, 0, 210}, {0, 0, 330}, 5, 5, Dark, 6);
			M.AddBox({0, 45, 300}, {4, 86, 54}, Blue);
			return;
		}
		// Bundled on two floats
		M.AddBox({0, 0, 52}, {130, 130, 96}, Wood);
		for (const double Side : {-1.0, 1.0})
		{
			M.AddBox({Side * 50, 0, 52}, {12, 134, 100}, Dark);
			M.AddBox({0, Side * 50, 52}, {134, 12, 100}, Dark);
			M.AddBar({-95, Side * 78, 4}, {95, Side * 78, 4}, 26, 26, Orange, 10);
		}
		M.AddBar({0, 0, 100}, {0, 0, 190}, 4, 4, Dark, 6);
		M.AddBox({24, 0, 172}, {48, 3, 34}, Orange);
	}));
	Heat::Set(Shape, .7f);
	Light->SetRelativeLocation(FVector(0, 0, 340));
	Light->SetLightColor(bBuoy ? FLinearColor(.35f, 1.f, .6f) : FLinearColor(1.f, .5f, .15f));
	Light->SetIntensity(300.f);
	Light->SetAttenuationRadius(2600.f);
}

void ABoatProp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Time = GetWorld()->GetTimeSeconds() + GetUniqueID() % 7;
	const FVector P = GetActorLocation();
	SetActorLocationAndRotation(FVector(P.X, P.Y, Level + 5.0 * FMath::Sin(Time * 2.1)), FRotator(4.0 * FMath::Sin(Time * 1.7), GetActorRotation().Yaw, 5.0 * FMath::Sin(Time * 1.3)));
	Light->SetVisibility(FMath::Fmod(Time, 1.4) < .8);
	PuffIn -= DeltaSeconds;
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	AUnitForce* Force = Hub ? Cast<AUnitForce>(Hub->Force.Get()) : nullptr;
	if (!bLanding && PuffIn <= 0.f && Force)
	{
		// The signal smoke of whoever dropped it
		PuffIn = .45f;
		Force->PuffSmoke(P + FVector(0, 0, 200), FVector(45, 0, 260), Force->Roll(1.4f, 2.4f), 4.f);
	}
}
