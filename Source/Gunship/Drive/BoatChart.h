#pragma once

#include "CoreMinimal.h"

class APlaceBase;

/** The water of a town as squares: where a boat fits, and the way from one place to another. */
class FBoatChart
{
public:
	static constexpr double Cell = 500.0;

	/** A boat fits here, however it is turned. */
	static bool CanGo(const APlaceBase& Place, const FVector& At, double& Z);

	/** Finds the largest stretch of water that hangs together. False if a boat has nowhere to go. */
	bool Build(const APlaceBase& Place);
	/** Where to start, and Count places that are spread out over the water, not too far away. */
	bool Plan(int32 Count, FRandomStream& Random, FVector& OutStart, TArray<FVector>& Out) const;
	/** Corners of the way, with both ends, through the middle of the river where there is a choice. */
	bool FindWay(const FVector& From, const FVector& To, TArray<FVector>& Out) const;
	/** On the big water, between these distances from Near, with some room around it. */
	bool FindSpot(const FVector& Near, double Least, double Most, FRandomStream& Random, FVector& Out) const;

	/** For drawing: each a row (X, cm) and from where to where (Y, cm), only what is within Reach of Near. */
	void GetRuns(const FVector& Near, double Reach, TArray<FVector>& Out) const;
	int32 CountCells() const { return Main.Num(); }

private:
	int32 IndexAt(const FVector& Where) const;
	FVector MiddleOf(int32 Index) const { return FVector((Index / Num + .5) * Cell - Half, (Index % Num + .5) * Cell - Half, Height[Index]); }
	/** The nearest square of the big water, if there is one close by. */
	int32 Nearest(const FVector& Where) const;
	/** Steps from Start to each square, -1 where there is no way. Only over Allowed ones, if given. */
	void Spread(int32 Start, TArray<int32>& Steps, TArray<int32>& Order, const TBitArray<>* Allowed = nullptr) const;
	bool IsClear(int32 A, int32 B) const;
	bool Joins(int32 A, int32 B) const { return Wet[A] && Wet[B] && FMath::Abs(Height[A] - Height[B]) < 220.f; }

	int32 Num = 0;
	double Half = 0.0;
	TBitArray<> Wet;
	TArray<float> Height;
	/** Squares to the nearest bank, at most 255. */
	TArray<uint8> Room;
	TArray<int32> Main;
	TBitArray<> InMain;
};
