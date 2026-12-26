#include "Air/AirFlight.h"
#include "Gunship.h"
#include "EngineUtils.h"
#include "Shared/LowPoly.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Engine/HitResult.h"
#include "CollisionQueryParams.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Mission/GunshipPlayerController.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace AirLocal
{
	static TAutoConsoleVariable<int32> Role(TEXT("Gunship.Air"), 0, TEXT("0 original, 1 helicopter, 2 jet"));
	static TAutoConsoleVariable<int32> Escort(TEXT("Gunship.Wingman"),0,TEXT("0 solo, 1 helicopter, 2 jet"));
	static bool Flag(const TCHAR* Name) { return FParse::Param(FCommandLine::Get(), Name); }
}

void UAirSession::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	// A guest sees what the host sends
	if (World.GetNetMode() == NM_Client) return;
	if (UGunshipHub* H = UGunshipHub::Get(this))
	{
		H->OnPhase.AddUObject(this, &UAirSession::Phase);
#ifdef GUNSHIP_AIR_EVENTS
		H->OnAirWave.AddUObject(this,&UAirSession::Wave);
		H->OnClearAir.AddUObject(this,&UAirSession::ClearSupport);
#endif
		Phase(H->Phase);
	}
}

void UAirSession::Phase(EMissionPhase State)
{
	UGunshipHub* H = UGunshipHub::Get(this);
	if (!H) return;
	// After a restart the level is new, so nobody has to go back into the gunship
	if (State == EMissionPhase::Menu || State == EMissionPhase::Loading || State == EMissionPhase::Briefing) ClearSupport();
#ifndef GUNSHIP_AIR_EVENTS
	if (State == EMissionPhase::Playing) { Wave(0); Wave(1); }
#endif
	if (State != EMissionPhase::Briefing || !H->Force) return;
	const int32 Wing = AirLocal::Flag(TEXT("WingJet")) ? 2 : AirLocal::Flag(TEXT("WingHelicopter")) ? 1 : AirLocal::Escort.GetValueOnGameThread();
	TArray<AUnitBase*> Squad;
	H->Force->GetUnits(ETeam::Friendly, Squad);
	const FVector Start = Squad.Num() ? Squad[0]->GetActorLocation() : FVector::ZeroVector;
	const auto AddFriend = [this,Start](bool bFast)
	{
		const FVector Offset = bFast ? FVector(-72000,36000,41000) : FVector(-29000,21000,18000);
		if (AAirFlight* Friend = GetWorld()->SpawnActor<AAirFlight>(Start+Offset,(-Offset).Rotation()))
			Friend->Launch(false,false,bFast);
	};
	if (Wing==1 || Wing==2) AddFriend(Wing==2);
	TArray<APlayerController*> Players;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (APlayerController* Player = It->Get()) Players.Add(Player);
	for (APlayerController* Player : Players) SeatPlayer(*Player);
	// Jets alone cannot stay with people on foot, so somebody slower comes along
	const bool bOnlyJets = H->Planes.Num()>0 && !H->Planes.ContainsByPredicate([](const TObjectPtr<APlaneBase>& Plane)
	{
		const AAirFlight* Air = Cast<AAirFlight>(Plane.Get());
		return Plane && !(Air && Air->IsJet());
	});
	if (bOnlyJets && Wing!=1) AddFriend(false);
}

int32 UAirSession::GetWish()
{
	return AirLocal::Flag(TEXT("Jet")) ? 2 : AirLocal::Flag(TEXT("Helicopter")) ? 1 : FMath::Clamp(AirLocal::Role.GetValueOnGameThread(),0,2);
}

void UAirSession::SeatPlayer(APlayerController& Player)
{
	UGunshipHub* H = UGunshipHub::Get(this);
	if (!H || !H->Force || GetWorld()->GetNetMode()==NM_Client) return;
	if (H->Phase!=EMissionPhase::Briefing && H->Phase!=EMissionPhase::Playing) return;
	const bool bHere = Player.IsLocalController();
	const AGunshipPlayerController* Asking = Cast<AGunshipPlayerController>(&Player);
	const int32 Pick = bHere ? GetWish() : Asking ? Asking->GetAirWish() : 0;
	APlaneBase* Old = Cast<APlaneBase>(Player.GetPawn());
	if ((Pick!=1 && Pick!=2) || !Old || Old->IsA<AAirFlight>()) return;
	// Everybody comes in from another side
	int32 Others = 0;
	for (TActorIterator<AAirFlight> It(GetWorld()); It; ++It) Others += It->GetController() ? 1 : 0;
	TArray<AUnitBase*> Squad;
	H->Force->GetUnits(ETeam::Friendly,Squad);
	const FVector Start = Squad.Num() ? Squad[0]->GetActorLocation() : FVector::ZeroVector;
	const FVector Offset = (Pick==2 ? FVector(-76000,0,33000) : FVector(-33000,0,16000)).RotateAngleAxis(Others*40.,FVector::UpVector);
	FActorSpawnParameters Params;
	Params.Owner = &Player;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAirFlight* New = GetWorld()->SpawnActor<AAirFlight>(Start+Offset,FRotator(Pick==2 ? -8 : 0,(-Offset).Rotation().Yaw,0),Params);
	if (!New) return;
	H->Planes.AddUnique(New);
	if (bHere) H->Plane = New;
	Player.Possess(New);
	New->Launch(bHere && AirLocal::Flag(TEXT("AirBot")),false,Pick==2);
	Old->Destroy();
}

AAirFlight::AAirFlight()
{
	PrimaryActorTick.bCanEverTick = true;
	Tags.Add(TEXT("AirPilot"));
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("AirHull"));
	SetRootComponent(Box);
	Box->SetBoxExtent(FVector(360,135,125));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
	Lens = CreateDefaultSubobject<UCameraComponent>(TEXT("Cockpit"));
	Lens->SetupAttachment(Box);
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Skin"));
	Motor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Exhaust"));
	Blades = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rotor"));
	Panel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Dash"));
	Sparks = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flares"));
	Beacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Recognition"));
	for (UStaticMeshComponent* Part : {Beacon.Get(),Body.Get(),Motor.Get(),Blades.Get(),Panel.Get(),Sparks.Get()})
	{
		Part->SetupAttachment(Box);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Panel->SetupAttachment(Lens);
	// Not attached: rockets live in the world
	RocketGlow = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Rockets"));
	RocketGlow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RocketGlow->SetCanEverAffectNavigation(false);
	RocketGlow->CastShadow = false;
	Display.Fov = 90;

	bReplicates = true;
	bAlwaysRelevant = true;
	NetPriority = 2.5f;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(30.f);
}

void AAirFlight::Model()
{
	Body->SetStaticMesh(LowPoly::GetMesh(TEXT("AirScout"), [](FLowPoly& M)
	{
		const FLinearColor Olive(.14f,.18f,.11f), Black(.03f,.04f,.05f);
		M.AddBall({50,0,0},{330,118,118},Olive);
		M.AddBall({209,0,35},{163,110,89},{.04f,.12f,.16f});
		M.AddBar({-160,0,35},{-820,0,96},75,20,Olive);
		M.AddBox({-790,0,135},{76,20,180},Olive,FRotator(22,0,0));
		M.AddBox({-709,0,80},{65,290,14},Olive);
		M.AddBox({0,0,-25},{115,640,20},Olive);
		M.AddBar({240,0,-82},{475,0,-82},18,9,Black);
		for (int S : {-1,1})
		{
			M.AddBar({-92,245.*S,-55},{127,245.*S,-55},36,36,Black);
			M.AddBox({0,103.*S,-151},{470,13,14},Black);
			for (int X : {-140,140}) M.AddBar({double(X),60.*S,-60},{double(X),103.*S,-151},7,7,Black);
		}
		M.AddBar({0,0,85},{0,0,183},22,13,Black);
	}));
	Blades->SetRelativeLocation({0,0,183});
	Blades->SetStaticMesh(LowPoly::GetMesh(TEXT("AirBlades"), [](FLowPoly& M)
	{
		for (int I=0; I<2; ++I) M.AddBox(FVector::ZeroVector, {1420,32,6},{.04f,.05f,.06f},FRotator(0,I*90,0));
	}));
	Motor->SetStaticMesh(LowPoly::GetMesh(TEXT("AirTwin"), [](FLowPoly& M)
	{
		for (int S : {-1,1}) M.AddBar({-270,61.*S,86},{-40,61.*S,86},29,46,{.19f,.15f,.12f});
	}));
	Panel->SetStaticMesh(LowPoly::GetMesh(TEXT("AirPanel"), [](FLowPoly& M)
	{
		const FLinearColor Dark(.024f,.032f,.04f), Mint(.12f,.9f,.62f,.25f);
		M.AddBox({85,0,-47},{20,185,29},Dark);
		for (int S : {-1,1})
		{
			M.AddBar({76,60.*S,-38},{70,42.*S,44},2,3,Dark);
			M.AddBox({74,30.*S,-37},{1,25,8},{.02f,.14f,.12f});
			for (int I=0; I<6; ++I) M.AddBox({73,30.*S+I*3-8,-36},{1,1,3},Mint);
		}
	}));
	Sparks->SetStaticMesh(LowPoly::GetMesh(TEXT("AirStars"), [](FLowPoly& M)
	{
		for (int S : {-1,1}) for (int I=1; I<=5; ++I)
			M.AddBall({-110.*I,S*91.*I,-52.*I},{23,13,13},{1,.53f,.12f,0});
	}));
	Beacon->SetStaticMesh(LowPoly::GetMesh(TEXT("AirBeacon"),[](FLowPoly& M)
	{
		for (int S : {-1,1}) M.AddBall({-100,S*151.,95},{24,24,24},{.28f,1,.81f,0});
	}));
	Beacon->SetVisibility(false);
	Heat::Set(Beacon,1.f);
	Heat::Set(Sparks, 1.f);
	Sparks->SetVisibility(false);
}

void AAirFlight::Dress()
{
	Model();
	if (bJet) JetModel();
	Heat::Set(Motor,.95f);
	RocketGlow->SetStaticMesh(LowPoly::GetMesh(TEXT("AirRocket"),[](FLowPoly& M)
	{
		M.AddBar({-50,0,0},{50,0,0},20,55,{1.f,.62f,.22f,0.f},5);
	}));
	Heat::Set(RocketGlow,1.f);
	Display.Flares = 4;
	Display.Rounds = Display.RoundsFull = 120;
}

void AAirFlight::Launch(bool bAutomatic, bool bEnemy, bool bFast)
{
	bBot = bAutomatic;
	bHostile = bEnemy;
	bJet = bFast;
	bPlaneRun = bJet;
	if (bJet) Attack = 2;
	bOutside = !GetController();
	Dress();
	UGunshipHub* H = UGunshipHub::Get(this);
	if (!H) return;
	H->OnBlast.AddUObject(this,&AAirFlight::Blast);
	if (!bHostile) Tags.Add(TEXT("AirFriendly"));
	if (bOutside)
	{
		Camera();
		UE_LOG(LogGunship,Log,TEXT("Air %s %s take-off"),bHostile ? TEXT("hostile") : TEXT("wingman"),bJet ? TEXT("jet") : TEXT("helicopter"));
		return;
	}
	RefreshPilot();
	UE_LOG(LogGunship,Log,TEXT("Air %s take-off bot=%d"),bJet ? TEXT("jet") : TEXT("helicopter"),bBot);
}

void AAirFlight::RefreshPilot()
{
	UGunshipHub* H = UGunshipHub::Get(this);
	if (!H) return;
	bLocalSeat = GetController() && GetController()->IsLocalController();
	bOutside = !bLocalSeat;
	H->OnMissile.RemoveAll(this);
	H->OnCaption.RemoveAll(this);
	if (Readout.IsValid())
	{
		if (UGameViewportClient* V = GetWorld()->GetGameViewport()) V->RemoveViewportWidgetContent(Readout.ToSharedRef());
		Readout.Reset();
	}
	Camera();
	if (!bLocalSeat) return;
	if (!HasAuthority())
	{
		H->Plane = this;
		bBot = AirLocal::Flag(TEXT("AirBot"));
	}
	if (H->Plane.Get()==this) H->OnMissile.AddUObject(this,&AAirFlight::Warning);
	H->OnCaption.AddUObject(this,&AAirFlight::Caption);
	SetVision(H->bNight ? EVision::Night : EVision::Day);
	if (UGameViewportClient* V = GetWorld()->GetGameViewport())
	{
		Readout = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(STextBlock).Text(FText::FromString(TEXT("+"))).Font(FCoreStyle::GetDefaultFontStyle("Bold",22))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,42)
			[SNew(STextBlock).Text_UObject(this,&AAirFlight::Status).Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black)]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,72)
			[SNew(STextBlock).Text_UObject(this,&AAirFlight::Mission).Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black)]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,0,0,110)
			[SNew(STextBlock).Text_UObject(this,&AAirFlight::Spoken).Font(FCoreStyle::GetDefaultFontStyle("Bold",18)).ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black)];
		V->AddViewportWidgetContent(Readout.ToSharedRef(),11);
	}
}

void AAirFlight::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Readout.IsValid())
		if (UGameViewportClient* V = GetWorld()->GetGameViewport()) V->RemoveViewportWidgetContent(Readout.ToSharedRef());
	if (UGunshipHub* H = UGunshipHub::Get(this))
	{
		H->Planes.Remove(this);
		if (H->Plane.Get()==this) H->Plane = nullptr;
		H->OnMissile.RemoveAll(this);
		H->OnCaption.RemoveAll(this);
		H->OnBlast.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

void AAirFlight::Camera()
{
	Lens->SetRelativeLocation(bOutside ? FVector(-1770,0,310) : FVector(190,0,50));
	Lens->SetFieldOfView(90);
	Panel->SetVisibility(!bOutside);
	Body->SetVisibility(bOutside);
	Motor->SetVisibility(bOutside);
	Blades->SetVisibility(bOutside && !bJet);
}

void AAirFlight::SetVision(EVision Mode)
{
	Display.Vision = Mode;
	if (UGunshipHub* H = UGunshipHub::Get(this))
		if (H->Plane.Get()==this) H->OnVision.Broadcast(Mode);
}

void AAirFlight::Warning(const FVector& From)
{
	const UGunshipHub* H = UGunshipHub::Get(this);
	if (H && H->MissilePrey.IsValid() && H->MissilePrey.Get()!=this) return;
	// About as long as it needs to get here
	Warn = FMath::Clamp(float(FVector::Dist(From,GetActorLocation())/22000)+2.f,4.f,8.f);
}

void AAirFlight::Caption(const FText& Speaker,const FText& Words,float Seconds)
{
	Said = Speaker.ToString()+TEXT(":  ")+Words.ToString();
	SaidUntil = GetWorld()->GetTimeSeconds()+Seconds;
}

FText AAirFlight::Spoken() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds()<SaidUntil ? FText::FromString(Said) : FText::GetEmpty();
}

FText AAirFlight::Mission() const
{
	const UGunshipHub* H = UGunshipHub::Get(this);
	if (!H) return FText::GetEmpty();
	if (H->Phase==EMissionPhase::Won) return FText::FromString(TEXT("THE SQUAD IS OUT"));
	if (H->Phase==EMissionPhase::Lost) return FText::FromString(TEXT("MISSION LOST: ")+H->EndReason.ToString().ToUpper());
	return FText::FromString(FString::Printf(TEXT("%s   |   SQUAD %d/%d   KILLS %d   VEH %d   SCORE %d"),
		*H->Objective.ToString().ToUpper(),H->SquadAlive,H->SquadTotal,H->Kills,H->VehicleKills,H->Score));
}

void AAirFlight::Blast(const FBlast& Hit)
{
	const FVector Local = GetActorRotation().UnrotateVector(Hit.Location - GetActorLocation());
	const FVector Edge = Local.GetAbs() - FVector(360,135,125);
	const float Damage = Hit.DamageAt(Hit.Location + Edge.ComponentMax(FVector::ZeroVector));
	if (Damage>0 && Pending < Display.Hull*250)
		bCredited = Hit.Team==ETeam::Friendly;
	Pending += Damage;
}

float AAirFlight::TakeDamage(float Amount,const FDamageEvent&,AController*,AActor*)
{
	bCredited = true;
	Pending += FMath::Max(Amount,0.f);
	return Amount;
}

FText AAirFlight::Status() const
{
	return FText::FromString(FString::Printf(TEXT("%s  |  %.0f m   %.0f km/h   HULL %.0f%%   GUN %d   RKT %d   FLR %d   %s   %s   %s"),
		bJet ? *LockText : *FString::Printf(TEXT("COLLECTIVE %.0f%%  CLIMB %+.0f m/s"),Lever*100,Motion.Z*.01),Display.Altitude*.01,Motion.Size()*.036,Display.Hull*100,Display.Rounds,Rockets,Display.Flares,*Bearing,
		Display.Vision == EVision::Night ? TEXT("NVG") : Display.Vision == EVision::WhiteHot ? TEXT("WHOT") : Display.Vision == EVision::BlackHot ? TEXT("BHOT") : TEXT("TV"),
		Burn>0 ? TEXT("FLARES OUT") : Warn>0 ? TEXT("MISSILE  [F]") : bReturning ? (bJet ? TEXT("RETURN TURN") : TEXT("TURN BACK")) : bJet && Airspeed<9400 ? TEXT("LOW SPEED") : TEXT("")));
}

FAirCommand AAirFlight::Controls(APlayerController& P,float Dt)
{
	FAirCommand I;
	float X,Y;
	P.GetInputMouseDelta(X,Y);
	I.Forward = P.IsInputKeyDown(EKeys::W) - P.IsInputKeyDown(EKeys::S);
	I.Side = P.IsInputKeyDown(EKeys::D) - P.IsInputKeyDown(EKeys::A);
	I.Lift = P.IsInputKeyDown(EKeys::SpaceBar) - P.IsInputKeyDown(EKeys::LeftControl);
	I.Turn = X*.16f + Dt*65*(P.IsInputKeyDown(EKeys::E)-P.IsInputKeyDown(EKeys::Q));
	I.Pitch = Y*.16f;
	if (!bJet)
	{
		// Stick on the mouse, pedals on A and D, collective on Shift and Space
		static const bool bTest = FParse::Param(FCommandLine::Get(),TEXT("AirTest")) || FParse::Param(FCommandLine::Get(),TEXT("AirTestLand"));
		if (bTest) return TestFlight(Dt);
		I.Bank = X*.16f + Dt*90*(P.IsInputKeyDown(EKeys::E)-P.IsInputKeyDown(EKeys::Q));
		I.Pitch += Dt*60*(P.IsInputKeyDown(EKeys::S)-P.IsInputKeyDown(EKeys::W));
		I.Turn = Dt*70*(P.IsInputKeyDown(EKeys::D)-P.IsInputKeyDown(EKeys::A));
		I.Lift = P.IsInputKeyDown(EKeys::LeftShift)-P.IsInputKeyDown(EKeys::SpaceBar);
		I.Forward = I.Side = 0;
	}
	I.bFire = P.IsInputKeyDown(EKeys::LeftMouseButton);
	I.bRocket = P.IsInputKeyDown(EKeys::RightMouseButton);
	I.bBoost = P.IsInputKeyDown(EKeys::LeftShift);
	I.bSeek = P.WasInputKeyJustPressed(EKeys::MiddleMouseButton);
	I.bView = P.WasInputKeyJustPressed(EKeys::V);
	I.bFlare = P.WasInputKeyJustPressed(EKeys::F);
	return I;
}

FAirCommand AAirFlight::Auto(UGunshipHub& H,float Dt)
{
	if (bJet && bHostile) return Intercept(H,Dt);
	FAirCommand I;
	I.bFlare = Warn>0;
	I.bSeek = true;
	const FVector Here = GetActorLocation();
	TArray<AUnitBase*> Targets;
	if (H.Force) H.Force->GetUnits(bHostile ? ETeam::Friendly : ETeam::Hostile,Targets);
	double Best = 220000;
	FVector Goal = H.ObjectivePlace;
	for (AUnitBase* T : Targets)
	{
		const double Range = FVector::Dist(Here,T->GetActorLocation());
		if (Range >= Best) continue;
		Best = Range;
		I.Aim = Goal = T->GetActorLocation()+FVector(0,0,70);
	}
	bool AirTarget = false;
	if (!bHostile)
	{
		double Priority = 150000;
		for (TActorIterator<AAirFlight> It(GetWorld()); It; ++It)
		{
			if (!It->bHostile || It->Display.Hull<=0) continue;
			const double Range = FVector::Dist(Here,It->GetActorLocation());
			if (Range>=Priority) continue;
			Priority = Best = Range;
			AirTarget = true;
			I.Aim = Goal = It->GetActorLocation();
		}
	}
	const FVector To = Goal-Here;
	I.Turn = FMath::Clamp(float(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,To.Rotation().Yaw)),-90*Dt,90*Dt);
	I.Pitch = float(To.Rotation().Pitch-GetActorRotation().Pitch)*FMath::Min(1.f,Dt*5);
	I.Forward = FMath::Clamp(float((To.Size2D()-30000)/12000),-.6f,1.f);
	I.Lift = FMath::Clamp(float((To.Z+16000)/5000),-1.f,1.f);
	if (bJet)
	{
		I.Lift = 0;
		I.Turn = 0;
		// It turns by banking, and pitch is degrees a second here
		const FRotator Now = GetActorRotation();
		I.Side = FMath::Clamp(float(FMath::FindDeltaAngleDegrees(Now.Yaw,To.Rotation().Yaw)/35.),-1.f,1.f);
		// Comes in high, then dives at the target
		const double Nose = To.Size2D()>75000 && !AirTarget ? FMath::Clamp((26000-Clearance)/900.,-15.,15.) : To.Rotation().Pitch;
		I.Pitch = float((Nose-Now.Pitch)*2.);
		I.Forward = FMath::Clamp((.55f-Throttle)*4.f,-1.f,1.f);
		// Break off close passes to leave enough room for another turn.
		if (Extend>0 || To.Size2D()<14000)
		{
			I.Side = 0;
			I.Pitch = float((16.-Now.Pitch)*2.);
		}
	}
	I.bFire = Best<105000;
	I.bRocket = !AirTarget && Best<72000 && Best>22000;
	if (!bHostile && H.Force && I.bFire)
	{
		TArray<AUnitBase*> Friends;
		H.Force->GetUnits(ETeam::Friendly,Friends);
		for (AUnitBase* Unit : Friends)
		{
			const double Room = FVector::Dist(Unit->GetActorLocation(),Goal);
			if (Room<850) I.bRocket = false;
			if (Room<420) I.bFire = false;
		}
	}
	return I;
}

void AAirFlight::Tick(float Seconds)
{
	Super::Tick(Seconds);
	UGunshipHub* H = UGunshipHub::Get(this);
	if (!H) return;
	const float Dt = FMath::Clamp(Seconds,.0001f,.2f);
	APlayerController* P = Cast<APlayerController>(GetController());
	if (bLocalSeat != (P && P->IsLocalController())) RefreshPilot();
	// Sensors belong to the local camera, including during autopilot and return.
	if (bLocalSeat && P)
	{
		if (P->WasInputKeyJustPressed(EKeys::T))
			SetVision(Display.Vision == EVision::WhiteHot ? EVision::BlackHot : EVision::WhiteHot);
		else if (P->WasInputKeyJustPressed(EKeys::N))
			SetVision(Display.Vision == EVision::Night ? EVision::Day : EVision::Night);
		else if (P->WasInputKeyJustPressed(EKeys::B))
			SetVision(EVision::Day);
	}
	StepRockets(Dt,*H);
	StepFriendShells(Dt);
	const bool bFight = H->Phase==EMissionPhase::Playing;
	if (HasAuthority() && bFight && TakeHits(*H)) return;
	if (Display.Hull<=0 || bWrecked) return;
	if (IsFlownHere())
	{
		if (!bFight && H->Phase!=EMissionPhase::Briefing) return;
		if (bGoingHome)
		{
			GoHome(Dt);
			if (IsActorBeingDestroyed()) return;
			Share(Dt);
			Look(Dt);
			Log(*H);
			return;
		}
		FAirCommand I = !bBot && P ? Controls(*P,Dt) : Auto(*H,Dt);
		// Time to get used to it before the shooting starts
		if (!bFight) I.bFire = I.bRocket = I.bSeek = I.bFlare = false;
		Step(I,Dt,*H);
		if (IsActorBeingDestroyed()) return;
		Share(Dt);
	}
	else Follow(Dt);
	Look(Dt);
	Log(*H);
}

bool AAirFlight::TakeHits(UGunshipHub& H)
{
	if (Pending<=0) return false;
	Display.Hull = FMath::Max(0.f,Display.Hull-Pending/250.f);
	SentHull = Display.Hull;
	UE_LOG(LogGunship,Log,TEXT("Air hit %.1f hull %.2f"),Pending,Display.Hull);
	Pending = 0;
	if (Display.Hull>0) return false;
	UE_LOG(LogGunship,Log,TEXT("Air lost"));
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
	FBlast Wreck;
	Wreck.Location = GetActorLocation();
	Wreck.Damage = 0;
	Wreck.Radius = 950;
	Wreck.Weapon = EGunWeapon::Gun40;
	Wreck.Team = ETeam::Hostile;
	// What a player flew stays, the mission looks at its hull
	const bool bPlayers = H.Planes.Contains(this);
	if (!bPlayers && bHostile && bCredited)
	{
		UE_LOG(LogGunship,Log,TEXT("Air kill hostile %s"),bJet ? TEXT("jet") : TEXT("helicopter"));
#ifdef GUNSHIP_AIR_EVENTS
		H.OnAirKill.Broadcast(bJet);
#endif
	}
	H.Explode(Wreck);
	if (!bPlayers) Destroy();
	return true;
}

void AAirFlight::Log(const UGunshipHub& H)
{
	static const bool bTour = FCString::Strifind(FCommandLine::Get(),TEXT("-Tour="))!=nullptr;
	const int32 Slot = int32(H.MissionTime/5);
	if (!bTour || Slot<=Logged) return;
	Logged = Slot;
	const FVector At = GetActorLocation()*.01;
	UE_LOG(LogGunship,Log,TEXT("Air at %d s: %s %s %s, %.0f %.0f %.0f m, %.0f m/s, hull %.2f, rockets out %d"),Slot*5,bHostile ? TEXT("hostile") : TEXT("friendly"),
		bJet ? TEXT("jet") : TEXT("helicopter"),IsFlownHere() ? TEXT("flown here") : TEXT("followed"),At.X,At.Y,At.Z,Motion.Size()*.01,Display.Hull,Flying.Num());
}

void AAirFlight::Look(float Dt)
{
	Beacon->SetVisibility(!bHostile && bOutside && FMath::Fmod(GetWorld()->GetTimeSeconds(),1.)<.22);
	Sparks->SetVisibility(Burn>0);
	Sparks->SetRelativeLocation({(Burn-3)*800.,0,(Burn-3)*360.});
	Angle = FMath::Fmod(Angle+1270*Dt,360.f);
	if (bJet) Blades->SetVisibility(bOutside && EnginePower>1.12);
	else Blades->SetRelativeRotation(FRotator(0,Angle,0));
}

void AAirFlight::Step(const FAirCommand& I,float Dt,UGunshipHub& H)
{
	if (I.bView) { bOutside = !bOutside; Camera(); }
	Warn -= Dt;
	Burn -= Dt;
	if (I.bFlare && Display.Flares && Burn<=0)
	{
		--Display.Flares;
		Burn = 3;
		Warn = 0;
		if (H.Plane.Get()==this) H.OnFlares.Broadcast();
		if (!HasAuthority()) ServerFlare();
	}
	Display.bMissileComing = Warn>0;
	FVector At = GetActorLocation();
	FRotator R = GetActorRotation();
	const FVector Old = At;
	IntegrateFlight(I,Dt,R,At,H.Place.Get());
	if (IsHandFlown() && Touch(Old,At,R,Dt,H))
	{
		SetActorLocationAndRotation(At,R);
		return;
	}
	SetActorLocationAndRotation(At,R);
	if (bJet && !bHostile && (bBot || !GetController()))
	{
		Extend -= Dt;
		if (Extend<=0 && !I.Aim.IsNearlyZero() && (I.Aim-At).Size2D()<14000) Extend = 6;
	}
	Display.Altitude = float(Clearance);
	Display.PlaneHeading = float(R.Yaw);
	if (bLocalSeat && H.Force)
	{
		TArray<AUnitBase*> Squad;
		H.Force->GetUnits(ETeam::Friendly,Squad);
		if (Squad.Num())
		{
			const FVector Way = Squad[0]->GetActorLocation()-At;
			const double Offset = FMath::FindDeltaAngleDegrees(R.Yaw,Way.Rotation().Yaw);
			Bearing = FString::Printf(TEXT("SQUAD %+.0f deg / %.0f m"),Offset,Way.Size()*.01);
		}
		else Bearing.Reset();
	}

	if (bJet && !bHostile) Seek(I,Dt);
	if (bHostile)
	{
		Extend -= Dt;
		if (!bJet || I.bFire || Fuse>0) Raid(Dt,H);
		else Attack = FMath::Max(0.f,Attack-Dt);
		return;
	}
	const FCollisionQueryParams Query(TEXT("AirFire"),false,this);
	FHitResult Hit;
	const FVector Eye = Lens->GetComponentLocation();
	const FVector End = Eye + R.Vector()*240000;
	Display.Aim = GetWorld()->LineTraceSingleByChannel(Hit,Eye,End,ECC_Visibility,Query) ? FVector(Hit.ImpactPoint) : End;
	const FVector Target = (bBot || !GetController()) && !I.Aim.IsNearlyZero() ? I.Aim : Display.Aim;
	const FVector Dir = (Target-At).GetSafeNormal();
	const bool Turret = !bJet && (bBot || !GetController());
	const bool Aligned = FVector::DotProduct(Dir,R.Vector()) > (Turret ? .65 : .965);
	Reload -= Dt;
	Rack -= Dt;
	Cycle -= Dt;
	if (!Display.Rounds && Reload<=0) Display.Rounds = Display.RoundsFull;
	if (!Rockets && Rack<=0) Rockets = 12;
	if (Aligned && I.bFire && Cycle<=0 && Display.Rounds)
	{
		Cycle = bJet ? .045f : .066f;
		if (!--Display.Rounds) Reload = 2.5f;
		const bool Found = GetWorld()->LineTraceSingleByChannel(Hit,At,At+Dir*180000,ECC_Visibility,Query);
		FireGun(At,Found ? FVector(Hit.ImpactPoint) : At+Dir*180000,Found,Found ? Cast<AAirFlight>(Hit.GetActor()) : nullptr,H);
	}
	if (Aligned && I.bRocket && Rack<=0)
	{
		FireRocket(At,Dir*56000,nullptr);
		Rack = --Rockets ? .38f : 7.f;
	}
}

void UAirSession::ClearSupport()
{
	for (TActorIterator<AAirFlight> It(GetWorld()); It; ++It)
		if (!It->GetController()) It->Destroy();
}

void UAirSession::Wave(int32 Index)
{
	UGunshipHub* H = UGunshipHub::Get(this);
	if (!H || H->bZombies || !H->Force || (Index!=0 && Index!=1)) return;
	TArray<AUnitBase*> Squad;
	H->Force->GetUnits(ETeam::Friendly,Squad);
	if (!Squad.Num()) return;
	const FVector Start = Squad[0]->GetActorLocation()+(Index==1 ? FVector(-94000,-58000,48000) : FVector(68000,24000,14000));
	if (AAirFlight* Enemy = GetWorld()->SpawnActor<AAirFlight>(Start,FRotator(-10,Index==1 ? 35 : 200,0)))
		Enemy->Launch(true,true,Index==1);
}

void AAirFlight::GoHome(float Dt)
{
	const FVector At = GetActorLocation();
	FRotator R = GetActorRotation();
	// Away from the town, climbing
	const double Yaw = At.IsNearlyZero() ? R.Yaw : At.Rotation().Yaw;
	R.Yaw += FMath::Clamp(FMath::FindDeltaAngleDegrees(R.Yaw,Yaw),-28.*Dt,28.*Dt);
	R.Pitch = FMath::FInterpTo(R.Pitch,bJet ? 9. : -8.,Dt,1.);
	R.Roll = FMath::FInterpTo(R.Roll,0.,Dt,1.);
	const FVector Way = (FRotator(0,R.Yaw,0).Vector()+FVector(0,0,.12)).GetSafeNormal();
	Motion = FMath::VInterpTo(Motion,Way*(bJet ? 21000. : 6000.),Dt,.8);
	SetActorLocationAndRotation(At+Motion*Dt,R);
	if (At.Size2D()>400000)
	{
		UE_LOG(LogGunship,Log,TEXT("Air hostile %s went home"),bJet ? TEXT("jet") : TEXT("helicopter"));
		Destroy();
	}
}

void AAirFlight::Raid(float Dt,UGunshipHub& H)
{
	const FVector Here = GetActorLocation();
	if (Fuse>0)
	{
		Fuse -= Dt;
		if (Fuse>0) return;
		FHitResult Contact;
		if (GetWorld()->LineTraceSingleByChannel(Contact,Here,Mark,ECC_Visibility,FCollisionQueryParams(TEXT("Raid"),false,this)))
			Mark = Contact.ImpactPoint;
		H.OnGroundShot.Broadcast(Here,Mark,ETeam::Hostile);
		FBlast B;
		B.Location = Mark;
		B.Team = ETeam::Hostile;
		B.Weapon = EGunWeapon::Ground;
		B.Damage = 14;
		B.Radius = 600;
		H.Explode(B);
		bPlaneRun = true;
	}
	Attack -= Dt;
	if (Attack>0) return;
	if (bPlaneRun)
	{
		APlaneBase* Prey = bJet ? Quarry.Get() : H.Planes.Num()>1 ? H.Planes[FMath::RandHelper(H.Planes.Num())].Get() : H.Plane.Get();
		if (!IsValid(Prey) || !H.Force) return;
		if (bJet) Extend = 5;
		// Flies, hits and loses its way like one from the ground
		H.Force->ShowMissile(Here,Prey,Prey->GetActorLocation());
		H.MissilePrey = H.Planes.Num()>1 || Prey!=H.Plane.Get() ? Prey : nullptr;
		H.OnMissile.Broadcast(Here);
		if (AAirFlight* Ally = Cast<AAirFlight>(Prey))
			if (!Ally->GetController()) Ally->Warning(Here);
		bPlaneRun = bJet;
		Attack = 11;
		bGoingHome = --Missiles<=0;
		return;
	}
	else
	{
		TArray<AUnitBase*> Squad;
		if (H.Force) H.Force->GetUnits(ETeam::Friendly,Squad);
		if (!Squad.Num()) return;
		Mark = Squad[0]->GetActorLocation();
		if (FVector::Dist(Here,Mark)>75000) return;
		H.OnGroundShot.Broadcast(Here,Mark+FVector(0,0,400),ETeam::Hostile);
	}
	Fuse = 4;
	Attack = 11;
}
