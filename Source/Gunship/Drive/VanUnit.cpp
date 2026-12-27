#include "Drive/VanUnit.h"

#include "Audio/GameAudio.h"
#include "Components/BoxComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Gunship.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"
#include "Units/UnitForce.h"
#include "Units/UnitModels.h"

namespace VanLocal
{
	static const FVector Half(255, 95, 115);
	static constexpr float WheelBase = 310.f;
	/** The same steps at every frame rate, or the van would drive differently on every PC. */
	static constexpr float Step = 1.f / 120.f;

	static UStaticMesh* Shell(bool bWreck)
	{
		return LowPoly::GetMesh(bWreck ? TEXT("VanWreck") : TEXT("VanShell"), [bWreck](FLowPoly& M)
		{
			const auto Pick = [bWreck](const FLinearColor& Fresh) { return bWreck ? FLinearColor(.025f, .022f, .02f) : Fresh; };
			const FLinearColor Paint = Pick({.46f, .43f, .34f}), Stripe = Pick({.55f, .16f, .05f}), Glass = Pick({.03f, .05f, .07f}), Dark = Pick({.03f, .03f, .03f});
			M.AddBox({-60, 0, 135}, {390, 186, 170}, Paint);
			M.AddBox({195, 0, 92}, {120, 184, 84}, Paint);
			M.AddBox({150, 0, 172}, {70, 178, 92}, Glass, FRotator(28, 0, 0));
			M.AddBox({78, 0, 170}, {90, 188, 56}, Glass);
			M.AddBox({-60, 0, 118}, {392, 189, 16}, Stripe);
			M.AddBox({0, 0, 52}, {500, 170, 24}, Dark);
			M.AddBox({254, 0, 62}, {16, 188, 26}, Dark);
			for (const double Side : {-1.0, 1.0})
			{
				M.AddBox({256, Side * 68, 102}, {4, 30, 18}, Pick({1.f, .85f, .5f, .6f}));
				M.AddBox({-256, Side * 78, 112}, {4, 14, 34}, Pick({.7f, .03f, .02f, .7f}));
			}
			// What makes it a radio van
			M.AddBox({-40, 0, 226}, {210, 110, 10}, Dark);
			M.AddBar({-130, 50, 226}, {-130, 50, 400}, 3, 1.5, Dark);
			M.AddBar({-60, -30, 230}, {-60, -30, 262}, 5, 5, Dark);
			M.AddBar({-66, -30, 270}, {-50, -30, 276}, 34, 10, Paint, 10);
		});
	}
}

void AVanUnit::Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber)
{
	Super::Setup(InForce, InKind, InTeam, InNumber);
	Health = MaxHealth = 150.f;
	SetBox(VanLocal::Half);
	Tilt = FRotator(0.0, Yaw, 0.0).Quaternion();
	BodyPart = AddPart(Base, VanLocal::Shell(false), FVector::ZeroVector, 0.35f, true);
	EnginePart = AddPart(Base, LowPoly::GetMesh(TEXT("VanEngine"), [](FLowPoly& M) { M.AddBox({200, 0, 137}, {90, 130, 6}, {.35f, .33f, .27f}); }), FVector::ZeroVector, 0.95f, false);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Axles[Index] = AddPart(Base, UnitModels::Axle(), FVector(Index ? -155.0 : 165.0, 0, 44), 0.5f, false);
		USpotLightComponent* Lamp = NewObject<USpotLightComponent>(this);
		Lamp->SetupAttachment(Base);
		Lamp->SetRelativeLocationAndRotation(FVector(262, Index ? 68 : -68, 104), FRotator(-4, Index ? 3 : -3, 0));
		Lamp->SetInnerConeAngle(14.f);
		Lamp->SetOuterConeAngle(34.f);
		Lamp->SetAttenuationRadius(9000.f);
		Lamp->SetIntensityUnits(ELightUnits::Candelas);
		Lamp->SetIntensity(2600.f);
		Lamp->SetLightColor(FLinearColor(1.f, .88f, .68f));
		// One shadow is enough
		Lamp->SetCastShadows(Index == 0);
		Lamp->SetVisibility(false);
		Lamp->RegisterComponent();
		Lamps[Index] = Lamp;
	}
}

void AVanUnit::Face(float NewYaw)
{
	Yaw = NewYaw;
	Tilt = FRotator(0.0, Yaw, 0.0).Quaternion();
	Settle(GetActorLocation(), 1.f);
}

void AVanUnit::ShowShell(bool bShow)
{
	BodyPart->SetVisibility(bShow);
	EnginePart->SetVisibility(bShow);
	for (UStaticMeshComponent* Axle : Axles)
	{
		Axle->SetVisibility(bShow);
	}
}

void AVanUnit::SetLamps(bool bOn)
{
	for (USpotLightComponent* Lamp : Lamps)
	{
		Lamp->SetVisibility(bOn && IsAlive());
	}
}

void AVanUnit::Drive(const FVanInput& Input, float Dt)
{
	if (!IsAlive())
	{
		return;
	}
	Knock = FMath::Max(0.f, Knock - Dt * 2.5f);
	Left = FMath::Min(Left + Dt, 0.25f);
	while (Left >= VanLocal::Step && IsAlive())
	{
		Left -= VanLocal::Step;
		Step1(Input, VanLocal::Step);
	}
	HitPeople();
	if (!IsAlive())
	{
		return;
	}
	const FVector2D F = Forward();
	const float Rolling = GetSpeed(), Sliding = FMath::Abs(GetSlip());
	Speed = FMath::Abs(Rolling);
	WheelTurn = FMath::Fmod(WheelTurn - Rolling * Dt / 44.f * 57.3f, 360.f);
	Axles[0]->SetRelativeRotation(FRotator(WheelTurn, Wheel, 0));
	Axles[1]->SetRelativeRotation(FRotator(WheelTurn, 0, 0));
	PuffIn -= Dt;
	if (PuffIn <= 0.f && (Sliding > 260.f || (bOffRoad && Speed > 450.f) || GetHealth() < .35f))
	{
		PuffIn = .12f;
		// Smoking tyres, dust, or an engine that has had enough
		const FVector At = GetActorLocation() + FVector(F, 0) * (GetHealth() < .35f ? 210.0 : -200.0) + FVector(0, 0, GetHealth() < .35f ? 150 : 25);
		GetForce().PuffSmoke(At, FVector(0, 0, 110), Roll(.8f, 1.7f), 1.1f);
	}
}

void AVanUnit::Step1(const FVanInput& Input, float Dt)
{
	const FVector2D F = Forward(), R(-F.Y, F.X);
	double Along = FVector2D::DotProduct(Motion, F), Across = FVector2D::DotProduct(Motion, R);
	const double Fast = FMath::Abs(Along);
	const float Gas = Fuel > 0.f ? Input.Gas : 0.f;
	const double Top = bOffRoad ? 1500.0 : 2700.0;

	// Brakes work without fuel too
	const bool bBrakes = (Input.Gas < 0.f && Along > 40.0) || (Input.Gas > 0.f && Along < -40.0);
	if (bBrakes)
	{
		Along = FMath::FInterpConstantTo(Along, 0.0, static_cast<double>(Dt), 1150.0 * FMath::Abs(Input.Gas));
	}
	else if (Gas > 0.f && Along < Top)
	{
		// Pulls hard at first, then runs out of breath
		Along += Gas * 760.0 * (1.0 - FMath::Square(FMath::Max(Along, 0.0) / Top)) * Dt;
	}
	else if (Gas < 0.f && Along > -850.0)
	{
		Along += Gas * 520.0 * Dt;
	}
	// Rolls out by itself; grass and sand slow it down
	Along = FMath::FInterpConstantTo(Along, 0.0, static_cast<double>(Dt), (Input.Gas == 0.f ? 130.0 : 0.0) + (bOffRoad ? 170.0 : 0.0) + (Along > Top ? 500.0 : 0.0));
	if (Input.bHandbrake)
	{
		Along = FMath::FInterpConstantTo(Along, 0.0, static_cast<double>(Dt), 480.0);
	}

	// Full lock for parking, little at speed, quick to come back
	const float Lock = FMath::Lerp(36.f, 7.5f, FMath::Clamp(static_cast<float>(Fast) / 2400.f, 0.f, 1.f));
	const float Want = Input.Steer * Lock;
	Wheel = FMath::FInterpConstantTo(Wheel, Want, Dt, FMath::Abs(Want) < FMath::Abs(Wheel) || Want * Wheel < 0.f ? 150.f : 85.f);
	const double Grip = (bOffRoad ? 560.0 : 980.0) * (Input.bHandbrake ? 0.45 : 1.0);
	double Turn = Along / VanLocal::WheelBase * FMath::Tan(FMath::DegreesToRadians(Wheel));
	// The front pushes wide when it is asked for too much. The handbrake lets the tail come round
	const double Most = (Input.bHandbrake ? 1500.0 : Grip * 1.15) / FMath::Max(Fast, 150.0);
	Turn = FMath::Clamp(Turn, -Most, Most);
	Yaw = FRotator::NormalizeAxis(Yaw + static_cast<float>(FMath::RadiansToDegrees(Turn) * Dt));
	// The motion keeps its direction while the body turns: that is the slide
	const FVector2D Old = F * Along + R * Across;
	const FVector2D F2 = Forward(), R2(-F2.Y, F2.X);
	Along = FVector2D::DotProduct(Old, F2);
	Across = FMath::FInterpConstantTo(FVector2D::DotProduct(Old, R2), 0.0, static_cast<double>(Dt), Grip);
	Motion = F2 * Along + R2 * Across;

	Fuel = FMath::Max(0.f, Fuel - static_cast<float>(Fast * Dt / Range));
	const FVector From = GetActorLocation();
	FVector At = From + FVector(Motion * Dt, 0);
	double Surface = 0.0;
	const APlaceBase* Place = GetForce().FindPlace();
	if (Place && Place->WaterSurface(At + FVector(Motion.GetSafeNormal(), 0) * 200.0, Surface))
	{
		Bang(static_cast<float>(Motion.Size()) * .5f, TEXT("water"));
		Motion = FVector2D::ZeroVector;
		At = From;
	}
	Collide(From, At);
	Settle(At, Dt);
}

void AVanUnit::Collide(const FVector& Old, FVector& At)
{
	// Above the kerbs and small bumps
	const FVector Lift(0, 0, 118);
	const FCollisionShape Shape = FCollisionShape::MakeBox(FVector(238, 88, 46));
	FCollisionQueryParams Query(TEXT("Van"), false, this);
	for (int32 Try = 0; Try < 4; ++Try)
	{
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, Old + Lift, At + Lift, Tilt, ECC_Visibility, Shape, Query))
		{
			return;
		}
		if (const AUnitBase* Unit = Cast<AUnitBase>(Hit.GetActor()))
		{
			// People and cars have their turn in HitPeople
			Query.AddIgnoredActor(Unit);
			continue;
		}
		FVector2D Normal(Hit.bStartPenetrating ? Hit.Normal : Hit.ImpactNormal);
		// A slope that it can climb
		if (!Hit.bStartPenetrating && Hit.ImpactNormal.Z > .6)
		{
			return;
		}
		if (!Normal.Normalize())
		{
			Normal = -Forward();
		}
		const double Into = -FVector2D::DotProduct(Motion, Normal);
		if (Into > 0.0)
		{
			// Off the wall a little, and along it
			Motion += Normal * Into * 1.18;
			Motion *= FMath::Lerp(1.0, .7, FMath::Clamp(Into / 1200.0, 0.0, 1.0));
			Bang(static_cast<float>(Into), TEXT("a wall"));
		}
		At = Hit.bStartPenetrating ? Old + FVector(Normal, 0) * (Hit.PenetrationDepth + 2.0) : Old + (At - Old) * Hit.Time + FVector(Normal, 0) * 2.0;
		if (Hit.bStartPenetrating)
		{
			return;
		}
	}
}

void AVanUnit::Bang(float Into, const TCHAR* What)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Into < 250.f || Now - BangAt < .3)
	{
		return;
	}
	BangAt = Now;
	Knock = FMath::Clamp(Into / 900.f, .25f, 1.6f);
	GameAudio::Play2D(this, TEXT("plane_hit"), FMath::Clamp(Into / 2200.f, .1f, .6f));
	if (Into > 650.f)
	{
		FBlast Cause;
		Cause.Location = GetActorLocation();
		Cause.Team = ETeam::Hostile;
		Cause.Weapon = EGunWeapon::Ground;
		UE_LOG(LogGunship, Log, TEXT("Van: into %s with %.0f km/h"), What, Into * .036f);
		Hurt((Into - 650.f) * .045f, Cause);
	}
}

void AVanUnit::HitPeople()
{
	if (Motion.SizeSquared() < FMath::Square(180.0))
	{
		return;
	}
	TArray<AUnitBase*> Units;
	GetForce().GetUnits(ETeam::Hostile, Units);
	const FVector Here = GetActorLocation();
	for (AUnitBase* Unit : Units)
	{
		AGroundUnit* Other = Cast<AGroundUnit>(Unit);
		if (!Other || !Other->IsAlive() || Other->IsHidden() || FVector::DistSquared(Other->GetActorLocation(), Here) > FMath::Square(800.0))
		{
			continue;
		}
		const bool bCar = Other->Kind == EUnitKind::Technical || Other->Kind == EUnitKind::Truck || Other->Kind == EUnitKind::Armor;
		const double Room = bCar ? 150.0 : 35.0;
		const FVector Local = Tilt.UnrotateVector(Other->GetActorLocation() - Here);
		if (FMath::Abs(Local.X) > VanLocal::Half.X + Room || FMath::Abs(Local.Y) > VanLocal::Half.Y + Room)
		{
			continue;
		}
		const double Into = FVector2D::DotProduct(Motion, FVector2D(Other->GetActorLocation() - Here).GetSafeNormal());
		FBlast Cause;
		Cause.Location = Here;
		Cause.Team = ETeam::Friendly;
		Cause.Weapon = EGunWeapon::Ground;
		Cause.bByPlayer = true;
		if (bCar)
		{
			if (Into > 0.0)
			{
				Motion -= FVector2D(Other->GetActorLocation() - Here).GetSafeNormal() * Into * 1.2;
				if (Into > 500.0)
				{
					Other->Hurt(static_cast<float>(Into) * .06f, Cause);
				}
				Bang(static_cast<float>(Into), TEXT("another car"));
			}
		}
		else if (Motion.SizeSquared() > FMath::Square(420.0))
		{
			++RunOver;
			Knock = FMath::Max(Knock, .35f);
			Motion *= .95;
			Other->Hurt(1000.f, Cause);
		}
	}
}

void AVanUnit::Settle(FVector Here, float Dt)
{
	const FVector Ahead = FRotator(0.0, Yaw, 0.0).Vector(), Right(-Ahead.Y, Ahead.X, 0.0);
	const auto Foot = [&](const FVector& Offset)
	{
		FVector Corner = Here + Offset;
		Corner.Z = GetForce().Ground(Corner);
		return Corner;
	};
	const FVector Front = Foot(Ahead * 160.0), Rear = Foot(Ahead * -160.0), Port = Foot(Right * -78.0), Outer = Foot(Right * 78.0);
	const FQuat Want = FRotationMatrix::MakeFromXZ(Front - Rear, FVector::CrossProduct(Front - Rear, Outer - Port)).ToQuat();
	Tilt = FQuat::Slerp(Tilt, Want, 1.f - FMath::Exp(-14.f * Dt)).GetNormalized();
	// The nose must not lag behind the steering
	FRotator Turn = Tilt.Rotator();
	Turn.Yaw = Yaw;
	Tilt = Turn.Quaternion();
	Here.Z = FMath::Lerp(Here.Z, (Front.Z + Rear.Z + Port.Z + Outer.Z) * .25, 1.0 - FMath::Exp(-16.0 * Dt));
	SetActorLocationAndRotation(Here, Tilt);
}

void AVanUnit::Live(float Dt)
{
}

void AVanUnit::Die(const FBlast& Cause)
{
	ShowShell(true);
	SetLamps(false);
	BodyPart->SetStaticMesh(VanLocal::Shell(true));
	Heat::Set(BodyPart, .95f);
	// Time to run from it
	FBlast Second;
	Second.Location = GetActorLocation() + FVector(0, 0, 90);
	Second.Radius = 550.f;
	Second.Damage = 55.f;
	Second.Weapon = EGunWeapon::Ground;
	Second.Team = ETeam::Hostile;
	GetForce().QueueBlast(Second, 7.f);
}

void AVanUnit::Dead(float Dt)
{
	PuffIn -= Dt;
	if (PuffIn <= 0.f && GetDeadTime() < 40.f)
	{
		PuffIn = .22f;
		const FVector At = GetActorLocation() + FVector(Forward() * 150.0, 140);
		GetForce().PuffFire(At, FVector(0, 0, 120), Roll(.8f, 1.6f), .7f);
		GetForce().PuffSmoke(At + FVector(0, 0, 60), FVector(40, 0, 210), Roll(1.6f, 3.f), 3.f);
	}
}
