#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/GunshipTypes.h"
#include "MissionDirector.generated.h"

class ABoatUnit;
class ABoatProp;
class ADriveBoat;
class ADriveVan;
class APlaneBase;
class AUnitBase;
class AVanUnit;
class FBoatChart;
class FVanNavigator;
class UGunshipHub;

/**
 * The story of one mission: a squad crosses the town from point to point, waves come for it, a helicopter takes it home.
 * Also counts kills and score, tells the radio what to say, and moves the plane's circle along.
 */
UCLASS()
class AMissionDirector : public AActor
{
	GENERATED_BODY()

public:
	AMissionDirector();

	/** Both need a place that is ready. */
	void StartMission();
	void StartMenu();
	/** Somebody came in, perhaps in the middle of the mission. */
	void Welcome(APlaneBase& Plane);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class ELeg : uint8
	{
		None,
		Menu,
		Briefing,
		/** On the way to Goals[GoalIndex]. */
		March,
		/** At a checkpoint, under attack. */
		Hold,
		/** At the last goal, until the pick-up has left. */
		Landing,
		/** A pilot's own mission, in PilotJobs.cpp. */
		Job,
		Over
	};

	struct FMember
	{
		TWeakObjectPtr<AUnitBase> Unit;
		bool bDead = false;
	};

	/** Comes at this second of the leg. */
	struct FGroup
	{
		EUnitKind Kind = EUnitKind::Rifleman;
		int32 Count = 1;
		int32 Riders = 0;
		float At = 0.f;
	};

	//~ The way
	void PlanRoute();
	/** On the ground, near this spot. */
	bool FindSpot(const FVector& Near, float MinDistance, float MaxDistance, bool bRoad, FVector& Out);
	bool WayLength(const FVector& From, const FVector& To, double& OutLength) const;
	FVector OnGround(const FVector& Where) const;
	/** Where the Index-th of a group stands, so that they do not stand in each other. */
	FVector Beside(const FVector& Where, int32 Index, float Distance) const;

	//~ The squad
	void SpawnSquad();
	void OrderSquad(const FVector& Where);
	void GatherStragglers();
	void UpdateSquad();
	bool CheckEnd();

	//~ The legs
	void SetLeg(ELeg New);
	void StartMarch(int32 Index);
	void Arrive();
	void TickMenu();
	void TickBriefing();
	void TickMarch(float DeltaSeconds);
	void TickHold();
	void TickFieldOp(float DeltaSeconds);
	enum class EFieldOp : uint8 { Standard, Scout, Relay, Air, Rescue, Photo, Van, Boat };
	EFieldOp FieldOp = EFieldOp::Standard;
	float FieldProgress = 0.f;
	float FieldSample = 0.f;
	int32 Reports = 0;
	struct FAirReport
	{
		FVector Previous = FVector::ZeroVector;
		bool bLocated = false;
		float Work = 0.f;
	};
	TMap<TWeakObjectPtr<APlaneBase>, FAirReport> AirReports;
	void SampleAirSite(const FVector& Site, float Step, int32 Quota);
	void TickLanding();

	//~ Missions without a squad, in PilotJobs.cpp
	bool IsJob() const { return FieldOp == EFieldOp::Rescue || FieldOp == EFieldOp::Photo || FieldOp == EFieldOp::Van || FieldOp == EFieldOp::Boat; }
	/** False if this town has no room for it. */
	bool StartJob();
	void BriefJob();
	void TickJob(float DeltaSeconds);
	void TickRescue(float Step);
	void TickPhoto(float Step);
	void EndJob(bool bWon, const FString& Words);

	//~ Wrong Turn, in VanJob.cpp
	bool StartVan();
	void BriefVan();
	void TickVan(float Step);
	/** On foot from here on. */
	void LeaveVan(const FString& Why);
	void SendPatrols(float Step);
	TSharedPtr<FVanNavigator> Navigator;
	UPROPERTY() TObjectPtr<AVanUnit> Van;
	UPROPERTY() TObjectPtr<ADriveVan> Driver;
	UPROPERTY() TObjectPtr<APlaneBase> OldPlane;
	/** On foot after the van. */
	TArray<TWeakObjectPtr<AUnitBase>> Walkers;
	float VanTick = 0.f, NextPatrol = 0.f;

	//~ River Run, in BoatJob.cpp. Shares OldPlane, VanTick and NextPatrol with the van
	bool StartBoat();
	void BriefBoat();
	void TickBoat(float Step);
	void SendBoats(float Step, const FVector& Goal);
	TSharedPtr<FBoatChart> Chart;
	UPROPERTY() TObjectPtr<ABoatUnit> Boat;
	UPROPERTY() TObjectPtr<ADriveBoat> Skipper;
	/** Crates still in the water. */
	UPROPERTY() TArray<TObjectPtr<ABoatProp>> Crates;
	UPROPERTY() TObjectPtr<ABoatProp> Dock;

	/** Words on the screen, for what has no recording. */
	void Tell(const TCHAR* Who, const FString& Words) const;
	/** Open ground with room for a rotor. */
	bool FindLanding(const FVector& Near, float MaxDistance, FVector& Out);
	struct FStranded
	{
		FVector Place = FVector::ZeroVector;
		TArray<TWeakObjectPtr<AUnitBase>> People;
	};
	struct FCabin
	{
		FVector Last = FVector::ZeroVector;
		bool bSeen = false;
		int32 Seats = 0;
		/** How fast it is, 1 is the usual speed of a jet. */
		float Pace = 1.f;
	};
	struct FStrip
	{
		FVector Ends[2] = {FVector::ZeroVector, FVector::ZeroVector};
		bool bDone = false;
	};
	struct FCamera
	{
		int32 Strip = INDEX_NONE, End = 0;
		bool bLined = false, bRunning = false;
		/** Where on the strip it began, cm. */
		double From = 0.0;
		float Bad = 0.f, Part = 0.f;
		FString Why;
	};
	/** Medics, mechanics, wounded. */
	FStranded Stranded[3];
	FStrip Strips[3];
	/** The hospital, and the yard the mechanics open. */
	FVector Pads[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector Home = FVector::ZeroVector;
	TMap<TWeakObjectPtr<APlaneBase>, FCabin> Cabins;
	TMap<TWeakObjectPtr<APlaneBase>, FCamera> Cameras;
	bool bMedic = false, bYardOpen = false;
	int32 JobSaved = 0, JobTotal = 0;
	float JobTime = 0.f, JobTick = 0.f, NextBleed = 0.f;
	void CallHelicopter();
	void Win();
	void Lose(const FString& Reason, FName Line);

	//~ The others
	void PlanWave(int32 Number);
	void SendGroups();
	bool SendGroup(const FGroup& Group);
	/** A house near the squad, best out of its sight. */
	bool FindHouse(FVector& OutInside, FVector& OutDoor);
	/** Where a road comes into the town. */
	bool FindWayIn(FVector& Out);
	void SendAmbient();
	void DriveHostiles();
	int32 CountNear(float Distance) const;

	//~ What happens
	void HandleKill(AUnitBase* Unit, const FBlast& Cause);
	void HandleBlast(const FBlast& Blast);
	void HandleShot(EGunWeapon Weapon, const FVector& Muzzle);
	void HandleMissile(const FVector& From);
	void HandleVision(EVision Vision);
	void HandleGroundShot(const FVector& From, const FVector& To, ETeam Team);
	void HandleAirKill(bool bJet);
	/** What the squad and the crew really see and hear, twice a second. The radio says nothing else. */
	void WatchFight();
	void HandlePickup(bool bLeft);
	void WatchPlane();
	/** Not again within Pause seconds. */
	void Say(FName Line, float Pause = 0.f);
	void Tour(float DeltaSeconds);

	/** The planes of all players. */
	void ForPlanes(TFunctionRef<void(APlaneBase&)> Do) const;
	double Now() const;
	UGunshipHub* GetHub() const;
	/** ", MAIN STREET", or nothing. */
	FString Street(const FVector& Where) const;
	void SetTask(const FString& Text, const FVector& Where = FVector::ZeroVector);

	ELeg Leg = ELeg::None;
	float LegTime = 0.f;
	FRandomStream Random;
	int32 Difficulty = 1;

	FVector Start = FVector::ZeroVector;
	/** The last one is the landing zone. */
	TArray<FVector> Goals;
	int32 GoalIndex = 0;

	TArray<FMember> Squad;
	/** Middle of the living. */
	FVector Middle = FVector::ZeroVector;
	/** What the plane circles around. */
	FVector Follow = FVector::ZeroVector;
	/** Nearest they got to the goal, and how long ago. */
	double LeftToGoal = 0.0;
	float NoProgress = 0.f;
	int32 TimesStuck = 0;
	int32 OwnFireDeaths = 0;
	bool bHelicopterShot = false;

	TArray<FGroup> Groups;
	float NextAmbient = 0.f;
	float NextRefill = 0.f;
	int32 DriveIndex = 0;
	TMap<TWeakObjectPtr<AUnitBase>, double> LastOrder;
	float SlowTick = 0.f;
	float DriveTick = 0.f;
	float GatherTick = 0.f;

	int32 BriefLine = 0;
	/** Seconds of the leg; negative if it is not so. */
	float HelicopterCall = -1.f;
	float HelicopterDown = -1.f;
	float CalledAt = 0.f;
	int32 HelicopterCalls = 0;

	/** Bullets that came close to the squad: the last one, and the first after a quiet time. */
	double LastFire = -100.0;
	double FireSince = -100.0;
	/** Vehicles the radio has told of, and how far each was. */
	TMap<TWeakObjectPtr<AUnitBase>, double> VehicleWay;
	TSet<TWeakObjectPtr<AUnitBase>> VehiclesTold;
	/** Enemies near the squad that the players took out at this checkpoint. */
	int32 HelpingKills = 0;
	/** Say that the sky is clear, if it is. */
	double ClearSkyAt = -1.0;
	double LastKill = -100.0;
	int32 Streak = 0;
	double LastShot = 0.0;
	double CheckMissAt = -1.0;
	FVector MissPlace = FVector::ZeroVector;
	TMap<FName, double> LastSaid;
	float LastHull = 1.f;
	bool bMissile = false;
	EGunWeapon LastGun = EGunWeapon::Gun25;
	EVision LastVision = EVision::WhiteHot;

	FString TourName;
	float TourTime = 0.f;
	int32 TourShots = 0;
	/** Seconds between pictures, and whether each shows the next vision mode. */
	float TourEvery = 10.f;
	bool bTourVisions = false;
	int32 TourFrames = 0;
	int32 TourVision = 0;
	float TourWorst = 0.f;
};
