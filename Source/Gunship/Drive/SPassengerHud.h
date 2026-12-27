#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class AVanPassenger;

/** For a friend in the van: the paper map, where to turn, and the rifle. */
class SPassengerHud : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPassengerHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AVanPassenger>, Rider)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) { Rider = InArgs._Rider; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TWeakObjectPtr<AVanPassenger> Rider;
};
