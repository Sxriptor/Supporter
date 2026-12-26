#pragma once

#include "CoreMinimal.h"
#include "Components/DynamicMeshComponent.h"
#include "PlaceMeshComponent.generated.h"

/** A fixed piece of the place. Shots and feet hit exactly the triangles one sees. */
UCLASS(NotBlueprintable, Transient)
class UPlaceMeshComponent : public UDynamicMeshComponent
{
	GENERATED_BODY()

public:
	UPlaceMeshComponent(const FObjectInitializer& ObjectInitializer);

	/** Before registering: only to look at. */
	void MakeHollow();
	/** After registering. Shows the mesh now, its collision follows a moment later. The old collision stays until then. */
	void Show(UE::Geometry::FDynamicMesh3&& Mesh);
	bool IsCollisionReady() const { return bHollow || bCooked; }

protected:
	virtual void FinishPhysicsAsyncCook(bool bSuccess, UBodySetup* FinishedBodySetup) override;

private:
	bool bCooked = false;
	bool bHollow = false;
};
