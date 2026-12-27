#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Ground/GroundSounds.h"
#include "Shared/GunshipBases.h"
#include "VanPassenger.generated.h"

class AVanUnit;
class SPassengerHud;
class UCameraComponent;
class UStaticMeshComponent;

/** A friend in the van: has the map, looks round, and shoots out of a window, the back doors or the roof hatch. Lives on the host and on that friend's PC. */
UCLASS()
class AVanPassenger : public APlaneBase
{
	GENERATED_BODY()

public:
	static constexpr int32 Seats = 3;
	static constexpr int32 FullRounds = 30;

	AVanPassenger();
	/** Host: gives this guest a free seat, if there is a van that drives and has one. */
	static bool SeatIn(APlayerController& Guest);
	/** Host: rode in a van that is no more, and waits for a soldier to be. */
	static bool IsWaiting(const APawn* Pawn);
	/** Host */
	void GetOut();
	bool IsOut() const { return bOut; }

	/**
	 * Host: one round of this guest. Here it is decided what counts: From and To as the guest saw them, whom it struck (null: nobody), and where.
	 * Everything the guest fires comes through here.
	 */
	void TakeRound(const FVector& From, const FVector& To, AUnitBase* Struck, bool bHead);

	const AVanUnit* GetVan() const { return Van; }
	int32 GetRounds() const { return Rounds; }
	/** 0 to 1 while loading, else below 0. */
	float GetLoading() const { return LoadLeft > 0.f ? 1.f - LoadLeft / 2.2f : -1.f; }
	/** The barrel would go through the van. */
	bool CanAim() const;
	float SinceHit() const;
	float SinceKill() const;
	int32 GetKills() const { return Kills; }
	int32 GetSeat() const { return Seat; }
	bool AreKeysShown() const { return bKeys || Ridden < 20.f; }
	FString GetSaid() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual FSensorView GetView() const override;
	virtual void SetVision(EVision Vision) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION(Server, Reliable) void ServerRound(FVector_NetQuantize From, FVector_NetQuantize To, AUnitBase* Struck, bool bHead);
	UFUNCTION(Server, Unreliable) void ServerLook(uint16 Yaw);
	UFUNCTION(Client, Reliable) void ClientKill();
	void BeginHere();
	void Controls(APlayerController& Player, float Dt);
	void Auto(float Dt);
	void Shoot(float Dt);
	void FireRound();
	void MoveView(float Dt);
	void Caption(const FText& Speaker, const FText& Words, float Seconds);

	UPROPERTY() TObjectPtr<UCameraComponent> Lens;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Cab;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Gun;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hands[2];
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Flash;
	/** For the others. */
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Figure;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> FigureArms;
	UPROPERTY(Replicated) TObjectPtr<AVanUnit> Van;
	UPROPERTY(Replicated) uint8 Seat = 0;
	UPROPERTY(Replicated) uint16 SentYaw = 0;
	UPROPERTY(Replicated) bool bOut = false;
	TSharedPtr<SPassengerHud> Hud;
	FGroundSounds Sounds;
	EVision Shown = EVision::Day;
	/** From the nose of the van. */
	FRotator Head = FRotator::ZeroRotator;
	FString Said;
	double SaidUntil = 0.0;
	double HitAt = -100.0;
	double KillAt = -100.0;
	int32 Rounds = FullRounds;
	int32 Kills = 0;
	int32 Fired = 0;
	float LoadLeft = 0.f;
	float ShotIn = 0.f;
	float FlashLeft = 0.f;
	float Kick = 0.f;
	float LeanOut = 0.f;
	float LookIn = 0.f;
	float Ridden = 0.f;
	/** Host: rounds that may still come, so that nobody fires a thousand a second. */
	float Allowance = 10.f;
	bool bFire = false;
	bool bAim = false;
	bool bKeys = false;
	bool bBegun = false;
};
