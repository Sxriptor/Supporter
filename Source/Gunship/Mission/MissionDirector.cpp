#include "Mission/MissionDirector.h"

#include "Ground/GroundGame.h"
#include "Air/AirFlight.h"
#include "Plane/GunshipPawn.h"
#include "Ground/GroundPawn.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Gunship.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "UnrealClient.h"

namespace MissionLocal
{
	static constexpr int32 SquadSize = 6;
	static constexpr int32 Checkpoints = 3;
	static constexpr int32 MostHostiles = 45;
	/** Longest way through the town, cm. */
	static constexpr double LongestWay = 125000.0;
	static constexpr float NearestSpawn = 15000.f;
	static constexpr float FarthestSpawn = 35000.f;
	/** A bullet this close to a man is fire on the squad. */
	static constexpr double CloseShot = 700.0;
	/** From here on a vehicle is the squad's business. */
	static constexpr double VehicleNear = 14000.0;
	static constexpr double HelicopterNear = 85000.0;
	static constexpr double JetNear = 220000.0;
	/** Kills within this distance of the squad are help. */
	static constexpr double HelpNear = 25000.0;

	static bool IsVehicle(EUnitKind Kind)
	{
		return Kind == EUnitKind::Technical || Kind == EUnitKind::Truck || Kind == EUnitKind::Armor || Kind == EUnitKind::Dinghy;
	}

	static int32 Worth(EUnitKind Kind)
	{
		switch (Kind)
		{
		case EUnitKind::Rocketeer: return 150;
		case EUnitKind::MissileTeam: return 250;
		case EUnitKind::Dinghy:
		case EUnitKind::Technical:
		case EUnitKind::Truck: return 300;
		case EUnitKind::Armor: return 600;
		default: return 100;
		}
	}

	static bool IsPlayers(const FBlast& Blast)
	{
		return Blast.bByPlayer || (Blast.Team == ETeam::Friendly && Blast.Weapon != EGunWeapon::Ground);
	}
}

AMissionDirector::AMissionDirector()
{
	PrimaryActorTick.bCanEverTick = true;
}

UGunshipHub* AMissionDirector::GetHub() const
{
	return UGunshipHub::Get(this);
}

double AMissionDirector::Now() const
{
	return GetWorld()->GetTimeSeconds();
}

void AMissionDirector::BeginPlay()
{
	Super::BeginPlay();
	Random.Initialize(static_cast<int32>(FPlatformTime::Cycles()));
	FParse::Value(FCommandLine::Get(), TEXT("-Tour="), TourName);
	FParse::Value(FCommandLine::Get(), TEXT("-TourEvery="), TourEvery);
	bTourVisions = FParse::Param(FCommandLine::Get(), TEXT("TourVisions"));
	float Speed = 1.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("-TourSpeed="), Speed))
	{
		GetWorldSettings()->SetTimeDilation(FMath::Clamp(Speed, 0.1f, 8.f));
	}
	if (UGunshipHub* Hub = GetHub())
	{
		Hub->OnUnitKilled.AddUObject(this, &AMissionDirector::HandleKill);
		Hub->OnAirKill.AddUObject(this, &AMissionDirector::HandleAirKill);
		Hub->OnGroundShot.AddUObject(this, &AMissionDirector::HandleGroundShot);
		Hub->OnBlast.AddUObject(this, &AMissionDirector::HandleBlast);
		Hub->OnShot.AddUObject(this, &AMissionDirector::HandleShot);
		Hub->OnMissile.AddUObject(this, &AMissionDirector::HandleMissile);
		Hub->OnVision.AddUObject(this, &AMissionDirector::HandleVision);
		Hub->OnPickup.AddUObject(this, &AMissionDirector::HandlePickup);
	}
}

void AMissionDirector::ForPlanes(TFunctionRef<void(APlaneBase&)> Do) const
{
	UGunshipHub* Hub = GetHub();
	if (!Hub)
	{
		return;
	}
	if (Hub->Plane)
	{
		Do(*Hub->Plane);
	}
	// Alone the one in the hub may stand in for the real one, and passes on what it wants to
	if (GetNetMode() != NM_Standalone)
	{
		const TArray<TObjectPtr<APlaneBase>> Planes = Hub->Planes;
		for (APlaneBase* Plane : Planes)
		{
			if (IsValid(Plane) && Plane != Hub->Plane)
			{
				Do(*Plane);
			}
		}
	}
}

void AMissionDirector::Welcome(APlaneBase& Plane)
{
	const bool bRunning = Leg != ELeg::None && Leg != ELeg::Menu && Leg != ELeg::Over;
	Plane.SetOrbitCenter(OnGround(bRunning ? Follow : FVector::ZeroVector));
	Plane.SetInControl(bRunning);
}

void AMissionDirector::SetTask(const FString& Text, const FVector& Where)
{
	if (UGunshipHub* Hub = GetHub())
	{
		Hub->Objective = FText::FromString(Text);
		Hub->ObjectivePlace = Where;
	}
}

void AMissionDirector::SetLeg(ELeg New)
{
	Leg = New;
	LegTime = 0.f;
	Groups.Reset();
	HelpingKills = 0;
}

// ---- Behind the menu

void AMissionDirector::StartMenu()
{
	UGunshipHub* Hub = GetHub();
	SetLeg(ELeg::Menu);
	NextAmbient = 0.f;
	ForPlanes([this](APlaneBase& Plane)
	{
		Plane.SetInControl(false);
		Plane.SetOrbitCenter(OnGround(FVector::ZeroVector));
	});
	Hub->SetPhase(EMissionPhase::Menu);
}

void AMissionDirector::TickMenu()
{
	const UGunshipHub* Hub = GetHub();
	if (!Hub->Force || LegTime < NextAmbient)
	{
		return;
	}
	NextAmbient = LegTime + 4.f;
	// A few people on the streets, nobody to fight
	FVector To;
	if (Hub->Force->CountAlive(ETeam::Hostile) < 9 && FindSpot(FVector::ZeroVector, 2000.f, 40000.f, true, To))
	{
		const EUnitKind Kind = Random.FRand() < 0.25f ? EUnitKind::Technical : EUnitKind::Rifleman;
		FVector Inside, From;
		const bool bHouse = Kind == EUnitKind::Rifleman && Hub->Place && Hub->Place->FindDoor(FVector::ZeroVector, 2000.f, 40000.f, Random, Inside, From);
		if (!bHouse && (Kind == EUnitKind::Rifleman || !FindWayIn(From)))
		{
			return;
		}
		if (AUnitBase* Unit = Hub->Force->SpawnUnit(Kind, ETeam::Hostile, From))
		{
			if (bHouse)
			{
				Unit->LeaveHouse(Inside, From, 0.f);
			}
			Unit->OrderMove(To);
		}
		return;
	}
	TArray<AUnitBase*> Units;
	Hub->Force->GetUnits(ETeam::Hostile, Units);
	for (AUnitBase* Unit : Units)
	{
		if (Unit && Unit->HasArrived() && FindSpot(FVector::ZeroVector, 2000.f, 40000.f, true, To))
		{
			Unit->OrderMove(To);
			break;
		}
	}
}

// ---- The way

FVector AMissionDirector::OnGround(const FVector& Where) const
{
	const UGunshipHub* Hub = GetHub();
	return FVector(Where.X, Where.Y, Hub && Hub->Place ? Hub->Place->GroundZ(Where.X, Where.Y) : 0.f);
}

bool AMissionDirector::FindSpot(const FVector& Near, float MinDistance, float MaxDistance, bool bRoad, FVector& Out)
{
	const UGunshipHub* Hub = GetHub();
	if (!Hub || !Hub->Place)
	{
		// Bare ground, for tests without a town
		const double Angle = Random.FRandRange(0.0, UE_DOUBLE_TWO_PI);
		const double Distance = Random.FRandRange(MinDistance, MaxDistance);
		Out = OnGround(Near + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * Distance);
		return true;
	}
	return (bRoad && Hub->Place->FindRoadPoint(Near, MinDistance, MaxDistance, Random, Out)) || Hub->Place->FindOpenPoint(Near, MinDistance, MaxDistance, Random, Out);
}

bool AMissionDirector::WayLength(const FVector& From, const FVector& To, double& OutLength) const
{
	const UGunshipHub* Hub = GetHub();
	OutLength = FVector::Dist2D(From, To);
	if (!Hub || !Hub->Place)
	{
		return true;
	}
	TArray<FVector> Path;
	if (!Hub->Place->FindPath(From, To, Path))
	{
		return false;
	}
	OutLength = 0.0;
	FVector Last = From;
	for (const FVector& Point : Path)
	{
		OutLength += FVector::Dist2D(Last, Point);
		Last = Point;
	}
	return true;
}

void AMissionDirector::PlanRoute()
{
	const UGunshipHub* Hub = GetHub();
	const double Extent = Hub && Hub->Place ? Hub->Place->GetExtent() : 80000.0;
	TArray<FVector> BestGoals;
	FVector BestStart = OnGround(FVector::ZeroVector);
	double BestLength = 0.0;
	for (int32 Try = 0; Try < 12; ++Try)
	{
		// Straight through the town, shorter with every try
		const double Angle = Random.FRandRange(0.0, UE_DOUBLE_TWO_PI);
		const FVector Ahead(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
		const FVector Side(-Ahead.Y, Ahead.X, 0.0);
		const double Half = FMath::Min(Extent * 0.6, 46000.0) * (1.0 - Try * 0.05);
		FVector From;
		if (!FindSpot(Ahead * -Half + Side * Random.FRandRange(-0.25, 0.25) * Half, 0.f, 15000.f, true, From))
		{
			continue;
		}
		const FVector End = Ahead * Half + Side * Random.FRandRange(-0.25, 0.25) * Half;
		TArray<FVector> Points;
		FVector Last = From;
		double Total = 0.0;
		constexpr int32 Count = MissionLocal::Checkpoints + 1;
		for (int32 Index = 1; Index <= Count; ++Index)
		{
			const bool bLanding = Index == Count;
			bool bFound = false;
			for (int32 Again = 0; Again < 4 && !bFound; ++Again)
			{
				const FVector Wanted = FMath::Lerp(From, End, static_cast<double>(Index) / Count) + Side * (bLanding ? 0.0 : Random.FRandRange(-8000.0, 8000.0));
				FVector Point;
				double Length = 0.0;
				// The helicopter wants open ground
				if (FindSpot(Wanted, 0.f, 12000.f, !bLanding, Point) && WayLength(Last, Point, Length) && Length > 5000.0)
				{
					Points.Add(Point);
					Last = Point;
					Total += Length;
					bFound = true;
				}
			}
			if (!bFound)
			{
				break;
			}
		}
		const bool bBetter = Points.Num() > BestGoals.Num() || (Points.Num() == BestGoals.Num() && Total < BestLength);
		if (!Points.IsEmpty() && bBetter)
		{
			BestGoals = Points;
			BestStart = From;
			BestLength = Total;
		}
		if (Points.Num() == Count && Total <= MissionLocal::LongestWay)
		{
			break;
		}
	}
	Start = BestStart;
	Goals = MoveTemp(BestGoals);
	if (Goals.IsEmpty())
	{
		UE_LOG(LogGunship, Warning, TEXT("No way through this town: the squad holds where it starts"));
		Goals.Add(Start);
	}
	UE_LOG(LogGunship, Log, TEXT("Route: %d goals, %.0f m"), Goals.Num(), BestLength / 100.0);
}

FVector AMissionDirector::Beside(const FVector& Where, int32 Index, float Distance) const
{
	const UGunshipHub* Hub = GetHub();
	if (Index <= 0)
	{
		return Where;
	}
	// Sunflower: any number fits and nobody shares a place
	const double Angle = Index * 2.399963;
	const FVector Spot = Where + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * Distance * FMath::Sqrt(static_cast<double>(Index));
	return Hub && Hub->Place && !Hub->Place->IsOpen(Spot) ? Where : OnGround(Spot);
}

// ---- The squad

void AMissionDirector::StartMission()
{
	UGunshipHub* Hub = GetHub();
	if (const UGunshipSettings* Settings = UGunshipSettings::Get(this))
	{
		Difficulty = FMath::Clamp(Settings->Difficulty, 0, 2);
	}
	Hub->Kills = Hub->VehicleKills = Hub->Score = 0;
	Hub->MissionTime = 0.f;
	Hub->EndReason = FText::GetEmpty();
	PlanRoute();
	const UGunshipSettings* Picked = UGunshipSettings::Get(this);
	const int32 Mode = Picked ? Picked->FieldOp : 0;
	FieldOp = Mode == 3 && Picked && !Picked->bSquad ? EFieldOp::Air : Mode == 1 ? EFieldOp::Scout : Mode == 2 ? EFieldOp::Relay : EFieldOp::Standard;
	const int32 Flown = UAirSession::GetWish();
	if (Mode == 4 && Flown > 0 && Picked && !Picked->bSquad)
	{
		FieldOp = Flown == 2 ? EFieldOp::Photo : EFieldOp::Rescue;
	}
	else if (Mode == 4 && Flown == 0 && UGroundGame::IsWanted() && GetNetMode() == NM_Standalone)
	{
		FieldOp = EFieldOp::Van;
	}
	else if (Mode == 5 && GetNetMode() == NM_Standalone)
	{
		FieldOp = EFieldOp::Boat;
	}
	Reports = 0;
	const bool bWantedBoat = Mode == 5;
	if (IsJob() && !StartJob())
	{
		UE_LOG(LogGunship, Warning, TEXT("No room for this mission here, it is an escort instead"));
		if (Hub->Force)
		{
			Hub->Force->ClearAll();
		}
		FieldOp = EFieldOp::Standard;
	}
	Middle = Follow = Start;
	if (!IsJob())
	{
		SpawnSquad();
	}
	if (Hub->Force && Hub->Place && !Hub->bZombies && !IsJob())
	{
		// Use a separate random stream so a dry map does not change the mission rolls.
		FRandomStream Patrol(Random.GetCurrentSeed());
		bool bLaunched = false;
		for (int32 Try = 0; Try < 640 && !bLaunched; ++Try)
		{
			const FVector Anchor = Try % 2 ? Start : Goals[0];
			const FVector Candidate = Anchor + FRotator(0, Patrol.FRandRange(-180.f,180.f), 0).Vector() * Patrol.FRandRange(6500.f,22000.f);
			if (FVector::Dist2D(Candidate,Start)<6500.) continue;
			if (AUnitBase* Launch = Hub->Force->SpawnUnit(EUnitKind::Dinghy, ETeam::Hostile, Candidate))
			{
				bLaunched = true;
				UE_LOG(LogGunship, Display, TEXT("Patrol dinghy afloat at %s"), *Launch->GetActorLocation().ToString());
			}
		}
		if (!bLaunched) UE_LOG(LogGunship, Log, TEXT("No patrol launch near route"));
	}
	SetLeg(ELeg::Briefing);
	if (!IsJob())
	{
		SetTask(TEXT("Find the squad: look for the blinking strobes"), Goals[0]);
	}
	ForPlanes([this](APlaneBase& Plane)
	{
		Plane.SetOrbitCenter(Follow);
		Plane.SetInControl(true);
	});
	if (Hub->Plane)
	{
		LastGun = Hub->Plane->GetView().Weapon;
		LastVision = Hub->Plane->GetView().Vision;
	}
	Hub->SetPhase(EMissionPhase::Briefing);
	if (bWantedBoat && FieldOp != EFieldOp::Boat)
	{
		// Before the briefing, which waits for it
		LegTime = -7.f;
		Tell(TEXT("COMMANDER"), GetNetMode() == NM_Standalone ? TEXT("No water here that a boat could use, so you get the gunship. Pick a place with a river, a lake or the sea.")
			: TEXT("The boat is for one player alone. You get the gunship."));
	}
}

void AMissionDirector::SpawnSquad()
{
	UGunshipHub* Hub = GetHub();
	if (!Hub->Force)
	{
		UE_LOG(LogGunship, Error, TEXT("Nobody makes units: this mission is empty and does not end"));
		return;
	}
	for (int32 Index = 0; Index < MissionLocal::SquadSize; ++Index)
	{
		const EUnitKind Kind = Index == 3 ? EUnitKind::Rocketeer : EUnitKind::Rifleman;
		AUnitBase* Unit = nullptr;
		for (int32 Try = 0; Try < 4 && !Unit; ++Try)
		{
			Unit = Hub->Force->SpawnUnit(Kind, ETeam::Friendly, Beside(Start, Index + Try * MissionLocal::SquadSize, 280.f));
		}
		if (Unit)
		{
			FMember& Member = Squad.AddDefaulted_GetRef();
			Member.Unit = Unit;
		}
	}
	Hub->SquadTotal = Hub->SquadAlive = Squad.Num();
	if (Squad.Num() < MissionLocal::SquadSize)
	{
		UE_LOG(LogGunship, Warning, TEXT("Only %d of the squad found room"), Squad.Num());
	}
}

void AMissionDirector::OrderSquad(const FVector& Where)
{
	int32 Index = 0;
	for (const FMember& Member : Squad)
	{
		AUnitBase* Unit = Member.Unit.Get();
		if (Unit && !Member.bDead && Unit->IsAlive())
		{
			Unit->OrderMove(Beside(Where, Index++, 350.f));
		}
	}
}

void AMissionDirector::GatherStragglers()
{
	if (!Goals.IsValidIndex(GoalIndex))
	{
		return;
	}
	int32 Index = 0;
	for (const FMember& Member : Squad)
	{
		AUnitBase* Unit = Member.Unit.Get();
		if (Unit && !Member.bDead && Unit->IsAlive())
		{
			++Index;
			if (Unit->HasArrived() && FVector::Dist2D(Unit->GetActorLocation(), Goals[GoalIndex]) > 3500.0)
			{
				Unit->OrderMove(Beside(Goals[GoalIndex], Index, 350.f));
			}
		}
	}
}

void AMissionDirector::UpdateSquad()
{
	UGunshipHub* Hub = GetHub();
	FVector Sum = FVector::ZeroVector;
	int32 Alive = 0, Seen = 0;
	for (FMember& Member : Squad)
	{
		const AUnitBase* Unit = Member.Unit.Get();
		if (!Member.bDead && Unit && Unit->IsAlive())
		{
			Sum += Unit->GetActorLocation();
			++Seen;
		}
		else if (!Member.bDead && HelicopterDown < 0.f)
		{
			Member.bDead = true;
		}
		// Whoever is gone after the landing without having been killed is on board
		Alive += Member.bDead ? 0 : 1;
	}
	if (Seen > 0)
	{
		Middle = Sum / Seen;
	}
	Hub->SquadAlive = Alive;
	Hub->SquadTotal = Squad.Num();
}

bool AMissionDirector::CheckEnd()
{
	const UGunshipHub* Hub = GetHub();
	if (OwnFireDeaths >= 2 || bHelicopterShot)
	{
		Lose(bHelicopterShot ? TEXT("You shot down the pick-up") : TEXT("Your own fire killed the squad's people"), TEXT("mission_lost_friendly_fire"));
		return true;
	}
	// Nobody is left behind: the loss of one plane is the end
	bool bShotDown = false, bCrashed = false;
	ForPlanes([&](APlaneBase& Plane)
	{
		if (Plane.GetView().Hull <= 0.f)
		{
			bShotDown = true;
			const AAirFlight* Air = Cast<AAirFlight>(&Plane);
			bCrashed |= Air && Air->HasCrashed();
		}
	});
	if (bShotDown)
	{
		Lose(bCrashed ? TEXT("The aircraft crashed") : TEXT("The plane was shot down"), TEXT("mission_lost"));
		return true;
	}
	if (!IsJob() && Hub->Force && Hub->SquadAlive <= 0)
	{
		Lose(Squad.IsEmpty() ? TEXT("The squad could not be put down here") : TEXT("The squad was wiped out"), TEXT("mission_lost"));
		return true;
	}
	return false;
}

// ---- The legs

void AMissionDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UGunshipHub* Hub = GetHub();
	if (!Hub || Leg == ELeg::None)
	{
		return;
	}
	LegTime += DeltaSeconds;
	Tour(DeltaSeconds);
	if (Leg == ELeg::Menu)
	{
		TickMenu();
		return;
	}
	if (Leg == ELeg::Over)
	{
		return;
	}

	SlowTick += DeltaSeconds;
	if (SlowTick >= 0.25f)
	{
		// The circle runs a little ahead of the squad while it walks
		FVector Wanted = Middle;
		if (Leg == ELeg::March)
		{
			Wanted += (Goals[GoalIndex] - Middle).GetClampedToMaxSize2D(6000.0);
		}
		Follow = FMath::VInterpTo(Follow, Wanted, SlowTick, 0.3f);
		SlowTick = 0.f;
		ForPlanes([this](APlaneBase& Plane) { Plane.SetOrbitCenter(OnGround(Follow)); });
		if (!IsJob())
		{
			UpdateSquad();
		}
		if (CheckEnd())
		{
			return;
		}
		WatchPlane();
	}

	if (Leg == ELeg::Briefing)
	{
		TickBriefing();
		return;
	}
	Hub->MissionTime += DeltaSeconds;
	SendGroups();
	DriveTick += DeltaSeconds;
	if (DriveTick >= 0.5f)
	{
		DriveTick = 0.f;
		DriveHostiles();
		WatchFight();
	}
	// Once the helicopter is down the units find their own way in
	GatherTick += DeltaSeconds;
	if (GatherTick >= 8.f && Leg != ELeg::March && HelicopterDown < 0.f)
	{
		GatherTick = 0.f;
		GatherStragglers();
	}

	if (Leg == ELeg::March)
	{
		TickMarch(DeltaSeconds);
	}
	else if (Leg == ELeg::Hold)
	{
		if (FieldOp == EFieldOp::Standard)
		{
			TickHold();
		}
		else
		{
			TickFieldOp(DeltaSeconds);
		}
	}
	else if (Leg == ELeg::Landing)
	{
		TickLanding();
	}
	else if (Leg == ELeg::Job)
	{
		TickJob(DeltaSeconds);
	}
}

void AMissionDirector::TickBriefing()
{
	if (IsJob())
	{
		BriefJob();
		return;
	}
	static const TCHAR* const Lines[3] = {TEXT("brief_1"), TEXT("brief_2"), TEXT("brief_3")};
	static constexpr float Times[3] = {0.8f, 7.5f, 14.f};
	if (BriefLine < 3 && LegTime >= Times[BriefLine])
	{
		Say(Lines[BriefLine]);
		++BriefLine;
	}
	if (LegTime >= 20.f)
	{
		LastShot = Now();
		Say(TEXT("weapons_free"));
		StartMarch(0);
		GetHub()->SetPhase(EMissionPhase::Playing);
	}
}

FString AMissionDirector::Street(const FVector& Where) const
{
	const UGunshipHub* Hub = GetHub();
	const FString Name = Hub && Hub->Place ? Hub->Place->GetStreet(Where) : FString();
	return Name.IsEmpty() ? Name : TEXT(", ") + Name;
}

void AMissionDirector::StartMarch(int32 Index)
{
	SetLeg(ELeg::March);
	GoalIndex = Index;
	const bool bLast = Index == Goals.Num() - 1;
	SetTask(bLast ? TEXT("Cover the squad to the landing zone") + Street(Goals[Index]) : FString::Printf(TEXT("Cover the squad to checkpoint %d of %d%s"), Index + 1, Goals.Num() - 1, *Street(Goals[Index])), Goals[Index]);
	AirReports.Reset();
	FieldProgress = FieldSample = 0.f;
	if (!bLast && FieldOp == EFieldOp::Air)
	{
		SetTask(TEXT("Air Ops | reach the marked site"), Goals[Index]);
	}
	else if (!bLast && FieldOp == EFieldOp::Scout)
	{
		SetTask(TEXT("Scout ahead: aim at marker or move within 12 m"), Goals[Index]);
	}
	else if (!bLast && FieldOp == EFieldOp::Relay)
	{
		SetTask(TEXT("Escort the radio team to the next relay"), Goals[Index]);
	}
	LeftToGoal = FVector::Dist2D(Middle, Goals[Index]);
	NoProgress = 0.f;
	TimesStuck = 0;
	NextAmbient = 8.f;
	OrderSquad(Goals[Index]);
	Say(TEXT("squad_moving"), 20.f);
}

void AMissionDirector::TickMarch(float DeltaSeconds)
{
	const UGunshipHub* Hub = GetHub();
	if (!Hub->Force)
	{
		return;
	}
	if ((FieldOp == EFieldOp::Scout || FieldOp == EFieldOp::Air) && GoalIndex < Goals.Num() - 1)
	{
		TickFieldOp(DeltaSeconds);
	}
	const double Left = FVector::Dist2D(Middle, Goals[GoalIndex]);
	if (Left < 1800.0 || LegTime > 240.f)
	{
		Arrive();
		return;
	}
	if (Left < LeftToGoal - 400.0)
	{
		LeftToGoal = Left;
		NoProgress = 0.f;
	}
	else
	{
		NoProgress += DeltaSeconds;
	}
	if (NoProgress > 10.f && Now() - LastFire < 5.0)
	{
		Say(TEXT("squad_pinned"), 40.f);
	}
	if (NoProgress > 25.f)
	{
		NoProgress = 0.f;
		LeftToGoal = Left;
		++TimesStuck;
		UE_LOG(LogGunship, Log, TEXT("The squad is stuck %.0f m before goal %d, time %d"), Left / 100.0, GoalIndex, TimesStuck);
		if (TimesStuck >= 3)
		{
			Arrive();
			return;
		}
		FVector Nearer;
		double Length = 0.0;
		if (TimesStuck == 2 && FindSpot(Middle + (Goals[GoalIndex] - Middle).GetClampedToMaxSize2D(5000.0), 0.f, 4000.f, false, Nearer) && WayLength(Middle, Nearer, Length))
		{
			Goals[GoalIndex] = Nearer;
			AirReports.Reset();
			FieldProgress = FieldSample = 0.f;
			LeftToGoal = FVector::Dist2D(Middle, Nearer);
			GetHub()->ObjectivePlace = Nearer;
		}
		OrderSquad(Goals[GoalIndex]);
	}
	if (LegTime >= NextAmbient)
	{
		NextAmbient = LegTime + static_cast<float>(Random.FRandRange(9.0, 15.0)) * (Difficulty == 0 ? 1.4f : Difficulty == 2 ? 0.8f : 1.f);
		SendAmbient();
	}
}

void AMissionDirector::Arrive()
{
	const bool bLast = GoalIndex >= Goals.Num() - 1;
	if (FVector::Dist2D(Middle, Goals[GoalIndex]) > 4000.0)
	{
		// They could not get there, so it is here
		FVector Here;
		Goals[GoalIndex] = FindSpot(Middle, 0.f, bLast ? 8000.f : 2500.f, false, Here) ? Here : OnGround(Middle);
		OrderSquad(Goals[GoalIndex]);
		AirReports.Reset();
		FieldProgress = FieldSample = 0.f;
	}
	SetLeg(bLast ? ELeg::Landing : ELeg::Hold);
	GatherTick = 0.f;
	if (bLast)
	{
		SetTask(TEXT("Hold the landing zone until the pick-up is down"), Goals[GoalIndex]);
		Say(TEXT("squad_lz"));
		HelicopterCall = 25.f;
		NextRefill = 30.f;
	}
	else if (FieldOp != EFieldOp::Standard)
	{
		FieldSample = 0.f;
		if (FieldOp == EFieldOp::Relay)
		{
			SendAmbient();
		}
		TickFieldOp(0.f);
		return;
	}
	else
	{
		SetTask(FString::Printf(TEXT("Checkpoint %d of %d: hold off the attack"), GoalIndex + 1, Goals.Num() - 1), Goals[GoalIndex]);
		Say(TEXT("squad_checkpoint"));
	}
	PlanWave(bLast ? MissionLocal::Checkpoints : GoalIndex);
}

void AMissionDirector::SampleAirSite(const FVector& Site, float Step, int32 Quota)
{
	FString Hint = TEXT("Waiting for flight crew");
	float Best = -1.f;
	ForPlanes([&](APlaneBase& Plane)
	{
		if (!Plane.IsPlayerControlled() || Plane.GetView().Hull <= 0.f) return;
		const FVector Here = Plane.GetActorLocation();
		const double Range = FVector::Dist2D(Here, Site);
		const double Height = Here.Z - Site.Z;
		FAirReport& R = AirReports.FindOrAdd(TWeakObjectPtr<APlaneBase>(&Plane));
		FString Action;
		if (AAirFlight* Flight = Cast<AAirFlight>(&Plane))
		{
			if (Flight->bHostile || !Flight->IsUp()) return;
			if (Flight->IsJet())
			{
				// Cross the camera gate, then carry the recording clear of the site.
				if (Range <= 14000.0 && Height >= 5000.0 && Height <= 22000.0)
				{
					R.Work = 0.5f;
				}
				if (R.Work >= 0.5f && Range >= 35000.0 && Height >= 25000.0)
				{
					R.Work = 1.f;
				}
				Action = R.Work > 0.f ? TEXT("Climb 250m+ | exit 350m") : TEXT("Pass 50-220m above site");
			}
			else
			{
				const bool bStable = R.bLocated && Step > 0.f && FVector::Dist(Here, R.Previous) <= 1000.0 * Step;
				if (Step > 0.f)
				{
					R.Previous = Here;
					R.bLocated = true;
					if (Range <= 4000.0 && Height >= 1500.0 && Height <= 6500.0 && bStable)
					{
						R.Work += Step / 6.f;
					}
					else
					{
						R.Work = FMath::Max(0.f, R.Work - Step / 12.f);
					}
				}
				Action = TEXT("Winch | hover 15-65m");
			}
		}
		else if (Cast<AGunshipPawn>(&Plane))
		{
			const FSensorView View = Plane.GetView();
			const bool bThermal = View.Vision == EVision::WhiteHot || View.Vision == EVision::BlackHot;
			if (FVector::Dist(View.Aim, Site) <= 2000.0)
			{
				if (R.Work < 0.5f && bThermal) R.Work = FMath::Min(0.5f, R.Work + Step / 4.f);
				else if (R.Work >= 0.5f && !bThermal) R.Work += Step / 4.f;
			}
			Action = R.Work < 0.5f ? TEXT("Thermal | aim at site") : TEXT("Confirm in TV or NVG");
		}
		else return;
		if (R.Work > Best)
		{
			Best = R.Work;
			Hint = Action;
		}
	});
	FieldProgress = FMath::Max(0.f, Best);
	const FString Clock = Leg == ELeg::March ? FString() : FString::Printf(TEXT(" %ds"), FMath::Max(0, FMath::CeilToInt(90.f - LegTime)));
	SetTask(FString::Printf(TEXT("Air %d/%d%s | %s"), Reports, Quota, *Clock,
		FieldProgress >= 1.f ? TEXT("Secured | cover approach") :
		*FString::Printf(TEXT("%s %d%%"), *Hint, FMath::Max(0, FMath::FloorToInt(Best * 100.f)))), Site);
}

void AMissionDirector::TickFieldOp(float DeltaSeconds)
{
	FieldSample += DeltaSeconds;
	if (DeltaSeconds > 0.f && FieldSample < 0.2f)
	{
		return;
	}
	const float Step = FMath::Min(FieldSample, 0.4f);
	FieldSample = 0.f;
	const FVector Site = Goals[GoalIndex];
	const int32 Quota = FMath::Min(2, Goals.Num() - 1);
	const bool bScout = FieldOp == EFieldOp::Scout;
	const bool bAir = FieldOp == EFieldOp::Air;
	const float Required = bAir ? 1.f : bScout ? 4.f : 20.f;
	if (bAir)
	{
		if (FieldProgress < Required) SampleAirSite(Site, Step, Quota);
		if (Leg == ELeg::March || (FieldProgress < Required && LegTime < 90.f)) return;
	}
	else if (bScout)
	{
		bool bGround = false;
		bool bWatching = false;
		for (TActorIterator<AGroundPawn> It(GetWorld()); It; ++It)
		{
			if (It->IsPlayerControlled())
			{
				bGround = true;
				bWatching |= !It->GetView().bDown && FVector::Dist2D(It->GetActorLocation(), Site) <= 1200.0;
			}
		}
		ForPlanes([&](APlaneBase& Plane)
		{
			if (!bGround || Plane.IsPlayerControlled())
			{
				bWatching |= FVector::Dist(Plane.GetView().Aim, Site) <= 1800.0;
			}
		});
		if (bWatching)
		{
			FieldProgress += Step;
		}
		if (Leg == ELeg::March || (FieldProgress < Required && LegTime < 25.f))
		{
			const FString Clock = Leg == ELeg::March ? FString() : FString::Printf(TEXT(" %ds"), FMath::CeilToInt(25.f - LegTime));
			SetTask(FString::Printf(TEXT("Recon %d/%d%s | aim or enter 12 m | %d%%"), Reports, Quota, *Clock,
				FMath::Min(100, FMath::FloorToInt(100.f * FieldProgress / Required))), Site);
			if (FieldProgress >= Required)
			{
				SetTask(TEXT("Site mapped | cover squad approach"), Site);
			}
			return;
		}
	}
	else
	{
		const bool bBlocked = CountNear(4500.f) > 0;
		if (!bBlocked)
		{
			FieldProgress += Step;
		}
		if (FieldProgress < Required && LegTime < 60.f)
		{
			SetTask(FString::Printf(TEXT("Relay %d/%d %ds | %d%% | %s"), Reports, Quota, FMath::CeilToInt(60.f - LegTime),
				FMath::FloorToInt(100.f * FieldProgress / Required),
				bBlocked ? TEXT("clear squad radius 45 m") : TEXT("transmitting")), Site);
			return;
		}
	}

	if (FieldProgress >= Required)
	{
		++Reports;
		GetHub()->Score += bAir ? 500 : bScout ? 300 : 450;
	}
	if (Reports >= Quota)
	{
		StartMarch(Goals.Num() - 1);
	}
	else if (Reports + Goals.Num() - GoalIndex - 2 >= Quota)
	{
		StartMarch(GoalIndex + 1);
	}
	else
	{
		Lose(bAir ? TEXT("Air survey incomplete") : bScout ? TEXT("Insufficient reconnaissance") : TEXT("Relay network offline"), TEXT("mission_lost"));
	}
}

void AMissionDirector::TickHold()
{
	if (!Groups.IsEmpty() || LegTime < 32.f)
	{
		return;
	}
	const bool bClear = CountNear(30000.f) <= 2;
	if (bClear || LegTime > 105.f)
	{
		if (bClear && HelpingKills >= 2)
		{
			Say(TEXT("squad_thanks"), 30.f);
		}
		StartMarch(GoalIndex + 1);
	}
}

void AMissionDirector::CallHelicopter()
{
	UGunshipHub* Hub = GetHub();
	HelicopterCall = -1.f;
	if (!Hub->Force)
	{
		return;
	}
	++HelicopterCalls;
	CalledAt = LegTime;
	Say(TEXT("helo_inbound"));
	Hub->Force->CallPickup(Goals.Last());
}

void AMissionDirector::TickLanding()
{
	const UGunshipHub* Hub = GetHub();
	if (HelicopterCall >= 0.f && LegTime >= HelicopterCall)
	{
		CallHelicopter();
	}
	// Until it is gone they keep coming, fewer once it is down
	if (LegTime >= NextRefill && Hub->Force)
	{
		NextRefill = LegTime + (HelicopterDown >= 0.f ? 20.f : 13.f);
		if (Hub->Force->CountAlive(ETeam::Hostile) < 12 + Difficulty * 6)
		{
			FGroup& Group = Groups.AddDefaulted_GetRef();
			Group.Count = 3 + Difficulty;
			Group.At = LegTime;
		}
	}
	// The mission ends even if the helicopter has a problem
	const bool bBoardingStuck = HelicopterDown >= 0.f && LegTime > HelicopterDown + 95.f;
	const bool bNeverCame = HelicopterCalls > 0 && HelicopterCall < 0.f && HelicopterDown < 0.f && LegTime > CalledAt + 120.f;
	if (bBoardingStuck && HelicopterCalls < 2)
	{
		// It flew off empty. The next one lands right beside them.
		FVector Here;
		if (FindSpot(Middle, 0.f, 6000.f, false, Here))
		{
			Goals.Last() = Here;
			OrderSquad(Here);
		}
		HelicopterDown = -1.f;
		HelicopterCall = LegTime + 12.f;
		SetTask(TEXT("Hold on: another pick-up is coming"), Goals.Last());
	}
	else if (bBoardingStuck || bNeverCame)
	{
		UE_LOG(LogGunship, Warning, TEXT("The pick-up did not finish (%s), calling it done"), bBoardingStuck ? TEXT("boarding") : TEXT("landing"));
		Win();
	}
}

void AMissionDirector::HandlePickup(bool bLeft)
{
	if (Leg != ELeg::Landing)
	{
		return;
	}
	if (!bLeft)
	{
		HelicopterDown = LegTime;
		SetTask(TEXT("Cover the squad while it boards"), Goals.Last());
		Say(TEXT("helo_landing"));
		return;
	}
	Say(TEXT("squad_aboard"));
	Say(TEXT("helo_leaving"));
	UpdateSquad();
	if (!CheckEnd())
	{
		Win();
	}
}

void AMissionDirector::Win()
{
	UGunshipHub* Hub = GetHub();
	Hub->Score += Hub->SquadAlive * 500;
	SetLeg(ELeg::Over);
	SetTask(FString());
	ForPlanes([](APlaneBase& Plane) { Plane.SetInControl(false); });
	Say(TEXT("mission_won"));
	UE_LOG(LogGunship, Log, TEXT("Won after %.0f s, %d of %d alive, score %d"), Hub->MissionTime, Hub->SquadAlive, Hub->SquadTotal, Hub->Score);
	Hub->SetPhase(EMissionPhase::Won);
}

void AMissionDirector::Lose(const FString& Reason, FName Line)
{
	UGunshipHub* Hub = GetHub();
	SetLeg(ELeg::Over);
	SetTask(FString());
	Hub->EndReason = FText::FromString(Reason);
	ForPlanes([](APlaneBase& Plane) { Plane.SetInControl(false); });
	Say(Line);
	UE_LOG(LogGunship, Log, TEXT("Lost after %.0f s: %s"), Hub->MissionTime, *Reason);
	Hub->SetPhase(EMissionPhase::Lost);
}

// ---- The others

void AMissionDirector::PlanWave(int32 Number)
{
	const bool bHorde = GetHub()->bZombies;
	if (!bHorde) GetHub()->OnAirWave.Broadcast(Number);
	const float Scale = Difficulty == 0 ? 0.7f : Difficulty == 2 ? 1.35f : 1.f;
	const auto Add = [this, Scale](EUnitKind Kind, int32 Count, float At, int32 Riders = 0)
	{
		FGroup& Group = Groups.AddDefaulted_GetRef();
		Group.Kind = Kind;
		// Single vehicles stay single, people grow with the difficulty
		Group.Count = Count > 1 ? FMath::Max(FMath::RoundToInt32(Count * Scale), 1) : Count;
		Group.Riders = Riders > 0 ? FMath::Max(FMath::RoundToInt32(Riders * Scale), 2) : 0;
		Group.At = At;
	};
	if (bHorde)
	{
		for (int32 Pack = 0; Pack < 4 + FMath::Min(Number, 2); ++Pack)
			Add(EUnitKind::Rifleman, 6 + FMath::Min(Number, 3), 2.f + Pack * 7.f);
		return;
	}
	switch (Number)
	{
	case 0:
		Add(EUnitKind::Rifleman, 5, 3.f);
		Add(EUnitKind::Rifleman, 5, 12.f);
		Add(EUnitKind::Technical, 1, 22.f);
		break;

	case 1:
		Add(EUnitKind::Rifleman, 6, 3.f);
		Add(EUnitKind::Rocketeer, 2, 10.f);
		Add(EUnitKind::Truck, 1, 14.f, 6);
		if (Difficulty > 0)
		{
			Add(EUnitKind::MissileTeam, 1, 20.f);
		}
		Add(EUnitKind::Technical, 1, 26.f);
		break;

	case 2:
		Add(EUnitKind::Rifleman, 6, 3.f);
		Add(EUnitKind::Technical, 1, 8.f);
		Add(EUnitKind::Truck, 1, 14.f, 6);
		Add(EUnitKind::Armor, 1, 20.f);
		Add(EUnitKind::Rocketeer, 3, 26.f);
		Add(EUnitKind::MissileTeam, 1, 30.f);
		break;

	default:
		Add(EUnitKind::Rifleman, 6, 2.f);
		Add(EUnitKind::Technical, 1, 8.f);
		Add(EUnitKind::Truck, 1, 13.f, 7);
		Add(EUnitKind::MissileTeam, 1, 18.f);
		Add(EUnitKind::Armor, 1, 24.f);
		Add(EUnitKind::Rocketeer, 3, 30.f);
		Add(EUnitKind::Truck, 1, 38.f, 7);
		if (Difficulty == 2)
		{
			Add(EUnitKind::Armor, 1, 44.f);
		}
		break;
	}
}

void AMissionDirector::SendGroups()
{
	const UGunshipHub* Hub = GetHub();
	if (!Hub->Force)
	{
		Groups.Reset();
		return;
	}
	// One group in a frame is enough
	const int32 Index = Groups.IndexOfByPredicate([this](const FGroup& Group) { return LegTime >= Group.At; });
	if (Index == INDEX_NONE)
	{
		return;
	}
	const FGroup Group = Groups[Index];
	Groups.RemoveAt(Index);
	// With no room for them they stay away: waiting for room would hold up the squad
	if (Hub->Force->CountAlive(ETeam::Hostile) + Group.Count + Group.Riders <= MissionLocal::MostHostiles)
	{
		// The radio waits until they are really there, see WatchFight
		SendGroup(Group);
	}
}

bool AMissionDirector::FindHouse(FVector& OutInside, FVector& OutDoor)
{
	const UGunshipHub* Hub = GetHub();
	if (!Hub->Place)
	{
		return false;
	}
	const FVector Eyes = Middle + FVector(0.0, 0.0, 160.0);
	bool bFound = false;
	for (int32 Try = 0; Try < 8; ++Try)
	{
		if (!Hub->Place->FindDoor(Middle, Hub->bZombies ? 5500.f : MissionLocal::NearestSpawn,
			Hub->bZombies ? 12500.f : MissionLocal::FarthestSpawn, Random, OutInside, OutDoor))
		{
			break;
		}
		bFound = true;
		// Best where the squad does not look at the door
		if (GetWorld()->LineTraceTestByChannel(Eyes, OutDoor + FVector(0.0, 0.0, 160.0), ECC_Visibility))
		{
			break;
		}
	}
	return bFound;
}

bool AMissionDirector::FindWayIn(FVector& Out)
{
	const UGunshipHub* Hub = GetHub();
	if (!Hub->Place)
	{
		return FindSpot(Middle, MissionLocal::NearestSpawn, MissionLocal::FarthestSpawn, true, Out);
	}
	const double Edge = Hub->Place->GetExtent();
	double Best = -1.0;
	for (int32 Try = 0; Try < 60; ++Try)
	{
		FVector Spot;
		if (!Hub->Place->FindRoadPoint(Middle, MissionLocal::NearestSpawn, Edge * 3.0, Random, Spot))
		{
			break;
		}
		const double Out01 = FMath::Max(FMath::Abs(Spot.X), FMath::Abs(Spot.Y)) / Edge;
		if (Out01 > Best)
		{
			Best = Out01;
			Out = Spot;
		}
		if (Out01 > 0.96)
		{
			break;
		}
	}
	return Best > 0.8;
}

bool AMissionDirector::SendGroup(const FGroup& Group)
{
	// Nobody appears in the open: people come out of houses, vehicles drive in from the edge of the town
	UGunshipHub* Hub = GetHub();
	const bool bVehicle = MissionLocal::IsVehicle(Group.Kind);
	FVector Inside, Spot = FVector::ZeroVector;
	const bool bHouse = !bVehicle && FindHouse(Inside, Spot);
	if (!bHouse && !(Hub->bZombies ? FindSpot(Middle, 8500.f, 17500.f, false, Spot) : FindWayIn(Spot)))
	{
		UE_LOG(LogGunship, Log, TEXT("No house and no road for a group"));
		return false;
	}
	if (!Hub->bZombies && !bHouse && (!bVehicle || Group.Kind == EUnitKind::Truck))
	{
		// No house left for them: they get a lift
		UE_LOG(LogGunship, Log, TEXT("Sent a truck in by road, %.0f m from the middle"), Spot.Size2D() * 0.01);
		return Hub->Force->SpawnTruck(Spot, Middle, bVehicle ? Group.Riders : Group.Count) != nullptr;
	}
	int32 Sent = 0;
	for (int32 Index = 0; Index < Group.Count; ++Index)
	{
		AUnitBase* Unit = Hub->Force->SpawnUnit(Group.Kind, ETeam::Hostile, bHouse ? Spot : Beside(Spot, Index, 1200.f));
		if (!Unit)
		{
			continue;
		}
		if (bHouse)
		{
			// One after the other through the same door
			Unit->LeaveHouse(Inside, Spot, 0.5f + Index * 0.7f);
		}
		++Sent;
		FVector Target;
		if (!Hub->bZombies && Group.Kind != EUnitKind::MissileTeam && FindSpot(Middle, 3000.f, 9000.f, false, Target))
		{
			Unit->OrderMove(Target);
			LastOrder.Add(Unit, Now());
		}
	}
	UE_LOG(LogGunship, Log, TEXT("Sent %d %s, %.0f m from the squad"), Sent, bHouse ? TEXT("out of a house") : Hub->bZombies ? TEXT("on foot") : TEXT("in by road"), FVector::Dist2D(Middle, Spot) * 0.01);
	return Sent > 0;
}

void AMissionDirector::SendAmbient()
{
	const UGunshipHub* Hub = GetHub();
	if (!Hub->Force || Hub->Force->CountAlive(ETeam::Hostile) >= 10 + Difficulty * 6)
	{
		return;
	}
	FGroup& Group = Groups.AddDefaulted_GetRef();
	Group.At = LegTime;
	if (Hub->bZombies)
	{
		Group.Kind = EUnitKind::Rifleman;
		Group.Count = Random.RandRange(5, 8);
		return;
	}
	const float Dice = Random.FRand();
	if (GoalIndex > 0 && Dice < 0.18f)
	{
		Group.Kind = EUnitKind::Technical;
	}
	else if (GoalIndex > 0 && Difficulty > 0 && Dice < 0.3f)
	{
		Group.Kind = EUnitKind::MissileTeam;
	}
	else
	{
		Group.Count = Random.RandRange(2, 4);
	}
}

void AMissionDirector::DriveHostiles()
{
	const UGunshipHub* Hub = GetHub();
	if (Hub->bZombies) return; // Each infected tracks its own nearest squad member.
	if (!Hub->Force)
	{
		return;
	}
	TArray<AUnitBase*> Units;
	Hub->Force->GetUnits(ETeam::Hostile, Units);
	const double Time = Now();
	// The squad moves on, so everybody needs a new order now and then. Looking for ways costs time: only two at once.
	int32 Orders = 0;
	for (int32 Step = 0; Step < Units.Num() && Orders < 2; ++Step)
	{
		AUnitBase* Unit = Units[++DriveIndex % Units.Num()];
		if (!Unit || !Unit->IsAlive() || Unit->Kind == EUnitKind::MissileTeam || Unit->Kind == EUnitKind::Truck || FVector::Dist2D(Unit->GetActorLocation(), Middle) < 10000.0)
		{
			continue;
		}
		const double* Last = LastOrder.Find(Unit);
		if (Last && Time - *Last < (Unit->HasArrived() ? 4.0 : 18.0))
		{
			continue;
		}
		FVector Target;
		if (FindSpot(Middle, 3000.f, 9000.f, false, Target))
		{
			Unit->OrderMove(Target);
			LastOrder.Add(Unit, Time);
			++Orders;
		}
	}
	if (LastOrder.Num() > 100)
	{
		for (auto It = LastOrder.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
	}
}

int32 AMissionDirector::CountNear(float Distance) const
{
	const UGunshipHub* Hub = GetHub();
	int32 Count = 0;
	if (Hub->Force)
	{
		TArray<AUnitBase*> Units;
		Hub->Force->GetUnits(ETeam::Hostile, Units);
		for (const AUnitBase* Unit : Units)
		{
			// Missile teams are after the plane, and an empty truck is just a truck
			if (Unit && Unit->IsAlive() && Unit->Kind != EUnitKind::MissileTeam && Unit->Kind != EUnitKind::Truck && FVector::Dist2D(Unit->GetActorLocation(), Middle) < Distance)
			{
				++Count;
			}
		}
	}
	return Count;
}

// ---- What happens

void AMissionDirector::Say(FName Line, float Pause)
{
	// The gunship's crew is not on this radio
	if (Driver || Skipper)
	{
		return;
	}
	UGunshipHub* Hub = GetHub();
	const double Time = Now();
	const double* Last = LastSaid.Find(Line);
	if (!Hub || (Last && Time - *Last < Pause))
	{
		return;
	}
	LastSaid.Add(Line, Time);
	UE_LOG(LogGunship, Log, TEXT("Says %s: enemies within 100 m %d, 200 m %d, last fire on the squad %.1f s ago"), *Line.ToString(), CountNear(10000.f), CountNear(20000.f), Time - LastFire);
	Hub->Radio(Line);
}

void AMissionDirector::HandleGroundShot(const FVector& From, const FVector& To, ETeam Team)
{
	if (Team != ETeam::Hostile || Leg == ELeg::None || Leg == ELeg::Menu || Leg == ELeg::Over)
	{
		return;
	}
	for (const FMember& Member : Squad)
	{
		const AUnitBase* Unit = Member.Unit.Get();
		if (Unit && !Member.bDead && FMath::PointDistToSegment(Unit->GetActorLocation() + FVector(0.0, 0.0, 100.0), From, To) < MissionLocal::CloseShot)
		{
			const double Time = Now();
			if (Time - LastFire > 15.0)
			{
				FireSince = Time;
			}
			LastFire = Time;
			return;
		}
	}
}

void AMissionDirector::WatchFight()
{
	const UGunshipHub* Hub = GetHub();
	const double Time = Now();
	if (Time - LastFire < 1.5 && FireSince >= 0.0)
	{
		// Once for each fight, when it begins
		FireSince = -100.0;
		Say(TEXT("squad_contact"), 25.f);
	}
	if (Hub->Force)
	{
		TArray<AUnitBase*> Units;
		Hub->Force->GetUnits(ETeam::Hostile, Units);
		for (AUnitBase* Unit : Units)
		{
			if (!Unit || !Unit->IsAlive() || !MissionLocal::IsVehicle(Unit->Kind) || VehiclesTold.Contains(Unit))
			{
				continue;
			}
			const double Way = FVector::Dist2D(Unit->GetActorLocation(), Middle);
			const double* Before = VehicleWay.Find(Unit);
			const bool bArmor = Unit->Kind == EUnitKind::Armor;
			// Coming closer, or a gun that is already near enough
			if (Before && Way < MissionLocal::VehicleNear * (bArmor ? 1.3 : 1.0) && (Way < *Before - 100.0 || (Unit->Kind != EUnitKind::Truck && Way < 9000.0)))
			{
				VehiclesTold.Add(Unit);
				Say(bArmor ? TEXT("squad_armor") : TEXT("squad_vehicle"), 20.f);
			}
			VehicleWay.Add(Unit, Way);
		}
	}

	bool bSky = false;
	for (TActorIterator<AAirFlight> It(GetWorld()); It; ++It)
	{
		if (!It->bHostile || !It->IsUp())
		{
			continue;
		}
		const double Way = FVector::Dist(It->GetActorLocation(), Middle);
		bSky |= Way < MissionLocal::JetNear;
		if (Way < (It->IsJet() ? MissionLocal::JetNear : MissionLocal::HelicopterNear))
		{
			Say(It->IsJet() ? TEXT("air_jet") : TEXT("air_helicopter"), 70.f);
		}
	}
	if (ClearSkyAt >= 0.0 && Time > ClearSkyAt)
	{
		ClearSkyAt = -1.0;
		if (!bSky)
		{
			Say(TEXT("squad_air_clear"));
		}
	}
}

void AMissionDirector::HandleAirKill(bool bJet)
{
	UGunshipHub* Hub = GetHub();
	if (!Hub || Leg == ELeg::None || Leg == ELeg::Menu || Leg == ELeg::Over)
	{
		return;
	}
	if (Now() - Hub->SquadAirHit < 0.5)
	{
		UE_LOG(LogGunship, Log, TEXT("The squad shot down the %s"), bJet ? TEXT("jet") : TEXT("helicopter"));
		Say(TEXT("squad_air_kill"));
		ClearSkyAt = Now() + 6.0;
		return;
	}
	++Hub->VehicleKills;
	Hub->Score += bJet ? 600 : 400;
	Say(TEXT("good_hit"), 3.f);
}

void AMissionDirector::HandleKill(AUnitBase* Unit, const FBlast& Cause)
{
	UGunshipHub* Hub = GetHub();
	if (!Unit || !Hub || Leg == ELeg::None || Leg == ELeg::Menu || Leg == ELeg::Over)
	{
		return;
	}
	const bool bPlayer = MissionLocal::IsPlayers(Cause);
	if (Unit->Team == ETeam::Friendly)
	{
		if (Unit->Kind == EUnitKind::Helicopter)
		{
			bHelicopterShot = bHelicopterShot || bPlayer;
			if (!bPlayer && Leg == ELeg::Landing)
			{
				// Send another one
				HelicopterDown = -1.f;
				HelicopterCall = LegTime + 15.f;
				SetTask(TEXT("Hold on: another pick-up is coming"), Goals.Last());
			}
		}
		else
		{
			for (FMember& Member : Squad)
			{
				if (Member.Unit.Get() == Unit)
				{
					Member.bDead = true;
				}
			}
			OwnFireDeaths += bPlayer ? 1 : 0;
			Say(TEXT("squad_man_down"), 4.f);
		}
		if (bPlayer)
		{
			Hub->Score -= 500;
			Say(TEXT("friendly_hit"));
		}
		// The end is checked in Tick, not in the middle of somebody else's explosion
		return;
	}
	if (!bPlayer)
	{
		return;
	}
	if (Unit->Team == ETeam::Civilian)
	{
		Hub->Score -= 300;
		return;
	}

	const double Time = Now();
	Streak = Time - LastKill < 1.5 ? Streak + 1 : 1;
	LastKill = Time;
	HelpingKills += FVector::Dist2D(Unit->GetActorLocation(), Middle) < MissionLocal::HelpNear ? 1 : 0;
	Hub->Score += MissionLocal::Worth(Unit->Kind) + (Streak - 1) * 50;
	if (MissionLocal::IsVehicle(Unit->Kind))
	{
		++Hub->VehicleKills;
		Say(TEXT("kill_vehicle"), 5.f);
	}
	else
	{
		++Hub->Kills;
		if (Streak == 3)
		{
			Say(TEXT("kill_multi"), 8.f);
		}
		else if (Streak == 1)
		{
			// Only now and then, or it never stops
			Say(Random.FRand() < 0.7f ? TEXT("kill_1") : TEXT("good_hit"), 14.f);
		}
	}
}

void AMissionDirector::HandleBlast(const FBlast& Blast)
{
	if (!MissionLocal::IsPlayers(Blast) || Blast.Weapon == EGunWeapon::Gun25 || Leg == ELeg::None || Leg == ELeg::Menu || Leg == ELeg::Over)
	{
		return;
	}
	for (const FMember& Member : Squad)
	{
		const AUnitBase* Unit = Member.Unit.Get();
		if (Unit && !Member.bDead && FVector::Dist(Unit->GetActorLocation(), Blast.Location) < Blast.Radius * 2.f)
		{
			Say(TEXT("danger_close"), 12.f);
			return;
		}
	}
	if (CheckMissAt < 0.0)
	{
		CheckMissAt = Now() + 0.7;
		MissPlace = Blast.Location;
	}
}

void AMissionDirector::HandleShot(EGunWeapon Weapon, const FVector& Muzzle)
{
	LastShot = Now();
	if (Weapon == EGunWeapon::Gun105)
	{
		Say(TEXT("reload_105"), 25.f);
	}
}

void AMissionDirector::HandleMissile(const FVector& From)
{
	if (const UGunshipHub* Hub = GetHub(); Hub && Hub->IsMissileForMe())
	{
		Say(TEXT("missile_warning"), 4.f);
	}
}

void AMissionDirector::HandleVision(EVision Vision)
{
	const bool bWasHot = LastVision == EVision::WhiteHot || LastVision == EVision::BlackHot;
	const bool bHot = Vision == EVision::WhiteHot || Vision == EVision::BlackHot;
	if (Leg != ELeg::None && Leg != ELeg::Menu && Leg != ELeg::Over && Vision != LastVision)
	{
		if (Vision == EVision::Night)
		{
			Say(TEXT("vision_night"), 6.f);
		}
		else if (bHot && !bWasHot)
		{
			Say(TEXT("vision_thermal"), 6.f);
		}
	}
	LastVision = Vision;
}

void AMissionDirector::WatchPlane()
{
	const UGunshipHub* Hub = GetHub();
	const double Time = Now();
	if (Hub->Plane)
	{
		const FSensorView View = Hub->Plane->GetView();
		if (View.Weapon != LastGun)
		{
			LastGun = View.Weapon;
			Say(LastGun == EGunWeapon::Gun25 ? TEXT("gun_25") : LastGun == EGunWeapon::Gun40 ? TEXT("gun_40") : TEXT("gun_105"), 25.f);
		}
		const bool bHit = View.Hull < LastHull - 0.01f;
		if (bHit)
		{
			Say(TEXT("plane_hit"));
		}
		if (bMissile && !View.bMissileComing && !bHit && Hub->Plane->AreFlaresOut())
		{
			Say(TEXT("missile_defeated"));
		}
		bMissile = View.bMissileComing;
		LastHull = View.Hull;
	}
	if (CheckMissAt >= 0.0 && Time > CheckMissAt)
	{
		// Only if there was something to hit
		if (LastKill < CheckMissAt - 0.8 && Hub->Force)
		{
			TArray<AUnitBase*> Units;
			Hub->Force->GetUnits(ETeam::Hostile, Units);
			for (const AUnitBase* Unit : Units)
			{
				if (Unit && FVector::Dist2D(Unit->GetActorLocation(), MissPlace) < 4500.0)
				{
					Say(TEXT("miss"), 25.f);
					break;
				}
			}
		}
		CheckMissAt = -1.0;
	}
	if (Leg != ELeg::Briefing && Time - LastShot > 35.0)
	{
		Say(TEXT("idle_1"), 45.f);
	}
}

void AMissionDirector::Tour(float DeltaSeconds)
{
	if (TourName.IsEmpty())
	{
		return;
	}
	TourTime += DeltaSeconds;
	++TourFrames;
	UGunshipHub* Hub = GetHub();
	// Saving a picture takes a while itself, that is not the game
	if (TourTime > TourShots * TourEvery + 1.f)
	{
		TourWorst = FMath::Max(TourWorst, DeltaSeconds);
	}
	if (TourShots < 12 && TourTime >= (TourShots + 1) * TourEvery)
	{
		++TourShots;
		UE_LOG(LogGunship, Display, TEXT("Tour %d: %.0f fps, worst frame %.0f ms, phase %d, squad %d of %d, kills %d, time %.0f"), TourShots, TourFrames / TourEvery, TourWorst * 1000.f,
			static_cast<int32>(Hub ? Hub->Phase : EMissionPhase::Loading), Hub ? Hub->SquadAlive : 0, Hub ? Hub->SquadTotal : 0, Hub ? Hub->Kills : 0, Hub ? Hub->MissionTime : 0.f);
		TourFrames = 0;
		TourWorst = 0.f;
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tour") / FString::Printf(TEXT("%s_%02d.png"), *TourName, TourShots));
		FScreenshotRequest::RequestScreenshot(File, true, false);
	}
	// A moment after the picture was taken, so the next mode has time to settle
	else if (bTourVisions && Hub && Hub->Plane && TourShots > 0 && TourVision != TourShots && TourTime >= TourShots * TourEvery + 0.5f)
	{
		TourVision = TourShots;
		Hub->Plane->SetVision(static_cast<EVision>(TourShots % 4));
	}
	else if (TourShots >= 12 && TourTime >= 12.f * TourEvery + 3.f)
	{
		TourName.Reset();
		FPlatformMisc::RequestExit(false);
	}
}
