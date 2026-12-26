#pragma once

#include "CoreMinimal.h"
#include "Shared/GunshipTypes.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

class APlayerController;
class AUnitBase;
class FSensorPaint;
class UGunshipHub;

/** Everything that is written over the picture of the gun camera, and the loading screen. Only draws, never takes input. */
class SGunshipHud : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGunshipHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Player)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Diamonds on the squad. */
	void ToggleMarks() { bMarks = !bMarks; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }

private:
	struct FCaption
	{
		FString Speaker;
		FString Words;
		double Start = 0.0;
		double End = 0.0;
	};

	struct FKillLine
	{
		FString Words;
		double Time = 0.0;
	};

	void HearCaption(const FText& Speaker, const FText& Words, float Seconds);
	void SeeKill(AUnitBase* Unit, const FBlast& Cause);
	/** Game time: stands still in the pause menu. */
	double Now() const;

	void DrawLoading(FSensorPaint& Pen) const;
	void DrawFrame(FSensorPaint& Pen, const UGunshipHub& Hub, const FSensorView& View) const;
	void DrawCompass(FSensorPaint& Pen, float Heading) const;
	void DrawReticle(FSensorPaint& Pen, const FSensorView& View) const;
	void DrawGuns(FSensorPaint& Pen, const FSensorView& View) const;
	void DrawReadouts(FSensorPaint& Pen, const FSensorView& View) const;
	void DrawMarks(FSensorPaint& Pen, const UGunshipHub& Hub, const FVector& Eye, const FRotator& Look) const;
	void DrawWarnings(FSensorPaint& Pen, const FSensorView& View) const;
	void DrawSquad(FSensorPaint& Pen, const UGunshipHub& Hub) const;
	void DrawKills(FSensorPaint& Pen) const;
	void DrawCaptions(FSensorPaint& Pen) const;
	/** At the place itself, or an arrow at the edge of the picture. */
	void DrawPointer(FSensorPaint& Pen, const FVector& Place, const FVector& Eye, const FRotator& Look, const FString& Label, bool bOnScreenToo) const;
	bool Project(const FSensorPaint& Pen, const FVector& Place, FVector2f& Out) const;

	TWeakObjectPtr<APlayerController> Player;
	TArray<FCaption> Captions;
	TArray<FKillLine> KillLines;
	/** For the ticks around the reticle and "x3". */
	double LastKill = -100.0;
	int32 Streak = 0;
	double Born = 0.0;
	bool bMarks = true;
};
