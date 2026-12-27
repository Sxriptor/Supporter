// Two missions that are about flying, without a squad to follow: One Seat Left for a helicopter, Last Light for a jet.

#include "Mission/MissionDirector.h"

#include "Air/AirFlight.h"
#include "EngineUtils.h"
#include "Gunship.h"
#include "Look/SkyRig.h"
#include "Shared/GunshipHub.h"
#include "Units/SoldierUnit.h"

namespace JobLocal
{
	static constexpr int32 Seats = 4;
	/** How near and how low to take people in, cm. */
	static constexpr double DoorWay = 4000.0, DoorHeight = 1200.0, PadWay = 3000.0;
	static constexpr double GateWay = 15000.0, LeadIn = 140000.0, OffLine = 20000.0;
	/** A strip can be joined up to here, and this much of it in one go is enough. */
	static constexpr double LastJoin = 0.42, Enough = 0.55;
	static constexpr double Lowest = 8000.0, Highest = 28000.0;
	static const TCHAR* const Names[3] = {TEXT("THE MEDICS"), TEXT("THE MECHANICS"), TEXT("THE WOUNDED")};
	static constexpr int32 People[3] = {2, 2, 3};

	static FString Clock(float Seconds)
	{
		const int32 Left = FMath::Max(0, FMath::CeilToInt(Seconds));
		return FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60);
	}
}

void AMissionDirector::Tell(const TCHAR* Who, const FString& Words) const
{
	GetHub()->Say(FText::FromString(Who), FText::FromString(Words), 5.5f);
}

bool AMissionDirector::FindLanding(const FVector& Near, float MaxDistance, FVector& Out)
{
	const UGunshipHub* Hub = GetHub();
	bool bAny = false;
	for (int32 Try = 0; Try < 24; ++Try)
	{
		FVector Spot;
		if (!FindSpot(Near, 0.f, MaxDistance, false, Spot))
		{
			continue;
		}
		// Room for the rotor
		bool bRoom = true;
		for (int32 Side = 0; Side < 8 && bRoom && Hub->Place; ++Side)
		{
			bRoom = Hub->Place->IsOpen(Spot + FRotator(0, Side * 45, 0).Vector() * 1000.0);
		}
		if (!bAny || bRoom)
		{
			Out = OnGround(Spot);
			bAny = true;
		}
		if (bRoom)
		{
			return true;
		}
	}
	return bAny;
}

bool AMissionDirector::StartJob()
{
	if (FieldOp == EFieldOp::Van)
	{
		return StartVan();
	}
	if (FieldOp == EFieldOp::Boat)
	{
		return StartBoat();
	}
	UGunshipHub* Hub = GetHub();
	const double Reach = FMath::Min((Hub->Place ? Hub->Place->GetExtent() : 80000.0) * 0.6, 48000.0);
	const double Turn = Random.FRandRange(0.0, 360.0);
	Cabins.Reset();
	Cameras.Reset();
	JobSaved = JobTotal = 0;
	if (FieldOp == EFieldOp::Photo)
	{
		for (int32 Index = 0; Index < 3; ++Index)
		{
			FStrip& Strip = Strips[Index];
			Strip = FStrip();
			// The last one is short, and the air over it is rough
			const double Half = Index == 2 ? 40000.0 : 70000.0;
			const FVector Along = FRotator(0, Turn + Index * 60.0, 0).Vector();
			const FVector Side(-Along.Y, Along.X, 0.0);
			const FVector Middle2 = Side * (Index == 0 ? -0.8 : Index == 1 ? 0.8 : 0.1) * Reach;
			Strip.Ends[0] = OnGround(Middle2 - Along * Half) + FVector(0, 0, 17000);
			Strip.Ends[1] = OnGround(Middle2 + Along * Half) + FVector(0, 0, 17000);
		}
		Home = OnGround(FRotator(0, Turn + 200.0, 0).Vector() * 110000.0) + FVector(0, 0, 20000);
		JobTime = Difficulty == 0 ? 200.f : Difficulty == 2 ? 105.f : 150.f;
		Hub->SquadAlive = Hub->SquadTotal = 0;
		Start = OnGround(FVector::ZeroVector);
		SetTask(TEXT("Photo flight: two strips, then home before dark"), Strips[0].Ends[0]);
		return true;
	}

	if (!Hub->Force)
	{
		return false;
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FStranded& Group = Stranded[Index];
		Group = FStranded();
		if (!FindLanding(FRotator(0, Turn + Index * 120.0, 0).Vector() * Reach * 0.8, 12000.f, Group.Place))
		{
			return false;
		}
		for (int32 Man = 0; Man < JobLocal::People[Index]; ++Man)
		{
			if (AUnitBase* Unit = Hub->Force->SpawnUnit(EUnitKind::Rifleman, ETeam::Friendly, Beside(Group.Place, Man + 1, 600.f)))
			{
				Group.People.Add(Unit);
				++JobTotal;
			}
		}
	}
	// The hospital is out of the way, the yard in the middle of things but blocked
	if (JobTotal == 0 || !FindLanding(FRotator(0, Turn + 60.0, 0).Vector() * Reach * 1.5, 14000.f, Pads[0]) || !FindLanding(FVector::ZeroVector, 9000.f, Pads[1]))
	{
		return false;
	}
	bYardOpen = bMedic = false;
	NextBleed = 55.f;
	JobTime = Difficulty == 0 ? 390.f : Difficulty == 2 ? 230.f : 290.f;
	Start = Stranded[0].Place;
	Hub->SquadAlive = Hub->SquadTotal = JobTotal;
	SetTask(TEXT("Rescue: land beside the people, four seats"), Stranded[0].Place);
	return true;
}

void AMissionDirector::BriefJob()
{
	if (FieldOp == EFieldOp::Van)
	{
		BriefVan();
		return;
	}
	if (FieldOp == EFieldOp::Boat)
	{
		BriefBoat();
		return;
	}
	const bool bPhoto = FieldOp == EFieldOp::Photo;
	if (BriefLine == 0 && LegTime > 0.8f)
	{
		++BriefLine;
		Tell(TEXT("COMMANDER"), bPhoto ? TEXT("The light is going. Fly along two of the three strips, wings level, then bring the film home.")
			: TEXT("Seven people are cut off down there, and you have four seats. Who goes first is up to you."));
	}
	else if (BriefLine == 1 && LegTime > 7.f)
	{
		++BriefLine;
		Tell(TEXT("COMMANDER"), bPhoto ? TEXT("The short strip is quick, but the air over it is rough.")
			: TEXT("A medic keeps the wounded alive. The mechanics can open a landing yard much closer than the hospital."));
	}
	else if (LegTime > 13.f)
	{
		LastShot = Now();
		SetLeg(ELeg::Job);
		NextAmbient = 15.f;
		JobTick = 0.f;
		GetHub()->SetPhase(EMissionPhase::Playing);
	}
}

void AMissionDirector::EndJob(bool bWon, const FString& Words)
{
	UGunshipHub* Hub = GetHub();
	SetLeg(ELeg::Over);
	SetTask(FString());
	Hub->EndReason = FText::FromString(Words);
	ForPlanes([](APlaneBase& Plane) { Plane.SetInControl(false); });
	Tell(TEXT("COMMANDER"), Words + (bWon ? FieldOp == EFieldOp::Van || FieldOp == EFieldOp::Boat ? TEXT(". Good driving.") : TEXT(". Good flying.") : TEXT(". Come home.")));
	UE_LOG(LogGunship, Display, TEXT("%s after %.0f s: %s, score %d"), bWon ? TEXT("Won") : TEXT("Lost"), Hub->MissionTime, *Words, Hub->Score);
	Hub->SetPhase(bWon ? EMissionPhase::Won : EMissionPhase::Lost);
}

void AMissionDirector::TickJob(float DeltaSeconds)
{
	// The crew has better things to do than look for a squad
	LastShot = Now();
	JobTick += DeltaSeconds;
	if (JobTick < 0.1f)
	{
		return;
	}
	const float Step = JobTick;
	JobTick = 0.f;
	if (FieldOp == EFieldOp::Van)
	{
		TickVan(Step);
	}
	else if (FieldOp == EFieldOp::Boat)
	{
		TickBoat(Step);
	}
	else if (FieldOp == EFieldOp::Photo)
	{
		TickPhoto(Step);
	}
	else
	{
		TickRescue(Step);
	}
}

// ---- One Seat Left

void AMissionDirector::TickRescue(float Step)
{
	UGunshipHub* Hub = GetHub();
	int32 Waiting = 0, Aboard = 0;
	for (FStranded& Group : Stranded)
	{
		Group.People.RemoveAll([](const TWeakObjectPtr<AUnitBase>& Unit) { return !Unit.IsValid() || !Unit->IsAlive(); });
		Waiting += Group.People.Num();
	}
	if (!bMedic && !Stranded[2].People.IsEmpty() && LegTime > NextBleed)
	{
		NextBleed = LegTime + 45.f;
		if (AGroundUnit* Unit = Cast<AGroundUnit>(Stranded[2].People.Last().Get()))
		{
			FBlast Wound;
			Wound.Team = ETeam::Hostile;
			Wound.Weapon = EGunWeapon::Ground;
			Wound.Location = Unit->GetActorLocation();
			Wound.Damage = 1000.f;
			Unit->Hurt(Wound.Damage, Wound);
		}
	}

	const AAirFlight* Leader = nullptr;
	int32 LeaderSeats = 0;
	FString Doing;
	for (TActorIterator<AAirFlight> It(GetWorld()); It; ++It)
	{
		AAirFlight& Plane = **It;
		if (Plane.bHostile || Plane.IsJet() || !Plane.IsUp() || !Plane.IsPlayerControlled())
		{
			continue;
		}
		FCabin& Cabin = Cabins.FindOrAdd(&Plane);
		const FVector Here = Plane.GetActorLocation();
		const double Speed = Cabin.bSeen ? FVector::Dist(Here, Cabin.Last) / Step : 10000.0;
		Cabin.Last = Here;
		Cabin.bSeen = true;
		const FVector Below = OnGround(Here);
		const bool bLow = Here.Z - Below.Z < JobLocal::DoorHeight;
		const bool bStill = bLow && Speed < 400.0;
		FString Now2;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			FStranded& Group = Stranded[Index];
			const bool bHere = FVector::Dist2D(Here, Group.Place) < JobLocal::DoorWay;
			if (!bHere || Group.People.IsEmpty())
			{
				continue;
			}
			const bool bOpen = bStill && Cabin.Seats < JobLocal::Seats;
			Now2 = bOpen ? TEXT("HOLD IT THERE, THEY ARE COMING") : Cabin.Seats >= JobLocal::Seats ? TEXT("NO SEAT LEFT") : bLow ? TEXT("HOLD IT STILL") : TEXT("LOWER, BELOW 12 M");
			for (int32 Man = Group.People.Num() - 1; Man >= 0; --Man)
			{
				ASoldierUnit* Soldier = Cast<ASoldierUnit>(Group.People[Man].Get());
				if (!Soldier)
				{
					continue;
				}
				if (!bOpen || Cabin.Seats >= JobLocal::Seats)
				{
					Soldier->StopBoarding();
				}
				else if (FVector::Dist2D(Soldier->GetActorLocation(), Here) < 800.0)
				{
					Group.People.RemoveAt(Man);
					Soldier->Retire();
					++Cabin.Seats;
					Hub->Score += 100;
					if (Index == 0 && !bMedic)
					{
						bMedic = true;
						Tell(TEXT("MEDIC"), TEXT("I'm in. I'll talk the wounded through it on the radio, they'll hold."));
					}
					else if (Index == 1 && !bYardOpen)
					{
						bYardOpen = true;
						Tell(TEXT("MECHANIC"), TEXT("The yard is clear, you can land there now. It's a lot closer."));
					}
				}
				else
				{
					Soldier->GoAboard(Below);
				}
			}
		}
		for (int32 Pad = 0; Pad < (bYardOpen ? 2 : 1); ++Pad)
		{
			if (Cabin.Seats > 0 && FVector::Dist2D(Here, Pads[Pad]) < JobLocal::PadWay)
			{
				Now2 = bLow ? TEXT("HOLD IT STILL") : TEXT("LOWER, BELOW 12 M");
				if (bStill)
				{
					JobSaved += Cabin.Seats;
					Hub->Score += Cabin.Seats * 400;
					UE_LOG(LogGunship, Display, TEXT("Rescue: %d out at pad %d after %.0f s, %d of %d safe"), Cabin.Seats, Pad, LegTime, JobSaved, JobTotal);
					Tell(TEXT("RADIO OPERATOR"), FString::Printf(TEXT("%d of %d are safe."), JobSaved, JobTotal));
					Cabin.Seats = 0;
				}
			}
		}
		Aboard += Cabin.Seats;
		if (!Leader || Plane.IsLocallyControlled())
		{
			Leader = &Plane;
			LeaderSeats = Cabin.Seats;
			Doing = Now2;
		}
	}
	Waiting = 0;
	for (const FStranded& Group : Stranded)
	{
		Waiting += Group.People.Num();
	}
	Hub->SquadAlive = Waiting + Aboard + JobSaved;

	const float Left = JobTime - LegTime;
	if (Waiting + Aboard == 0 || Left <= 0.f)
	{
		Hub->SquadAlive = JobSaved;
		EndJob(JobSaved * 2 > JobTotal, FString::Printf(TEXT("%d of %d brought to safety"), JobSaved, JobTotal));
		return;
	}

	// The nearest place where something can be done
	const FVector From = Leader ? Leader->GetActorLocation() : FVector::ZeroVector;
	FVector Goal = Pads[0];
	FString Name = TEXT("THE HOSPITAL");
	double Best = TNumericLimits<double>::Max();
	int32 Nearest = INDEX_NONE;
	double NearestWay = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const double Way = FVector::Dist2D(From, Stranded[Index].Place);
		if (!Stranded[Index].People.IsEmpty() && Way < NearestWay)
		{
			NearestWay = Way;
			Nearest = Index;
		}
	}
	if (Nearest != INDEX_NONE)
	{
		Middle = Stranded[Nearest].Place;
		if (LeaderSeats < JobLocal::Seats)
		{
			Best = NearestWay;
			Goal = Middle;
			Name = JobLocal::Names[Nearest];
		}
	}
	if (LeaderSeats > 0)
	{
		for (int32 Pad = 0; Pad < (bYardOpen ? 2 : 1); ++Pad)
		{
			const double Way = FVector::Dist2D(From, Pads[Pad]);
			if (Way < Best)
			{
				Best = Way;
				Goal = Pads[Pad];
				Name = Pad ? TEXT("THE YARD") : TEXT("THE HOSPITAL");
			}
		}
	}
	FString Text = FString::Printf(TEXT("Rescue %d/%d | seats %d/%d | %s | "), JobSaved, JobTotal, LeaderSeats, JobLocal::Seats, *JobLocal::Clock(Left));
	Text += Doing.IsEmpty() ? TEXT("land at ") + Name : Doing;
	if (!bMedic && !Stranded[2].People.IsEmpty())
	{
		Text += FString::Printf(TEXT(" | wounded need a medic %ds"), FMath::Max(0, FMath::CeilToInt(NextBleed - LegTime)));
	}
	SetTask(Text, Goal);

	if (Waiting > 0 && LegTime >= NextAmbient && Hub->Force->CountAlive(ETeam::Hostile) < 5 + Difficulty * 3)
	{
		NextAmbient = LegTime + static_cast<float>(Random.FRandRange(24.0, 36.0));
		SendAmbient();
	}
}

// ---- Last Light

void AMissionDirector::TickPhoto(float Step)
{
	UGunshipHub* Hub = GetHub();
	const float Left = JobTime - LegTime;
	for (TActorIterator<ASkyRig> It(GetWorld()); It; ++It)
	{
		It->SetDusk(FMath::Clamp(LegTime / JobTime, 0.f, 1.f));
	}
	const auto CountDone = [this] { int32 Done = 0; for (const FStrip& Strip : Strips) Done += Strip.bDone ? 1 : 0; return Done; };
	bool bLeader = false;
	for (TActorIterator<AAirFlight> It(GetWorld()); It; ++It)
	{
		AAirFlight& Plane = **It;
		if (Plane.bHostile || !Plane.IsUp() || !Plane.IsPlayerControlled())
		{
			continue;
		}
		FCamera& Camera = Cameras.FindOrAdd(&Plane);
		const FVector Here = Plane.GetActorLocation();
		// Fast ones need more room to turn, so everything ahead of them is farther away
		FCabin& Track = Cabins.FindOrAdd(&Plane);
		const double Speed = Track.bSeen ? FVector::Dist(Here, Track.Last) / Step : 16500.0;
		Track.Last = Here;
		Track.bSeen = true;
		Track.Pace = FMath::FInterpTo(Track.Pace, FMath::Clamp(float(Speed / 16500.0), 0.8f, 1.5f), Step, 0.7f);
		const double Pace = Track.Pace;
		const FRotator Turn = Plane.GetActorRotation();
		const FVector Nose = Turn.Vector().GetSafeNormal2D();
		const double Height = Here.Z - OnGround(Here).Z;
		const bool bHeight = Height > JobLocal::Lowest && Height < JobLocal::Highest;
		const bool bLevel = FMath::Abs(Turn.Roll) < 40.0;

		if (Camera.Strip != INDEX_NONE && Camera.bRunning)
		{
			FStrip& Strip = Strips[Camera.Strip];
			const FVector In = Strip.Ends[Camera.End], Along = (Strip.Ends[1 - Camera.End] - In).GetSafeNormal2D();
			const double Length = FVector::Dist2D(Strip.Ends[0], Strip.Ends[1]);
			const FVector Way = Here - In;
			const double Far = Way.X * Along.X + Way.Y * Along.Y;
			const double Off = FMath::Abs(Way.X * Along.Y - Way.Y * Along.X);
			const bool bGood = bHeight && bLevel && Off < JobLocal::OffLine && FVector::DotProduct(Nose, Along) > 0.8;
			Camera.Bad = bGood ? 0.f : Camera.Bad + Step;
			Camera.Why = !bHeight ? (Height < JobLocal::Lowest ? TEXT("TOO LOW") : TEXT("TOO HIGH")) : !bLevel ? TEXT("LEVEL THE WINGS") : Off >= JobLocal::OffLine ? TEXT("OFF THE LINE") : TEXT("RECORDING");
			Camera.Part = FMath::Clamp(float((Far - Camera.From) / (Length * JobLocal::Enough)), 0.f, 1.f);
			if (Camera.Strip == 2)
			{
				Plane.Gust(FVector(Random.FRandRange(-350.0, 350.0), Random.FRandRange(-350.0, 350.0), Random.FRandRange(-700.0, 700.0)));
			}
			if (Strip.bDone || Camera.Bad > 1.2f)
			{
				Camera = FCamera();
			}
			else if (Camera.Part >= 1.f)
			{
				Strip.bDone = true;
				Hub->Score += Camera.Strip == 2 ? 700 : 500;
				UE_LOG(LogGunship, Display, TEXT("Photo: strip %d done after %.0f s"), Camera.Strip, LegTime);
				const int32 Done = CountDone();
				Tell(TEXT("RADIO OPERATOR"), Done == 1 ? TEXT("First strip is on film. One more.") : Done == 2 ? TEXT("That's two. Come home, or get the third if you dare.") : TEXT("All three! Bring it home."));
				Camera = FCamera();
			}
		}
		if (!Camera.bRunning)
		{
			// Any strip will do, from either end, however the pilot gets there
			for (int32 Index = 0; Index < 3 && !Camera.bRunning; ++Index)
			{
				for (int32 End = 0; End < 2 && !Strips[Index].bDone; ++End)
				{
					const FVector In = Strips[Index].Ends[End], Along = (Strips[Index].Ends[1 - End] - In).GetSafeNormal2D();
					const FVector Way = Here - In;
					const double Far = Way.X * Along.X + Way.Y * Along.Y;
					const double Off = FMath::Abs(Way.X * Along.Y - Way.Y * Along.X);
					if (Far > -JobLocal::GateWay && Far < FVector::Dist2D(Strips[Index].Ends[0], Strips[Index].Ends[1]) * JobLocal::LastJoin
						&& Off < JobLocal::OffLine * 0.8 && bHeight && bLevel && FVector::DotProduct(Nose, Along) > 0.85)
					{
						Camera.From = FMath::Max(Far, 0.0);
						Camera.Strip = Index;
						Camera.End = End;
						Camera.bRunning = true;
						Camera.Bad = 0.f;
						Camera.Why = TEXT("RECORDING");
						break;
					}
				}
			}
		}
		const int32 Done = CountDone();
		if (Done >= 2 && FVector::Dist2D(Here, Home) < 20000.0)
		{
			Hub->Score += FMath::CeilToInt(Left) * 10;
			EndJob(true, FString::Printf(TEXT("%d strips on film, home with %s of light"), Done, *JobLocal::Clock(Left)));
			return;
		}
		if (bLeader && !Plane.IsLocallyControlled())
		{
			continue;
		}
		bLeader = true;

		const FString Head = FString::Printf(TEXT("Photo %d/2 | light %s | "), Done, *JobLocal::Clock(Left));
		if (Camera.bRunning)
		{
			SetTask(Head + FString::Printf(TEXT("%s %d%%"), *Camera.Why, FMath::FloorToInt(Camera.Part * 100.f)), Strips[Camera.Strip].Ends[1 - Camera.End]);
			continue;
		}
		if (Done >= 2)
		{
			SetTask(Head + TEXT("fly home"), Home);
			continue;
		}
		const auto Lead = [this, Pace](int32 Index, int32 End)
		{
			const FVector In = Strips[Index].Ends[End];
			return In + (In - Strips[Index].Ends[1 - End]).GetSafeNormal2D() * (JobLocal::LeadIn * Pace);
		};
		if (Camera.Strip == INDEX_NONE || Strips[Camera.Strip].bDone)
		{
			double Best = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index < 3; ++Index)
			{
				for (int32 End = 0; End < 2 && !Strips[Index].bDone; ++End)
				{
					const FVector Way = Lead(Index, End) - Here;
					const FVector Along = (Strips[Index].Ends[1 - End] - Strips[Index].Ends[End]).GetSafeNormal2D();
					// Turning costs time as well, now and at the start of the strip
					const double Cost = Way.Size2D() + (1.0 - FVector::DotProduct(Nose, Way.GetSafeNormal2D())) * 40000.0
						+ (1.0 - FVector::DotProduct(Along, Way.GetSafeNormal2D())) * 40000.0;
					if (Cost < Best)
					{
						Best = Cost;
						Camera.Strip = Index;
						Camera.End = End;
						Camera.bLined = false;
					}
				}
			}
		}
		const FVector In = Strips[Camera.Strip].Ends[Camera.End];
		const FVector Along = (Strips[Camera.Strip].Ends[1 - Camera.End] - In).GetSafeNormal2D();
		const FVector Out = Lead(Camera.Strip, Camera.End);
		if (!Camera.bLined && (FVector::Dist2D(Here, Out) < 30000.0
			|| (FVector::DotProduct(Nose, Along) > 0.9 && FVector::DotProduct((In - Here).GetSafeNormal2D(), Along) > 0.95)))
		{
			Camera.bLined = true;
		}
		else if (Camera.bLined && FVector::DotProduct(Here - In, Along) > FVector::Dist2D(Strips[Camera.Strip].Ends[0], Strips[Camera.Strip].Ends[1]) * JobLocal::LastJoin)
		{
			// Past the start without lining up: choose again
			Camera = FCamera();
			continue;
		}
		if (Camera.bLined)
		{
			// A point on the line some way ahead: whoever follows it comes in straight
			SetTask(Head + FString::Printf(TEXT("strip %d ahead, wings level, 80 to 280 m"), Camera.Strip + 1), In - Along * (FVector::DotProduct(In - Here, Along) - 45000.0 * Pace));
		}
		else
		{
			SetTask(Head + FString::Printf(TEXT("line up for strip %d%s"), Camera.Strip + 1, Camera.Strip == 2 ? TEXT(", rough air") : TEXT("")), Out);
		}
	}
	if (Left <= 0.f)
	{
		EndJob(false, FString::Printf(TEXT("The light is gone, %d strips on film"), CountDone()));
	}
}
