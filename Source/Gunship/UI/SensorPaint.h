#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Geometry.h"

class FSlateWindowElementList;

/**
 * Draws the overlay of the gun camera: lines, boxes and text in a space that is 1080 high (and wider or narrower with the window),
 * so everything looks the same and stays sharp at every resolution. Lives for one OnPaint.
 */
class FSensorPaint
{
public:
	FSensorPaint(const FGeometry& InGeometry, FSlateWindowElementList& InOut, int32 InLayer);

	/** From mouse events. */
	static FVector2f ToDesign(const FGeometry& Of, const FVector2f& ScreenPosition);
	/** From pixels of the game viewport. */
	FVector2f FromPixels(const FVector2D& Pixels) const;

	/** The window in design units. */
	FVector2f Size = FVector2f(1920.f, 1080.f);
	/** Everything is multiplied by it. */
	float Opacity = 1.f;
	/** Thin dark edge, so that white stays readable on a bright desert. */
	bool bShadow = true;
	/** Black on white, for the bright black hot picture. */
	bool bNegative = false;

	void Box(float X, float Y, float W, float H, const FLinearColor& Color = FLinearColor::White);
	/** Only the edge. */
	void Frame(float X, float Y, float W, float H, float Thick, const FLinearColor& Color = FLinearColor::White);
	/** The four corners of a box, each arm this long. */
	void Corners(float X, float Y, float W, float H, float Arm, float Thick, const FLinearColor& Color = FLinearColor::White);
	void Line(const FVector2f& From, const FVector2f& To, float Thick, const FLinearColor& Color = FLinearColor::White);
	void Path(TArray<FVector2f> Points, float Thick, const FLinearColor& Color = FLinearColor::White);
	void Diamond(const FVector2f& At, float Radius, float Thick, const FLinearColor& Color = FLinearColor::White);
	/** Dark on the left (or top), clear on the other side. */
	void Fade(float X, float Y, float W, float H, const FLinearColor& From, const FLinearColor& To, bool bSideways);
	/** Y is the top. Align: 0 starts at X, 0.5 is centred on X, 1 ends at X. Returns the width. */
	float Text(float X, float Y, const FString& Words, const FSlateFontInfo& Font, float Align = 0.f, const FLinearColor& Color = FLinearColor::White);

	static FVector2f Measure(const FString& Words, const FSlateFontInfo& Font);
	/** The readouts. */
	static FSlateFontInfo Mono(float Points, int32 Spacing = 0);
	static FSlateFontInfo Bold(float Points, int32 Spacing = 0);
	/** Titles. */
	static FSlateFontInfo Heavy(float Points, int32 Spacing = 0);

	/** Things drawn after this lie over things drawn before. */
	void Up() { Layer += 2; }
	int32 GetLayer() const { return Layer + 2; }

private:
	void RawBox(float X, float Y, float W, float H, const FLinearColor& Color, int32 InLayer);
	FLinearColor Tint(const FLinearColor& Color) const
	{
		const FLinearColor Shown = bNegative ? FLinearColor(1.f - Color.R, 1.f - Color.G, 1.f - Color.B) : Color;
		// Dark on light needs more weight than light on dark
		return Shown.CopyWithNewOpacity((bNegative && Color.A > 0.5f ? FMath::Max(Color.A, 0.95f) : Color.A) * Opacity);
	}

	const FGeometry& Geometry;
	FSlateWindowElementList& Out;
	int32 Layer = 0;
	/** Design units to the widget's own. */
	float Scale = 1.f;
};
