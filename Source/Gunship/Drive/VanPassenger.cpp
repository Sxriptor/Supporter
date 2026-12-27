#include "Drive/VanPassenger.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Drive/DriveVan.h"
#include "Drive/SPassengerHud.h"
#include "Drive/VanUnit.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Ground/GroundModels.h"
#include "Gunship.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "Shared/LowPoly.h"
#include "Shared/PadInput.h"
#include "Units/UnitModels.h"

namespace PassengerLocal
{
	struct FSeat
	{
		FVector Eye;
		/** Leans this far out to shoot. */
		FVector Lean;
		/** Middle of what the gun reaches, and how far to both sides. */
		double Yaw, Half;
	};
	/** The window beside the driver, the open back doors, the roof hatch. */
	static const FSeat Places[AVanPassenger::Seats] = {{{52, 44, 168}, {4, 46, 6}, 88, 66}, {{-248, 0, 172}, {-22, 0, 0}, 180, 78}, {{30, 0, 292}, {0, 0, 0}, 0, 180}};
	static constexpr double Range = 40000.0;
	static constexpr float ShotGap = .095f;
}

AVanPassenger::AVanPassenger()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the units have moved
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Tags.Add(TEXT("AirPilot"));
	Tags.Add(TEXT("InVan"));
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(12.f);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Seat")));
	Lens = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
	Lens->SetupAttachment(RootComponent);
	Lens->SetFieldOfView(85.f);
	Cab = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cab"));
	Figure = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Figure"));
	FigureArms = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FigureArms"));
	Gun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gun"));
	Hands[0] = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftArm"));
	Hands[1] = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightArm"));
	Flash = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flash"));
	for (UStaticMeshComponent* Part : {Cab.Get(), Figure.Get(), FigureArms.Get(), Gun.Get(), Hands[0].Get(), Hands[1].Get(), Flash.Get()})
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetVisibility(false);
	}
	Cab->SetupAttachment(RootComponent);
	Figure->SetupAttachment(RootComponent);
	FigureArms->SetupAttachment(Figure);
	Gun->SetupAttachment(Lens);
	Hands[0]->SetupAttachment(Gun);
	Hands[1]->SetupAttachment(Gun);
	Flash->SetupAttachment(Gun);
}

void AVanPassenger::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AVanPassenger, Van);
	DOREPLIFETIME(AVanPassenger, Seat);
	DOREPLIFETIME(AVanPassenger, bOut);
	DOREPLIFETIME_CONDITION(AVanPassenger, SentYaw, COND_SkipOwner);
}

// ---- Host

bool AVanPassenger::SeatIn(APlayerController& Guest)
{
	UWorld* World = Guest.GetWorld();
	if (!World || World->GetNetMode() == NM_Client || !ADriveVan::IsDriving(&Guest))
	{
		return false;
	}
	AVanUnit* Ride = nullptr;
	for (TActorIterator<AVanUnit> It(World); It && !Ride; ++It)
	{
		Ride = It->IsAlive() ? *It : nullptr;
	}
	bool bTaken[Seats] = {};
	for (TActorIterator<AVanPassenger> It(World); It; ++It)
	{
		// Somebody who has left the game leaves the seat too
		if (!It->bOut && It->GetController() && It->Seat < Seats)
		{
			bTaken[It->Seat] = true;
		}
	}
	int32 Free = 0;
	while (Free < Seats && bTaken[Free])
	{
		++Free;
	}
	if (!Ride || Free == Seats)
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.Owner = &Guest;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AVanPassenger* New = World->SpawnActor<AVanPassenger>(AVanPassenger::StaticClass(), Ride->GetActorTransform(), Params);
	if (!New)
	{
		return false;
	}
	New->Van = Ride;
	New->Seat = static_cast<uint8>(Free);
	APawn* Old = Guest.GetPawn();
	Guest.Possess(New);
	if (Old)
	{
		Old->Destroy();
	}
	UE_LOG(LogGunship, Display, TEXT("Van: a guest takes seat %d"), Free + 1);
	return true;
}

bool AVanPassenger::IsWaiting(const APawn* Pawn)
{
	const AVanPassenger* Me = Cast<AVanPassenger>(Pawn);
	return Me && Me->bOut;
}

void AVanPassenger::GetOut()
{
	bOut = true;
	ForceNetUpdate();
}

void AVanPassenger::ServerLook_Implementation(uint16 Yaw)
{
	SentYaw = Yaw;
}

void AVanPassenger::ServerRound_Implementation(FVector_NetQuantize From, FVector_NetQuantize To, AUnitBase* Struck, bool bHead)
{
	TakeRound(From, To, Struck, bHead);
}

void AVanPassenger::TakeRound(const FVector& From, const FVector& To, AUnitBase* Struck, bool bHead)
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!HasAuthority() || !Hub || Hub->Phase != EMissionPhase::Playing || bOut || !Van || !Van->IsAlive() || Allowance < 1.f || From.ContainsNaN() || To.ContainsNaN()
		|| FVector::Dist(From, Van->GetActorLocation()) > 6000.0 || FVector::Dist(From, To) > PassengerLocal::Range * 1.1)
	{
		return;
	}
	Allowance -= 1.f;
	const APlayerState* Mine = GetPlayerState();
	Hub->Shooter = Mine ? Mine->GetPlayerId() : INDEX_NONE;
	Hub->OnGroundShot.Broadcast(From, To, ETeam::Friendly);
	Hub->Shooter = INDEX_NONE;
	// They see everybody a moment late, so a hit a few steps beside is still a hit
	if (!IsValid(Struck) || Struck->Team != ETeam::Hostile || !Struck->IsAlive() || FVector::Dist(Struck->GetActorLocation(), To) > 1200.0)
	{
		return;
	}
	const bool bMan = Struck->Kind == EUnitKind::Rifleman || Struck->Kind == EUnitKind::Rocketeer || Struck->Kind == EUnitKind::MissileTeam;
	const float Damage = bMan ? (bHead ? 40.f : 16.f) : Struck->Kind == EUnitKind::Armor ? 0.f : 4.f;
	if (Damage <= 0.f)
	{
		return;
	}
	FHitResult Hit;
	Hit.ImpactPoint = Hit.Location = To;
	Struck->TakeDamage(Damage, FPointDamageEvent(Damage, Hit, (To - From).GetSafeNormal(), UDamageType::StaticClass()), GetController(), this);
	if (!Struck->IsAlive())
	{
		ClientKill();
	}
}

void AVanPassenger::ClientKill_Implementation()
{
	++Kills;
	KillAt = GetWorld()->GetTimeSeconds();
}

// ---- The one who sits there

void AVanPassenger::BeginHere()
{
	bBegun = true;
	const PassengerLocal::FSeat& Mine = PassengerLocal::Places[FMath::Min<int32>(Seat, Seats - 1)];
	Head = FRotator(0, Seat == 1 ? 180.0 : Seat == 0 ? 20.0 : 0.0, 0);
	Lens->SetRelativeLocation(Mine.Eye);
	if (Seat == 0)
	{
		Cab->SetStaticMesh(ADriveVan::GetCabMesh());
		Cab->SetVisibility(true);
		Van->ShowShell(false);
	}
	Gun->SetStaticMesh(GroundModels::Rifle());
	Hands[0]->SetStaticMesh(GroundModels::LeftArm());
	Hands[1]->SetStaticMesh(GroundModels::RightArm());
	Flash->SetStaticMesh(GroundModels::Flash());
	Flash->SetRelativeLocation(GroundModels::RifleMuzzle + FVector(6, 0, 0));
	Flash->SetRelativeScale3D(FVector(.1));
	Heat::Set(Flash, 1.f);
	for (UStaticMeshComponent* Part : {Gun.Get(), Hands[0].Get(), Hands[1].Get()})
	{
		Part->SetVisibility(true);
	}
	Figure->SetVisibility(false);
	FigureArms->SetVisibility(false);
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->Plane = this;
		Hub->OnCaption.AddUObject(this, &AVanPassenger::Caption);
	}
	SetVision(EVision::Day);
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		Hud = SNew(SPassengerHud).Rider(this).Visibility(EVisibility::HitTestInvisible);
		Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 11);
	}
	UE_LOG(LogGunship, Display, TEXT("Van: sitting in seat %d"), Seat + 1);
}

void AVanPassenger::EndPlay(const EEndPlayReason::Type Reason)
{
	Sounds.StopAll();
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (Viewport && Hud.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
	}
	Hud.Reset();
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnCaption.RemoveAll(this);
		if (Hub->Plane == this)
		{
			Hub->Plane = nullptr;
		}
	}
	if (bBegun)
	{
		UE_LOG(LogGunship, Display, TEXT("Van: out of the seat, %d rounds, %d kills"), Fired, Kills);
	}
	Super::EndPlay(Reason);
}

FSensorView AVanPassenger::GetView() const
{
	FSensorView View;
	View.Vision = Shown;
	return View;
}

void AVanPassenger::SetVision(EVision Vision)
{
	Shown = Vision;
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (Hub && Hub->Plane == this)
	{
		Hub->OnVision.Broadcast(Vision);
	}
}

void AVanPassenger::Caption(const FText& Speaker, const FText& Words, float Seconds)
{
	Said = Speaker.ToString() + TEXT(":  ") + Words.ToString();
	SaidUntil = GetWorld()->GetTimeSeconds() + Seconds;
}

FString AVanPassenger::GetSaid() const
{
	return GetWorld()->GetTimeSeconds() < SaidUntil ? Said : FString();
}

float AVanPassenger::SinceHit() const
{
	return static_cast<float>(GetWorld()->GetTimeSeconds() - HitAt);
}

float AVanPassenger::SinceKill() const
{
	return static_cast<float>(GetWorld()->GetTimeSeconds() - KillAt);
}

bool AVanPassenger::CanAim() const
{
	const PassengerLocal::FSeat& Mine = PassengerLocal::Places[FMath::Min<int32>(Seat, Seats - 1)];
	return FMath::Abs(FMath::FindDeltaAngleDegrees(Mine.Yaw, Head.Yaw)) <= Mine.Half;
}

void AVanPassenger::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, .1f);
	Allowance = FMath::Min(Allowance + Dt * 12.f, 15.f);
	Sounds.Step(DeltaSeconds);
	if (!Van)
	{
		return;
	}
	SetActorTransform(Van->GetActorTransform());
	APlayerController* Player = Cast<APlayerController>(GetController());
	if (!Player || !Player->IsLocalController())
	{
		if (!Figure->GetStaticMesh())
		{
			Figure->SetStaticMesh(UnitModels::Torso(ETeam::Friendly, Seat + 1));
			FigureArms->SetStaticMesh(UnitModels::Arms(ETeam::Friendly, EUnitKind::Rifleman, Seat + 1));
			FigureArms->SetRelativeLocation(FVector(0, 0, UnitModels::ShoulderHeight));
			Heat::Set(Figure, .8f);
			Heat::Set(FigureArms, .8f);
		}
		// Eyes of a standing soldier are at about 165
		const FVector Eye = PassengerLocal::Places[FMath::Min<int32>(Seat, Seats - 1)].Eye;
		Figure->SetRelativeLocationAndRotation(Eye - FVector(0, 0, 165), FRotator(0, FRotator::DecompressAxisFromShort(SentYaw), 0));
		Figure->SetVisibility(!bOut);
		FigureArms->SetVisibility(!bOut);
		return;
	}
	if (!bBegun)
	{
		BeginHere();
	}
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	Ridden += Dt;
	bFire = bAim = false;
	if (Hub && !bOut && Van->IsAlive() && (Hub->Phase == EMissionPhase::Playing || Hub->Phase == EMissionPhase::Briefing))
	{
		Controls(*Player, Dt);
		static const bool bBot = FParse::Param(FCommandLine::Get(), TEXT("PassengerBot"));
		if (bBot)
		{
			Auto(Dt);
		}
		Shoot(Dt);
	}
	MoveView(Dt);
	LookIn -= Dt;
	if (LookIn <= 0.f)
	{
		LookIn = .1f;
		ServerLook(FRotator::CompressAxisToShort(Head.Yaw));
	}
}

void AVanPassenger::Controls(APlayerController& Player, float Dt)
{
	const auto Down = [&Player](const FKey& Key) { return Player.IsInputKeyDown(Key); };
	const auto Hit = [&Player](const FKey& Key) { return Player.WasInputKeyJustPressed(Key); };
	bAim = Down(EKeys::RightMouseButton) || Down(EKeys::Gamepad_LeftTrigger);
	bFire = Down(EKeys::LeftMouseButton) || Down(EKeys::Gamepad_RightTrigger);
	const UGunshipSettings* Settings = UGunshipSettings::Get(this);
	const double Speed = .0011 * Lens->FieldOfView * (Settings ? Settings->MouseSpeed : 1.f);
	FVector2D Way = FVector2D::ZeroVector;
	if (Player.PlayerInput)
	{
		// Raw, as on foot
		Way = FVector2D(Player.PlayerInput->GetRawKeyValue(EKeys::MouseX), Player.PlayerInput->GetRawKeyValue(EKeys::MouseY)) * Speed;
	}
	Way += PadInput::Stick(Player, true) * (190.0 * Lens->FieldOfView / 85.0 * Dt);
	Head.Yaw = FRotator::NormalizeAxis(Head.Yaw + Way.X);
	Head.Pitch = FMath::Clamp(Head.Pitch + Way.Y, -60.0, 65.0);
	if ((Hit(EKeys::R) || Hit(EKeys::Gamepad_FaceButton_Left)) && Rounds < FullRounds && LoadLeft <= 0.f)
	{
		LoadLeft = 2.2f;
		Sounds.Play(this, EGroundSound::MagOut, .8f);
	}
	if (Hit(EKeys::N) || Hit(EKeys::Gamepad_DPad_Up))
	{
		SetVision(Shown == EVision::Night ? EVision::Day : EVision::Night);
	}
	if (Hit(EKeys::H) || Hit(EKeys::Gamepad_Special_Left))
	{
		bKeys = !AreKeysShown();
		Ridden = 1000.f;
	}
}

void AVanPassenger::Auto(float Dt)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	TArray<AUnitBase*> Units;
	if (Hub->Force)
	{
		Hub->Force->GetUnits(ETeam::Hostile, Units);
	}
	const FVector Eye = Lens->GetComponentLocation();
	const PassengerLocal::FSeat& Mine = PassengerLocal::Places[FMath::Min<int32>(Seat, Seats - 1)];
	double Least = 20000.0;
	FRotator Want = Head;
	bool bSeen = false;
	for (const AUnitBase* Unit : Units)
	{
		const double Far = Unit && Unit->IsAlive() ? FVector::Dist(Unit->GetActorLocation(), Eye) : 1e9;
		if (Far >= Least)
		{
			continue;
		}
		const FVector Chest = Unit->GetActorLocation() + FVector(0, 0, 110);
		const FRotator Local = GetActorQuat().UnrotateVector(Chest - Eye).Rotation();
		FHitResult Block;
		FCollisionQueryParams Params(TEXT("PassengerBot"), false, this);
		Params.AddIgnoredActor(Van);
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Mine.Yaw, Local.Yaw)) < Mine.Half - 3.0
			&& (!GetWorld()->LineTraceSingleByChannel(Block, Eye, Chest, ECC_Visibility, Params) || Cast<AUnitBase>(Block.GetActor())))
		{
			Least = Far;
			Want = Local;
			bSeen = true;
		}
	}
	Head = FMath::RInterpTo(Head, Want, Dt, 9.f);
	bAim = bSeen;
	bFire = bSeen && FMath::Abs(FMath::FindDeltaAngleDegrees(Head.Yaw, Want.Yaw)) < 1.2;
}

void AVanPassenger::Shoot(float Dt)
{
	ShotIn = FMath::Max(ShotIn - Dt, -Dt);
	Kick = FMath::Max(Kick - Dt * 7.f, 0.f);
	FlashLeft -= Dt;
	Flash->SetVisibility(FlashLeft > 0.f);
	if (LoadLeft > 0.f)
	{
		const float Before = LoadLeft;
		LoadLeft -= Dt;
		if (Before > .9f && LoadLeft <= .9f)
		{
			Sounds.Play(this, EGroundSound::MagIn, .8f);
		}
		if (Before > .3f && LoadLeft <= .3f)
		{
			Sounds.Play(this, EGroundSound::Bolt, .8f);
		}
		if (LoadLeft <= 0.f)
		{
			Rounds = FullRounds;
		}
		return;
	}
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!bFire || !CanAim() || !Hub || Hub->Phase != EMissionPhase::Playing)
	{
		return;
	}
	if (Rounds <= 0)
	{
		LoadLeft = 2.2f;
		Sounds.Play(this, EGroundSound::MagOut, .8f);
		return;
	}
	for (int32 Count = 0; Count < 3 && ShotIn <= 0.f && Rounds > 0; ++Count)
	{
		ShotIn += PassengerLocal::ShotGap;
		--Rounds;
		FireRound();
	}
}

void AVanPassenger::FireRound()
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	const FVector Eye = Lens->GetComponentLocation();
	const double Loose = (bAim ? .25 : 1.3) + FMath::Abs(Van->GetSpeed()) / 2700.0 * (bAim ? .5 : 1.2);
	const FVector Way = FMath::VRandCone(Lens->GetComponentRotation().Vector(), FMath::DegreesToRadians(Loose));
	FCollisionQueryParams Params(TEXT("PassengerRifle"), false, this);
	TArray<AUnitBase*> Own;
	if (Hub->Force)
	{
		Hub->Force->GetUnits(ETeam::Friendly, Own);
	}
	Params.AddIgnoredActor(Van);
	for (const AUnitBase* Unit : Own)
	{
		Params.AddIgnoredActor(Unit);
	}
	FHitResult Hit;
	const FVector End = Eye + Way * PassengerLocal::Range;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params);
	const FVector Stop = bHit ? FVector(Hit.ImpactPoint) : End;
	++Fired;
	Kick = FMath::Min(Kick + 1.f, 1.6f);
	FlashLeft = .035f;
	Head.Pitch = FMath::Min(Head.Pitch + FMath::FRandRange(.15, .32), 65.0);
	Head.Yaw += FMath::FRandRange(-.13, .13);
	Sounds.Play(this, EGroundSound::Shot, .8f, FMath::FRandRange(.95f, 1.05f));
	const double Ahead = FMath::Min(3500.0, FVector::Dist(Eye, Stop) * .7);
	const FVector From = Eye + Way * Ahead - FVector(0, 0, FMath::Min(Ahead * .05, 90.0));
	AUnitBase* Struck = bHit ? Cast<AUnitBase>(Hit.GetActor()) : nullptr;
	if (Struck && Struck->Team == ETeam::Hostile && Struck->IsAlive())
	{
		HitAt = GetWorld()->GetTimeSeconds();
		Sounds.Play(this, EGroundSound::HitMark, .6f);
	}
	bool bHead = false;
	if (Struck && Hit.GetComponent())
	{
		const FBox Bounds = Hit.GetComponent()->Bounds.GetBox();
		bHead = Hit.ImpactPoint.Z > FMath::Lerp(Bounds.Min.Z, Bounds.Max.Z, .8);
	}
	if (!HasAuthority())
	{
		// On this screen at once; the host tells everybody else
		Hub->OnGroundShot.Broadcast(From, Stop, ETeam::Friendly);
		ServerRound(From, Stop, Struck, bHead);
	}
	else
	{
		TakeRound(From, Stop, Struck, bHead);
	}
}

void AVanPassenger::MoveView(float Dt)
{
	const PassengerLocal::FSeat& Mine = PassengerLocal::Places[FMath::Min<int32>(Seat, Seats - 1)];
	const bool bCan = CanAim() && !bOut;
	LeanOut = FMath::FInterpTo(LeanOut, bCan ? 1.f : 0.f, Dt, 7.f);
	const double Time = GetWorld()->GetTimeSeconds();
	const auto Noise = [Time](double Pace, double Row) { return static_cast<double>(FMath::PerlinNoise1D(static_cast<float>(FMath::Fmod(Time * Pace, 1000.0) + Row))); };
	const double Rough = FMath::Clamp(FMath::Abs(Van->GetSpeed()) / 2700.0, 0.0, 1.0) * (Van->IsOffRoad() ? 1.2 : .35);
	Lens->SetRelativeLocationAndRotation(Mine.Eye + Mine.Lean * LeanOut + FVector(0, Noise(7, 4.0), Noise(9, 9.0)) * Rough * 2.0,
		(Head + FRotator(Noise(13, 3.0) * Rough * .5, Noise(11, 70.0) * Rough * .4, Noise(8, 31.0) * Rough)).Quaternion());
	Lens->SetFieldOfView(FMath::FInterpTo(Lens->FieldOfView, bAim && bCan ? 55.f : 85.f, Dt, 11.f));
	// Up to the eye when aiming, away when the van is in the way
	const FVector Hip(34, 13, -15), Sight(30.0 - GroundModels::RifleSight.X, 0, -GroundModels::RifleSight.Z), Low(24, 10, -42);
	const FVector Want = LoadLeft > 0.f ? Hip + FVector(-4, -4, -9) : !bCan ? Low : bAim ? Sight : Hip;
	Gun->SetRelativeLocation(FMath::VInterpTo(Gun->GetRelativeLocation() + FVector(Kick * -.35, 0, 0), Want, Dt, 12.f));
	Gun->SetRelativeRotation(FMath::RInterpTo(Gun->GetRelativeRotation(), LoadLeft > 0.f ? FRotator(12, 0, -28) : bCan ? FRotator(Kick * .5, 0, 0) : FRotator(-30, -25, 0), Dt, 12.f));
}
