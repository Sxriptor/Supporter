#pragma once

#include "CoreMinimal.h"
#include "World/RoadGraph.h"

class APlaceBase;
struct FPlaceData;

/** The friend with the map: picks a way out of town, knows one closed street too late, and says where to turn. */
class FVanNavigator
{
public:
	/** False if this town has no good round for it. */
	bool Plan(const FPlaceData& Data, const APlaceBase& InPlace, FRandomStream& Random);
	/** A guest: the round that the host has planned. False if it does not fit. */
	bool Adopt(const FPlaceData& Data, const APlaceBase& InPlace, int32 Start, int32 ExitA, int32 ExitB, int32 InClosed);
	void SetKnown(bool bNow);
	/** A few times a second. Adds what there is to say. */
	void Update(const FVector& Here, const FVector& Ahead, float Speed, double Now, TArray<FString>& Say);
	/** Metres left by road, as far as the navigator knows. */
	double GetLeft() const { return Left; }
	FVector GetExit(int32 Index) const;
	FVector GetClosedPlace() const;
	/** The exit that is nearest now. */
	int32 GetBest() const { return Best; }

	FRoadGraph Roads;
	int32 StartNode = INDEX_NONE;
	int32 Exits[2] = {INDEX_NONE, INDEX_NONE};
	int32 Closed = INDEX_NONE;
	bool bKnown = false;
	/** cm, without and with the closed street. */
	double Direct = 0.0, Around = 0.0;
	/** Where to go from here: first the van itself. */
	TArray<FVector2D> Line;
	/** Such as "LEFT 120 M, MAIN STREET". */
	FString Next;
	bool bTurnBack = false;

private:
	void Measure();
	/** The street that the van is on, not the one that it crosses. */
	int32 FindStreet(const FVector2D& Here, const FVector2D& Ahead) const;
	/** A point on the line, this many cm from its start. */
	FVector2D PointAt(double Way) const;
	FString StreetAfter(int32 LineIndex) const;

	const APlaceBase* Place = nullptr;
	/** Somebody else finds out about the closed street. */
	bool bAdopted = false;
	TArray<double> Far[2];
	double Left = 0.0;
	double Least = 1e12;
	int32 Best = 0;
	int32 ToldNode = INDEX_NONE;
	int32 ToldStage = 0;
	FVector2D ToldPlace = FVector2D(1e9, 1e9);
	double BackSince = -1.0;
	double LastBack = -100.0;
	double LastWrong = -100.0;
};
