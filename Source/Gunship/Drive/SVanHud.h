#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class ADriveVan;
class FSensorPaint;
class FVanNavigator;

/** The paper map around this place, north up, with a van that looks along Ahead. */
void DrawVanMap(FSensorPaint& Pen, const FVector2f& Middle, float Side, double Reach, const FVanNavigator& Way, const FVector& Place, const FVector& Ahead);

/** What the driver has: speed, fuel, compass, the friend's words, and the paper map while the van stands. */
class SVanHud : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SVanHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ADriveVan>, Driver)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) { Driver = InArgs._Driver; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void DrawBoard(FSensorPaint& Pen) const;
	void DrawMap(FSensorPaint& Pen) const;
	void DrawKeys(FSensorPaint& Pen) const;

	TWeakObjectPtr<ADriveVan> Driver;
};
