#include "Plane/GunshipShells.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"

namespace GunshipShellsLocal
{
	constexpr int32 MaxDrawn = 140;
	/** Rounds that miss everything are forgotten this long after they should have landed. */
	constexpr float ExtraSeconds = 5.f;
}

FVector FGunshipShell::At(float Time) const
{
	const double Part = Time / Flight;
	if (Part <= 1.0)
	{
		return FMath::Lerp(From, To, Part) + FVector(0.0, 0.0, Arc * 4.0 * Part * (1.0 - Part));
	}
	// Straight on in the last direction, for when the target is gone
	return To + (To - From - FVector(0.0, 0.0, Arc * 4.0)) * (Part - 1.0);
}

UGunshipShells::UGunshipShells()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UGunshipShells::Setup(UInstancedStaticMeshComponent* InGlow)
{
	Glow = InGlow;
	if (!Glow)
	{
		return;
	}
	// A ball 1 m across, stretched along the flight
	Glow->SetStaticMesh(LowPoly::GetMesh(TEXT("PlaneGlow"), [](FLowPoly& Model)
	{
		Model.AddBall(FVector::ZeroVector, FVector(50.0), FLinearColor(1.f, 0.72f, 0.35f, 0.f));
	}));
	Glow->SetWorldTransform(FTransform::Identity);
	Heat::Set(Glow, 1.f);
	Places.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001)), GunshipShellsLocal::MaxDrawn);
	Glow->ClearInstances();
	Glow->AddInstances(Places, false, true, false);
}

void UGunshipShells::Fire(const FGunshipShell& Shell, float Head)
{
	FGunshipShell& New = Shells.Add_GetRef(Shell);
	New.Flight = FMath::Max(New.Flight, 0.05f);
	New.Age = FMath::Clamp(Head, 0.f, New.Flight * 0.5f);
	New.Last = New.At(New.Age);
}

void UGunshipShells::DropFlare(const FVector& Where, const FVector& Velocity, float Seconds)
{
	Bits.Add({Where, Velocity, Seconds, Seconds});
}

void UGunshipShells::Step(float DeltaSeconds, const FVector& Camera, float HalfWidth)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Collected first: whoever hears of a blast may fire or destroy things
	TArray<FBlast, TInlineAllocator<8>> Blasts;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(GunshipShell), false, GetOwner());
	for (int32 Index = Shells.Num() - 1; Index >= 0; --Index)
	{
		FGunshipShell& Shell = Shells[Index];
		Shell.Age += DeltaSeconds;
		const bool bBurst = Shell.bBurstAtTo && Shell.Age >= Shell.Flight;
		const FVector Now = bBurst ? Shell.To : Shell.At(Shell.Age);

		FBlast Blast;
		Blast.Radius = Shell.BlastRadius;
		Blast.Damage = Shell.Damage;
		Blast.Weapon = Shell.Weapon;
		Blast.Team = ETeam::Friendly;

		FHitResult Hit;
		if (World->SweepSingleByChannel(Hit, Shell.Last, Now, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Shell.HitRadius), Params))
		{
			Blast.Location = Hit.bStartPenetrating ? Shell.Last : FVector(Hit.ImpactPoint);
			// A direct hit on a person counts in full, wherever the round touched
			const AUnitBase* Unit = Cast<AUnitBase>(Hit.GetActor());
			if (Unit && (Unit->Kind == EUnitKind::Rifleman || Unit->Kind == EUnitKind::Rocketeer || Unit->Kind == EUnitKind::MissileTeam) && Hit.GetComponent())
			{
				Blast.Location = Hit.GetComponent()->Bounds.Origin;
			}
			Blasts.Add(Blast);
			Shells.RemoveAtSwap(Index);
		}
		else if (bBurst)
		{
			Blast.Location = Shell.To;
			Blasts.Add(Blast);
			Shells.RemoveAtSwap(Index);
		}
		else if (Shell.Age > Shell.Flight + GunshipShellsLocal::ExtraSeconds)
		{
			Shells.RemoveAtSwap(Index);
		}
		else
		{
			Shell.Last = Now;
		}
	}

	for (int32 Index = Bits.Num() - 1; Index >= 0; --Index)
	{
		FFlareBit& Bit = Bits[Index];
		Bit.Left -= DeltaSeconds;
		if (Bit.Left <= 0.f)
		{
			Bits.RemoveAtSwap(Index);
			continue;
		}
		// Light things: the air stops them, then they sink
		Bit.Velocity *= FMath::Exp(-0.7f * DeltaSeconds);
		Bit.Velocity.Z -= 980.0 * DeltaSeconds;
		Bit.Where += Bit.Velocity * DeltaSeconds;
	}

	Draw(Camera, HalfWidth);

	// A guest's rounds are only for the eye: the host has the same ones and says what they did
	if (UGunshipHub* Hub = UGunshipHub::IsGuest(this) ? nullptr : UGunshipHub::Get(this))
	{
		for (const FBlast& Blast : Blasts)
		{
			Hub->Explode(Blast);
		}
	}
}

void UGunshipShells::Draw(const FVector& Camera, float HalfWidth)
{
	const bool bEmpty = Shells.IsEmpty() && Bits.IsEmpty();
	if (!Glow || (bEmpty && bDrawnEmpty))
	{
		return;
	}
	bDrawnEmpty = bEmpty;

	int32 Used = 0;
	const auto Put = [&](const FVector& Where, const FQuat& Turn, double Length, double Width)
	{
		if (Used < Places.Num())
		{
			// The mesh is 100 cm across
			Places[Used++] = FTransform(Turn, Where, FVector(Length, Width, Width) * 0.01);
		}
	};
	for (const FGunshipShell& Shell : Shells)
	{
		const FVector Along = (Shell.At(Shell.Age + 0.01f) - Shell.Last).GetSafeNormal();
		const double Width = FMath::Max(8.0, 2.0 * Shell.DrawSize * HalfWidth * FVector::Dist(Shell.Last, Camera));
		const double Length = FMath::Min(FMath::Max(1200.0, Width * 5.0), FVector::Dist(Shell.Last, Shell.From) + Width);
		Put(Shell.Last - Along * Length * 0.5, Along.ToOrientationQuat(), Length, Width);
	}
	for (const FFlareBit& Bit : Bits)
	{
		const double Fade = FMath::Clamp(Bit.Left / (Bit.Full * 0.35f), 0.05f, 1.f);
		const double Width = FMath::Max(30.0, 0.016 * HalfWidth * FVector::Dist(Bit.Where, Camera)) * Fade;
		Put(Bit.Where, Bit.Velocity.ToOrientationQuat(), Width * 2.0, Width);
	}
	// The rest is kept out of sight near the plane, so the bounds stay small
	for (int32 Index = Used; Index < Places.Num(); ++Index)
	{
		Places[Index] = FTransform(FQuat::Identity, Camera, FVector(0.0001));
	}
	Glow->BatchUpdateInstancesTransforms(0, Places, true, false, true);
}
