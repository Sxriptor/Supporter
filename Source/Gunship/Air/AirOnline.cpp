// The online half of the aircraft. Whoever flies one flies it on their own PC, so it never feels late. The host believes where it is,
// decides what is hit and passes it on to everybody else, who see it glide between the reports.
#include "Air/AirFlight.h"

#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Gunship.h"
#include "Net/UnrealNetwork.h"
#include "Plane/GunshipPawn.h"
#include "Plane/GunshipShells.h"
#include "Shared/LowPoly.h"

namespace AirOnlineLocal
{
	/** Seconds between reports of a guest to the host. */
	static constexpr float ReportGap = 0.04f;
	/** Farther out than anybody can fly: a report from there is wrong. */
	static constexpr double Edge = 400000.0;
	static constexpr double RocketSpeed = 72000.0;

	static bool IsGood(const FVector& Where)
	{
		return !Where.ContainsNaN() && Where.GetAbsMax() < Edge;
	}
}

void AAirFlight::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AAirFlight, bHostile, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AAirFlight, bJet, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AAirFlight, State, COND_SkipOwner);
	DOREPLIFETIME(AAirFlight, SentHull);
}

void AAirFlight::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
	{
		// The host calls Launch, here it just appears
		Dress();
		bOutside = true;
		Camera();
		Display.Hull = SentHull;
		OnRep_State();
	}
}

bool AAirFlight::IsForGuest() const
{
	const APlayerController* Player = HasAuthority() ? Cast<APlayerController>(GetController()) : nullptr;
	return Player && !Player->IsLocalController();
}

int32 AAirFlight::GetPlayerNumber() const
{
	const APlayerState* Mine = GetPlayerState();
	return Mine ? Mine->GetPlayerId() : INDEX_NONE;
}

// ---- Where it is

FAirState AAirFlight::Report() const
{
	FAirState Out;
	Out.At = GetActorLocation();
	Out.Motion = Motion;
	Out.Turn = GetActorRotation();
	Out.Flags = (Burn > 0.f ? 1 : 0) | (EnginePower > 1.12 ? 2 : 0);
	return Out;
}

void AAirFlight::Share(float Dt)
{
	if (HasAuthority())
	{
		State = Report();
		return;
	}
	ReportIn -= Dt;
	if (ReportIn > 0.f)
	{
		return;
	}
	ReportIn = AirOnlineLocal::ReportGap;
	ServerFly(Report());
	if (!ToSend.IsEmpty())
	{
		ServerGun(ToSend);
		ToSend.Reset();
	}
}

void AAirFlight::ServerFly_Implementation(const FAirState& New)
{
	if (IsForGuest() && AirOnlineLocal::IsGood(New.At) && !New.Motion.ContainsNaN() && !New.Turn.ContainsNaN())
	{
		State = New;
		OnRep_State();
	}
}

void AAirFlight::OnRep_State()
{
	// The first one comes before there is a pilot, and says nothing new
	if (State.At.IsZero())
	{
		return;
	}
	ReportedAt = State.At;
	Motion = State.Motion;
	EnginePower = (State.Flags & 2) ? 1.65 : 0.5;
	if (!(State.Flags & 1))
	{
		Burn = FMath::Min(Burn, 0.f);
	}
	else if (Burn <= 0.f)
	{
		Burn = 3.f;
	}
	if (!bReported || FVector::Dist(GetActorLocation(), ReportedAt) > 15000.0)
	{
		bReported = true;
		SetActorLocationAndRotation(ReportedAt, State.Turn);
	}
}

void AAirFlight::Follow(float Dt)
{
	Burn -= Dt;
	if (!bReported)
	{
		return;
	}
	// On along its way, and the error away softly
	ReportedAt += Motion * Dt;
	FVector At = GetActorLocation() + Motion * Dt;
	At += (ReportedAt - At) * FMath::Min(1.0, Dt * 7.0);
	const FQuat Turn = FQuat::Slerp(GetActorQuat(), State.Turn.Quaternion(), FMath::Min(1.f, Dt * 11.f));
	SetActorLocationAndRotation(At, Turn);
	Display.PlaneHeading = static_cast<float>(Turn.Rotator().Yaw);
	if (HasAuthority())
	{
		// The others get it as fresh as we have it
		State.At = ReportedAt;
	}
}

void AAirFlight::OnRep_Hull()
{
	Display.Hull = SentHull;
}

// ---- Flares

void AAirFlight::ServerFlare_Implementation()
{
	if (IsForGuest())
	{
		Burn = 3.f;
	}
}

// ---- The gun

void AAirFlight::FireGun(const FVector& From, const FVector& To, bool bHit, AAirFlight* Struck, UGunshipHub& H)
{
	H.Shooter = GetPlayerNumber();
	H.OnGroundShot.Broadcast(From, To, ETeam::Friendly);
	H.Shooter = INDEX_NONE;
	if (HasAuthority())
	{
		if (bHit)
		{
			FBlast Burst;
			Burst.Location = To;
			Burst.Radius = 300;
			Burst.Damage = 40;
			H.Explode(Burst);
		}
		return;
	}
	if (ToSend.Num() < 6)
	{
		FAirShot& Shot = ToSend.AddDefaulted_GetRef();
		Shot.From = From;
		Shot.bHit = bHit;
		Shot.Struck = Struck;
		// The host has a fast aircraft somewhere else by now: say where on it
		Shot.To = Struck ? Struck->GetActorTransform().InverseTransformPosition(To) : To;
	}
}

void AAirFlight::ServerGun_Implementation(const TArray<FAirShot>& Shots)
{
	UGunshipHub* H = UGunshipHub::Get(this);
	if (!H || H->Phase != EMissionPhase::Playing || !IsForGuest() || Display.Hull <= 0)
	{
		return;
	}
	for (int32 Index = 0; Index < FMath::Min(Shots.Num(), 6); ++Index)
	{
		const FAirShot& Shot = Shots[Index];
		if (AirOnlineLocal::IsGood(Shot.From) && AirOnlineLocal::IsGood(Shot.To))
		{
			const FVector To = IsValid(Shot.Struck) ? Shot.Struck->GetActorTransform().TransformPosition(Shot.To) : FVector(Shot.To);
			FireGun(Shot.From, To, Shot.bHit, nullptr, *H);
		}
	}
}

// ---- Rockets and missiles

void AAirFlight::FireRocket(const FVector& From, const FVector& Velocity, AAirFlight* Target)
{
	AddRocket(From, Velocity, Target, 0.f);
	if (HasAuthority())
	{
		SendRocket(From, Velocity, Target);
	}
	else
	{
		ServerRocket(From, Velocity, Target);
	}
}

void AAirFlight::AddRocket(const FVector& From, const FVector& Velocity, AAirFlight* Target, float Head)
{
	FRound Round(From, Velocity);
	Round.HeatTarget = Target;
	Round.bGuided = Target != nullptr;
	Round.Head = Head;
	Flying.Add(Round);
}

void AAirFlight::ServerRocket_Implementation(FVector_NetQuantize From, FVector_NetQuantize Velocity, AAirFlight* Target)
{
	const UGunshipHub* H = UGunshipHub::Get(this);
	if (!H || H->Phase != EMissionPhase::Playing || !IsForGuest() || Display.Hull <= 0
		|| !AirOnlineLocal::IsGood(From) || Velocity.ContainsNaN() || Flying.Num() >= 24)
	{
		return;
	}
	const FVector Clean = Velocity.GetClampedToMaxSize(AirOnlineLocal::RocketSpeed);
	// It left over there a while ago: catch up, so that the flash is on time on their screen
	const APlayerState* Mine = GetPlayerState();
	AddRocket(From, Clean, Target, Mine ? FMath::Clamp(Mine->GetPingInMilliseconds() * 0.001f, 0.f, 0.35f) : 0.f);
	SendRocket(From, Clean, Target);
}

void AAirFlight::SendRocket_Implementation(FVector_NetQuantize From, FVector_NetQuantize Velocity, AAirFlight* Target)
{
	// The host and the one who fired have it already
	if (!HasAuthority() && !bLocalSeat)
	{
		AddRocket(From, Velocity, Target, 0.f);
	}
}

void AAirFlight::StepRockets(float Dt, UGunshipHub& H)
{
	const FCollisionQueryParams Query(TEXT("AirRocket"), false, this);
	TArray<FBlast, TInlineAllocator<4>> Blasts;
	RocketPlaces.Reset();
	for (int32 K = Flying.Num() - 1; K >= 0; --K)
	{
		FRound& Shot = Flying[K];
		const float Time = Dt + Shot.Head;
		Shot.Head = 0;
		if (Shot.HeatTarget.IsValid())
		{
			const AAirFlight* T = Shot.HeatTarget.Get();
			if (T->AreFlaresOut()) Shot.HeatTarget.Reset();
			else Shot.Velocity = (T->GetActorLocation() - Shot.At).GetSafeNormal() * AirOnlineLocal::RocketSpeed;
		}
		const FVector Next = Shot.At + Shot.Velocity * Time;
		FHitResult Hit;
		const bool Found = GetWorld()->LineTraceSingleByChannel(Hit, Shot.At, Next, ECC_Visibility, Query);
		if (Found && HasAuthority())
		{
			FBlast& B = Blasts.AddDefaulted_GetRef();
			B.Location = Hit.ImpactPoint;
			B.Radius = Shot.bGuided ? 900 : 500;
			B.Damage = Shot.bGuided ? 285 : 80;
			B.Weapon = EGunWeapon::Gun40;
		}
		Shot.At = Next;
		Shot.Life -= Time;
		if (Found || Shot.Life <= 0)
		{
			Flying.RemoveAtSwap(K);
			continue;
		}
		// A streak of light, long enough to see from the gunship
		RocketPlaces.Add(FTransform(Shot.Velocity.ToOrientationQuat(), Shot.At, FVector(18.0, 0.45, 0.45)));
	}
	if (!RocketPlaces.IsEmpty() || RocketGlow->GetInstanceCount() > 0)
	{
		RocketGlow->ClearInstances();
		RocketGlow->AddInstances(RocketPlaces, false, true);
	}
	// Last: whoever hears of a blast may destroy things
	for (const FBlast& B : Blasts)
	{
		H.Explode(B);
	}
}

// ---- What the gunships fire, seen from here

void AAirFlight::ShowRound(const FGunRound& Round)
{
	if (!FriendShells)
	{
		FriendGlow = NewObject<UInstancedStaticMeshComponent>(this);
		FriendGlow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FriendGlow->SetCanEverAffectNavigation(false);
		FriendGlow->CastShadow = false;
		FriendGlow->RegisterComponent();
		FriendShells = NewObject<UGunshipShells>(this);
		FriendShells->RegisterComponent();
		FriendShells->Setup(FriendGlow);
	}
	FriendShells->Fire(AGunshipPawn::MakeShell(Round));
}

void AAirFlight::StepFriendShells(float Dt)
{
	if (FriendShells)
	{
		FriendShells->Step(Dt, GetActorLocation(), 1.f);
	}
}
