#include "UI/SensorPaint.h"

#include "Brushes/SlateColorBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace SensorPaintLocal
{
	static float ScaleFor(const FVector2f& LocalSize)
	{
		// A narrow window shrinks things instead of letting the sides run into each other
		return FMath::Max(FMath::Min(LocalSize.X / 1600.f, LocalSize.Y / 1080.f), 0.05f);
	}

	static const FSlateBrush* White()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	static FSlateFontInfo MakeFont(const FName Face, float Points, int32 Spacing)
	{
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Face, Points);
		Font.LetterSpacing = Spacing;
		return Font;
	}
}

FSensorPaint::FSensorPaint(const FGeometry& InGeometry, FSlateWindowElementList& InOut, int32 InLayer)
	: Geometry(InGeometry), Out(InOut), Layer(InLayer)
{
	const FVector2f Local(Geometry.GetLocalSize());
	Scale = SensorPaintLocal::ScaleFor(Local);
	Size = Local / Scale;
}

FVector2f FSensorPaint::ToDesign(const FGeometry& Of, const FVector2f& ScreenPosition)
{
	const FVector2f Local(Of.AbsoluteToLocal(ScreenPosition));
	return Local / SensorPaintLocal::ScaleFor(FVector2f(Of.GetLocalSize()));
}

FVector2f FSensorPaint::FromPixels(const FVector2D& Pixels) const
{
	return FVector2f(Pixels) / FMath::Max(Geometry.Scale * Scale, 0.01f);
}

void FSensorPaint::RawBox(float X, float Y, float W, float H, const FLinearColor& Color, int32 InLayer)
{
	FSlateDrawElement::MakeBox(Out, InLayer, Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(Scale, FVector2f(X, Y) * Scale)),
		SensorPaintLocal::White(), ESlateDrawEffect::None, Tint(Color));
}

void FSensorPaint::Box(float X, float Y, float W, float H, const FLinearColor& Color)
{
	if (W <= 0.f || H <= 0.f)
	{
		return;
	}
	if (bShadow)
	{
		RawBox(X - 1.f, Y - 1.f, W + 2.f, H + 2.f, FLinearColor(0.f, 0.f, 0.f, 0.45f * Color.A), Layer);
	}
	RawBox(X, Y, W, H, Color, Layer + 1);
}

void FSensorPaint::Frame(float X, float Y, float W, float H, float Thick, const FLinearColor& Color)
{
	Box(X, Y, W, Thick, Color);
	Box(X, Y + H - Thick, W, Thick, Color);
	Box(X, Y + Thick, Thick, H - Thick * 2.f, Color);
	Box(X + W - Thick, Y + Thick, Thick, H - Thick * 2.f, Color);
}

void FSensorPaint::Corners(float X, float Y, float W, float H, float Arm, float Thick, const FLinearColor& Color)
{
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		const bool bRight = (Corner & 1) != 0;
		const bool bBottom = (Corner & 2) != 0;
		Box(bRight ? X + W - Arm : X, bBottom ? Y + H - Thick : Y, Arm, Thick, Color);
		Box(bRight ? X + W - Thick : X, bBottom ? Y + H - Arm : Y + Thick, Thick, Arm - Thick, Color);
	}
}

void FSensorPaint::Path(TArray<FVector2f> Points, float Thick, const FLinearColor& Color)
{
	const FPaintGeometry Whole = Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Scale));
	// Slate wants the thickness in pixels
	const float Pixels = Geometry.Scale * Scale;
	if (bShadow)
	{
		FSlateDrawElement::MakeLines(Out, Layer, Whole, Points, ESlateDrawEffect::None, Tint(FLinearColor(0.f, 0.f, 0.f, 0.45f * Color.A)), true, (Thick + 2.f) * Pixels);
	}
	FSlateDrawElement::MakeLines(Out, Layer + 1, Whole, MoveTemp(Points), ESlateDrawEffect::None, Tint(Color), true, FMath::Max(Thick * Pixels, 1.f));
}

void FSensorPaint::Line(const FVector2f& From, const FVector2f& To, float Thick, const FLinearColor& Color)
{
	TArray<FVector2f> Points;
	Points.Add(From);
	Points.Add(To);
	Path(MoveTemp(Points), Thick, Color);
}

void FSensorPaint::Diamond(const FVector2f& At, float Radius, float Thick, const FLinearColor& Color)
{
	TArray<FVector2f> Points;
	Points.Add(At + FVector2f(0.f, -Radius));
	Points.Add(At + FVector2f(Radius, 0.f));
	Points.Add(At + FVector2f(0.f, Radius));
	Points.Add(At + FVector2f(-Radius, 0.f));
	Points.Add(At + FVector2f(0.f, -Radius));
	Path(MoveTemp(Points), Thick, Color);
}

void FSensorPaint::Fade(float X, float Y, float W, float H, const FLinearColor& From, const FLinearColor& To, bool bSideways)
{
	TArray<FSlateGradientStop> Stops;
	Stops.Add(FSlateGradientStop(FVector2f(0.f, 0.f), Tint(From)));
	Stops.Add(FSlateGradientStop(FVector2f(W, H), Tint(To)));
	// Slate calls it vertical when the stripes are, so the colour changes sideways
	FSlateDrawElement::MakeGradient(Out, Layer, Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(Scale, FVector2f(X, Y) * Scale)),
		MoveTemp(Stops), bSideways ? Orient_Vertical : Orient_Horizontal);
}

FVector2f FSensorPaint::Measure(const FString& Words, const FSlateFontInfo& Font)
{
	return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Words, Font));
}

float FSensorPaint::Text(float X, float Y, const FString& Words, const FSlateFontInfo& Font, float Align, const FLinearColor& Color)
{
	if (Words.IsEmpty())
	{
		return 0.f;
	}
	const FVector2f Room = Measure(Words, Font);
	const FVector2f At(X - Room.X * Align, Y);
	FSlateFontInfo Edged = Font;
	if (bShadow)
	{
		Edged.OutlineSettings = FFontOutlineSettings(1, bNegative ? FLinearColor(1.f, 1.f, 1.f, 0.6f) : FLinearColor(0.f, 0.f, 0.f, 0.6f));
	}
	FSlateDrawElement::MakeText(Out, Layer + 1, Geometry.ToPaintGeometry(Room, FSlateLayoutTransform(Scale, At * Scale)), Words, Edged, ESlateDrawEffect::None, Tint(Color));
	return Room.X;
}

FSlateFontInfo FSensorPaint::Mono(float Points, int32 Spacing)
{
	return SensorPaintLocal::MakeFont(TEXT("Mono"), Points, Spacing);
}

FSlateFontInfo FSensorPaint::Bold(float Points, int32 Spacing)
{
	return SensorPaintLocal::MakeFont(TEXT("Bold"), Points, Spacing);
}

FSlateFontInfo FSensorPaint::Heavy(float Points, int32 Spacing)
{
	return SensorPaintLocal::MakeFont(TEXT("Black"), Points, Spacing);
}
