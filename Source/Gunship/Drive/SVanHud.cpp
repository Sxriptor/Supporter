#include "Drive/SVanHud.h"
#include "Shared/PadInput.h"

#include "Drive/DriveVan.h"
#include "Drive/VanNavigator.h"
#include "Drive/VanUnit.h"
#include "Shared/GunshipHub.h"
#include "UI/SensorPaint.h"

namespace VanHudLocal
{
	static const FLinearColor White(1.f, 1.f, 1.f), Soft(1.f, 1.f, 1.f, .55f), Amber(1.f, .62f, .12f), Red(1.f, .2f, .12f);

	/** The part of a line inside a square around the origin. */
	static bool Clip(FVector2D& A, FVector2D& B, double Half)
	{
		double From = 0.0, To = 1.0;
		const FVector2D Way = B - A;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			if (FMath::Abs(Way[Axis]) < 1e-6)
			{
				if (FMath::Abs(A[Axis]) > Half)
				{
					return false;
				}
				continue;
			}
			double In = (-Half - A[Axis]) / Way[Axis], Out = (Half - A[Axis]) / Way[Axis];
			if (In > Out)
			{
				Swap(In, Out);
			}
			From = FMath::Max(From, In);
			To = FMath::Min(To, Out);
		}
		if (From >= To)
		{
			return false;
		}
		B = A + Way * To;
		A = A + Way * From;
		return true;
	}
}

int32 SVanHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace VanHudLocal;
	const ADriveVan* Me = Driver.Get();
	const UGunshipHub* Hub = UGunshipHub::Get(Me);
	if (!Hub || !Me->GetVan() || !Me->GetNavigator() || Hub->Phase == EMissionPhase::Menu || Hub->Phase == EMissionPhase::Loading)
	{
		return LayerId;
	}
	FSensorPaint Pen(AllottedGeometry, OutDrawElements, LayerId);
	if (Hub->Phase == EMissionPhase::Briefing || Hub->Phase == EMissionPhase::Playing)
	{
		const bool bStands = FMath::Abs(Me->GetVan()->GetSpeed()) < 80.f;
		DrawBoard(Pen);
		if (Me->IsMapOpen() && bStands)
		{
			DrawMap(Pen);
		}
		else
		{
			if (Me->IsMapOpen())
			{
				Pen.Text(Pen.Size.X * .5f, Pen.Size.Y * .6f, TEXT("STOP TO READ THE MAP"), FSensorPaint::Bold(20.f), .5f, Amber);
			}
			DrawKeys(Pen);
		}
	}
	Pen.Up();
	Pen.Text(Pen.Size.X * .5f, 34.f, Hub->Objective.ToString().ToUpper(), FSensorPaint::Mono(13.f, 60), .5f, White);
	const FString Said = Me->GetSaid();
	if (!Said.IsEmpty())
	{
		Pen.Text(Pen.Size.X * .5f, 112.f, Said, FSensorPaint::Bold(17.f), .5f, White);
	}
	return Pen.GetLayer();
}

void SVanHud::DrawBoard(FSensorPaint& Pen) const
{
	using namespace VanHudLocal;
	const ADriveVan& Me = *Driver;
	const AVanUnit& Van = *Me.GetVan();
	const float X = Pen.Size.X * .5f, Low = Pen.Size.Y;

	// Compass
	const float Heading = FRotator::ClampAxis(static_cast<float>(Me.GetActorRotation().Yaw));
	for (int32 Mark = 0; Mark < 24; ++Mark)
	{
		const float Off = FMath::FindDeltaAngleDegrees(Heading, Mark * 15.f);
		if (FMath::Abs(Off) > 50.f)
		{
			continue;
		}
		static const TCHAR* const Names[8] = {TEXT("N"), TEXT("NE"), TEXT("E"), TEXT("SE"), TEXT("S"), TEXT("SW"), TEXT("W"), TEXT("NW")};
		const float At = X + Off * 5.f;
		if (Mark % 3 == 0)
		{
			Pen.Text(At, 62.f, Names[Mark / 3], FSensorPaint::Bold(14.f), .5f, White);
		}
		else
		{
			Pen.Line({At, 68.f}, {At, 78.f}, 1.5f, Soft);
		}
	}
	Pen.Line({X, 84.f}, {X, 94.f}, 2.f, Amber);

	// The friend's last word, so nobody has to remember it
	const FVanNavigator& Way = *Me.GetNavigator();
	if (!Way.Next.IsEmpty() && !(Me.IsMapOpen() && FMath::Abs(Van.GetSpeed()) < 80.f))
	{
		Pen.Text(X, Low - 196.f, Way.Next, FSensorPaint::Bold(22.f), .5f, Way.bTurnBack ? Amber : White);
	}

	// Speed, fuel, and how much the van can still take
	Pen.Text(X - 12.f, Low - 92.f, FString::Printf(TEXT("%.0f"), FMath::Abs(Van.GetSpeed()) * .036f), FSensorPaint::Heavy(40.f), 1.f, White);
	Pen.Text(X, Low - 66.f, Van.GetSpeed() < -30.f ? TEXT("KM/H  R") : TEXT("KM/H"), FSensorPaint::Mono(14.f), 0.f, Soft);
	const auto Gauge = [&](float Left, const TCHAR* Name, float Part)
	{
		const FLinearColor Color = Part < .15f ? Red : Part < .35f ? Amber : White;
		Pen.Text(Left, Low - 84.f, Name, FSensorPaint::Mono(13.f), 0.f, Soft);
		Pen.Frame(Left, Low - 60.f, 170.f, 14.f, 1.5f, Soft);
		Pen.Box(Left + 3.f, Low - 57.f, 164.f * FMath::Clamp(Part, 0.f, 1.f), 8.f, Color);
	};
	Gauge(X - 340.f, TEXT("FUEL"), Van.Fuel);
	Gauge(X + 170.f, TEXT("VAN"), Van.GetHealth());
	if (Van.Fuel <= 0.f)
	{
		Pen.Text(X, Low - 236.f, PadInput::Say(TEXT("OUT OF FUEL   HOLD E TO TAKE THE TAPE AND WALK"), TEXT("OUT OF FUEL   HOLD B TO TAKE THE TAPE AND WALK")), FSensorPaint::Bold(18.f), .5f, Red);
	}
}

void SVanHud::DrawMap(FSensorPaint& Pen) const
{
	const float Side = FMath::Min(Pen.Size.Y - 260.f, 800.f);
	// 1.1 km across
	DrawVanMap(Pen, FVector2f(Pen.Size.X * .5f, 130.f + Side * .5f), Side, 55000.0, *Driver->GetNavigator(), Driver->GetActorLocation(), Driver->GetActorForwardVector());
}

void DrawVanMap(FSensorPaint& Pen, const FVector2f& Middle, float Side, double Reach, const FVanNavigator& Way, const FVector& Place, const FVector& Ahead)
{
	using namespace VanHudLocal;
	const float Half = Side * .5f;
	const FLinearColor Paper(.60f, .51f, .35f, .97f), Ink(.015f, .012f, .01f), Street(.13f, .10f, .07f), Grease(.62f, .01f, .006f);
	Pen.bShadow = false;
	Pen.Box(Middle.X - Half - 14.f, Middle.Y - Half - 14.f, Side + 28.f, Side + 28.f, Paper);
	Pen.Up();
	// The folds
	for (const float Fold : {-.33f, 0.f, .33f})
	{
		Pen.Line({Middle.X + Side * Fold, Middle.Y - Half - 14.f}, {Middle.X + Side * Fold, Middle.Y + Half + 14.f}, 1.f, FLinearColor(.42f, .35f, .23f));
		Pen.Line({Middle.X - Half - 14.f, Middle.Y + Side * Fold}, {Middle.X + Half + 14.f, Middle.Y + Side * Fold}, 1.f, FLinearColor(.42f, .35f, .23f));
	}
	// Names stay on the paper: right of the middle they end where they would begin, and low down they stand above
	const auto Name = [&](const FVector2f& P, float Off, const FString& Words)
	{
		const bool bRight = P.X > Middle.X, bLow = P.Y > Middle.Y + Half - 34.f;
		Pen.Text(P.X + (bRight ? -Off : Off), P.Y - (bLow ? 22.f : 9.f), Words, FSensorPaint::Bold(Side < 500.f ? 11.f : 13.f), bRight ? 1.f : 0.f, Ink);
	};
	const FVector2D Here(Place);
	const double Scale = Half / Reach;
	const auto Put = [&](const FVector2D& Local) { return FVector2f(Middle.X + static_cast<float>(Local.Y * Scale), Middle.Y - static_cast<float>(Local.X * Scale)); };
	const auto Stroke = [&](const FVector2D& From, const FVector2D& To, float Thick, const FLinearColor& Color)
	{
		FVector2D A = From - Here, B = To - Here;
		if (Clip(A, B, Reach))
		{
			Pen.Line(Put(A), Put(B), Thick, Color);
		}
	};
	for (const FRoadGraph::FEdge& Edge : Way.Roads.Edges)
	{
		Stroke(Way.Roads.Nodes[Edge.A], Way.Roads.Nodes[Edge.B], Edge.Width > 750.0 ? 4.f : 2.2f, Street);
	}
	Pen.Up();
	for (int32 Index = 1; Index < Way.Line.Num(); ++Index)
	{
		Stroke(Way.Line[Index - 1], Way.Line[Index], 5.f, Grease.CopyWithNewOpacity(.8f));
	}
	Pen.Up();
	if (Way.bKnown)
	{
		const FRoadGraph::FEdge& Edge = Way.Roads.Edges[Way.Closed];
		const FVector2D At = (Way.Roads.Nodes[Edge.A] + Way.Roads.Nodes[Edge.B]) * .5 - Here;
		if (At.GetAbsMax() < Reach)
		{
			const FVector2f P = Put(At);
			Pen.Line(P + FVector2f(-11, -11), P + FVector2f(11, 11), 5.f, Ink);
			Pen.Line(P + FVector2f(-11, 11), P + FVector2f(11, -11), 5.f, Ink);
			Name(P, 18.f, TEXT("BURNING BUS"));
		}
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FVector2D At = FVector2D(Way.GetExit(Index)) - Here;
		// Outside the sheet it stands at the edge
		const FVector2D Shown = At * FMath::Min(1.0, Reach * .96 / FMath::Max(At.GetAbsMax(), 1.0));
		const FVector2f P = Put(Shown);
		Pen.Diamond(P, 11.f, 4.f, Ink);
		Name(P, 17.f, FString::Printf(TEXT("CAR %d  %.0f M"), Index + 1, At.Size() * .01));
	}
	const FVector2D Nose = FVector2D(Ahead).GetSafeNormal();
	const FVector2f F(static_cast<float>(Nose.Y), -static_cast<float>(Nose.X)), R(-F.Y, F.X);
	Pen.Path({Middle + F * 17.f, Middle - F * 11.f + R * 10.f, Middle - F * 5.f, Middle - F * 11.f - R * 10.f, Middle + F * 17.f}, 4.f, FLinearColor(.02f, .12f, .45f));
	Pen.Text(Middle.X - Half, Middle.Y - Half - 6.f, TEXT("N ^"), FSensorPaint::Bold(15.f), 0.f, Ink);
	Pen.bShadow = true;
}

void SVanHud::DrawKeys(FSensorPaint& Pen) const
{
	using namespace VanHudLocal;
	if (!Driver->AreKeysShown())
	{
		return;
	}
	static const TCHAR* const Rows[][2] = {{TEXT("W S"), TEXT("GAS / BRAKE, REVERSE")}, {TEXT("A D"), TEXT("STEER")}, {TEXT("SPACE"), TEXT("HANDBRAKE")}, {TEXT("MOUSE"), TEXT("LOOK ROUND")},
		{TEXT("C"), TEXT("LOOK BACK")}, {TEXT("V"), TEXT("INSIDE / OUTSIDE")}, {TEXT("TAB"), TEXT("MAP, ONLY WHEN STOPPED")}, {TEXT("L"), TEXT("HEADLIGHTS")}, {TEXT("N"), TEXT("NIGHT VISION")},
		{TEXT("HOLD E"), TEXT("LEAVE THE VAN FOR GOOD")}, {TEXT("H"), TEXT("KEYS")}};
	static const TCHAR* const PadRows[][2] = {{TEXT("RT / LT"), TEXT("GAS / BRAKE, REVERSE")}, {TEXT("L STICK"), TEXT("STEER")}, {TEXT("A"), TEXT("HANDBRAKE")}, {TEXT("R STICK"), TEXT("LOOK ROUND")},
		{TEXT("R3"), TEXT("LOOK BACK")}, {TEXT("RB"), TEXT("INSIDE / OUTSIDE")}, {TEXT("Y"), TEXT("MAP, ONLY WHEN STOPPED")}, {TEXT("X"), TEXT("HEADLIGHTS")}, {TEXT("PAD UP"), TEXT("NIGHT VISION")},
		{TEXT("HOLD B"), TEXT("LEAVE THE VAN FOR GOOD")}, {TEXT("VIEW"), TEXT("KEYS")}};
	static_assert(UE_ARRAY_COUNT(PadRows) == UE_ARRAY_COUNT(Rows));
	const auto& Shown = PadInput::bInUse ? PadRows : Rows;
	const FSlateFontInfo Font = FSensorPaint::Mono(12.f);
	const float X = 28.f, Top = 150.f;
	Pen.Box(X - 10.f, Top - 10.f, 350.f, UE_ARRAY_COUNT(Rows) * 21.f + 18.f, FLinearColor(0.f, 0.f, 0.f, .5f));
	for (int32 Row = 0; Row < UE_ARRAY_COUNT(Rows); ++Row)
	{
		Pen.Text(X, Top + Row * 21.f, Shown[Row][0], Font, 0.f, Amber);
		Pen.Text(X + 92.f, Top + Row * 21.f, Shown[Row][1], Font, 0.f, White);
	}
}
