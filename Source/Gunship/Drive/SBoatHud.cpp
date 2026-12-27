#include "Drive/SBoatHud.h"

#include "Drive/BoatChart.h"
#include "Drive/BoatUnit.h"
#include "Drive/DriveBoat.h"
#include "GameFramework/PlayerController.h"
#include "Shared/GunshipHub.h"
#include "Shared/PadInput.h"
#include "UI/SensorPaint.h"

namespace BoatHudLocal
{
	static const FLinearColor White(1.f, 1.f, 1.f), Soft(1.f, 1.f, 1.f, .55f), Amber(1.f, .62f, .12f), Red(1.f, .2f, .12f);
}

int32 SBoatHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace BoatHudLocal;
	const ADriveBoat* Me = Driver.Get();
	const UGunshipHub* Hub = UGunshipHub::Get(Me);
	if (!Hub || !IsValid(Me->GetBoat()) || !Me->GetChart() || Hub->Phase == EMissionPhase::Menu || Hub->Phase == EMissionPhase::Loading)
	{
		return LayerId;
	}
	FSensorPaint Pen(AllottedGeometry, OutDrawElements, LayerId);
	if (Hub->Phase == EMissionPhase::Briefing || Hub->Phase == EMissionPhase::Playing)
	{
		DrawMarks(Pen);
		Pen.Up();
		DrawBoard(Pen);
		DrawChart(Pen);
		DrawKeys(Pen);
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

void SBoatHud::DrawBoard(FSensorPaint& Pen) const
{
	using namespace BoatHudLocal;
	const ADriveBoat& Me = *Driver;
	const ABoatUnit& Boat = *Me.GetBoat();
	const float X = Pen.Size.X * .5f, Low = Pen.Size.Y, Y = Pen.Size.Y * .5f;

	// The cross, with four strokes round it for a hit
	Pen.Box(X - 1.5f, Y - 1.5f, 3.f, 3.f, White);
	for (const float Side : {-1.f, 1.f})
	{
		Pen.Line({X + Side * 9.f, Y}, {X + Side * 20.f, Y}, 2.f, White);
		Pen.Line({X, Y + Side * 9.f}, {X, Y + Side * 20.f}, 2.f, White);
		if (Me.GetSinceHit() < .12)
		{
			Pen.Line({X + Side * 8.f, Y - 8.f}, {X + Side * 18.f, Y - 18.f}, 2.5f, Red);
			Pen.Line({X + Side * 8.f, Y + 8.f}, {X + Side * 18.f, Y + 18.f}, 2.5f, Red);
		}
	}

	Pen.Text(X - 12.f, Low - 92.f, FString::Printf(TEXT("%.0f"), FMath::Abs(Boat.GetSpeed()) * .036f), FSensorPaint::Heavy(40.f), 1.f, White);
	Pen.Text(X, Low - 66.f, Boat.GetSpeed() < -30.f ? TEXT("KM/H  R") : TEXT("KM/H"), FSensorPaint::Mono(14.f), 0.f, Soft);
	const auto Gauge = [&](float Left, const TCHAR* Name, float Part, const FLinearColor& Color)
	{
		Pen.Text(Left, Low - 84.f, Name, FSensorPaint::Mono(13.f), 0.f, Soft);
		Pen.Frame(Left, Low - 60.f, 170.f, 14.f, 1.5f, Soft);
		Pen.Box(Left + 3.f, Low - 57.f, 164.f * FMath::Clamp(Part, 0.f, 1.f), 8.f, Color);
	};
	const float Hull = Boat.GetHealth();
	Gauge(X - 340.f, TEXT("BOOST"), Boat.Boost, Boat.IsBoosting() ? Amber : White);
	Gauge(X + 170.f, TEXT("BOAT"), Hull, Hull < .25f ? Red : Hull < .5f ? Amber : White);
}

void SBoatHud::DrawMarks(FSensorPaint& Pen) const
{
	using namespace BoatHudLocal;
	const APlayerController* Player = Cast<APlayerController>(Driver->GetController());
	if (!Player)
	{
		return;
	}
	const FVector Here = Driver->GetActorLocation();
	const FVector2f Middle = Pen.Size * .5f;
	const UGunshipHub* Hub = UGunshipHub::Get(Driver.Get());
	for (const FVector& Mark : Driver->Marks)
	{
		const bool bNext = Hub && FVector::Dist2D(Mark, Hub->ObjectivePlace) < 100.0;
		const FLinearColor Color = bNext ? Amber : Soft;
		const FString Way = FString::Printf(TEXT("%.0f M"), FVector::Dist2D(Mark, Here) * .01);
		FVector2D Pixels;
		if (Player->ProjectWorldLocationToScreen(Mark + FVector(0, 0, 420), Pixels, true))
		{
			const FVector2f P = Pen.FromPixels(Pixels);
			if (P.X > 40.f && P.X < Pen.Size.X - 40.f && P.Y > 130.f && P.Y < Pen.Size.Y - 130.f)
			{
				Pen.Diamond(P, bNext ? 11.f : 8.f, 2.5f, Color);
				Pen.Text(P.X, P.Y - 34.f, Way, FSensorPaint::Bold(13.f), .5f, Color);
				continue;
			}
		}
		if (bNext && Player->PlayerCameraManager)
		{
			// Off the screen: an arrow on a circle, ahead is up
			const double Turn = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(Player->PlayerCameraManager->GetCameraRotation().Yaw, (Mark - Here).Rotation().Yaw));
			const FVector2f F(static_cast<float>(FMath::Sin(Turn)), -static_cast<float>(FMath::Cos(Turn))), R(-F.Y, F.X);
			const FVector2f P = Middle + F * 250.f;
			Pen.Path({P + F * 16.f, P - F * 8.f + R * 11.f, P - F * 8.f - R * 11.f, P + F * 16.f}, 3.f, Color);
			Pen.Text(P.X - F.X * 34.f, P.Y - F.Y * 34.f - 8.f, Way, FSensorPaint::Bold(13.f), .5f, Color);
		}
	}
}

void SBoatHud::DrawChart(FSensorPaint& Pen) const
{
	using namespace BoatHudLocal;
	const float Side = 270.f, Half = Side * .5f;
	const FVector2f Middle(Pen.Size.X - 30.f - Half, Pen.Size.Y - 30.f - Half);
	// 640 m across, north up
	const FVector Here = Driver->GetActorLocation();
	const double Reach = 32000.0, Scale = Half / Reach;
	const auto Put = [&](const FVector& Where) { return FVector2f(Middle.X + static_cast<float>((Where.Y - Here.Y) * Scale), Middle.Y - static_cast<float>((Where.X - Here.X) * Scale)); };
	const auto Hold = [&](const FVector2f& P, float Edge) { return FVector2f(FMath::Clamp(P.X, Middle.X - Half + Edge, Middle.X + Half - Edge), FMath::Clamp(P.Y, Middle.Y - Half + Edge, Middle.Y + Half - Edge)); };
	Pen.bShadow = false;
	Pen.Box(Middle.X - Half, Middle.Y - Half, Side, Side, FLinearColor(.02f, .025f, .02f, .72f));
	Pen.Up();
	TArray<FVector> Runs;
	Driver->GetChart()->GetRuns(Here, Reach, Runs);
	const float Thick = static_cast<float>(FBoatChart::Cell * Scale);
	for (const FVector& Run : Runs)
	{
		const FVector2f A = Hold(Put(FVector(Run.X, Run.Y, 0)), 0.f), B = Hold(Put(FVector(Run.X, Run.Z, 0)), 0.f);
		const float Top = FMath::Clamp(A.Y - Thick * .5f, Middle.Y - Half, Middle.Y + Half - Thick);
		// A hair more, or the rows show
		Pen.Box(A.X, Top, B.X - A.X, Thick + .5f, FLinearColor(.05f, .30f, .42f, .9f));
	}
	Pen.Up();
	const auto Inside = [&](const FVector2f& P) { return FMath::Abs(P.X - Middle.X) < Half && FMath::Abs(P.Y - Middle.Y) < Half; };
	for (int32 Index = 1; Index < Driver->Line.Num(); ++Index)
	{
		const FVector2f A = Put(Driver->Line[Index - 1]), B = Put(Driver->Line[Index]);
		// The leg that leaves the chart is cut into short pieces, those outside are left away
		const int32 Pieces = Inside(A) && Inside(B) ? 1 : 16;
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			const FVector2f P = FMath::Lerp(A, B, static_cast<float>(Piece) / Pieces), Q = FMath::Lerp(A, B, static_cast<float>(Piece + 1) / Pieces);
			if (Inside(P) && Inside(Q))
			{
				Pen.Line(P, Q, 2.f, Amber.CopyWithNewOpacity(.7f));
			}
		}
	}
	const UGunshipHub* Hub = UGunshipHub::Get(Driver.Get());
	if (Hub && Hub->Force)
	{
		TArray<AUnitBase*> Others;
		Hub->Force->GetUnits(ETeam::Hostile, Others);
		for (const AUnitBase* Unit : Others)
		{
			const FVector2f P = Put(Unit->GetActorLocation());
			// Boats are heard from afar, people on the bank are not
			if (Unit->Kind == EUnitKind::Dinghy && Inside(P))
			{
				Pen.Box(P.X - 4.f, P.Y - 4.f, 8.f, 8.f, Red);
			}
		}
	}
	for (const FVector& Mark : Driver->Marks)
	{
		Pen.Diamond(Hold(Put(Mark), 9.f), 6.f, 2.5f, Amber);
	}
	const FVector2D Nose = FVector2D(Driver->GetActorForwardVector()).GetSafeNormal();
	const FVector2f F(static_cast<float>(Nose.Y), -static_cast<float>(Nose.X)), R(-F.Y, F.X);
	Pen.Path({Middle + F * 12.f, Middle - F * 8.f + R * 7.f, Middle - F * 4.f, Middle - F * 8.f - R * 7.f, Middle + F * 12.f}, 3.f, White);
	Pen.Frame(Middle.X - Half, Middle.Y - Half, Side, Side, 1.5f, Soft);
	Pen.Text(Middle.X, Middle.Y - Half + 5.f, TEXT("N"), FSensorPaint::Bold(12.f), .5f, White);
	Pen.bShadow = true;
}

void SBoatHud::DrawKeys(FSensorPaint& Pen) const
{
	using namespace BoatHudLocal;
	if (!Driver->AreKeysShown())
	{
		return;
	}
	static const TCHAR* const Rows[][2] = {{TEXT("W S"), TEXT("GAS / BRAKE, REVERSE")}, {TEXT("A D"), TEXT("STEER")}, {TEXT("SHIFT"), TEXT("BOOST")}, {TEXT("MOUSE"), TEXT("AIM, LOOK ROUND")},
		{TEXT("LEFT BTN"), TEXT("FIRE")}, {TEXT("C"), TEXT("LOOK BACK")}, {TEXT("L"), TEXT("SEARCHLIGHT")}, {TEXT("N"), TEXT("NIGHT VISION")}, {TEXT("H"), TEXT("KEYS")}};
	static const TCHAR* const PadRows[][2] = {{TEXT("RT / LT"), TEXT("GAS / BRAKE, REVERSE")}, {TEXT("L STICK"), TEXT("STEER")}, {TEXT("A"), TEXT("BOOST")}, {TEXT("R STICK"), TEXT("AIM, LOOK ROUND")},
		{TEXT("RB"), TEXT("FIRE")}, {TEXT("R3"), TEXT("LOOK BACK")}, {TEXT("X"), TEXT("SEARCHLIGHT")}, {TEXT("PAD UP"), TEXT("NIGHT VISION")}, {TEXT("VIEW"), TEXT("KEYS")}};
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
