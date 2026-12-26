#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class AAirFlight;
class FSensorPaint;
class UGunshipHub;

/** What a pilot reads: the glass in front, the two screens on the board, marks on the world. */
class SAirHud : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SAirHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AAirFlight>, Pilot)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	struct FEye
	{
		FMatrix Matrix = FMatrix::Identity;
		FIntRect Rect;
		FVector Place = FVector::ZeroVector;
	};
	/** A part of the picture. Lines end at its edge. */
	struct FArea
	{
		FVector2f Low, High;
		bool Has(const FVector2f& P) const { return P.X >= Low.X && P.X <= High.X && P.Y >= Low.Y && P.Y <= High.Y; }
	};
	/** A screen on the board: U and V from 0 to 1. */
	struct FPane
	{
		FVector2f Corner[4];
		float Points = 11.f;
		FVector2f At(float U, float V) const { return FMath::Lerp(FMath::Lerp(Corner[0], Corner[1], U), FMath::Lerp(Corner[3], Corner[2], U), V); }
	};
	bool See(const FSensorPaint& Pen, const FEye& Eye, const FVector& World, FVector2f& Out) const;
	static void Clipped(FSensorPaint& Pen, const FArea& In, FVector2f A, FVector2f B, float Thick, const FLinearColor& Color);
	void DrawFlight(FSensorPaint& Pen, const FEye& Eye, const FArea& Area) const;
	void DrawMarks(FSensorPaint& Pen, const FEye& Eye, const UGunshipHub& Hub) const;
	void DrawMap(FSensorPaint& Pen, const FPane& Pane, const UGunshipHub& Hub) const;
	void DrawState(FSensorPaint& Pen, const FPane& Pane) const;
	void DrawWarnings(FSensorPaint& Pen) const;
	void DrawKeys(FSensorPaint& Pen, const UGunshipHub& Hub) const;

	TWeakObjectPtr<AAirFlight> Pilot;
};
