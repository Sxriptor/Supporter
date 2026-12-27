#include "Drive/DriveBoat.h"

#include "Audio/GameAudio.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Drive/BoatChart.h"
#include "Drive/BoatUnit.h"
#include "Drive/SBoatHud.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shared/GunshipHub.h"
#include "Shared/PadInput.h"

namespace DriveBoatLocal
{
	static constexpr float BetweenShots = .11f;
	/** The cross lies above the boat, or the crew would be in the way. */
	static constexpr double FocusUp = 320.0;
}

ADriveBoat::ADriveBoat()
{
	PrimaryActorTick.bCanEverTick = true;
	// The gun camera's display and its sound stay away
	Tags.Add(TEXT("AirPilot"));
	Tags.Add(TEXT("InVan"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Seat")));
	Lens = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
	Lens->SetupAttachment(RootComponent);
	Lens->SetFieldOfView(84.f);
}

void ADriveBoat::Begin(ABoatUnit& InBoat, TSharedPtr<FBoatChart> InChart)
{
	Boat = &InBoat;
	Chart = InChart;
	bBot = FParse::Param(FCommandLine::Get(), TEXT("BoatBot"));
	UGunshipHub* Hub = UGunshipHub::Get(this);
	bLamp = Hub && Hub->bNight;
	SetVision(EVision::Day);
	if (Hub)
	{
		Hub->OnCaption.AddUObject(this, &ADriveBoat::Caption);
	}
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		Hud = SNew(SBoatHud).Driver(this).Visibility(EVisibility::HitTestInvisible);
		Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 11);
	}
	SetActorTransform(Boat->GetActorTransform());
	ChaseYaw = GetActorRotation().Yaw;
	MoveCamera(0.f);
}

void ADriveBoat::EndPlay(const EEndPlayReason::Type Reason)
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (Viewport && Hud.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
	}
	Hud.Reset();
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnCaption.RemoveAll(this);
	}
	Sounds.StopAll();
	for (UAudioComponent* Sound : {Engine.Get(), Wind.Get()})
	{
		if (Sound)
		{
			Sound->Stop();
		}
	}
	Super::EndPlay(Reason);
}

FSensorView ADriveBoat::GetView() const
{
	FSensorView View;
	View.Vision = Shown;
	View.PlaneHeading = static_cast<float>(GetActorRotation().Yaw);
	return View;
}

void ADriveBoat::SetVision(EVision Vision)
{
	Shown = Vision;
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (Hub && Hub->Plane == this)
	{
		Hub->OnVision.Broadcast(Vision);
	}
}

void ADriveBoat::Caption(const FText& Speaker, const FText& Words, float Seconds)
{
	Said = Speaker.ToString() + TEXT(":  ") + Words.ToString();
	SaidUntil = GetWorld()->GetTimeSeconds() + Seconds;
}

FString ADriveBoat::GetSaid() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < SaidUntil ? Said : FString();
}

double ADriveBoat::GetSinceHit() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() - HitAt : 100.0;
}

void ADriveBoat::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	APlayerController* Player = Cast<APlayerController>(GetController());
	Sounds.Step(DeltaSeconds);
	if (!Hub || !IsValid(Boat) || !Player)
	{
		return;
	}
	const float Dt = FMath::Min(DeltaSeconds, .2f);
	if (!Boat->IsAlive())
	{
		if (Engine)
		{
			Engine->SetVolumeMultiplier(.001f);
		}
		return;
	}
	FBoatInput Input;
	bFire = false;
	if (Hub->Phase == EMissionPhase::Playing || Hub->Phase == EMissionPhase::Briefing)
	{
		Driven += Dt;
		Input = Controls(*Player, Dt);
		if (bBot)
		{
			Input = Auto(Dt);
		}
	}
	Boat->Drive(Input, Dt);
	SetActorLocationAndRotation(Boat->GetActorLocation(), FRotator(0, Boat->GetActorRotation().Yaw, 0));
	MoveCamera(Dt);
	StepGun(Dt);
	StepSound(Dt);
}

FBoatInput ADriveBoat::Controls(APlayerController& Player, float Dt)
{
	const auto Down = [&Player](const FKey& Key) { return Player.IsInputKeyDown(Key) ? 1.f : 0.f; };
	FBoatInput Input;
	Input.Gas = FMath::Clamp(FMath::Max(Down(EKeys::W), Down(EKeys::Up)) + Player.GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis)
		- FMath::Max(Down(EKeys::S), Down(EKeys::Down)) - Player.GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis), -1.f, 1.f);
	Input.Steer = FMath::Clamp(FMath::Max(Down(EKeys::D), Down(EKeys::Right)) - FMath::Max(Down(EKeys::A), Down(EKeys::Left)) + static_cast<float>(PadInput::Stick(Player, false, 1.4).X), -1.f, 1.f);
	Input.bBoost = Down(EKeys::LeftShift) > 0.f || Down(EKeys::SpaceBar) > 0.f || Down(EKeys::Gamepad_FaceButton_Bottom) > 0.f;
	bFire = Down(EKeys::LeftMouseButton) > 0.f || Down(EKeys::Gamepad_RightShoulder) > 0.f;

	if (Player.WasInputKeyJustPressed(EKeys::L) || Player.WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Left))
	{
		bLamp = !bLamp;
		Boat->SetLamp(bLamp);
	}
	if (Player.WasInputKeyJustPressed(EKeys::N) || Player.WasInputKeyJustPressed(EKeys::Gamepad_DPad_Up))
	{
		SetVision(Shown == EVision::Night ? EVision::Day : EVision::Night);
	}
	if (Player.WasInputKeyJustPressed(EKeys::H) || Player.WasInputKeyJustPressed(EKeys::Gamepad_Special_Left))
	{
		bKeys = !AreKeysShown();
		Driven = 1000.f;
	}

	float X = 0.f, Y = 0.f;
	Player.GetInputMouseDelta(X, Y);
	// 130 degrees a second
	const FVector2D Look = PadInput::Stick(Player, true) * (130.0 / 2.0 * Dt);
	X += static_cast<float>(Look.X);
	Y += static_cast<float>(Look.Y);
	LookIdle = bFire || FMath::Abs(X) + FMath::Abs(Y) > .01f ? 0.f : LookIdle + Dt;
	Head.Yaw = FRotator::NormalizeAxis(Head.Yaw + X * 2.0);
	Head.Pitch = FMath::Clamp(Head.Pitch + Y * 2.0, -24.0, 32.0);
	bBack = Down(EKeys::C) > 0.f || Down(EKeys::Gamepad_RightThumbstick) > 0.f;
	if (LookIdle > 2.5f && FMath::Abs(Boat->GetSpeed()) > 200.f)
	{
		// Eyes ahead again
		const double Rest = FMath::Exp(-2.5 * Dt);
		Head.Yaw *= Rest;
		Head.Pitch *= Rest;
	}
	return Input;
}

FBoatInput ADriveBoat::Auto(float Dt)
{
	FBoatInput Input;
	if (Line.Num() < 2)
	{
		return Input;
	}
	// A point on the way some way ahead of the nearest one
	const FVector2D Here(GetActorLocation()), Ahead(GetActorForwardVector());
	double Reach = 900.0 + FMath::Abs(Boat->GetSpeed()) * .5, Best = UE_BIG_NUMBER;
	int32 At = 1;
	FVector2D Goal = Here;
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		const FVector2D Near = FMath::ClosestPointOnSegment2D(Here, FVector2D(Line[Index - 1]), FVector2D(Line[Index]));
		if (FVector2D::DistSquared(Near, Here) < Best)
		{
			Best = FVector2D::DistSquared(Near, Here);
			Goal = Near;
			At = Index;
		}
	}
	for (; At < Line.Num() && Reach > 0.0; ++At)
	{
		const FVector2D End(Line[At]);
		const double Length = FVector2D::Distance(Goal, End);
		Goal = Length > Reach ? Goal + (End - Goal) * (Reach / Length) : End;
		Reach -= Length;
	}
	const FVector2D To = (Goal - Here).GetSafeNormal();
	const double Off = FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(Ahead, To), FVector2D::DotProduct(Ahead, To)));
	Input.Steer = FMath::Clamp(static_cast<float>(Off) / 25.f, -1.f, 1.f);
	Input.Gas = FMath::Abs(Off) > 70.0 ? .25f : FMath::Abs(Off) > 25.0 ? .55f : 1.f;
	Input.bBoost = FMath::Abs(Off) < 8.0;
	Stuck = FMath::Abs(Boat->GetSpeed()) < 90.f ? Stuck + Dt : 0.f;
	if (Stuck > 2.f)
	{
		Stuck = 0.f;
		Backing = 1.8f;
	}
	Backing -= Dt;
	if (Backing > 0.f)
	{
		Input.Gas = -1.f;
		Input.Steer = Off > 0.0 ? -1.f : 1.f;
	}
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	TArray<AUnitBase*> Others;
	if (Hub && Hub->Force)
	{
		Hub->Force->GetUnits(ETeam::Hostile, Others);
	}
	const AUnitBase* Prey = nullptr;
	double Gap = 14000.0;
	for (const AUnitBase* Unit : Others)
	{
		const double Way = FVector::Dist(Unit->GetActorLocation(), GetActorLocation());
		if (Way < Gap)
		{
			Gap = Way;
			Prey = Unit;
		}
	}
	FRotator Want = FRotator::ZeroRotator;
	if (Prey)
	{
		Want = (Prey->GetActorLocation() + FVector(0, 0, 60) - Lens->GetComponentLocation()).Rotation() - FRotator(-5, ChaseYaw, 0);
		Want.Normalize();
		bFire = (Want - Head).GetNormalized().Euler().Size() < 5.0;
	}
	Head = FMath::RInterpTo(Head, Want, Dt, 6.f);
	return Input;
}

void ADriveBoat::MoveCamera(float Dt)
{
	const double Pace = FMath::Abs(Boat->GetSpeed());
	const double Time = GetWorld()->GetTimeSeconds();
	const auto Noise = [Time](double Quick, double Row) { return static_cast<double>(FMath::PerlinNoise1D(static_cast<float>(FMath::Fmod(Time * Quick, 1000.0) + Row))); };
	const double Rough = FMath::Clamp(Pace / 2300.0, 0.0, 1.0) * .35 + Boat->Knock * 2.5 + Kick * .25;
	Kick = FMath::FInterpTo(Kick, 0.f, Dt, 14.f);
	const double Turn = FMath::FindDeltaAngleDegrees(ChaseYaw, GetActorRotation().Yaw);
	const double Follow = Dt > 0.f ? Turn * (1.0 - FMath::Exp(-4.5 * Dt)) : Turn;
	ChaseYaw = FRotator::NormalizeAxis(ChaseYaw + Follow);
	if (LookIdle < 2.5f && !bBot)
	{
		// Whoever aims keeps the aim while the boat turns
		Head.Yaw = FRotator::NormalizeAxis(Head.Yaw - Follow);
	}
	const FRotator Look(Head.Pitch - 5.0, ChaseYaw + Head.Yaw + (bBack ? 180.0 : 0.0), 0);
	const FVector Focus = GetActorLocation() + FVector(0, 0, DriveBoatLocal::FocusUp);
	FVector Place = Focus - Look.Vector() * (860.0 + Pace * .09);
	FHitResult Hit;
	FCollisionQueryParams Query(TEXT("BoatCamera"), false, this);
	Query.AddIgnoredActor(Boat);
	if (GetWorld()->SweepSingleByChannel(Hit, Focus, Place, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(20.f), Query))
	{
		Place = Hit.Location;
	}
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (Hub && Hub->Place)
	{
		double Level = -UE_BIG_NUMBER;
		Hub->Place->WaterUnder(Place, Level);
		Place.Z = FMath::Max(Place.Z, FMath::Max<double>(Level, Hub->Place->GroundZ(Place.X, Place.Y)) + 90.0);
	}
	Lens->SetWorldLocationAndRotation(Place, Look + FRotator(Noise(17, 3.3) * Rough + Kick * .15, Noise(13, 71.0) * Rough * .6, Noise(11, 37.0) * Rough));
	Lens->SetFieldOfView(FMath::FInterpTo(Lens->FieldOfView, 84.f + (Boat->IsBoosting() ? 9.f : 0.f), Dt, 4.f));
	Boat->Aim(static_cast<float>(Look.Yaw));
}

void ADriveBoat::StepGun(float Dt)
{
	ShotIn = FMath::Max(ShotIn - Dt, bFire ? -Dt : 0.f);
	if (!bFire || ShotIn > 0.f)
	{
		return;
	}
	ShotIn += DriveBoatLocal::BetweenShots;
	Kick = 1.f;
	Sounds.Play(this, EGroundSound::Shot, .7f, FMath::FRandRange(.82f, .9f));
	if (Boat->Shoot(Lens->GetComponentLocation(), Lens->GetComponentRotation().Vector(), PadInput::bInUse))
	{
		HitAt = GetWorld()->GetTimeSeconds();
		Sounds.Play(this, EGroundSound::HitMark, .6f);
	}
}

void ADriveBoat::StepSound(float Dt)
{
	if (!bSoundTried)
	{
		bSoundTried = true;
		// There is no recording of an outboard: the plane's engine, turned far up
		Engine = GameAudio::Start(this, TEXT("plane_loop"), .01f, 1.8f, true);
		Wind = GameAudio::Start(this, TEXT("wind_loop"), .01f, 1.f, true);
	}
	const float Part = FMath::Clamp(FMath::Abs(Boat->GetSpeed()) / 2350.f, 0.f, 1.f);
	if (Engine)
	{
		Engine->SetPitchMultiplier(1.5f + Part * 1.1f + (Boat->IsBoosting() ? .2f : 0.f));
		Engine->SetVolumeMultiplier(.09f + Part * .12f);
	}
	if (Wind)
	{
		Wind->SetPitchMultiplier(.8f + Part * .5f);
		Wind->SetVolumeMultiplier(.01f + Part * Part * .14f);
	}
}
