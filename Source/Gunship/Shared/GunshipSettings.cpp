#include "Shared/GunshipSettings.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"

UGunshipSettings* UGunshipSettings::Get(const UObject* Context)
{
	const UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
	const UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	return Instance ? Instance->GetSubsystem<UGunshipSettings>() : nullptr;
}
