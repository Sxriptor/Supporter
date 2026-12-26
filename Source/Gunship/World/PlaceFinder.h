#pragma once

#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "World/PlaceMaker.h"
#include "PlaceFinder.generated.h"

/**
 * Towns made from an address. They live in the player's own folder and never in the folder of the game, which people give to friends.
 * Their ids look like my_1a2b3c4d and say nothing about where they are.
 */
namespace PlaceFiles
{
	bool IsMine(FName Id);
	/** Where the file of any place is, also of one that came from a host. */
	FString GetFile(FName Id);
	/** All that this player made, newest first. */
	TArray<FName> GetMine();
	void DeleteMine();
	/** Reads only the head of the file. */
	bool GetTitle(FName Id, FString& OutName, FString& OutBiome);
	/** "OPERATION SILVER LANTERN": always the same for the same place. */
	FString GetOperation(FName Id);
}

/** Address in, town out: asks OpenStreetMap where it is and what stands there, then builds the file. One at a time. */
UCLASS()
class UPlaceFinder : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UPlaceFinder* Get(const UObject* Context);
	virtual void Deinitialize() override;

	void Find(const FString& Address);
	void Cancel();
	bool IsBusy() const { return bBusy; }
	/** What it does now, or what went wrong. */
	const FString& GetStatus() const { return Status; }
	/** 0 to 1 */
	float GetPart() const;
	/** The new place is ready to be loaded. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnFound, FName);
	FOnFound OnFound;

	//~ Online: the host's own town goes to the guests as it is
	static constexpr int32 PartSize = 1000;
	/** Host: empty if there is no such file. */
	const TArray<uint8>& GetPacked(FName Id);
	/** Guest: part Index of a file of Total bytes. */
	void TakePart(FName Id, int32 Index, int32 Total, const TArray<uint8>& Bytes);
	bool HasGiven(FName Id) const { return Given == Id; }
	/** Guest: the first part that is still to come. */
	int32 GetWanted(FName Id) const { return Incoming == Id ? GotParts : 0; }
	int32 GetPercent() const { return IncomingTotal > 0 ? FMath::Min(100, static_cast<int32>(static_cast<int64>(Packed.Num()) * 100 / IncomingTotal)) : 0; }

private:
	void Ask(const FString& Url, const FString& Form, float Timeout, TFunction<void(FHttpResponsePtr)> Then);
	void ReadAddress(const FString& Text);
	void AskMap();
	void AskTiles();
	void Build();
	void Fail(const FString& Why);

	bool bBusy = false;
	FString Status;
	/** Answers to an older question are thrown away. */
	int32 Turn = 0;
	int32 Server = 0;
	TArray<FHttpRequestPtr> Requests;
	FPlaceOrder Order;
	TArray<FIntVector> Wanted;
	int32 Asked = 0;
	int32 Steps = 0;

	FName PackedId;
	TArray<uint8> Packed;
	FName Incoming;
	int32 IncomingTotal = 0;
	int32 GotParts = 0;
	FName Given;
};
