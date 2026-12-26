#include "World/PlaceMeshComponent.h"

#include "DynamicMesh/DynamicMesh3.h"
#include "Gunship.h"
#include "PhysicsEngine/BodySetup.h"

UPlaceMeshComponent::UPlaceMeshComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Mobility = EComponentMobility::Static;
	SetCollisionProfileName(TEXT("BlockAll"));
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	bUseAsyncCooking = true;
	bEnableComplexCollision = true;
	CollisionType = ECollisionTraceFlag::CTF_UseComplexAsSimple;
	bDisableMeshUVHitResults = true;
	DrawPath = EDynamicMeshDrawPath::StaticDraw;
	TangentsType = EDynamicMeshComponentTangentsMode::NoTangents;
}

void UPlaceMeshComponent::MakeHollow()
{
	bHollow = true;
	bEnableComplexCollision = false;
	// Nothing to cook, only told to forget
	bDeferCollisionUpdates = true;
	SetCollisionProfileName(TEXT("NoCollision"));
}

void UPlaceMeshComponent::Show(UE::Geometry::FDynamicMesh3&& Mesh)
{
	SetMesh(MoveTemp(Mesh));
	if (AsyncBodySetupQueue.IsEmpty())
	{
		// Cooked on the spot
		bCooked = true;
	}
}

void UPlaceMeshComponent::FinishPhysicsAsyncCook(bool bSuccess, UBodySetup* FinishedBodySetup)
{
	Super::FinishPhysicsAsyncCook(bSuccess, FinishedBodySetup);
	if (!bSuccess && !bHollow)
	{
		// Better a short hitch than a hole in the ground
		UE_LOG(LogGunship, Warning, TEXT("Collision for %s did not cook in the background, trying again"), *GetName());
		bUseAsyncCooking = false;
		UpdateCollision(false);
		bUseAsyncCooking = true;
	}
	bCooked = true;
}
