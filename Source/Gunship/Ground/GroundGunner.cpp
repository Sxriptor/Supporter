#include "Ground/GroundGunner.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Ground/GroundModels.h"
#include "Gunship.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"

namespace GroundGunnerLocal
{
	struct FGunSpec
	{
		/** In one strike. */
		int32 Rounds;
		float Interval;
		/** cm around the mark. */
		float Spread;
		/** cm a second */
		float Speed;
		/** Seconds until it may be asked again. */
		float Cooldown;
		float Radius;
		float Damage;
		/** cm, of the tracer. */
		float Width;
	};

	// Damage and radius are the shared numbers from Docs/PLAN.md
	const FGunSpec Specs[3] =
	{
		{34, 0.05f, 420.f, 100000.f, 14.f, 300.f, 40.f, 45.f},
		{4, 0.45f, 260.f, 60000.f, 22.f, 900.f, 160.f, 80.f},
		{1, 0.5f, 60.f, 45000.f, 45.f, 2800.f, 1000.f, 130.f}
	};
	constexpr int32 MaxDrawn = 64;
	constexpr int32 FullFlares = 6;
	constexpr float FlareRechargeTime = 30.f;
	constexpr float FlareTime = 5.f;
	/** The gunner needs a moment to find the mark. */
	constexpr float AimTime = 1.2f;
	constexpr double CoverRange = 26000.0;
	/** cm a second, what the squad walks while a round is on its way. */
	constexpr double FriendSpeed = 380.0;
}

AGroundGunner::AGroundGunner()
{
	PrimaryActorTick.bCanEverTick = true;
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Base = CreateDefaultSubobject<USceneComponent>(TEXT("Base"));
	SetRootComponent(Base);
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Base);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
	Body->CastShadow = false;
	// Not attached: rounds live in the world
	Tracers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Tracers"));
	Tracers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Tracers->SetCanEverAffectNavigation(false);
	Tracers->CastShadow = false;
}

void AGroundGunner::TakeOver(APlaneBase* InReal)
{
	Real = InReal;
	bShowOnly = !InReal;
	Body->SetStaticMesh(GroundModels::Plane());
	Heat::Set(Body, 0.5f);
	Tracers->SetStaticMesh(GroundModels::Flash());
	Tracers->SetWorldTransform(FTransform::Identity);
	Heat::Set(Tracers, 1.f);
	Places.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001)), GroundGunnerLocal::MaxDrawn);
	Tracers->AddInstances(Places, false, true, false);
	if (Real)
	{
		AddTickPrerequisiteActor(Real);
		SetActorLocationAndRotation(Real->GetActorLocation(), Real->GetActorRotation());
	}
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->Plane = this;
		if (const int32 Seat = Hub->Planes.Find(Real); Real && Seat != INDEX_NONE)
		{
			// Missiles ask the plane they are after for flares, and those are ours
			Hub->Planes[Seat] = this;
		}
		Hub->OnMissile.AddUObject(this, &AGroundGunner::HandleMissile);
		Hub->OnUnitKilled.AddUObject(this, &AGroundGunner::HandleKill);
	}
}

void AGroundGunner::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnMissile.RemoveAll(this);
		Hub->OnUnitKilled.RemoveAll(this);
		if (Hub->Plane == this)
		{
			Hub->Plane = Real;
		}
		if (const int32 Seat = Hub->Planes.Find(this); Seat != INDEX_NONE)
		{
			if (IsValid(Real))
			{
				Hub->Planes[Seat] = Real;
			}
			else
			{
				Hub->Planes.RemoveAt(Seat);
			}
		}
	}
	Super::EndPlay(Reason);
}

bool AGroundGunner::IsPlaying() const
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	return Hub && Hub->Phase == EMissionPhase::Playing;
}

void AGroundGunner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	if (IsValid(Real))
	{
		SetActorLocationAndRotation(Real->GetActorLocation(), Real->GetActorRotation());
	}
	else if (bShowOnly)
	{
		Circle(Dt);
	}
	for (float& Left : Cooling)
	{
		Left = FMath::Max(Left - Dt, 0.f);
	}
	DangerFor -= Dt;
	if (!bShowOnly)
	{
		StepFlares(Dt);
		if (!bQuiet)
		{
			CoverSquad(Dt);
		}
	}
	StepRounds(Dt);
	DrawRounds();
}

void AGroundGunner::Circle(float Dt)
{
	constexpr double Radius = 125000.0, FlySpeed = 9000.0, Height = 100000.0;
	CircleAngle = FMath::Fmod(CircleAngle - FlySpeed / Radius * Dt, UE_DOUBLE_TWO_PI);
	const FVector Where = Listener + FVector(FMath::Cos(CircleAngle) * Radius, FMath::Sin(CircleAngle) * Radius, Height);
	SetActorLocationAndRotation(Where, FRotator(1.5, FMath::RadiansToDegrees(CircleAngle) - 90.0, -13.0));
}

void AGroundGunner::ShowRound(const FGunRound& Shot)
{
	if (Rounds.Num() >= GroundGunnerLocal::MaxDrawn)
	{
		return;
	}
	FRound& Round = Rounds.AddDefaulted_GetRef();
	Round.Gun = FMath::Clamp(static_cast<int32>(Shot.Weapon), 0, 2);
	Round.From = Shot.From;
	Round.To = Shot.To;
	Round.Flight = FMath::Max(static_cast<float>(FVector::Dist(Shot.From, Shot.To)) / GroundGunnerLocal::Specs[Round.Gun].Speed, 0.1f);
	Round.bFired = Round.bShown = true;
}

void AGroundGunner::NoteStrike(int32 Gun)
{
	Gun = FMath::Clamp(Gun, 0, 2);
	LastGun = Gun;
	Cooling[Gun] = GroundGunnerLocal::Specs[Gun].Cooldown;
}

// ---- Strikes

double AGroundGunner::NearestFriend(const FVector& Where) const
{
	double Nearest = UE_DOUBLE_BIG_NUMBER;
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (Hub && Hub->Force)
	{
		for (const ETeam Team : {ETeam::Friendly, ETeam::Civilian})
		{
			TArray<AUnitBase*> Units;
			Hub->Force->GetUnits(Team, Units);
			for (const AUnitBase* Unit : Units)
			{
				if (Unit)
				{
					Nearest = FMath::Min(Nearest, FVector::Dist(Unit->GetActorLocation(), Where));
				}
			}
		}
	}
	return Nearest;
}

EStrikeAnswer AGroundGunner::AskStrike(int32 Gun, const FVector& Where)
{
	Gun = FMath::Clamp(Gun, 0, 2);
	const GroundGunnerLocal::FGunSpec& Spec = GroundGunnerLocal::Specs[Gun];
	if (!IsPlaying())
	{
		return EStrikeAnswer::NotNow;
	}
	if (Cooling[Gun] > 0.f)
	{
		return EStrikeAnswer::Busy;
	}
	const bool bInsists = DangerFor > 0.f && DangerGun == Gun && FVector::Dist(DangerPlace, Where) < 1500.0;
	// They walk on until it lands
	const double Until = GroundGunnerLocal::AimTime + FVector::Dist(GetActorLocation(), Where) / Spec.Speed;
	if (!bInsists && NearestFriend(Where) < Spec.Radius * 1.15 + Spec.Spread + Until * GroundGunnerLocal::FriendSpeed)
	{
		DangerGun = Gun;
		DangerPlace = Where;
		DangerFor = 4.f;
		return EStrikeAnswer::DangerClose;
	}
	DangerFor = 0.f;
	Cooling[Gun] = Spec.Cooldown;
	LastGun = Gun;
	// What the player wants goes first
	CoverIn = FMath::Max(CoverIn, 6.f);
	Rounds.RemoveAll([](const FRound& Round) { return !Round.bFired && !Round.bAsked; });
	AddRounds(Gun, Where, Spec.Rounds, GroundGunnerLocal::AimTime, true, bInsists);
	UE_LOG(LogGunship, Log, TEXT("Ground: strike with gun %d, nearest friend %.0f m"), Gun, NearestFriend(Where) / 100.0);
	return EStrikeAnswer::OnItsWay;
}

void AGroundGunner::AddRounds(int32 Gun, const FVector& Where, int32 Count, float Wait, bool bAsked, bool bInsisted)
{
	const GroundGunnerLocal::FGunSpec& Spec = GroundGunnerLocal::Specs[Gun];
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FRound& Round = Rounds.AddDefaulted_GetRef();
		Round.Gun = Gun;
		Round.bAsked = bAsked;
		Round.bInsisted = bInsisted;
		Round.Wait = Wait + Index * Spec.Interval;
		const double Angle = FMath::FRand() * UE_DOUBLE_TWO_PI;
		const double Off = FMath::Sqrt(FMath::FRand()) * Spec.Spread;
		Round.To = Where + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * Off;
		// Onto whatever is there. From straight above, or half of all strikes would end on the roof in front
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Round.To + FVector(0, 0, 400), Round.To - FVector(0, 0, 2000), ECC_Visibility) && !Hit.bStartPenetrating)
		{
			Round.To = Hit.ImpactPoint;
		}
	}
}

void AGroundGunner::StepRounds(float Dt)
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	// Collected first: a blast can end the mission and more
	TArray<FBlast, TInlineAllocator<8>> Blasts;
	for (int32 Index = Rounds.Num() - 1; Index >= 0; --Index)
	{
		FRound& Round = Rounds[Index];
		const GroundGunnerLocal::FGunSpec& Spec = GroundGunnerLocal::Specs[Round.Gun];
		if (!Round.bFired)
		{
			Round.Wait -= Dt;
			if (Round.Wait > 0.f)
			{
				continue;
			}
			if (!IsPlaying())
			{
				Rounds.RemoveAt(Index);
				continue;
			}
			// Somebody walked in since
			if (!Round.bInsisted && NearestFriend(Round.To) < Spec.Radius * 1.15)
			{
				if (Round.bAsked && Spec.Rounds == 1)
				{
					// Nothing was fired: do not let the player wait for it
					Cooling[Round.Gun] = FMath::Min(Cooling[Round.Gun], 3.f);
				}
				++HeldBack;
				Rounds.RemoveAt(Index);
				continue;
			}
			Round.bFired = true;
			Round.From = GetActorLocation() + GetActorRotation().RotateVector(FVector(100, -400, -90));
			Round.Flight = FMath::Max(static_cast<float>(FVector::Dist(Round.From, Round.To)) / Spec.Speed, 0.1f);
			if (Hub)
			{
				Hub->OnShot.Broadcast(static_cast<EGunWeapon>(Round.Gun), Round.From);
				// So that guests see it come down
				FGunRound Sent;
				Sent.From = Round.From;
				Sent.To = Round.To;
				Sent.Weapon = static_cast<EGunWeapon>(Round.Gun);
				Sent.bBurstAtTo = true;
				Hub->OnRound.Broadcast(Sent);
			}
			continue;
		}
		Round.Age += Dt;
		if (Round.Age >= Round.Flight)
		{
			if (Round.bShown)
			{
				Rounds.RemoveAt(Index);
				continue;
			}
			FBlast& Blast = Blasts.AddDefaulted_GetRef();
			Blast.Location = Round.To;
			Blast.Radius = Spec.Radius;
			Blast.Damage = Spec.Damage;
			Blast.Weapon = static_cast<EGunWeapon>(Round.Gun);
			Blast.Team = ETeam::Friendly;
			Rounds.RemoveAt(Index);
		}
	}
	if (Hub)
	{
		for (const FBlast& Blast : Blasts)
		{
			Hub->Explode(Blast);
		}
	}
}

void AGroundGunner::DrawRounds()
{
	int32 Used = 0;
	for (const FRound& Round : Rounds)
	{
		if (Round.bFired && Used < Places.Num())
		{
			const GroundGunnerLocal::FGunSpec& Spec = GroundGunnerLocal::Specs[Round.Gun];
			const FVector At = FMath::Lerp(Round.From, Round.To, static_cast<double>(Round.Age / Round.Flight));
			Places[Used++] = FTransform((Round.To - Round.From).ToOrientationQuat(), At, FVector(Spec.Width * 14.0, Spec.Width, Spec.Width) * 0.01);
		}
	}
	for (int32 Index = Used; Index < Places.Num(); ++Index)
	{
		Places[Index] = FTransform(FQuat::Identity, GetActorLocation(), FVector(0.0001));
	}
	Tracers->BatchUpdateInstancesTransforms(0, Places, true, true, true);
}

void AGroundGunner::CoverSquad(float Dt)
{
	CoverIn -= Dt;
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (CoverIn > 0.f || !IsPlaying() || !Hub->Force)
	{
		return;
	}
	CoverIn = FMath::FRandRange(4.5f, 7.f);
	TArray<AUnitBase*> Units;
	Hub->Force->GetUnits(ETeam::Hostile, Units);
	AUnitBase* Best = nullptr;
	double BestScore = GroundGunnerLocal::CoverRange;
	int32 Gun = 0;
	for (AUnitBase* Unit : Units)
	{
		if (!Unit || !Unit->IsAlive())
		{
			continue;
		}
		const FVector Place = Unit->GetActorLocation();
		const bool bVehicle = Unit->Kind == EUnitKind::Technical || Unit->Kind == EUnitKind::Truck || Unit->Kind == EUnitKind::Armor || Unit->Kind == EUnitKind::Dinghy;
		const GroundGunnerLocal::FGunSpec& Spec = GroundGunnerLocal::Specs[bVehicle ? 1 : 0];
		// Close ones are the player's. It leads nobody, so it stays well away from the squad
		if (NearestFriend(Place) < Spec.Radius * 1.5 + Spec.Spread + 2200.0)
		{
			continue;
		}
		// What only the plane can deal with comes first
		const double Away = FVector::Dist2D(Place, Listener);
		// Missile teams first and wherever they are: nobody on the ground can stop them, and the flares run out
		const double Score = Unit->Kind == EUnitKind::MissileTeam ? Away * 0.01 - 20000.0 : Away - (bVehicle ? 9000.0 : Unit->Kind == EUnitKind::Rocketeer ? 12000.0 : 0.0);
		if (Score < BestScore)
		{
			Best = Unit;
			BestScore = Score;
			Gun = bVehicle ? 1 : 0;
		}
	}
	if (Best)
	{
		LastGun = Gun;
		AddRounds(Gun, Best->GetActorLocation() + FVector(0, 0, 100), Gun == 0 ? 20 : 3, 0.3f, false);
	}
}

float AGroundGunner::GetReady(int32 Gun) const
{
	return Gun >= 0 && Gun < 3 ? 1.f - Cooling[Gun] / GroundGunnerLocal::Specs[Gun].Cooldown : 0.f;
}

float AGroundGunner::GetTimeToImpact() const
{
	float Soonest = -1.f;
	for (const FRound& Round : Rounds)
	{
		if (Round.bAsked)
		{
			const float Flight = Round.bFired ? Round.Flight - Round.Age
				: Round.Wait + static_cast<float>(FVector::Dist(GetActorLocation(), Round.To)) / GroundGunnerLocal::Specs[Round.Gun].Speed;
			Soonest = Soonest < 0.f ? Flight : FMath::Min(Soonest, Flight);
		}
	}
	return Soonest;
}

// ---- For the log

void AGroundGunner::HandleKill(AUnitBase* Unit, const FBlast& Cause)
{
	if (Unit && Unit->Team == ETeam::Friendly)
	{
		UE_LOG(LogGunship, Log, TEXT("Ground: squad member down, weapon %d of team %d, radius %.0f, %.1f m from it, %d rounds held back so far"), static_cast<int32>(Cause.Weapon), static_cast<int32>(Cause.Team), Cause.Radius, FVector::Dist(Cause.Location, Unit->GetActorLocation()) / 100.0, HeldBack);
	}
}

// ---- Missiles

void AGroundGunner::HandleMissile(const FVector& From)
{
	MissileFor = 8.f;
	if (FlareIn < 0.f)
	{
		FlareIn = FMath::FRandRange(1.4f, 2.4f);
	}
}

void AGroundGunner::StepFlares(float Dt)
{
	FlaresFor -= Dt;
	MissileFor -= Dt;
	if (FlareIn >= 0.f)
	{
		FlareIn -= Dt;
		// One set of flares is good for all missiles in the air
		if (FlareIn < 0.f && Flares > 0 && FlaresFor <= 1.f)
		{
			--Flares;
			FlaresFor = GroundGunnerLocal::FlareTime;
			MissileFor = 0.f;
			if (UGunshipHub* Hub = UGunshipHub::Get(this))
			{
				Hub->OnFlares.Broadcast();
			}
		}
	}
	if (Flares < GroundGunnerLocal::FullFlares)
	{
		FlareRecharge += Dt;
		if (FlareRecharge >= GroundGunnerLocal::FlareRechargeTime)
		{
			FlareRecharge = 0.f;
			++Flares;
		}
	}
}

// ---- Passed on to the plane

FSensorView AGroundGunner::GetView() const
{
	FSensorView View = IsValid(Real) ? Real->GetView() : FSensorView();
	View.Vision = Vision;
	View.Weapon = static_cast<EGunWeapon>(LastGun);
	View.Aim = Listener;
	View.Zoom = 0.f;
	View.Flares = Flares;
	View.bMissileComing = MissileFor > 0.f;
	for (int32 Gun = 0; Gun < 3; ++Gun)
	{
		View.Ready[Gun] = GetReady(Gun);
	}
	return View;
}

void AGroundGunner::SetOrbitCenter(const FVector& Center)
{
	if (IsValid(Real))
	{
		Real->SetOrbitCenter(Center);
	}
}

void AGroundGunner::SetInControl(bool bOn)
{
	if (IsValid(Real))
	{
		Real->SetInControl(bOn);
	}
}

void AGroundGunner::SetVision(EVision New)
{
	Vision = New;
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnVision.Broadcast(New);
	}
}

void AGroundGunner::TakeMissileHit()
{
	MissileFor = 0.f;
	if (IsValid(Real))
	{
		Real->TakeMissileHit();
	}
}

bool AGroundGunner::AreFlaresOut() const
{
	return FlaresFor > 0.f || (IsValid(Real) && Real->AreFlaresOut());
}
