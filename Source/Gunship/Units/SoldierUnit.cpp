#include "Units/SoldierUnit.h"

#include "Air/AirFlight.h"
#include "Components/SpotLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"
#include "Units/UnitForce.h"
#include "Units/UnitModels.h"

namespace SoldierNumbers
{
	static constexpr float Range = 9500.f;
	static constexpr float HalfHeight = UnitModels::ManHeight * 0.5f;
	static constexpr float BodySeconds = 60.f;
	static constexpr float CoolSeconds = 45.f;
	/** For each bullet, against a man standing in the open at 60 m. */
	static constexpr float HostileChance = 0.028f;
	static constexpr float SquadChance = 0.022f;
	static constexpr float SkyRange = 55000.f;
}

void ASoldierUnit::Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber)
{
	Super::Setup(InForce, InKind, InTeam, InNumber);
	const UGunshipHub* ModeHub = UGunshipHub::Get(this);
	bZombie = ModeHub && ModeHub->bZombies && Team == ETeam::Hostile;
	Health = MaxHealth = 30.f;
	HaltAt = Roll(4000.f, 8000.f);
	if (Kind == EUnitKind::Rocketeer)
	{
		HaltAt = Roll(6500.f, 9000.f);
	}
	MissileIn = Roll(5.f, 11.f);
	WanderIn = Roll(0.f, 10.f);
	SetBox(FVector(42.0, 42.0, UnitModels::ManHeight * 0.5));

	Body = NewObject<USceneComponent>(this);
	Body->SetupAttachment(Base);
	Body->RegisterComponent();
	TorsoPart = AddPart(Body, bZombie ? UnitModels::Infected(Number, false) : UnitModels::Torso(Team, Number), FVector::ZeroVector, Warmth, true);
	LegLeft = AddPart(Body, UnitModels::Leg(Team, Number), FVector(0, -16, UnitModels::HipHeight), Warmth, true);
	LegRight = AddPart(Body, UnitModels::Leg(Team, Number), FVector(0, 16, UnitModels::HipHeight), Warmth, true);
	// Its shadow is lost in that of the torso
	ArmsPart = AddPart(Body, bZombie ? UnitModels::Infected(Number, true) : UnitModels::Arms(Team, Kind, Number), FVector(0, 0, UnitModels::ShoulderHeight), Warmth, false);
	if (Team == ETeam::Friendly)
	{
		if (ModeHub && ModeHub->bZombies)
		{
			Headlamp = NewObject<USpotLightComponent>(this);
			Headlamp->SetupAttachment(TorsoPart);
			Headlamp->SetRelativeLocationAndRotation(FVector(37,0,207), FRotator(-9,0,0));
			Headlamp->IntensityUnits = ELightUnits::Candelas;
			Headlamp->SetIntensity(1600.f);
			Headlamp->SetAttenuationRadius(3200.f);
			Headlamp->SetInnerConeAngle(10.f);
			Headlamp->SetOuterConeAngle(24.f);
			Headlamp->SetCastShadows(false);
			Headlamp->RegisterComponent();
		}
		GlowPart = AddPart(Body, UnitModels::Glow(), FVector(-6, 0, UnitModels::ManHeight + 12.f), 1.f, false);
		GlowPart->SetVisibility(false);
	}
	else if (Kind == EUnitKind::MissileTeam)
	{
		GlowPart = AddPart(ArmsPart, UnitModels::Glow(), FVector(132, 25, 10), 1.f, false);
		GlowPart->SetVisibility(false);
	}
}

// ---------------------------------------------------------------- orders

void ASoldierUnit::OrderMove(const FVector& Where)
{
	if (bBoarding || bAboard)
	{
		return;
	}
	bOrder = true;
	bHold = false;
	bReached = false;
	Fails = 0;
	AskIn = 0.f;
	OrderPlace = Where;
	Goal = Where;
	if (Force)
	{
		// A loose double file behind the point, so that they do not all stand on it
		FVector Ahead = (Where - GetActorLocation()).GetSafeNormal2D();
		if (Ahead.IsNearlyZero())
		{
			Ahead = FVector::ForwardVector;
		}
		const FVector Right(-Ahead.Y, Ahead.X, 0.0);
		const int32 Slot = Number % 8;
		const FVector Wanted = Where - Ahead * ((Slot / 2) * 450.0) + Right * (Slot % 2 ? 260.0 : -260.0);
		if (GetForce().IsOpen(Wanted))
		{
			Goal = Wanted;
		}
	}
	if (ScatterFor <= 0.f)
	{
		DropPath();
		AskIn = 1.f;
		AskPath(Goal, false);
	}
}

void ASoldierUnit::OrderHold()
{
	bOrder = false;
	bHold = true;
	bReached = true;
	if (ScatterFor <= 0.f && !bBoarding)
	{
		DropPath();
		bAsking = false;
	}
}

bool ASoldierUnit::HasArrived() const
{
	return !bOrder || bReached || bAboard;
}

float ASoldierUnit::GetWayLeft() const
{
	return static_cast<float>(FVector::DistXY(GetActorLocation(), Goal));
}

void ASoldierUnit::GoAboard(const FVector& Door)
{
	if (!bAlive || bAboard || bBoarding)
	{
		return;
	}
	bBoarding = true;
	bOrder = false;
	Goal = Door;
	Fails = 0;
	AskIn = 1.f;
	DiveFor = 0.f;
	ScatterFor = 0.f;
	bScatterAsk = false;
	DropPath();
	AskPath(Goal, false);
}

void ASoldierUnit::SetAboard()
{
	bAboard = true;
	bBoarding = false;
	DropPath();
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorHiddenInGame(true);
}

void ASoldierUnit::PathFailed()
{
	if (bScatterAsk)
	{
		bScatterAsk = false;
		ScatterFor = 0.f;
		return;
	}
	++Fails;
	AskIn = 1.5f;
	if (!bZombie && Fails >= 4 && (bOrder || bBoarding))
	{
		// Rather through a wall than stuck for the rest of the mission
		Fails = 0;
		Path.Add(Goal);
	}
}

void ASoldierUnit::FollowOrder()
{
	if (!bOrder && !bBoarding)
	{
		return;
	}
	if (GetWayLeft() < 300.f)
	{
		bReached = true;
	}
	if (!bReached && !HasPath() && !bAsking && AskIn <= 0.f)
	{
		AskIn = 1.f;
		AskPath(Goal, false);
	}
}

// ---------------------------------------------------------------- thinking

void ASoldierUnit::LeaveHouse(const FVector& Inside, const FVector& Door, float Delay)
{
	bIndoors = true;
	LeaveIn = Delay;
	Doorstep = Door;
	Yaw = static_cast<float>((Door - Inside).ToOrientationRotator().Yaw);
	SetActorLocationAndRotation(Inside, FRotator(0.0, Yaw, 0.0));
}

void ASoldierUnit::Think(float Gap)
{
	if (bAboard || bIndoors)
	{
		return;
	}
	Push = GetForce().GetPush(*this, bZombie ? 110.f : (Team == ETeam::Friendly ? 380.f : 260.f));
	if (bBoarding)
	{
		bHalt = false;
		bReached = false;
		WantSpeed = 580.f;
		FollowOrder();
		return;
	}
	if (Team == ETeam::Civilian)
	{
		ThinkCivilian();
		return;
	}
	AGroundUnit* Enemy = GetForce().FindEnemy(*this, Distance);
	Target = Enemy;
	if (bZombie)
	{
		WantSpeed = 455.f + (Number % 4) * 55.f;
		bSees = Enemy && Distance < 1200.f && GetForce().CanSee(GetChest(), Enemy->GetChest(), this);
		bHalt = bSees && Distance < 145.f + Enemy->GetGirth();
		if (bSees)
		{
			DropPath();
			if (!bHalt) Path.Add(Enemy->GetActorLocation());
		}
		else if (Enemy && !bAsking && AskIn <= 0.f && (!HasPath() || FVector::DistXY(SpotEnemy, Enemy->GetActorLocation()) > 700.))
		{
			SpotEnemy = Enemy->GetActorLocation();
			AskIn = Roll(0.7f, 1.3f);
			AskPath(SpotEnemy, false);
		}
		return;
	}
	bSees = Enemy && Distance < SoldierNumbers::Range
		&& GetForce().CanSee(GetActorLocation() + FVector(0, 0, FMath::Lerp(200.0, 130.0, static_cast<double>(Crouch))), Enemy->GetChest(), this);
	if (ScatterFor > 0.f)
	{
		bHalt = false;
		WantSpeed = 600.f;
	}
	else if (Kind == EUnitKind::MissileTeam)
	{
		ThinkMissile();
	}
	else if (Team == ETeam::Friendly)
	{
		ThinkSquad();
	}
	else
	{
		ThinkHostile(Gap);
	}
}

void ASoldierUnit::ThinkSquad()
{
	FollowOrder();
	// Stand and shoot for a while, then a bit further: a fight slows them down but never stops them
	if (StandFor <= 0.f && AdvanceFor <= 0.f)
	{
		if (Stress > 1.f)
		{
			StandFor = Roll(2.5f, 4.5f);
		}
		else if (bSees && Distance < 8000.f)
		{
			StandFor = Roll(3.f, 6.f);
		}
	}
	bHalt = bHold || StandFor > 0.f || AimFor > 0.f || !HasPath();

	// The first wait for the last, the last run
	const float Lead = GetForce().GetSquadWay() - GetWayLeft();
	WantSpeed = Lead > 1200.f ? 130.f : Lead < -900.f ? 520.f : 330.f;
	if (Stress > 0.6f)
	{
		WantSpeed = FMath::Max(WantSpeed, 480.f);
	}
}

void ASoldierUnit::ThinkHostile(float Gap)
{
	const AGroundUnit* Enemy = Target.Get();
	const bool bHunt = Enemy && !bHold && (!bOrder || bReached || Distance < 12000.f);
	if (!bHunt)
	{
		FollowOrder();
		WantSpeed = 420.f;
		bHalt = !HasPath();
		return;
	}
	const bool bEngage = bSees && Distance < HaltAt;
	bHalt = !HasPath() || (bEngage && AdvanceFor <= 0.f);
	WantSpeed = Distance < 16000.f ? 540.f : 430.f;
	if (bSees && bHalt)
	{
		RelocateIn -= Gap;
	}
	const FVector EnemyPlace = Enemy->GetActorLocation();
	const bool bRelocate = RelocateIn <= 0.f;
	const bool bNoView = !HasPath() && !bSees;
	const bool bEnemyLeft = !bEngage && FVector::DistXY(EnemyPlace, SpotEnemy) > 4500.0;
	if ((bRelocate || bNoView || bEnemyLeft) && !bAsking && SpotIn <= 0.f)
	{
		SpotIn = Roll(2.5f, 4.f);
		FVector Spot;
		const bool bRockets = Kind == EUnitKind::Rocketeer;
		if (GetForce().FindAttackSpot(*this, EnemyPlace, bRockets ? 5500.f : 3500.f, bRockets ? 8500.f : 7500.f, Spot))
		{
			SpotEnemy = EnemyPlace;
			AskPath(Spot, false);
			if (bRelocate)
			{
				RelocateIn = Roll(9.f, 16.f);
				AdvanceFor = Roll(3.f, 6.f);
			}
		}
	}
}

void ASoldierUnit::ThinkMissile()
{
	FollowOrder();
	WantSpeed = 380.f;
	const UGunshipHub* Hub = GetForce().GetHub();
	const bool bCanFire = Hub && Hub->Phase == EMissionPhase::Playing && GetForce().FindPlane();
	if (AimFor <= 0.f && MissileIn <= 0.f && bCanFire && DiveFor <= 0.f)
	{
		AimFor = 3.f;
	}
	bHalt = AimFor > 0.f || !HasPath();
}

void ASoldierUnit::ThinkCivilian()
{
	if (ScatterFor > 0.f)
	{
		bHalt = false;
		WantSpeed = 520.f;
		return;
	}
	if (bOrder)
	{
		FollowOrder();
	}
	else if (!bHold && WanderIn <= 0.f && !HasPath() && !bAsking)
	{
		WanderIn = Roll(8.f, 22.f);
		FVector Spot;
		const APlaceBase* Place = GetForce().FindPlace();
		if (Place && Place->FindOpenPoint(GetActorLocation(), 800.f, 4000.f, GetForce().GetRandom(), Spot))
		{
			AskPath(Spot, false);
		}
	}
	WantSpeed = 170.f;
	bHalt = !HasPath();
}

// ---------------------------------------------------------------- blasts and bullets

void ASoldierUnit::TakeBlast(const FBlast& Blast)
{
	if (bAboard)
	{
		return;
	}
	Super::TakeBlast(Blast);
	if (!bAlive || bBoarding)
	{
		return;
	}
	const FVector Here = GetActorLocation();
	const float Way = static_cast<float>(FVector::Dist(Here, Blast.Location));
	if (Team == ETeam::Friendly)
	{
		if (Way < Blast.Radius + 900.f)
		{
			// Danger close: they go down on a knee
			Stress = FMath::Min(Stress + 0.5f, 2.f);
			CalmFor = 0.f;
			if (Blast.Weapon == EGunWeapon::Gun105 && Way < Blast.Radius + 400.f)
			{
				DiveFor = FMath::Max(DiveFor, Roll(1.f, 2.f));
			}
		}
		return;
	}
	const float Fear = Team == ETeam::Civilian ? 7000.f : Blast.Radius * 1.5f + 1100.f;
	if (!bZombie && Way < Fear && DiveFor <= 0.f && ScatterFor <= 0.f)
	{
		AimFor = 0.f;
		if (MissileIn < 3.f)
		{
			MissileIn = Roll(3.f, 6.f);
		}
		if (Team == ETeam::Civilian)
		{
			Scatter(Blast.Location, Roll(8.f, 14.f), 5000.f, 9000.f);
			return;
		}
		if (GetForce().GetRandom().FRand() < 0.45f)
		{
			DiveFor = Roll(0.8f, 2.2f);
		}
		Scatter(Blast.Location, DiveFor + Roll(3.f, 5.5f), 1500.f, 3200.f);
	}
}

void ASoldierUnit::Scatter(const FVector& From, float Seconds, float MinWay, float MaxWay)
{
	const FVector Here = GetActorLocation();
	const double Away = (Here - From).ToOrientationRotator().Yaw;
	for (int32 Try = 0; Try < 5; ++Try)
	{
		const FVector Spot = Here + FRotator(0.0, Away + Roll(-70.f, 70.f), 0.0).Vector() * Roll(MinWay, MaxWay);
		if (GetForce().IsOpen(Spot))
		{
			ScatterFor = Seconds;
			bScatterAsk = true;
			DropPath();
			AskPath(Spot, false);
			return;
		}
	}
}

void ASoldierUnit::NearMiss()
{
	Stress = FMath::Min(Stress + 0.12f, 2.f);
	CalmFor = 0.f;
}

float ASoldierUnit::GetExposure() const
{
	const float Low = FMath::Lerp(1.f, 0.55f, Crouch);
	return FMath::Lerp(Low, 0.3f, Prone) * (Speed > 350.f ? 0.75f : 1.f);
}

FVector ASoldierUnit::GetMuzzle() const
{
	const double Up = FMath::Lerp(FMath::Lerp(158.0, 108.0, static_cast<double>(Crouch)), 45.0, static_cast<double>(Prone));
	return GetActorLocation() + FRotator(0.0, Yaw, 0.0).Vector() * 125.0 + FVector(0, 0, Up);
}

void ASoldierUnit::Fight(float Dt)
{
	if (bZombie)
	{
		ShotIn -= Dt;
		AGroundUnit* Victim = Target.Get();
		if (ShotIn <= 0.f && Victim && Victim->IsTarget() && bSees &&
			FVector::Dist(GetActorLocation(), Victim->GetActorLocation()) <= 175. + Victim->GetGirth() &&
			GetForce().CanSee(GetChest(), Victim->GetChest(), this))
		{
			ShotIn = 1.25f;
			FBlast Bite;
			Bite.Team = Team;
			Bite.Weapon = EGunWeapon::Ground;
			Bite.Location = GetChest();
			// Fists on sheet metal
			Bite.Damage = Victim->GetGirth() > 0.f ? 2.f : 4.f;
			Victim->Hurt(Bite.Damage, Bite);
		}
		return;
	}
	if (AimFor > 0.f)
	{
		AimFor -= Dt;
		if (AimFor <= 0.f)
		{
			MissileIn = Roll(13.f, 17.f);
			const FVector From = GetActorLocation() + FVector(0, 0, 230);
			if (Team == ETeam::Friendly)
			{
				GetForce().FireAirMissile(From);
			}
			else
			{
				GetForce().FireMissile(From);
			}
		}
		return;
	}
	MissileIn -= Dt;
	if (Team == ETeam::Civilian || Kind == EUnitKind::MissileTeam)
	{
		return;
	}
	AGroundUnit* Enemy = Target.Get();
	const bool bReady = Enemy && Enemy->IsTarget() && bSees && bHalt && Speed < 80.f && ScatterFor <= 0.f && !bBoarding;
	if (!bReady && Team == ETeam::Friendly && !bSees && !IsHidden() && ScatterFor <= 0.f && !bBoarding)
	{
		FightAircraft(Dt);
		return;
	}
	if (!bReady)
	{
		BurstLeft = 0;
		BurstIn = FMath::Max(BurstIn, 0.5f);
		return;
	}
	BurstIn -= Dt;
	ShotIn -= Dt;
	const double WantYaw = (Enemy->GetActorLocation() - GetActorLocation()).ToOrientationRotator().Yaw;
	if (BurstLeft <= 0)
	{
		if (BurstIn > 0.f || FMath::Abs(FMath::FindDeltaAngleDegrees(static_cast<double>(Yaw), WantYaw)) > 15.0)
		{
			return;
		}
		if (Kind == EUnitKind::Rocketeer)
		{
			BurstIn = Roll(8.f, 12.f);
			// Mostly close, seldom exact
			FVector End = Enemy->GetActorLocation() + FVector(Roll(-450.f, 450.f), Roll(-450.f, 450.f), 0.f);
			End.Z = GetForce().Ground(End) + 40.0;
			// The blast reaches 5 m
			if (Team == ETeam::Friendly && GetForce().IsNearSquad(End, 800.f))
			{
				BurstIn = 1.f;
				return;
			}
			GetForce().FireRocket(*this, GetMuzzle(), End, 5500.f);
			return;
		}
		BurstLeft = GetForce().GetRandom().RandRange(3, 5);
		BurstIn = Roll(2.2f, 3.8f);
		ShotIn = 0.f;
	}
	if (ShotIn <= 0.f)
	{
		ShotIn = 0.12f;
		--BurstLeft;
		CalmFor = 0.f;
		// Rifles do next to nothing to vehicles
		const bool bSoft = Enemy->IsA<ASoldierUnit>();
		const float Damage = bSoft ? 10.f : Enemy->Kind == EUnitKind::Armor ? 0.f : 4.f;
		float Chance = Team == ETeam::Friendly ? SoldierNumbers::SquadChance * (bSoft ? 1.f : 4.f) : SoldierNumbers::HostileChance;
		// The squad normally trades fire at range. Give it a chance to stop a rush.
		const ASoldierUnit* Soldier = Cast<ASoldierUnit>(Enemy);
		if (Team == ETeam::Friendly && Soldier && Soldier->bZombie)
			Chance = FMath::Lerp(0.36f, Chance, FMath::Clamp(Distance / 3500.f, 0.f, 1.f));
		GetForce().FireBullet(*this, GetMuzzle(), *Enemy, Chance, Damage);
	}
}

const APlaneBase* ASoldierUnit::FindAirTarget() const
{
	return Team == ETeam::Friendly ? GetForce().FindAircraft(GetActorLocation(), 300000.f) : GetForce().FindPlane();
}

void ASoldierUnit::FightAircraft(float Dt)
{
	BurstIn -= Dt;
	ShotIn -= Dt;
	if (BurstLeft <= 0 && BurstIn > 0.f)
	{
		return;
	}
	AAirFlight* Aircraft = GetForce().FindAircraft(GetActorLocation(), SoldierNumbers::SkyRange);
	const FVector Muzzle = GetActorLocation() + FVector(0, 0, 175);
	// A jet is too fast for a rifle
	if (!Aircraft || Aircraft->IsJet() || (BurstLeft <= 0 && !GetForce().CanSeeAircraft(Muzzle, *Aircraft)))
	{
		BurstLeft = 0;
		BurstIn = 1.f;
		return;
	}
	if (BurstLeft <= 0)
	{
		BurstLeft = GetForce().GetRandom().RandRange(3, 6);
		BurstIn = Roll(2.5f, 4.5f);
		ShotIn = 0.f;
	}
	if (ShotIn <= 0.f)
	{
		ShotIn = 0.12f;
		--BurstLeft;
		GetForce().FireAirBullet(*this, Muzzle + (Aircraft->GetActorLocation() - Muzzle).GetSafeNormal() * 100.0, *Aircraft);
	}
}

// ---------------------------------------------------------------- every frame

void ASoldierUnit::Live(float Dt)
{
	if (bAboard)
	{
		return;
	}
	if (bIndoors)
	{
		LeaveIn -= Dt;
		if (LeaveIn <= 0.f)
		{
			// Straight out: the way finder knows nothing of the inside
			FVector Here = GetActorLocation();
			const FVector Way = Doorstep - Here;
			const double Left = Way.Size2D();
			Speed = FMath::FInterpConstantTo(Speed, 380.f, Dt, 1100.f);
			Here += Way.GetSafeNormal2D() * FMath::Min(static_cast<double>(Speed * Dt), Left);
			Here.Z = GetForce().Ground(Here);
			SetActorLocation(Here);
			bIndoors = Left > 40.0;
		}
		Pose(Dt);
		return;
	}
	AskIn -= Dt;
	SpotIn -= Dt;
	WanderIn -= Dt;
	DiveFor = FMath::Max(DiveFor - Dt, 0.f);
	AdvanceFor = FMath::Max(AdvanceFor - Dt, 0.f);
	Stress = FMath::Max(Stress - Dt * 0.18f, 0.f);
	if (StandFor > 0.f)
	{
		StandFor -= Dt;
		if (StandFor <= 0.f)
		{
			AdvanceFor = Roll(4.f, 7.f);
		}
	}
	if (ScatterFor > 0.f)
	{
		ScatterFor -= Dt;
		if (ScatterFor <= 0.f)
		{
			// Back to what it did before
			bScatterAsk = false;
			bAsking = false;
			DropPath();
			SpotIn = 0.f;
		}
	}
	CalmFor += Dt;
	if (Team == ETeam::Friendly && CalmFor > 10.f && Health < MaxHealth)
	{
		Health = FMath::Min(Health + Dt, MaxHealth);
	}

	Walk(Dt);
	CarriedFor = FMath::Max(CarriedFor - Dt, 0.f);
	if (CarriedFor > 0.f)
	{
		Speed = CarriedSpeed;
	}
	Pose(Dt);
	// Last: a shot can end the mission and this soldier with it
	Fight(Dt);
}

void ASoldierUnit::Walk(float Dt)
{
	FVector Here = GetActorLocation();
	const bool bGo = HasPath() && DiveFor <= 0.f && (!bHalt || ScatterFor > 0.f || bBoarding);
	Speed = FMath::FInterpConstantTo(Speed, bGo ? WantSpeed : 0.f, Dt, 1100.f);
	double WantYaw = Yaw;
	if (HasPath() && Speed > 1.f)
	{
		const FVector Way = Path[PathAt] - Here;
		const double Left = Way.Size2D();
		const double Move = FMath::Min(static_cast<double>(Speed * Dt), Left);
		const FVector Next = Here + Way.GetSafeNormal2D() * Move;
		double Water;
		const APlaceBase* Place = GetForce().FindPlace();
		if (Place && Place->WaterSurface(Next, Water) && !Place->IsOpen(Next))
		{
			DropPath();
			Speed = 0.f;
			return;
		}
		Here = Next;
		WantYaw = Way.ToOrientationRotator().Yaw;
		if (Left - Move < 60.0 && ++PathAt >= Path.Num())
		{
			DropPath();
			bScatterAsk = false;
			// Close enough counts, for places that cannot quite be reached
			bReached = bReached || (ScatterFor <= 0.f && GetWayLeft() < 1500.f);
		}
	}
	else if (AimFor > 0.f)
	{
		if (const APlaneBase* Plane = FindAirTarget())
		{
			WantYaw = (Plane->GetActorLocation() - Here).ToOrientationRotator().Yaw;
		}
	}
	else if (const AGroundUnit* Enemy = Target.Get(); Enemy && Distance < 15000.f)
	{
		WantYaw = (Enemy->GetActorLocation() - Here).ToOrientationRotator().Yaw;
	}
	if (!Push.IsNearlyZero(5.0) && DiveFor <= 0.f)
	{
		const FVector Aside = Here + Push * Dt;
		// Look a bit further, or they end up with a shoulder in the wall
		if (GetForce().IsOpen(Here + Push.GetSafeNormal() * 60.0))
		{
			Here = Aside;
		}
	}
	Here.Z = FMath::Lerp(Here.Z, GetForce().Ground(Here), 1.0 - FMath::Exp(-14.0 * Dt));
	Yaw = FMath::FixedTurn(Yaw, static_cast<float>(WantYaw), 420.f * Dt);
	SetActorLocationAndRotation(Here, FRotator(0.0, Yaw, 0.0));
}

FTransform ASoldierUnit::HelmetPose() const
{
	// Follow the animated head, but keep the horizon usable during a dive.
	const FVector Eye(18, 7, 202);
	const FVector At = TorsoPart ? TorsoPart->GetComponentTransform().TransformPosition(Eye)
		: GetActorTransform().TransformPosition(Eye);
	const double Roll = TorsoPart ? TorsoPart->GetComponentRotation().Roll : 0.;
	return FTransform(FRotator(AimFor > 0.f ? ArmPitch : -4.f, GetActorRotation().Yaw,
		FMath::Clamp(Roll * .35, -3., 3.)), At);
}

void ASoldierUnit::SetBodyPitch(float Pitch, float Sink)
{
	const FRotator Turn(Pitch, 0.0, 0.0);
	double Sin, Cos;
	FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(static_cast<double>(Pitch)));
	const double Half = SoldierNumbers::HalfHeight;
	// Turns around the middle, which is lower when lying
	const FVector Middle(0.0, 0.0, FMath::Abs(Cos) * Half + FMath::Abs(Sin) * 24.0 - Sink);
	Body->SetRelativeLocationAndRotation(Middle - Turn.RotateVector(FVector(0.0, 0.0, Half)), Turn);
}

void ASoldierUnit::Pose(float Dt)
{
	const bool bFighting = bSees && bHalt && Kind != EUnitKind::MissileTeam && Team != ETeam::Civilian;
	const bool bLow = !bZombie && Speed < 60.f && DiveFor <= 0.f && AimFor <= 0.f && ((bFighting && Number % 3 != 0) || Stress > 0.7f);
	Crouch = FMath::FInterpConstantTo(Crouch, bLow ? 1.f : 0.f, Dt, 3.5f);
	Prone = FMath::FInterpConstantTo(Prone, DiveFor > 0.f ? 1.f : 0.f, Dt, 3.f);

	if (Headlamp)
	{
		// Night vision makes a lamp a white hole in the picture. The tube turns itself down, so to speak
		const UGunshipHub* LampHub = UGunshipHub::Get(this);
		const bool bTube = LampHub && LampHub->Plane && LampHub->Plane->GetView().Vision == EVision::Night;
		const float Want = bTube ? 45.f : 1600.f;
		if (!FMath::IsNearlyEqual(Headlamp->Intensity, Want))
		{
			Headlamp->SetIntensity(Want);
		}
	}

	Stride += Speed * Dt / 48.f;
	const float Fast = FMath::Clamp(Speed / 500.f, 0.f, 1.f);
	const float Swing = FMath::Sin(Stride) * 50.f * FMath::Sqrt(Fast);
	const float Up = 1.f - Prone;
	SetBodyPitch(-90.f * Prone - 10.f * Fast * Up, 40.f * UnitModels::ManScale * Crouch * Up - FMath::Abs(FMath::Cos(Stride)) * 7.f * Fast * Up);
	// Crouching is a knee on the ground: one leg in front, one behind
	LegLeft->SetRelativeRotation(FRotator(FMath::Lerp(Swing, 62.f, Crouch) * Up, 0.f, 0.f));
	LegRight->SetRelativeRotation(FRotator(FMath::Lerp(-Swing, -58.f, Crouch) * Up, 0.f, 0.f));

	// Noodles wobble. Around the hips, so that the legs stay on
	const FRotator Wobble(0.0, 0.0, (FMath::Sin(Stride) * 7.f * Fast + FMath::Sin(Clock * 2.1f + Number) * 1.5f) * Up);
	const FVector Hips(0.0, 0.0, UnitModels::HipHeight);
	TorsoPart->SetRelativeLocationAndRotation(Hips - Wobble.RotateVector(Hips), Wobble);

	float WantArms = -38.f + Swing * 0.15f;
	if (Team == ETeam::Civilian)
	{
		// Hands up when running away
		WantArms = ScatterFor > 0.f ? 165.f + Swing * 0.3f : Swing * 0.3f;
	}
	else if (AimFor > 0.f)
	{
		WantArms = 45.f;
		if (const APlaneBase* Plane = FindAirTarget())
		{
			WantArms = static_cast<float>((Plane->GetActorLocation() - GetActorLocation()).ToOrientationRotator().Pitch);
		}
	}
	else if (Prone > 0.1f)
	{
		WantArms = 80.f * Prone;
	}
	else if (bFighting)
	{
		WantArms = 0.f;
	}
	if (bZombie) WantArms = 4.f + Swing * 0.35f + (ShotIn > 1.f ? -28.f : 0.f);
	ArmPitch = FMath::FInterpTo(ArmPitch, WantArms, Dt, 9.f);
	ArmsPart->SetRelativeRotation(FRotator(ArmPitch, 0.f, 0.f));

	if (GlowPart)
	{
		const bool bOn = Team == ETeam::Friendly ? FMath::Fmod(Clock + (Number % 5) * 0.06f, 1.f) < 0.2f : AimFor > 0.f && FMath::Fmod(Clock, 0.3f) < 0.18f;
		if (GlowPart->GetVisibleFlag() != bOn)
		{
			GlowPart->SetVisibility(bOn);
		}
	}
}

// ---------------------------------------------------------------- online

namespace SoldierFlags
{
	enum : uint8
	{
		Fighting = 1,
		Stressed = 2,
		Lying = 4,
		Aiming = 8,
		Fleeing = 16,
		Aboard = 32
	};
}

void ASoldierUnit::Pack(FUnitState& Out) const
{
	Out.Flags = (bSees && bHalt ? SoldierFlags::Fighting : 0) | (Stress > 0.7f ? SoldierFlags::Stressed : 0) | (DiveFor > 0.f ? SoldierFlags::Lying : 0)
		| (AimFor > 0.f ? SoldierFlags::Aiming : 0) | (ScatterFor > 0.f ? SoldierFlags::Fleeing : 0) | (bAboard ? SoldierFlags::Aboard : 0);
}

void ASoldierUnit::Unpack(const FUnitState& In)
{
	// Only what Pose looks at
	const auto Has = [&In](uint8 Flag) { return (In.Flags & Flag) != 0; };
	bSees = bHalt = Has(SoldierFlags::Fighting);
	Stress = Has(SoldierFlags::Stressed) ? 1.f : 0.f;
	DiveFor = Has(SoldierFlags::Lying) ? 1.f : 0.f;
	AimFor = Has(SoldierFlags::Aiming) ? 1.f : 0.f;
	ScatterFor = Has(SoldierFlags::Fleeing) ? 1.f : 0.f;
	if (Has(SoldierFlags::Aboard) && !bAboard)
	{
		SetAboard();
	}
}

// ---------------------------------------------------------------- dying

void ASoldierUnit::Die(const FBlast& Cause)
{
	if (Headlamp) Headlamp->SetVisibility(false);
	AimFor = 0.f;
	if (GlowPart)
	{
		GlowPart->SetVisibility(false);
	}
	BodyPitch = -90.f * Prone;
	FallTo = Roll(0.f, 1.f) < 0.5f ? 90.f : -90.f;
	if (Prone > 0.5f)
	{
		FallTo = -90.f;
	}
	if (Cause.Radius > 50.f)
	{
		const float Power = Cause.Weapon == EGunWeapon::Gun105 ? 1500.f : Cause.Weapon == EGunWeapon::Gun40 ? 850.f : Cause.Weapon == EGunWeapon::Ground ? 700.f : 330.f;
		const float Way = static_cast<float>(FVector::Dist(GetChest(), Cause.Location));
		FVector Out = (GetChest() - Cause.Location).GetSafeNormal2D();
		if (Out.IsNearlyZero())
		{
			Out = FRotator(0.0, Roll(0.f, 360.f), 0.0).Vector();
		}
		Fling = (Out * Roll(0.5f, 0.9f) + FVector(0.0, 0.0, Roll(0.6f, 1.f))) * (Power * (1.f - 0.6f * FMath::Clamp(Way / Cause.Radius, 0.f, 1.f)));
		Spin = Roll(250.f, 700.f) * (FallTo > 0.f ? 1.f : -1.f);
		bFlying = true;
	}
	LegLeft->SetRelativeRotation(FRotator(Roll(-35.f, 35.f), 0.f, Roll(-12.f, 12.f)));
	LegRight->SetRelativeRotation(FRotator(Roll(-35.f, 35.f), 0.f, Roll(-12.f, 12.f)));
	ArmsPart->SetRelativeRotation(FRotator(Roll(-70.f, 100.f), Roll(-30.f, 30.f), 0.f));
}

void ASoldierUnit::Dead(float Dt)
{
	if (bFlying)
	{
		FVector Here = GetActorLocation();
		Fling.Z -= 980.0 * Dt;
		FVector Next = Here + Fling * Dt;
		if (!GetForce().IsOpen(Next))
		{
			// Against a wall
			Fling.X = Fling.Y = 0.0;
			Next = FVector(Here.X, Here.Y, Next.Z);
		}
		BodyPitch += Spin * Dt;
		const double Floor = GetForce().FindPlace() ? GetForce().Ground(Next) : Next.Z + 1.0;
		if (Next.Z <= Floor && Fling.Z < 0.0)
		{
			Next.Z = Floor;
			if (Fling.Z < -450.0)
			{
				Fling = FVector(Fling.X * 0.5, Fling.Y * 0.5, -Fling.Z * 0.25);
				Spin *= 0.5f;
			}
			else
			{
				bFlying = false;
				// Lies down on the side that is nearest
				BodyPitch = FMath::UnwindDegrees(BodyPitch);
				FallTo = BodyPitch >= 0.f ? 90.f : -90.f;
			}
		}
		SetActorLocation(Next);
		SetBodyPitch(BodyPitch, 0.f);
	}
	else if (!FMath::IsNearlyEqual(BodyPitch, FallTo, 0.1f))
	{
		BodyPitch = FMath::FInterpConstantTo(BodyPitch, FallTo, Dt, 260.f);
		SetBodyPitch(BodyPitch, 0.f);
	}

	const float Now = 0.8f * FMath::Clamp(1.f - DeadFor / SoldierNumbers::CoolSeconds, 0.f, 1.f);
	if (Warmth - Now > 0.03f || (Now <= 0.f && Warmth > 0.f))
	{
		Warmth = Now;
		Heat::Set(TorsoPart, Warmth);
		Heat::Set(LegLeft, Warmth);
		Heat::Set(LegRight, Warmth);
		// Hands and gun are cold first
		Heat::Set(ArmsPart, Warmth * 0.7f);
	}
	if (DeadFor > SoldierNumbers::BodySeconds)
	{
		Retire();
	}
}
