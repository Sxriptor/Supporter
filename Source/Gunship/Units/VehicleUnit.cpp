#include "Units/VehicleUnit.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"
#include "Units/UnitForce.h"
#include "Units/UnitModels.h"

namespace VehicleNumbers
{
	static constexpr float Range = 12000.f;
	static constexpr float WreckSeconds = 90.f;
	static constexpr float BurnSeconds = 20.f;
}

void AVehicleUnit::Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber)
{
	Super::Setup(InForce, InKind, InTeam, InNumber);
	Home = GetActorLocation();
	Tilt = FRotator(0.0, Yaw, 0.0).Quaternion();
	double Axle = 165.0;
	FVector Turret(-140, 0, 92);
	if (Kind == EUnitKind::Armor)
	{
		Health = MaxHealth = 500.f;
		TopSpeed = 520.f;
		HalfSize = FVector(345, 185, 115);
		Turret = FVector(-20, 0, 150);
	}
	else
	{
		Health = MaxHealth = 150.f;
		if (Kind == EUnitKind::Truck)
		{
			TopSpeed = 1100.f;
			HalfSize = FVector(340, 120, 130);
			Axle = 225.0;
		}
	}
	SetBox(HalfSize);
	BodyPart = AddPart(Base, UnitModels::VehicleBody(Kind, false), FVector::ZeroVector, 0.3f, true);
	EnginePart = AddPart(Base, UnitModels::VehicleEngine(Kind, false), FVector::ZeroVector, 0.95f, false);
	if (Kind != EUnitKind::Truck)
	{
		TurretPart = AddPart(Base, UnitModels::VehicleTurret(Kind, false), Turret, Kind == EUnitKind::Armor ? 0.4f : 0.8f, true);
	}
	if (Kind != EUnitKind::Armor)
	{
		AxleFront = AddPart(Base, UnitModels::Axle(), FVector(Axle, 0, 44), 0.5f, false);
		AxleRear = AddPart(Base, UnitModels::Axle(), FVector(-Axle, 0, 44), 0.5f, false);
	}
}

void AVehicleUnit::LoadRiders(const FVector& InTarget, int32 Count)
{
	Goal = InTarget;
	Riders = FMath::Clamp(Count, 0, 12);
	if (Riders > 0 && !RidersPart)
	{
		RidersPart = AddPart(Base, UnitModels::TruckRiders(), FVector::ZeroVector, 0.8f, false);
	}
}

void AVehicleUnit::OrderMove(const FVector& Where)
{
	if (Kind == EUnitKind::Truck && Trip != ETrip::Coming)
	{
		return;
	}
	bHold = false;
	Fails = 0;
	// A truck always has a goal of its own
	bOrder = Kind != EUnitKind::Truck;
	DropPath();
	GoTo(Where);
}

void AVehicleUnit::OrderHold()
{
	bOrder = false;
	bHold = true;
	bAsking = false;
	DropPath();
}

void AVehicleUnit::GoTo(const FVector& Where)
{
	Goal = Where;
	AskIn = 2.f;
	AskPath(Where, true);
}

void AVehicleUnit::PathFailed()
{
	++Fails;
	AskIn = 2.f;
	if (Fails >= 4)
	{
		Fails = 0;
		if (Kind == EUnitKind::Truck && Trip == ETrip::Coming)
		{
			// No way there: they get out here
			Trip = ETrip::Unloading;
		}
		else if (Kind == EUnitKind::Truck)
		{
			LeavingFor = 1000.f;
		}
		bOrder = false;
	}
}

// ---------------------------------------------------------------- thinking

void AVehicleUnit::Think(float Gap)
{
	bBlocked = GetForce().IsBlocked(*this, FRotator(0.0, Yaw, 0.0).Vector());
	AGroundUnit* Enemy = GetForce().FindEnemy(*this, Distance);
	Target = Enemy;
	if (Kind == EUnitKind::Truck)
	{
		ThinkTruck(Gap);
		return;
	}
	bSees = Enemy && Distance < VehicleNumbers::Range && GetForce().CanSee(GetActorLocation() + FVector(0, 0, 230), Enemy->GetChest(), this);
	bHalt = false;
	if (bHold)
	{
		return;
	}
	if (bOrder)
	{
		if (FVector::DistXY(GetActorLocation(), Goal) < 1200.0)
		{
			bOrder = false;
			DropPath();
		}
		else if (!HasPath() && !bAsking && AskIn <= 0.f)
		{
			GoTo(Goal);
		}
		// Armor stops to aim, a technical shoots on the way
		bHalt = Kind == EUnitKind::Armor && bSees && Distance < 8000.f;
		return;
	}
	if (!Enemy)
	{
		return;
	}
	if (HasPath())
	{
		bHalt = bSees && Distance < (Kind == EUnitKind::Armor ? 7500.f : 4500.f);
		if (bHalt)
		{
			DropPath();
			StayFor = Roll(9.f, 16.f);
		}
		return;
	}
	StayFor -= bSees ? Gap : Gap * 4.f;
	if (StayFor <= 0.f && !bAsking && AskIn <= 0.f)
	{
		StayFor = Roll(9.f, 16.f);
		PickGoal(Enemy->GetActorLocation());
	}
}

void AVehicleUnit::PickGoal(const FVector& Enemy)
{
	FVector Spot = Enemy;
	if (const APlaceBase* Place = GetForce().FindPlace())
	{
		FRandomStream& Random = GetForce().GetRandom();
		if (!Place->FindRoadPoint(Enemy, 4500.f, 9500.f, Random, Spot) && !Place->FindOpenPoint(Enemy, 4500.f, 9500.f, Random, Spot))
		{
			return;
		}
	}
	else
	{
		Spot += (GetActorLocation() - Enemy).GetSafeNormal2D() * 6000.0;
	}
	GoTo(Spot);
}

void AVehicleUnit::ThinkTruck(float Gap)
{
	const FVector Here = GetActorLocation();
	switch (Trip)
	{
	case ETrip::Coming:
		if (!HasPath() && !bAsking && AskIn <= 0.f)
		{
			GoTo(Goal);
		}
		if (FVector::DistXY(Here, Goal) < 6000.0 || (Target.IsValid() && Distance < 7000.f))
		{
			Trip = ETrip::Unloading;
		}
		break;

	case ETrip::Unloading:
		bHalt = true;
		if (Riders <= 0 && Speed < 20.f)
		{
			Trip = ETrip::Leaving;
			LeavingFor = 0.f;
			bHalt = false;
			DropPath();
		}
		break;

	case ETrip::Leaving:
		LeavingFor += Gap;
		if (!HasPath() && !bAsking && AskIn <= 0.f)
		{
			GoTo(Home);
		}
		if (FVector::DistXY(Here, Home) < 2000.0 || LeavingFor > 120.f)
		{
			Retire();
		}
		break;
	}
}

// ---------------------------------------------------------------- every frame

void AVehicleUnit::Live(float Dt)
{
	AskIn -= Dt;
	// Bound steering and wheel contact steps even during a slow frame.
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Dt * 60.f));
	for (int32 I = 0; I < Steps; ++I) Drive(Dt / Steps);
	if (Kind == EUnitKind::Truck)
	{
		RiderIn -= Dt;
		if (Trip == ETrip::Unloading && Riders > 0 && Speed < 20.f && RiderIn <= 0.f)
		{
			RiderIn = 0.35f;
			--Riders;
			if (RidersPart && Riders <= 0)
			{
				RidersPart->SetVisibility(false);
			}
			const FVector Door = GetActorLocation() - Tilt.GetForwardVector() * 450.0 + Tilt.GetRightVector() * Roll(-150.f, 150.f);
			GetForce().SpawnUnit(EUnitKind::Rifleman, Team, Door);
		}
		return;
	}
	Fight(Dt);
}

void AVehicleUnit::Drive(float Dt)
{
	FVector Here = GetActorLocation();
	float Want = 0.f;
	float WantYaw = Yaw;
	while (HasPath() && FVector::DistXY(Here, Path[PathAt]) < (PathAt + 1 < Path.Num() ? 420.0 : 250.0))
	{
		++PathAt;
	}
	if (HasPath() && !bHalt)
	{
		const FVector Way = Path[PathAt] - Here;
		WantYaw = static_cast<float>(Way.ToOrientationRotator().Yaw);
		const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, WantYaw));
		// In a hurry on the way into town
		const float Hurry = Distance > 25000.f ? 1.7f : 1.f;
		Want = TopSpeed * Hurry * (Off > 60.f ? 0.18f : Off > 25.f ? 0.4f : 1.f);
		if (PathAt + 1 >= Path.Num())
		{
			Want = FMath::Min(Want, FMath::Sqrt(1600.f * FMath::Max(float(Way.Size2D()) - 200.f, 0.f)));
		}
		else if (FVector::DotProduct(Way.GetSafeNormal2D(), (Path[PathAt + 1] - Path[PathAt]).GetSafeNormal2D()) < 0.9)
		{
			// Slows down for the bend
			Want = FMath::Min(Want, 260.f + 0.9f * FMath::Max(static_cast<float>(Way.Size2D()) - 420.f, 0.f));
		}
		if (bBlocked)
		{
			Want = 0.f;
		}
	}
	Speed = FMath::FInterpConstantTo(Speed, Want, Dt, Want < Speed ? 1000.f : 420.f);
	// Wheels only turn a car that rolls, tracks always do
	const float Turn = Kind == EUnitKind::Armor ? 38.f : FMath::Min(100.f * FMath::Clamp(Speed / 220.f, 0.f, 1.f), FMath::RadiansToDegrees(780.f / FMath::Max(Speed, 1.f)));
	Yaw = FMath::FixedTurn(Yaw, WantYaw, Turn * Dt);
	const FVector Ahead = FRotator(0.0, Yaw, 0.0).Vector();
	const FVector Right(-Ahead.Y, Ahead.X, 0.0);
	const FVector Next = Here + Ahead * (Speed * Dt);
	double Water;
	const APlaceBase* Place = GetForce().FindPlace();
	if (Place && Place->WaterSurface(Next + Ahead * HalfSize.X, Water))
	{
		Speed = 0.f;
		DropPath();
	}
	else Here = Next;

	// Four corners on the ground
	const auto Foot = [&](const FVector& Offset)
	{
		FVector Corner = Here + Offset;
		Corner.Z = GetForce().Ground(Corner);
		return Corner;
	};
	const FVector Front = Foot(Ahead * HalfSize.X * 0.7), Rear = Foot(Ahead * HalfSize.X * -0.7);
	const FVector Left = Foot(Right * HalfSize.Y * -0.8), Outer = Foot(Right * HalfSize.Y * 0.8);
	const FVector Long = Front - Rear;
	const FQuat WantTilt = FRotationMatrix::MakeFromXZ(Long, FVector::CrossProduct(Long, Outer - Left)).ToQuat();
	Tilt = FMath::QInterpTo(Tilt, WantTilt, Dt, 9.f);
	Here.Z = FMath::FInterpTo(Here.Z, (Front.Z + Rear.Z + Left.Z + Outer.Z) * 0.25, static_cast<double>(Dt), 12.0);
	SetActorLocationAndRotation(Here, Tilt);
	RollAlong(Dt);
}

void AVehicleUnit::RollAlong(float Dt)
{
	const FVector Here = GetActorLocation(), Ahead = Tilt.GetForwardVector();
	if (AxleFront && AxleRear && Speed > 1.f)
	{
		WheelTurn = FMath::Fmod(WheelTurn - Speed * Dt / 44.f * 57.3f, 360.f);
		AxleFront->SetRelativeRotation(FRotator(WheelTurn, 0.f, 0.f));
		AxleRear->SetRelativeRotation(FRotator(WheelTurn, 0.f, 0.f));
	}
	if (Speed > 500.f)
	{
		PuffIn -= Dt;
		if (PuffIn <= 0.f)
		{
			// Dust
			PuffIn = 0.3f;
			GetForce().PuffSmoke(Here - Ahead * HalfSize.X + FVector(0, 0, 30), FVector(0, 0, 90), Roll(1.2f, 2.f), 1.f);
		}
	}
}

void AVehicleUnit::Pack(FUnitState& Out) const
{
	Out.Turret = FRotator::CompressAxisToShort(TurretYaw);
	Out.Flags = Riders > 0 ? 1 : 0;
}

void AVehicleUnit::Unpack(const FUnitState& In)
{
	Riders = In.Flags & 1;
	if (Riders > 0 && !RidersPart)
	{
		RidersPart = AddPart(Base, UnitModels::TruckRiders(), FVector::ZeroVector, 0.8f, false);
	}
	if (RidersPart)
	{
		RidersPart->SetVisibility(Riders > 0);
	}
	WantTurret = static_cast<float>(FRotator::DecompressAxisFromShort(In.Turret));
}

void AVehicleUnit::Mime(float Dt)
{
	Tilt = GetActorQuat();
	RollAlong(Dt);
	TurretYaw = FMath::FixedTurn(TurretYaw, WantTurret, 200.f * Dt);
	if (TurretPart)
	{
		TurretPart->SetRelativeRotation(FRotator(0.f, TurretYaw, 0.f));
	}
}

void AVehicleUnit::Fight(float Dt)
{
	AGroundUnit* Enemy = Target.Get();
	const bool bCan = Enemy && Enemy->IsTarget() && bSees && TurretPart;
	float Want = 0.f;
	if (bCan)
	{
		const FVector Way = Enemy->GetActorLocation() - GetActorLocation();
		Want = static_cast<float>(Tilt.UnrotateVector(Way).ToOrientationRotator().Yaw);
	}
	const bool bArmor = Kind == EUnitKind::Armor;
	TurretYaw = FMath::FixedTurn(TurretYaw, Want, (bArmor ? 40.f : 130.f) * Dt);
	if (TurretPart)
	{
		TurretPart->SetRelativeRotation(FRotator(0.f, TurretYaw, 0.f));
	}
	BurstIn -= Dt;
	ShotIn -= Dt;
	if (!bCan || FMath::Abs(FMath::FindDeltaAngleDegrees(TurretYaw, Want)) > 8.f)
	{
		BurstLeft = 0;
		return;
	}
	const FVector Aim = (Tilt * FRotator(0.0, TurretYaw, 0.0).Quaternion()).GetForwardVector();
	const FVector Muzzle = TurretPart->GetComponentLocation() + (bArmor ? Aim * 430.0 + FVector(0, 0, 36) : Aim * 170.0 + FVector(0, 0, 130));
	if (bArmor)
	{
		if (BurstIn <= 0.f)
		{
			BurstIn = Roll(6.5f, 9.5f);
			FVector End = Enemy->GetActorLocation() + FVector(Roll(-600.f, 600.f), Roll(-600.f, 600.f), 0.f);
			End.Z = GetForce().Ground(End) + 40.0;
			GetForce().PuffFire(Muzzle, Aim * 400.0, 3.f, 0.2f);
			GetForce().FireRocket(*this, Muzzle, End, 16000.f);
		}
		return;
	}
	if (BurstLeft <= 0)
	{
		if (BurstIn > 0.f)
		{
			return;
		}
		BurstLeft = GetForce().GetRandom().RandRange(6, 10);
		BurstIn = Roll(2.5f, 4.f);
	}
	if (ShotIn <= 0.f)
	{
		ShotIn = 0.1f;
		--BurstLeft;
		GetForce().FireBullet(*this, Muzzle, *Enemy, Speed > 300.f ? 0.012f : 0.022f, 14.f);
	}
}

// ---------------------------------------------------------------- the wreck

void AVehicleUnit::SetWarmth(float InBody, float InEngine)
{
	Heat::Set(BodyPart, InBody);
	Heat::Set(TurretPart, InBody);
	Heat::Set(AxleFront, InBody);
	Heat::Set(AxleRear, InBody);
	Heat::Set(EnginePart, InEngine);
}

void AVehicleUnit::Die(const FBlast& Cause)
{
	BodyPart->SetStaticMesh(UnitModels::VehicleBody(Kind, true));
	EnginePart->SetStaticMesh(UnitModels::VehicleEngine(Kind, true));
	if (TurretPart)
	{
		TurretPart->SetStaticMesh(UnitModels::VehicleTurret(Kind, true));
	}
	if (RidersPart)
	{
		RidersPart->SetVisibility(false);
	}
	SetWarmth(0.95f, 1.f);
	HopSpeed = Kind == EUnitKind::Armor ? 180.f : Roll(350.f, 600.f);
	HopRoll = Roll(-14.f, 14.f);

	// Fuel and ammunition. Later and in the name of nobody the player answers for, so wrecks cannot set each other off in one call
	FBlast Second;
	Second.Location = GetActorLocation() + FVector(0, 0, 90);
	Second.Radius = 450.f;
	Second.Damage = 45.f;
	Second.Weapon = EGunWeapon::Ground;
	Second.Team = ETeam::Hostile;
	GetForce().QueueBlast(Second, Roll(0.25f, 0.8f));
}

void AVehicleUnit::Dead(float Dt)
{
	if (HopSpeed > 0.f || HopHeight > 0.f || Speed > 0.f)
	{
		// Up, down, and it rolls out
		HopSpeed -= 980.f * Dt;
		HopHeight = FMath::Max(HopHeight + HopSpeed * Dt, 0.f);
		if (HopHeight <= 0.f)
		{
			HopSpeed = 0.f;
			Speed = FMath::Max(Speed - 1400.f * Dt, 0.f);
		}
		FVector Here = GetActorLocation() + Tilt.GetForwardVector() * (Speed * Dt);
		if (!GetForce().IsOpen(Here))
		{
			Speed = 0.f;
			Here = GetActorLocation();
		}
		const float Part = FMath::Clamp(DeadFor * 2.f, 0.f, 1.f);
		Here.Z = GetForce().FindPlace() ? GetForce().Ground(Here) + HopHeight : Here.Z;
		SetActorLocationAndRotation(Here, Tilt * FRotator(0.f, 0.f, HopRoll * Part).Quaternion());
	}

	const float Burn = 1.f - DeadFor / VehicleNumbers::BurnSeconds;
	if (Burn > 0.f)
	{
		PuffIn -= Dt;
		if (PuffIn <= 0.f)
		{
			PuffIn = Roll(0.12f, 0.22f);
			const FVector Where = GetActorLocation() + FVector(Roll(-120.f, 120.f), Roll(-90.f, 90.f), 130.f);
			GetForce().PuffFire(Where, FVector(0, 0, 220), Roll(0.8f, 2.f) * (0.4f + Burn), 0.7f);
			GetForce().PuffSmoke(Where + FVector(0, 0, 150), FVector(60, 30, 350), Roll(1.5f, 2.8f), 2.2f);
		}
	}
	CoolIn -= Dt;
	if (CoolIn <= 0.f)
	{
		CoolIn = 1.5f;
		// Burns white, is 0.6 when the fire is out, then cools down
		const float Out = DeadFor < VehicleNumbers::BurnSeconds ? FMath::Lerp(0.95f, 0.6f, DeadFor / VehicleNumbers::BurnSeconds)
			: 0.6f * FMath::Clamp(1.f - (DeadFor - VehicleNumbers::BurnSeconds) / (VehicleNumbers::WreckSeconds - VehicleNumbers::BurnSeconds), 0.f, 1.f);
		SetWarmth(Out, FMath::Min(Out * 1.15f, 1.f));
	}
	if (DeadFor > VehicleNumbers::WreckSeconds)
	{
		Retire();
	}
}
