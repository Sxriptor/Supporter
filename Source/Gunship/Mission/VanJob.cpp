// Wrong Turn: a stolen radio van, a recording, and a friend with a map who hears of the closed street too late.

#include "Mission/MissionDirector.h"

#include "Drive/DriveVan.h"
#include "Drive/VanNavigator.h"
#include "Drive/VanPassenger.h"
#include "EngineUtils.h"
#include "Drive/VanUnit.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gunship.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shared/GunshipHub.h"
#include "Units/UnitForce.h"
#include "World/PlaceWorld.h"

namespace VanJobLocal
{
	static const TCHAR* const Friend = TEXT("NAVIGATOR");
	static constexpr int32 Most[3] = {9, 13, 17};
}

bool AMissionDirector::StartVan()
{
	UGunshipHub* Hub = GetHub();
	const APlaceWorld* Town = Cast<APlaceWorld>(Hub->Place);
	AUnitForce* Force = Cast<AUnitForce>(Hub->Force.Get());
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Town || !Town->GetData() || !Force || !Player || !Hub->Plane)
	{
		return false;
	}
	Navigator = MakeShared<FVanNavigator>();
	if (!Navigator->Plan(*Town->GetData(), *Town, Random))
	{
		return false;
	}
	Start = OnGround(FVector(Navigator->Roads.Nodes[Navigator->StartNode], 0));
	Van = Force->SpawnVan(Start);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Driver = Van ? GetWorld()->SpawnActor<ADriveVan>(ADriveVan::StaticClass(), Van->GetActorTransform(), Params) : nullptr;
	if (!Driver)
	{
		return false;
	}
	// The way to the nearest car, to look along it
	TArray<FString> Nothing;
	Navigator->Update(Start, FVector::ForwardVector, 0.f, 0.0, Nothing);
	if (Navigator->Line.Num() > 2)
	{
		Van->Face(static_cast<float>(FVector(Navigator->Line[2] - Navigator->Line[1], 0).Rotation().Yaw));
	}
	// Enough for the way round and one mistake
	Van->Range = Navigator->Around * (Difficulty == 0 ? 2.2 : Difficulty == 2 ? 1.35 : 1.7);

	Van->SetNavigator(Navigator);
	AVanUnit::PlaceProps(*GetWorld(), *Navigator);
	OldPlane = Hub->Plane;
	Hub->Plane = Driver;
	Player->Possess(Driver);
	Driver->Begin(*Van, Navigator);
	Walkers.Reset();
	VanTick = 0.f;
	NextPatrol = 12.f;
	Hub->SquadAlive = Hub->SquadTotal = 1;
	SetTask(TEXT("Wrong Turn: get the recording to a getaway car"));
	return true;
}

void AMissionDirector::BriefVan()
{
	static const TCHAR* const Lines[3] = {TEXT("Nobody has seen us take the van. The recording is on the seat, keep it there."),
		TEXT("I have the map, you have the wheel. Two cars are waiting for us, either one will do."), TEXT("Go. I will tell you where to turn.")};
	static constexpr float Times[3] = {.8f, 5.5f, 10.f};
	if (BriefLine < 3 && LegTime >= Times[BriefLine])
	{
		Tell(VanJobLocal::Friend, Lines[BriefLine++]);
	}
	// Whoever drives off has heard enough
	if (LegTime > 12.f || (Van && LegTime > 1.f && FMath::Abs(Van->GetSpeed()) > 250.f))
	{
		SetLeg(ELeg::Job);
		GetHub()->SetPhase(EMissionPhase::Playing);
	}
}

void AMissionDirector::LeaveVan(const FString& Why)
{
	UGunshipHub* Hub = GetHub();
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const FVector Here = Van ? Van->GetActorLocation() : Middle;
	const FVector Side = Van ? Van->GetActorRightVector() : FVector::RightVector;
	// The driver and everybody who rides along
	int32 People = 1;
	for (TActorIterator<AVanPassenger> It(GetWorld()); It; ++It)
	{
		if (!It->IsOut())
		{
			++People;
			// Ground/ makes a soldier of the player, like of somebody who has just come in
			It->GetOut();
		}
	}
	for (int32 Try = 0; Try < 24 && Walkers.Num() < People; ++Try)
	{
		// Out on the left; if there is a wall, somewhere round it. Clear of the fire
		if (AUnitBase* Man = Hub->Force->SpawnUnit(EUnitKind::Rifleman, ETeam::Friendly, OnGround(Here - Side.RotateAngleAxis(Try * 45.0, FVector::UpVector) * (620.0 + Try * 12.0))))
		{
			Walkers.Add(Man);
		}
	}
	Hub->SquadAlive = Hub->SquadTotal = Walkers.Num();
	if (Van)
	{
		Van->ShowShell(true);
		Van->SetLamps(false);
	}
	Hub->Plane = OldPlane;
	if (Player)
	{
		Player->UnPossess();
	}
	if (Driver)
	{
		Driver->Destroy();
		Driver = nullptr;
	}
	if (Walkers.IsEmpty())
	{
		EndJob(false, TEXT("Nobody got out of the van"));
		return;
	}
	// From here on Ground/ has the player: it takes over the soldiers
	Tell(VanJobLocal::Friend, Why);
	UE_LOG(LogGunship, Display, TEXT("Van: on foot after %.0f s, %.0f m left"), Hub->MissionTime, Navigator->GetLeft() * .01);
}

void AMissionDirector::TickVan(float Step)
{
	UGunshipHub* Hub = GetHub();
	const bool bRides = Driver != nullptr;
	const AUnitBase* Man = nullptr;
	if (!bRides)
	{
		Walkers.RemoveAll([](const TWeakObjectPtr<AUnitBase>& One) { return !One.IsValid() || !One->IsAlive(); });
		Hub->SquadAlive = Walkers.Num();
		// Whoever is nearest to a car has the tape: nobody has to go back for it
		double Least = 1e12;
		for (const TWeakObjectPtr<AUnitBase>& One : Walkers)
		{
			const double Gap = FMath::Min(FVector::Dist2D(One->GetActorLocation(), Navigator->GetExit(0)), FVector::Dist2D(One->GetActorLocation(), Navigator->GetExit(1)));
			if (Gap < Least)
			{
				Least = Gap;
				Man = One.Get();
			}
		}
		if (!Man)
		{
			EndJob(false, TEXT("The recording is lost"));
			return;
		}
	}
	else
	{
		int32 People = 1;
		for (TActorIterator<AVanPassenger> It(GetWorld()); It; ++It)
		{
			People += It->IsOut() ? 0 : 1;
		}
		Hub->SquadAlive = Hub->SquadTotal = People;
	}
	if (FMath::FloorToInt32(LegTime / 10.f) != FMath::FloorToInt32((LegTime - Step) / 10.f) && bRides)
	{
		UE_LOG(LogGunship, Log, TEXT("Van at %.0f s: %.0f %.0f m, %.0f km/h, health %.2f, fuel %.2f, %.0f m left, %d shots past, %d run over"), LegTime,
			Van->GetActorLocation().X * .01, Van->GetActorLocation().Y * .01, Van->GetSpeed() * .036f, Van->GetHealth(), Van->Fuel, Navigator->GetLeft() * .01, Van->ShotsPast, Van->RunOver);
	}
	static const float DieAt = [] { float At = 0.f; FParse::Value(FCommandLine::Get(), TEXT("VanDie="), At); return At; }();
	if (bRides && DieAt > 0.f && LegTime > DieAt && Van->IsAlive())
	{
		FBlast Cause;
		Cause.Team = ETeam::Hostile;
		Cause.Location = Van->GetActorLocation();
		Van->Hurt(10000.f, Cause);
	}
	const AActor* Me = bRides ? static_cast<const AActor*>(Van.Get()) : Man;
	const FVector Here = Me->GetActorLocation();
	Middle = Here;
	VanTick -= Step;
	if (VanTick <= 0.f)
	{
		VanTick = .3f;
		TArray<FString> Lines;
		Navigator->Update(Here, bRides ? Van->GetActorForwardVector() : FVector(Navigator->Line.Num() > 1 ? Navigator->Line[1] - Navigator->Line[0] : FVector2D::UnitX(), 0),
			bRides ? Van->GetSpeed() : 0.f, Now(), Lines);
		if (bRides)
		{
			int32 Edge;
			Van->SetOffRoad(Navigator->Roads.FindEdge(FVector2D(Here), Edge) > 250.0);
			for (const FString& Line : Lines)
			{
				UE_LOG(LogGunship, Log, TEXT("Navigator: %s"), *Line);
				Tell(VanJobLocal::Friend, Line);
			}
		}
		const FVector Exit = Navigator->GetExit(Navigator->GetBest());
		SetTask(FString::Printf(TEXT("%s, %.0f m by road"), bRides ? TEXT("Wrong Turn: get the recording to a getaway car") : TEXT("Carry the recording to the getaway car"), Navigator->GetLeft() * .01), Exit);
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const double Gap = FVector::Dist2D(Here, Navigator->GetExit(Index));
		if (bRides ? Gap < 1300.0 && FMath::Abs(Van->GetSpeed()) < 350.f : Gap < 600.0)
		{
			Hub->Score += 1000 + (bRides ? 500 + FMath::RoundToInt32(Van->GetHealth() * 500.f) + FMath::RoundToInt32(Van->Fuel * 500.f) : 0);
			EndJob(true, bRides ? TEXT("The recording is out of town") : TEXT("The recording is out of town, on foot"));
			return;
		}
	}
	if (bRides && !Van->IsAlive())
	{
		LeaveVan(FString::Printf(TEXT("Out, out! It is going to blow. Take the tape and run, the car is %.0f metres from here."), FVector::Dist2D(Here, Navigator->GetExit(Navigator->GetBest())) * .01));
	}
	else if (bRides && Driver->WantsOut())
	{
		LeaveVan(TEXT("Fine, we walk. Do not drop the tape."));
	}
	else
	{
		SendPatrols(Step);
	}
}

void AMissionDirector::SendPatrols(float Step)
{
	UGunshipHub* Hub = GetHub();
	TArray<AUnitBase*> Units;
	Hub->Force->GetUnits(ETeam::Hostile, Units);
	int32 Alive = 0, Cars = 0;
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
		++Alive;
		Cars += Other->Kind == EUnitKind::Technical ? 1 : 0;
	}
	NextPatrol -= Step;
	if (NextPatrol > 0.f || Alive >= VanJobLocal::Most[Difficulty])
	{
		return;
	}
	NextPatrol = Difficulty == 0 ? 11.f : Difficulty == 2 ? 6.f : 8.f;
	// Beside the way that lies ahead, far enough to be seen in time
	FVector2D Spot(Middle);
	double Way = 0.0;
	const double Want = Random.FRandRange(14000.f, 22000.f);
	for (int32 Index = 1; Index < Navigator->Line.Num() && Way < Want; ++Index)
	{
		const double Length = FVector2D::Distance(Navigator->Line[Index - 1], Navigator->Line[Index]);
		Spot = FMath::Lerp(Navigator->Line[Index - 1], Navigator->Line[Index], FMath::Min(1.0, (Want - Way) / FMath::Max(Length, 1.0)));
		Way += Length;
	}
	if (Way < Want * .7)
	{
		return;
	}
	if (!Hub->bZombies && Cars < (Difficulty == 2 ? 2 : 1) && Hub->MissionTime > 35.f && Random.FRand() < .4f)
	{
		// Comes after the van from another street
		FVector Road;
		if (FindSpot(Middle, 14000.f, 26000.f, true, Road))
		{
			if (AUnitBase* Car = Hub->Force->SpawnUnit(EUnitKind::Technical, ETeam::Hostile, Road))
			{
				Car->OrderMove(Middle);
			}
		}
		return;
	}
	const int32 Count = Hub->bZombies ? 4 : Difficulty == 2 ? 3 : 2;
	FVector Place;
	if (!FindSpot(OnGround(FVector(Spot, 0)), 500.f, 2200.f, false, Place))
	{
		return;
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		AUnitBase* Man = Hub->Force->SpawnUnit(EUnitKind::Rifleman, ETeam::Hostile, Beside(Place, Index, 260.f));
		if (Man && !Hub->bZombies)
		{
			// They watch the street
			Man->OrderHold();
		}
	}
}
