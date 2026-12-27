#include "Plane/GunshipPawn.h"

#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/PlayerState.h"
#include "Gunship.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "Plane/GunshipShells.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "Shared/PadInput.h"
#include "Shared/LowPoly.h"

namespace GunshipPlane
{
	constexpr double OrbitRadius = 130000.0;
	constexpr double OrbitSpeed = 5500.0;
	constexpr float OrbitHeight = 100000.f;
	/** Never closer than this to the ground below or ahead. */
	constexpr float LowestHeight = 55000.f;
	/** The view stays this far from the wing line, the sky and straight down, degrees. */
	constexpr float SideLimit = 78.f;
	constexpr float HighLimit = -9.f;
	constexpr float LowLimit = -82.f;
	/** Turn for one mouse count, as a part of the view angle. */
	constexpr float MouseStep = 0.0016f;
	/** Pictures a second with the stick all the way over. */
	constexpr float StickStep = 1.1f;
	constexpr double SightLength = 900000.0;
	constexpr int32 FullFlares = 6;
	constexpr float FlareRechargeTime = 30.f;
	constexpr float FlareTime = 5.f;
	constexpr float MenuFov = 36.f;

	struct FGunSpec
	{
		int32 Rounds;
		/** Seconds between rounds. */
		float Interval;
		float ReloadTime;
		/** Rounds a second put back while the gun rests, without blocking it. */
		float TopUp;
		/** cm a second */
		float Speed;
		/** cm around the aim. */
		float Spread;
		/** Rise of the path for each cm of distance. */
		float Arc;
		float HitRadius;
		float BlastRadius;
		float Damage;
		float WideFov;
		float TightFov;
		float Kick;
		float DrawSize;
		/** Glow in the corner of the picture, half the picture is 1. */
		float FlashSize;
		float FlashSide;
	};

	const FGunSpec Specs[3] =
	{
		{150, 0.04f, 4.f, 30.f, 100000.f, 260.f, 0.002f, 25.f, 300.f, 40.f, 14.f, 7.f, 0.035f, 0.0026f, 0.09f, 0.75f},
		{4, 0.4f, 3.f, 1.2f, 60000.f, 90.f, 0.006f, 35.f, 900.f, 160.f, 22.f, 11.f, 0.22f, 0.0045f, 0.16f, 0.9f},
		{1, 0.5f, 6.f, 0.f, 45000.f, 0.f, 0.012f, 50.f, 2800.f, 1000.f, 34.f, 17.f, 1.f, 0.0075f, 0.4f, 0.6f}
	};

	float Wobble(float Time, float Lane)
	{
		return FMath::PerlinNoise1D(Time + Lane * 37.3f);
	}
}

AGunshipPawn::AGunshipPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Body);
	Camera->bUsePawnControlRotation = false;
	// The view angle counts across on every screen
	Camera->bOverrideAspectRatioAxisConstraint = true;
	Camera->SetAspectRatioAxisConstraint(EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV);

	// Not attached: rounds live in the world, not on the plane
	Glow = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Glow"));
	Glow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Glow->SetCanEverAffectNavigation(false);
	Glow->CastShadow = false;
	Flash = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flash"));
	Flash->SetupAttachment(Camera);
	Flash->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flash->SetCanEverAffectNavigation(false);
	Flash->CastShadow = false;
	Flash->SetVisibility(false);
	Shells = CreateDefaultSubobject<UGunshipShells>(TEXT("Shells"));

	bReplicates = true;
	// Nobody else can see a plane at night, 1000 m up
	bOnlyRelevantToOwner = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(10.f);

	for (int32 Index = 0; Index < 3; ++Index)
	{
		Guns[Index].Rounds = GunshipPlane::Specs[Index].Rounds;
	}
}

void AGunshipPawn::BeginPlay()
{
	Super::BeginPlay();

	Shells->Setup(Glow);
	Flash->SetStaticMesh(LowPoly::GetMesh(TEXT("PlaneFlash"), [](FLowPoly& Model)
	{
		Model.AddBall(FVector::ZeroVector, FVector(50.0), FLinearColor(1.f, 0.8f, 0.5f, 0.f), 0.25, 7);
	}));
	Heat::Set(Flash, 1.f);

	bAutoFire = FParse::Param(FCommandLine::Get(), TEXT("AutoFire"));
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (Hub)
	{
		Hub->Planes.AddUnique(this);
		if (!IsForGuest())
		{
			Hub->Plane = this;
		}
		Hub->OnMissile.AddUObject(this, &AGunshipPawn::OnMissile);
	}

	int32 Asked = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("-Vision="), Asked))
	{
		SetVision(static_cast<EVision>(FMath::Clamp(Asked, 0, 3)));
		bVisionChosen = true;
	}
	else
	{
		SetVision(!Hub || Hub->bNight ? EVision::WhiteHot : EVision::Day);
	}

	MovePlane(0.f);
	Track = AimHit = OrbitCenter;
	PlaceCamera(0.f);
	if (!HasAuthority())
	{
		// These came before there was anything to apply them to
		OnRep_Orbit();
		OnRep_Control();
		Hull = SentHull;
	}
}

void AGunshipPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->Planes.Remove(this);
		if (Hub->Plane == this)
		{
			Hub->Plane = nullptr;
		}
	}
	Super::EndPlay(Reason);
}

void AGunshipPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// A hitch must not throw the plane or the aim
	const float Step = FMath::Min(DeltaSeconds, 0.1f);
	Clock += Step;
	if (IsForGuest())
	{
		TickForGuest(Step);
		return;
	}

	MovePlane(Step);
	RunGuns(Step);
	ReadStick(Step);
	Aim(Step);
	PlaceCamera(Step);
	Shoot(Step);
	Shells->Step(Step, Eye, FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f)));

	const double Now = GetWorld()->GetTimeSeconds();
	Missiles.RemoveAll([Now](double Arrival) { return Arrival < Now; });
	if (Flares < GunshipPlane::FullFlares)
	{
		FlareRecharge += Step;
		if (FlareRecharge >= GunshipPlane::FlareRechargeTime)
		{
			FlareRecharge = 0.f;
			++Flares;
		}
	}
}

// ---- Flight

double AGunshipPawn::GroundAt(const FVector& Where) const
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	return Hub && Hub->Place && Hub->Place->IsReady() ? Hub->Place->GroundZ(Where.X, Where.Y) : 0.0;
}

float AGunshipPawn::WantedAltitude() const
{
	double Height = GroundAt(OrbitCenter) + GunshipPlane::OrbitHeight;
	// Hills under the plane and on the next part of the circle
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const double Angle = OrbitAngle - Index * 0.2;
		const FVector Ahead = OrbitCenter + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * GunshipPlane::OrbitRadius;
		Height = FMath::Max(Height, GroundAt(Ahead) + GunshipPlane::LowestHeight);
	}
	return static_cast<float>(Height);
}

void AGunshipPawn::MovePlane(float DeltaSeconds)
{
	// The middle glides: never faster than a slow car, no sudden starts
	const FVector Way = FVector(WantedCenter.X - OrbitCenter.X, WantedCenter.Y - OrbitCenter.Y, 0.0);
	const double Response = 1.0 - FMath::Exp(-0.6 * DeltaSeconds);
	CenterVelocity = FMath::Lerp(CenterVelocity, (Way * 0.06).GetClampedToMaxSize(1500.0), Response);
	OrbitCenter += CenterVelocity * DeltaSeconds;

	// The bearing gets smaller: anticlockwise from above, with the middle off the left wing
	const double Catch = AngleOff * Response;
	AngleOff -= Catch;
	OrbitAngle = FMath::Fmod(OrbitAngle + Catch - GunshipPlane::OrbitSpeed / GunshipPlane::OrbitRadius * DeltaSeconds, UE_DOUBLE_TWO_PI);

	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const float Wanted = WantedAltitude();
	if (!bHeightKnown)
	{
		FlyHeight = Wanted;
		bHeightKnown = Hub && Hub->Place && Hub->Place->IsReady();
	}
	else
	{
		FlyHeight = FMath::Lerp(FlyHeight, Wanted, 1.f - FMath::Exp(-0.2f * DeltaSeconds));
	}

	PlaneYaw = static_cast<float>(FMath::UnwindDegrees(FMath::RadiansToDegrees(OrbitAngle) - 90.0));
	FVector Where = OrbitCenter + FVector(FMath::Cos(OrbitAngle), FMath::Sin(OrbitAngle), 0.0) * GunshipPlane::OrbitRadius;
	// Slow air: a few metres up and down
	Where.Z = FlyHeight + 350.f * GunshipPlane::Wobble(Clock * 0.17f, 1.f);
	const FRotator Turn(1.5f + 1.2f * GunshipPlane::Wobble(Clock * 0.23f, 2.f), PlaneYaw, -13.f + 2.5f * GunshipPlane::Wobble(Clock * 0.2f, 3.f));
	SetActorLocationAndRotation(Where, Turn);
	Eye = Where + Turn.RotateVector(FVector(300.0, -260.0, -120.0));
}

void AGunshipPawn::SetOrbitCenter(const FVector& Center)
{
	WantedCenter = Center;
	// Another place altogether: no point in flying there for minutes
	if (FVector::Dist2D(WantedCenter, OrbitCenter) > 400000.0)
	{
		OrbitCenter = FVector(Center.X, Center.Y, 0.0);
		CenterVelocity = FVector::ZeroVector;
		bHeightKnown = false;
	}
}

// ---- Camera

FVector AGunshipPawn::FindAim(const FVector& Direction, bool& bSolid) const
{
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(GunshipAim), false, this);
	bSolid = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Direction * GunshipPlane::SightLength, ECC_Visibility, Params);
	if (bSolid)
	{
		return Hit.ImpactPoint;
	}
	// No collision there (yet): meet the height of the ground, better with every step
	FVector Spot = Eye + Direction * GunshipPlane::SightLength;
	const double Down = FMath::Min(Direction.Z, -0.05);
	double Floor = GroundAt(OrbitCenter);
	for (int32 Try = 0; Try < 4; ++Try)
	{
		const double Distance = FMath::Clamp((Floor - Eye.Z) / Down, 10000.0, GunshipPlane::SightLength);
		Spot = Eye + Direction * Distance;
		Floor = GroundAt(Spot);
	}
	return Spot;
}

void AGunshipPawn::Aim(float DeltaSeconds)
{
	bool bMoved = false;
	if (!bInControl)
	{
		// Behind the menu: wander over the town
		FVector Spot = OrbitCenter + FVector(FMath::Cos(Clock * 0.06), FMath::Sin(Clock * 0.045), 0.0) * 14000.0;
		Spot.Z = GroundAt(Spot);
		Track = FMath::VInterpTo(Track, Spot, DeltaSeconds, 0.7f);
	}
	else if (bAutoFire && IsPlaying())
	{
		AutoAim(DeltaSeconds);
	}

	// The gyro: look at the held spot from where the plane is now
	const FRotator Held = (Track - Eye).Rotation();
	LookYaw = static_cast<float>(Held.Yaw);
	LookPitch = static_cast<float>(Held.Pitch);

	if (!Mouse.IsNearlyZero(0.00001))
	{
		const FVector2D Now = Mouse * (1.0 - FMath::Exp(-28.0 * DeltaSeconds));
		Mouse -= Now;
		// Looking down a turn moves the picture less
		LookYaw += static_cast<float>(Now.X / FMath::Max(FMath::Cos(FMath::DegreesToRadians(LookPitch)), 0.25f));
		LookPitch += static_cast<float>(Now.Y);
		bMoved = true;
	}
	else
	{
		Mouse = FVector2D::ZeroVector;
	}

	const float Left = PlaneYaw - 90.f;
	const float Side = static_cast<float>(FMath::FindDeltaAngleDegrees(Left, LookYaw));
	const float SideNow = FMath::Clamp(Side, -GunshipPlane::SideLimit, GunshipPlane::SideLimit);
	const float PitchNow = FMath::Clamp(LookPitch, GunshipPlane::LowLimit, GunshipPlane::HighLimit);
	bMoved |= SideNow != Side || PitchNow != LookPitch;
	LookYaw = FMath::UnwindDegrees(Left + SideNow);
	LookPitch = PitchNow;

	AimHit = FindAim(FRotator(LookPitch, LookYaw, 0.f).Vector(), bAimSolid);
	if (!bInControl)
	{
		return;
	}
	// Only the depth changes here, never the direction, so the picture cannot jump
	const bool bBehind = FVector::Dist(Eye, AimHit) > FVector::Dist(Eye, Track) + 300.0;
	LostTrack = bBehind ? LostTrack + DeltaSeconds : 0.f;
	// Not moved but the spot hangs in the air: the house it was on is gone. Something in front is ignored, it passes
	if (bMoved || LostTrack > 0.5f)
	{
		Track = AimHit;
		LostTrack = 0.f;
	}
}

void AGunshipPawn::PlaceCamera(float DeltaSeconds)
{
	const GunshipPlane::FGunSpec& Spec = GunshipPlane::Specs[Gun];
	const float WantedFov = bInControl ? (bTight ? Spec.TightFov : Spec.WideFov) : GunshipPlane::MenuFov;
	Fov = FMath::FInterpTo(Fov, WantedFov, DeltaSeconds, bInControl ? 11.f : 1.5f);
	Zoom = FMath::FInterpTo(Zoom, bInControl && bTight ? 1.f : 0.f, DeltaSeconds, 11.f);

	Kick *= FMath::Exp(-5.f * DeltaSeconds);
	Rattle *= FMath::Exp(-1.1f * DeltaSeconds);
	// All in parts of the view angle, so it looks the same at any zoom
	const float Shake = Kick * 0.05f + Rattle * 0.09f;
	const float Fast = Clock * 17.f;
	float X = Shake * GunshipPlane::Wobble(Fast, 4.f);
	float Y = Shake * GunshipPlane::Wobble(Fast, 5.f) + Kick * 0.02f;
	float Roll = Shake * 30.f * GunshipPlane::Wobble(Fast * 0.7f, 6.f);
	// Engines and air
	X += 0.0005f * GunshipPlane::Wobble(Clock * 23.f, 7.f) + 0.0022f * GunshipPlane::Wobble(Clock * 0.9f, 8.f);
	Y += 0.0006f * GunshipPlane::Wobble(Clock * 26.f, 9.f) + 0.0022f * GunshipPlane::Wobble(Clock * 0.8f, 10.f);
	Roll += 0.7f * GunshipPlane::Wobble(Clock * 0.35f, 11.f);

	const float Flat = FMath::Max(FMath::Cos(FMath::DegreesToRadians(LookPitch)), 0.25f);
	Camera->SetWorldLocationAndRotation(Eye, FRotator(LookPitch + Y * Fov, LookYaw + X * Fov / Flat, Roll));
	Camera->SetFieldOfView(Fov);

	FlashLeft -= DeltaSeconds;
	if (Flash->IsVisible() && FlashLeft <= 0.f)
	{
		Flash->SetVisibility(false);
	}
}

// ---- Guns

bool AGunshipPawn::IsPlaying() const
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	return Hub && Hub->Phase == EMissionPhase::Playing;
}

void AGunshipPawn::RunGuns(float DeltaSeconds)
{
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const GunshipPlane::FGunSpec& Spec = GunshipPlane::Specs[Index];
		FGunState& State = Guns[Index];
		// May fall one frame behind zero, so that a fast gun keeps its rate at any frame rate
		State.Wait = FMath::Max(State.Wait - DeltaSeconds, -DeltaSeconds);
		State.Idle += DeltaSeconds;
		if (State.Reload > 0.f)
		{
			State.Reload -= DeltaSeconds;
			if (State.Reload <= 0.f)
			{
				State.Reload = 0.f;
				State.Rounds = Spec.Rounds;
			}
		}
		else if (State.Rounds < Spec.Rounds && State.Idle > 1.5f)
		{
			State.TopUp += Spec.TopUp * DeltaSeconds;
			const int32 Whole = FMath::FloorToInt32(State.TopUp);
			State.TopUp -= Whole;
			State.Rounds = FMath::Min(State.Rounds + Whole, Spec.Rounds);
		}
	}
}

void AGunshipPawn::Shoot(float DeltaSeconds)
{
	// The release is not heard while the game is paused
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (bTrigger && (!Player || !(Player->IsInputKeyDown(EKeys::LeftMouseButton) || Player->IsInputKeyDown(EKeys::Gamepad_RightTrigger))))
	{
		bTrigger = false;
	}
	const bool bAuto = bAutoShoot && bAutoFire && IsPlaying();
	// Locked during the briefing: the crosshair starts right on the squad
	const bool bFire = bInControl && IsPlaying() && (bTrigger || bPressed || bAuto);
	const bool bNew = bPressed;
	bPressed = false;
	if (!bFire)
	{
		return;
	}

	FGunState& State = Guns[Gun];
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (State.Reload > 0.f)
	{
		if (bNew && Hub)
		{
			Hub->OnUiSound.Broadcast(TEXT("dry"));
		}
		return;
	}
	const GunshipPlane::FGunSpec& Spec = GunshipPlane::Specs[Gun];
	for (int32 Count = 0; Count < 4 && State.Wait <= 0.f && State.Rounds > 0; ++Count)
	{
		State.Wait += Spec.Interval;
		State.Idle = 0.f;
		State.TopUp = 0.f;
		--State.Rounds;
		FireRound();
	}
	if (State.Rounds <= 0)
	{
		State.Reload = Spec.ReloadTime;
	}
	if (!ToSend.IsEmpty())
	{
		ServerFire(ToSend);
		ToSend.Reset();
	}
}

void AGunshipPawn::FireRound()
{
	const GunshipPlane::FGunSpec& Spec = GunshipPlane::Specs[Gun];
	const FRotationMatrix View(FRotator(LookPitch, LookYaw, 0.f));
	const FVector Ahead = View.GetUnitAxis(EAxis::X), Right = View.GetUnitAxis(EAxis::Y), Up = View.GetUnitAxis(EAxis::Z);

	FGunRound Round;
	// Beside and below the camera: tracers come in from the corner of the picture
	Round.From = Eye + Ahead * 300.0 + Right * (Spec.FlashSide * 320.0) - Up * 170.0;
	const double Angle = FMath::FRand() * UE_DOUBLE_TWO_PI;
	const double Off = FMath::Sqrt(FMath::FRand()) * Spec.Spread;
	Round.To = AimHit + Right * (FMath::Cos(Angle) * Off) + Up * (FMath::Sin(Angle) * Off);
	Round.Weapon = static_cast<EGunWeapon>(Gun);
	Round.bBurstAtTo = !bAimSolid;
	Round.Shooter = GetPlayerNumber();
	Shells->Fire(MakeShell(Round));
	if (!HasAuthority())
	{
		FSentRound& Sent = ToSend.AddDefaulted_GetRef();
		Sent.From = Round.From;
		Sent.To = Round.To;
		Sent.Gun = static_cast<uint8>(Gun);
		Sent.bBurstAtTo = Round.bBurstAtTo;
	}

	Kick = FMath::Max(Kick, Spec.Kick);

	// A glow in the lower edge of the picture
	const float Half = 800.f * FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f));
	Flash->SetRelativeLocation(FVector(800.0, Half * Spec.FlashSide, -Half * 0.6f));
	Flash->SetRelativeRotation(FRotator(FMath::FRandRange(0.f, 360.f), 0.f, FMath::FRandRange(0.f, 360.f)));
	Flash->SetRelativeScale3D(FVector(Half * Spec.FlashSize * FMath::FRandRange(0.8f, 1.2f) / 50.f));
	Flash->SetVisibility(true);
	FlashLeft = Gun == 2 ? 0.09f : 0.03f;

	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnShot.Broadcast(Round.Weapon, Round.From);
		Hub->OnRound.Broadcast(Round);
	}
}

void AGunshipPawn::ChooseGun(int32 Index)
{
	Index = (Index + 3) % 3;
	if (Index == Gun)
	{
		return;
	}
	Gun = Index;
	// Hold again: the howitzer must not go off because the button was still down
	bTrigger = false;
	bPressed = false;
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnUiSound.Broadcast(TEXT("switch"));
	}
}

// ---- Missiles and flares

void AGunshipPawn::OnMissile(const FVector& From)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (Hub && Hub->MissilePrey.IsValid() && Hub->MissilePrey.Get() != this)
	{
		return;
	}
	// How fast it flies is Units' business: a guess on the long side, ended early by a hit or by flares
	Missiles.Add(GetWorld()->GetTimeSeconds() + FVector::Dist(From, GetActorLocation()) / 22000.0 + 2.0);
	AutoFlare = 1.5f;
}

void AGunshipPawn::TakeMissileHit()
{
	if (!Missiles.IsEmpty())
	{
		Missiles.RemoveAt(0);
	}
	const UGunshipSettings* Settings = UGunshipSettings::Get(this);
	const int32 Difficulty = Settings ? Settings->Difficulty : 1;
	Hull -= Difficulty <= 0 ? 0.25f : Difficulty == 1 ? 0.34f : 0.5f;
	if (Hull < 0.01f)
	{
		Hull = 0.f;
	}
	SentHull = Hull;
	Rattle = 1.f;
	Kick = FMath::Max(Kick, 1.5f);
	UE_LOG(LogGunship, Log, TEXT("Plane hit by a missile, hull %.2f"), Hull);
}

bool AGunshipPawn::AreFlaresOut() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < FlaresUntil;
}

void AGunshipPawn::Flare()
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	const double Now = GetWorld()->GetTimeSeconds();
	// Not twice by accident
	if (Now < FlaresUntil - GunshipPlane::FlareTime + 1.0)
	{
		return;
	}
	if (Flares <= 0)
	{
		if (Hub)
		{
			Hub->OnUiSound.Broadcast(TEXT("dry"));
		}
		return;
	}
	--Flares;
	FlaresUntil = Now + GunshipPlane::FlareTime;
	Missiles.Reset();
	if (!HasAuthority())
	{
		ServerFlare();
	}

	// Two fans thrown into the view, so the gunner sees them fall
	const FRotationMatrix View(FRotator(LookPitch, LookYaw, 0.f));
	const FVector Ahead = View.GetUnitAxis(EAxis::X), Right = View.GetUnitAxis(EAxis::Y), Up = View.GetUnitAxis(EAxis::Z);
	const double Half = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f));
	for (int32 Index = 0; Index < 22; ++Index)
	{
		const double Side = (Index % 2 ? 1.0 : -1.0) * FMath::FRandRange(0.1, 1.2);
		const FVector Out = (Ahead + Right * (Side * Half) + Up * (FMath::FRandRange(0.0, 0.9) * Half)).GetSafeNormal();
		Shells->DropFlare(Eye + Ahead * 800.0 + Out * FMath::FRandRange(0.0, 4000.0), Out * FMath::FRandRange(9000.0, 19000.0), FMath::FRandRange(3.f, 5.5f));
	}
	if (Hub)
	{
		Hub->OnFlares.Broadcast();
	}
}

// ---- State for the others

void AGunshipPawn::SetInControl(bool bOn)
{
	if (bInControl == bOn)
	{
		return;
	}
	bInControl = bOn;
	if (HasAuthority())
	{
		bSentControl = bOn;
	}
	bTrigger = false;
	bPressed = false;
	bAutoShoot = false;
	Mouse = FVector2D::ZeroVector;
	if (bOn)
	{
		// Begin above the squad and look at them
		OrbitCenter = FVector(WantedCenter.X, WantedCenter.Y, 0.0);
		CenterVelocity = FVector::ZeroVector;
		MovePlane(0.f);
		Track = AimHit = FVector(WantedCenter.X, WantedCenter.Y, GroundAt(WantedCenter));
		LostTrack = 0.f;
		SendOrbit();
		// The mission may have decided on day or night after the plane was made
		const UGunshipHub* Hub = UGunshipHub::Get(this);
		if (!bVisionChosen && Hub)
		{
			SetVision(Hub->bNight ? EVision::WhiteHot : EVision::Day);
		}
	}
}

void AGunshipPawn::SetVision(EVision New)
{
	Vision = New;
	if (New == EVision::WhiteHot || New == EVision::BlackHot)
	{
		LastHot = New;
	}
	// What a guest looks through must not change the host's picture
	if (UGunshipHub* Hub = IsForGuest() ? nullptr : UGunshipHub::Get(this))
	{
		Hub->OnVision.Broadcast(New);
	}
}

FSensorView AGunshipPawn::GetView() const
{
	FSensorView View;
	View.Vision = Vision;
	View.Weapon = static_cast<EGunWeapon>(Gun);
	View.Rounds = Guns[Gun].Rounds;
	View.RoundsFull = GunshipPlane::Specs[Gun].Rounds;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		View.Ready[Index] = FMath::Clamp(1.f - Guns[Index].Reload / GunshipPlane::Specs[Index].ReloadTime, 0.f, 1.f);
	}
	View.Fov = Fov;
	View.Zoom = Zoom;
	View.PlaneHeading = FRotator::ClampAxis(PlaneYaw);
	View.LookAzimuth = FRotator::ClampAxis(LookYaw);
	View.LookElevation = LookPitch;
	View.Altitude = static_cast<float>(GetActorLocation().Z - GroundAt(OrbitCenter));
	View.SlantRange = static_cast<float>(FVector::Dist(Eye, AimHit));
	View.Aim = AimHit;
	View.Hull = Hull;
	View.Flares = Flares;
	View.bMissileComing = !Missiles.IsEmpty();
	return View;
}

// ---- Online

void AGunshipPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGunshipPawn, SentOrbit);
	DOREPLIFETIME(AGunshipPawn, bSentControl);
	DOREPLIFETIME(AGunshipPawn, SentHull);
}

bool AGunshipPawn::IsForGuest() const
{
	const APlayerController* Player = HasAuthority() ? Cast<APlayerController>(GetOwner()) : nullptr;
	return Player && !Player->IsLocalController();
}

int32 AGunshipPawn::GetPlayerNumber() const
{
	const APlayerState* State = GetPlayerState();
	return State ? State->GetPlayerId() : INDEX_NONE;
}

void AGunshipPawn::TakeSeat(int32 Seat)
{
	// 180, 90, 270 degrees from the first
	constexpr double Turns[4] = {0.0, 0.5, 0.25, 0.75};
	OrbitAngle = 0.8 + Turns[FMath::Clamp(Seat, 0, 3)] * UE_DOUBLE_TWO_PI;
}

FGunshipShell AGunshipPawn::MakeShell(const FGunRound& Round)
{
	const GunshipPlane::FGunSpec& Spec = GunshipPlane::Specs[FMath::Clamp(static_cast<int32>(Round.Weapon), 0, 2)];
	FGunshipShell Shell;
	Shell.From = Round.From;
	Shell.To = Round.To;
	const double Distance = FVector::Dist(Shell.From, Shell.To);
	Shell.Flight = static_cast<float>(Distance / Spec.Speed);
	Shell.Arc = static_cast<float>(Distance * Spec.Arc);
	Shell.bBurstAtTo = Round.bBurstAtTo;
	Shell.HitRadius = Spec.HitRadius;
	Shell.BlastRadius = Spec.BlastRadius;
	Shell.Damage = Spec.Damage;
	Shell.Weapon = Round.Weapon;
	Shell.DrawSize = Spec.DrawSize;
	return Shell;
}

void AGunshipPawn::ShowRound(const FGunRound& Round)
{
	Shells->Fire(MakeShell(Round));
}

void AGunshipPawn::TickForGuest(float DeltaSeconds)
{
	MovePlane(DeltaSeconds);
	OrbitIn -= DeltaSeconds;
	if (OrbitIn <= 0.f)
	{
		SendOrbit();
	}
	const double Now = GetWorld()->GetTimeSeconds();
	Missiles.RemoveAll([Now](double Arrival) { return Arrival < Now; });

	// Their rounds are drawn for the eye of the host
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const APlaneBase* Mine = Hub ? Hub->Plane.Get() : nullptr;
	const float MyFov = Mine ? Mine->GetView().Fov : 60.f;
	Shells->Step(DeltaSeconds, Mine ? Mine->GetActorLocation() : Eye, FMath::Tan(FMath::DegreesToRadians(MyFov * 0.5f)));
}

void AGunshipPawn::SendOrbit()
{
	if (!HasAuthority())
	{
		return;
	}
	OrbitIn = 1.f;
	SentOrbit.Center = OrbitCenter;
	SentOrbit.Wanted = WantedCenter;
	SentOrbit.Angle = static_cast<float>(OrbitAngle);
	SentOrbit.Count = SentOrbit.Count >= 250 ? 1 : SentOrbit.Count + 1;
}

void AGunshipPawn::OnRep_Orbit()
{
	if (!HasActorBegunPlay() && !IsActorBeginningPlay())
	{
		return;
	}
	if (SentOrbit.Count == 0)
	{
		return;
	}
	WantedCenter = SentOrbit.Wanted;
	const double Off = FMath::FindDeltaAngleRadians(OrbitAngle, static_cast<double>(SentOrbit.Angle));
	// At first, and when far off: at once. Else without a jump in the picture
	if (!bOrbitKnown || FMath::Abs(Off) > 0.3 || FVector::Dist2D(OrbitCenter, SentOrbit.Center) > 20000.0)
	{
		bOrbitKnown = true;
		OrbitCenter = FVector(SentOrbit.Center.X, SentOrbit.Center.Y, 0.0);
		OrbitAngle = SentOrbit.Angle;
		AngleOff = 0.0;
	}
	else
	{
		AngleOff = Off;
	}
}

void AGunshipPawn::OnRep_Control()
{
	if (HasActorBegunPlay() || IsActorBeginningPlay())
	{
		SetInControl(bSentControl);
	}
}

void AGunshipPawn::OnRep_Hull()
{
	if (SentHull < Hull - 0.001f)
	{
		if (!Missiles.IsEmpty())
		{
			Missiles.RemoveAt(0);
		}
		Rattle = 1.f;
		Kick = FMath::Max(Kick, 1.5f);
	}
	Hull = SentHull;
}

void AGunshipPawn::ServerFire_Implementation(const TArray<FSentRound>& Rounds)
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub || !bInControl || !IsPlaying())
	{
		return;
	}
	// Their own rounds left a round trip ago when the answer gets there: start as far along, so the flash is on time over there
	const APlayerState* State = GetPlayerState();
	const float Head = State ? FMath::Clamp(State->GetPingInMilliseconds() * 0.001f, 0.f, 0.35f) : 0.f;
	for (int32 Index = 0; Index < FMath::Min(Rounds.Num(), 8); ++Index)
	{
		const FSentRound& Sent = Rounds[Index];
		if (Sent.Gun > 2 || Sent.From.ContainsNaN() || Sent.To.ContainsNaN())
		{
			continue;
		}
		FGunRound Round;
		Round.From = Sent.From;
		Round.To = Sent.To;
		Round.Weapon = static_cast<EGunWeapon>(Sent.Gun);
		Round.bBurstAtTo = Sent.bBurstAtTo;
		Round.Shooter = GetPlayerNumber();
		Shells->Fire(MakeShell(Round), Head);
		Hub->OnRound.Broadcast(Round);
	}
}

void AGunshipPawn::ServerFlare_Implementation()
{
	FlaresUntil = GetWorld()->GetTimeSeconds() + GunshipPlane::FlareTime;
	Missiles.Reset();
}

// ---- Keys. Bound straight to keys: no assets or ini needed, and it works with UInputComponent and UEnhancedInputComponent alike

void AGunshipPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	Input->BindAxisKey(EKeys::MouseX, this, &AGunshipPawn::OnMouseX);
	Input->BindAxisKey(EKeys::MouseY, this, &AGunshipPawn::OnMouseY);
	Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AGunshipPawn::OnFire);
	Input->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AGunshipPawn::OnFireEnd);
	Input->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AGunshipPawn::OnZoom);
	Input->BindKey(EKeys::One, IE_Pressed, this, &AGunshipPawn::OnGun1);
	Input->BindKey(EKeys::Two, IE_Pressed, this, &AGunshipPawn::OnGun2);
	Input->BindKey(EKeys::Three, IE_Pressed, this, &AGunshipPawn::OnGun3);
	Input->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AGunshipPawn::OnNextGun);
	Input->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AGunshipPawn::OnLastGun);
	Input->BindKey(EKeys::V, IE_Pressed, this, &AGunshipPawn::OnVisionKey);
	Input->BindKey(EKeys::N, IE_Pressed, this, &AGunshipPawn::OnNightKey);
	Input->BindKey(EKeys::T, IE_Pressed, this, &AGunshipPawn::OnThermalKey);
	Input->BindKey(EKeys::F, IE_Pressed, this, &AGunshipPawn::OnFlareKey);
	Input->BindKey(EKeys::Gamepad_RightTrigger, IE_Pressed, this, &AGunshipPawn::OnFire);
	Input->BindKey(EKeys::Gamepad_RightTrigger, IE_Released, this, &AGunshipPawn::OnFireEnd);
	Input->BindKey(EKeys::Gamepad_LeftTrigger, IE_Pressed, this, &AGunshipPawn::OnZoom);
	Input->BindKey(EKeys::Gamepad_RightShoulder, IE_Pressed, this, &AGunshipPawn::OnNextGun);
	Input->BindKey(EKeys::Gamepad_LeftShoulder, IE_Pressed, this, &AGunshipPawn::OnLastGun);
	Input->BindKey(EKeys::Gamepad_FaceButton_Top, IE_Pressed, this, &AGunshipPawn::OnVisionKey);
	Input->BindKey(EKeys::Gamepad_FaceButton_Bottom, IE_Pressed, this, &AGunshipPawn::OnNightKey);
	Input->BindKey(EKeys::Gamepad_FaceButton_Left, IE_Pressed, this, &AGunshipPawn::OnThermalKey);
	Input->BindKey(EKeys::Gamepad_FaceButton_Right, IE_Pressed, this, &AGunshipPawn::OnFlareKey);
}

bool AGunshipPawn::CanUseKeys() const
{
	const UWorld* World = GetWorld();
	return bInControl && World && !World->IsPaused();
}

void AGunshipPawn::OnMouseX(float Value)
{
	// The raw count: Unreal's own value is already scaled by the view angle and smoothed
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (CanUseKeys() && !bAutoFire && Player && Player->PlayerInput)
	{
		const UGunshipSettings* Settings = UGunshipSettings::Get(this);
		Mouse.X += Player->PlayerInput->GetRawKeyValue(EKeys::MouseX) * GunshipPlane::MouseStep * Fov * (Settings ? Settings->MouseSpeed : 1.f);
	}
}

void AGunshipPawn::OnMouseY(float Value)
{
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (CanUseKeys() && !bAutoFire && Player && Player->PlayerInput)
	{
		const UGunshipSettings* Settings = UGunshipSettings::Get(this);
		Mouse.Y += Player->PlayerInput->GetRawKeyValue(EKeys::MouseY) * GunshipPlane::MouseStep * Fov * (Settings ? Settings->MouseSpeed : 1.f);
	}
}

void AGunshipPawn::ReadStick(float DeltaSeconds)
{
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (CanUseKeys() && !bAutoFire && Player && Player->IsLocalController())
	{
		const UGunshipSettings* Settings = UGunshipSettings::Get(this);
		Mouse += PadInput::Stick(*Player, true, 2.0) * (GunshipPlane::StickStep * Fov * DeltaSeconds * (Settings ? Settings->StickSpeed : 1.f));
	}
}

void AGunshipPawn::OnFire()
{
	if (CanUseKeys())
	{
		bTrigger = true;
		bPressed = true;
	}
}

void AGunshipPawn::OnFireEnd()
{
	bTrigger = false;
}

void AGunshipPawn::OnZoom()
{
	if (CanUseKeys())
	{
		bTight = !bTight;
	}
}

void AGunshipPawn::OnGun1()
{
	if (CanUseKeys())
	{
		ChooseGun(0);
	}
}

void AGunshipPawn::OnGun2()
{
	if (CanUseKeys())
	{
		ChooseGun(1);
	}
}

void AGunshipPawn::OnGun3()
{
	if (CanUseKeys())
	{
		ChooseGun(2);
	}
}

void AGunshipPawn::OnNextGun()
{
	if (CanUseKeys())
	{
		ChooseGun(Gun + 1);
	}
}

void AGunshipPawn::OnLastGun()
{
	if (CanUseKeys())
	{
		ChooseGun(Gun - 1);
	}
}

void AGunshipPawn::OnVisionKey()
{
	if (CanUseKeys())
	{
		bVisionChosen = true;
		SetVision(static_cast<EVision>((static_cast<int32>(Vision) + 1) % 4));
	}
}

void AGunshipPawn::OnNightKey()
{
	if (CanUseKeys())
	{
		bVisionChosen = true;
		SetVision(EVision::Night);
	}
}

void AGunshipPawn::OnThermalKey()
{
	if (CanUseKeys())
	{
		bVisionChosen = true;
		// Back to the last thermal picture first, then the other one
		const bool bHot = Vision == EVision::WhiteHot || Vision == EVision::BlackHot;
		SetVision(!bHot ? LastHot : Vision == EVision::WhiteHot ? EVision::BlackHot : EVision::WhiteHot);
	}
}

void AGunshipPawn::OnFlareKey()
{
	if (CanUseKeys())
	{
		Flare();
	}
}

// ---- -AutoFire: a simple gunner for tests

double AGunshipPawn::NearestFriend(const FVector& Where) const
{
	double Nearest = UE_DOUBLE_BIG_NUMBER;
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (Hub && Hub->Force)
	{
		TArray<AUnitBase*> Units;
		Hub->Force->GetUnits(ETeam::Friendly, Units);
		TArray<AUnitBase*> Others;
		Hub->Force->GetUnits(ETeam::Civilian, Others);
		Units.Append(Others);
		for (const AUnitBase* Unit : Units)
		{
			if (Unit)
			{
				Nearest = FMath::Min(Nearest, FVector::Dist(Unit->GetActorLocation(), Where));
			}
		}
	}
	return Nearest;
}

void AGunshipPawn::PickAutoTarget()
{
	AutoTarget.Reset();
	AutoTime = 0.f;
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub || !Hub->Force)
	{
		return;
	}
	TArray<AUnitBase*> Units;
	Hub->Force->GetUnits(ETeam::Hostile, Units);
	const auto IsSafe = [](int32 Index, double Friend)
	{
		return Friend > GunshipPlane::Specs[Index].BlastRadius * 1.3 + GunshipPlane::Specs[Index].Spread + 500.0;
	};

	AUnitBase* Best = nullptr;
	double BestScore = UE_DOUBLE_BIG_NUMBER, BestFriend = 0.0;
	for (AUnitBase* Unit : Units)
	{
		if (!Unit || !Unit->IsAlive())
		{
			continue;
		}
		const double Friend = NearestFriend(Unit->GetActorLocation());
		// Near the crosshair first, with some chance so it does not get stuck
		const double Score = FVector::Dist(Unit->GetActorLocation(), Track) + FMath::FRandRange(0.0, 6000.0);
		if (IsSafe(0, Friend) && Score < BestScore)
		{
			Best = Unit;
			BestScore = Score;
			BestFriend = Friend;
		}
	}
	if (!Best)
	{
		return;
	}
	AutoTarget = Best;
	AutoLast = Best->GetActorLocation();
	AutoVelocity = FVector::ZeroVector;

	// Each gun in turn, if it is loaded and safe
	++AutoTurn;
	int32 Wanted = AutoTurn % 3;
	const bool bVehicle = Best->Kind == EUnitKind::Technical || Best->Kind == EUnitKind::Truck || Best->Kind == EUnitKind::Armor;
	if (bVehicle && Wanted == 0)
	{
		Wanted = 2;
	}
	for (int32 Try = 0; Try < 3 && (Guns[Wanted].Reload > 0.f || !IsSafe(Wanted, BestFriend)); ++Try)
	{
		Wanted = (Wanted + 2) % 3;
	}
	ChooseGun(IsSafe(Wanted, BestFriend) ? Wanted : 0);
	bTight = AutoTurn % 4 == 3;
}

void AGunshipPawn::AutoAim(float DeltaSeconds)
{
	bAutoShoot = false;
	if (!Missiles.IsEmpty())
	{
		AutoFlare -= DeltaSeconds;
		if (AutoFlare <= 0.f)
		{
			Flare();
			AutoFlare = 1.5f;
		}
	}

	static const bool bTankTest = FParse::Param(FCommandLine::Get(), TEXT("TankTest"));
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (bTankTest && Hub && Hub->Place)
	{
		// Two shells at the nearest fuel tank, then only watch
		FVector Tank;
		if (AutoLast.IsZero() && Hub->Place->FindFuelTank(OrbitCenter, Tank))
		{
			AutoLast = Tank + FVector(0.0, 0.0, 900.0);
			ChooseGun(1);
		}
		AutoTime += DeltaSeconds;
		Track = AutoLast;
		bAutoShoot = AutoTime > 3.f && Guns[1].Rounds > 2 && Guns[1].Reload <= 0.f && AutoTime < 4.f;
		return;
	}

	// A mission that wants something looked at comes before the shooting
	const FString Task = Hub ? Hub->Objective.ToString() : FString();
	if ((Task.StartsWith(TEXT("Air ")) && !Task.Contains(TEXT("Secured"))) || Task.StartsWith(TEXT("Recon ")))
	{
		Track = FMath::VInterpTo(Track, Hub->ObjectivePlace, DeltaSeconds, 5.f);
		if (Task.Contains(TEXT("Thermal")) && Vision != EVision::WhiteHot)
		{
			SetVision(EVision::WhiteHot);
		}
		else if (Task.Contains(TEXT("Confirm")) && Vision != EVision::Day)
		{
			SetVision(EVision::Day);
		}
		return;
	}

	AutoTime += DeltaSeconds;
	AUnitBase* Target = AutoTarget.Get();
	if ((!Target && AutoTime > 0.3f) || (Target && (!Target->IsAlive() || AutoTime > 5.f)))
	{
		PickAutoTarget();
		Target = AutoTarget.Get();
	}
	if (!Target)
	{
		return;
	}

	const GunshipPlane::FGunSpec& Spec = GunshipPlane::Specs[Gun];
	const FVector Now = Target->GetActorLocation();
	if (DeltaSeconds > 0.f)
	{
		AutoVelocity = FMath::VInterpTo(AutoVelocity, ((Now - AutoLast) / DeltaSeconds).GetClampedToMaxSize(3000.0), DeltaSeconds, 4.f);
	}
	AutoLast = Now;
	const FVector Lead = Now + AutoVelocity * (FVector::Dist(Eye, Now) / Spec.Speed);
	Track = FMath::VInterpTo(Track, Lead, DeltaSeconds, 5.f);

	// AimHit is from the last frame, close enough
	bAutoShoot = AutoTime > 0.6f && FVector::Dist(Track, Lead) < 250.0 && FVector::Dist(AimHit, Track) < 600.0
		&& NearestFriend(AimHit) > Spec.BlastRadius * 1.3 + Spec.Spread + 300.0;
}
