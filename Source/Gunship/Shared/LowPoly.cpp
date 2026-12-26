#include "Shared/LowPoly.h"

#include "Components/DynamicMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/StaticMesh.h"
#include "Gunship.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "UObject/SoftObjectPath.h"

void FLowPoly::AddTri(const FVector& A, const FVector& B, const FVector& C, const FLinearColor& Color)
{
	const bool bMirrored = At.GetDeterminant() < 0.0;
	Points.Add(At.TransformPosition(A));
	Points.Add(At.TransformPosition(bMirrored ? C : B));
	Points.Add(At.TransformPosition(bMirrored ? B : C));
	Bends.AddZeroed(3);
	Colors.Add(Color);
}

void FLowPoly::AddSmoothTri(const FVector& A, const FVector& B, const FVector& C, const FVector& NormalA, const FVector& NormalB, const FVector& NormalC, const FLinearColor& Color)
{
	const FVector Scale = At.GetScale3D();
	const auto Bend = [&](const FVector& Normal) { return At.GetRotation().RotateVector(Normal / Scale).GetSafeNormal(); };
	const FVector P0 = At.TransformPosition(A), P1 = At.TransformPosition(B), P2 = At.TransformPosition(C);
	const FVector N0 = Bend(NormalA), N1 = Bend(NormalB), N2 = Bend(NormalC);
	const bool bOut = FVector::DotProduct(FVector::CrossProduct(P1 - P0, P2 - P0), N0 + N1 + N2) >= 0.0;
	Points.Append({P0, bOut ? P1 : P2, bOut ? P2 : P1});
	Bends.Append({N0, bOut ? N1 : N2, bOut ? N2 : N1});
	Colors.Add(Color);
}

void FLowPoly::AddEgg(const FVector& Center, const FVector& Radii, const FLinearColor& Color, const FRotator& Turn, int32 Sides)
{
	const int32 Rings = FMath::Max(Sides / 2, 3);
	const auto Unit = [&](int32 Ring, int32 Side)
	{
		double SinUp, CosUp, SinRound, CosRound;
		FMath::SinCos(&SinUp, &CosUp, UE_DOUBLE_PI * Ring / Rings);
		FMath::SinCos(&SinRound, &CosRound, UE_DOUBLE_TWO_PI * (Side % Sides) / Sides);
		return FVector(SinUp * CosRound, SinUp * SinRound, CosUp);
	};
	const auto Place = [&](const FVector& Way) { return Center + Turn.RotateVector(Way * Radii); };
	const auto Normal = [&](const FVector& Way) { return Turn.RotateVector((Way / Radii).GetSafeNormal()); };
	for (int32 Ring = 0; Ring < Rings; ++Ring)
	{
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			const FVector A = Unit(Ring, Side), B = Unit(Ring + 1, Side), C = Unit(Ring + 1, Side + 1), D = Unit(Ring, Side + 1);
			if (Ring < Rings - 1)
			{
				AddSmoothTri(Place(A), Place(B), Place(C), Normal(A), Normal(B), Normal(C), Color);
			}
			if (Ring > 0)
			{
				AddSmoothTri(Place(A), Place(C), Place(D), Normal(A), Normal(C), Normal(D), Color);
			}
		}
	}
}

void FLowPoly::AddNoodle(TConstArrayView<FVector> Way, TConstArrayView<double> Radii, const FLinearColor& Color, int32 Sides)
{
	if (Way.Num() < 2 || Radii.Num() != Way.Num() || Sides < 3)
	{
		return;
	}
	constexpr int32 Steps = 5;
	TArray<FVector> Line;
	TArray<double> Thick;
	for (int32 Index = 0; Index + 1 < Way.Num(); ++Index)
	{
		const FVector P1 = Way[Index], P2 = Way[Index + 1];
		const FVector P0 = Index > 0 ? Way[Index - 1] : P1 * 2.0 - P2;
		const FVector P3 = Index + 2 < Way.Num() ? Way[Index + 2] : P2 * 2.0 - P1;
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			const double T = static_cast<double>(Step) / Steps;
			Line.Add(0.5 * (P1 * 2.0 + (P2 - P0) * T + (P0 * 2.0 - P1 * 5.0 + P2 * 4.0 - P3) * T * T + (P1 * 3.0 - P0 - P2 * 3.0 + P3) * T * T * T));
			Thick.Add(FMath::Lerp(Radii[Index], Radii[Index + 1], T));
		}
	}
	Line.Add(Way.Last());
	Thick.Add(Radii.Last());

	// The frame is carried along the line, or the tube would twist
	TArray<FVector> Us, Vs;
	FVector U = FVector::ZeroVector, V;
	for (int32 Index = 0; Index < Line.Num(); ++Index)
	{
		const FVector Along = (Line[FMath::Min(Index + 1, Line.Num() - 1)] - Line[FMath::Max(Index - 1, 0)]).GetSafeNormal();
		if (Index == 0)
		{
			Along.FindBestAxisVectors(U, V);
		}
		U = (U - Along * FVector::DotProduct(U, Along)).GetSafeNormal();
		Us.Add(U);
		Vs.Add(FVector::CrossProduct(Along, U));
	}
	const auto Rim = [&](int32 Index, int32 Side)
	{
		const double Angle = UE_DOUBLE_TWO_PI * (Side % Sides) / Sides;
		return Us[Index] * FMath::Cos(Angle) + Vs[Index] * FMath::Sin(Angle);
	};
	for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
	{
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			const FVector A = Rim(Index, Side), B = Rim(Index, Side + 1), C = Rim(Index + 1, Side + 1), D = Rim(Index + 1, Side);
			const FVector PA = Line[Index] + A * Thick[Index], PB = Line[Index] + B * Thick[Index];
			const FVector PC = Line[Index + 1] + C * Thick[Index + 1], PD = Line[Index + 1] + D * Thick[Index + 1];
			AddSmoothTri(PA, PB, PC, A, B, C, Color);
			AddSmoothTri(PA, PC, PD, A, C, D, Color);
		}
	}
	AddEgg(Line[0], FVector(Thick[0]), Color, FRotator::ZeroRotator, Sides);
	AddEgg(Line.Last(), FVector(Thick.Last()), Color, FRotator::ZeroRotator, Sides);
}

void FLowPoly::AddQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FLinearColor& Color)
{
	AddTri(A, B, C, Color);
	AddTri(A, C, D, Color);
}

void FLowPoly::AddBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Turn)
{
	const FVector H = Size * 0.5;
	FVector P[8];
	for (int32 Index = 0; Index < 8; ++Index)
	{
		P[Index] = Center + Turn.RotateVector(FVector(Index & 1 ? H.X : -H.X, Index & 2 ? H.Y : -H.Y, Index & 4 ? H.Z : -H.Z));
	}
	AddQuad(P[4], P[5], P[7], P[6], Color);
	AddQuad(P[0], P[2], P[3], P[1], Color);
	AddQuad(P[1], P[3], P[7], P[5], Color);
	AddQuad(P[0], P[4], P[6], P[2], Color);
	AddQuad(P[2], P[6], P[7], P[3], Color);
	AddQuad(P[0], P[1], P[5], P[4], Color);
}

void FLowPoly::AddBar(const FVector& From, const FVector& To, double RadiusFrom, double RadiusTo, const FLinearColor& Color, int32 Sides)
{
	const FVector Axis = (To - From).GetSafeNormal();
	if (Axis.IsZero() || Sides < 3)
	{
		return;
	}
	FVector U, V;
	Axis.FindBestAxisVectors(U, V);
	// U x V has to point along the axis
	if (FVector::DotProduct(FVector::CrossProduct(U, V), Axis) < 0.0)
	{
		V = -V;
	}
	const auto Rim = [&](int32 Side)
	{
		const double Angle = UE_DOUBLE_TWO_PI * (Side % Sides) / Sides;
		return U * FMath::Cos(Angle) + V * FMath::Sin(Angle);
	};
	for (int32 Side = 0; Side < Sides; ++Side)
	{
		const FVector R0 = Rim(Side), R1 = Rim(Side + 1);
		const FVector A = From + R0 * RadiusFrom, B = From + R1 * RadiusFrom, C = To + R1 * RadiusTo, D = To + R0 * RadiusTo;
		if (RadiusFrom > 0.0)
		{
			AddTri(A, B, C, Color);
			AddTri(From, B, A, Color);
		}
		if (RadiusTo > 0.0)
		{
			AddTri(A, C, D, Color);
			AddTri(To, D, C, Color);
		}
	}
}

void FLowPoly::AddBall(const FVector& Center, const FVector& Radii, const FLinearColor& Color, double Jitter, int32 Seed)
{
	// Icosahedron: 20 faces is as round as this game gets
	const double T = (1.0 + FMath::Sqrt(5.0)) / 2.0;
	FVector P[12] = {{-1, T, 0}, {1, T, 0}, {-1, -T, 0}, {1, -T, 0}, {0, -1, T}, {0, 1, T}, {0, -1, -T}, {0, 1, -T}, {T, 0, -1}, {T, 0, 1}, {-T, 0, -1}, {-T, 0, 1}};
	static const int32 F[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
		{3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
	FRandomStream Random(Seed);
	for (FVector& Point : P)
	{
		Point = Center + Point.GetSafeNormal() * (1.0 + Random.FRandRange(-1.f, 1.f) * Jitter) * Radii;
	}
	for (const int32 (&Face)[3] : F)
	{
		const FVector Out = (P[Face[0]] + P[Face[1]] + P[Face[2]]) / 3.0 - Center;
		const FVector Normal = FVector::CrossProduct(P[Face[1]] - P[Face[0]], P[Face[2]] - P[Face[0]]);
		const bool bOut = FVector::DotProduct(Normal, Out) >= 0.0;
		AddTri(P[Face[0]], P[Face[bOut ? 1 : 2]], P[Face[bOut ? 2 : 1]], Color);
	}
}

UE::Geometry::FDynamicMesh3 FLowPoly::MakeDynamic() const
{
	using namespace UE::Geometry;
	FDynamicMesh3 Mesh;
	Mesh.EnableAttributes();
	Mesh.Attributes()->EnablePrimaryColors();
	FDynamicMeshNormalOverlay* Normals = Mesh.Attributes()->PrimaryNormals();
	FDynamicMeshColorOverlay* Paint = Mesh.Attributes()->PrimaryColors();
	for (int32 Tri = 0; Tri < Colors.Num(); ++Tri)
	{
		const FVector& A = Points[Tri * 3];
		const FVector& B = Points[Tri * 3 + 1];
		const FVector& C = Points[Tri * 3 + 2];
		const FVector3f Normal(FVector::CrossProduct(B - A, C - A).GetSafeNormal());
		const FVector4f Color(Colors[Tri]);
		// Unreal's front faces are clockwise
		const FIndex3i Corners(Mesh.AppendVertex(A), Mesh.AppendVertex(C), Mesh.AppendVertex(B));
		const int32 Id = Mesh.AppendTriangle(Corners);
		if (Id >= 0)
		{
			const auto Bend = [&](int32 Corner) { const FVector& Own = Bends[Tri * 3 + Corner]; return Own.IsZero() ? Normal : FVector3f(Own); };
			const int32 N0 = Normals->AppendElement(Bend(0)), N1 = Normals->AppendElement(Bend(2)), N2 = Normals->AppendElement(Bend(1));
			Normals->SetTriangle(Id, FIndex3i(N0, N1, N2));
			const int32 C0 = Paint->AppendElement(Color), C1 = Paint->AppendElement(Color), C2 = Paint->AppendElement(Color);
			Paint->SetTriangle(Id, FIndex3i(C0, C1, C2));
		}
	}
	return Mesh;
}

UStaticMesh* FLowPoly::MakeStatic(FName Name) const
{
	FMeshDescription Description;
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Places = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector4f> Paint = Attributes.GetVertexInstanceColors();
	const FName Slot(TEXT("LowPoly"));
	const FPolygonGroupID Group = Description.CreatePolygonGroup();
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
	Description.ReserveNewVertices(Points.Num());
	Description.ReserveNewVertexInstances(Points.Num());
	Description.ReserveNewTriangles(Colors.Num());
	for (int32 Tri = 0; Tri < Colors.Num(); ++Tri)
	{
		const FVector& A = Points[Tri * 3];
		const FVector Normal = FVector::CrossProduct(Points[Tri * 3 + 1] - A, Points[Tri * 3 + 2] - A).GetSafeNormal();
		const FVector Tangent = (Points[Tri * 3 + 1] - A).GetSafeNormal();
		if (Normal.IsZero())
		{
			continue;
		}
		FVertexInstanceID Corners[3];
		static const int32 Order[3] = {0, 2, 1};
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const FVertexID Vertex = Description.CreateVertex();
			Places[Vertex] = FVector3f(Points[Tri * 3 + Order[Corner]]);
			Corners[Corner] = Description.CreateVertexInstance(Vertex);
			const FVector& Own = Bends[Tri * 3 + Order[Corner]];
			Normals[Corners[Corner]] = FVector3f(Own.IsZero() ? Normal : Own);
			Tangents[Corners[Corner]] = FVector3f(Tangent);
			Signs[Corners[Corner]] = 1.f;
			Paint[Corners[Corner]] = FVector4f(Colors[Tri]);
		}
		Description.CreateTriangle(Group, MakeArrayView(Corners, 3));
	}

	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UStaticMesh::StaticClass(), Name), RF_Transient);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(LowPoly::GetMaterial(), Slot));
	// Nothing here has textures to stream, but the engine complains if this was never filled in
	Mesh->GetStaticMaterials()[0].UVChannelData = FMeshUVChannelInfo(1.f);
#if WITH_EDITORONLY_DATA
	Mesh->GetStaticMaterials()[0].ImportedMaterialSlotName = Slot;
#endif
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bMarkPackageDirty = false;
	Params.bCommitMeshDescription = false;
	// The only way that works in a packaged game
	Params.bFastBuild = true;
	Mesh->BuildFromMeshDescriptions({&Description}, Params);
	return Mesh;
}

UMaterialInterface* LowPoly::FindMaterial(FName Name)
{
	static TMap<FName, TWeakObjectPtr<UMaterialInterface>> Known;
	static TSet<FName> Missing;
	if (UMaterialInterface* Old = Known.FindRef(Name).Get())
	{
		return Old;
	}
	if (Missing.Contains(Name))
	{
		return nullptr;
	}
	const FString Text = Name.ToString();
	UMaterialInterface* Found = Cast<UMaterialInterface>(FSoftObjectPath(FString::Printf(TEXT("/Game/Gunship/Materials/%s.%s"), *Text, *Text)).TryLoad());
	if (!Found)
	{
		Missing.Add(Name);
		UE_LOG(LogGunship, Warning, TEXT("No material called %s"), *Text);
		return nullptr;
	}
	Known.Add(Name, Found);
	return Found;
}

UMaterialInterface* LowPoly::GetMaterial()
{
	UMaterialInterface* Found = FindMaterial(TEXT("M_LowPoly"));
	return Found ? Found : UMaterial::GetDefaultMaterial(MD_Surface);
}

UStaticMesh* LowPoly::GetMesh(FName Name, TFunctionRef<void(FLowPoly&)> Build)
{
	check(IsInGameThread());
	static TMap<FName, UStaticMesh*> Known;
	if (UStaticMesh** Old = Known.Find(Name))
	{
		return *Old;
	}
	FLowPoly Model;
	Build(Model);
	UStaticMesh* Mesh = Model.MakeStatic(Name);
	// Kept for the whole run: levels come and go, the models stay
	Mesh->AddToRoot();
	Known.Add(Name, Mesh);
	return Mesh;
}

void LowPoly::Prepare(UDynamicMeshComponent& Component)
{
	Component.SetMaterial(0, GetMaterial());
	Component.SetVertexColorSpaceTransformMode(EDynamicMeshVertexColorTransformMode::LinearToSRGB);
	Component.SetTangentsType(EDynamicMeshComponentTangentsMode::NoTangents);
}

void Heat::Set(UPrimitiveComponent* Component, float Heat)
{
	if (!Component)
	{
		return;
	}
	const int32 Stencil = FMath::Clamp(FMath::RoundToInt32(Heat * 255.f), 0, 255);
	Component->SetRenderCustomDepth(Stencil > 0);
	Component->SetCustomDepthStencilValue(Stencil);
}
