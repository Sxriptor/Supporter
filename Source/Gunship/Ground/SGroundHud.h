#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

class AGroundGunner;
class AGroundPawn;
class UGunshipHub;
struct FGroundView;

/** What a soldier needs to know, and no more. Only draws, never takes input. */
class SGroundHud : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGroundHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AGroundPawn>, Pawn)
		SLATE_ARGUMENT(TWeakObjectPtr<AGroundGunner>, Gunner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }

private:
	struct FPen;

	void HearCaption(const FText& Speaker, const FText& Words, float Seconds);
	void DrawHurt(FPen& Pen, const FGroundView& View, const FRotator& Look) const;
	void DrawCross(FPen& Pen, const FGroundView& View) const;
	void DrawRifle(FPen& Pen, const FGroundView& View) const;
	void DrawTask(FPen& Pen, const UGunshipHub& Hub, const FGroundView& View) const;
	void DrawPlaces(FPen& Pen, const UGunshipHub& Hub, const FVector& Eye, const FRotator& Look, const FGroundView& View) const;
	void DrawStrikes(FPen& Pen, const FGroundView& View) const;
	void DrawCaptions(FPen& Pen) const;

	TWeakObjectPtr<AGroundPawn> Pawn;
	TWeakObjectPtr<AGroundGunner> Gunner;

	FString Speaker;
	FString Words;
	double CaptionEnds = 0.0;
};
