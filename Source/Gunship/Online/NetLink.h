#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Info.h"
#include "Shared/GunshipTypes.h"
#include "NetLink.generated.h"

class APlaneBase;
class UGunshipHub;

/** What the mission says, for the display of a guest. */
USTRUCT()
struct FNetMission
{
	GENERATED_BODY()

	UPROPERTY() EMissionPhase Phase = EMissionPhase::Loading;
	UPROPERTY() uint8 SquadAlive = 0;
	UPROPERTY() uint8 SquadTotal = 0;
	UPROPERTY() uint16 Seconds = 0;
	UPROPERTY() int32 Kills = 0;
	UPROPERTY() int32 VehicleKills = 0;
	UPROPERTY() int32 Score = 0;
	UPROPERTY() FString Objective;
	UPROPERTY() FString EndReason;
	UPROPERTY() FVector_NetQuantize ObjectivePlace = FVector::ZeroVector;
};

USTRUCT()
struct FNetHouse
{
	GENERATED_BODY()

	UPROPERTY() uint16 Index = 0;
	UPROPERTY() uint8 Damage = 0;
};

USTRUCT()
struct FNetBlast
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize At = FVector::ZeroVector;
	UPROPERTY() uint16 Radius = 0;
	UPROPERTY() uint16 Damage = 0;
	UPROPERTY() EGunWeapon Weapon = EGunWeapon::Gun25;
	UPROPERTY() ETeam Team = ETeam::Friendly;
};

USTRUCT()
struct FNetShot
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize To = FVector::ZeroVector;
	UPROPERTY() ETeam Team = ETeam::Friendly;
	/** A player, or -1. */
	UPROPERTY() int32 Shooter = INDEX_NONE;
};

USTRUCT()
struct FNetRound
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize To = FVector::ZeroVector;
	UPROPERTY() EGunWeapon Weapon = EGunWeapon::Gun25;
	UPROPERTY() bool bBurstAtTo = false;
	UPROPERTY() int32 Shooter = 0;
};

/** Small things that come in crowds. It does not matter if some of them get lost. */
USTRUCT()
struct FNetCrowd
{
	GENERATED_BODY()

	UPROPERTY() TArray<FNetBlast> Blasts;
	UPROPERTY() TArray<FNetShot> Shots;
	UPROPERTY() TArray<FNetRound> Rounds;
};

USTRUCT()
struct FNetTank
{
	GENERATED_BODY()

	UPROPERTY() int32 Id = 0;
	UPROPERTY() uint8 Stage = 1;
	UPROPERTY() float Radius = 0.f;
	UPROPERTY() float Height = 0.f;
	UPROPERTY() FVector_NetQuantize Middle = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize Leak = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantizeNormal Out = FVector::UpVector;
};

/**
 * The wire between the host's hub and the hubs of the guests. The host's game does not know about it: this listens to the hub and
 * sends what happens. On a guest's machine it builds the same place and tells the hub there, so that effects, sounds and display just work.
 */
UCLASS()
class ANetLink : public AInfo
{
	GENERATED_BODY()

public:
	ANetLink();

	/** Host, right after the spawn. */
	void Setup(FName InPlaceId, bool bInNight, bool bInZombies);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

private:
	//~ Host
	void Listen(UGunshipHub& Hub);
	void ShareMission(const UGunshipHub& Hub);
	void HandleBlast(const FBlast& Blast);
	void HandleGroundShot(const FVector& From, const FVector& To, ETeam Team);
	void HandleRound(const FGunRound& Round);
	void HandleHouse(int32 Index, uint8 Damage);
	void HandleTank(const FTankHurt& Hurt);
	void HandleRocket(const FVector& From, const FVector& To, float Speed);
	void HandleMissile(const FVector& From);
	void HandleSquadMissile(const FVector& From, APlaneBase* Prey);
	void HandleRadio(FName Line);
	void HandlePickup(bool bLeft);
	void HandleMark(const FVector& Where);
	void HandleSay(const FText& Speaker, const FText& Words, float Seconds);

	//~ Guest
	void ShowMission(UGunshipHub& Hub, float DeltaSeconds);
	void ShowHouses(UGunshipHub& Hub);
	void ShowBlast(const FNetBlast& Blast);
	void Tour(const UGunshipHub& Hub, float DeltaSeconds);
	/** The hub, but only on a guest's machine with a place that is ready. */
	UGunshipHub* GuestHub() const;

	UFUNCTION(NetMulticast, Unreliable) void SendCrowd(const FNetCrowd& Crowd);
	UFUNCTION(NetMulticast, Reliable) void SendBlast(const FNetBlast& Blast);
	UFUNCTION(NetMulticast, Reliable) void SendTank(const FNetTank& Tank);
	UFUNCTION(NetMulticast, Reliable) void SendRocket(FVector_NetQuantize From, FVector_NetQuantize To, float Speed);
	UFUNCTION(NetMulticast, Reliable) void SendMissile(FVector_NetQuantize From, APlaneBase* Prey, FVector_NetQuantize PreyAt);
	UFUNCTION(NetMulticast, Reliable) void SendSquadMissile(FVector_NetQuantize From, APlaneBase* Prey, FVector_NetQuantize PreyAt);
	UFUNCTION(NetMulticast, Reliable) void SendRadio(FName Line);
	UFUNCTION(NetMulticast, Reliable) void SendPickup(bool bLeft);
	UFUNCTION(NetMulticast, Reliable) void SendMark(FVector_NetQuantize Where);
	UFUNCTION(NetMulticast, Reliable) void SendSay(const FString& Speaker, const FString& Words, float Seconds);
	UFUNCTION() void OnRep_Houses() { bHousesChanged = true; }

	UPROPERTY(Replicated) FName PlaceId;
	UPROPERTY(Replicated) bool bNight = true;
	UPROPERTY(Replicated) bool bZombies = false;
	UPROPERTY(Replicated) FNetMission Mission;
	/** Every house that is not whole, so that somebody who comes late sees them too. */
	UPROPERTY(ReplicatedUsing = OnRep_Houses) TArray<FNetHouse> Houses;

	/** Where each house is in Houses. */
	TMap<int32, int32> HouseSlots;
	FNetCrowd Waiting;
	float SendIn = 0.f;
	/** Guest: the host's own town is still on its way. */
	bool bWaitsForPlace = false;
	bool bHousesChanged = false;
	bool bHousesKnown = false;

	//~ -Tour on a guest
	FString TourName;
	float TourEvery = 10.f;
	float TourTime = 0.f;
	int32 TourShots = 0;
	int32 TourFrames = 0;
	int32 GotCrowds = 0;
	int32 GotBlasts = 0;
};
