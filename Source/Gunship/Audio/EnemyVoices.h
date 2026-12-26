#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

#include <initializer_list>

class AActor;
class AUnitBase;
class UGunshipHub;
struct FBlast;

/** What enemies shout at each other. Only for a player on foot: nobody in a plane could hear it. */
class FEnemyVoices
{
public:
	/** All sounds it may play, to load them early. */
	static void GetSounds(TArray<FName>& Out);

	void Tick(AActor& Owner, const UGunshipHub& Hub, double Time);
	void HearBlast(AActor& Owner, const UGunshipHub& Hub, const FBlast& Blast, double Time);
	void HearShot(AActor& Owner, const UGunshipHub& Hub, const FVector& From, double Time);
	void HearDeath(AActor& Owner, const UGunshipHub& Hub, const AUnitBase* Dead, double Time);

private:
	/** The nearest living enemy on foot. */
	static AUnitBase* FindMan(const UGunshipHub& Hub, const FVector& Near, float Within, const AUnitBase* Not = nullptr);
	/** The first of these topics that his voice has a line for. False if he says nothing. */
	bool Shout(AActor& Owner, const UGunshipHub& Hub, const AUnitBase& Man, std::initializer_list<const TCHAR*> Topics, double Time, double Quiet);

	/** Nobody shouts before this. */
	double NextAny = 0.0;
	double NextIdle = 0.0;
	TMap<FObjectKey, double> LastByMan;
	FName LastSound;
};
