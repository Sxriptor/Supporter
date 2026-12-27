#include "Air/SAirHud.h"
#include "Shared/PadInput.h"

#include "Air/AirFlight.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"
#include "UI/SensorPaint.h"

namespace AirHudLocal
{
	/** Dark while the picture is black hot, because that one is nearly white. Set for each picture. */
	static FLinearColor Green, Amber, Red, Cyan, White;
	static void PickColors(bool bBright)
	{
		Green = bBright ? FLinearColor(0.f, .10f, .025f) : FLinearColor(.42f, 1.f, .52f);
		Amber = bBright ? FLinearColor(.42f, .12f, 0.f) : FLinearColor(1.f, .62f, .12f);
		Red = bBright ? FLinearColor(.55f, 0.f, 0.f) : FLinearColor(1.f, .16f, .10f);
		Cyan = bBright ? FLinearColor(0.f, .10f, .38f) : FLinearColor(.35f, .85f, 1.f);
		White = bBright ? FLinearColor(.01f, .01f, .012f) : FLinearColor(.92f, .97f, .94f);
	}

	static FLinearColor Dim(const FLinearColor& Color, float Alpha) { return Color.CopyWithNewOpacity(Alpha); }

	static void Ring(FSensorPaint& Pen, const FVector2f& At, float Radius, float Thick, const FLinearColor& Color)
	{
		TArray<FVector2f> Points;
		for (int32 I = 0; I <= 20; ++I)
		{
			const float A = I * UE_TWO_PI / 20.f;
			Points.Add(At + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Radius);
		}
		Pen.Path(MoveTemp(Points), Thick, Color);
	}
}

void SAirHud::Construct(const FArguments& InArgs)
{
	Pilot = InArgs._Pilot;
	ForceVolatile(true);
}

bool SAirHud::See(const FSensorPaint& Pen, const FEye& Eye, const FVector& World, FVector2f& Out) const
{
	FVector2D Pixels;
	if (!FSceneView::ProjectWorldToScreen(World, Eye.Rect, Eye.Matrix, Pixels))
	{
		return false;
	}
	Out = Pen.FromPixels(Pixels - FVector2D(Eye.Rect.Min));
	return FMath::Abs(Out.X) < 20000.f && FMath::Abs(Out.Y) < 20000.f;
}

void SAirHud::Clipped(FSensorPaint& Pen, const FArea& In, FVector2f A, FVector2f B, float Thick, const FLinearColor& Color)
{
	const FVector2f Way = B - A;
	float From = 0.f, To = 1.f;
	const float P[4] = {-Way.X, Way.X, -Way.Y, Way.Y};
	const float Q[4] = {A.X - In.Low.X, In.High.X - A.X, A.Y - In.Low.Y, In.High.Y - A.Y};
	for (int32 Side = 0; Side < 4; ++Side)
	{
		if (FMath::Abs(P[Side]) < 1.e-4f)
		{
			if (Q[Side] < 0.f)
			{
				return;
			}
			continue;
		}
		const float T = Q[Side] / P[Side];
		if (P[Side] < 0.f)
		{
			From = FMath::Max(From, T);
		}
		else
		{
			To = FMath::Min(To, T);
		}
	}
	if (From < To)
	{
		Pen.Line(A + Way * From, A + Way * To, Thick, Color);
	}
}

int32 SAirHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace AirHudLocal;
	const AAirFlight* Me = Pilot.Get();
	const UGunshipHub* Hub = UGunshipHub::Get(Me);
	const APlayerController* Player = Me ? Cast<APlayerController>(Me->GetController()) : nullptr;
	const ULocalPlayer* Local = Player ? Player->GetLocalPlayer() : nullptr;
	if (!Hub || !Local || !Local->ViewportClient || Hub->Phase == EMissionPhase::Menu || Hub->Phase == EMissionPhase::Loading)
	{
		return LayerId;
	}
	FSceneViewProjectionData View;
	if (!Local->GetProjectionData(Local->ViewportClient->Viewport, View))
	{
		return LayerId;
	}
	FEye Eye;
	Eye.Matrix = View.ComputeViewProjectionMatrix();
	Eye.Rect = View.GetConstrainedViewRect();
	Eye.Place = View.ViewOrigin;
	FSensorPaint Pen(AllottedGeometry, OutDrawElements, LayerId);
	const bool bBright = Me->Display.Vision == EVision::BlackHot;
	PickColors(bBright);
	Pen.bShadow = !bBright;
	const bool bFlies = Me->Display.Hull > 0.f && !Me->bWrecked && (Hub->Phase == EMissionPhase::Briefing || Hub->Phase == EMissionPhase::Playing);
	if (bFlies)
	{
		// A hard pull takes the blood out of the head
		const float Grey = FMath::Clamp((float(Me->GForce) - 7.f) / 5.f, 0.f, .75f);
		if (Grey > .02f)
		{
			const FLinearColor Night(0.f, 0.f, 0.f, Grey), Clear(0.f, 0.f, 0.f, 0.f);
			Pen.Fade(0.f, 0.f, Pen.Size.X * .33f, Pen.Size.Y, Night, Clear, true);
			Pen.Fade(Pen.Size.X * .67f, 0.f, Pen.Size.X * .33f, Pen.Size.Y, Clear, Night, true);
		}
		DrawMarks(Pen, Eye, *Hub);
		Pen.Up();
		FArea Area{{Pen.Size.X * .5f - 330.f, Pen.Size.Y * .5f - 230.f}, {Pen.Size.X * .5f + 330.f, Pen.Size.Y * .5f + 230.f}};
		bool bGlass = true;
		if (!Me->bOutside)
		{
			FVector World[4];
			FVector2f At[4];
			Me->GetGlass(World);
			for (int32 I = 0; I < 4; ++I)
			{
				bGlass &= See(Pen, Eye, World[I], At[I]);
			}
			if (bGlass)
			{
				Area.Low = {FMath::Min(At[0].X, At[3].X), FMath::Min(At[0].Y, At[1].Y)};
				Area.High = {FMath::Max(At[1].X, At[2].X), FMath::Max(At[2].Y, At[3].Y)};
				bGlass = Area.High.X > Area.Low.X + 40.f && Area.High.Y > Area.Low.Y + 40.f;
			}
		}
		if (bGlass)
		{
			DrawFlight(Pen, Eye, Area);
		}
		if (!Me->bOutside)
		{
			for (int32 Index = 0; Index < 2; ++Index)
			{
				FVector World[4];
				FPane Pane;
				Me->GetPane(Index, World);
				bool bSeen = true;
				for (int32 I = 0; I < 4; ++I)
				{
					bSeen &= See(Pen, Eye, World[I], Pane.Corner[I]);
				}
				if (!bSeen || Pane.Corner[1].X < Pane.Corner[0].X + 30.f)
				{
					continue;
				}
				Pane.Points = FMath::Clamp((Pane.Corner[1].X - Pane.Corner[0].X) / 32.f, 5.f, 16.f);
				if (Index == 0)
				{
					DrawMap(Pen, Pane, *Hub);
				}
				else
				{
					DrawState(Pen, Pane);
				}
			}
		}
		Pen.Up();
		DrawWarnings(Pen);
		DrawKeys(Pen, *Hub);
	}
	Pen.Up();
	const EVision Vision = Me->Display.Vision;
	if (bFlies && Vision != EVision::Day)
	{
		Pen.Text(Pen.Size.X - 28.f, 34.f, Vision == EVision::Night ? TEXT("NVG") : Vision == EVision::WhiteHot ? TEXT("WHOT") : TEXT("BHOT"), FSensorPaint::Mono(15.f), 1.f, White);
	}
	Pen.Text(Pen.Size.X * .5f, 34.f, Me->Mission(), FSensorPaint::Mono(13.f, 60), .5f, White);
	const FString Words = Me->Spoken();
	if (!Words.IsEmpty())
	{
		Pen.Text(Pen.Size.X * .5f, 72.f, Words, FSensorPaint::Bold(17.f), .5f, White);
	}
	return Pen.GetLayer();
}

// ---- The glass

void SAirHud::DrawFlight(FSensorPaint& Pen, const FEye& Eye, const FArea& Area) const
{
	using namespace AirHudLocal;
	const AAirFlight& Me = *Pilot;
	const FRotator Turn = Me.GetActorRotation();
	const FVector Nose = Turn.Vector();
	const FVector2f Middle = (Area.Low + Area.High) * .5f;
	const float Wide = Area.High.X - Area.Low.X, High = Area.High.Y - Area.Low.Y;
	const FSlateFontInfo Small = FSensorPaint::Bold(12.f), Large = FSensorPaint::Bold(16.f);
	const auto Far = [&Eye](const FVector& Way) { return Eye.Place + Way * 1.e6; };
	if (!Me.bOutside && Me.bJet)
	{
		Pen.Box(Area.Low.X, Area.Low.Y, Wide, High, FLinearColor(.25f, .8f, .6f, .035f));
	}

	// The horizon and the lines above and below it, tied to the world
	const FArea Ladder{{Area.Low.X + Wide * .17f, Area.Low.Y + 26.f}, {Area.High.X - Wide * .17f, Area.High.Y - 20.f}};
	for (int32 Step = -9; Step <= 9; ++Step)
	{
		const double Angle = Step * 10.0;
		if (FMath::Abs(Angle - Turn.Pitch) > 32.0)
		{
			continue;
		}
		const double Spread = 1.0 / FMath::Max(FMath::Cos(FMath::DegreesToRadians(FMath::Min(FMath::Abs(Angle), 84.0))), .1);
		const auto Dir = [&](double Side) { return Far(FRotator(Angle, Turn.Yaw + Side * Spread, 0.0).Vector()); };
		for (const double S : {-1.0, 1.0})
		{
			FVector2f A, B;
			if (!See(Pen, Eye, Dir(S * 1.9), A) || !See(Pen, Eye, Dir(S * (Step ? 5.2 : 14.0)), B))
			{
				continue;
			}
			if (Step >= 0)
			{
				Clipped(Pen, Ladder, A, B, Step ? 2.2f : 2.8f, Green);
			}
			else
			{
				// Broken below the horizon
				for (int32 Dash = 0; Dash < 3; ++Dash)
				{
					Clipped(Pen, Ladder, FMath::Lerp(A, B, Dash / 3.f), FMath::Lerp(A, B, (Dash + .6f) / 3.f), 2.2f, Green);
				}
			}
			if (Step && Ladder.Has(B))
			{
				Pen.Text(B.X + (B.X > A.X ? 6.f : -6.f), B.Y - 9.f, FString::FromInt(FMath::Abs(Step * 10)), Small, B.X > A.X ? 0.f : 1.f, Green);
			}
		}
	}

	// Where the nose points, and where it really goes
	FVector2f At;
	if (See(Pen, Eye, Me.bOutside ? Me.Display.Aim : Far(Nose), At) && (Me.bOutside || Area.Has(At)))
	{
		for (const FVector2f Arm : {FVector2f(1, 0), FVector2f(-1, 0), FVector2f(0, 1), FVector2f(0, -1)})
		{
			Pen.Line(At + Arm * 5.f, At + Arm * 16.f, 2.f, Green);
		}
		Ring(Pen, At, 25.f, 2.f, Dim(Green, .8f));
		const double Range = FVector::Dist(Me.GetActorLocation(), Me.Display.Aim) * .01;
		if (Range < 2300.0)
		{
			Pen.Text(At.X + 30.f, At.Y + 10.f, FString::Printf(TEXT("%.0f"), Range), Small, 0.f, Green);
		}
	}
	if (Me.Motion.Size() > 300.0 && See(Pen, Eye, Far(Me.Motion.GetSafeNormal()), At))
	{
		const bool bThere = Area.Has(At);
		At = FVector2f(FMath::Clamp(At.X, Area.Low.X + 24.f, Area.High.X - 24.f), FMath::Clamp(At.Y, Area.Low.Y + 24.f, Area.High.Y - 24.f));
		const FLinearColor Shade = Dim(Green, bThere ? 1.f : .35f);
		Ring(Pen, At, 7.f, 2.4f, Shade);
		Pen.Line(At + FVector2f(7, 0), At + FVector2f(19, 0), 2.4f, Shade);
		Pen.Line(At - FVector2f(7, 0), At - FVector2f(19, 0), 2.4f, Shade);
		Pen.Line(At - FVector2f(0, 7), At - FVector2f(0, 15), 2.4f, Shade);
	}
	if (!Me.bJet)
	{
		// Drift, seen from above: brings it to a stop over one point
		const FVector Own = FRotator(0, Turn.Yaw, 0).UnrotateVector(Me.Motion);
		const FVector2f Drift = FVector2f(float(Own.Y), float(-Own.X)) * .022f;
		if (Drift.Size() < 130.f)
		{
			Pen.Line(Middle, Middle + Drift, 2.2f, Me.bHover ? Cyan : Amber);
			Ring(Pen, Middle + Drift, 4.f, 1.6f, Me.bHover ? Cyan : Amber);
		}
	}

	// Speed on the left, height on the right: tapes that run past a box
	const auto Tape = [&](bool bRight, double Value, double Gap, float PerGap, const FString& Name, const FString& Shown)
	{
		const float X = bRight ? Area.High.X - Wide * .13f : Area.Low.X + Wide * .13f;
		const float Out = bRight ? 1.f : -1.f;
		const FArea Strip{{Area.Low.X, Middle.Y - High * .31f}, {Area.High.X, Middle.Y + High * .31f}};
		Clipped(Pen, Strip, {X, Strip.Low.Y}, {X, Strip.High.Y}, 2.f, Dim(Green, .8f));
		const int32 First = FMath::FloorToInt32(Value / Gap) - 8;
		for (int32 I = First; I < First + 17; ++I)
		{
			const float Y = Middle.Y + float((Value - I * Gap) / Gap) * PerGap;
			if (I < 0 || Y < Strip.Low.Y || Y > Strip.High.Y)
			{
				continue;
			}
			const bool bMain = I % 2 == 0;
			Pen.Line({X, Y}, {X + Out * (bMain ? 9.f : 5.f), Y}, 2.f, Dim(Green, .8f));
			if (bMain && FMath::Abs(Y - Middle.Y) > 20.f)
			{
				Pen.Text(X + Out * 13.f, Y - 8.f, FString::Printf(TEXT("%.0f"), I * Gap), Small, bRight ? 0.f : 1.f, Dim(Green, .8f));
			}
		}
		const float W = 62.f, Left = bRight ? X + 2.f : X - 2.f - W;
		Pen.Box(Left, Middle.Y - 14.f, W, 28.f, Pilot->Display.Vision == EVision::BlackHot ? FLinearColor(.8f, .85f, .8f, .8f) : FLinearColor(0.f, .03f, .015f, .75f));
		Pen.Frame(Left, Middle.Y - 14.f, W, 28.f, 2.2f, Green);
		Pen.Text(Left + W * .5f, Middle.Y - 12.f, Shown, Large, .5f, Green);
		Pen.Text(Left + W * .5f, Strip.Low.Y - 20.f, Name, Small, .5f, Green);
	};
	const double Speed = Me.Motion.Size() * .036;
	Tape(false, Speed, Me.bJet ? 50.0 : 20.0, 20.f, TEXT("KM/H"), FString::Printf(TEXT("%.0f"), Speed));
	Tape(true, Me.Clearance * .01, Me.bJet ? 100.0 : 25.0, 20.f, TEXT("ALT"), FString::Printf(TEXT("%.0f"), Me.Clearance * .01));

	// Heading along the top
	const float TopY = Area.Low.Y + 14.f;
	const double Heading = FRotator::ClampAxis(Turn.Yaw);
	for (int32 I = FMath::FloorToInt32(Heading / 5.0) - 6; I < FMath::FloorToInt32(Heading / 5.0) + 8; ++I)
	{
		const float X = Middle.X + float(I * 5.0 - Heading) * 5.2f;
		if (FMath::Abs(X - Middle.X) > Wide * .26f)
		{
			continue;
		}
		const int32 Whole = ((I * 5) % 360 + 360) % 360;
		Pen.Line({X, TopY}, {X, TopY + (Whole % 10 ? 4.f : 8.f)}, 2.f, Green);
		if (Whole % 30 == 0)
		{
			static const TCHAR* const Names[] = {TEXT("N"), TEXT("3"), TEXT("6"), TEXT("E"), TEXT("12"), TEXT("15"), TEXT("S"), TEXT("21"), TEXT("24"), TEXT("W"), TEXT("30"), TEXT("33")};
			Pen.Text(X, TopY - 17.f, Names[Whole / 30], Small, .5f, Green);
		}
	}
	Pen.Line({Middle.X, TopY + 10.f}, {Middle.X - 5.f, TopY + 17.f}, 2.2f, Green);
	Pen.Line({Middle.X, TopY + 10.f}, {Middle.X + 5.f, TopY + 17.f}, 2.2f, Green);

	// The rest in the lower corners
	const float Low = Area.High.Y - 38.f, Left = Area.Low.X + 8.f, Right = Area.High.X - 8.f;
	const FString Power = Me.bJet
		? Me.EnginePower > 1.12 ? FString(TEXT("BURNER")) : Me.AirBrake > .3f ? FString(TEXT("BRAKE")) : FString::Printf(TEXT("THR %.0f"), Me.Throttle * 100.f)
		: FString::Printf(TEXT("COL %.0f"), Me.Lever * 100.f);
	Pen.Text(Left, Low, Power, Small, 0.f, Green);
	Pen.Text(Left, Low + 17.f, FString::Printf(TEXT("G %.1f"), Me.GForce), Small, 0.f, Me.GForce > 8.0 ? Amber : Green);
	Pen.Text(Right, Low, Me.Display.Rounds ? FString::Printf(TEXT("GUN %d"), Me.Display.Rounds) : FString(TEXT("GUN LOAD")), Small, 1.f, Green);
	Pen.Text(Right, Low + 17.f, Me.Rockets ? FString::Printf(TEXT("RKT %d"), Me.Rockets) : FString(TEXT("RKT LOAD")), Small, 1.f, Green);
	if (Me.bJet && !Me.bOutside)
	{
		// The stick: where the hand is
		const FVector2f Box(Middle.X, Area.High.Y - 27.f);
		Pen.Frame(Box.X - 20.f, Box.Y - 20.f, 40.f, 40.f, 1.f, Dim(Green, .45f));
		const FVector2f Dot = Box + FVector2f(float(Me.Stick.X), float(Me.Stick.Y)) * 17.f;
		Pen.Box(Dot.X - 3.f, Dot.Y - 3.f, 6.f, 6.f, Green);
	}
	else if (!Me.bJet)
	{
		Pen.Text(Middle.X, Low + 4.f, FString::Printf(TEXT("%+.1f M/S"), Me.Motion.Z * .01), Small, .5f, Green);
		if (Me.bHover)
		{
			Pen.Text(Middle.X, Low - 16.f, TEXT("HOVER HOLD"), Small, .5f, Cyan);
		}
	}
}

// ---- Marks on the world

void SAirHud::DrawMarks(FSensorPaint& Pen, const FEye& Eye, const UGunshipHub& Hub) const
{
	using namespace AirHudLocal;
	const AAirFlight& Me = *Pilot;
	const FVector Here = Me.GetActorLocation();
	const FSlateFontInfo Small = FSensorPaint::Bold(12.f);
	const FVector2f Middle = Pen.Size * .5f;
	// Something off the screen gets an arrow at the edge of a circle
	const auto Pointer = [&](const FVector& Place, const FString& Name, const FLinearColor& Color)
	{
		const FVector Way = Me.Lens->GetComponentQuat().UnrotateVector(Place - Eye.Place);
		FVector2f Dir(float(Way.Y), float(-Way.Z));
		if (!Dir.Normalize())
		{
			return;
		}
		const FVector2f At = Middle + Dir * FVector2f(430.f, 300.f), Side(-Dir.Y, Dir.X);
		Pen.Path({At - Dir * 12.f + Side * 9.f, At, At - Dir * 12.f - Side * 9.f}, 2.2f, Color);
		Pen.Text(At.X - Dir.X * (30.f + 32.f * FMath::Abs(Dir.X)), At.Y - Dir.Y * 26.f - 8.f, Name, Small, .5f, Color);
	};
	// The task and the radio have the top
	const auto OnScreen = [&Pen](const FVector2f& P) { return P.X > 30.f && P.Y > 112.f && P.X < Pen.Size.X - 30.f && P.Y < Pen.Size.Y - 30.f; };
	const auto Mark = [&](const FVector& Place, const FString& Name, const FLinearColor& Color)
	{
		FVector2f At;
		if (See(Pen, Eye, Place, At) && OnScreen(At))
		{
			Ring(Pen, At, 15.f, 2.4f, Color);
			Pen.Box(At.X - 1.5f, At.Y - 1.5f, 3.f, 3.f, Color);
			Pen.Text(At.X, At.Y + 20.f, Name, Small, .5f, Color);
		}
		else
		{
			Pointer(Place, Name, Color);
		}
	};
	const FString Task = Hub.Objective.ToString();
	const bool bRescue = Task.StartsWith(TEXT("Rescue"));
	if (!Hub.ObjectivePlace.IsZero() && (bRescue || Task.StartsWith(TEXT("Photo")) || Task.StartsWith(TEXT("Air "))))
	{
		Mark(Hub.ObjectivePlace, FString::Printf(TEXT("GOAL %.1f KM"), FVector::Dist(Hub.ObjectivePlace, Here) * .00001), Amber);
	}
	if (Me.GetWorld()->GetTimeSeconds() - Hub.MarkAt < 12.0)
	{
		Mark(Hub.MarkPlace, FString::Printf(TEXT("TARGET MARK %.1f"), FVector::Dist(Hub.MarkPlace, Here) * .00001), Red);
	}

	for (TActorIterator<AAirFlight> It(Me.GetWorld()); It; ++It)
	{
		if (*It == &Me || It->Display.Hull <= 0.f || !It->IsUp())
		{
			continue;
		}
		const FLinearColor Color = It->bHostile ? Red : Cyan;
		const FString Name = FString::Printf(TEXT("%s %.1f"), It->bJet ? TEXT("JET") : TEXT("HELI"), FVector::Dist(Here, It->GetActorLocation()) * .00001);
		FVector2f At;
		if (!See(Pen, Eye, It->GetActorLocation(), At) || !OnScreen(At))
		{
			if (It->bHostile)
			{
				Pointer(It->GetActorLocation(), Name, Color);
			}
			continue;
		}
		Pen.Corners(At.X - 17.f, At.Y - 17.f, 34.f, 34.f, 9.f, 2.f, Color);
		Pen.Text(At.X, At.Y + 20.f, Name, Small, .5f, Color);
		if (Me.Locked.Get() == *It)
		{
			const bool bReady = Me.SeekTime <= 0.f;
			Pen.Diamond(At, 30.f, 2.4f, bReady ? Green : Amber);
			Pen.Text(At.X, At.Y - 52.f, bReady ? PadInput::Say(TEXT("LOCK  [MIDDLE BUTTON]"), TEXT("LOCK  [A]")) : TEXT("LOADING"), Small, .5f, bReady ? Green : Amber);
		}
	}
	TArray<AUnitBase*> Units;
	if (Hub.Force)
	{
		Hub.Force->GetUnits(ETeam::Friendly, Units);
	}
	if (Units.Num())
	{
		FVector Squad = FVector::ZeroVector;
		for (const AUnitBase* Unit : Units)
		{
			Squad += Unit->GetActorLocation() / Units.Num();
			FVector2f At;
			if (FVector::Dist(Unit->GetActorLocation(), Here) < 120000.0 && See(Pen, Eye, Unit->GetActorLocation() + FVector(0, 0, 120), At) && OnScreen(At))
			{
				Pen.Diamond(At, 5.f, 1.6f, Cyan);
			}
		}
		const FString Name = FString::Printf(TEXT("SQUAD %.1f KM"), FVector::Dist(Squad, Here) * .00001);
		FVector2f At;
		if (bRescue)
		{
			// Spread over the town, the middle of them means nothing
		}
		else if (See(Pen, Eye, Squad + FVector(0, 0, 900), At) && OnScreen(At))
		{
			Pen.Text(At.X, At.Y - 24.f, Name, Small, .5f, Cyan);
		}
		else
		{
			Pointer(Squad, Name, Cyan);
		}
	}
	Units.Reset();
	if (Hub.Force)
	{
		Hub.Force->GetUnits(ETeam::Hostile, Units);
	}
	int32 Drawn = 0;
	for (const AUnitBase* Unit : Units)
	{
		const bool bMachine = Unit->Kind != EUnitKind::Rifleman && Unit->Kind != EUnitKind::Rocketeer;
		FVector2f At;
		if (Drawn < 40 && FVector::Dist(Unit->GetActorLocation(), Here) < (bMachine ? 160000.0 : 90000.0)
			&& See(Pen, Eye, Unit->GetActorLocation() + FVector(0, 0, bMachine ? 260 : 200), At) && OnScreen(At))
		{
			++Drawn;
			const float S = bMachine ? 8.f : 5.f;
			Pen.Path({At + FVector2f(-S, -S * 1.6f), At + FVector2f(0.f, -S * .5f), At + FVector2f(S, -S * 1.6f)}, bMachine ? 2.4f : 1.8f, Red);
		}
	}
}

// ---- The screens on the board

void SAirHud::DrawMap(FSensorPaint& Pen, const FPane& Pane, const UGunshipHub& Hub) const
{
	using namespace AirHudLocal;
	const AAirFlight& Me = *Pilot;
	const FVector Here = Me.GetActorLocation();
	const double Range = Me.bJet ? 250000.0 : 120000.0;
	const float Tall = (Pane.At(0, 1) - Pane.At(0, 0)).Size() / FMath::Max((Pane.At(1, 0) - Pane.At(0, 0)).Size(), 1.f);
	Pen.bShadow = false;
	const FSlateFontInfo Font = FSensorPaint::Mono(Pane.Points);
	// Me a little below the middle, ahead is up
	const FVector2f Home(.5f, .62f);
	const auto Spot = [&](const FVector& Place, bool& bIn)
	{
		const FVector Way = FRotator(0, Me.GetActorRotation().Yaw, 0).UnrotateVector(Place - Here) / Range;
		const FVector2f P = Home + FVector2f(float(Way.Y) * .5f, float(-Way.X) * .5f / FMath::Max(Tall, .2f));
		bIn = P.X > .03f && P.X < .97f && P.Y > .05f && P.Y < .95f;
		return Pane.At(P.X, P.Y);
	};
	for (const float R : {.5f, 1.f})
	{
		TArray<FVector2f> Arc;
		for (int32 I = -14; I <= 14; ++I)
		{
			const float A = FMath::DegreesToRadians(I * (R > .9f ? 4.f : 9.f));
			const FVector2f P = Home + FVector2f(FMath::Sin(A) * .5f * R, -FMath::Cos(A) * .5f * R / FMath::Max(Tall, .2f));
			if (P.Y > .02f)
			{
				Arc.Add(Pane.At(P.X, P.Y));
			}
		}
		if (Arc.Num() > 1)
		{
			Pen.Path(MoveTemp(Arc), 1.2f, Dim(Green, .4f));
		}
	}
	Pen.Line(Pane.At(Home.X, Home.Y), Pane.At(.16f, .06f), 1.f, Dim(Green, .3f));
	Pen.Line(Pane.At(Home.X, Home.Y), Pane.At(.84f, .06f), 1.f, Dim(Green, .3f));
	bool bIn = false;
	TArray<AUnitBase*> Units;
	if (Hub.Force)
	{
		Hub.Force->GetUnits(ETeam::Hostile, Units);
		for (const AUnitBase* Unit : Units)
		{
			const FVector2f P = Spot(Unit->GetActorLocation(), bIn);
			if (bIn)
			{
				Pen.Box(P.X - 2.f, P.Y - 2.f, 4.f, 4.f, Red);
			}
		}
		Units.Reset();
		Hub.Force->GetUnits(ETeam::Friendly, Units);
		if (Units.Num())
		{
			const FVector2f P = Spot(Units[0]->GetActorLocation(), bIn);
			if (bIn)
			{
				Pen.Diamond(P, 6.f, 1.8f, Cyan);
			}
		}
	}
	if (!Hub.ObjectivePlace.IsZero())
	{
		const FVector2f P = Spot(Hub.ObjectivePlace, bIn);
		if (bIn)
		{
			Ring(Pen, P, 6.f, 1.4f, White);
		}
	}
	if (Me.GetWorld()->GetTimeSeconds() - Hub.MarkAt < 12.0)
	{
		const FVector2f P = Spot(Hub.MarkPlace, bIn);
		if (bIn)
		{
			Ring(Pen, P, 5.f, 2.f, Red);
		}
	}
	for (TActorIterator<AAirFlight> It(Me.GetWorld()); It; ++It)
	{
		if (*It == &Me || It->Display.Hull <= 0.f)
		{
			continue;
		}
		const FVector2f P = Spot(It->GetActorLocation(), bIn);
		if (bIn)
		{
			Pen.Path({P + FVector2f(-6, 5), P + FVector2f(0, -6), P + FVector2f(6, 5), P + FVector2f(-6, 5)}, 1.8f, It->bHostile ? Red : Cyan);
		}
	}
	const FVector2f Own = Pane.At(Home.X, Home.Y);
	Pen.Path({Own + FVector2f(-6, 6), Own + FVector2f(0, -8), Own + FVector2f(6, 6)}, 2.f, White);
	const FVector2f Name = Pane.At(.04f, .04f), Scale = Pane.At(.96f, .04f);
	Pen.Text(Name.X, Name.Y, TEXT("MAP"), Font, 0.f, Green);
	Pen.Text(Scale.X, Scale.Y, FString::Printf(TEXT("%.1f KM"), Range * .00001), Font, 1.f, Green);
	Pen.bShadow = Pilot->Display.Vision != EVision::BlackHot;
}

void SAirHud::DrawState(FSensorPaint& Pen, const FPane& Pane) const
{
	using namespace AirHudLocal;
	const AAirFlight& Me = *Pilot;
	Pen.bShadow = false;
	const FSlateFontInfo Font = FSensorPaint::Mono(Pane.Points);
	const auto Write = [&](float U, float V, const FString& Words, const FLinearColor& Color, float Align = 0.f)
	{
		const FVector2f P = Pane.At(U, V);
		Pen.Text(P.X, P.Y, Words, Font, Align, Color);
	};

	// Artificial horizon: brown below, blue above, as stripes so that it may tilt
	const FRotator Turn = Me.GetActorRotation();
	const FVector2f Ball = Pane.At(.27f, .47f);
	const float R = (Pane.At(.5f, .47f) - Ball).Size() * .88f;
	const float Roll = FMath::DegreesToRadians(-float(Turn.Roll));
	const FVector2f Along(FMath::Cos(Roll), FMath::Sin(Roll)), Up(FMath::Sin(Roll), -FMath::Cos(Roll));
	const float Shift = -FMath::Clamp(float(Turn.Pitch) / 45.f, -.92f, .92f) * R;
	constexpr int32 Bands = 16;
	const float Thick = R * 2.f / Bands;
	for (int32 I = 0; I < Bands; ++I)
	{
		const float H = -R + (I + .5f) * Thick;
		const float Half = FMath::Sqrt(FMath::Max(R * R - H * H, 0.f));
		Pen.Line(Ball + Up * H - Along * Half, Ball + Up * H + Along * Half, Thick + 1.f, H > Shift ? FLinearColor(.03f, .20f, .55f) : FLinearColor(.24f, .10f, .03f));
	}
	Pen.Up();
	const float Edge = FMath::Sqrt(FMath::Max(R * R - Shift * Shift, 0.f));
	Pen.Line(Ball + Up * Shift - Along * Edge, Ball + Up * Shift + Along * Edge, 1.8f, White);
	Pen.Line(Ball - FVector2f(R * .5f, 0), Ball - FVector2f(R * .15f, 0), 2.6f, Amber);
	Pen.Line(Ball + FVector2f(R * .15f, 0), Ball + FVector2f(R * .5f, 0), 2.6f, Amber);
	Ring(Pen, Ball, R, 1.8f, Dim(White, .7f));

	const float Hull = Me.Display.Hull;
	const auto Bar = [&](float V, const TCHAR* Name, float Share, const FLinearColor& Color)
	{
		Write(.55f, V, Name, Green);
		const FVector2f A = Pane.At(.74f, V + .045f), B = Pane.At(.95f, V + .045f);
		Pen.Line(A, B, 7.f, Dim(Color, .2f));
		if (Share > .01f)
		{
			Pen.Line(A, FMath::Lerp(A, B, FMath::Min(Share, 1.f)), 7.f, Color);
		}
	};
	Bar(.07f, TEXT("HULL"), Hull, Hull < .35f ? Red : Hull < .7f ? Amber : Green);
	Bar(.20f, Me.bJet ? TEXT("THR") : TEXT("COL"), Me.bJet ? float(Me.EnginePower) / 1.65f : Me.Lever, Me.bJet && Me.EnginePower > 1.12 ? Amber : Green);
	Bar(.33f, TEXT("GUN"), float(Me.Display.Rounds) / FMath::Max(Me.Display.RoundsFull, 1), Green);
	Bar(.46f, TEXT("RKT"), Me.Rockets / 12.f, Green);
	Bar(.59f, TEXT("FLR"), Me.Display.Flares / 4.f, Me.Display.Flares ? Green : Red);
	if (Me.bJet)
	{
		Write(.55f, .76f, Me.SeekTime > 0.f ? FString::Printf(TEXT("MSL %.0f S"), Me.SeekTime) : Me.Locked.IsValid() ? FString(TEXT("MSL LOCK")) : FString(TEXT("MSL READY")),
			Me.SeekTime > 0.f ? Amber : Green);
	}
	else
	{
		Write(.55f, .76f, Me.bHover ? TEXT("HOVER ON") : TEXT("HOVER OFF"), Me.bHover ? Cyan : Dim(Green, .6f));
	}
	Pen.bShadow = Pilot->Display.Vision != EVision::BlackHot;
}

// ---- Words in the middle

void SAirHud::DrawWarnings(FSensorPaint& Pen) const
{
	using namespace AirHudLocal;
	const AAirFlight& Me = *Pilot;
	const bool bBlink = FMath::Fmod(Me.GetWorld()->GetTimeSeconds(), .4) < .26;
	float Y = Pen.Size.Y * .5f + 92.f;
	const auto Say = [&](const FString& Words, const FLinearColor& Color, bool bAlways = false)
	{
		if (bAlways || bBlink)
		{
			const FSlateFontInfo Font = FSensorPaint::Heavy(19.f, 60);
			const FVector2f Size = FSensorPaint::Measure(Words, Font);
			Pen.Box(Pen.Size.X * .5f - Size.X * .5f - 12.f, Y - 2.f, Size.X + 24.f, Size.Y + 4.f, Pilot->Display.Vision == EVision::BlackHot ? FLinearColor(1.f, 1.f, 1.f, .6f) : FLinearColor(0.f, 0.f, 0.f, .45f));
			Pen.Text(Pen.Size.X * .5f, Y, Words, Font, .5f, Color);
		}
		Y += 38.f;
	};
	if (Me.Burn > 0.f)
	{
		Say(TEXT("FLARES OUT"), Green, true);
	}
	else if (Me.Warn > 0.f)
	{
		Say(Me.Display.Flares ? PadInput::Say(TEXT("MISSILE   F: FLARES"), TEXT("MISSILE   B: FLARES")) : TEXT("MISSILE"), Red);
	}
	if (Me.bPullUp)
	{
		Say(TEXT("PULL UP"), Red);
	}
	if (Me.bJet && Me.bStalled)
	{
		Say(PadInput::Say(TEXT("STALL   SHIFT: BURNER"), TEXT("STALL   RB: BURNER")), Amber);
	}
	if (Me.bReturning)
	{
		Say(TEXT("LEAVING THE AREA"), Amber, true);
	}
}

void SAirHud::DrawKeys(FSensorPaint& Pen, const UGunshipHub& Hub) const
{
	using namespace AirHudLocal;
	const AAirFlight& Me = *Pilot;
	const FSlateFontInfo Font = FSensorPaint::Mono(12.f);
	if (!Me.bKeysAsked && Me.Flown > 26.f)
	{
		return;
	}
	static const TCHAR* const Jet[][2] = {{TEXT("MOUSE"), TEXT("STICK: ROLL, PULL")}, {TEXT("A D"), TEXT("ROLL")}, {TEXT("SPACE / CTRL"), TEXT("PULL / PUSH")},
		{TEXT("Q E"), TEXT("RUDDER")}, {TEXT("W S"), TEXT("THROTTLE, BRAKE")}, {TEXT("SHIFT"), TEXT("AFTERBURNER")}, {TEXT("LEFT / RIGHT"), TEXT("GUN / ROCKETS")},
		{TEXT("MIDDLE"), TEXT("MISSILE")}, {TEXT("F"), TEXT("FLARES")}, {TEXT("C / V"), TEXT("LOOK ROUND / OUTSIDE")}, {TEXT("- ="), TEXT("MOUSE SPEED")},
		{TEXT("I"), TEXT("TURN MOUSE UP-DOWN")}, {TEXT("N T B"), TEXT("NIGHT, THERMAL, NORMAL")}, {TEXT("H"), TEXT("KEYS")}};
	static const TCHAR* const Helicopter[][2] = {{TEXT("MOUSE"), TEXT("STICK: TILT")}, {TEXT("W S Q E"), TEXT("TILT")}, {TEXT("SHIFT / SPACE"), TEXT("UP / DOWN")},
		{TEXT("A D"), TEXT("PEDALS")}, {TEXT("X"), TEXT("HOVER HOLD")}, {TEXT("LEFT / RIGHT"), TEXT("GUN / ROCKETS")}, {TEXT("F"), TEXT("FLARES")},
		{TEXT("C / V"), TEXT("LOOK ROUND / OUTSIDE")}, {TEXT("N T B"), TEXT("NIGHT, THERMAL, NORMAL")}, {TEXT("- ="), TEXT("MOUSE SPEED")}, {TEXT("I"), TEXT("TURN MOUSE UP-DOWN")},
		{TEXT("H"), TEXT("KEYS")}};
	static const TCHAR* const PadJet[][2] = {{TEXT("LEFT STICK"), TEXT("ROLL, PULL")}, {TEXT("RIGHT STICK"), TEXT("THROTTLE, RUDDER")}, {TEXT("RB"), TEXT("AFTERBURNER")}, {TEXT("RT / LT"), TEXT("GUN / ROCKETS")},
		{TEXT("A"), TEXT("MISSILE")}, {TEXT("B"), TEXT("FLARES")}, {TEXT("LB + R STICK"), TEXT("LOOK ROUND")}, {TEXT("Y"), TEXT("OUTSIDE")}, {TEXT("X"), TEXT("NIGHT, THERMAL, NORMAL")}, {TEXT("VIEW"), TEXT("KEYS")}};
	static const TCHAR* const PadHelicopter[][2] = {{TEXT("LEFT STICK"), TEXT("TILT")}, {TEXT("RIGHT STICK"), TEXT("UP / DOWN, PEDALS")}, {TEXT("A"), TEXT("HOVER HOLD")}, {TEXT("RT / LT"), TEXT("GUN / ROCKETS")},
		{TEXT("B"), TEXT("FLARES")}, {TEXT("LB + R STICK"), TEXT("LOOK ROUND")}, {TEXT("Y"), TEXT("OUTSIDE")}, {TEXT("X"), TEXT("NIGHT, THERMAL, NORMAL")}, {TEXT("VIEW"), TEXT("KEYS")}};
	const bool bPad = PadInput::bInUse;
	const TCHAR* const (*Rows)[2] = bPad ? (Me.bJet ? PadJet : PadHelicopter) : Me.bJet ? Jet : Helicopter;
	const int32 Count = bPad ? (Me.bJet ? UE_ARRAY_COUNT(PadJet) : UE_ARRAY_COUNT(PadHelicopter)) : Me.bJet ? UE_ARRAY_COUNT(Jet) : UE_ARRAY_COUNT(Helicopter);
	const float X = 28.f, Top = 120.f;
	Pen.Box(X - 10.f, Top - 10.f, 392.f, Count * 21.f + 44.f, Pilot->Display.Vision == EVision::BlackHot ? FLinearColor(1.f, 1.f, 1.f, .6f) : FLinearColor(0.f, 0.f, 0.f, .5f));
	for (int32 I = 0; I < Count; ++I)
	{
		Pen.Text(X, Top + I * 21.f, Rows[I][0], Font, 0.f, Green);
		Pen.Text(X + 152.f, Top + I * 21.f, Rows[I][1], Font, 0.f, White);
	}
	if (!bPad) Pen.Text(X, Top + Count * 21.f + 6.f, FString::Printf(TEXT("MOUSE %.0f%%  UP IS %s"), AAirFlight::GetFeel() * 100.f, AAirFlight::IsInverted() ? TEXT("DOWN") : TEXT("UP")), Font, 0.f, Dim(Green, .7f));
}
