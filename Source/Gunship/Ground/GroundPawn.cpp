#include "Ground/GroundPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/PlayerState.h"
#include "Ground/GroundGame.h"
#include "Ground/GroundGunner.h"
#include "Ground/GroundModels.h"
#include "Gunship.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "Shared/PadInput.h"
#include "Shared/LowPoly.h"
#include "UnrealClient.h"
#include "Net/UnrealNetwork.h"

namespace GroundPawnLocal
{
	constexpr float HalfHeight = 98.f;
	constexpr float CrouchedHalfHeight = 62.f;
	/** Above the feet. The others are drawn 1.25 times too big, so the player is tall as well. */
	constexpr float StandingEyes = 186.f;
	constexpr float CrouchedEyes = 108.f;
	/** How far the borrowed unit is sunk into the ground, so that its chest is behind the same cover. */
	constexpr double CrouchSink = 52.0;

	constexpr float WalkSpeed = 390.f;
	constexpr float SprintSpeed = 640.f;
	constexpr float AimSpeed = 230.f;

	constexpr int32 FullRounds = 30;
	constexpr float ShotInterval = 0.085f;
	constexpr float ReloadTime = 2.1f;
	constexpr double Range = 40000.0;
	constexpr float WideFov = 85.f;
	constexpr float TightFov = 52.f;
	/** Turn for one mouse count, as a part of the view angle. The same as in the plane. */
	constexpr float MouseStep = 0.0008f;
	/** Views a second with the stick all the way over. */
	constexpr float StickStep = 2.4f;
	/** Until the player goes on as somebody else. */
	constexpr float DownTime = 3.5f;

	const FVector HipPlace(40.0, 13.0, -19.0);
	const FVector SprintPlace(34.0, 9.0, -24.0);

	bool IsMan(EUnitKind Kind)
	{
		return Kind == EUnitKind::Rifleman || Kind == EUnitKind::Rocketeer || Kind == EUnitKind::MissileTeam;
	}

	bool IsHeadShot(const FHitResult& Hit)
	{
		const FBox Bounds = Hit.GetComponent() ? Hit.GetComponent()->Bounds.GetBox() : FBox(ForceInit);
		return Bounds.IsValid && Hit.ImpactPoint.Z > FMath::Lerp(Bounds.Min.Z, Bounds.Max.Z, 0.8);
	}
}

AGroundPawn::AGroundPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	bUseControllerRotationYaw = true;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->InitCapsuleSize(36.f, GroundPawnLocal::HalfHeight);
	// Bullets and lines of sight belong to the borrowed unit
	Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

	UCharacterMovementComponent* Legs = GetCharacterMovement();
	Legs->NavAgentProps.bCanCrouch = true;
	Legs->SetCrouchedHalfHeight(GroundPawnLocal::CrouchedHalfHeight);
	Legs->MaxWalkSpeed = GroundPawnLocal::WalkSpeed;
	Legs->MaxWalkSpeedCrouched = 190.f;
	Legs->MaxAcceleration = 2600.f;
	Legs->BrakingDecelerationWalking = 2200.f;
	Legs->GroundFriction = 7.f;
	Legs->AirControl = 0.25f;
	Legs->JumpZVelocity = 430.f;
	Legs->MaxStepHeight = 55.f;
	Legs->SetWalkableFloorAngle(52.f);
	Legs->bCanWalkOffLedgesWhenCrouching = true;
	// Online everybody is where their own PC says: running and aiming change the speed, and being pulled back feels awful
	Legs->bIgnoreClientMovementErrorChecksAndCorrection = true;
	Legs->bServerAcceptClientAuthoritativePosition = true;
	bAlwaysRelevant = true;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Capsule);
	Camera->bUsePawnControlRotation = false;
	Camera->bOverrideAspectRatioAxisConstraint = true;
	Camera->SetAspectRatioAxisConstraint(EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV);
	Camera->SetFieldOfView(GroundPawnLocal::WideFov);

	Hands = CreateDefaultSubobject<USceneComponent>(TEXT("Hands"));
	Hands->SetupAttachment(Camera);
	const auto MakePart = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Parent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->CastShadow = false;
		// The others see the borrowed soldier
		Part->SetOnlyOwnerSee(true);
		return Part;
	};
	RiflePart = MakePart(TEXT("Rifle"), Hands);
	SlidePart = MakePart(TEXT("Slide"), Hands);
	MagazinePart = MakePart(TEXT("Magazine"), Hands);
	LeftPart = MakePart(TEXT("LeftArm"), Hands);
	RightPart = MakePart(TEXT("RightArm"), Hands);
	FlashPart = MakePart(TEXT("Flash"), Hands);
	FlashPart->SetVisibility(false);
	FlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlashLight"));
	FlashLight->SetupAttachment(Hands);
	FlashLight->IntensityUnits = ELightUnits::Candelas;
	FlashLight->SetIntensity(25.f);
	FlashLight->SetAttenuationRadius(1400.f);
	FlashLight->SetLightColor(FLinearColor(1.f, 0.72f, 0.4f));
	FlashLight->SetCastShadows(false);
	FlashLight->SetVisibility(false);

	// The borrowed unit would shoot by itself at whatever it sees. Its line of sight starts inside this thin post, so it sees nothing,
	// while the others look at its chest, which is below the post.
	Blindfold = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Blindfold"));
	Blindfold->SetupAttachment(Capsule);
	Blindfold->InitCapsuleSize(9.f, 48.f);
	Blindfold->SetUsingAbsoluteLocation(true);
	Blindfold->SetUsingAbsoluteRotation(true);
	Blindfold->SetCollisionObjectType(ECC_WorldDynamic);
	Blindfold->SetCollisionResponseToAllChannels(ECR_Ignore);
	Blindfold->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Blindfold->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Blindfold->SetGenerateOverlapEvents(false);
	Blindfold->SetCanEverAffectNavigation(false);

	for (int32 Index = 0; Index < 10; ++Index)
	{
		UStaticMeshComponent* Part = MakePart(*FString::Printf(TEXT("Puff%d"), Index), Capsule);
		Part->SetUsingAbsoluteLocation(true);
		Part->SetUsingAbsoluteRotation(true);
		Part->SetVisibility(false);
		PuffParts.Add(Part);
	}
	Puffs.SetNum(PuffParts.Num());
}

void AGroundPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGroundPawn, HelmetLink);
}

void AGroundPawn::BeginPlay()
{
	Super::BeginPlay();
	RiflePart->SetStaticMesh(GroundModels::Rifle());
	SlidePart->SetStaticMesh(GroundModels::PistolSlide());
	SlidePart->SetVisibility(false);
	MagazinePart->SetStaticMesh(GroundModels::Magazine());
	LeftPart->SetStaticMesh(GroundModels::LeftArm());
	RightPart->SetStaticMesh(GroundModels::RightArm());
	FlashPart->SetStaticMesh(GroundModels::Flash());
	FlashPart->SetRelativeLocation(GroundModels::RifleMuzzle + FVector(6, 0, 0));
	// Well ahead, or it lights up the rifle instead of the street
	FlashLight->SetRelativeLocation(GroundModels::RifleMuzzle + FVector(110, 0, 0));
	Heat::Set(LeftPart, 0.8f);
	Heat::Set(RightPart, 0.8f);
	Heat::Set(FlashPart, 1.f);
	for (UStaticMeshComponent* Part : PuffParts)
	{
		Part->SetStaticMesh(GroundModels::Dust());
	}
	bBot = FParse::Param(FCommandLine::Get(), TEXT("GroundBot"));
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnGroundShot.AddUObject(this, &AGroundPawn::HandleGroundShot);
		Hub->OnBlast.AddUObject(this, &AGroundPawn::HandleBlast);
		// It is too dark to walk around without
		bNightVision = Hub->bNight;
	}
}

void AGroundPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	Sounds.StopAll();
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnGroundShot.RemoveAll(this);
		Hub->OnBlast.RemoveAll(this);
	}
	UE_LOG(LogGunship, Log, TEXT("Ground: %d rounds fired, %d hit, %d kills. %d shots came at the player, %d hit. The borrowed unit fired %d by itself"), ShotsFired, ShotsHit, Kills, ShotsAtMe, TimesHit, Leaks);
	Super::EndPlay(Reason);
}

// ---- Being one of the squad

void AGroundPawn::ShowStandIn(bool bShow) const
{
	if (const AUnitBase* Unit = StandIn.Get())
	{
		// Part by part: whether the whole actor is hidden says that it sits in the helicopter
		TArray<UPrimitiveComponent*> Parts;
		Unit->GetComponents(Parts);
		for (UPrimitiveComponent* Part : Parts)
		{
			Part->SetHiddenInGame(!bShow);
		}
	}
}

void AGroundPawn::Become(AUnitBase* Unit)
{
	if (!Unit)
	{
		return;
	}
	// The body stays hidden until now: the camera was lying in it
	const bool bMine = IsLocallyControlled();
	if (bMine)
	{
		ShowStandIn(true);
	}
	StandIn = Unit;
	if (HasAuthority())
	{
		HelmetLink = Unit;
		bWaitsForGuest = IsForGuest();
	}
	if (bMine)
	{
		ShowStandIn(false);
	}
	bAboard = false;
	bDown = false;
	DownFor = 0.f;
	bPistol = FParse::Param(FCommandLine::Get(), TEXT("Pistol"));
	SpareRounds = bPistol ? GroundPawnLocal::FullRounds : 15;
	Rounds = bPistol ? 15 : GroundPawnLocal::FullRounds;
	ReloadLeft = 0.f;
	bCrouchKey = false;
	UnCrouch();
	LastHealth = Unit->GetHealth();
	HurtAt = -100.0;
	EyeHeight = GroundPawnLocal::StandingEyes;
	SetActorLocation(Unit->GetActorLocation() + FVector(0, 0, GroundPawnLocal::HalfHeight + 6.0), false, nullptr, ETeleportType::ResetPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	if (AController* Driver = GetController())
	{
		Driver->SetControlRotation(FRotator(0.0, Unit->GetActorRotation().Yaw, 0.0));
	}
	Hands->SetVisibility(true, true);
	FitWeapon();
	FlashPart->SetVisibility(false);
	FlashLight->SetVisibility(false);
	UE_LOG(LogGunship, Log, TEXT("Ground: the player is now %s"), *Unit->GetName());
}

AUnitBase* AGroundPawn::FindNext() const
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	AUnitBase* Best = nullptr;
	if (Hub && Hub->Force)
	{
		TArray<AUnitBase*> Units;
		Hub->Force->GetUnits(ETeam::Friendly, Units);
		double Nearest = UE_DOUBLE_BIG_NUMBER;
		for (AUnitBase* Unit : Units)
		{
			const double Way = Unit ? FVector::Dist(Unit->GetActorLocation(), GetActorLocation()) : 0.0;
			// Whoever is on board stays there
			if (Unit && Unit->IsAlive() && !Unit->IsHidden() && Unit != StandIn.Get() && Way < Nearest && !IsTaken(*Unit, this))
			{
				Best = Unit;
				Nearest = Way;
			}
		}
	}
	return Best;
}

FVector AGroundPawn::GetFeet() const
{
	return GetActorLocation() - FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

bool AGroundPawn::IsForGuest() const
{
	const APlayerController* Player = HasAuthority() ? Cast<APlayerController>(GetController()) : nullptr;
	return Player && !Player->IsLocalController();
}

bool AGroundPawn::IsTaken(const AUnitBase& Unit, const AGroundPawn* But)
{
	for (TActorIterator<AGroundPawn> It(Unit.GetWorld()); It; ++It)
	{
		if (*It != But && It->HelmetUnit() == &Unit)
		{
			return true;
		}
	}
	return false;
}

bool AGroundPawn::CanAct() const
{
	return !bDown && !bAboard && StandIn.IsValid();
}

void AGroundPawn::Die()
{
	bDown = true;
	DownFor = 0.f;
	Hands->SetVisibility(false, true);
	GetCharacterMovement()->DisableMovement();
	if (IsLocallyControlled())
	{
		Sounds.Play(this, EGroundSound::Hurt, 1.f, 0.7f);
	}
	UE_LOG(LogGunship, Log, TEXT("Ground: %s went down"), IsForGuest() ? TEXT("a guest") : TEXT("the player"));
	Snap(TEXT("down"));
}

void AGroundPawn::Ride()
{
	if (!Helicopter.IsValid())
	{
		for (TActorIterator<AUnitBase> It(GetWorld()); It; ++It)
		{
			if (It->Kind == EUnitKind::Helicopter && It->IsAlive())
			{
				Helicopter = *It;
				break;
			}
		}
	}
	if (const AUnitBase* Ship = Helicopter.Get())
	{
		// Sitting in the door
		const FVector Seat = Ship->GetActorLocation() + Ship->GetActorRotation().RotateVector(FVector(30.0, 185.0, 150.0));
		SetActorLocation(Seat, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void AGroundPawn::AfterMove(float DeltaSeconds)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	AUnitBase* Unit = StandIn.Get();
	if (bDown || !Hub)
	{
		return;
	}
	// A guest does not know their soldier yet
	if (!HasAuthority() && !StandIn.IsValid() && !HelmetLink.IsValid())
	{
		return;
	}
	if (!Unit || !Unit->IsAlive())
	{
		// Killed. After the end of the mission the units may just be gone
		if (!bAboard && (Hub->Phase == EMissionPhase::Playing || Hub->Phase == EMissionPhase::Lost))
		{
			Die();
		}
		return;
	}
	if (Unit->IsHidden())
	{
		if (!bAboard)
		{
			bAboard = true;
			Hands->SetVisibility(false, true);
			GetCharacterMovement()->DisableMovement();
			SetActorEnableCollision(false);
			UE_LOG(LogGunship, Log, TEXT("Ground: the player is on board"));
		}
		Ride();
		Snap(TEXT("aboard"));
		return;
	}

	if (bWaitsForGuest)
	{
		// It fights on by itself so long
		return;
	}
	FVector Feet = GetFeet();
	if (Hub->Place && Hub->Place->IsReady())
	{
		// A crack in the ground, or a house that fell on the player
		const double Floor = Hub->Place->GroundZ(Feet.X, Feet.Y);
		if (Feet.Z < Floor - 250.0)
		{
			UE_LOG(LogGunship, Warning, TEXT("Ground: the player fell through the ground at %s"), *Feet.ToCompactString());
			SetActorLocation(FVector(Feet.X, Feet.Y, Floor + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 20.0), false, nullptr, ETeleportType::TeleportPhysics);
			GetCharacterMovement()->Velocity = FVector::ZeroVector;
			Feet = GetFeet();
		}
	}
	const double Low = 1.0 - FMath::Clamp((EyeHeight - GroundPawnLocal::CrouchedEyes) / (GroundPawnLocal::StandingEyes - GroundPawnLocal::CrouchedEyes), 0.f, 1.f);
	const FVector Root = Feet - FVector(0.0, 0.0, GroundPawnLocal::CrouchSink * Low);
	Unit->SetActorLocationAndRotation(Root, FRotator(0.0, GetActorRotation().Yaw, 0.0));
	Unit->Carry(static_cast<float>(GetVelocity().Size2D()));
	// From just below the lowest place the unit looks from to just above the highest
	Blindfold->SetWorldLocation(Root + FVector(0.0, 0.0, 167.0));
	if (Hub->bZombies)
	{
		if (USpotLightComponent* Lamp = Unit->FindComponentByClass<USpotLightComponent>())
			Lamp->SetWorldRotation(Camera->GetComponentRotation());
	}

	const float Health = Unit->GetHealth();
	if (Health < LastHealth - 0.02f && IsLocallyControlled())
	{
		HurtAt = GetWorld()->GetTimeSeconds();
		Shake = FMath::Min(Shake + 0.6f, 1.5f);
		Sounds.Play(this, EGroundSound::Hurt, 0.9f, FMath::FRandRange(0.9f, 1.1f));
	}
	LastHealth = Health;
}

// ---- Every frame

void AGroundPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	Clock += Dt;
	const bool bMine = IsLocallyControlled();
	if (!bMine && !HasAuthority())
	{
		// Somebody else's: we see their soldier
		return;
	}
	if (AUnitBase* Mine = HelmetLink.Get(); bMine && !HasAuthority() && Mine && Mine != StandIn.Get() && Mine->IsAlive() && HasFloor(*Mine))
	{
		// The host says who we are, at first and after every death
		const bool bAgain = StandIn.IsValid() || bDown;
		Become(Mine);
		ServerHere(Mine);
		if (bAgain)
		{
			Note(TEXT("YOU ARE THE NEXT ONE"));
		}
	}
	if (bMine && !HasAuthority() && !StandIn.IsValid())
	{
		GetCharacterMovement()->DisableMovement();
		return;
	}
	Allowance = FMath::Min(Allowance + Dt * 16.f, 10.f);
	Sounds.Step(Dt);
	WishMove = FVector2D::ZeroVector;
	bWishFire = bWishAim = bWishSprint = false;
	if (CanAct() && bMine)
	{
		if (bBot)
		{
			RunBot(Dt);
		}
		else
		{
			ReadKeys(Dt);
		}
	}
	else if (bDown)
	{
		DownFor += Dt;
		const UGunshipHub* Hub = UGunshipHub::Get(this);
		if (HasAuthority() && DownFor > GroundPawnLocal::DownTime && Hub && Hub->Phase == EMissionPhase::Playing)
		{
			if (AUnitBase* Next = FindNext())
			{
				Become(Next);
				Note(TEXT("YOU ARE THE NEXT ONE"));
			}
		}
	}
	Walk(Dt);
	if (!bMine)
	{
		// The host needs to know how high the head of a guest is and where it looks, no more
		MoveView(Dt);
		return;
	}
	Shoot(Dt);
	MoveView(Dt);
	StepPuffs(Dt);
	bPressed = false;

	if (Gunner)
	{
		Gunner->SetListener(GetFeet());
		const EVision Wanted = bNightVision ? EVision::Night : EVision::Day;
		if (Gunner->GetView().Vision != Wanted)
		{
			Gunner->SetVision(Wanted);
		}
	}
}

void AGroundPawn::ReadKeys(float Dt)
{
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (!Player)
	{
		return;
	}
	const auto Held = [Player](const FKey& Key) { return Player->IsInputKeyDown(Key); };
	WishMove.X = (Held(EKeys::W) || Held(EKeys::Up) ? 1.0 : 0.0) - (Held(EKeys::S) || Held(EKeys::Down) ? 1.0 : 0.0);
	WishMove.Y = (Held(EKeys::D) || Held(EKeys::Right) ? 1.0 : 0.0) - (Held(EKeys::A) || Held(EKeys::Left) ? 1.0 : 0.0);
	const FVector2D Walk = PadInput::Stick(*Player, false, 1.0);
	WishMove += FVector2D(Walk.Y, Walk.X);
	bWishFire = (!bPistol && (Held(EKeys::LeftMouseButton) || Held(EKeys::Gamepad_RightTrigger))) || bPressed;
	bWishAim = Held(EKeys::RightMouseButton) || Held(EKeys::Gamepad_LeftTrigger);
	// One click on the stick runs until it is let go
	bPadRun &= Walk.Y > 0.4 && !bWishAim;
	bWishSprint = (Held(EKeys::LeftShift) || bPadRun) && WishMove.X > 0.0;
	const UGunshipSettings* Settings = UGunshipSettings::Get(this);
	Look(PadInput::Stick(*Player, true, 2.0) * FVector2D(1.0, 0.65) * (GroundPawnLocal::StickStep * Camera->FieldOfView * Dt * (Settings ? Settings->StickSpeed : 1.f)));
	const bool bLow = bCrouchKey || Held(EKeys::LeftControl);
	if (bWishSprint && bCrouchKey)
	{
		// Running means getting up
		bCrouchKey = false;
	}
	if (bLow != IsCrouched())
	{
		bLow ? Crouch() : UnCrouch();
	}
	if (Held(EKeys::SpaceBar) || Held(EKeys::Gamepad_FaceButton_Bottom))
	{
		if (IsCrouched())
		{
			bCrouchKey = false;
		}
		else
		{
			Jump();
		}
	}
	else
	{
		StopJumping();
	}
}

void AGroundPawn::Walk(float Dt)
{
	UCharacterMovementComponent* Legs = GetCharacterMovement();
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	double Surface = 0.;
	const FVector Feet = GetFeet();
	const bool bWading = Hub && Hub->Place && Hub->Place->WaterSurface(Feet,Surface) && Feet.Z < Surface + 35.;
	// Imported seas have a bed. Drape-only rivers have no depth data and stay walkable at a wade.
	const bool bDeep = bWading && Surface - Hub->Place->GroundZ(Feet.X, Feet.Y) > 95.;
	if (bDeep && CanAct() && Feet.Z < Surface - 65.)
	{
		UnCrouch();
		if (!Legs->IsFlying()) Legs->SetMovementMode(MOVE_Flying);
		Legs->MaxFlySpeed = 180.f;
		Legs->BrakingDecelerationFlying = 500.f;
		Legs->Velocity.Z = FMath::Clamp((Surface - 95. - Feet.Z) * 5., -115., 140.);
	}
	else if (Legs->IsFlying())
	{
		Legs->SetMovementMode(MOVE_Falling);
	}
	if (!IsLocallyControlled())
	{
		// The guest's own PC keeps to the real speeds
		Legs->MaxWalkSpeed = GroundPawnLocal::SprintSpeed;
		return;
	}
	const bool bRun = !bWading && bWishSprint && !bWishAim && !bWishFire && ReloadLeft <= 0.f && !IsCrouched() && WishMove.X > 0.0 && Legs->IsMovingOnGround();
	const float Pace = FMath::Clamp(float(GetVelocity().Size2D()) / GroundPawnLocal::SprintSpeed, 0.f, 1.f);
	Sprint = FMath::FInterpConstantTo(Sprint, bRun ? Pace : 0.f, Dt, 5.f);
	Legs->MaxWalkSpeedCrouched = bWading ? 115.f : 190.f;
	Legs->MaxWalkSpeed = bWading ? 160.f : bRun ? GroundPawnLocal::SprintSpeed : bWishAim ? GroundPawnLocal::AimSpeed : GroundPawnLocal::WalkSpeed;
	if (!WishMove.IsNearlyZero())
	{
		const FRotator Heading(0.0, GetControlRotation().Yaw, 0.0);
		const float Scale = WishMove.X < -0.3 ? .74f : WishMove.X < 0.3 ? .86f : 1.f;
		const FVector HeadingInput = Heading.RotateVector(FVector(WishMove.X, WishMove.Y, 0.0)).GetSafeNormal();
		// A stick that is half over walks slowly
		AddMovementInput(HeadingInput, Scale * FMath::Min(static_cast<float>(WishMove.Size()), 1.f));
	}
	const float Speed = static_cast<float>(GetVelocity().Size2D());
	if (Legs->IsMovingOnGround() && Speed > 60.f)
	{
		const float Old = Stride;
		// Longer steps when running
		Stride += Speed * Dt / FMath::Lerp(IsCrouched() ? 68.f : 96.f, 145.f, Sprint);
		if (FMath::FloorToInt32(Stride) != FMath::FloorToInt32(Old))
		{
			Sounds.Play(this, EGroundSound::Step, IsCrouched() ? 0.25f : bRun ? 0.9f : 0.55f, FMath::FRandRange(0.85f, 1.15f));
		}
	}
}

float AGroundPawn::GetSpread() const
{
	const float Moving = FMath::Clamp(static_cast<float>(GetVelocity().Size2D()) / 400.f, 0.f, 1.5f);
	const float Hip = 1.5f + Moving * 1.4f + Bloom * 1.6f - (IsCrouched() ? 0.4f : 0.f);
	const float Sight = 0.1f + Moving * 0.35f + Bloom * 0.35f;
	return FMath::Lerp(Hip, Sight, Aim);
}

void AGroundPawn::Shoot(float Dt)
{
	// May fall one frame behind zero, so that the rate is the same at any frame rate
	ShotIn = FMath::Max(ShotIn - Dt, -Dt);
	Bloom = FMath::Max(Bloom - Dt * 2.8f, 0.f);
	Suppressed = FMath::Max(Suppressed - Dt * 0.6f, 0.f);
	Aim = FMath::FInterpConstantTo(Aim, CanAct() && bWishAim && ReloadLeft <= 0.f && Sprint < 0.5f ? 1.f : 0.f, Dt, 6.5f);
	FlashLeft -= Dt;
	if (FlashLeft <= 0.f && FlashPart->IsVisible())
	{
		FlashPart->SetVisibility(false);
		FlashLight->SetVisibility(false);
	}
	if (!CanAct())
	{
		return;
	}
	if (ReloadLeft > 0.f)
	{
		ReloadLeft -= Dt;
		const float Part = 1.f - ReloadLeft / GroundPawnLocal::ReloadTime;
		static constexpr float Times[3] = {0.16f, 0.6f, 0.86f};
		static constexpr EGroundSound Steps[3] = {EGroundSound::MagOut, EGroundSound::MagIn, EGroundSound::Bolt};
		while (ReloadStep < 3 && Part >= Times[ReloadStep])
		{
			Sounds.Play(this, Steps[ReloadStep], 0.8f);
			++ReloadStep;
		}
		if (ReloadLeft <= 0.f)
		{
			ReloadLeft = 0.f;
			Rounds = bPistol ? 15 : GroundPawnLocal::FullRounds;
		}
		return;
	}
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const bool bAllowed = Hub && Hub->Phase == EMissionPhase::Playing;
	if (!bWishFire || !bAllowed || Sprint > 0.6f)
	{
		return;
	}
	if (Rounds <= 0)
	{
		OnReload();
		return;
	}
	for (int32 Count = 0; Count < 3 && ShotIn <= 0.f && Rounds > 0; ++Count)
	{
		ShotIn += bPistol ? 0.17f : GroundPawnLocal::ShotInterval;
		--Rounds;
		FireRound();
	}
}

void AGroundPawn::FireRound()
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Way = FMath::VRandCone(Camera->GetComponentRotation().Vector(), FMath::DegreesToRadians(GetSpread()));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GroundRifle), false, this);
	if (Hub && Hub->Force)
	{
		// Shots pass the own people: they stand around everywhere and do not know that they are in the way
		TArray<AUnitBase*> Squad;
		Hub->Force->GetUnits(ETeam::Friendly, Squad);
		for (const AUnitBase* Unit : Squad)
		{
			Params.AddIgnoredActor(Unit);
		}
	}
	FHitResult Hit;
	const FVector End = Eye + Way * GroundPawnLocal::Range;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params);
	const FVector Stop = bHit ? FVector(Hit.ImpactPoint) : End;
	++ShotsFired;

	Sounds.Play(this, EGroundSound::Shot, 0.8f, FMath::FRandRange(0.95f, 1.05f));
	Kick = FMath::Min(Kick + 1.f, 1.6f);
	Bloom = FMath::Min(Bloom + 0.22f, 1.f);
	FlashLeft = 0.035f;
	FlashPart->SetRelativeRotation(FRotator(FMath::FRandRange(0.f, 360.f), 0.f, FMath::FRandRange(0.f, 360.f)));
	FlashPart->SetRelativeScale3D(FVector(FMath::FRandRange(0.08f, 0.13f) * FMath::Lerp(1.f, 0.45f, Aim)));
	FlashPart->SetVisibility(true);
	FlashLight->SetVisibility(true);
	// Up and a little to the side. Some of it comes back by itself
	const float Up = FMath::Lerp(0.42f, 0.3f, Aim) * (IsCrouched() ? 0.75f : 1.f) * FMath::FRandRange(0.8f, 1.2f);
	Turn(FMath::FRandRange(-0.16f, 0.16f), Up);
	Climb += Up * 0.6f;

	if (Hub)
	{
		// The tracer starts well ahead: its flash is made to be seen from the plane and would fill the picture
		const double Length = FVector::Dist(Eye, Stop);
		const double Ahead = FMath::Min(3500.0, Length * 0.7);
		// Below the line of sight, or it covers what the player aims at
		const FVector From = Eye + Way * Ahead - FVector(0.0, 0.0, FMath::Min(Ahead * 0.05, 90.0));
		TGuardValue<bool> Mine(bFiring, true);
		Hub->OnGroundShot.Broadcast(From, Stop, ETeam::Friendly);
		if (!HasAuthority())
		{
			AUnitBase* Struck = bHit ? Cast<AUnitBase>(Hit.GetActor()) : nullptr;
			ServerRound(From, Stop, Struck, Struck && GroundPawnLocal::IsHeadShot(Hit), bPistol);
		}
	}
	if (!bHit)
	{
		return;
	}
	if (AUnitBase* Unit = Cast<AUnitBase>(Hit.GetActor()))
	{
		HitUnit(*Unit, Hit, Way);
	}
	else
	{
		Puff(Stop, Hit.ImpactNormal);
	}
}

float AGroundPawn::GetDamage(const AUnitBase& Unit, bool bHead, bool bFromPistol)
{
	if (GroundPawnLocal::IsMan(Unit.Kind))
	{
		return bHead ? 40.f : bFromPistol ? 12.f : 16.f;
	}
	return Unit.Kind == EUnitKind::Armor ? 0.f : 4.f;
}

// ---- Online

bool AGroundPawn::HasFloor(const AUnitBase& Unit) const
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub || !Hub->Place || !Hub->Place->IsReady())
	{
		return false;
	}
	const FVector Here = Unit.GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GroundFloor), false, this);
	Params.AddIgnoredActor(&Unit);
	FHitResult Hit;
	return GetWorld()->LineTraceSingleByChannel(Hit, Here + FVector(0, 0, 150), Here - FVector(0, 0, 300), ECC_Visibility, Params);
}

void AGroundPawn::ServerHere_Implementation(AUnitBase* Unit)
{
	if (Unit && Unit == StandIn.Get())
	{
		bWaitsForGuest = false;
	}
}

void AGroundPawn::ServerRound_Implementation(FVector_NetQuantize From, FVector_NetQuantize To, AUnitBase* Struck, bool bHead, bool bFromPistol)
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub || Hub->Phase != EMissionPhase::Playing || !IsForGuest() || !CanAct() || Allowance < 1.f || From.ContainsNaN() || To.ContainsNaN()
		|| FVector::Dist(From, GetActorLocation()) > 6000.0 || FVector::Dist(From, To) > GroundPawnLocal::Range * 1.1)
	{
		return;
	}
	Allowance -= 1.f;
	{
		const APlayerState* Mine = GetPlayerState();
		Hub->Shooter = Mine ? Mine->GetPlayerId() : INDEX_NONE;
		TGuardValue<bool> Firing(bFiring, true);
		Hub->OnGroundShot.Broadcast(From, To, ETeam::Friendly);
		Hub->Shooter = INDEX_NONE;
	}
	// They see everybody a moment late, so a hit a few steps beside is still a hit
	if (!IsValid(Struck) || Struck->Team != ETeam::Hostile || !Struck->IsAlive() || FVector::Dist(Struck->GetActorLocation(), To) > 1200.0)
	{
		return;
	}
	const float Damage = GetDamage(*Struck, bHead, bFromPistol);
	if (Damage <= 0.f)
	{
		return;
	}
	FHitResult Hit;
	Hit.ImpactPoint = Hit.Location = To;
	const FPointDamageEvent Event(Damage, Hit, (FVector(To) - FVector(From)).GetSafeNormal(), UDamageType::StaticClass());
	Struck->TakeDamage(Damage, Event, GetController(), this);
	if (!Struck->IsAlive())
	{
		ClientKill();
	}
}

void AGroundPawn::ClientKill_Implementation()
{
	++Kills;
	KillAt = GetWorld()->GetTimeSeconds();
	Snap(TEXT("kill"));
}

void AGroundPawn::ServerStrike_Implementation(uint8 Gun, FVector_NetQuantize Where)
{
	UGroundGame* Game = GetWorld()->GetSubsystem<UGroundGame>();
	if (Game && IsForGuest() && CanAct() && !Where.ContainsNaN())
	{
		Gun = FMath::Min<uint8>(Gun, 2);
		ClientAnswer(static_cast<uint8>(Game->AskStrike(Gun, Where)), Gun);
	}
}

void AGroundPawn::ClientAnswer_Implementation(uint8 Answer, uint8 Gun)
{
	ShowAnswer(static_cast<EStrikeAnswer>(Answer), Gun);
}

void AGroundPawn::HitUnit(AUnitBase& Unit, const FHitResult& Hit, const FVector& Way)
{
	if (Unit.Team != ETeam::Hostile || !Unit.IsAlive())
	{
		return;
	}
	const float Damage = GetDamage(Unit, GroundPawnLocal::IsHeadShot(Hit), bPistol);
	++ShotsHit;
	HitAt = GetWorld()->GetTimeSeconds();
	Sounds.Play(this, EGroundSound::HitMark, 0.6f);
	if (Damage <= 0.f || !HasAuthority())
	{
		return;
	}
	const float Before = Unit.GetHealth();
	const FPointDamageEvent Event(Damage, Hit, Way, UDamageType::StaticClass());
	Unit.TakeDamage(Damage, Event, GetController(), this);
	if (!Unit.IsAlive())
	{
		++Kills;
		KillAt = HitAt;
		Snap(TEXT("kill"));
	}
	else if (!bWarnedNoDamage && Unit.GetHealth() >= Before)
	{
		bWarnedNoDamage = true;
		UE_LOG(LogGunship, Error, TEXT("Ground: rifle hits do nothing. Units need hook 1 from Docs/GROUND_HOOKS.md"));
	}
}

// ---- View

void AGroundPawn::Turn(float Yaw, float Pitch)
{
	if (AController* Driver = GetController())
	{
		FRotator Look = Driver->GetControlRotation();
		Look.Yaw += Yaw;
		Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch) + Pitch, -86.0, 86.0);
		Look.Roll = 0.0;
		Driver->SetControlRotation(Look);
	}
}

void AGroundPawn::MoveView(float Dt)
{
	// The view sinks back after a burst
	if (Climb > 0.f && !bWishFire)
	{
		const float Back = FMath::Min(Climb, Climb * 7.f * Dt + 0.02f);
		Climb -= Back;
		Turn(0.f, -Back);
	}
	Climb = FMath::Min(Climb, 5.f);
	Kick *= FMath::Exp(-16.f * Dt);
	Shake *= FMath::Exp(-4.f * Dt);

	const float WantEyes = bDown ? 32.f : IsCrouched() ? GroundPawnLocal::CrouchedEyes : GroundPawnLocal::StandingEyes;
	EyeHeight = FMath::FInterpTo(EyeHeight, WantEyes, Dt, bDown ? 5.f : 11.f);
	const float Moving = CanAct() && GetCharacterMovement()->IsMovingOnGround() ? FMath::Clamp(static_cast<float>(GetVelocity().Size2D()) / 640.f, 0.f, 1.f) : 0.f;
	const float Beat = Stride * UE_PI;
	const float Bob = FMath::Abs(FMath::Sin(Beat)) * 3.2f * Moving * (1.f - 0.7f * Aim);
	Camera->SetRelativeLocation(FVector(0.0, 0.0, EyeHeight + Bob - GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));

	const FRotator Look = GetControlRotation();
	const float Fast = Clock * 19.f;
	const float Jolt = Shake * 2.2f + Suppressed * 0.25f;
	Camera->SetWorldRotation(FRotator(Look.Pitch + Jolt * FMath::PerlinNoise1D(Fast), Look.Yaw + Jolt * FMath::PerlinNoise1D(Fast + 50.f),
		bDown ? FMath::Min(DownFor * 90.f, 38.f) : Jolt * FMath::PerlinNoise1D(Fast + 90.f)));
	const float Fov = FMath::Lerp(GroundPawnLocal::WideFov, GroundPawnLocal::TightFov, FMath::SmoothStep(0.f, 1.f, Aim)) + Sprint * 5.f;
	Camera->SetFieldOfView(Fov);

	// The rifle: from the hip to the eye, lower when running, down and tilted when reloading
	const float Smooth = FMath::SmoothStep(0.f, 1.f, Aim);
	const FVector AimPlace = bPistol ? FVector(39,0,-5.55) : FVector(24.0, -GroundModels::RifleSight.Y, -GroundModels::RifleSight.Z);
	FVector Place = FMath::Lerp(FMath::Lerp(GroundPawnLocal::HipPlace, GroundPawnLocal::SprintPlace, static_cast<double>(Sprint)), AimPlace, static_cast<double>(Smooth));
	FRotator Tilt(-9.f * Sprint, -34.f * Sprint, 6.f * Sprint);
	const float Loose = 1.f - 0.88f * Smooth;
	Place.Y += FMath::Sin(Beat) * 1.3f * Moving * Loose;
	Place.Z += (-FMath::Abs(FMath::Sin(Beat)) * 1.2f * Moving + FMath::Sin(Clock * 1.6f) * 0.18f) * Loose;
	Sway = FMath::Vector2DInterpTo(Sway, FVector2D::ZeroVector, Dt, 9.f);
	Tilt.Yaw -= Sway.X * Loose;
	Tilt.Pitch -= Sway.Y * Loose;
	Place.X -= Kick * FMath::Lerp(2.4f, 1.3f, Smooth);
	Tilt.Pitch += Kick * FMath::Lerp(1.5f, 0.12f, Smooth);
	float MagazineDown = 0.f;
	if (ReloadLeft > 0.f)
	{
		const float Part = 1.f - ReloadLeft / GroundPawnLocal::ReloadTime;
		const float Bent = FMath::Sin(FMath::Clamp(Part * 1.08f, 0.f, 1.f) * UE_PI);
		Tilt += FRotator(10.f * Bent, 8.f * Bent, -24.f * Bent);
		Place += FVector(-2.0, -3.0, -1.0) * Bent;
		// Out between the first two clicks
		MagazineDown = Part > 0.16f && Part < 0.6f ? FMath::Sin((Part - 0.16f) / 0.44f * UE_PI) : 0.f;
	}
	Hands->SetRelativeLocationAndRotation(Place, Tilt);
	if (bPistol)
	{
		const float Travel = Rounds == 0 ? 1.f : FMath::Clamp((FlashLeft + 0.045f) / 0.08f, 0.f, 1.f);
		SlidePart->SetRelativeLocation(FVector(-3.2 * Travel,0,0));
	}
	MagazinePart->SetRelativeLocation(FVector(-4.0, -4.0, -30.0) * MagazineDown);
	LeftPart->SetRelativeLocation(FVector(ReloadLeft > 0.f ? -18.0 * FMath::Min(1.f, MagazineDown * 2.f) : 0.0, 0.0, -26.0 * MagazineDown));
}

void AGroundPawn::Puff(const FVector& Where, const FVector& Out)
{
	if (PuffParts.IsEmpty())
	{
		return;
	}
	FPuff& New = Puffs[NextPuff];
	New.Age = 0.f;
	New.Life = FMath::FRandRange(0.35f, 0.6f);
	New.Size = FMath::FRandRange(0.2f, 0.4f);
	New.Drift = Out * 120.0 + FVector(0.0, 0.0, 50.0);
	PuffParts[NextPuff]->SetWorldLocation(Where + Out * 6.0);
	PuffParts[NextPuff]->SetWorldScale3D(FVector(0.05));
	PuffParts[NextPuff]->SetVisibility(true);
	NextPuff = (NextPuff + 1) % PuffParts.Num();
}

void AGroundPawn::StepPuffs(float Dt)
{
	for (int32 Index = 0; Index < Puffs.Num(); ++Index)
	{
		FPuff& Bit = Puffs[Index];
		if (!PuffParts[Index]->IsVisible())
		{
			continue;
		}
		Bit.Age += Dt;
		const float Part = Bit.Age / Bit.Life;
		if (Part >= 1.f)
		{
			PuffParts[Index]->SetVisibility(false);
			continue;
		}
		PuffParts[Index]->AddWorldOffset(Bit.Drift * Dt);
		// Pops up, then shrinks: solid balls cannot fade
		PuffParts[Index]->SetWorldScale3D(FVector(FMath::Max(Bit.Size * FMath::Min(1.f, 0.3f + Part * 5.f) * (1.f - Part * Part), 0.001f)));
	}
}

// ---- What others do

void AGroundPawn::HandleGroundShot(const FVector& From, const FVector& To, ETeam Team)
{
	const AUnitBase* Unit = StandIn.Get();
	if (Team == ETeam::Friendly && !bFiring && Unit && FVector::Dist2D(From, Unit->GetActorLocation() + Unit->GetActorRotation().Vector() * 125.0) < 15.0)
	{
		++Leaks;
	}
	if (Team != ETeam::Hostile || !Unit || !CanAct() || !IsLocallyControlled())
	{
		return;
	}
	const FVector Eye = Camera->GetComponentLocation();
	const double Miss = FMath::PointDistToSegment(Eye, From, To);
	// A hit always ends in the middle of the unit
	if (FVector::Dist2D(To, Unit->GetActorLocation()) < (HasAuthority() ? 5.0 : 150.0))
	{
		HurtFrom = (From - Eye).GetSafeNormal();
		++ShotsAtMe;
		++TimesHit;
		UE_LOG(LogGunship, Log, TEXT("Ground: hit from %.0f m, health %.2f before"), FVector::Dist(From, Eye) / 100.0, Unit->GetHealth());
		Snap(TEXT("hurt"));
		return;
	}
	if (Miss < 450.0)
	{
		++ShotsAtMe;
		Suppressed = FMath::Min(Suppressed + 0.12f, 1.f);
		Sounds.Play(this, EGroundSound::Whiz, 0.7f * (1.f - static_cast<float>(Miss) / 600.f), FMath::FRandRange(0.8f, 1.25f));
	}
}

void AGroundPawn::HandleBlast(const FBlast& Blast)
{
	if (!IsLocallyControlled())
	{
		return;
	}
	const double Way = FVector::Dist(Blast.Location, GetActorLocation());
	const double Reach = Blast.Radius * 5.0 + 600.0;
	if (Way < Reach)
	{
		const float Power = Blast.Weapon == EGunWeapon::Gun105 ? 2.4f : Blast.Weapon == EGunWeapon::Gun25 ? 0.3f : 1.f;
		Shake = FMath::Min(Shake + Power * static_cast<float>(1.0 - Way / Reach), 3.f);
		Snap(TEXT("blast"));
	}
}

// ---- Keys. Bound straight to keys, like in the plane

void AGroundPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	Input->BindAxisKey(EKeys::MouseX, this, &AGroundPawn::OnMouseX);
	Input->BindAxisKey(EKeys::MouseY, this, &AGroundPawn::OnMouseY);
	Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AGroundPawn::OnFire);
	Input->BindKey(EKeys::Q, IE_Pressed, this, &AGroundPawn::SwapWeapon);
	Input->BindKey(EKeys::R, IE_Pressed, this, &AGroundPawn::OnReload);
	Input->BindKey(EKeys::C, IE_Pressed, this, &AGroundPawn::OnCrouch);
	Input->BindKey(EKeys::N, IE_Pressed, this, &AGroundPawn::OnNightVision);
	Input->BindKey(EKeys::One, IE_Pressed, this, &AGroundPawn::OnStrike1);
	Input->BindKey(EKeys::Two, IE_Pressed, this, &AGroundPawn::OnStrike2);
	Input->BindKey(EKeys::Three, IE_Pressed, this, &AGroundPawn::OnStrike3);
	Input->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AGroundPawn::OnNextStrike);
	Input->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AGroundPawn::OnLastStrike);
	Input->BindKey(EKeys::F, IE_Pressed, this, &AGroundPawn::OnCallStrike);
	Input->BindKey(EKeys::Gamepad_RightTrigger, IE_Pressed, this, &AGroundPawn::OnFire);
	Input->BindKey(EKeys::Gamepad_FaceButton_Top, IE_Pressed, this, &AGroundPawn::SwapWeapon);
	Input->BindKey(EKeys::Gamepad_FaceButton_Left, IE_Pressed, this, &AGroundPawn::OnReload);
	Input->BindKey(EKeys::Gamepad_FaceButton_Right, IE_Pressed, this, &AGroundPawn::OnCrouch);
	Input->BindKey(EKeys::Gamepad_LeftThumbstick, IE_Pressed, this, &AGroundPawn::OnPadRun);
	Input->BindKey(EKeys::Gamepad_DPad_Up, IE_Pressed, this, &AGroundPawn::OnNightVision);
	Input->BindKey(EKeys::Gamepad_LeftShoulder, IE_Pressed, this, &AGroundPawn::OnNextStrike);
	Input->BindKey(EKeys::Gamepad_RightShoulder, IE_Pressed, this, &AGroundPawn::OnCallStrike);
}

void AGroundPawn::OnMouseX(float Value)
{
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (!bDown && !bBot && Player && Player->PlayerInput)
	{
		const UGunshipSettings* Settings = UGunshipSettings::Get(this);
		const float Way = Player->PlayerInput->GetRawKeyValue(EKeys::MouseX) * GroundPawnLocal::MouseStep * Camera->FieldOfView * (Settings ? Settings->MouseSpeed : 1.f);
		Look(FVector2D(Way, 0.0));
	}
}

void AGroundPawn::OnMouseY(float Value)
{
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (!bDown && !bBot && Player && Player->PlayerInput)
	{
		const UGunshipSettings* Settings = UGunshipSettings::Get(this);
		const float Way = Player->PlayerInput->GetRawKeyValue(EKeys::MouseY) * GroundPawnLocal::MouseStep * Camera->FieldOfView * (Settings ? Settings->MouseSpeed : 1.f);
		Look(FVector2D(0.0, Way));
	}
}

void AGroundPawn::Look(const FVector2D& Way)
{
	Turn(static_cast<float>(Way.X), static_cast<float>(Way.Y));
	Sway.X = FMath::Clamp(Sway.X + Way.X * 0.25, -5.0, 5.0);
	Sway.Y = FMath::Clamp(Sway.Y + Way.Y * 0.25, -5.0, 5.0);
	// Pulling down against the recoil counts
	Climb = FMath::Max(Climb + FMath::Min(static_cast<float>(Way.Y), 0.f), 0.f);
}

void AGroundPawn::OnFire()
{
	bPressed = true;
}

void AGroundPawn::FitWeapon()
{
	RiflePart->SetStaticMesh(bPistol ? GroundModels::Pistol() : GroundModels::Rifle());
	MagazinePart->SetStaticMesh(bPistol ? GroundModels::PistolMagazine() : GroundModels::Magazine());
	LeftPart->SetVisibility(!bPistol);
	SlidePart->SetVisibility(bPistol);
	const FVector Muzzle = bPistol ? FVector(14,0,2.7) : GroundModels::RifleMuzzle;
	FlashPart->SetRelativeLocation(Muzzle + FVector(6,0,0));
	FlashLight->SetRelativeLocation(Muzzle + FVector(110,0,0));
}

void AGroundPawn::SwapWeapon()
{
	if (!CanAct()) return;
	ReloadLeft = Aim = 0.f;
	ShotIn = 0.24f;
	bPistol = !bPistol;
	Swap(Rounds, SpareRounds);
	FitWeapon();
}

void AGroundPawn::OnReload()
{
	if (CanAct() && ReloadLeft <= 0.f && Rounds < (bPistol ? 15 : GroundPawnLocal::FullRounds))
	{
		ReloadLeft = GroundPawnLocal::ReloadTime;
		ReloadStep = 0;
	}
}

void AGroundPawn::OnCrouch()
{
	bCrouchKey = !bCrouchKey;
	bPadRun = false;
}

void AGroundPawn::OnPadRun()
{
	bPadRun = true;
}

void AGroundPawn::OnNightVision()
{
	bNightVision = !bNightVision;
}

void AGroundPawn::OnStrike1()
{
	StrikeGun = 0;
	StrikeAt = GetWorld()->GetTimeSeconds();
}

void AGroundPawn::OnStrike2()
{
	StrikeGun = 1;
	StrikeAt = GetWorld()->GetTimeSeconds();
}

void AGroundPawn::OnStrike3()
{
	StrikeGun = 2;
	StrikeAt = GetWorld()->GetTimeSeconds();
}

void AGroundPawn::OnNextStrike()
{
	StrikeGun = (StrikeGun + 1) % 3;
	StrikeAt = GetWorld()->GetTimeSeconds();
}

void AGroundPawn::OnLastStrike()
{
	StrikeGun = (StrikeGun + 2) % 3;
	StrikeAt = GetWorld()->GetTimeSeconds();
}

void AGroundPawn::OnCallStrike()
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!CanAct() || !Gunner || !Hub)
	{
		return;
	}
	StrikeAt = GetWorld()->GetTimeSeconds();
	const FVector Eye = Camera->GetComponentLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GroundStrike), false, this);
	Params.AddIgnoredActor(StandIn.Get());
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Camera->GetComponentRotation().Vector() * 90000.0, ECC_Visibility, Params))
	{
		Note(TEXT("NOTHING THERE TO MARK"));
		Hub->OnUiSound.Broadcast(TEXT("dry"));
		return;
	}
	if (!HasAuthority())
	{
		ServerStrike(static_cast<uint8>(StrikeGun), Hit.ImpactPoint);
		return;
	}
	if (UGroundGame* Game = GetWorld()->GetSubsystem<UGroundGame>())
	{
		ShowAnswer(Game->AskStrike(StrikeGun, Hit.ImpactPoint), StrikeGun);
	}
}

void AGroundPawn::ShowAnswer(EStrikeAnswer Answer, int32 Gun)
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub)
	{
		return;
	}
	switch (Answer)
	{
	case EStrikeAnswer::Marked:
		Note(TEXT("TARGET MARKED FOR YOUR FRIENDS UP THERE"));
		Hub->OnUiSound.Broadcast(TEXT("click"));
		break;
	case EStrikeAnswer::OnItsWay:
		if (!HasAuthority() && Gunner)
		{
			Gunner->NoteStrike(Gun);
		}
		Note(TEXT("MARK RECEIVED, ROUNDS ON THE WAY"));
		Hub->OnUiSound.Broadcast(TEXT("click"));
		break;
	case EStrikeAnswer::DangerClose:
		Note(PadInput::Say(TEXT("DANGER CLOSE: PRESS F AGAIN TO CONFIRM"), TEXT("DANGER CLOSE: PRESS RB AGAIN TO CONFIRM")));
		Hub->OnUiSound.Broadcast(TEXT("dry"));
		break;
	case EStrikeAnswer::Busy:
		Note(TEXT("THAT GUN IS NOT READY"));
		Hub->OnUiSound.Broadcast(TEXT("dry"));
		break;
	default:
		Note(TEXT("GUNS ARE STILL LOCKED"));
		Hub->OnUiSound.Broadcast(TEXT("dry"));
		break;
	}
}

// ---- For the HUD

void AGroundPawn::Note(const FString& Words)
{
	NoteWords = Words;
	NoteAt = GetWorld()->GetTimeSeconds();
}

FGroundView AGroundPawn::GetView() const
{
	const double Now = GetWorld()->GetTimeSeconds();
	FGroundView View;
	View.Health = bDown ? 0.f : LastHealth;
	View.Rounds = Rounds;
	View.RoundsFull = bPistol ? 15 : GroundPawnLocal::FullRounds;
	View.Reload = ReloadLeft > 0.f ? 1.f - ReloadLeft / GroundPawnLocal::ReloadTime : -1.f;
	View.Spread = GetSpread();
	View.Aim = Aim;
	View.Fov = Camera->FieldOfView;
	View.StrikeGun = StrikeGun;
	View.StrikeAge = static_cast<float>(GetWorld()->GetTimeSeconds() - StrikeAt);
	View.bDown = bDown;
	View.bAboard = bAboard;
	View.bNightVision = bNightVision;
	View.bCrouched = IsCrouched();
	View.Kills = Kills;
	View.SinceHit = static_cast<float>(Now - HitAt);
	View.SinceKill = static_cast<float>(Now - KillAt);
	View.SinceHurt = static_cast<float>(Now - HurtAt);
	View.HurtFrom = HurtFrom;
	View.Suppressed = Suppressed;
	View.Note = NoteWords;
	View.NoteAge = static_cast<float>(Now - NoteAt);
	return View;
}

// ---- -GroundBot

void AGroundPawn::Snap(const TCHAR* What)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	// Boarding and going down come late: kept free for them
	const int32 Most = FCString::Strcmp(What, TEXT("aboard")) == 0 || FCString::Strcmp(What, TEXT("down")) == 0 ? 40 : 24;
	if (!bBot || Snaps >= Most || Now < SnapAt + 2.5 || FScreenshotRequest::IsScreenshotRequested())
	{
		return;
	}
	SnapAt = Now;
	FString Name = TEXT("ground");
	FParse::Value(FCommandLine::Get(), TEXT("-Tour="), Name);
	FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tour") / FString::Printf(TEXT("%s_%02d_%s.png"), *Name, ++Snaps, What)), true, false);
}

void AGroundPawn::RunBot(float Dt)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub || !Hub->Force || !Hub->Place)
	{
		return;
	}
	const FVector Eye = Camera->GetComponentLocation();
	BotLookIn -= Dt;
	BotPathIn -= Dt;
	BotStrikeIn -= Dt;
	BotFightFor -= Dt;
	if (BotLookIn <= 0.f)
	{
		BotLookIn = 0.3f;
		BotTarget = nullptr;
		TArray<AUnitBase*> Units;
		Hub->Force->GetUnits(ETeam::Hostile, Units);
		double Nearest = 12000.0;
		for (AUnitBase* Unit : Units)
		{
			const double Way = FVector::Dist(Unit->GetActorLocation(), Eye);
			if (Way < Nearest && Unit->Kind != EUnitKind::Armor)
			{
				FCollisionQueryParams Params(SCENE_QUERY_STAT(GroundBot), false, this);
				Params.AddIgnoredActor(StandIn.Get());
				FHitResult Hit;
				if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Unit->GetActorLocation() + FVector(0, 0, 110), ECC_Visibility, Params) && Hit.GetActor() == Unit)
				{
					Nearest = Way;
					BotTarget = Unit;
				}
			}
		}
	}

	FRotator Want = GetControlRotation();
	Want.Pitch = 0.0;
	if (const AUnitBase* Target = BotTarget.Get(); Target && Target->IsAlive())
	{
		BotFightFor = 1.f;
		const FVector Chest = Target->GetActorLocation() + FVector(0, 0, 120);
		Want = (Chest - Eye).Rotation();
		bWishAim = true;
		const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(GetControlRotation().Vector(), Want.Vector()), -1.0, 1.0)));
		bWishFire = Off < 0.7 && Aim > 0.9f;
		if (BotStrikeIn <= 0.f && (!HasAuthority() || FVector::Dist(Chest, Eye) > 4500.0) && Off < 0.5)
		{
			BotStrikeIn = 12.f;
			OnNextStrike();
			OnCallStrike();
		}
	}
	else if (BotFightFor <= 0.f)
	{
		if (BotPathIn <= 0.f && !Hub->ObjectivePlace.IsZero())
		{
			BotPathIn = 3.f;
			BotAt = 1;
			if (!Hub->Place->FindPath(GetFeet(), Hub->ObjectivePlace, BotPath))
			{
				BotPath.Reset();
			}
		}
		while (BotPath.IsValidIndex(BotAt) && FVector::Dist2D(BotPath[BotAt], GetFeet()) < 90.0)
		{
			++BotAt;
		}
		if (BotPath.IsValidIndex(BotAt) && FVector::Dist2D(Hub->ObjectivePlace, GetFeet()) > 250.0)
		{
			Want = FRotator(0.0, (BotPath[BotAt] - GetFeet()).Rotation().Yaw, 0.0);
			WishMove.X = FMath::Abs(FMath::FindDeltaAngleDegrees(GetControlRotation().Yaw, Want.Yaw)) < 45.0 ? 1.0 : 0.0;
			bWishSprint = FVector::Dist2D(Hub->ObjectivePlace, GetFeet()) > 9000.0;
		}
		if (Rounds < 12)
		{
			OnReload();
		}
	}
	if (AController* Driver = GetController())
	{
		Driver->SetControlRotation(FMath::RInterpTo(GetControlRotation(), Want, Dt, 9.f));
	}
}
