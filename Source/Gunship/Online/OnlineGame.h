#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OnlineGame.generated.h"

class UNetDriver;

/**
 * Playing together by address: one hosts and lets UDP port 7777 through the router, the others type the address in.
 * Lives as long as the game, so it can still say in the menu why the last game ended.
 */
UCLASS()
class UOnlineGame : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 Port = 7777;
	static constexpr int32 MaxPlayers = 4;

	static UOnlineGame* Get(const UObject* Context);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Opens the level again so that others can come in. */
	void Host();
	/** The same with everybody who is here. */
	void Restart();
	/** Ends hosting or leaves somebody else's game. */
	void Leave();
	/** "1.2.3.4", with ":port" if it is another one. False if that is no address. */
	bool Join(const FString& Address);
	void CancelJoin();
	bool IsJoining() const { return bJoining; }

	bool IsHosting() const;
	/** Without the host. */
	int32 CountGuests() const;
	/** The address in the home network. */
	FString GetHomeAddress() const;

	/** Why it did not work, empty if it did. For the menu. */
	FString Problem;

private:
	void HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type What, const FString& Text);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type What, const FString& Text);
	void HandleWorldReady(UWorld* World);

	bool bJoining = false;
};
