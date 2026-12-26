#include "Shared/GunshipHub.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

UGunshipHub* UGunshipHub::Get(const UObject* Context)
{
	UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UGunshipHub>() : nullptr;
}

bool UGunshipHub::IsOnFoot(const UObject* Context)
{
	const UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	return Pawn && !Pawn->IsA<APlaneBase>();
}

bool UGunshipHub::IsGuest(const UObject* Context)
{
	const UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
	return World && World->GetNetMode() == NM_Client;
}

void UGunshipHub::Mark(const FVector& Where)
{
	MarkPlace = Where;
	MarkAt = GetWorld()->GetTimeSeconds();
	OnMark.Broadcast(Where);
}

void UGunshipHub::Say(const FText& Speaker, const FText& Words, float Seconds)
{
	OnCaption.Broadcast(Speaker, Words, Seconds);
	OnSay.Broadcast(Speaker, Words, Seconds);
}

void UGunshipHub::SetPhase(EMissionPhase New)
{
	if (Phase != New)
	{
		Phase = New;
		OnPhase.Broadcast(New);
	}
}
