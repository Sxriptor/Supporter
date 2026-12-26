#pragma once

#include "CoreMinimal.h"
#include "DynamicMesh/DynamicMesh3.h"

class UDynamicMeshComponent;
class UMaterialInterface;
class UPrimitiveComponent;
class UStaticMesh;

/**
 * Makes flat shaded models from coloured triangles, for M_LowPoly. Colours are linear.
 * Alpha is glow: 1 (the default) is none, 0 is the brightest. Lit windows and lamps use about 0.7.
 */
class FLowPoly
{
public:
	/** Everything added from now on is placed by this. */
	FTransform At = FTransform::Identity;

	/** Seen from outside the corners go counter-clockwise: the normal is (B - A) x (C - A). */
	void AddTri(const FVector& A, const FVector& B, const FVector& C, const FLinearColor& Color);
	void AddQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FLinearColor& Color);
	/** Around the middle. */
	void AddBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Turn = FRotator::ZeroRotator);
	/** Tapered bar: a cone if one radius is 0. Closed at both ends. */
	void AddBar(const FVector& From, const FVector& To, double RadiusFrom, double RadiusTo, const FLinearColor& Color, int32 Sides = 6);
	/** Chunky ball. Jitter 0 to 0.4 makes a rock or a tree top. */
	void AddBall(const FVector& Center, const FVector& Radii, const FLinearColor& Color, double Jitter = 0.0, int32 Seed = 0);

	//~ Round and smooth, for the noodle people. Everything above stays flat
	/** Corners with normals of their own. The order of the corners does not matter. */
	void AddSmoothTri(const FVector& A, const FVector& B, const FVector& C, const FVector& NormalA, const FVector& NormalB, const FVector& NormalC, const FLinearColor& Color);
	void AddEgg(const FVector& Center, const FVector& Radii, const FLinearColor& Color, const FRotator& Turn = FRotator::ZeroRotator, int32 Sides = 14);
	/** A bent tube with round ends through these points. One radius for each of them. */
	void AddNoodle(TConstArrayView<FVector> Way, TConstArrayView<double> Radii, const FLinearColor& Color, int32 Sides = 12);

	int32 NumTriangles() const { return Colors.Num(); }
	/** Three for each triangle. */
	const TArray<FVector>& GetPoints() const { return Points; }
	const TArray<FLinearColor>& GetColors() const { return Colors; }

	UE::Geometry::FDynamicMesh3 MakeDynamic() const;
	/** For things that never change shape and are drawn often. No collision. */
	UStaticMesh* MakeStatic(FName Name) const;

private:
	TArray<FVector> Points;
	/** One for each point. Zero: flat, from the triangle. */
	TArray<FVector> Bends;
	TArray<FLinearColor> Colors;
};

namespace LowPoly
{
	/** /Game/Gunship/Materials/M_LowPoly, vertex colours. Works with instances too. */
	UMaterialInterface* GetMaterial();
	/** Any other material in /Game/Gunship/Materials. Null, with one warning, if there is none. */
	UMaterialInterface* FindMaterial(FName Name);
	/** Built once for each name, then shared by everybody. */
	UStaticMesh* GetMesh(FName Name, TFunctionRef<void(FLowPoly&)> Build);
	/** Material, colour space and flat shading for a component that shows MakeDynamic(). */
	void Prepare(UDynamicMeshComponent& Component);
}

namespace Heat
{
	/** How hot it looks in thermal: 0 is like the ground, 1 is an engine or a muzzle. People are about 0.8. Cheap to call again. */
	void Set(UPrimitiveComponent* Component, float Heat);
}
