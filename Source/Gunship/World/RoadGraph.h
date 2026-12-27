#pragma once

#include "CoreMinimal.h"

struct FPlaceData;

/** The streets as a net of crossings, for something that needs a road's width. Footpaths are not in it. All in cm. */
class FRoadGraph
{
public:
	struct FLink
	{
		int32 To = 0;
		int32 Edge = 0;
		double Length = 0.0;
	};
	struct FEdge
	{
		int32 A = 0, B = 0;
		double Width = 600.0;
	};
	struct FWay
	{
		/** Crossings from the start to the end, both included. */
		TArray<int32> Nodes;
		/** One less. */
		TArray<int32> Edges;
		double Length = 0.0;
	};

	void Build(const FPlaceData& Data);
	bool IsEmpty() const { return Edges.IsEmpty(); }
	/** Distance to every node, a huge number if there is no way. Banned: an edge that is closed. */
	void Measure(int32 From, int32 Banned, TArray<double>& Far, TArray<int32>* Before = nullptr, TArray<int32>* By = nullptr) const;
	bool FindWay(int32 From, int32 To, int32 Banned, FWay& Out) const;
	/** The street nearest to this place: how far its edge is (0 on the road), and which one. */
	double FindEdge(const FVector2D& Near, int32& OutEdge) const;
	/** The better end of the nearest street for somebody who looks along Ahead, or just the nearer end without it. */
	int32 FindNode(const FVector2D& Near, const FVector2D& Ahead = FVector2D::ZeroVector) const;
	/** Belongs to the biggest connected part. */
	bool IsMain(int32 Node) const { return Main[Node]; }

	TArray<FVector2D> Nodes;
	TArray<FEdge> Edges;
	TArray<TArray<FLink>> Links;

private:
	int32 AddNode(const FVector2D& At, TMap<FIntPoint, int32>& Known);
	TArray<bool> Main;
};
