#include "UI/SGunshipHud.h"
#include "Shared/PadInput.h"

#include "Air/AirFlight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "UI/SensorPaint.h"
#include "World/PlaceFinder.h"

namespace HudLocal
{
	static const FLinearColor Ink(1.f, 1.f, 1.f, 0.92f);
	static const FLinearColor Dim(1.f, 1.f, 1.f, 0.72f);
	static const FLinearColor Dark(0.f, 0.f, 0.f, 0.85f);
	static constexpr float Edge = 44.f;

	static bool Blink(double Time, double Period)
	{
		return FMath::Fmod(Time, Period) < Period * 0.6;
	}

	static FString Clock(float Seconds)
	{
		const int32 Whole = FMath::Max(FMath::FloorToInt32(Seconds), 0);
		return FString::Printf(TEXT("%02d:%02d:%02d"), Whole / 3600, Whole / 60 % 60, Whole % 60);
	}

	static FString UnitName(EUnitKind Kind)
	{
		switch (Kind)
		{
		case EUnitKind::Rocketeer: return TEXT("ROCKET TEAM");
		case EUnitKind::MissileTeam: return TEXT("MISSILE TEAM");
		case EUnitKind::Dinghy: return TEXT("PATROL BOAT");
		case EUnitKind::Technical: return TEXT("GUN TRUCK");
		case EUnitKind::Truck: return TEXT("TRUCK");
		case EUnitKind::Armor: return TEXT("ARMOR");
		case EUnitKind::Helicopter: return TEXT("HELICOPTER");
		default: return TEXT("RIFLEMAN");
		}
	}

	static FString VisionName(EVision Vision)
	{
		switch (Vision)
		{
		case EVision::Day: return TEXT("TV");
		case EVision::Night: return TEXT("NVG");
		case EVision::BlackHot: return TEXT("BHOT");
		default: return TEXT("WHOT");
		}
	}
}

void SGunshipHud::Construct(const FArguments& InArgs)
{
	Player = InArgs._Player;
	Born = FPlatformTime::Seconds();
	SetVisibility(EVisibility::HitTestInvisible);
	// It changes every frame
	ForceVolatile(true);
	if (UGunshipHub* Hub = UGunshipHub::Get(Player.Get()))
	{
		Hub->OnCaption.AddSP(this, &SGunshipHud::HearCaption);
		Hub->OnUnitKilled.AddSP(this, &SGunshipHud::SeeKill);
	}
}

double SGunshipHud::Now() const
{
	const UWorld* World = Player.IsValid() ? Player->GetWorld() : nullptr;
	return World ? World->GetTimeSeconds() : 0.0;
}

void SGunshipHud::HearCaption(const FText& Speaker, const FText& Words, float Seconds)
{
	const double Time = Now();
	Captions.RemoveAll([Time](const FCaption& Old) { return Old.End <= Time; });
	// Two at once is all anybody can read
	while (Captions.Num() > 1)
	{
		Captions.RemoveAt(0);
	}
	FCaption& New = Captions.AddDefaulted_GetRef();
	New.Speaker = Speaker.ToString().ToUpper();
	New.Words = Words.ToString();
	New.Start = Time;
	New.End = Time + FMath::Max(Seconds, 1.5f);
}

void SGunshipHud::SeeKill(AUnitBase* Unit, const FBlast& Cause)
{
	if (!Unit || Cause.Team != ETeam::Friendly || Cause.Weapon == EGunWeapon::Ground)
	{
		return;
	}
	const double Time = Now();
	Streak = Time - LastKill < 1.5 ? Streak + 1 : 1;
	LastKill = Time;

	FString Words = HudLocal::UnitName(Unit->Kind);
	if (Unit->Team == ETeam::Friendly)
	{
		Words = TEXT("FRIENDLY HIT");
	}
	else if (Unit->Team == ETeam::Civilian)
	{
		Words = TEXT("CIVILIAN HIT");
	}
	else
	{
		Words += TEXT(" DOWN");
	}
	KillLines.RemoveAll([Time](const FKillLine& Old) { return Time - Old.Time > 4.0; });
	if (KillLines.Num() >= 4)
	{
		KillLines.RemoveAt(0);
	}
	KillLines.Add({MoveTemp(Words), Time});
}

int32 SGunshipHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FSensorPaint Pen(AllottedGeometry, OutDrawElements, LayerId);
	const APlayerController* Controller = Player.Get();
	const UGunshipHub* Hub = UGunshipHub::Get(Controller);
	if (!Hub || Hub->Phase == EMissionPhase::Loading)
	{
		DrawLoading(Pen);
		return Pen.GetLayer();
	}
	// The gun camera's display. On the ground there is another one
	if (Hub->Phase == EMissionPhase::Menu || UGunshipHub::IsOnFoot(Controller)
		|| (Hub->Plane && Hub->Plane->ActorHasTag(TEXT("AirPilot"))))
	{
		return LayerId;
	}

	const bool bFlying = Hub->Phase == EMissionPhase::Briefing || Hub->Phase == EMissionPhase::Playing;
	if (bFlying && Hub->Plane)
	{
		FVector Eye;
		FRotator Look;
		Controller->GetPlayerViewPoint(Eye, Look);
		const FSensorView View = Hub->Plane->GetView();
		Pen.bNegative = View.Vision == EVision::BlackHot;
		DrawMarks(Pen, *Hub, Eye, Look);
		Pen.Up();
		DrawFrame(Pen, *Hub, View);
		DrawCompass(Pen, FRotator3f::ClampAxis(View.LookAzimuth));
		DrawReticle(Pen, View);
		DrawGuns(Pen, View);
		DrawReadouts(Pen, View);
		DrawSquad(Pen, *Hub);
		DrawKills(Pen);
		Pen.Up();
		DrawWarnings(Pen, View);
		if (Hub->Phase == EMissionPhase::Briefing)
		{
			Pen.Text(Pen.Size.X * 0.5f, Pen.Size.Y * 0.5f + 90.f, TEXT("GUNS LOCKED"), FSensorPaint::Mono(14.f, 160), 0.5f, HudLocal::Ink);
			Pen.Text(Pen.Size.X * 0.5f, Pen.Size.Y * 0.5f - 250.f, PlaceFiles::GetOperation(Hub->PlaceId), FSensorPaint::Mono(22.f, 200), 0.5f, HudLocal::Ink);
			if (Hub->Place)
			{
				Pen.Text(Pen.Size.X * 0.5f, Pen.Size.Y * 0.5f - 212.f, Hub->Place->GetPlaceName().ToString().ToUpper(), FSensorPaint::Mono(13.f, 120), 0.5f, HudLocal::Ink);
			}
		}
	}
	Pen.Up();
	DrawCaptions(Pen);
	return Pen.GetLayer();
}

void SGunshipHud::DrawLoading(FSensorPaint& Pen) const
{
	using namespace HudLocal;
	Pen.bShadow = false;
	const FVector2f Size = Pen.Size;
	Pen.Box(0.f, 0.f, Size.X, Size.Y, FLinearColor(0.004f, 0.005f, 0.005f));
	Pen.Up();
	const double Time = FPlatformTime::Seconds() - Born;
	const float X = Size.X * 0.5f, Y = Size.Y * 0.5f;

	Pen.Corners(X - 250.f, Y - 150.f, 500.f, 300.f, 46.f, 2.f, Ink);
	Pen.Text(X, Y - 60.f, TEXT("ACQUIRING PICTURE"), FSensorPaint::Mono(20.f, 200), 0.5f, Ink);

	const UPlaceFinder* Finder = UPlaceFinder::Get(Player.Get());
	const UGunshipHub* Here = UGunshipHub::Get(Player.Get());
	if (Finder && Finder->GetPercent() > 0)
	{
		Pen.Text(X, Y - 14.f, FString::Printf(TEXT("THE HOST SENDS THE TOWN: %d%%"), Finder->GetPercent()), FSensorPaint::Mono(12.f, 150), 0.5f, Dim);
	}
	else if (Here && !Here->PlaceId.IsNone())
	{
		const FString Name = PlaceFiles::IsMine(Here->PlaceId) ? PlaceFiles::GetOperation(Here->PlaceId) : Here->PlaceId.ToString().Replace(TEXT("_"), TEXT(" ")).ToUpper();
		Pen.Text(X, Y - 14.f, Name, FSensorPaint::Mono(12.f, 150), 0.5f, Dim);
	}
	// Nobody knows how far it is, so the bar only runs
	const int32 Lit = FMath::FloorToInt32(Time * 14.0) % 26;
	for (int32 Index = 0; Index < 20; ++Index)
	{
		const int32 Behind = Lit - Index;
		const float Glow = Behind >= 0 && Behind < 6 ? 0.95f - Behind * 0.13f : 0.12f;
		Pen.Box(X - 160.f + Index * 16.f, Y + 38.f, 11.f, 11.f, FLinearColor(1.f, 1.f, 1.f, Glow));
	}
	if (Time > 60.0)
	{
		Pen.Text(X, Y + 80.f, TEXT("NO PICTURE YET. ESC FOR THE MENU"), FSensorPaint::Mono(12.f, 80), 0.5f, Dim);
	}
	Pen.Text(X, Size.Y - 70.f, TEXT("MAP DATA \u00A9 OPENSTREETMAP CONTRIBUTORS"), FSensorPaint::Mono(8.f, 80), 0.5f, Dim);
}

void SGunshipHud::DrawFrame(FSensorPaint& Pen, const UGunshipHub& Hub, const FSensorView& View) const
{
	using namespace HudLocal;
	const FVector2f Size = Pen.Size;
	Pen.Corners(Edge, Edge, Size.X - Edge * 2.f, Size.Y - Edge * 2.f, 54.f, 3.f, Ink);

	// What the camera shows, top left
	const float Left = Edge + 26.f;
	float Y = Edge + 22.f;
	const FSlateFontInfo Big = FSensorPaint::Mono(24.f, 60);
	const FSlateFontInfo Small = FSensorPaint::Mono(12.f, 60);
	Pen.Text(Left, Y, VisionName(View.Vision), Big, 0.f, Ink);
	const float ZoomX = Left + 128.f;
	Pen.Text(ZoomX, Y + 1.f, FString::Printf(TEXT("FOV %.1f\u00B0"), View.Fov), Small, 0.f, Ink);
	Pen.Box(ZoomX, Y + 28.f, 120.f, 2.f, Dim);
	Pen.Box(ZoomX + FMath::Clamp(View.Zoom, 0.f, 1.f) * 114.f, Y + 22.f, 6.f, 14.f, Ink);
	Pen.Text(ZoomX + 130.f, Y + 20.f, View.Zoom > 0.5f ? TEXT("NARROW") : TEXT("WIDE"), FSensorPaint::Mono(12.f, 60), 0.f, Dim);

	Y += 62.f;
	if (!Hub.Objective.IsEmpty())
	{
		Pen.Box(Left, Y + 2.f, 4.f, 36.f, Ink);
		Pen.Text(Left + 14.f, Y, TEXT("TASK"), FSensorPaint::Mono(12.f, 120), 0.f, Dim);
		Pen.Text(Left + 14.f, Y + 16.f, Hub.Objective.ToString().ToUpper(), FSensorPaint::Mono(13.f, 30), 0.f, Ink);
	}

	// Recorder, top right
	const float Right = Size.X - Edge - 26.f;
	Y = Edge + 22.f;
	const float Width = Pen.Text(Right, Y, Clock(Hub.MissionTime), FSensorPaint::Mono(18.f, 40), 1.f, Ink);
	if (Blink(FPlatformTime::Seconds(), 1.2))
	{
		Pen.Text(Right - Width - 14.f, Y + 6.f, TEXT("REC"), Small, 1.f, Ink);
		Pen.Box(Right - Width - 66.f, Y + 11.f, 10.f, 10.f, Ink);
	}
	Y += 34.f;
	if (Hub.Place)
	{
		Pen.Text(Right, Y, Hub.Place->GetPlaceName().ToString().ToUpper(), FSensorPaint::Mono(12.f, 60), 1.f, Dim);
	}
	Y += 22.f;
	Pen.Text(Right, Y, FString::Printf(TEXT("KILLS %03d   VEH %02d"), Hub.Kills, Hub.VehicleKills), Small, 1.f, Ink);
	Pen.Text(Right, Y + 22.f, FString::Printf(TEXT("SCORE %06d"), FMath::Max(Hub.Score, 0)), Small, 1.f, Ink);
}

void SGunshipHud::DrawCompass(FSensorPaint& Pen, float Heading) const
{
	using namespace HudLocal;
	const float X = Pen.Size.X * 0.5f;
	const float Y = Edge + 20.f;
	constexpr float Half = 270.f;
	constexpr float PerDegree = 6.f;
	const FSlateFontInfo Font = FSensorPaint::Mono(11.f, 0);
	for (int32 Degree = FMath::CeilToInt32((Heading - Half / PerDegree) / 5.f) * 5; Degree <= Heading + Half / PerDegree; Degree += 5)
	{
		const float At = (Degree - Heading) * PerDegree;
		// Soft ends
		const FLinearColor Color(1.f, 1.f, 1.f, 0.92f * FMath::Clamp((Half - FMath::Abs(At)) / 60.f, 0.f, 1.f));
		const bool bLabel = Degree % 15 == 0;
		Pen.Box(X + At - 1.f, Y, 2.f, bLabel ? 14.f : 8.f, Color);
		if (bLabel)
		{
			const int32 Shown = ((Degree % 360) + 360) % 360;
			const TCHAR* Letter = Shown == 0 ? TEXT("N") : Shown == 90 ? TEXT("E") : Shown == 180 ? TEXT("S") : Shown == 270 ? TEXT("W") : nullptr;
			Pen.Text(X + At, Y + 16.f, Letter ? FString(Letter) : FString::Printf(TEXT("%03d"), Shown), Font, 0.5f, Color);
		}
	}
	Pen.Path({FVector2f(X - 8.f, Y - 12.f), FVector2f(X, Y - 2.f), FVector2f(X + 8.f, Y - 12.f)}, 2.f, Ink);
	Pen.Up();
	Pen.bShadow = false;
	Pen.Box(X - 34.f, Y + 38.f, 68.f, 26.f, Ink);
	Pen.Up();
	Pen.Text(X, Y + 40.f, FString::Printf(TEXT("%03d"), FMath::RoundToInt32(Heading) % 360), FSensorPaint::Mono(14.f, 60), 0.5f, Dark);
	Pen.bShadow = true;
}

void SGunshipHud::DrawReticle(FSensorPaint& Pen, const FSensorView& View) const
{
	using namespace HudLocal;
	const float X = FMath::RoundToFloat(Pen.Size.X * 0.5f);
	const float Y = FMath::RoundToFloat(Pen.Size.Y * 0.5f);
	const auto Cross = [&](float Gap, float Arm, float Thick)
	{
		Pen.Box(X - Gap - Arm, Y - Thick * 0.5f, Arm, Thick, Ink);
		Pen.Box(X + Gap, Y - Thick * 0.5f, Arm, Thick, Ink);
		Pen.Box(X - Thick * 0.5f, Y - Gap - Arm, Thick, Arm, Ink);
		Pen.Box(X - Thick * 0.5f, Y + Gap, Thick, Arm, Ink);
	};

	switch (View.Weapon)
	{
	case EGunWeapon::Gun40:
		// Box with a cross through it
		Pen.Corners(X - 74.f, Y - 58.f, 148.f, 116.f, 26.f, 3.f, Ink);
		Cross(16.f, 34.f, 2.f);
		Pen.Box(X - 1.5f, Y - 1.5f, 3.f, 3.f, Ink);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Pen.Box(X + Side * 100.f - 13.f, Y - 1.f, 26.f, 2.f, Ink);
			Pen.Box(X - 1.f, Y + Side * 80.f - 9.f, 2.f, 18.f, Ink);
		}
		break;

	case EGunWeapon::Gun105:
		// A window for one big shell: long sides, open in the middle
		Pen.Corners(X - 260.f, Y - 170.f, 520.f, 340.f, 120.f, 3.f, Ink);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Pen.Box(X + Side * 190.f - 70.f, Y - 1.f, 140.f, 2.f, Ink);
			Pen.Box(X - 1.f, Y + Side * 130.f - 40.f, 2.f, 80.f, Ink);
			for (int32 Notch = 1; Notch <= 3; ++Notch)
			{
				Pen.Box(X + Side * (120.f + Notch * 40.f) - 1.f, Y - 7.f, 2.f, 14.f, Ink);
			}
		}
		Pen.Frame(X - 7.f, Y - 7.f, 14.f, 14.f, 2.f, Ink);
		break;

	default:
		// Fine cross with a ladder for walking the stream onto the target
		Cross(8.f, 24.f, 2.f);
		Pen.Box(X - 1.f, Y - 1.f, 2.f, 2.f, Ink);
		for (int32 Notch = 1; Notch <= 5; ++Notch)
		{
			const float Wide = Notch % 2 == 0 ? 22.f : 12.f;
			Pen.Box(X - Wide * 0.5f, Y + 32.f + Notch * 16.f, Wide, 2.f, Ink);
			if (Notch <= 3)
			{
				Pen.Box(X + 32.f + Notch * 16.f, Y - (Notch % 2 == 0 ? 7.f : 4.f), 2.f, Notch % 2 == 0 ? 14.f : 8.f, Ink);
				Pen.Box(X - 34.f - Notch * 16.f, Y - (Notch % 2 == 0 ? 7.f : 4.f), 2.f, Notch % 2 == 0 ? 14.f : 8.f, Ink);
			}
		}
		break;
	}

	// Loading this gun: a bar under the sight
	const int32 Gun = static_cast<int32>(View.Weapon);
	if (Gun < 3 && View.Ready[Gun] < 0.995f)
	{
		const float Below = Y + (View.Weapon == EGunWeapon::Gun105 ? 196.f : 142.f);
		Pen.Text(X, Below, TEXT("LOADING"), FSensorPaint::Mono(12.f, 200), 0.5f, Ink);
		Pen.Box(X - 70.f, Below + 22.f, 140.f, 5.f, FLinearColor(1.f, 1.f, 1.f, 0.2f));
		Pen.Up();
		Pen.Box(X - 70.f, Below + 22.f, 140.f * FMath::Clamp(View.Ready[Gun], 0.f, 1.f), 5.f, Ink);
	}

	// Hit confirmation
	const float Age = static_cast<float>(Now() - LastKill);
	if (Age >= 0.f && Age < 0.45f)
	{
		const FLinearColor Color(1.f, 1.f, 1.f, 1.f - Age / 0.45f);
		const float Near = 30.f + Age * 40.f, Far = Near + 16.f;
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FVector2f Way(Corner & 1 ? 1.f : -1.f, Corner & 2 ? 1.f : -1.f);
			Pen.Line(FVector2f(X, Y) + Way * Near, FVector2f(X, Y) + Way * Far, 3.f, Color);
		}
	}
	if (Streak > 1 && Age < 1.8f)
	{
		Pen.Text(X + 130.f, Y - 90.f, FString::Printf(TEXT("x%d"), Streak), FSensorPaint::Mono(26.f), 0.f, FLinearColor(1.f, 1.f, 1.f, FMath::Clamp((1.8f - Age) * 2.f, 0.f, 1.f)));
	}
}

void SGunshipHud::DrawGuns(FSensorPaint& Pen, const FSensorView& View) const
{
	using namespace HudLocal;
	static const TCHAR* const Names[3] = {TEXT("25 MM"), TEXT("40 MM"), TEXT("105 MM")};
	static const TCHAR* const Kinds[3] = {TEXT("ROTARY"), TEXT("CANNON"), TEXT("HOWITZER")};
	constexpr float Row = 44.f;
	constexpr float Width = 316.f;
	const float X = Edge + 26.f;
	const float Top = Pen.Size.Y - Edge - 24.f - Row * 3.f;
	const FSlateFontInfo Font = FSensorPaint::Mono(14.f, 40);
	const FSlateFontInfo Tiny = FSensorPaint::Mono(12.f, 80);

	for (int32 Gun = 0; Gun < 3; ++Gun)
	{
		const float Y = Top + Gun * Row;
		if (Gun == static_cast<int32>(View.Weapon))
		{
			Pen.Box(X, Y, Width, Row - 6.f, Ink);
		}
		else
		{
			Pen.Box(X, Y, 3.f, Row - 6.f, Dim);
		}
	}
	Pen.Up();
	for (int32 Gun = 0; Gun < 3; ++Gun)
	{
		const float Y = Top + Gun * Row;
		const bool bPicked = Gun == static_cast<int32>(View.Weapon);
		const float Ready = FMath::Clamp(View.Ready[Gun], 0.f, 1.f);
		const bool bReady = Ready >= 0.995f;
		const FLinearColor Color = bPicked ? Dark : FLinearColor(1.f, 1.f, 1.f, 0.7f);
		// Black on white needs no edge
		Pen.bShadow = !bPicked;
		Pen.Text(X + 12.f, Y + 12.f, FString::FromInt(Gun + 1), Tiny, 0.f, Color);
		Pen.Text(X + 32.f, Y + 7.f, Names[Gun], Font, 0.f, Color);
		Pen.Text(X + 122.f, Y + 12.f, Kinds[Gun], Tiny, 0.f, Color);
		if (bPicked)
		{
			Pen.Text(X + Width - 12.f, Y + 7.f, bReady ? FString::Printf(TEXT("%d/%d"), View.Rounds, View.RoundsFull) : FString(TEXT("LOAD")), Font, 1.f, Color);
		}
		else
		{
			Pen.Text(X + Width - 12.f, Y + 11.f, bReady ? TEXT("RDY") : TEXT("LOAD"), Tiny, 1.f, Color);
		}
		// Rounds left, or how far the loading is
		const float Part = bReady ? (bPicked && View.RoundsFull > 0 ? static_cast<float>(View.Rounds) / View.RoundsFull : 1.f) : Ready;
		if (bPicked || !bReady)
		{
			Pen.Box(X + 12.f, Y + Row - 11.f, (Width - 24.f) * FMath::Clamp(Part, 0.f, 1.f), 2.f, Color);
		}
	}
	Pen.bShadow = true;
}

void SGunshipHud::DrawReadouts(FSensorPaint& Pen, const FSensorView& View) const
{
	using namespace HudLocal;
	const float Right = Pen.Size.X - Edge - 26.f;
	const float Labels = Right - 210.f;
	float Y = Pen.Size.Y - Edge - 24.f - 188.f;
	const FSlateFontInfo Font = FSensorPaint::Mono(13.f, 30);
	const FSlateFontInfo Tiny = FSensorPaint::Mono(12.f, 100);
	const auto Row = [&](const TCHAR* Label, const FString& Value)
	{
		Pen.Text(Labels, Y + 4.f, Label, Tiny, 0.f, Dim);
		Pen.Text(Right, Y, Value, Font, 1.f, Ink);
		Y += 24.f;
	};
	Row(TEXT("ALT"), FString::Printf(TEXT("%.0f M"), View.Altitude / 100.f));
	Row(TEXT("RNG"), FString::Printf(TEXT("%.0f M"), View.SlantRange / 100.f));
	Row(TEXT("EL"), FString::Printf(TEXT("%+.1f\u00B0"), View.LookElevation));
	// Metres from the middle of the town
	Row(TEXT("POS"), FString::Printf(TEXT("%c%04d %c%04d"), View.Aim.X >= 0.0 ? TEXT('N') : TEXT('S'), FMath::RoundToInt32(FMath::Abs(View.Aim.X) / 100.0),
		View.Aim.Y >= 0.0 ? TEXT('E') : TEXT('W'), FMath::RoundToInt32(FMath::Abs(View.Aim.Y) / 100.0)));

	Y += 8.f;
	Pen.Text(Labels, Y + 2.f, TEXT("FLR"), Tiny, 0.f, Dim);
	const int32 Shown = FMath::Clamp(View.Flares, 0, 8);
	for (int32 Index = 0; Index < Shown; ++Index)
	{
		Pen.Box(Right - 8.f - Index * 14.f, Y + 1.f, 8.f, 14.f, Ink);
	}
	if (View.Flares <= 0)
	{
		Pen.Text(Right, Y, TEXT("NONE"), Font, 1.f, Ink);
	}
	Y += 28.f;
	const float Hull = FMath::Clamp(View.Hull, 0.f, 1.f);
	Pen.Text(Labels, Y + 2.f, TEXT("HULL"), Tiny, 0.f, Dim);
	Pen.Frame(Right - 130.f, Y + 2.f, 130.f, 12.f, 1.5f, Ink);
	if (Hull > 0.4f || Blink(FPlatformTime::Seconds(), 0.5))
	{
		Pen.Up();
		Pen.Box(Right - 127.f, Y + 5.f, 124.f * Hull, 6.f, Ink);
	}
}

bool SGunshipHud::Project(const FSensorPaint& Pen, const FVector& Place, FVector2f& Out) const
{
	FVector2D Pixels;
	if (!UGameplayStatics::ProjectWorldToScreen(Player.Get(), Place, Pixels, true))
	{
		return false;
	}
	Out = Pen.FromPixels(Pixels);
	return true;
}

void SGunshipHud::DrawPointer(FSensorPaint& Pen, const FVector& Place, const FVector& Eye, const FRotator& Look, const FString& Label, bool bOnScreenToo) const
{
	using namespace HudLocal;
	constexpr float Inset = 170.f;
	const FVector2f Size = Pen.Size;
	const FSlateFontInfo Font = FSensorPaint::Mono(12.f, 60);
	FVector2f At;
	if (Project(Pen, Place, At) && At.X > Inset * 0.5f && At.X < Size.X - Inset * 0.5f && At.Y > Inset * 0.5f && At.Y < Size.Y - Inset * 0.5f)
	{
		if (bOnScreenToo)
		{
			// A flag that stands on the spot
			Pen.Line(At, At + FVector2f(0.f, -34.f), 1.5f, Ink);
			Pen.Path({At + FVector2f(-7.f, -7.f), At, At + FVector2f(7.f, -7.f)}, 1.5f, Ink);
			Pen.Text(At.X, At.Y - 54.f, Label, Font, 0.5f, Ink);
		}
		return;
	}
	// In the camera's own axes: x ahead, y right, z up. The direction is right even for things behind it.
	const FVector Local = Look.UnrotateVector(Place - Eye);
	FVector2f Way(static_cast<float>(Local.Y), static_cast<float>(-Local.Z));
	if (!Way.Normalize())
	{
		Way = FVector2f(0.f, 1.f);
	}
	const FVector2f Middle = Size * 0.5f;
	const float ToSide = (Middle.X - Inset) / FMath::Max(FMath::Abs(Way.X), 0.001f);
	const float ToEnd = (Middle.Y - Inset) / FMath::Max(FMath::Abs(Way.Y), 0.001f);
	const FVector2f Tip = Middle + Way * FMath::Min(ToSide, ToEnd);
	const FVector2f Side(-Way.Y, Way.X);
	Pen.Path({Tip - Way * 16.f + Side * 12.f, Tip, Tip - Way * 16.f - Side * 12.f, Tip - Way * 16.f + Side * 12.f}, 2.f, Ink);
	Pen.Text(Tip.X - Way.X * 60.f, Tip.Y - Way.Y * 40.f - 8.f, Label, Font, 0.5f, Ink);
}

void SGunshipHud::DrawMarks(FSensorPaint& Pen, const UGunshipHub& Hub, const FVector& Eye, const FRotator& Look) const
{
	using namespace HudLocal;
	if (!Hub.Force)
	{
		return;
	}
	if (Hub.GetWorld()->GetTimeSeconds() - Hub.MarkAt < 12.0)
	{
		DrawPointer(Pen, Hub.MarkPlace, Eye, Look, TEXT("TARGET MARK"), true);
	}
	// Friends in the air, so nobody shoots through them, and enemies up there
	for (TActorIterator<AAirFlight> It(Hub.GetWorld()); bMarks && It; ++It)
	{
		FVector2f At;
		if (It->IsUp() && Project(Pen, It->GetActorLocation(), At))
		{
			Pen.Frame(At.X - 14.f, At.Y - 14.f, 28.f, 28.f, It->bHostile ? 3.f : 1.5f, Ink);
			Pen.Text(At.X, At.Y - 36.f, FString::Printf(TEXT("%s%s %.0f M"), It->bHostile ? TEXT("ENEMY ") : TEXT(""), It->IsJet() ? TEXT("JET") : TEXT("HELICOPTER"),
				FVector::Dist(Eye, It->GetActorLocation()) / 100.0), FSensorPaint::Mono(12.f, 60), 0.5f, Ink);
		}
	}

	TArray<AUnitBase*> Squad;
	Hub.Force->GetUnits(ETeam::Friendly, Squad);
	FVector Middle = FVector::ZeroVector;
	int32 Count = 0;
	float Highest = TNumericLimits<float>::Max();
	float MeanX = 0.f;
	int32 Seen = 0;
	for (const AUnitBase* Unit : Squad)
	{
		if (!Unit || !Unit->IsAlive() || Unit->Kind == EUnitKind::Helicopter)
		{
			continue;
		}
		const FVector Place = Unit->GetActorLocation();
		Middle += Place;
		++Count;
		FVector2f At;
		if (bMarks && Project(Pen, Place, At))
		{
			Pen.Diamond(At, 9.f, 1.5f, FLinearColor(1.f, 1.f, 1.f, 0.75f));
			Highest = FMath::Min(Highest, At.Y);
			MeanX += At.X;
			++Seen;
		}
	}
	if (Count > 0)
	{
		Middle /= Count;
		const FString Label = FString::Printf(TEXT("SQUAD %.0f M"), FVector::Dist(Eye, Middle) / 100.0);
		DrawPointer(Pen, Middle, Eye, Look, Label, false);
		if (Seen > 0)
		{
			Pen.Text(MeanX / Seen, Highest - 32.f, Label, FSensorPaint::Mono(12.f, 60), 0.5f, FLinearColor(1.f, 1.f, 1.f, 0.75f));
		}
	}
	if (!Hub.ObjectivePlace.IsZero())
	{
		const double Left = Count > 0 ? FVector::Dist2D(Middle, Hub.ObjectivePlace) / 100.0 : 0.0;
		// Off screen the arrow to the squad is enough: the goal is never far from them
		FVector2f At;
		const bool bInView = Project(Pen, Hub.ObjectivePlace, At) && At.X > 85.f && At.X < Pen.Size.X - 85.f && At.Y > 85.f && At.Y < Pen.Size.Y - 85.f;
		if (Count == 0 || (Left > 35.0 && bInView))
		{
			DrawPointer(Pen, Hub.ObjectivePlace, Eye, Look, FString::Printf(TEXT("GOAL %.0f M"), Left), true);
		}
	}
}

void SGunshipHud::DrawWarnings(FSensorPaint& Pen, const FSensorView& View) const
{
	using namespace HudLocal;
	const double Time = FPlatformTime::Seconds();
	const float X = Pen.Size.X * 0.5f;
	if (View.bMissileComing)
	{
		const float Y = 190.f;
		const bool bOn = Blink(Time, 0.35);
		if (bOn)
		{
			Pen.Corners(16.f, 16.f, Pen.Size.X - 32.f, Pen.Size.Y - 32.f, 220.f, 8.f, Ink);
			Pen.Box(X - 170.f, Y, 340.f, 58.f, Ink);
		}
		else
		{
			Pen.Frame(X - 170.f, Y, 340.f, 58.f, 3.f, Ink);
		}
		Pen.Up();
		Pen.bShadow = !bOn;
		Pen.Text(X, Y + 9.f, TEXT("MISSILE"), FSensorPaint::Bold(26.f, 260), 0.5f, bOn ? Dark : Ink);
		Pen.bShadow = true;
		Pen.Text(X, Y + 70.f, View.Flares > 0 ? PadInput::Say(TEXT("F: FLARES"), TEXT("B: FLARES")) : TEXT("NO FLARES LEFT"), FSensorPaint::Mono(16.f, 120), 0.5f, Ink);
	}
	else if (View.Hull < 0.4f && Blink(Time, 1.0))
	{
		Pen.Text(X, 190.f, TEXT("HULL DAMAGE"), FSensorPaint::Mono(14.f, 200), 0.5f, Ink);
	}
}

void SGunshipHud::DrawSquad(FSensorPaint& Pen, const UGunshipHub& Hub) const
{
	using namespace HudLocal;
	if (Hub.SquadTotal <= 0)
	{
		return;
	}
	const float Y = Pen.Size.Y - Edge - 40.f;
	const float Width = Hub.SquadTotal * 26.f;
	float X = Pen.Size.X * 0.5f - Width * 0.5f + 13.f;
	for (int32 Index = 0; Index < Hub.SquadTotal; ++Index, X += 26.f)
	{
		const bool bAlive = Index < Hub.SquadAlive;
		if (bAlive)
		{
			// A head and shoulders in two strokes
			Pen.Box(X - 3.f, Y - 9.f, 6.f, 6.f, Ink);
			Pen.Box(X - 7.f, Y - 1.f, 14.f, 9.f, Ink);
		}
		else
		{
			Pen.Line(FVector2f(X - 6.f, Y - 7.f), FVector2f(X + 6.f, Y + 7.f), 1.5f, Dim);
			Pen.Line(FVector2f(X + 6.f, Y - 7.f), FVector2f(X - 6.f, Y + 7.f), 1.5f, Dim);
		}
	}
	Pen.Text(Pen.Size.X * 0.5f, Y + 13.f, FString::Printf(TEXT("SQUAD %d/%d"), Hub.SquadAlive, Hub.SquadTotal), FSensorPaint::Mono(12.f, 80), 0.5f, Ink);
}

void SGunshipHud::DrawKills(FSensorPaint& Pen) const
{
	const double Time = Now();
	const float Right = Pen.Size.X - HudLocal::Edge - 26.f;
	float Y = 230.f;
	for (int32 Index = KillLines.Num() - 1; Index >= 0; --Index)
	{
		const float Age = static_cast<float>(Time - KillLines[Index].Time);
		if (Age < 4.f)
		{
			Pen.Text(Right, Y, KillLines[Index].Words, FSensorPaint::Mono(12.f, 60), 1.f, FLinearColor(1.f, 1.f, 1.f, 0.85f * FMath::Clamp(4.f - Age, 0.f, 1.f)));
			Y += 20.f;
		}
	}
}

void SGunshipHud::DrawCaptions(FSensorPaint& Pen) const
{
	const double Time = Now();
	const FSlateFontInfo Font = FSensorPaint::Bold(17.f);
	const FSlateFontInfo NameFont = FSensorPaint::Mono(12.f, 80);
	const float X = Pen.Size.X * 0.5f;
	const float MaxWidth = FMath::Min(Pen.Size.X * 0.5f, 860.f);
	float Bottom = Pen.Size.Y - 190.f;
	for (int32 Index = Captions.Num() - 1; Index >= 0; --Index)
	{
		const FCaption& Caption = Captions[Index];
		if (Time >= Caption.End)
		{
			continue;
		}
		const float Alpha = static_cast<float>(FMath::Clamp(FMath::Min((Time - Caption.Start) * 8.0, (Caption.End - Time) * 4.0), 0.0, 1.0));
		// Break it into lines by hand: these are single sentences
		TArray<FString> Words;
		Caption.Words.ParseIntoArray(Words, TEXT(" "));
		TArray<FString> Lines;
		FString Current;
		for (const FString& Word : Words)
		{
			const FString Longer = Current.IsEmpty() ? Word : Current + TEXT(" ") + Word;
			if (!Current.IsEmpty() && FSensorPaint::Measure(Longer, Font).X > MaxWidth)
			{
				Lines.Add(Current);
				Current = Word;
			}
			else
			{
				Current = Longer;
			}
		}
		Lines.Add(Current);

		const float Top = Bottom - Lines.Num() * 30.f;
		for (int32 Line = 0; Line < Lines.Num(); ++Line)
		{
			Pen.Text(X, Top + Line * 30.f, Lines[Line], Font, 0.5f, FLinearColor(1.f, 1.f, 1.f, Alpha));
		}
		if (!Caption.Speaker.IsEmpty())
		{
			Pen.Text(X, Top - 22.f, Caption.Speaker, NameFont, 0.5f, FLinearColor(1.f, 1.f, 1.f, 0.6f * Alpha));
		}
		Bottom = Top - 34.f;
	}
}
