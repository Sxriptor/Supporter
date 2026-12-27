#include "World/RoadGraph.h"

#include "World/PlaceData.h"

namespace RoadGraphLocal
{
	struct FRoad
	{
		double Width;
		TArray<FVector2D> P;
	};
	struct FCut
	{
		int32 Segment;
		double Along;
		FVector2D At;
	};
	static constexpr double Huge = 1e12;
}

int32 FRoadGraph::AddNode(const FVector2D& At, TMap<FIntPoint, int32>& Known)
{
	const FIntPoint Key(FMath::RoundToInt32(At.X / 20.0), FMath::RoundToInt32(At.Y / 20.0));
	if (const int32* Old = Known.Find(Key))
	{
		return *Old;
	}
	Known.Add(Key, Nodes.Num());
	Links.AddDefaulted();
	return Nodes.Add(At);
}

void FRoadGraph::Build(const FPlaceData& Data)
{
	using namespace RoadGraphLocal;
	Nodes.Reset();
	Edges.Reset();
	Links.Reset();
	TArray<FRoad> Roads;
	for (const FPlaceRoad& Road : Data.Roads)
	{
		if (Road.Class > 0 && Road.Points.Num() > 1)
		{
			Roads.Add({Road.Width, Road.Points});
		}
	}
	// Streets that cross without a common point
	TArray<TArray<FCut>> Cuts;
	Cuts.SetNum(Roads.Num());
	for (int32 A = 0; A < Roads.Num(); ++A)
	{
		const FBox2D BoxA(Roads[A].P);
		for (int32 B = A + 1; B < Roads.Num(); ++B)
		{
			if (!BoxA.Intersect(FBox2D(Roads[B].P)))
			{
				continue;
			}
			for (int32 I = 1; I < Roads[A].P.Num(); ++I)
			{
				const FVector2D P = Roads[A].P[I - 1], R = Roads[A].P[I] - P;
				for (int32 K = 1; K < Roads[B].P.Num(); ++K)
				{
					const FVector2D Q = Roads[B].P[K - 1], S = Roads[B].P[K] - Q;
					const double Turn = FVector2D::CrossProduct(R, S);
					if (FMath::Abs(Turn) < 1.0)
					{
						continue;
					}
					const double T = FVector2D::CrossProduct(Q - P, S) / Turn, U = FVector2D::CrossProduct(Q - P, R) / Turn;
					if (T <= 0.0 || T >= 1.0 || U <= 0.0 || U >= 1.0)
					{
						continue;
					}
					const FVector2D X = P + R * T;
					if (FVector2D::Distance(X, P) < 100.0 || FVector2D::Distance(X, P + R) < 100.0 || FVector2D::Distance(X, Q) < 100.0 || FVector2D::Distance(X, Q + S) < 100.0)
					{
						continue;
					}
					Cuts[A].Add({I, T, X});
					Cuts[B].Add({K, U, X});
				}
			}
		}
	}
	for (int32 A = 0; A < Roads.Num(); ++A)
	{
		// From the end, so that the numbers of the others stay right
		Cuts[A].Sort([](const FCut& L, const FCut& R) { return L.Segment != R.Segment ? L.Segment > R.Segment : L.Along > R.Along; });
		for (const FCut& Cut : Cuts[A])
		{
			Roads[A].P.Insert(Cut.At, Cut.Segment);
		}
	}
	// A street that ends beside another one joins it
	for (int32 A = 0; A < Roads.Num(); ++A)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector2D End = Side ? Roads[A].P.Last() : Roads[A].P[0];
			double Best = 300.0 + Roads[A].Width * 0.5;
			int32 Which = INDEX_NONE, Segment = 0;
			FVector2D Spot = End;
			for (int32 B = 0; B < Roads.Num(); ++B)
			{
				for (int32 I = 1; B != A && I < Roads[B].P.Num(); ++I)
				{
					const FVector2D P = Roads[B].P[I - 1], R = Roads[B].P[I] - P;
					const double Squared = R.SizeSquared();
					if (Squared < 100.0)
					{
						continue;
					}
					const FVector2D X = P + R * FMath::Clamp(FVector2D::DotProduct(End - P, R) / Squared, 0.0, 1.0);
					const double Far = FVector2D::Distance(End, X);
					if (Far < Best)
					{
						Best = Far;
						Which = B;
						Segment = I;
						Spot = X;
					}
				}
			}
			if (Which == INDEX_NONE || Best <= 0.0)
			{
				continue;
			}
			TArray<FVector2D>& Other = Roads[Which].P;
			if (FVector2D::Distance(Other[Segment - 1], Spot) < 100.0)
			{
				Spot = Other[Segment - 1];
			}
			else if (FVector2D::Distance(Other[Segment], Spot) < 100.0)
			{
				Spot = Other[Segment];
			}
			else
			{
				Other.Insert(Spot, Segment);
			}
			(Side ? Roads[A].P.Last() : Roads[A].P[0]) = Spot;
		}
	}
	TMap<FIntPoint, int32> Known;
	for (const FRoad& Road : Roads)
	{
		for (int32 I = 1; I < Road.P.Num(); ++I)
		{
			const int32 A = AddNode(Road.P[I - 1], Known), B = AddNode(Road.P[I], Known);
			if (A != B)
			{
				const double Length = FVector2D::Distance(Nodes[A], Nodes[B]);
				const int32 Edge = Edges.Add({A, B, Road.Width});
				Links[A].Add({B, Edge, Length});
				Links[B].Add({A, Edge, Length});
			}
		}
	}
	// The biggest part
	TArray<int32> Part;
	Part.Init(INDEX_NONE, Nodes.Num());
	int32 Most = 0, Biggest = INDEX_NONE;
	for (int32 First = 0, Count = 0; First < Nodes.Num(); ++First)
	{
		if (Part[First] != INDEX_NONE)
		{
			continue;
		}
		TArray<int32> Stack{First};
		Part[First] = Count;
		int32 Size = 0;
		while (!Stack.IsEmpty())
		{
			++Size;
			for (const FLink& Link : Links[Stack.Pop()])
			{
				if (Part[Link.To] == INDEX_NONE)
				{
					Part[Link.To] = Count;
					Stack.Add(Link.To);
				}
			}
		}
		if (Size > Most)
		{
			Most = Size;
			Biggest = Count;
		}
		++Count;
	}
	Main.SetNum(Nodes.Num());
	for (int32 Node = 0; Node < Nodes.Num(); ++Node)
	{
		Main[Node] = Part[Node] == Biggest;
	}
}

void FRoadGraph::Measure(int32 From, int32 Banned, TArray<double>& Far, TArray<int32>* Before, TArray<int32>* By) const
{
	Far.Init(RoadGraphLocal::Huge, Nodes.Num());
	if (Before)
	{
		Before->Init(INDEX_NONE, Nodes.Num());
	}
	if (By)
	{
		By->Init(INDEX_NONE, Nodes.Num());
	}
	if (!Nodes.IsValidIndex(From))
	{
		return;
	}
	using FOpen = TPair<double, int32>;
	const auto Nearer = [](const FOpen& L, const FOpen& R) { return L.Key < R.Key; };
	TArray<FOpen> Heap;
	Far[From] = 0.0;
	Heap.HeapPush(FOpen(0.0, From), Nearer);
	while (!Heap.IsEmpty())
	{
		FOpen Top;
		Heap.HeapPop(Top, Nearer);
		if (Top.Key > Far[Top.Value])
		{
			continue;
		}
		for (const FLink& Link : Links[Top.Value])
		{
			const double New = Top.Key + Link.Length;
			if (Link.Edge != Banned && New < Far[Link.To])
			{
				Far[Link.To] = New;
				if (Before)
				{
					(*Before)[Link.To] = Top.Value;
				}
				if (By)
				{
					(*By)[Link.To] = Link.Edge;
				}
				Heap.HeapPush(FOpen(New, Link.To), Nearer);
			}
		}
	}
}

bool FRoadGraph::FindWay(int32 From, int32 To, int32 Banned, FWay& Out) const
{
	Out = FWay();
	TArray<double> Far;
	TArray<int32> Before, By;
	Measure(From, Banned, Far, &Before, &By);
	if (!Nodes.IsValidIndex(To) || Far[To] >= RoadGraphLocal::Huge)
	{
		return false;
	}
	Out.Length = Far[To];
	for (int32 Node = To; Node != INDEX_NONE; Node = Before[Node])
	{
		Out.Nodes.Insert(Node, 0);
		if (By[Node] != INDEX_NONE)
		{
			Out.Edges.Insert(By[Node], 0);
		}
	}
	return true;
}

double FRoadGraph::FindEdge(const FVector2D& Near, int32& OutEdge) const
{
	double Best = RoadGraphLocal::Huge;
	OutEdge = INDEX_NONE;
	for (int32 Index = 0; Index < Edges.Num(); ++Index)
	{
		const FEdge& Edge = Edges[Index];
		const FVector2D P = Nodes[Edge.A], R = Nodes[Edge.B] - P;
		const double Along = FMath::Clamp(FVector2D::DotProduct(Near - P, R) / FMath::Max(R.SizeSquared(), 1.0), 0.0, 1.0);
		const double Far = FMath::Max(0.0, FVector2D::Distance(Near, P + R * Along) - Edge.Width * 0.5);
		if (Far < Best)
		{
			Best = Far;
			OutEdge = Index;
		}
	}
	return Best;
}

int32 FRoadGraph::FindNode(const FVector2D& Near, const FVector2D& Ahead) const
{
	int32 Edge = INDEX_NONE;
	FindEdge(Near, Edge);
	if (Edge == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	const FVector2D A = Nodes[Edges[Edge].A], B = Nodes[Edges[Edge].B];
	if (!Ahead.IsNearlyZero())
	{
		return FVector2D::DotProduct(B - A, Ahead) > 0.0 ? Edges[Edge].B : Edges[Edge].A;
	}
	return FVector2D::DistSquared(Near, A) < FVector2D::DistSquared(Near, B) ? Edges[Edge].A : Edges[Edge].B;
}
