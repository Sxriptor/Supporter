#include "Online/OnlineGame.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "Gunship.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "SocketSubsystem.h"

namespace OnlineGameLocal
{
	static const TCHAR* const Level = TEXT("/Engine/Maps/Entry");
}

UOnlineGame* UOnlineGame::Get(const UObject* Context)
{
	const UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	return Game ? Game->GetSubsystem<UOnlineGame>() : nullptr;
}

void UOnlineGame::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GEngine)
	{
		GEngine->OnNetworkFailure().AddUObject(this, &UOnlineGame::HandleNetworkFailure);
		GEngine->OnTravelFailure().AddUObject(this, &UOnlineGame::HandleTravelFailure);
	}
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UOnlineGame::HandleWorldReady);
}

void UOnlineGame::Deinitialize()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().RemoveAll(this);
		GEngine->OnTravelFailure().RemoveAll(this);
	}
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	Super::Deinitialize();
}

void UOnlineGame::Host()
{
	Problem.Reset();
	UGameplayStatics::OpenLevel(GetGameInstance(), FName(OnlineGameLocal::Level), true, TEXT("listen"));
}

void UOnlineGame::Restart()
{
	if (UWorld* World = GetWorld())
	{
		World->ServerTravel(FString(OnlineGameLocal::Level) + TEXT("?listen"));
	}
}

void UOnlineGame::Leave()
{
	Problem.Reset();
	UGameplayStatics::OpenLevel(GetGameInstance(), FName(OnlineGameLocal::Level));
}

bool UOnlineGame::Join(const FString& Address)
{
	FString Clean = Address.TrimStartAndEnd();
	// It becomes part of a travel address: nothing but a host and a port may be in it
	bool bGood = !Clean.IsEmpty() && Clean.Len() <= 64;
	for (const TCHAR Letter : Clean)
	{
		bGood &= FChar::IsAlnum(Letter) || Letter == TEXT('.') || Letter == TEXT(':') || Letter == TEXT('-') || Letter == TEXT('[') || Letter == TEXT(']');
	}
	UWorld* World = GetWorld();
	if (!bGood || !World || !GEngine)
	{
		Problem = TEXT("THAT IS NOT AN ADDRESS");
		return false;
	}
	Problem.Reset();
	bJoining = true;
	GEngine->SetClientTravel(World, *Clean, TRAVEL_Absolute);
	return true;
}

void UOnlineGame::CancelJoin()
{
	if (bJoining && GEngine && GetWorld())
	{
		bJoining = false;
		GEngine->CancelPending(GetWorld());
	}
}

bool UOnlineGame::IsHosting() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() == NM_ListenServer;
}

int32 UOnlineGame::CountGuests() const
{
	const UWorld* World = GetWorld();
	const AGameModeBase* Mode = World ? World->GetAuthGameMode() : nullptr;
	return Mode ? FMath::Max(const_cast<AGameModeBase*>(Mode)->GetNumPlayers() - 1, 0) : 0;
}

FString UOnlineGame::GetHomeAddress() const
{
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	bool bAll = false;
	return Sockets ? Sockets->GetLocalHostAddr(*GLog, bAll)->ToString(false) : FString();
}

void UOnlineGame::HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type What, const FString& Text)
{
	UE_LOG(LogGunship, Warning, TEXT("Network: %s, %s"), ENetworkFailure::ToString(What), *Text);
	const bool bNoPort = What == ENetworkFailure::NetDriverListenFailure || What == ENetworkFailure::NetDriverCreateFailure;
	if (IsHosting() && !bNoPort)
	{
		// A guest who dropped out does not end the game
		return;
	}
	const bool bWasJoining = bJoining;
	bJoining = false;
	switch (What)
	{
	case ENetworkFailure::NetDriverListenFailure:
	case ENetworkFailure::NetDriverCreateFailure:
		Problem = FString::Printf(TEXT("PORT %d IS IN USE ON THIS PC"), Port);
		break;
	case ENetworkFailure::OutdatedClient:
	case ENetworkFailure::OutdatedServer:
		Problem = TEXT("YOU HAVE DIFFERENT VERSIONS OF THE GAME");
		break;
	case ENetworkFailure::PendingConnectionFailure:
		Problem = Text.IsEmpty() ? TEXT("THE HOST SAID NO") : Text.ToUpper();
		break;
	default:
		Problem = bWasJoining ? TEXT("NO ANSWER FROM THAT ADDRESS") : TEXT("THE CONNECTION TO THE HOST IS GONE");
		break;
	}
}

void UOnlineGame::HandleTravelFailure(UWorld* World, ETravelFailure::Type What, const FString& Text)
{
	UE_LOG(LogGunship, Warning, TEXT("Travel: %s, %s"), ETravelFailure::ToString(What), *Text);
	bJoining = false;
	if (Problem.IsEmpty())
	{
		Problem = TEXT("COULD NOT GET THERE");
	}
}

void UOnlineGame::HandleWorldReady(UWorld* World)
{
	if (World && World->GetGameInstance() == GetGameInstance())
	{
		bJoining = false;
		const ENetMode Mode = World->GetNetMode();
		UE_LOG(LogGunship, Log, TEXT("Online: %s"), Mode == NM_Client ? TEXT("guest") : Mode == NM_ListenServer ? TEXT("host") : TEXT("alone"));
	}
}
