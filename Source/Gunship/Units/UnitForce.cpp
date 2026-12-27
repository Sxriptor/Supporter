#include "Units/UnitForce.h"

#include "Drive/BoatUnit.h"
#include "Drive/VanUnit.h"
#include "Air/AirFlight.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Gunship.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "Shared/LowPoly.h"
#include "Units/GroundUnit.h"
#include "Units/PickupUnit.h"
#include "Units/SoldierUnit.h"
#include "Units/UnitModels.h"
#include "Units/VehicleUnit.h"
#include "Units/DinghyUnit.h"

namespace UnitForceLimits
{
	static constexpr int32 MaxAlive = 70;
	/** Keeps room for the squad. */
	static constexpr int32 MaxOthers = 62;
	static constexpr int32 MaxBodies = 36;
	static constexpr int32 PathsPerTick = 2;
	static constexpr int32 MaxFlyers = 16;
	static constexpr int32 SmokeBits = 220;
	static constexpr int32 FireBits = 120;
	/** How far the squad's launcher reaches. */
	static constexpr float AirRange = 170000.f;
}

AUnitForce::AUnitForce()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Base")));
}

UInstancedStaticMeshComponent* AUnitForce::MakeBits(UStaticMesh* Mesh, int32 Count, float Warmth, FBitPool& Pool)
{
	UInstancedStaticMeshComponent* Made = NewObject<UInstancedStaticMeshComponent>(this);
	Made->SetStaticMesh(Mesh);
	Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Made->SetGenerateOverlapEvents(false);
	Made->SetCanEverAffectNavigation(false);
	Made->SetCastShadow(false);
	Made->SetupAttachment(GetRootComponent());
	Heat::Set(Made, Warmth);
	Made->RegisterComponent();
	TArray<FTransform> Places;
	Places.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.001)), Count);
	Made->AddInstances(Places, false);
	Made->SetVisibility(false);
	Pool.Bits.SetNum(Count);
	return Made;
}

void AUnitForce::BeginPlay()
{
	Super::BeginPlay();
	Random.Initialize(FMath::Rand());
	bGuest = UGunshipHub::IsGuest(this);
	SmokeMesh = MakeBits(UnitModels::SmokeBit(), UnitForceLimits::SmokeBits, 0.35f, Smoke);
	FireMesh = MakeBits(UnitModels::FireBit(), UnitForceLimits::FireBits, 1.f, Fire);
	if (UGunshipHub* Hub = GetHub())
	{
		Hub->Force = this;
		if (bGuest)
		{
			// Those that came before us
			for (TActorIterator<AGroundUnit> It(GetWorld()); It; ++It)
			{
				if (It->HasActorBegunPlay())
				{
					Adopt(**It);
				}
			}
		}
		else
		{
			Hub->OnBlast.AddUObject(this, &AUnitForce::HandleBlast);
		}
	}
}

void AUnitForce::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGunshipHub* Hub = GetHub())
	{
		Hub->OnBlast.RemoveAll(this);
		if (Hub->Force == this)
		{
			Hub->Force = nullptr;
		}
	}
	Super::EndPlay(Reason);
}

UGunshipHub* AUnitForce::GetHub() const
{
	return UGunshipHub::Get(this);
}

APlaceBase* AUnitForce::FindPlace() const
{
	const UGunshipHub* Hub = GetHub();
	APlaceBase* Place = Hub ? Hub->Place.Get() : nullptr;
	return IsValid(Place) && Place->IsReady() ? Place : nullptr;
}

APlaneBase* AUnitForce::FindPlane() const
{
	const UGunshipHub* Hub = GetHub();
	APlaneBase* Plane = Hub ? Hub->Plane.Get() : nullptr;
	return IsValid(Plane) ? Plane : nullptr;
}

double AUnitForce::Ground(const FVector& Near) const
{
	if (const APlaceBase* Place = FindPlace())
	{
		const float Z = Place->GroundZ(Near.X, Near.Y);
		if (FMath::IsFinite(Z) && FMath::Abs(Z) < 1000000.f)
		{
			return Z;
		}
	}
	return Near.Z;
}

bool AUnitForce::IsOpen(const FVector& Where) const
{
	const APlaceBase* Place = FindPlace();
	return !Place || Place->IsOpen(Where);
}

float AUnitForce::GetDanger() const
{
	const UGunshipSettings* Settings = UGunshipSettings::Get(this);
	const int32 Difficulty = Settings ? Settings->Difficulty : 1;
	return Difficulty <= 0 ? 0.6f : Difficulty == 1 ? 1.f : 1.45f;
}

// ---------------------------------------------------------------- making and counting

int32 AUnitForce::CountAlive(ETeam Team) const
{
	int32 Count = 0;
	for (const AGroundUnit* Unit : Units)
	{
		// The pick-up is nobody's soldier
		if (IsValid(Unit) && Unit->Team == Team && Unit->IsAlive() && Unit->Kind != EUnitKind::Helicopter)
		{
			++Count;
		}
	}
	return Count;
}

void AUnitForce::GetUnits(ETeam Team, TArray<AUnitBase*>& Out) const
{
	Out.Reset();
	for (AGroundUnit* Unit : Units)
	{
		if (IsValid(Unit) && Unit->Team == Team && Unit->IsAlive() && Unit->Kind != EUnitKind::Helicopter)
		{
			Out.Add(Unit);
		}
	}
}

bool AUnitForce::HasRoom(ETeam Team) const
{
	const int32 Others = CountAlive(ETeam::Hostile) + CountAlive(ETeam::Civilian);
	if (Team != ETeam::Friendly && Others >= UnitForceLimits::MaxOthers)
	{
		return false;
	}
	return Others + CountAlive(ETeam::Friendly) < UnitForceLimits::MaxAlive;
}

bool AUnitForce::FindSpawnPoint(const FVector& Where, FVector& Out)
{
	Out = Where;
	const APlaceBase* Place = FindPlace();
	if (!Place)
	{
		return true;
	}
	if (!Place->IsOpen(Where) && !Place->FindOpenPoint(Where, 0.f, 1500.f, Random, Out) && !Place->FindOpenPoint(Where, 0.f, 6000.f, Random, Out))
	{
		return false;
	}
	Out.Z = Ground(FVector(Out.X, Out.Y, Where.Z));
	return true;
}

AGroundUnit* AUnitForce::Spawn(UClass* Class, EUnitKind Kind, ETeam Team, const FVector& Where)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Newcomers look at the middle of the town
	const FRotator Turn(0.0, (-Where).ToOrientationRotator().Yaw, 0.0);
	AGroundUnit* Unit = World->SpawnActor<AGroundUnit>(Class, Where, Turn, Params);
	if (Unit)
	{
		Unit->Setup(*this, Kind, Team, NextNumber++);
		Units.Add(Unit);
	}
	return Unit;
}

AUnitBase* AUnitForce::SpawnUnit(EUnitKind Kind, ETeam Team, const FVector& Where)
{
	if (Kind == EUnitKind::Dinghy)
	{
		const APlaceBase* Place = FindPlace();
		if (Team != ETeam::Hostile || !Place || !HasRoom(Team) || !GetHub() || GetHub()->bZombies) return nullptr;
		double Z;
		if (!ADinghyUnit::CanFloat(*Place,Where,(-Where).Rotation().Yaw,Z)) return nullptr;
		return Spawn(ADinghyUnit::StaticClass(), Kind, Team, FVector(Where.X,Where.Y,Z));
	}
	if (Team == ETeam::Hostile && GetHub() && GetHub()->bZombies) Kind = EUnitKind::Rifleman;
	if (Kind == EUnitKind::Helicopter)
	{
		CallPickup(Where);
		return Pickup;
	}
	if (Kind == EUnitKind::Truck)
	{
		return SpawnTruck(Where, FVector::ZeroVector, 5);
	}
	FVector Point;
	if (!HasRoom(Team) || !FindSpawnPoint(Where, Point))
	{
		return nullptr;
	}
	const bool bVehicle = Kind == EUnitKind::Technical || Kind == EUnitKind::Armor;
	return Spawn(bVehicle ? AVehicleUnit::StaticClass() : ASoldierUnit::StaticClass(), Kind, Team, Point);
}

AUnitBase* AUnitForce::SpawnTruck(const FVector& Where, const FVector& Target, int32 Riders)
{
	if (GetHub() && GetHub()->bZombies) return nullptr;
	FVector Point;
	if (!HasRoom(ETeam::Hostile) || !FindSpawnPoint(Where, Point))
	{
		return nullptr;
	}
	AVehicleUnit* Truck = Cast<AVehicleUnit>(Spawn(AVehicleUnit::StaticClass(), EUnitKind::Truck, ETeam::Hostile, Point));
	if (Truck)
	{
		Truck->LoadRiders(Target, Riders);
	}
	return Truck;
}

AVanUnit* AUnitForce::SpawnVan(const FVector& Where)
{
	return Cast<AVanUnit>(Spawn(AVanUnit::StaticClass(), EUnitKind::Truck, ETeam::Friendly, Where));
}

ABoatUnit* AUnitForce::SpawnBoat(const FVector& Where)
{
	return Cast<ABoatUnit>(Spawn(ABoatUnit::StaticClass(), EUnitKind::Dinghy, ETeam::Friendly, Where));
}

void AUnitForce::CallPickup(const FVector& Where)
{
	if (IsValid(Pickup) && !Pickup->IsGone())
	{
		return;
	}
	const APlaceBase* Place = FindPlace();
	const float Extent = Place ? Place->GetExtent() : 80000.f;
	// From the side of the town that is nearest to the landing place
	FVector Out = Where.GetSafeNormal2D();
	if (Out.IsNearlyZero())
	{
		Out = FVector::ForwardVector;
	}
	FVector Land = Where;
	Land.Z = Ground(Where);
	const FVector Start = Land + Out * FMath::Clamp(Extent, 50000.f, 110000.f) + FVector(0, 0, 9000);
	Pickup = Cast<APickupUnit>(Spawn(APickupUnit::StaticClass(), EUnitKind::Helicopter, ETeam::Friendly, Start));
	if (Pickup)
	{
		Pickup->FlyTo(Land);
	}
}

void AUnitForce::ClearAll()
{
	if (UGunshipHub* AirHub = UGunshipHub::Get(this)) AirHub->OnClearAir.Broadcast();
	const TArray<TObjectPtr<AGroundUnit>> Old = MoveTemp(Units);
	Units.Reset();
	Pickup = nullptr;
	for (AGroundUnit* Unit : Old)
	{
		if (IsValid(Unit))
		{
			// The loop in Tick may still hold it
			Unit->Retire();
			Unit->Destroy();
		}
	}
	for (const FFlyer& Flyer : Flyers)
	{
		FreeFlyerMesh(Flyer.Mesh);
	}
	Flyers.Reset();
	Wishes.Reset();
	LateBlasts.Reset();
	for (FBitPool* Pool : {&Smoke, &Fire})
	{
		for (FBit& Bit : Pool->Bits)
		{
			Bit.Life = 0.f;
		}
	}
}

void AUnitForce::Adopt(AGroundUnit& Unit)
{
	if (!Units.Contains(&Unit))
	{
		Units.Add(&Unit);
		Unit.Adopt(*this);
	}
}

// ---------------------------------------------------------------- every frame

void AUnitForce::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);

	StepPaths();
	MeasureIn -= Dt;
	if (MeasureIn <= 0.f)
	{
		MeasureIn = 0.5f;
		if (!bGuest)
		{
			MeasureSquad();
			TidyBodies();
		}
	}

	// A copy: units spawn others, and a kill can make the mission clear everything
	const TArray<TObjectPtr<AGroundUnit>> Now = Units;
	for (AGroundUnit* Unit : Now)
	{
		if (IsValid(Unit))
		{
			Unit->Step(Dt);
		}
	}
	for (int32 Index = Units.Num() - 1; Index >= 0; --Index)
	{
		AGroundUnit* Unit = Units[Index];
		if (!IsValid(Unit) || Unit->IsGone())
		{
			Units.RemoveAt(Index);
			// A guest waits until the host takes it away
			if (IsValid(Unit) && !bGuest)
			{
				Unit->Destroy();
			}
		}
	}

	if (!bGuest)
	{
		StepAirDefence(Dt);
	}
	StepFlyers(Dt);
	StepBlasts(Dt);
	StepBits(Smoke, SmokeMesh, Dt);
	StepBits(Fire, FireMesh, Dt);
}

void AUnitForce::HandleBlast(const FBlast& Blast)
{
	const TArray<TObjectPtr<AGroundUnit>> Now = Units;
	for (AGroundUnit* Unit : Now)
	{
		if (IsValid(Unit))
		{
			Unit->TakeBlast(Blast);
		}
	}
}

void AUnitForce::MeasureSquad()
{
	float Sum = 0.f;
	int32 Count = 0;
	for (AGroundUnit* Unit : Units)
	{
		const ASoldierUnit* Soldier = IsValid(Unit) && Unit->Team == ETeam::Friendly && Unit->IsTarget() ? Cast<ASoldierUnit>(Unit) : nullptr;
		if (Soldier && Soldier->HasOrder())
		{
			Sum += Soldier->GetWayLeft();
			++Count;
		}
	}
	SquadWay = Count > 0 ? Sum / Count : 0.f;
}

void AUnitForce::TidyBodies()
{
	int32 Bodies = 0;
	AGroundUnit* Oldest = nullptr;
	for (AGroundUnit* Unit : Units)
	{
		if (IsValid(Unit) && !Unit->IsAlive() && !Unit->IsGone())
		{
			++Bodies;
			if (!Oldest || Unit->GetDeadTime() > Oldest->GetDeadTime())
			{
				Oldest = Unit;
			}
		}
	}
	if (Bodies > UnitForceLimits::MaxBodies && Oldest)
	{
		Oldest->Retire();
	}
}

// ---------------------------------------------------------------- paths and sight

void AUnitForce::AskPath(AGroundUnit& Unit, const FVector& To, bool bRoads)
{
	for (FPathWish& Wish : Wishes)
	{
		if (Wish.Unit.Get() == &Unit)
		{
			Wish.To = To;
			Wish.bRoads = bRoads;
			return;
		}
	}
	FPathWish& Wish = Wishes.AddDefaulted_GetRef();
	Wish.Unit = &Unit;
	Wish.To = To;
	Wish.bRoads = bRoads;
}

void AUnitForce::StepPaths()
{
	int32 Left = UnitForceLimits::PathsPerTick;
	const APlaceBase* Place = FindPlace();
	while (Left > 0 && Wishes.Num() > 0)
	{
		const FPathWish Wish = Wishes[0];
		Wishes.RemoveAt(0);
		AGroundUnit* Unit = Wish.Unit.Get();
		if (!Unit || !Unit->IsAlive())
		{
			continue;
		}
		--Left;
		TArray<FVector> Points;
		bool bFound = true;
		if (Place)
		{
			bFound = Place->FindPath(Unit->GetActorLocation(), Wish.To, Points, Wish.bRoads);
		}
		else
		{
			Points.Add(Wish.To);
		}
		Unit->GivePath(bFound, Points);
	}
}

AGroundUnit* AUnitForce::FindEnemy(const AGroundUnit& Of, float& OutDistance) const
{
	OutDistance = UE_BIG_NUMBER;
	if (Of.Team == ETeam::Civilian)
	{
		return nullptr;
	}
	const ETeam Enemy = Of.Team == ETeam::Friendly ? ETeam::Hostile : ETeam::Friendly;
	const FVector Here = Of.GetActorLocation();
	double Best = TNumericLimits<double>::Max();
	AGroundUnit* Found = nullptr;
	for (AGroundUnit* Unit : Units)
	{
		if (IsValid(Unit) && Unit->Team == Enemy && Unit->IsTarget())
		{
			const double Squared = FVector::DistSquared(Unit->GetActorLocation(), Here);
			if (Squared < Best)
			{
				Best = Squared;
				Found = Unit;
			}
		}
	}
	if (Found)
	{
		OutDistance = static_cast<float>(FMath::Sqrt(Best));
	}
	return Found;
}

bool AUnitForce::CanSee(const FVector& From, const FVector& To, const AActor* Ignored) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(GunshipUnitSight), false, Ignored);
	FHitResult Hit;
	return !World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params) || Cast<AUnitBase>(Hit.GetActor()) != nullptr;
}

FVector AUnitForce::GetPush(const AGroundUnit& Unit, float Room) const
{
	FVector Push = FVector::ZeroVector;
	const FVector Here = Unit.GetActorLocation();
	for (const AGroundUnit* Other : Units)
	{
		if (Other == &Unit || !IsValid(Other) || !Other->IsTarget())
		{
			continue;
		}
		FVector Away = Here - Other->GetActorLocation();
		Away.Z = 0.0;
		const double Distance = Away.Size();
		if (Distance < Room)
		{
			// Two in the same spot part in some direction
			const FVector Side = Distance > 1.0 ? Away / Distance : FRotator(0.0, Unit.GetNumber() * 77.0, 0.0).Vector();
			Push += Side * ((1.0 - Distance / Room) * 180.0);
		}
	}
	return Push.GetClampedToMaxSize(200.0);
}

bool AUnitForce::IsBlocked(const AGroundUnit& Vehicle, const FVector& Ahead) const
{
	for (const AGroundUnit* Other : Units)
	{
		// The older one goes first, so two never wait for each other
		if (IsValid(Other) && Other->IsAlive() && Other->GetNumber() < Vehicle.GetNumber() && Other->IsA<AVehicleUnit>())
		{
			const FVector Way = Other->GetActorLocation() - Vehicle.GetActorLocation();
			if (Way.SizeSquared2D() < FMath::Square(1100.0) && FVector::DotProduct(Way.GetSafeNormal2D(), Ahead) > 0.7)
			{
				return true;
			}
		}
	}
	return false;
}

bool AUnitForce::FindAttackSpot(const AGroundUnit& Unit, const FVector& Enemy, float MinRange, float MaxRange, FVector& Out)
{
	const FVector Here = Unit.GetActorLocation();
	const FVector FromEnemy = (Here - Enemy).GetSafeNormal2D();
	const double Middle = FromEnemy.IsNearlyZero() ? Roll(0.f, 360.f) : FromEnemy.ToOrientationRotator().Yaw;
	double Best = -1000000.0;
	bool bFound = false;
	for (int32 Try = 0; Try < 7; ++Try)
	{
		// Wide, so that they come from more than one side
		FVector Spot = Enemy + FRotator(0.0, Middle + Roll(-75.f, 75.f), 0.0).Vector() * Roll(MinRange, MaxRange);
		if (!IsOpen(Spot))
		{
			continue;
		}
		Spot.Z = Ground(FVector(Spot.X, Spot.Y, Enemy.Z));
		double Score = Roll(0.f, 1.f) - FVector::DistXY(Here, Spot) / 8000.0;
		int32 Walls = 0;
		for (int32 Side = 0; Side < 6; ++Side)
		{
			if (!IsOpen(Spot + FRotator(0.0, Side * 60.0, 0.0).Vector() * 350.0))
			{
				++Walls;
			}
		}
		Score += 0.6 * FMath::Min(Walls, 3);
		for (const AGroundUnit* Other : Units)
		{
			if (Other != &Unit && IsValid(Other) && Other->Team == Unit.Team && Other->IsAlive() && FVector::DistXY(Other->GetActorLocation(), Spot) < 900.0)
			{
				Score -= 0.8;
			}
		}
		// The trace costs most, so only for spots that could still win
		if (Score + 2.5 > Best && CanSee(Spot + FVector(0, 0, 170), Enemy + FVector(0, 0, 150), &Unit))
		{
			Score += 2.5;
		}
		if (Score > Best)
		{
			Best = Score;
			Out = Spot;
			bFound = true;
		}
	}
	return bFound;
}

// ---------------------------------------------------------------- things that fly

void AUnitForce::FireBullet(AGroundUnit& Shooter, const FVector& Muzzle, AGroundUnit& Victim, float Chance, float Damage)
{
	const ETeam From = Shooter.Team;
	const FVector Chest = Victim.GetChest();
	const float Distance = static_cast<float>(FVector::Dist(Muzzle, Chest));
	Chance *= Victim.GetExposure() * FMath::Clamp(6000.f / FMath::Max(Distance, 1.f), 0.5f, 1.6f);
	if (Victim.Team == ETeam::Friendly)
	{
		Chance *= GetDanger();
	}
	const bool bHit = Random.FRand() < Chance;
	FVector End = Chest;
	if (!bHit)
	{
		// Past them, into the ground or a wall behind
		End += Random.VRand() * Roll(60.f, 260.f);
		End += (End - Muzzle).GetSafeNormal() * Roll(200.f, 2500.f);
		End.Z = FMath::Max(End.Z, Ground(End));
		Victim.NearMiss();
	}
	if (UGunshipHub* Hub = GetHub())
	{
		Hub->OnGroundShot.Broadcast(Muzzle, End, From);
	}
	if (bHit)
	{
		FBlast Cause;
		Cause.Location = Chest;
		Cause.Radius = 1.f;
		Cause.Damage = Damage;
		Cause.Weapon = EGunWeapon::Ground;
		Cause.Team = From;
		Victim.Hurt(Damage, Cause);
	}
}

int32 AUnitForce::TakeFlyerMesh(bool bMissile)
{
	int32 Free = INDEX_NONE;
	for (int32 Index = 0; Index < FlyerMeshes.Num(); ++Index)
	{
		if (FlyerMeshes[Index] && !FlyerMeshes[Index]->GetVisibleFlag())
		{
			Free = Index;
			break;
		}
	}
	if (Free == INDEX_NONE)
	{
		if (FlyerMeshes.Num() >= UnitForceLimits::MaxFlyers)
		{
			return INDEX_NONE;
		}
		UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(this);
		Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Made->SetGenerateOverlapEvents(false);
		Made->SetCanEverAffectNavigation(false);
		Made->SetCastShadow(false);
		Made->SetupAttachment(GetRootComponent());
		Heat::Set(Made, 1.f);
		Made->RegisterComponent();
		Free = FlyerMeshes.Add(Made);
	}
	FlyerMeshes[Free]->SetStaticMesh(bMissile ? UnitModels::Missile() : UnitModels::Rocket());
	FlyerMeshes[Free]->SetVisibility(true);
	return Free;
}

void AUnitForce::FreeFlyerMesh(int32 Index)
{
	if (FlyerMeshes.IsValidIndex(Index) && FlyerMeshes[Index])
	{
		FlyerMeshes[Index]->SetVisibility(false);
	}
}

void AUnitForce::FireRocket(AGroundUnit& Shooter, const FVector& From, const FVector& To, float FlySpeed)
{
	AddRocket(&Shooter, Shooter.Team, From, To, FlySpeed);
	if (UGunshipHub* Hub = GetHub())
	{
		Hub->OnRocket.Broadcast(From, To, FlySpeed);
	}
}

bool AUnitForce::IsNearSquad(const FVector& Where, float Distance) const
{
	for (const AGroundUnit* Unit : Units)
	{
		if (IsValid(Unit) && Unit->Team == ETeam::Friendly && Unit->IsAlive() && FVector::Dist(Unit->GetActorLocation(), Where) < Distance)
		{
			return true;
		}
	}
	return false;
}

void AUnitForce::AddRocket(AActor* Shooter, ETeam Team, const FVector& From, const FVector& To, float FlySpeed)
{
	FFlyer& Flyer = Flyers.AddDefaulted_GetRef();
	Flyer.Mesh = TakeFlyerMesh(false);
	Flyer.At = From;
	Flyer.Velocity = (To - From).GetSafeNormal() * FlySpeed;
	Flyer.End = To;
	Flyer.Life = static_cast<float>(FVector::Dist(From, To)) / FMath::Max(FlySpeed, 1.f);
	Flyer.Team = Team;
	Flyer.Shooter = Shooter;
	if (Flyer.Mesh != INDEX_NONE)
	{
		FlyerMeshes[Flyer.Mesh]->SetWorldLocationAndRotation(Flyer.At, Flyer.Velocity.ToOrientationQuat());
	}
	PuffSmoke(From - Flyer.Velocity.GetSafeNormal() * 120.0, FVector(0, 0, 60), 1.6f, 1.6f);
}

void AUnitForce::ShowRocket(const FVector& From, const FVector& To, float Speed)
{
	AddRocket(nullptr, ETeam::Hostile, From, To, Speed);
}

APlaneBase* AUnitForce::PickPrey()
{
	TArray<APlaneBase*, TInlineAllocator<4>> All;
	if (const UGunshipHub* Hub = GetHub())
	{
		for (APlaneBase* Plane : Hub->Planes)
		{
			if (IsValid(Plane))
			{
				All.Add(Plane);
			}
		}
	}
	return All.Num() > 1 ? All[Random.RandHelper(All.Num())] : FindPlane();
}

void AUnitForce::FireMissile(const FVector& From)
{
	APlaneBase* Plane = PickPrey();
	if (!Plane)
	{
		return;
	}
	ShowMissile(From, Plane, Plane->GetActorLocation());
	if (UGunshipHub* Hub = GetHub())
	{
		// Alone there is nothing to tell apart
		Hub->MissilePrey = Hub->Planes.Num() > 1 ? Plane : nullptr;
		Hub->OnMissile.Broadcast(From);
	}
}

void AUnitForce::ShowMissile(const FVector& From, APlaneBase* Prey, const FVector& PreyAt)
{
	const FVector To = PreyAt;
	FFlyer& Flyer = Flyers.AddDefaulted_GetRef();
	Flyer.bMissile = true;
	Flyer.Prey = Prey;
	Flyer.PreyAt = PreyAt;
	Flyer.Mesh = TakeFlyerMesh(true);
	Flyer.At = From;
	// The plane warns for distance / 220 m/s + 2 s: it has to be there before that ends
	Flyer.Life = FMath::Clamp(static_cast<float>(FVector::Dist(From, To)) / 23000.f, 4.5f, 8.f);
	Flyer.Velocity = ((To - From).GetSafeNormal() + FVector(0, 0, 0.8)).GetSafeNormal() * 9000.0;
	if (Flyer.Mesh != INDEX_NONE)
	{
		FlyerMeshes[Flyer.Mesh]->SetWorldLocationAndRotation(Flyer.At, Flyer.Velocity.ToOrientationQuat());
	}
	for (int32 Index = 0; Index < 6; ++Index)
	{
		PuffSmoke(From, Random.VRand() * 250.0, Roll(1.5f, 3.f), Roll(1.5f, 3.f));
	}
}

AAirFlight* AUnitForce::FindAircraft(const FVector& From, float Range) const
{
	AAirFlight* Found = nullptr;
	double Best = FMath::Square(static_cast<double>(Range));
	for (TActorIterator<AAirFlight> It(GetWorld()); It; ++It)
	{
		const double Squared = FVector::DistSquared(It->GetActorLocation(), From);
		if (It->bHostile && It->IsUp() && Squared < Best)
		{
			Best = Squared;
			Found = *It;
		}
	}
	return Found;
}

bool AUnitForce::CanSeeAircraft(const FVector& From, const AAirFlight& Aircraft) const
{
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, From, Aircraft.GetActorLocation(), ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(GunshipSkySight), false));
	return !bHit || Cast<AAirFlight>(Hit.GetActor()) || Cast<AUnitBase>(Hit.GetActor());
}

void AUnitForce::StepAirDefence(float Dt)
{
	AirDefenceIn -= Dt;
	AirWordIn -= Dt;
	UGunshipHub* Hub = GetHub();
	if (AirDefenceIn > 0.f || !Hub || Hub->Phase != EMissionPhase::Playing)
	{
		return;
	}
	AirDefenceIn = 0.7f;
	ASoldierUnit* Gunner = nullptr;
	for (AGroundUnit* Unit : Units)
	{
		ASoldierUnit* Man = Cast<ASoldierUnit>(Unit);
		// The hidden one is the player on foot
		if (!IsValid(Man) || Man->Team != ETeam::Friendly || !Man->IsTarget() || Man->IsHidden() || !Man->CanTakeLauncher() || (Gunner && Man->Kind != EUnitKind::Rocketeer))
		{
			continue;
		}
		const FVector Eyes = Man->GetActorLocation() + FVector(0, 0, 230);
		const AAirFlight* Aircraft = FindAircraft(Eyes, UnitForceLimits::AirRange);
		if (Aircraft && CanSeeAircraft(Eyes, *Aircraft))
		{
			Gunner = Man;
		}
	}
	if (!Gunner)
	{
		return;
	}
	Gunner->TakeLauncher();
	// A friend up there who can deal with them gets the first chance
	const bool bFighters = Hub->Planes.ContainsByPredicate([](const TObjectPtr<APlaneBase>& Plane) { return IsValid(Plane.Get()) && Plane->IsA<AAirFlight>(); });
	AirDefenceIn = Roll(9.f, 13.f) * (bFighters ? 2.f : 1.f);
	if (AirWordIn <= 0.f)
	{
		AirWordIn = 28.f;
		Hub->Radio(TEXT("squad_air_aim"));
	}
}

void AUnitForce::FireAirMissile(const FVector& From)
{
	UGunshipHub* Hub = GetHub();
	AAirFlight* Prey = FindAircraft(From, UnitForceLimits::AirRange * 1.2f);
	if (!Hub || !Prey)
	{
		return;
	}
	ShowMissile(From, Prey, Prey->GetActorLocation());
	Flyers.Last().bOurs = true;
	Flyers.Last().bMisses = Random.FRand() < (Prey->IsJet() ? 0.4f : 0.25f);
	UE_LOG(LogGunship, Log, TEXT("Squad missile at a %s, %.0f m"), Prey->IsJet() ? TEXT("jet") : TEXT("helicopter"), FVector::Dist(From, Prey->GetActorLocation()) / 100.0);
	Hub->OnSquadMissile.Broadcast(From, Prey);
	if (AirWordIn < 20.f)
	{
		AirWordIn = FMath::Max(AirWordIn, 12.f);
		Hub->Radio(TEXT("squad_air_fire"));
	}
}

void AUnitForce::FireAirBullet(AGroundUnit& Shooter, const FVector& Muzzle, AAirFlight& Victim)
{
	const FVector At = Victim.GetActorLocation();
	const bool bHit = Random.FRand() < 0.12f;
	const FVector End = bHit ? At : At + Random.VRand() * Roll(300.f, 1500.f);
	if (UGunshipHub* Hub = GetHub())
	{
		Hub->OnGroundShot.Broadcast(Muzzle, End, Shooter.Team);
		if (bHit)
		{
			Hub->SquadAirHit = GetWorld()->GetTimeSeconds();
			Victim.TakeDamage(3.f, FDamageEvent(), nullptr, &Shooter);
		}
	}
}

void AUnitForce::StepFlyers(float Dt)
{
	const UWorld* World = GetWorld();
	TArray<APlaneBase*, TInlineAllocator<4>> PlaneHits;
	for (int32 Index = Flyers.Num() - 1; Index >= 0; --Index)
	{
		FFlyer& Flyer = Flyers[Index];
		Flyer.Age += Dt;
		const FVector Old = Flyer.At;
		bool bDone = false;
		if (Flyer.bMissile)
		{
			const APlaneBase* Prey = Flyer.Prey.Get();
			if (Prey)
			{
				Flyer.PreyAt = Prey->GetActorLocation();
			}
			// A player who left takes the target along, except on a guest's screen
			const bool bLost = Prey ? Prey->AreFlaresOut() : !bGuest;
			const float Left = Flyer.Life - Flyer.Age;
			if (Flyer.bMisses && Left < 1.f && !Flyer.bAstray)
			{
				// Just past it
				Flyer.bAstray = true;
				Flyer.Velocity = (Flyer.Velocity.GetSafeNormal() + Random.VRand() * 0.35).GetSafeNormal() * Flyer.Velocity.Size();
				Flyer.Life = Flyer.Age + 2.f;
			}
			else if (Flyer.bAstray)
			{
				if (Left <= 0.f)
				{
					bDone = true;
					for (int32 Puff = 0; Puff < 5; ++Puff)
					{
						PuffFire(Flyer.At, Random.VRand() * 900.0, Roll(2.f, 5.f), 0.5f);
					}
				}
			}
			else if (bLost)
			{
				Flyer.bAstray = true;
				// Drops behind the plane and burns out
				Flyer.Velocity = (Flyer.Velocity.GetSafeNormal() + Random.VRand() * 0.7 - FVector(0, 0, 0.3)).GetSafeNormal() * Flyer.Velocity.Size();
				Flyer.Life = Flyer.Age + 3.f;
			}
			else
			{
				const FVector Way = Flyer.PreyAt - Flyer.At;
				const double Distance = Way.Size();
				// As fast as it needs to be there in time
				const double Needed = FMath::Clamp(Distance / FMath::Max(Left, 0.05f), 9000.0, 60000.0);
				Flyer.Velocity = FMath::VInterpTo(Flyer.Velocity, Way.GetSafeNormal() * Needed, Dt, 1.5f + Flyer.Age);
				if (Distance < Flyer.Velocity.Size() * Dt + 800.0 || Left <= -1.f)
				{
					bDone = true;
					AAirFlight* Struck = Flyer.bOurs ? Cast<AAirFlight>(Flyer.Prey.Get()) : nullptr;
					if (Struck && !bGuest)
					{
						if (UGunshipHub* Hub = GetHub())
						{
							Hub->SquadAirHit = GetWorld()->GetTimeSeconds();
						}
						Struck->TakeDamage(135.f, FDamageEvent(), nullptr, this);
						// Only to look at: the damage is done
						FBlast Flash;
						Flash.Location = Flyer.At;
						Flash.Radius = 700.f;
						Flash.Damage = 0.f;
						Flash.Weapon = EGunWeapon::Ground;
						Flash.Team = ETeam::Friendly;
						QueueBlast(Flash, 0.f);
					}
					else if (Flyer.Prey.IsValid() && !bGuest && !Flyer.bOurs)
					{
						PlaneHits.Add(Flyer.Prey.Get());
					}
				}
			}
		}
		Flyer.At += Flyer.Velocity * Dt;
		if (!Flyer.bMissile)
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(GunshipRocket), false, Flyer.Shooter.Get());
			for (const AGroundUnit* Unit : Units)
			{
				// Past the own people, not into their backs
				if (IsValid(Unit) && Unit->Team == Flyer.Team)
				{
					Params.AddIgnoredActor(Unit);
				}
			}
			FHitResult Hit;
			if (World && World->LineTraceSingleByChannel(Hit, Old, Flyer.At, ECC_Visibility, Params))
			{
				Flyer.At = Hit.ImpactPoint;
				bDone = true;
			}
			else if (Flyer.Age >= Flyer.Life)
			{
				Flyer.At = Flyer.End;
				bDone = true;
			}
			if (bDone)
			{
				FBlast Blast;
				Blast.Location = Flyer.At;
				Blast.Radius = 500.f;
				Blast.Damage = 80.f;
				Blast.Weapon = EGunWeapon::Ground;
				Blast.Team = Flyer.Team;
				// Not from inside this loop: the answer to a blast may change the list
				QueueBlast(Blast, 0.f);
			}
		}

		const FVector Back = -Flyer.Velocity.GetSafeNormal();
		const float Gap = Flyer.bMissile ? 1200.f : 350.f;
		Flyer.SinceSmoke += static_cast<float>(FVector::Dist(Old, Flyer.At));
		for (int32 Puff = 0; Puff < 4 && Flyer.SinceSmoke >= Gap; ++Puff)
		{
			Flyer.SinceSmoke -= Gap;
			const FVector Where = Flyer.At + Back * (Flyer.SinceSmoke + 100.f);
			PuffSmoke(Where, Random.VRand() * 60.0, Flyer.bMissile ? Roll(2.5f, 4.f) : Roll(0.5f, 0.9f), Flyer.bMissile ? 2.6f : 0.9f);
			PuffFire(Where, Back * 300.0, Flyer.bMissile ? 2.4f : 0.6f, 0.3f);
		}
		if (bDone)
		{
			FreeFlyerMesh(Flyer.Mesh);
			Flyers.RemoveAtSwap(Index);
		}
		else if (Flyer.Mesh != INDEX_NONE)
		{
			FlyerMeshes[Flyer.Mesh]->SetWorldLocationAndRotation(Flyer.At, Flyer.Velocity.ToOrientationQuat());
		}
	}
	for (APlaneBase* Plane : PlaneHits)
	{
		if (IsValid(Plane))
		{
			Plane->TakeMissileHit();
		}
	}
}

void AUnitForce::QueueBlast(const FBlast& Blast, float Delay)
{
	if (bGuest)
	{
		// The host sends the real one
		return;
	}
	FLateBlast& Late = LateBlasts.AddDefaulted_GetRef();
	Late.Blast = Blast;
	Late.In = Delay;
}

void AUnitForce::StepBlasts(float Dt)
{
	TArray<FBlast> Due;
	for (int32 Index = LateBlasts.Num() - 1; Index >= 0; --Index)
	{
		LateBlasts[Index].In -= Dt;
		if (LateBlasts[Index].In <= 0.f)
		{
			Due.Add(LateBlasts[Index].Blast);
			LateBlasts.RemoveAt(Index);
		}
	}
	UGunshipHub* Hub = GetHub();
	for (const FBlast& Blast : Due)
	{
		if (Hub)
		{
			Hub->Explode(Blast);
		}
	}
}

// ---------------------------------------------------------------- puffs

void AUnitForce::AddBit(FBitPool& Pool, const FVector& Where, const FVector& Drift, float Size, float Seconds)
{
	if (Pool.Bits.Num() == 0)
	{
		return;
	}
	FBit& Bit = Pool.Bits[Pool.Next];
	Pool.Next = (Pool.Next + 1) % Pool.Bits.Num();
	Pool.bBusy = true;
	Bit.At = Where;
	Bit.Drift = Drift;
	Bit.Age = 0.f;
	Bit.Life = Seconds;
	Bit.Size = Size;
}

void AUnitForce::StepBits(FBitPool& Pool, UInstancedStaticMeshComponent* Mesh, float Dt)
{
	if (!Pool.bBusy || !Mesh)
	{
		return;
	}
	bool bAny = false;
	FVector Living = FVector::ZeroVector;
	for (FBit& Bit : Pool.Bits)
	{
		if (Bit.Life > 0.f)
		{
			Bit.Age += Dt;
			Bit.At += Bit.Drift * Dt;
			if (Bit.Age >= Bit.Life)
			{
				Bit.Life = 0.f;
			}
			else
			{
				bAny = true;
				Living = Bit.At;
			}
		}
	}
	Pool.bBusy = bAny;
	Mesh->SetVisibility(bAny);
	if (!bAny)
	{
		return;
	}
	BitPlaces.Reset(Pool.Bits.Num());
	for (int32 Index = 0; Index < Pool.Bits.Num(); ++Index)
	{
		const FBit& Bit = Pool.Bits[Index];
		if (Bit.Life <= 0.f)
		{
			// Hidden inside a living one, which keeps the bounds small
			BitPlaces.Add(FTransform(FQuat::Identity, Living, FVector(0.001)));
			continue;
		}
		// Pops up, then shrinks: solid balls cannot fade
		const float Part = Bit.Age / Bit.Life;
		const float Size = Bit.Size * FMath::Min(1.f, 0.4f + Part * 4.f) * (1.f - Part * Part);
		BitPlaces.Add(FTransform(FRotator(0.0, Index * 47.0, Index * 31.0), Bit.At, FVector(FMath::Max(Size, 0.001f))));
	}
	Mesh->BatchUpdateInstancesTransforms(0, BitPlaces, true, true, true);
}
