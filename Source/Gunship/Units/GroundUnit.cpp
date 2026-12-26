#include "Units/GroundUnit.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"
#include "Units/UnitForce.h"

AGroundUnit::AGroundUnit()
{
	PrimaryActorTick.bCanEverTick = false;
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
	if (Kind == EUnitKind::Technical || Kind == EUnitKind::Truck || Kind == EUnitKind::Armor)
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
	if (!bAlive || bGone || Damage <= 0.f)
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
