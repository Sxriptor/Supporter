#include "Shared/GunshipHub.h"

#include "Engine/World.h"

UGunshipHub* UGunshipHub::Get(const UObject* Context)
{
	UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UGunshipHub>() : nullptr;
}

void UGunshipHub::SetPhase(EMissionPhase New)
{
	if (Phase != New)
	{
		Phase = New;
		OnPhase.Broadcast(New);
	}
}
