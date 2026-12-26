#include "Online/NetLink.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Gunship.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Shared/GunshipHub.h"
#include "Shared/WorldSetup.h"
#include "Mission/GunshipPlayerController.h"
#include "UnrealClient.h"
#include "World/PlaceFinder.h"

namespace NetLinkLocal
{
	/** Of each kind in one packet. The rest of a wild moment is not missed. */
	static constexpr int32 MostInCrowd = 24;
	static constexpr float CrowdGap = 0.05f;

	static uint16 Short(float Value)
	{
		return static_cast<uint16>(FMath::Clamp(FMath::RoundToInt32(Value), 0, 65535));
	}
}

ANetLink::ANetLink()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	NetPriority = 3.f;
	SetNetUpdateFrequency(30.f);
}

void ANetLink::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ANetLink, PlaceId, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ANetLink, bNight, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ANetLink, bZombies, COND_InitialOnly);
	DOREPLIFETIME(ANetLink, Mission);
	DOREPLIFETIME(ANetLink, Houses);
}

void ANetLink::Setup(FName InPlaceId, bool bInNight, bool bInZombies)
{
	PlaceId = InPlaceId;
	bNight = bInNight;
	bZombies = bInZombies;
}

void ANetLink::BeginPlay()
{
	Super::BeginPlay();
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub)
	{
		return;
	}
	if (HasAuthority())
	{
		Listen(*Hub);
		return;
	}
	UE_LOG(LogGunship, Log, TEXT("Guest: the host plays %s, %s"), *PlaceId.ToString(), bNight ? TEXT("night") : TEXT("day"));
	Hub->bNight = bNight;
	Hub->bZombies = bZombies;
	const UPlaceFinder* Finder = UPlaceFinder::Get(this);
	bWaitsForPlace = Finder && PlaceFiles::IsMine(PlaceId) && !Finder->HasGiven(PlaceId);
	if (!bWaitsForPlace)
	{
		WorldSetup::MakeWorld(*GetWorld(), PlaceId);
	}
	FParse::Value(FCommandLine::Get(), TEXT("-Tour="), TourName);
	FParse::Value(FCommandLine::Get(), TEXT("-TourEvery="), TourEvery);
}

void ANetLink::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnBlast.RemoveAll(this);
		Hub->OnGroundShot.RemoveAll(this);
		Hub->OnRound.RemoveAll(this);
		Hub->OnHouse.RemoveAll(this);
		Hub->OnTank.RemoveAll(this);
		Hub->OnRocket.RemoveAll(this);
		Hub->OnMissile.RemoveAll(this);
		Hub->OnSquadMissile.RemoveAll(this);
		Hub->OnRadio.RemoveAll(this);
		Hub->OnPickup.RemoveAll(this);
		Hub->OnMark.RemoveAll(this);
		Hub->OnSay.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

void ANetLink::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub)
	{
		return;
	}
	if (!HasAuthority())
	{
		if (bWaitsForPlace)
		{
			AGunshipPlayerController* Me = Cast<AGunshipPlayerController>(GetWorld()->GetFirstPlayerController());
			const UPlaceFinder* Finder = UPlaceFinder::Get(this);
			if (Finder && Finder->HasGiven(PlaceId))
			{
				bWaitsForPlace = false;
				WorldSetup::MakeWorld(*GetWorld(), PlaceId);
			}
			else if (Me)
			{
				Me->FetchPlace(PlaceId);
			}
		}
		if (GuestHub())
		{
			ShowHouses(*Hub);
			ShowMission(*Hub, DeltaSeconds);
		}
		Tour(*Hub, DeltaSeconds);
		return;
	}
	ShareMission(*Hub);
	SendIn -= DeltaSeconds;
	if (SendIn <= 0.f && Waiting.Blasts.Num() + Waiting.Shots.Num() + Waiting.Rounds.Num() > 0)
	{
		SendIn = NetLinkLocal::CrowdGap;
		SendCrowd(Waiting);
		Waiting = FNetCrowd();
	}
}

// ---- The host sends

void ANetLink::Listen(UGunshipHub& Hub)
{
	Hub.OnBlast.AddUObject(this, &ANetLink::HandleBlast);
	Hub.OnGroundShot.AddUObject(this, &ANetLink::HandleGroundShot);
	Hub.OnRound.AddUObject(this, &ANetLink::HandleRound);
	Hub.OnHouse.AddUObject(this, &ANetLink::HandleHouse);
	Hub.OnTank.AddUObject(this, &ANetLink::HandleTank);
	Hub.OnRocket.AddUObject(this, &ANetLink::HandleRocket);
	Hub.OnMissile.AddUObject(this, &ANetLink::HandleMissile);
	Hub.OnSquadMissile.AddUObject(this, &ANetLink::HandleSquadMissile);
	Hub.OnRadio.AddUObject(this, &ANetLink::HandleRadio);
	Hub.OnPickup.AddUObject(this, &ANetLink::HandlePickup);
	Hub.OnMark.AddUObject(this, &ANetLink::HandleMark);
	Hub.OnSay.AddUObject(this, &ANetLink::HandleSay);
}

void ANetLink::ShareMission(const UGunshipHub& Hub)
{
	Mission.Phase = Hub.Phase;
	Mission.SquadAlive = static_cast<uint8>(FMath::Clamp(Hub.SquadAlive, 0, 255));
	Mission.SquadTotal = static_cast<uint8>(FMath::Clamp(Hub.SquadTotal, 0, 255));
	Mission.Seconds = NetLinkLocal::Short(FMath::FloorToFloat(Hub.MissionTime));
	Mission.Kills = Hub.Kills;
	Mission.VehicleKills = Hub.VehicleKills;
	Mission.Score = Hub.Score;
	Mission.Objective = Hub.Objective.ToString();
	Mission.EndReason = Hub.EndReason.ToString();
	Mission.ObjectivePlace = Hub.ObjectivePlace;
}

void ANetLink::HandleBlast(const FBlast& Blast)
{
	FNetBlast Sent;
	Sent.At = Blast.Location;
	Sent.Radius = NetLinkLocal::Short(Blast.Radius);
	Sent.Damage = NetLinkLocal::Short(Blast.Damage);
	Sent.Weapon = Blast.Weapon;
	Sent.Team = Blast.Team;
	if (Blast.Weapon != EGunWeapon::Gun25)
	{
		SendBlast(Sent);
	}
	else if (Waiting.Blasts.Num() < NetLinkLocal::MostInCrowd)
	{
		Waiting.Blasts.Add(Sent);
	}
}

void ANetLink::HandleGroundShot(const FVector& From, const FVector& To, ETeam Team)
{
	if (Waiting.Shots.Num() < NetLinkLocal::MostInCrowd)
	{
		FNetShot& Sent = Waiting.Shots.AddDefaulted_GetRef();
		Sent.From = From;
		Sent.To = To;
		Sent.Team = Team;
		const UGunshipHub* Hub = UGunshipHub::Get(this);
		Sent.Shooter = Hub ? Hub->Shooter : INDEX_NONE;
	}
}

void ANetLink::HandleRound(const FGunRound& Round)
{
	if (Waiting.Rounds.Num() < NetLinkLocal::MostInCrowd)
	{
		FNetRound& Sent = Waiting.Rounds.AddDefaulted_GetRef();
		Sent.From = Round.From;
		Sent.To = Round.To;
		Sent.Weapon = Round.Weapon;
		Sent.bBurstAtTo = Round.bBurstAtTo;
		Sent.Shooter = Round.Shooter;
	}
}

void ANetLink::HandleHouse(int32 Index, uint8 Damage)
{
	if (const int32* Slot = HouseSlots.Find(Index))
	{
		Houses[*Slot].Damage = Damage;
		return;
	}
	if (Index < 0 || Index > MAX_uint16)
	{
		return;
	}
	HouseSlots.Add(Index, Houses.Num());
	FNetHouse& House = Houses.AddDefaulted_GetRef();
	House.Index = static_cast<uint16>(Index);
	House.Damage = Damage;
}

void ANetLink::HandleTank(const FTankHurt& Hurt)
{
	FNetTank Sent;
	Sent.Id = Hurt.Id;
	Sent.Stage = static_cast<uint8>(Hurt.Stage);
	Sent.Radius = Hurt.Radius;
	Sent.Height = Hurt.Height;
	Sent.Middle = Hurt.Middle;
	Sent.Leak = Hurt.Leak;
	Sent.Out = Hurt.Out;
	SendTank(Sent);
}

void ANetLink::HandleRocket(const FVector& From, const FVector& To, float Speed)
{
	SendRocket(From, To, Speed);
}

void ANetLink::HandleMissile(const FVector& From)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	APlaneBase* Prey = Hub ? Cast<APlaneBase>(Hub->MissilePrey.Get()) : nullptr;
	if (!Prey && Hub)
	{
		Prey = Hub->Plane;
	}
	SendMissile(From, Prey, Prey ? Prey->GetActorLocation() : From + FVector(0.0, 0.0, 100000.0));
}

void ANetLink::HandleSquadMissile(const FVector& From, APlaneBase* Prey)
{
	if (Prey)
	{
		SendSquadMissile(From, Prey, Prey->GetActorLocation());
	}
}

void ANetLink::HandleRadio(FName Line)
{
	// What the crew says about its own guns and its own plane is for that plane only. Guests say theirs themselves, see SoundDirector
	const FString Text = Line.ToString();
	for (const TCHAR* Own : {TEXT("gun_"), TEXT("vision_"), TEXT("reload_"), TEXT("plane_hit"), TEXT("missile_")})
	{
		if (Text.StartsWith(Own))
		{
			return;
		}
	}
	SendRadio(Line);
}

void ANetLink::HandlePickup(bool bLeft)
{
	SendPickup(bLeft);
}

void ANetLink::HandleMark(const FVector& Where)
{
	SendMark(Where);
}

void ANetLink::HandleSay(const FText& Speaker, const FText& Words, float Seconds)
{
	SendSay(Speaker.ToString(), Words.ToString(), Seconds);
}

// ---- A guest shows

UGunshipHub* ANetLink::GuestHub() const
{
	UGunshipHub* Hub = HasAuthority() ? nullptr : UGunshipHub::Get(this);
	return Hub && Hub->Place && Hub->Place->IsReady() ? Hub : nullptr;
}

void ANetLink::ShowMission(UGunshipHub& Hub, float DeltaSeconds)
{
	Hub.SquadAlive = Mission.SquadAlive;
	Hub.SquadTotal = Mission.SquadTotal;
	Hub.Kills = Mission.Kills;
	Hub.VehicleKills = Mission.VehicleKills;
	Hub.Score = Mission.Score;
	Hub.ObjectivePlace = Mission.ObjectivePlace;
	if (!Hub.Objective.ToString().Equals(Mission.Objective))
	{
		Hub.Objective = FText::FromString(Mission.Objective);
	}
	if (!Hub.EndReason.ToString().Equals(Mission.EndReason))
	{
		Hub.EndReason = FText::FromString(Mission.EndReason);
	}
	// Runs by itself between the seconds that arrive
	if (Mission.Phase == EMissionPhase::Playing)
	{
		Hub.MissionTime += DeltaSeconds;
	}
	if (FMath::Abs(Hub.MissionTime - Mission.Seconds) > 1.5f)
	{
		Hub.MissionTime = Mission.Seconds;
	}
	Hub.SetPhase(Mission.Phase);
}

void ANetLink::ShowHouses(UGunshipHub& Hub)
{
	if (bHousesKnown && !bHousesChanged)
	{
		return;
	}
	bHousesChanged = false;
	for (const FNetHouse& House : Houses)
	{
		Hub.Place->SetHouse(House.Index, House.Damage, bHousesKnown);
	}
	// What was down before we came makes no noise
	bHousesKnown = true;
}

void ANetLink::ShowBlast(const FNetBlast& Blast)
{
	if (UGunshipHub* Hub = GuestHub())
	{
		++GotBlasts;
		FBlast Here;
		Here.Location = Blast.At;
		Here.Radius = Blast.Radius;
		Here.Damage = Blast.Damage;
		Here.Weapon = Blast.Weapon;
		Here.Team = Blast.Team;
		Hub->Explode(Here);
	}
}

void ANetLink::SendCrowd_Implementation(const FNetCrowd& Crowd)
{
	UGunshipHub* Hub = GuestHub();
	if (!Hub)
	{
		return;
	}
	++GotCrowds;
	for (const FNetBlast& Blast : Crowd.Blasts)
	{
		ShowBlast(Blast);
	}
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const int32 Me = Player && Player->PlayerState ? Player->PlayerState->GetPlayerId() : INDEX_NONE;
	for (const FNetShot& Shot : Crowd.Shots)
	{
		if (Shot.Shooter == INDEX_NONE || Shot.Shooter != Me)
		{
			Hub->OnGroundShot.Broadcast(Shot.From, Shot.To, Shot.Team);
		}
	}
	for (const FNetRound& Sent : Crowd.Rounds)
	{
		// Our own are on the screen already
		if (Sent.Shooter != Me && Hub->Plane)
		{
			FGunRound Round;
			Round.From = Sent.From;
			Round.To = Sent.To;
			Round.Weapon = Sent.Weapon;
			Round.bBurstAtTo = Sent.bBurstAtTo;
			Round.Shooter = Sent.Shooter;
			Hub->Plane->ShowRound(Round);
		}
	}
}

void ANetLink::SendBlast_Implementation(const FNetBlast& Blast)
{
	ShowBlast(Blast);
}

void ANetLink::SendTank_Implementation(const FNetTank& Tank)
{
	if (UGunshipHub* Hub = GuestHub())
	{
		FTankHurt Hurt;
		Hurt.Id = Tank.Id;
		Hurt.Stage = Tank.Stage;
		Hurt.Middle = Tank.Middle;
		Hurt.Radius = Tank.Radius;
		Hurt.Height = Tank.Height;
		Hurt.Leak = Tank.Leak;
		Hurt.Out = Tank.Out;
		Hub->OnTank.Broadcast(Hurt);
	}
}

void ANetLink::SendRocket_Implementation(FVector_NetQuantize From, FVector_NetQuantize To, float Speed)
{
	UGunshipHub* Hub = GuestHub();
	if (Hub && Hub->Force)
	{
		Hub->Force->ShowRocket(From, To, Speed);
	}
}

void ANetLink::SendMissile_Implementation(FVector_NetQuantize From, APlaneBase* Prey, FVector_NetQuantize PreyAt)
{
	UGunshipHub* Hub = GuestHub();
	if (Hub && Hub->Force)
	{
		// The planes of others are not known here: then it is after somebody else, and our own must not warn
		Hub->MissilePrey = Prey ? static_cast<AActor*>(Prey) : this;
		Hub->Force->ShowMissile(From, Prey, PreyAt);
		Hub->OnMissile.Broadcast(From);
	}
}

void ANetLink::SendSquadMissile_Implementation(FVector_NetQuantize From, APlaneBase* Prey, FVector_NetQuantize PreyAt)
{
	UGunshipHub* Hub = GuestHub();
	if (Hub && Hub->Force)
	{
		Hub->Force->ShowMissile(From, Prey, PreyAt);
		Hub->OnSquadMissile.Broadcast(From, Prey);
	}
}

void ANetLink::SendRadio_Implementation(FName Line)
{
	if (UGunshipHub* Hub = GuestHub())
	{
		Hub->Radio(Line);
	}
}

void ANetLink::SendPickup_Implementation(bool bLeft)
{
	if (UGunshipHub* Hub = GuestHub())
	{
		Hub->OnPickup.Broadcast(bLeft);
	}
}

void ANetLink::SendMark_Implementation(FVector_NetQuantize Where)
{
	if (UGunshipHub* Hub = GuestHub())
	{
		Hub->Mark(Where);
	}
}

void ANetLink::SendSay_Implementation(const FString& Speaker, const FString& Words, float Seconds)
{
	if (UGunshipHub* Hub = GuestHub())
	{
		Hub->Say(FText::FromString(Speaker), FText::FromString(Words), Seconds);
	}
}

void ANetLink::Tour(const UGunshipHub& Hub, float DeltaSeconds)
{
	if (TourName.IsEmpty())
	{
		return;
	}
	TourTime += DeltaSeconds;
	++TourFrames;
	if (TourShots < 12 && TourTime >= (TourShots + 1) * TourEvery)
	{
		++TourShots;
		int32 Friends = 0, Others = 0;
		if (Hub.Force)
		{
			Friends = Hub.Force->CountAlive(ETeam::Friendly);
			Others = Hub.Force->CountAlive(ETeam::Hostile);
		}
		const APlayerController* Player = GetWorld()->GetFirstPlayerController();
		UE_LOG(LogGunship, Display, TEXT("Guest tour %d: %.0f fps, phase %d, plane %s, friends %d, hostiles %d, houses hit %d, blasts %d, crowds %d, kills %d, time %.0f, ping %.0f ms"), TourShots, TourFrames / TourEvery,
			static_cast<int32>(Hub.Phase), Hub.Plane ? TEXT("yes") : TEXT("NO"), Friends, Others, Houses.Num(), GotBlasts, GotCrowds, Hub.Kills, Hub.MissionTime,
			Player && Player->PlayerState ? Player->PlayerState->GetPingInMilliseconds() : -1.f);
		TourFrames = 0;
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tour") / FString::Printf(TEXT("%s_%02d.png"), *TourName, TourShots));
		FScreenshotRequest::RequestScreenshot(File, true, false);
	}
	else if (TourShots >= 12 && TourTime >= 12.f * TourEvery + 3.f)
	{
		TourName.Reset();
		FPlatformMisc::RequestExit(false);
	}
}
