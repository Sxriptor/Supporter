#include "Units/GroundUnit.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"
#include "Units/UnitForce.h"

AGroundUnit::AGroundUnit()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	// From up there all of it is in sight
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(12.f);
	Base = CreateDefaultSubobject<USceneComponent>(TEXT("Base"));
	SetRootComponent(Base);
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetupAttachment(Base);
	// Only shells and lines of sight care about it
	Box->SetCollisionObjectType(ECC_Pawn);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetGenerateOverlapEvents(false);
	Box->SetCanEverAffectNavigation(false);
}

void AGroundUnit::Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber)
{
	Force = &InForce;
	Kind = InKind;
	Team = InTeam;
	Number = InNumber;
	Identity = {InKind, InTeam, InNumber};
	Yaw = static_cast<float>(GetActorRotation().Yaw);
	// Staggered, so that a wave does not think in the same frame
	ThinkIn = Roll(0.f, 0.3f);
}

void AGroundUnit::SetBox(const FVector& HalfSize)
{
	Box->SetBoxExtent(HalfSize, false);
	Box->SetRelativeLocation(FVector(0, 0, HalfSize.Z));
}

UStaticMeshComponent* AGroundUnit::AddPart(USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Where, float Warmth, bool bShadow)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetStaticMesh(Mesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCastShadow(bShadow);
	Part->SetupAttachment(Parent);
	Part->SetRelativeLocation(Where);
	Heat::Set(Part, Warmth);
	Part->RegisterComponent();
	return Part;
}

float AGroundUnit::Roll(float Min, float Max) const
{
	return Force ? Force->Roll(Min, Max) : Min;
}

void AGroundUnit::Step(float Dt)
{
	if (bGone || !Force)
	{
		return;
	}
	Clock += Dt;
	if (bMime && bAlive)
	{
		Follow(Dt);
		return;
	}
	if (!bAlive)
	{
		DeadFor += Dt;
		Dead(Dt);
		return;
	}
	ThinkIn -= Dt;
	ThinkGap += Dt;
	if (ThinkIn <= 0.f)
	{
		const float Gap = ThinkGap;
		ThinkGap = 0.f;
		ThinkIn = Roll(0.2f, 0.32f);
		Think(Gap);
	}
	if (bAlive && !bGone)
	{
		Live(Dt);
	}
	Share();
}

// ---------------------------------------------------------------- online

void AGroundUnit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AGroundUnit, Identity, COND_InitialOnly);
	DOREPLIFETIME(AGroundUnit, State);
	DOREPLIFETIME(AGroundUnit, Death);
}

void AGroundUnit::BeginPlay()
{
	Super::BeginPlay();
	// If the force is not there yet, it looks for us when it is
	const UGunshipHub* Hub = HasAuthority() ? nullptr : UGunshipHub::Get(this);
	if (AUnitForce* Here = Hub ? Cast<AUnitForce>(Hub->Force.Get()) : nullptr)
	{
		Here->Adopt(*this);
	}
}

void AGroundUnit::Adopt(AUnitForce& InForce)
{
	bMime = true;
	Setup(InForce, Identity.Kind, Identity.Team, Identity.Number);
	if (State.Health > 0 && !State.At.IsZero())
	{
		OnRep_State();
		// From the first state there is nowhere to glide from
		Since = Span;
	}
	if (Death.bDead)
	{
		// Dead before we came: lie down, but do not tell anybody
		FBlast Cause;
		Cause.Radius = 1.f;
		Cause.Location = GetActorLocation();
		bAlive = false;
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Die(Cause);
	}
}

void AGroundUnit::Share()
{
	if (GetNetMode() == NM_Standalone)
	{
		return;
	}
	const FRotator Turn = GetActorRotation();
	State.At = GetActorLocation();
	State.Pitch = FRotator::CompressAxisToShort(Turn.Pitch);
	State.Yaw = FRotator::CompressAxisToShort(Turn.Yaw);
	State.Roll = FRotator::CompressAxisToShort(Turn.Roll);
	State.Speed = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Speed / 16.f), 0, 255));
	State.Health = static_cast<uint8>(FMath::Clamp(FMath::CeilToInt32(GetHealth() * 255.f), 0, 255));
	State.Flags = 0;
	Pack(State);
}

void AGroundUnit::OnRep_State()
{
	if (!Force || !bAlive)
	{
		return;
	}
	const double Now = GetWorld()->GetRealTimeSeconds();
	// Standing ones send nothing, so a long gap means nothing
	Span = FMath::Clamp(static_cast<float>(Now - LastState), 0.07f, 0.2f);
	LastState = Now;
	Since = 0.f;
	ShownAt = GetActorLocation();
	ShownTurn = GetActorQuat();
	if (FVector::DistSquared(ShownAt, State.At) > FMath::Square(4000.0))
	{
		Since = Span;
	}
	Speed = State.Speed * 16.f;
	Health = MaxHealth * State.Health / 255.f;
	Unpack(State);
}

void AGroundUnit::Follow(float Dt)
{
	Since += Dt;
	const float Part = FMath::Clamp(Since / Span, 0.f, 1.f);
	const FRotator Turn(FRotator::DecompressAxisFromShort(State.Pitch), FRotator::DecompressAxisFromShort(State.Yaw), FRotator::DecompressAxisFromShort(State.Roll));
	const FQuat Now = FQuat::Slerp(ShownTurn, Turn.Quaternion(), Part);
	SetActorLocationAndRotation(FMath::Lerp(ShownAt, FVector(State.At), static_cast<double>(Part)), Now);
	Yaw = static_cast<float>(Now.Rotator().Yaw);
	Mime(Dt);
}

void AGroundUnit::OnRep_Death()
{
	if (!Force || !Death.bDead || !bAlive || bGone)
	{
		return;
	}
	FBlast Cause;
	Cause.Location = Death.At;
	Cause.Radius = Death.Radius;
	Cause.Weapon = Death.Weapon;
	Cause.Team = Death.Team;
	Cause.bByPlayer = Death.bByPlayer;
	bAlive = false;
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Die(Cause);
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnUnitKilled.Broadcast(this, Cause);
	}
}

float AGroundUnit::TakeDamage(float Damage, const FDamageEvent& Event, AController* By, AActor* Causer)
{
	FBlast Cause;
	Cause.Location = GetChest();
	Cause.Radius = 1.f;
	Cause.Damage = Damage;
	Cause.Weapon = EGunWeapon::Ground;
	Cause.Team = ETeam::Friendly;
	Cause.bByPlayer = true;
	Hurt(Damage, Cause);
	return Damage;
}

FVector AGroundUnit::GetChest() const
{
	return Box->GetComponentLocation();
}

void AGroundUnit::TakeBlast(const FBlast& Blast)
{
	if (!bAlive || bGone)
	{
		return;
	}
	// A direct hit by the plane goes off in the middle of the box
	FVector Place = Box->GetComponentLocation();
	if (Kind == EUnitKind::Technical || Kind == EUnitKind::Truck || Kind == EUnitKind::Armor || Kind == EUnitKind::Dinghy)
	{
		// From the nearest side: a shell next to the tail of a truck is close to it
		const FTransform& Frame = Box->GetComponentTransform();
		const FVector Half = Box->GetUnscaledBoxExtent();
		const FVector Local = Frame.InverseTransformPosition(Blast.Location);
		Place = Frame.TransformPosition(FVector(FMath::Clamp(Local.X, -Half.X, Half.X), FMath::Clamp(Local.Y, -Half.Y, Half.Y), FMath::Clamp(Local.Z, -Half.Z, Half.Z)));
	}
	float Damage = Blast.DamageAt(Place);
	if (Kind == EUnitKind::Armor && Blast.Weapon == EGunWeapon::Gun25)
	{
		Damage *= 0.25f;
	}
	Hurt(Damage, Blast);
}

void AGroundUnit::Hurt(float Damage, const FBlast& Cause)
{
	if (!bAlive || bGone || bMime || Damage <= 0.f)
	{
		return;
	}
	Health -= Damage;
	if (Health > 0.f)
	{
		return;
	}
	bAlive = false;
	DropPath();
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Death.bDead = true;
	Death.bByPlayer = Cause.bByPlayer;
	Death.Team = Cause.Team;
	Death.Weapon = Cause.Weapon;
	Death.Radius = Cause.Radius;
	Death.At = Cause.Location;
	ForceNetUpdate();
	Die(Cause);
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnUnitKilled.Broadcast(this, Cause);
	}
}

void AGroundUnit::Retire()
{
	bAlive = false;
	bGone = true;
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorHiddenInGame(true);
}

void AGroundUnit::AskPath(const FVector& To, bool bRoads)
{
	if (Force)
	{
		bAsking = true;
		Force->AskPath(*this, To, bRoads);
	}
}

void AGroundUnit::GivePath(bool bFound, TArray<FVector>& Points)
{
	// Orders may have changed since it was asked for
	const bool bWanted = bAsking;
	bAsking = false;
	if (!bWanted || !bAlive || bGone)
	{
		return;
	}
	DropPath();
	if (bFound && Points.Num() > 0)
	{
		Path = MoveTemp(Points);
		// The first point is usually where it stands
		if (Path.Num() > 1 && FVector::DistXY(Path[0], GetActorLocation()) < 200.0)
		{
			PathAt = 1;
		}
	}
	else
	{
		PathFailed();
	}
}
