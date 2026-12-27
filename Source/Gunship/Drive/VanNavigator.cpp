#include "Drive/VanNavigator.h"

#include "Gunship.h"
#include "Shared/GunshipBases.h"
#include "World/PlaceData.h"

namespace NavigatorLocal
{
	static constexpr double Never = 1e11;
	static constexpr double UTurn = 6000.0;
}

bool FVanNavigator::Plan(const FPlaceData& Data, const APlaceBase& InPlace, FRandomStream& Random)
{
	Place = &InPlace;
	Roads.Build(Data);
	const auto Pick = [&Random](const TArray<int32>& From) { return From[Random.RandHelper(From.Num())]; };
	const auto Ground = [&InPlace](const FVector2D& At) { return FVector(At, InPlace.GroundZ(At.X, At.Y)); };
	TArray<int32> InTown;
	for (int32 Node = 0; Node < Roads.Nodes.Num(); ++Node)
	{
		if (Roads.IsMain(Node) && Roads.Nodes[Node].GetAbsMax() < Data.Extent * .95 && InPlace.IsOpen(Ground(Roads.Nodes[Node])))
		{
			InTown.Add(Node);
		}
	}
	for (int32 Try = 0; Try < 120 && InTown.Num() > 5; ++Try)
	{
		StartNode = Pick(InTown);
		TArray<double> Way;
		Roads.Measure(StartNode, INDEX_NONE, Way);
		const TArray<int32> Distant = InTown.FilterByPredicate([&](int32 Node) { return Way[Node] > 70000.0 && Way[Node] < 190000.0; });
		if (Distant.Num() < 2)
		{
			continue;
		}
		Exits[0] = Pick(Distant);
		const TArray<int32> Others = Distant.FilterByPredicate([&](int32 Node) { return FVector2D::Distance(Roads.Nodes[Node], Roads.Nodes[Exits[0]]) > 35000.0; });
		if (Others.IsEmpty())
		{
			continue;
		}
		Exits[1] = Pick(Others);
		FRoadGraph::FWay Usual;
		Roads.FindWay(StartNode, Way[Exits[0]] < Way[Exits[1]] ? Exits[0] : Exits[1], INDEX_NONE, Usual);
		Direct = Usual.Length;
		TArray<int32> Middle;
		double Done = 0.0;
		for (int32 Index = 0; Index < Usual.Edges.Num(); ++Index)
		{
			const FVector2D A = Roads.Nodes[Usual.Nodes[Index]], B = Roads.Nodes[Usual.Nodes[Index + 1]];
			const double Length = FVector2D::Distance(A, B);
			// Room for the wreck, not on a bridge
			if (Done > Direct * .25 && Done < Direct * .7 && Length > 1500.0 && InPlace.IsOpen(Ground((A + B) * .5)))
			{
				Middle.Add(Usual.Edges[Index]);
			}
			Done += Length;
		}
		for (int32 Turn = 0; Turn < 8 && !Middle.IsEmpty(); ++Turn)
		{
			const int32 Edge = Pick(Middle);
			Middle.Remove(Edge);
			Roads.Measure(StartNode, Edge, Way);
			Around = FMath::Min(Way[Exits[0]], Way[Exits[1]]);
			if (Around > Direct + 9000.0 && Around < Direct * 2.2 && FMath::Max(Way[Exits[0]], Way[Exits[1]]) < NavigatorLocal::Never)
			{
				Closed = Edge;
				bKnown = false;
				Measure();
				UE_LOG(LogGunship, Display, TEXT("Van: %.0f m, %.0f m round the closed street"), Direct * .01, Around * .01);
				return true;
			}
		}
	}
	return false;
}

bool FVanNavigator::Adopt(const FPlaceData& Data, const APlaceBase& InPlace, int32 Start, int32 ExitA, int32 ExitB, int32 InClosed)
{
	Place = &InPlace;
	Roads.Build(Data);
	if (!Roads.Nodes.IsValidIndex(Start) || !Roads.Nodes.IsValidIndex(ExitA) || !Roads.Nodes.IsValidIndex(ExitB) || !Roads.Edges.IsValidIndex(InClosed))
	{
		return false;
	}
	bAdopted = true;
	StartNode = Start;
	Exits[0] = ExitA;
	Exits[1] = ExitB;
	Closed = InClosed;
	Measure();
	return true;
}

void FVanNavigator::SetKnown(bool bNow)
{
	if (bNow != bKnown)
	{
		bKnown = bNow;
		Measure();
	}
}

FVector FVanNavigator::GetClosedPlace() const
{
	const FVector2D At = (Roads.Nodes[Roads.Edges[Closed].A] + Roads.Nodes[Roads.Edges[Closed].B]) * .5;
	return FVector(At, Place->GroundZ(At.X, At.Y));
}

FVector FVanNavigator::GetExit(int32 Index) const
{
	const FVector2D At = Roads.Nodes[Exits[Index]];
	return FVector(At, Place->GroundZ(At.X, At.Y));
}

void FVanNavigator::Measure()
{
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Roads.Measure(Exits[Index], bKnown ? Closed : INDEX_NONE, Far[Index]);
	}
}

FString FVanNavigator::StreetAfter(int32 LineIndex) const
{
	if (!Line.IsValidIndex(LineIndex + 1))
	{
		return FString();
	}
	const FVector2D Way = Line[LineIndex + 1] - Line[LineIndex];
	const FString Name = Place->GetStreet(FVector(Line[LineIndex] + Way.GetSafeNormal() * FMath::Min(Way.Size(), 4000.0), 0));
	return Name;
}

int32 FVanNavigator::FindStreet(const FVector2D& Here, const FVector2D& Ahead) const
{
	int32 Found = INDEX_NONE;
	double Lowest = NavigatorLocal::Never;
	for (int32 Index = 0; Index < Roads.Edges.Num(); ++Index)
	{
		const FVector2D P = Roads.Nodes[Roads.Edges[Index].A], R = Roads.Nodes[Roads.Edges[Index].B] - P;
		const double Along = FMath::Clamp(FVector2D::DotProduct(Here - P, R) / FMath::Max(R.SizeSquared(), 1.0), 0.0, 1.0);
		const double Cost = FVector2D::Distance(Here, P + R * Along) + 900.0 * (1.0 - FMath::Abs(FVector2D::DotProduct(R.GetSafeNormal(), Ahead)));
		if (Cost < Lowest)
		{
			Lowest = Cost;
			Found = Index;
		}
	}
	return Found;
}

FVector2D FVanNavigator::PointAt(double Way) const
{
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		const double Length = FVector2D::Distance(Line[Index - 1], Line[Index]);
		if (Way <= Length)
		{
			return FMath::Lerp(Line[Index - 1], Line[Index], FMath::Max(Way, 0.0) / FMath::Max(Length, 1.0));
		}
		Way -= Length;
	}
	return Line.Last();
}

void FVanNavigator::Update(const FVector& Here3, const FVector& Ahead3, float Speed, double Now, TArray<FString>& Say)
{
	const FVector2D Here(Here3), Ahead(Ahead3.GetSafeNormal2D());
	const int32 Edge = FindStreet(Here, Ahead);
	if (Edge == INDEX_NONE)
	{
		return;
	}
	const int32 Ends[2] = {Roads.Edges[Edge].A, Roads.Edges[Edge].B};
	const FVector2D Along = Roads.Nodes[Ends[1]] - Roads.Nodes[Ends[0]];
	const bool bFacesB = FVector2D::DotProduct(Along, Ahead) > 0.0;
	double Lowest = NavigatorLocal::Never;
	int32 To = INDEX_NONE;
	bool bBack = false;
	for (int32 End = 0; End < 2; ++End)
	{
		// In front of the wreck there is only one way
		const bool bNearB = FVector2D::DistSquared(Here, Roads.Nodes[Ends[1]]) < FVector2D::DistSquared(Here, Roads.Nodes[Ends[0]]);
		if (bKnown && Edge == Closed && bNearB != (End == 1))
		{
			continue;
		}
		const bool bBehind = bFacesB != (End == 1);
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const double Cost = Far[Index][Ends[End]] + FVector2D::Distance(Here, Roads.Nodes[Ends[End]]) + (bBehind ? NavigatorLocal::UTurn : 0.0);
			if (Cost < Lowest)
			{
				Lowest = Cost;
				To = Ends[End];
				Best = Index;
				bBack = bBehind;
			}
		}
	}
	if (To == INDEX_NONE)
	{
		return;
	}
	Left = Lowest;
	Line.Reset();
	Line.Add(Here);
	TArray<int32> Nodes{INDEX_NONE};
	TArray<int32> Edges;
	int32 By = Edge;
	for (int32 Step = 0; Step < 400 && To != INDEX_NONE; ++Step)
	{
		Line.Add(Roads.Nodes[To]);
		Nodes.Add(To);
		Edges.Add(By);
		int32 Then = INDEX_NONE;
		double Low = Far[Best][To] - .5;
		for (const FRoadGraph::FLink& Link : Roads.Links[To])
		{
			const double Rest = Far[Best][Link.To];
			if (Rest < Low && (!bKnown || Link.Edge != Closed) && FMath::IsNearlyEqual(Rest + Link.Length, Far[Best][To], 1.0))
			{
				Low = Rest;
				Then = Link.To;
				By = Link.Edge;
			}
		}
		To = Then;
	}

	// The radio hears of the closed street only when it is nearly too late
	if (!bKnown && !bAdopted)
	{
		double Way = 0.0;
		for (int32 Index = 0; Index < Edges.Num() && Way < 20000.0; ++Index)
		{
			if (Edges[Index] == Closed)
			{
				const FVector2D Wreck = (Roads.Nodes[Roads.Edges[Closed].A] + Roads.Nodes[Roads.Edges[Closed].B]) * .5;
				const FString Name = Place->GetStreet(FVector(Wreck, 0));
				bKnown = true;
				Measure();
				Least = NavigatorLocal::Never;
				ToldNode = INDEX_NONE;
				BackSince = Now - 1.5;
				Say.Add(FString::Printf(TEXT("Wait. They say %s is blocked, a burning bus right across it. I am looking for another way."), Name.IsEmpty() ? TEXT("the street ahead") : *Name));
				return;
			}
			Way += FVector2D::Distance(Line[Index], Line[Index + 1]);
		}
	}

	// Too far from the best that it has been: a turn was missed
	if (Left > Least + 9000.0 && Now - LastWrong > 12.0)
	{
		LastWrong = Now;
		Least = Left;
		ToldNode = INDEX_NONE;
		Say.Add(TEXT("That was not the turn. It is fine, I have a new way."));
	}
	Least = FMath::Min(Least, Left);

	bTurnBack = bBack;
	if (bBack)
	{
		Next = TEXT("TURN AROUND");
		BackSince = BackSince < 0.0 ? Now : BackSince;
		if (Now - BackSince > 2.0 && Now - LastBack > 9.0)
		{
			LastBack = Now;
			Say.Add(TEXT("Turn around, it is behind us."));
		}
		return;
	}
	BackSince = -1.0;

	double Way = 0.0;
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		Way += FVector2D::Distance(Line[Index - 1], Line[Index]);
		if (Index + 1 == Line.Num())
		{
			Next = FString::Printf(TEXT("GETAWAY CAR %.0f M"), Way * .01);
			if (ToldNode != Nodes[Index] && Way < 16000.0)
			{
				ToldNode = Nodes[Index];
				ToldStage = 2;
				Say.Add(TEXT("There is our car, straight ahead. Stop next to it."));
			}
			return;
		}
		if (Roads.Links[Nodes[Index]].Num() < 3)
		{
			continue;
		}
		// Over some metres: small kinks where streets meet are no turns
		const FVector2D In = Way < 1400.0 ? Ahead : (Line[Index] - PointAt(Way - 1400.0)).GetSafeNormal(), Out = (PointAt(Way + 1400.0) - Line[Index]).GetSafeNormal();
		const double Angle = FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(In, Out), FVector2D::DotProduct(In, Out)));
		if (FMath::Abs(Angle) < 32.0)
		{
			continue;
		}
		const TCHAR* Side = Angle < 0.0 ? TEXT("left") : TEXT("right");
		const FString Name = StreetAfter(Index);
		Next = FString::Printf(TEXT("%s %.0f M"), Angle < 0.0 ? TEXT("LEFT") : TEXT("RIGHT"), FMath::RoundToDouble(Way * .001) * 10.0) + (Name.IsEmpty() ? FString() : TEXT(", ") + Name.ToUpper());
		if (ToldNode != Nodes[Index])
		{
			// The other half of a wide crossing
			const bool bSame = ToldStage == 2 && FVector2D::Distance(ToldPlace, Line[Index]) < 2200.0;
			ToldNode = Nodes[Index];
			ToldPlace = Line[Index];
			ToldStage = bSame ? 2 : 0;
		}
		const double Soon = FMath::Max(2800.0, Speed * 1.9), Early = FMath::Max(11000.0, Speed * 5.5);
		if (ToldStage < 2 && Way < Soon)
		{
			ToldStage = 2;
			Say.Add(FString::Printf(TEXT("%s here."), Angle < 0.0 ? TEXT("Left") : TEXT("Right")));
		}
		else if (ToldStage < 1 && Way < Early)
		{
			ToldStage = 1;
			Say.Add(FString::Printf(TEXT("Next one %s, in %.0f metres%s"), Side, FMath::RoundToDouble(Way * .001) * 10.0, Name.IsEmpty() ? TEXT(".") : *(TEXT(", onto ") + Name + TEXT("."))));
		}
		return;
	}
}
