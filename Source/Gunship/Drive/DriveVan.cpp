#include "Drive/DriveVan.h"
#include "Shared/PadInput.h"

#include "Audio/GameAudio.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Drive/SVanHud.h"
#include "Drive/VanNavigator.h"
#include "Drive/VanUnit.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"

namespace DriveLocal
{
	/** The driver's eyes, from the middle of the van on the ground. */
	static const FVector Eye(58, -44, 168);
	static const FVector Hub(103, -44, 136);

	static UStaticMesh* CabMesh()
	{
		return LowPoly::GetMesh(TEXT("VanCab"), [](FLowPoly& M)
		{
			const FLinearColor Paint(.46f, .43f, .34f), Dark(.045f, .045f, .05f), Board(.10f, .095f, .085f), Trim(.17f, .16f, .14f), Cloth(.20f, .12f, .07f);
			M.AddBox({206, 0, 118}, {110, 176, 14}, Paint);
			M.AddBox({134, 0, 116}, {52, 182, 40}, Board, FRotator(-6, 0, 0));
			M.AddBox({112, -44, 139}, {30, 52, 10}, Dark, FRotator(-18, 0, 0));
			M.AddBox({108, 12, 122}, {10, 44, 22}, Dark);
			for (const double Side : {-1.0, 1.0})
			{
				M.AddBar({152, Side * 88, 134}, {92, Side * 82, 216}, 5, 5, Trim, 5);
				M.AddBox({50, Side * 92, 112}, {150, 6, 50}, Board);
				M.AddBox({50, Side * 91, 138}, {150, 9, 5}, Trim);
				M.AddBox({-18, Side * 89, 170}, {14, 8, 96}, Trim);
				M.AddBox({140, Side * 118, 158}, {5, 22, 34}, Dark);
				M.AddBar({138, Side * 92, 146}, {140, Side * 112, 152}, 2, 2, Dark, 4);
				M.AddBox({-8, Side * 44, 110}, {20, 50, 92}, Cloth, FRotator(-8, 0, 0));
			}
			M.AddBox({30, 0, 221}, {140, 180, 8}, Trim);
			M.AddBox({96, 0, 214}, {12, 170, 8}, Trim);
			// The recording, on the other seat
			M.AddBox({62, 44, 100}, {36, 44, 22}, {.10f, .14f, .08f});
			M.AddBox({62, 44, 112}, {28, 34, 3}, {.55f, .16f, .05f});
		});
	}

	static UStaticMesh* RimMesh()
	{
		return LowPoly::GetMesh(TEXT("VanRim"), [](FLowPoly& M)
		{
			const FLinearColor Black(.03f, .03f, .032f);
			const auto At = [](double Degrees, double Radius) { return FVector(0, FMath::Sin(FMath::DegreesToRadians(Degrees)) * Radius, FMath::Cos(FMath::DegreesToRadians(Degrees)) * Radius); };
			for (int32 Side = 0; Side < 16; ++Side)
			{
				M.AddBar(At(Side * 22.5, 19), At(Side * 22.5 + 22.5, 19), 1.5, 1.5, Black, 5);
			}
			for (const double Spoke : {90.0, 180.0, 270.0})
			{
				M.AddBar(FVector::ZeroVector, At(Spoke, 19), 1.6, 1.2, Black, 5);
			}
			M.AddBall(FVector::ZeroVector, {3, 5, 5}, Black);
		});
	}

	/** They slip along the rim in a sharp turn. */
	static UStaticMesh* ArmsMesh()
	{
		return LowPoly::GetMesh(TEXT("VanArms"), [](FLowPoly& M)
		{
			const FLinearColor Noodle(.12f, .36f, .78f), Sleeve(.03f, .17f, .15f);
			const auto At = [](double Degrees, double Radius) { return FVector(0, FMath::Sin(FMath::DegreesToRadians(Degrees)) * Radius, FMath::Cos(FMath::DegreesToRadians(Degrees)) * Radius); };
			for (const double Side : {-1.0, 1.0})
			{
				const FVector Hand = At(Side * 62, 19);
				M.AddEgg(Hand + FVector(-2, 0, 0), {4, 4, 5}, Noodle);
				const FVector Arm[3] = {Hand + FVector(-3, 0, 0), Hand + FVector(-20, Side * 6, -13), Hand + FVector(-42, Side * 5, -20)};
				const double Thick[3] = {2.6, 2.6, 2.8};
				M.AddNoodle(Arm, Thick, Noodle, 8);
				M.AddEgg(Arm[2], {9, 5, 5}, Sleeve);
			}
		});
	}
}

ADriveVan::ADriveVan()
{
	PrimaryActorTick.bCanEverTick = true;
	// The gun camera's display and its sensor picture stay away
	Tags.Add(TEXT("AirPilot"));
	Tags.Add(TEXT("InVan"));
	// Only a seat: guests know the van
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Seat")));
	Lens = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
	Cab = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cab"));
	Rim = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rim"));
	Arms = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Arms"));
	Lens->SetupAttachment(RootComponent);
	Lens->SetFieldOfView(88.f);
	for (UStaticMeshComponent* Part : {Cab.Get(), Rim.Get(), Arms.Get()})
	{
		Part->SetupAttachment(RootComponent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
	}
}

UStaticMesh* ADriveVan::GetCabMesh()
{
	return DriveLocal::CabMesh();
}

bool ADriveVan::IsDriving(const UObject* Context)
{
	const UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	return Player && Player->GetPawn() && Player->GetPawn()->ActorHasTag(TEXT("InVan"));
}

void ADriveVan::Begin(AVanUnit& InVan, TSharedPtr<FVanNavigator> InNavigator)
{
	Van = &InVan;
	Navigator = InNavigator;
	bBot = FParse::Param(FCommandLine::Get(), TEXT("VanBot"));
	Cab->SetStaticMesh(DriveLocal::CabMesh());
	Rim->SetStaticMesh(DriveLocal::RimMesh());
	Arms->SetStaticMesh(DriveLocal::ArmsMesh());
	UGunshipHub* H = UGunshipHub::Get(this);
	bLamps = H && H->bNight;
	bOutside = FParse::Param(FCommandLine::Get(), TEXT("VanOutside"));
	Van->ShowShell(bOutside);
	Van->SetLamps(bLamps);
	SetVision(EVision::Day);
	if (H)
	{
		H->OnCaption.AddUObject(this, &ADriveVan::Caption);
	}
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		Hud = SNew(SVanHud).Driver(this).Visibility(EVisibility::HitTestInvisible);
		Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 11);
	}
	SetActorTransform(Van->GetActorTransform());
	Chase = GetActorQuat();
	MoveCamera(0.f);
}

void ADriveVan::EndPlay(const EEndPlayReason::Type Reason)
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (Viewport && Hud.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
	}
	Hud.Reset();
	if (UGunshipHub* H = UGunshipHub::Get(this))
	{
		H->OnCaption.RemoveAll(this);
	}
	for (UAudioComponent* Sound : {Engine.Get(), Wind.Get()})
	{
		if (Sound)
		{
			Sound->Stop();
		}
	}
	Super::EndPlay(Reason);
}

FSensorView ADriveVan::GetView() const
{
	FSensorView View;
	View.Vision = Shown;
	View.PlaneHeading = static_cast<float>(GetActorRotation().Yaw);
	return View;
}

void ADriveVan::SetVision(EVision Vision)
{
	Shown = Vision;
	UGunshipHub* H = UGunshipHub::Get(this);
	if (H && H->Plane == this)
	{
		H->OnVision.Broadcast(Vision);
	}
}

void ADriveVan::Caption(const FText& Speaker, const FText& Words, float Seconds)
{
	Said = Speaker.ToString() + TEXT(":  ") + Words.ToString();
	SaidUntil = GetWorld()->GetTimeSeconds() + Seconds;
}

FString ADriveVan::GetSaid() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < SaidUntil ? Said : FString();
}

void ADriveVan::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UGunshipHub* H = UGunshipHub::Get(this);
	APlayerController* Player = Cast<APlayerController>(GetController());
	if (!H || !Van || !Van->IsAlive() || !Player)
	{
		return;
	}
	const float Dt = FMath::Min(DeltaSeconds, .2f);
	FVanInput Input;
	if (H->Phase == EMissionPhase::Playing || H->Phase == EMissionPhase::Briefing)
	{
		Driven += Dt;
		Input = Controls(*Player, Dt);
		if (bBot)
		{
			Input = Auto(Dt);
			// For pictures: stops after a while and looks at the map
			static const bool bShowMap = FParse::Param(FCommandLine::Get(), TEXT("VanMap"));
			if (bShowMap && Driven > 22.f && Driven < 34.f)
			{
				Input = FVanInput();
				Input.bHandbrake = true;
				Input.Gas = Van->GetSpeed() > 60.f ? -1.f : 0.f;
				bMap = Driven > 25.f;
			}
		}
	}
	else
	{
		Input.bHandbrake = true;
	}
	Van->Drive(Input, Dt);
	SetActorTransform(Van->GetActorTransform());
	MoveCamera(Dt);
	StepSound();
}

FVanInput ADriveVan::Controls(APlayerController& Player, float Dt)
{
	const auto Down = [&Player](const FKey& Key) { return Player.IsInputKeyDown(Key) ? 1.f : 0.f; };
	FVanInput Input;
	Input.Gas = FMath::Clamp(FMath::Max(Down(EKeys::W), Down(EKeys::Up)) + Player.GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis)
		- FMath::Max(Down(EKeys::S), Down(EKeys::Down)) - Player.GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis), -1.f, 1.f);
	const float Stick = static_cast<float>(PadInput::Stick(Player, false, 1.4).X);
	Input.Steer = FMath::Clamp(FMath::Max(Down(EKeys::D), Down(EKeys::Right)) - FMath::Max(Down(EKeys::A), Down(EKeys::Left)) + Stick, -1.f, 1.f);
	Input.bHandbrake = Down(EKeys::SpaceBar) > 0.f || Down(EKeys::Gamepad_FaceButton_Bottom) > 0.f;

	if (Player.WasInputKeyJustPressed(EKeys::V) || Player.WasInputKeyJustPressed(EKeys::Gamepad_RightShoulder))
	{
		bOutside = !bOutside;
		Van->ShowShell(bOutside);
		Chase = GetActorQuat();
		Head = FRotator::ZeroRotator;
	}
	if (Player.WasInputKeyJustPressed(EKeys::L) || Player.WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Left))
	{
		bLamps = !bLamps;
		Van->SetLamps(bLamps);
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
	const bool bStands = FMath::Abs(Van->GetSpeed()) < 80.f;
	bMap = Down(EKeys::Tab) > 0.f || Down(EKeys::Gamepad_FaceButton_Top) > 0.f;
	OutHeld = bStands && (Down(EKeys::E) > 0.f || Down(EKeys::Gamepad_FaceButton_Right) > 0.f) ? OutHeld + Dt : 0.f;

	float X = 0.f, Y = 0.f;
	Player.GetInputMouseDelta(X, Y);
	// 170 degrees a second
	const FVector2D Look = PadInput::Stick(Player, true) * (170.0 / 2.2 * Dt);
	X += static_cast<float>(Look.X);
	Y += static_cast<float>(Look.Y);
	MouseIdle = FMath::Abs(X) + FMath::Abs(Y) > .01f ? 0.f : MouseIdle + Dt;
	Head.Yaw = FMath::Clamp(Head.Yaw + X * 2.2, bOutside ? -180.0 : -150.0, bOutside ? 180.0 : 150.0);
	Head.Pitch = FMath::Clamp(Head.Pitch + Y * 2.2, -45.0, 35.0);
	if (Down(EKeys::C) > 0.f || Down(EKeys::Gamepad_RightThumbstick) > 0.f)
	{
		// Over the shoulder, for reversing
		Head = FRotator(0, bOutside ? 180 : 150, 0);
		MouseIdle = 5.f;
	}
	else if (MouseIdle > 1.2f && !bStands)
	{
		const double Back = FMath::Exp(-4.0 * Dt);
		Head.Yaw *= Back;
		Head.Pitch *= Back;
	}
	return Input;
}

FVanInput ADriveVan::Auto(float Dt)
{
	FVanInput Input;
	if (!Navigator || Navigator->Line.Num() < 2)
	{
		return Input;
	}
	const FVector2D Here(GetActorLocation()), Ahead(GetActorForwardVector());
	const float Speed = Van->GetSpeed();
	// A point on the line some way ahead
	double Reach = 700.0 + FMath::Abs(Speed) * .55, Way = 0.0;
	FVector2D Goal = Navigator->Line.Last();
	double Corner = 1e9;
	for (int32 Index = 1; Index < Navigator->Line.Num(); ++Index)
	{
		const FVector2D A = Index == 1 ? Here : Navigator->Line[Index - 1], B = Navigator->Line[Index];
		const double Length = FVector2D::Distance(A, B);
		if (Way < Reach && Way + Length >= Reach)
		{
			Goal = A + (B - A) * ((Reach - Way) / FMath::Max(Length, 1.0));
		}
		Way += Length;
		if (Corner > 1e8 && Index + 1 < Navigator->Line.Num() && FVector2D::DotProduct((B - A).GetSafeNormal(), (Navigator->Line[Index + 1] - B).GetSafeNormal()) < .85)
		{
			Corner = Way;
		}
	}
	const FVector2D To = (Goal - Here).GetSafeNormal();
	const double Off = FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(Ahead, To), FVector2D::DotProduct(Ahead, To)));
	double Want = FMath::Min(1700.0, FMath::Sqrt(450.0 * 450.0 + 2.0 * 600.0 * FMath::Max(0.0, FMath::Min(Corner, Way) - 900.0)));
	if (FMath::Abs(Off) > 30.0)
	{
		Want = 450.0;
	}
	if (Way < 900.0)
	{
		Want = 0.0;
	}
	Stuck = FMath::Abs(Speed) < 60.f && Want > 0.0 ? Stuck + Dt : 0.f;
	if (Stuck > 1.5f)
	{
		Stuck = 0.f;
		Backing = 2.2f;
	}
	Backing -= Dt;
	if (Backing > 0.f)
	{
		Input.Gas = -1.f;
		Input.Steer = Off > 0.0 ? -1.f : 1.f;
		return Input;
	}
	Input.Steer = FMath::Clamp(static_cast<float>(Off) / 22.f, -1.f, 1.f);
	Input.Gas = Speed < Want ? 1.f : Speed > Want + 150.0 ? -.8f : 0.f;
	return Input;
}

void ADriveVan::MoveCamera(float Dt)
{
	const float Speed = Van->GetSpeed();
	const double Time = GetWorld()->GetTimeSeconds();
	const auto Noise = [Time](double Pace, double Row) { return static_cast<double>(FMath::PerlinNoise1D(static_cast<float>(FMath::Fmod(Time * Pace, 1000.0) + Row))); };
	const double Rough = FMath::Clamp(FMath::Abs(Speed) / 2700.0, 0.0, 1.0) * (Van->IsOffRoad() ? 1.4 : .3) + Van->Knock * 2.2;
	const FRotator Shake(Noise(17, 3.3) * Rough * .8, Noise(13, 71.0) * Rough * .5, Noise(11, 37.0) * Rough * .9);
	const double Pull = Dt > 0.f ? FMath::Clamp((Speed - LastPace) / Dt / 1000.0, -1.5, 1.5) : 0.0;
	LastPace = Speed;
	Nod = FMath::FInterpTo(Nod, Pull, static_cast<double>(Dt), 6.0);
	Cab->SetVisibility(!bOutside);
	Rim->SetVisibility(!bOutside);
	Arms->SetVisibility(!bOutside);
	if (!bOutside)
	{
		// Leans out of the curve and into the brakes
		const FVector Sway(-Nod * 3.0, FMath::Clamp(Van->GetSlip() * .004, -3.0, 3.0), Noise(9, 5.0) * Rough);
		// Looking back the head comes to the window side
		const double Behind = FMath::Clamp((FMath::Abs(Head.Yaw) - 90.0) / 60.0, 0.0, 1.0);
		const FVector Lean(20.0 * Behind, (Head.Yaw > 0.0 ? 30.0 : -62.0) * Behind, 0);
		Lens->SetRelativeLocationAndRotation(DriveLocal::Eye + Sway + Lean, (Head + Shake + FRotator(Nod * 1.2 - 3.0, Van->GetWheel() * .22, 0)).Quaternion());
		Rim->SetRelativeLocationAndRotation(DriveLocal::Hub, FRotator(-24, 0, 0).Quaternion() * FRotator(0, 0, Van->GetWheel() * 3.6).Quaternion());
		Arms->SetRelativeLocationAndRotation(DriveLocal::Hub, FRotator(-24, 0, 0).Quaternion() * FRotator(0, 0, 26.0 * FMath::Tanh(Van->GetWheel() * .09)).Quaternion());
		return;
	}
	const FQuat Level = FRotator(GetActorRotation().Pitch * .5, GetActorRotation().Yaw, 0).Quaternion();
	Chase = FQuat::Slerp(Chase, Level, 1.f - FMath::Exp(-5.f * Dt)).GetNormalized();
	const FQuat Look = FRotator(Chase.Rotator().Pitch + Head.Pitch - 9.0, Chase.Rotator().Yaw + Head.Yaw, 0).Quaternion();
	const FVector Focus = GetActorLocation() + FVector(0, 0, 230);
	FVector Place = Focus - Look.GetForwardVector() * (780.0 + FMath::Abs(Speed) * .06);
	FHitResult Hit;
	FCollisionQueryParams Query(TEXT("VanCamera"), false, this);
	Query.AddIgnoredActor(Van);
	if (GetWorld()->SweepSingleByChannel(Hit, Focus, Place, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(20.f), Query))
	{
		Place = Hit.Location;
	}
	const UGunshipHub* H = UGunshipHub::Get(this);
	if (H && H->Place)
	{
		Place.Z = FMath::Max(Place.Z, H->Place->GroundZ(Place.X, Place.Y) + 90.0);
	}
	Lens->SetWorldLocationAndRotation(Place, Look * (Shake * .3).Quaternion());
}

void ADriveVan::StepSound()
{
	if (!bSoundTried)
	{
		bSoundTried = true;
		// There is no recording of an engine: the big one, turned up
		Engine = GameAudio::Start(this, TEXT("plane_loop"), .01f, 1.4f, true);
		Wind = GameAudio::Start(this, TEXT("wind_loop"), .01f, 1.f, true);
	}
	const float Part = FMath::Clamp(FMath::Abs(Van->GetSpeed()) / 2700.f, 0.f, 1.f);
	// Four gears
	const float Gear = FMath::Frac(FMath::Min(Part * 4.f, 3.99f));
	if (Engine)
	{
		Engine->SetPitchMultiplier(Van->Fuel > 0.f ? 1.25f + Gear * .55f + Part * .35f : .5f);
		Engine->SetVolumeMultiplier(Van->Fuel > 0.f ? .10f + Gear * .07f : .001f);
	}
	if (Wind)
	{
		Wind->SetPitchMultiplier(.7f + Part * .5f);
		Wind->SetVolumeMultiplier(.005f + Part * Part * .12f);
	}
}
