#include "Shared/WorldSetup.h"

#include "Engine/World.h"
#include "Gunship.h"
#include "Shared/GunshipHub.h"

AActor* WorldSetup::SpawnByName(UWorld& World, const TCHAR* Name)
{
	UClass* Class = StaticLoadClass(AActor::StaticClass(), nullptr, *FString::Printf(TEXT("/Script/Gunship.%s"), Name));
	if (!Class || Class->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogGunship, Error, TEXT("There is no class called %s, going on without it"), Name);
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = World.SpawnActor<AActor>(Class, FTransform::Identity, Params);
	if (!Actor)
	{
		UE_LOG(LogGunship, Error, TEXT("%s did not spawn"), Name);
	}
	return Actor;
}

bool WorldSetup::MakeWorld(UWorld& World, FName PlaceId)
{
	UGunshipHub* Hub = World.GetSubsystem<UGunshipHub>();
	if (Hub)
	{
		Hub->PlaceId = PlaceId;
	}
	APlaceBase* Place = Cast<APlaceBase>(SpawnByName(World, TEXT("PlaceWorld")));
	if (Place)
	{
		if (Hub && !Hub->Place)
		{
			Hub->Place = Place;
		}
		Place->LoadPlace(PlaceId);
	}
	SpawnByName(World, TEXT("SkyRig"));
	SpawnByName(World, TEXT("Effects"));
	SpawnByName(World, TEXT("SoundDirector"));
	SpawnByName(World, TEXT("UnitForce"));
	return Place != nullptr;
}
