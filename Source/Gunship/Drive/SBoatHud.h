#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class ADriveBoat;
class FSensorPaint;

/** What the skipper has: speed, boost, the cross, a chart of the water, and where the crates are. */
class SBoatHud : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBoatHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ADriveBoat>, Driver)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) { Driver = InArgs._Driver; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void DrawBoard(FSensorPaint& Pen) const;
	void DrawMarks(FSensorPaint& Pen) const;
	void DrawChart(FSensorPaint& Pen) const;
	void DrawKeys(FSensorPaint& Pen) const;

	TWeakObjectPtr<ADriveBoat> Driver;
};
