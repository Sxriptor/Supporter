// River Run: crates float on the river, a patrol wants them too. Works wherever the map has water that a boat can use.

#include "Mission/MissionDirector.h"

#include "Drive/BoatChart.h"
#include "Drive/BoatUnit.h"
#include "Drive/DriveBoat.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gunship.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shared/GunshipHub.h"
#include "Units/UnitForce.h"

namespace BoatJobLocal
{
	static const TCHAR* const Friend = TEXT("DOCKMASTER");
	static constexpr int32 CrateCount = 4;
	/** Near enough to pull it in, cm. No need to stop. */
	static constexpr double Reach = 850.0, Landing = 1300.0;
	static constexpr int32 MostBoats[3] = {1, 2, 3};
	static constexpr int32 MostMen[3] = {4, 7, 10};
}

bool AMissionDirector::StartBoat()
{
	UGunshipHub* Hub = GetHub();
	AUnitForce* Force = Cast<AUnitForce>(Hub->Force.Get());
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Hub->Place || !Force || !Player || !Hub->Plane)
	{
		return false;
	}
	const double Begun = FPlatformTime::Seconds();
	Chart = MakeShared<FBoatChart>();
	TArray<FVector> Places;
	const bool bWater = Chart->Build(*Hub->Place);
	const bool bPlanned = bWater && Chart->Plan(BoatJobLocal::CrateCount, Random, Start, Places);
	UE_LOG(LogGunship, Display, TEXT("Boat: %d squares of water, %s, %.2f s"), Chart->CountCells(), bPlanned ? TEXT("planned") : TEXT("not enough for a boat"), FPlatformTime::Seconds() - Begun);
	if (!bPlanned)
	{
		return false;
	}
	Boat = Force->SpawnBoat(Start);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Skipper = Boat ? GetWorld()->SpawnActor<ADriveBoat>(ADriveBoat::StaticClass(), Boat->GetActorTransform(), Params) : nullptr;
	if (!Skipper)
	{
		return false;
	}
	Crates.Reset();
	for (const FVector& Place : Places)
	{
		if (ABoatProp* Crate = GetWorld()->SpawnActor<ABoatProp>(ABoatProp::StaticClass(), Place, FRotator(0, Random.FRandRange(0.f, 360.f), 0), Params))
		{
			Crate->Make(false);
			Crates.Add(Crate);
		}
	}
	Dock = nullptr;
	JobSaved = 0;
	JobTotal = Crates.Num();
	// Along the way to the nearest one
	int32 Next = 0;
	for (int32 Index = 1; Index < Places.Num(); ++Index)
	{
		Next = FVector::Dist2D(Places[Index], Start) < FVector::Dist2D(Places[Next], Start) ? Index : Next;
	}
	if (Chart->FindWay(Start, Places[Next], Skipper->Line) && Skipper->Line.Num() > 1)
	{
		const TArray<FVector>& Line = Skipper->Line;
		int32 Far = 1;
		while (Far + 1 < Line.Num() && FVector::Dist2D(Line[Far], Start) < 800.0)
		{
			++Far;
		}
		Boat->Face(static_cast<float>((Line[Far] - Start).Rotation().Yaw));
	}
	OldPlane = Hub->Plane;
	Hub->Plane = Skipper;
	Player->Possess(Skipper);
	Skipper->Begin(*Boat, Chart);
	Skipper->Marks = Places;
	VanTick = 0.f;
	NextPatrol = 14.f;
	Hub->SquadAlive = Hub->SquadTotal = 1;
	SetTask(TEXT("River Run: fish the crates out of the water"), Places[Next]);
	return true;
}

void AMissionDirector::BriefBoat()
{
	static const TCHAR* const Lines[3] = {TEXT("The plane dropped our crates in the water. Look for the smoke, just drive up to them."),
		TEXT("Patrol boats are looking for them too. Your crew has two rifles: you aim, they shoot."), TEXT("Bring everything back here. Off you go.")};
	static constexpr float Times[3] = {.8f, 6.f, 11.f};
	if (BriefLine < 3 && LegTime >= Times[BriefLine])
	{
		Tell(BoatJobLocal::Friend, Lines[BriefLine++]);
	}
	// Whoever drives off has heard enough
	if (LegTime > 14.f || (Boat && LegTime > 1.f && FMath::Abs(Boat->GetSpeed()) > 250.f))
	{
		SetLeg(ELeg::Job);
		GetHub()->SetPhase(EMissionPhase::Playing);
	}
}

void AMissionDirector::TickBoat(float Step)
{
	using namespace BoatJobLocal;
	UGunshipHub* Hub = GetHub();
	if (!IsValid(Boat) || !Boat->IsAlive())
	{
		Hub->SquadAlive = 0;
		EndJob(false, TEXT("The boat was sunk"));
		return;
	}
	static const float DieAt = [] { float At = 0.f; FParse::Value(FCommandLine::Get(), TEXT("BoatDie="), At); return At; }();
	if (DieAt > 0.f && LegTime > DieAt)
	{
		FBlast Cause;
		Cause.Team = ETeam::Hostile;
		Cause.Location = Boat->GetActorLocation();
		Boat->Hurt(10000.f, Cause);
		return;
	}
	const FVector Here = Boat->GetActorLocation();
	Middle = Here;
	if (FMath::FloorToInt32(LegTime / 10.f) != FMath::FloorToInt32((LegTime - Step) / 10.f))
	{
		UE_LOG(LogGunship, Log, TEXT("Boat at %.0f s: %.0f %.0f m, %.0f km/h, health %.2f, %d of %d crates, %d rounds, %d hits, %d enemies, %d shots past"), LegTime,
			Here.X * .01, Here.Y * .01, Boat->GetSpeed() * .036f, Boat->GetHealth(), JobSaved, JobTotal, Boat->Rounds, Boat->Hits, Hub->Force->CountAlive(ETeam::Hostile), Boat->ShotsPast);
	}
	for (int32 Index = Crates.Num() - 1; Index >= 0; --Index)
	{
		if (IsValid(Crates[Index]) && FVector::Dist2D(Crates[Index]->GetActorLocation(), Here) > Reach)
		{
			continue;
		}
		if (IsValid(Crates[Index]))
		{
			Crates[Index]->Destroy();
		}
		Crates.RemoveAt(Index);
		++JobSaved;
		Hub->Score += 500;
		// There is something for the boat in every one of them
		Boat->Mend(.3f);
		Boat->Boost = 1.f;
		VanTick = 0.f;
		Tell(Friend, Crates.IsEmpty() ? FString(TEXT("That was the last one. Now come home.")) : FString::Printf(TEXT("Got it. The tools in it are good for the boat. %d to go."), Crates.Num()));
		UE_LOG(LogGunship, Display, TEXT("Boat: crate %d of %d after %.0f s"), JobSaved, JobTotal, Hub->MissionTime);
	}
	if (Crates.IsEmpty() && !Dock)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Dock = GetWorld()->SpawnActor<ABoatProp>(ABoatProp::StaticClass(), Start, FRotator::ZeroRotator, Params);
		if (Dock)
		{
			Dock->Make(true);
		}
	}
	if (Crates.IsEmpty() && FVector::Dist2D(Here, Start) < Landing)
	{
		Hub->Score += 1000 + FMath::RoundToInt32(Boat->GetHealth() * 1000.f);
		EndJob(true, TEXT("All the crates are ashore"));
		return;
	}

	FVector Goal = Start;
	double Best = UE_BIG_NUMBER;
	for (const ABoatProp* Crate : Crates)
	{
		const double Gap = FVector::Dist2D(Crate->GetActorLocation(), Here);
		if (Gap < Best)
		{
			Best = Gap;
			Goal = Crate->GetActorLocation();
		}
	}
	VanTick -= Step;
	if (VanTick <= 0.f)
	{
		VanTick = .7f;
		Skipper->Marks.Reset();
		for (const ABoatProp* Crate : Crates)
		{
			Skipper->Marks.Add(FVector(FVector2D(Crate->GetActorLocation()), Start.Z));
		}
		if (Crates.IsEmpty())
		{
			Skipper->Marks.Add(Start);
		}
		Chart->FindWay(Here, Goal, Skipper->Line);
		SetTask(Crates.IsEmpty() ? FString(TEXT("Bring the crates home")) : FString::Printf(TEXT("River Run: crates in the water, %d of %d on board"), JobSaved, JobTotal), Goal);
	}
	SendBoats(Step, Goal);
}

void AMissionDirector::SendBoats(float Step, const FVector& Goal)
{
	using namespace BoatJobLocal;
	UGunshipHub* Hub = GetHub();
	TArray<AUnitBase*> Units;
	Hub->Force->GetUnits(ETeam::Hostile, Units);
	int32 Boats = 0, Men = 0;
	for (AUnitBase* Unit : Units)
	{
		AGroundUnit* Other = Cast<AGroundUnit>(Unit);
		if (!Other || !Other->IsAlive())
		{
			continue;
		}
		if (FVector::Dist2D(Other->GetActorLocation(), Middle) > 45000.0)
		{
			// Left behind: room for somebody ahead
			Other->Retire();
			continue;
		}
		++(Other->Kind == EUnitKind::Dinghy ? Boats : Men);
	}
	NextPatrol -= Step;
	if (NextPatrol > 0.f)
	{
		return;
	}
	NextPatrol = Difficulty == 0 ? 16.f : Difficulty == 2 ? 8.f : 11.f;
	if (!Hub->bZombies && Boats < MostBoats[Difficulty])
	{
		for (int32 Try = 0; Try < 30; ++Try)
		{
			FVector Spot;
			if (Chart->FindSpot(Middle, 10000.0, 24000.0, Random, Spot) && Hub->Force->SpawnUnit(EUnitKind::Dinghy, ETeam::Hostile, Spot))
			{
				UE_LOG(LogGunship, Log, TEXT("Boat: patrol boat %.0f m away"), FVector::Dist2D(Spot, Middle) * .01);
				if (Boats == 0)
				{
					Tell(Friend, TEXT("Patrol boat on the water. Red on your chart."));
				}
				return;
			}
		}
	}
	// Otherwise somebody on the bank, by where the player is going
	const FVector Ahead = FVector::Dist2D(Goal, Middle) > 9000.0 ? Middle + (Goal - Middle).GetSafeNormal2D() * FMath::Min(16000.0, FVector::Dist2D(Goal, Middle)) : Goal;
	FVector Place;
	if (Men >= MostMen[Difficulty] || !FindSpot(OnGround(Ahead), 800.f, 6500.f, false, Place) || FVector::Dist2D(Place, Middle) < 7000.0)
	{
		return;
	}
	for (int32 Index = 0; Index < (Difficulty == 2 ? 3 : 2); ++Index)
	{
		AUnitBase* Man = Hub->Force->SpawnUnit(EUnitKind::Rifleman, ETeam::Hostile, Beside(Place, Index, 260.f));
		if (Man && !Hub->bZombies)
		{
			Man->OrderHold();
		}
	}
}
