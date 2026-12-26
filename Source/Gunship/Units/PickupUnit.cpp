#include "Units/PickupUnit.h"

#include "Components/StaticMeshComponent.h"
#include "Shared/GunshipHub.h"
#include "Units/SoldierUnit.h"
#include "Units/UnitForce.h"
#include "Units/UnitModels.h"

void APickupUnit::Setup(AUnitForce& InForce, EUnitKind InKind, ETeam InTeam, int32 InNumber)
{
	Super::Setup(InForce, InKind, InTeam, InNumber);
	Health = MaxHealth = 1000.f;
	SetBox(FVector(420, 130, 150));
	AddPart(Base, UnitModels::PickupBody(), FVector::ZeroVector, 0.35f, true);
	AddPart(Base, UnitModels::PickupEngine(), FVector::ZeroVector, 0.95f, false);
	Rotor = AddPart(Base, UnitModels::PickupRotor(), FVector(-30, 0, 378), 0.4f, true);
	TailRotor = AddPart(Base, UnitModels::PickupTailRotor(), FVector(-965, 20, 380), 0.4f, false);
}

void APickupUnit::FlyTo(const FVector& InLand)
{
	Land = InLand;
	Leg = ELeg::In;
	Speed = 4500.f;
	Yaw = static_cast<float>((Land - GetActorLocation()).ToOrientationRotator().Yaw);
}

void APickupUnit::Place(const FVector& Here, float Pitch, float Dt)
{
	Nose = FMath::FInterpTo(Nose, Pitch, Dt, 1.5f);
	SetActorLocationAndRotation(Here, FRotator(Nose, Yaw, 0.f));
}

void APickupUnit::TurnRotors(float Dt)
{
	RotorTurn = FMath::Fmod(RotorTurn + 1500.f * Dt, 360.f);
	Rotor->SetRelativeRotation(FRotator(0.f, RotorTurn, 0.f));
	TailRotor->SetRelativeRotation(FRotator(RotorTurn, 0.f, 0.f));
}

void APickupUnit::Live(float Dt)
{
	TurnRotors(Dt);
	switch (Leg)
	{
	case ELeg::In:
		FlyIn(Dt);
		break;
	case ELeg::Down:
		Board(Dt);
		break;
	case ELeg::Off:
		FlyOff(Dt);
		break;
	}
}

void APickupUnit::FlyIn(float Dt)
{
	FVector Here = GetActorLocation();
	const FVector Way = Land - Here;
	const double Left = Way.Size2D();
	const float Want = FMath::Clamp(static_cast<float>(Left) * 0.32f, 150.f, 4500.f);
	Speed = FMath::FInterpConstantTo(Speed, Want, Dt, 1400.f);
	Here += Way.GetSafeNormal2D() * FMath::Min(static_cast<double>(Speed * Dt), Left);

	// Comes in above the roofs, then straight down
	const double Over = Left > 350.0 ? FMath::Clamp(Left * 0.16, 2000.0, 9000.0) : 0.0;
	const double Floor = FMath::Max(GetForce().Ground(FVector(Here.X, Here.Y, Land.Z)), Land.Z);
	const double WantZ = Floor + Over;
	const double Height = Here.Z - Land.Z;
	const double Sink = Over > 0.0 ? 1200.0 : FMath::Clamp(Height * 0.7, 90.0, 450.0);
	Here.Z = FMath::FInterpConstantTo(Here.Z, WantZ, static_cast<double>(Dt), Sink);
	// Nose down in cruise, up to brake, level to land
	Place(Here, Left > 14000.0 ? -6.f : Left > 1500.0 ? 7.f : 0.f, Dt);

	if (Left < 30.0 && Here.Z <= WantZ + 3.0)
	{
		Leg = ELeg::Down;
		Speed = 0.f;
		if (UGunshipHub* Hub = GetForce().GetHub())
		{
			Hub->OnPickup.Broadcast(false);
		}
	}
	else if (Height < 1200.0)
	{
		BoardIn -= Dt;
		if (BoardIn <= 0.f)
		{
			// Dust from the rotor
			BoardIn = 0.12f;
			const FVector Out = FRotator(0.0, Roll(0.f, 360.f), 0.0).Vector();
			GetForce().PuffSmoke(FVector(Here.X, Here.Y, Floor + 40.0) + Out * 700.0, Out * 900.0 + FVector(0, 0, 80), Roll(1.5f, 2.5f), 1.f);
		}
	}
}

void APickupUnit::Board(float Dt)
{
	const FVector Here = GetActorLocation();
	Place(Here, 0.f, Dt);
	DownFor += Dt;
	BoardIn -= Dt;
	if (BoardIn > 0.f)
	{
		return;
	}
	BoardIn = 0.25f;
	TArray<AUnitBase*> Squad;
	GetForce().GetUnits(ETeam::Friendly, Squad);
	const FVector Right = GetActorRightVector();
	int32 Outside = 0;
	int32 Inside = 0;
	for (AUnitBase* Unit : Squad)
	{
		ASoldierUnit* Soldier = Cast<ASoldierUnit>(Unit);
		if (!Soldier)
		{
			continue;
		}
		if (!Soldier->IsAboard())
		{
			if (FVector::DistXY(Soldier->GetActorLocation(), Here) < 600.0)
			{
				Soldier->SetAboard();
			}
			else
			{
				// The door on their side
				const double Side = FVector::DotProduct(Soldier->GetActorLocation() - Here, Right) >= 0.0 ? 1.0 : -1.0;
				Soldier->GoAboard(Here + Right * (Side * 260.0));
			}
		}
		if (Soldier->IsAboard())
		{
			++Inside;
		}
		else
		{
			++Outside;
		}
	}
	const bool bAll = Outside == 0 && DownFor > 3.f;
	// Nobody in yet: a little more patience, an empty flight home is no win
	const bool bLate = DownFor > (Inside > 0 ? 40.f : 90.f);
	if (bAll || bLate)
	{
		for (AUnitBase* Unit : Squad)
		{
			if (ASoldierUnit* Soldier = Cast<ASoldierUnit>(Unit))
			{
				Soldier->StopBoarding();
			}
		}
		Leg = ELeg::Off;
		Speed = 0.f;
		UGunshipHub* Hub = GetForce().GetHub();
		if (Hub && Inside > 0)
		{
			Hub->OnPickup.Broadcast(true);
		}
	}
}

void APickupUnit::FlyOff(float Dt)
{
	OffFor += Dt;
	FVector Here = GetActorLocation();
	const double Height = Here.Z - Land.Z;
	Climb = FMath::FInterpConstantTo(Climb, Height < 9000.0 ? 900.f : 0.f, Dt, 260.f);
	if (Height > 1800.0)
	{
		Speed = FMath::FInterpConstantTo(Speed, 5000.f, Dt, 700.f);
	}
	Here += FRotator(0.0, Yaw, 0.0).Vector() * (Speed * Dt) + FVector(0.0, 0.0, Climb * Dt);
	Place(Here, Speed > 50.f && Speed < 4500.f ? -14.f : Speed >= 4500.f ? -6.f : 0.f, Dt);

	TArray<AUnitBase*> Squad;
	GetForce().GetUnits(ETeam::Friendly, Squad);
	for (AUnitBase* Unit : Squad)
	{
		const ASoldierUnit* Soldier = Cast<ASoldierUnit>(Unit);
		if (Soldier && Soldier->IsAboard())
		{
			Unit->SetActorLocation(Here);
		}
	}
	if (OffFor > 50.f)
	{
		Retire();
	}
}
