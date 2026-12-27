#include "Ground/SGroundHud.h"
#include "Shared/PadInput.h"

#include "Brushes/SlateColorBrush.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Ground/GroundGunner.h"
#include "Ground/GroundPawn.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Shared/GunshipHub.h"
#include "Styling/CoreStyle.h"

namespace GroundHudLocal
{
	static const FLinearColor Ink(0.92f, 0.95f, 0.92f, 0.92f);
	static const FLinearColor Dim(0.92f, 0.95f, 0.92f, 0.55f);
	static const FLinearColor Ours(0.35f, 0.85f, 0.95f, 0.95f);
	static const FLinearColor Warn(1.f, 0.42f, 0.08f, 0.95f);
	static const FLinearColor Blood(0.6f, 0.f, 0.f, 1.f);
	static constexpr float Edge = 48.f;

	static FSlateFontInfo Font(const TCHAR* Face, float Points, int32 Spacing = 0)
	{
		FSlateFontInfo Made = FCoreStyle::GetDefaultFontStyle(FName(Face), Points);
		Made.LetterSpacing = Spacing;
		Made.OutlineSettings = FFontOutlineSettings(1, FLinearColor(0.f, 0.f, 0.f, 0.6f));
		return Made;
	}
}

/** Draws in a space that is 1080 high. */
struct SGroundHud::FPen
{
	FPen(const FGeometry& InGeometry, FSlateWindowElementList& InOut, int32 InLayer) : Geometry(InGeometry), Out(InOut), Layer(InLayer)
	{
		const FVector2f Local(Geometry.GetLocalSize());
		Scale = FMath::Max(FMath::Min(Local.X / 1600.f, Local.Y / 1080.f), 0.05f);
		Size = Local / Scale;
	}

	void Box(float X, float Y, float W, float H, const FLinearColor& Color)
	{
		static const FSlateColorBrush White(FLinearColor::White);
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(Scale, FVector2f(X, Y) * Scale)), &White, ESlateDrawEffect::None, Color);
	}

	void Lines(TArray<FVector2f> Points, float Thick, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Scale)), MoveTemp(Points), ESlateDrawEffect::None, Color, true, FMath::Max(Thick * Geometry.Scale * Scale, 1.f));
	}

	/** Color on the left or top, clear on the other side. bBack turns it around. */
	void Fade(float X, float Y, float W, float H, const FLinearColor& Color, bool bSideways, bool bBack)
	{
		TArray<FSlateGradientStop> Stops;
		Stops.Add(FSlateGradientStop(FVector2f(0.f, 0.f), Color.CopyWithNewOpacity(bBack ? 0.f : Color.A)));
		Stops.Add(FSlateGradientStop(FVector2f(W, H), Color.CopyWithNewOpacity(bBack ? Color.A : 0.f)));
		FSlateDrawElement::MakeGradient(Out, Layer, Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(Scale, FVector2f(X, Y) * Scale)), MoveTemp(Stops), bSideways ? Orient_Vertical : Orient_Horizontal);
	}

	float Text(float X, float Y, const FString& Words, const FSlateFontInfo& Font, float Align, const FLinearColor& Color)
	{
		if (Words.IsEmpty())
		{
			return 0.f;
		}
		const FVector2f Room(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Words, Font));
		FSlateDrawElement::MakeText(Out, Layer + 1, Geometry.ToPaintGeometry(Room, FSlateLayoutTransform(Scale, FVector2f(X - Room.X * Align, Y) * Scale)), Words, Font, ESlateDrawEffect::None, Color);
		return Room.X;
	}

	void Up() { Layer += 2; }

	const FGeometry& Geometry;
	FSlateWindowElementList& Out;
	int32 Layer;
	float Scale = 1.f;
	FVector2f Size;
};

void SGroundHud::Construct(const FArguments& InArgs)
{
	Pawn = InArgs._Pawn;
	Gunner = InArgs._Gunner;
	SetVisibility(EVisibility::HitTestInvisible);
	ForceVolatile(true);
	if (UGunshipHub* Hub = UGunshipHub::Get(Pawn.Get()))
	{
		Hub->OnCaption.AddSP(this, &SGroundHud::HearCaption);
	}
}

void SGroundHud::HearCaption(const FText& InSpeaker, const FText& InWords, float Seconds)
{
	Speaker = InSpeaker.ToString().ToUpper();
	Words = InWords.ToString();
	const UWorld* World = Pawn.IsValid() ? Pawn->GetWorld() : nullptr;
	CaptionEnds = (World ? World->GetTimeSeconds() : 0.0) + FMath::Max(Seconds, 1.5f);
}

int32 SGroundHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const AGroundPawn* Me = Pawn.Get();
	const UGunshipHub* Hub = UGunshipHub::Get(Me);
	const APlayerController* Player = Me ? Cast<APlayerController>(Me->GetController()) : nullptr;
	if (!Hub || !Player)
	{
		return LayerId;
	}
	FPen Pen(AllottedGeometry, OutDrawElements, LayerId);
	const bool bPlaying = Hub->Phase == EMissionPhase::Briefing || Hub->Phase == EMissionPhase::Playing;
	if (bPlaying)
	{
		FVector Eye;
		FRotator Look;
		Player->GetPlayerViewPoint(Eye, Look);
		const FGroundView View = Me->GetView();
		DrawHurt(Pen, View, Look);
		Pen.Up();
		DrawPlaces(Pen, *Hub, Eye, Look, View);
		Pen.Up();
		if (!View.bDown && !View.bAboard)
		{
			DrawCross(Pen, View);
			DrawRifle(Pen, View);
			DrawStrikes(Pen, View);
		}
		DrawTask(Pen, *Hub, View);
	}
	Pen.Up();
	DrawCaptions(Pen);
	return Pen.Layer + 2;
}

void SGroundHud::DrawHurt(FPen& Pen, const FGroundView& View, const FRotator& Look) const
{
	using namespace GroundHudLocal;
	const float Now = FMath::Clamp(1.f - View.SinceHurt / 0.8f, 0.f, 1.f);
	const float Red = View.bDown ? 0.75f : FMath::Clamp((1.f - View.Health) * 0.4f + Now * 0.35f, 0.f, 0.9f);
	if (Red > 0.02f)
	{
		const FLinearColor Color = Blood.CopyWithNewOpacity(Red);
		const float W = Pen.Size.X * 0.2f, H = Pen.Size.Y * 0.24f;
		Pen.Fade(0.f, 0.f, W, Pen.Size.Y, Color, true, false);
		Pen.Fade(Pen.Size.X - W, 0.f, W, Pen.Size.Y, Color, true, true);
		Pen.Fade(0.f, 0.f, Pen.Size.X, H, Color, false, false);
		Pen.Fade(0.f, Pen.Size.Y - H, Pen.Size.X, H, Color, false, true);
	}
	// Bullets going by make the edges dark
	if (View.Suppressed > 0.05f)
	{
		const FLinearColor Color(0.f, 0.f, 0.f, View.Suppressed * 0.55f);
		const float W = Pen.Size.X * 0.16f;
		Pen.Fade(0.f, 0.f, W, Pen.Size.Y, Color, true, false);
		Pen.Fade(Pen.Size.X - W, 0.f, W, Pen.Size.Y, Color, true, true);
	}
	// An arc on the side it came from
	const float Arc = FMath::Clamp(1.6f - View.SinceHurt, 0.f, 1.f);
	if (Arc > 0.f && !View.HurtFrom.IsNearlyZero() && !View.bDown)
	{
		const float Way = static_cast<float>(FMath::DegreesToRadians(View.HurtFrom.Rotation().Yaw - Look.Yaw)) - UE_HALF_PI;
		TArray<FVector2f> Points;
		for (int32 Index = -5; Index <= 5; ++Index)
		{
			const float Angle = Way + Index * 0.06f;
			Points.Add(Pen.Size * 0.5f + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * 190.f);
		}
		Pen.Lines(MoveTemp(Points), 7.f, FLinearColor(0.9f, 0.05f, 0.02f, Arc));
	}
}

void SGroundHud::DrawCross(FPen& Pen, const FGroundView& View) const
{
	using namespace GroundHudLocal;
	const FVector2f Middle = Pen.Size * 0.5f;
	if (View.Aim > 0.85f)
	{
		// The dot in the sight
		const FLinearColor Dot(1.f, 0.08f, 0.04f, 0.95f);
		Pen.Box(Middle.X - 1.5f, Middle.Y - 1.5f, 3.f, 3.f, Dot);
		if (View.RoundsFull == 30)
		{
			for (float Side : {-1.f, 1.f})
				Pen.Box(Middle.X + Side * 15.f - 4.f, Middle.Y - 1.f, 8.f, 2.f, Dot);
			Pen.Box(Middle.X - 1.f, Middle.Y + 11.f, 2.f, 8.f, Dot);
		}
	}
	else if (View.Reload < 0.f)
	{
		// As far apart as the bullets may go
		const float Off = FMath::Tan(FMath::DegreesToRadians(View.Spread)) / FMath::Tan(FMath::DegreesToRadians(View.Fov * 0.5f)) * Pen.Size.X * 0.5f;
		const FLinearColor Color = Ink.CopyWithNewOpacity(0.85f * (1.f - View.Aim));
		const float Long = 11.f, Thick = 2.f;
		Pen.Box(Middle.X - Off - Long, Middle.Y - 1.f, Long, Thick, Color);
		Pen.Box(Middle.X + Off, Middle.Y - 1.f, Long, Thick, Color);
		Pen.Box(Middle.X - 1.f, Middle.Y - Off - Long, Thick, Long, Color);
		Pen.Box(Middle.X - 1.f, Middle.Y + Off, Thick, Long, Color);
	}
	const bool bKill = View.SinceKill < 0.4f;
	if (View.SinceHit < 0.18f || bKill)
	{
		const FLinearColor Color = bKill ? FLinearColor(1.f, 0.15f, 0.05f, 1.f) : Ink;
		const float In = bKill ? 9.f : 7.f, Far = bKill ? 22.f : 16.f;
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FVector2f Way(Corner & 1 ? 1.f : -1.f, Corner & 2 ? 1.f : -1.f);
			Pen.Lines({Middle + Way * In, Middle + Way * Far}, 2.5f, Color);
		}
	}
}

void SGroundHud::DrawRifle(FPen& Pen, const FGroundView& View) const
{
	using namespace GroundHudLocal;
	const float Right = Pen.Size.X - Edge, Bottom = Pen.Size.Y - Edge;
	const bool bLow = View.Rounds <= View.RoundsFull / 4;
	Pen.Text(Right, Bottom - 108.f, View.RoundsFull == 15 ? PadInput::Say(TEXT("PISTOL   [Q] RIFLE"), TEXT("PISTOL   [Y] RIFLE")) : PadInput::Say(TEXT("RIFLE   [Q] PISTOL"), TEXT("RIFLE   [Y] PISTOL")), Font(TEXT("Bold"), 12.f), 1.f, Dim);
	if (View.Reload >= 0.f)
	{
		Pen.Text(Right, Bottom - 48.f, TEXT("RELOADING"), Font(TEXT("Bold"), 18.f, 60), 1.f, Ink);
		Pen.Box(Right - 170.f, Bottom - 8.f, 170.f, 4.f, Dim.CopyWithNewOpacity(0.25f));
		Pen.Box(Right - 170.f, Bottom - 8.f, 170.f * View.Reload, 4.f, Ink);
	}
	else
	{
		const float Width = Pen.Text(Right, Bottom - 34.f, FString::Printf(TEXT("/ %d"), View.RoundsFull), Font(TEXT("Bold"), 16.f), 1.f, Dim);
		Pen.Text(Right - Width - 10.f, Bottom - 58.f, FString::FromInt(View.Rounds), Font(TEXT("Bold"), 36.f), 1.f, bLow ? Warn : Ink);
		if (bLow)
		{
			Pen.Text(Right, Bottom - 86.f, PadInput::Say(TEXT("R  RELOAD"), TEXT("X  RELOAD")), Font(TEXT("Bold"), 12.f, 60), 1.f, Warn);
		}
	}
	// Health, bottom left
	const FLinearColor Color = View.Health < 0.4f ? Warn : Ink;
	Pen.Box(Edge, Bottom - 10.f, 220.f, 6.f, Dim.CopyWithNewOpacity(0.22f));
	Pen.Box(Edge, Bottom - 10.f, 220.f * FMath::Clamp(View.Health, 0.f, 1.f), 6.f, Color);
	Pen.Text(Edge, Bottom - 38.f, View.bCrouched ? TEXT("HEALTH   CROUCHED") : TEXT("HEALTH"), Font(TEXT("Bold"), 11.f, 80), 0.f, Dim);
}

void SGroundHud::DrawTask(FPen& Pen, const UGunshipHub& Hub, const FGroundView& View) const
{
	using namespace GroundHudLocal;
	// The mission talks to the plane. Seen from here it is something else
	FString Task = Hub.Objective.ToString();
	Task.ReplaceInline(TEXT("Cover the squad to"), TEXT("Move with the squad to"));
	Task.ReplaceInline(TEXT("Cover the squad while it boards"), TEXT("Get into the helicopter"));
	Task.ReplaceInline(TEXT("Find the squad: look for the blinking strobes"), TEXT("Stay with your squad, listen to the briefing"));
	if (!Task.IsEmpty())
	{
		Pen.Box(Edge, Edge, 4.f, 40.f, Ours);
		Pen.Text(Edge + 16.f, Edge - 3.f, TEXT("TASK"), Font(TEXT("Bold"), 10.f, 120), 0.f, Dim);
		Pen.Text(Edge + 16.f, Edge + 15.f, Task, Font(TEXT("Bold"), 15.f), 0.f, Ink);
	}
	const float Right = Pen.Size.X - Edge;
	Pen.Text(Right, Edge - 3.f, FString::Printf(TEXT("SQUAD  %d / %d"), Hub.SquadAlive, Hub.SquadTotal), Font(TEXT("Bold"), 14.f, 40), 1.f, Hub.SquadAlive <= 2 ? Warn : Ink);
	Pen.Text(Right, Edge + 22.f, FString::Printf(TEXT("YOUR KILLS  %d"), View.Kills), Font(TEXT("Bold"), 11.f, 40), 1.f, Dim);

	const float X = Pen.Size.X * 0.5f, Y = Pen.Size.Y * 0.5f;
	if (View.bDown)
	{
		Pen.Text(X, Y - 60.f, TEXT("YOU ARE DOWN"), Font(TEXT("Black"), 34.f, 80), 0.5f, Ink);
		Pen.Text(X, Y + 2.f, Hub.SquadAlive > 0 ? TEXT("You go on as the next one in the squad") : TEXT("There is nobody left"), Font(TEXT("Regular"), 15.f), 0.5f, Ink);
	}
	else if (View.bAboard)
	{
		Pen.Text(X, Pen.Size.Y - 190.f, TEXT("ON BOARD"), Font(TEXT("Black"), 24.f, 80), 0.5f, Ink);
	}
	if (View.NoteAge < 3.f && !View.bDown)
	{
		Pen.Text(X, Y + 130.f, View.Note, Font(TEXT("Bold"), 14.f, 60), 0.5f, Ink.CopyWithNewOpacity(FMath::Clamp(3.f - View.NoteAge, 0.f, 1.f)));
	}
}

void SGroundHud::DrawPlaces(FPen& Pen, const UGunshipHub& Hub, const FVector& Eye, const FRotator& Look, const FGroundView& View) const
{
	using namespace GroundHudLocal;
	const float Wide = FMath::Tan(FMath::DegreesToRadians(View.Fov * 0.5f));
	// False behind the camera. At is kept inside the picture
	const auto Project = [&](const FVector& Place, FVector2f& At, bool& bInside)
	{
		FVector Local = Look.UnrotateVector(Place - Eye);
		const bool bAhead = Local.X > 10.0;
		const double Depth = FMath::Max(FMath::Abs(Local.X), 10.0);
		const float Half = Pen.Size.X * 0.5f;
		At = Pen.Size * 0.5f + FVector2f(static_cast<float>(Local.Y / Depth), static_cast<float>(-Local.Z / Depth)) / Wide * Half;
		if (!bAhead)
		{
			At = FVector2f(Local.Y > 0.0 ? Pen.Size.X : 0.f, Pen.Size.Y * 0.5f);
		}
		const FVector2f Kept(FMath::Clamp(At.X, Edge + 30.f, Pen.Size.X - Edge - 30.f), FMath::Clamp(At.Y, 150.f, Pen.Size.Y - 220.f));
		bInside = bAhead && Kept.Equals(At, 0.5f);
		At = Kept;
	};

	if (!Hub.ObjectivePlace.IsZero() && !View.bAboard)
	{
		FVector2f At;
		bool bInside = false;
		Project(Hub.ObjectivePlace + FVector(0, 0, 260), At, bInside);
		const float R = 9.f;
		Pen.Lines({At + FVector2f(0.f, -R), At + FVector2f(R, 0.f), At + FVector2f(0.f, R), At + FVector2f(-R, 0.f), At + FVector2f(0.f, -R)}, 2.5f, Ours);
		const double Meters = FVector::Dist2D(Hub.ObjectivePlace, Eye) / 100.0;
		Pen.Text(At.X, At.Y + 13.f, FString::Printf(TEXT("%.0f m"), Meters), Font(TEXT("Bold"), 11.f), 0.5f, Ours);
	}
	if (!Hub.Force)
	{
		return;
	}
	// The others of the squad, so that nobody shoots at them or loses them
	const AUnitBase* Mine = Pawn.IsValid() ? Pawn->GetStandIn() : nullptr;
	TArray<AUnitBase*> Squad;
	Hub.Force->GetUnits(ETeam::Friendly, Squad);
	for (const AUnitBase* Unit : Squad)
	{
		if (!Unit || Unit == Mine || Unit->IsHidden())
		{
			continue;
		}
		FVector2f At;
		bool bInside = false;
		Project(Unit->GetActorLocation() + FVector(0, 0, 262), At, bInside);
		if (bInside)
		{
			Pen.Lines({At + FVector2f(-6.f, -7.f), At, At + FVector2f(6.f, -7.f)}, 2.5f, Unit->GetHealth() < 0.5f ? Warn : Ours);
		}
	}
}

void SGroundHud::DrawStrikes(FPen& Pen, const FGroundView& View) const
{
	using namespace GroundHudLocal;
	const AGroundGunner* Plane = Gunner.Get();
	if (!Plane)
	{
		return;
	}
	const float Impact = Plane->GetTimeToImpact();
	if (Impact >= 0.f)
	{
		Pen.Text(Pen.Size.X * 0.5f, Pen.Size.Y - Edge - 92.f, FString::Printf(TEXT("IMPACT IN %.1f"), Impact), Font(TEXT("Bold"), 16.f, 60), 0.5f, Warn);
	}
	// A soldier has no gun panel of a plane before the eyes: only while asking for a strike
	const float Show = FMath::Clamp(4.5f - View.StrikeAge, 0.f, 1.f);
	if (Show <= 0.f)
	{
		return;
	}
	const auto Faded = [Show](FLinearColor Color) { Color.A *= Show; return Color; };
	static const TCHAR* const Names[3] = {TEXT("25 MM"), TEXT("40 MM"), TEXT("105 MM")};
	const float Width = 118.f, Gap = 10.f;
	const float Y = Pen.Size.Y - Edge - 34.f;
	float X = Pen.Size.X * 0.5f - (Width * 3.f + Gap * 2.f) * 0.5f;
	Pen.Text(Pen.Size.X * 0.5f, Y - 26.f, PadInput::Say(TEXT("RADIO AN AIRSTRIKE   F  MARK TARGET"), TEXT("RADIO AN AIRSTRIKE   LB  GUN   RB  MARK TARGET")), Font(TEXT("Bold"), 10.f, 100), 0.5f, Faded(Dim));
	for (int32 Gun = 0; Gun < 3; ++Gun, X += Width + Gap)
	{
		const float Ready = Plane->GetReady(Gun);
		const bool bChosen = Gun == View.StrikeGun;
		Pen.Box(X, Y, Width, 34.f, Faded(FLinearColor(0.f, 0.f, 0.f, bChosen ? 0.6f : 0.35f)));
		if (bChosen)
		{
			Pen.Box(X, Y, Width, 2.f, Faded(Ink));
		}
		Pen.Box(X, Y + 31.f, Width * Ready, 3.f, Faded(Ready >= 1.f ? Ours : Warn));
		Pen.Text(X + 9.f, Y + 7.f, FString::Printf(TEXT("%d  %s"), Gun + 1, Names[Gun]), Font(TEXT("Bold"), 12.f, 30), 0.f, Faded(Ready < 1.f ? Dim : bChosen ? Ink : Dim.CopyWithNewOpacity(0.75f)));
	}
}

void SGroundHud::DrawCaptions(FPen& Pen) const
{
	using namespace GroundHudLocal;
	const UWorld* World = Pawn.IsValid() ? Pawn->GetWorld() : nullptr;
	if (!World || World->GetTimeSeconds() > CaptionEnds || Words.IsEmpty())
	{
		return;
	}
	const float Y = Pen.Size.Y - 200.f;
	Pen.Text(Pen.Size.X * 0.5f, Y, Speaker, Font(TEXT("Bold"), 10.f, 120), 0.5f, Ours);
	Pen.Text(Pen.Size.X * 0.5f, Y + 18.f, Words, Font(TEXT("Regular"), 15.f), 0.5f, Ink);
}
