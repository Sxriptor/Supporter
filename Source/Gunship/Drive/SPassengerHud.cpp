#include "Drive/SPassengerHud.h"

#include "Drive/SVanHud.h"
#include "Drive/VanNavigator.h"
#include "Drive/VanPassenger.h"
#include "Drive/VanUnit.h"
#include "Shared/GunshipHub.h"
#include "Shared/PadInput.h"
#include "UI/SensorPaint.h"

int32 SPassengerHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const AVanPassenger* Me = Rider.Get();
	const UGunshipHub* Hub = UGunshipHub::Get(Me);
	const AVanUnit* Van = Me ? Me->GetVan() : nullptr;
	if (!Hub || !Van || Hub->Phase == EMissionPhase::Menu || Hub->Phase == EMissionPhase::Loading)
	{
		return LayerId;
	}
	const FLinearColor White(1.f, 1.f, 1.f), Soft(1.f, 1.f, 1.f, .55f), Amber(1.f, .62f, .12f), Red(1.f, .2f, .12f);
	FSensorPaint Pen(AllottedGeometry, OutDrawElements, LayerId);
	const float X = Pen.Size.X * .5f, Y = Pen.Size.Y * .5f, Low = Pen.Size.Y;
	if (Hub->Phase == EMissionPhase::Briefing || Hub->Phase == EMissionPhase::Playing)
	{
		if (Me->CanAim())
		{
			Pen.Line({X - 16.f, Y}, {X - 6.f, Y}, 2.f, White);
			Pen.Line({X + 6.f, Y}, {X + 16.f, Y}, 2.f, White);
			Pen.Line({X, Y - 16.f}, {X, Y - 6.f}, 2.f, White);
			Pen.Line({X, Y + 6.f}, {X, Y + 16.f}, 2.f, White);
		}
		else
		{
			Pen.Text(X, Y + 60.f, Me->GetSeat() == 0 ? TEXT("TURN TO THE WINDOW TO SHOOT") : TEXT("TURN TO THE BACK TO SHOOT"), FSensorPaint::Mono(13.f), .5f, Soft);
		}
		if (Me->SinceHit() < .15f || Me->SinceKill() < .5f)
		{
			const FLinearColor Color = Me->SinceKill() < .5f ? Red : White;
			for (const float A : {-1.f, 1.f})
			{
				for (const float B : {-1.f, 1.f})
				{
					Pen.Line({X + A * 9.f, Y + B * 9.f}, {X + A * 18.f, Y + B * 18.f}, 2.5f, Color);
				}
			}
		}
		const float Load = Me->GetLoading();
		Pen.Text(Pen.Size.X - 40.f, Low - 92.f, Load >= 0.f ? FString(TEXT("LOADING")) : FString::Printf(TEXT("%d / %d"), Me->GetRounds(), AVanPassenger::FullRounds), FSensorPaint::Heavy(30.f), 1.f, Me->GetRounds() < 8 ? Amber : White);
		Pen.Text(Pen.Size.X - 40.f, Low - 46.f, FString::Printf(TEXT("KILLS %d"), Me->GetKills()), FSensorPaint::Mono(13.f), 1.f, Soft);
		Pen.Text(X, Low - 46.f, FString::Printf(TEXT("%.0f KM/H    FUEL %.0f%%    VAN %.0f%%"), FMath::Abs(Van->GetSpeed()) * .036f, Van->Fuel * 100.f, Van->GetHealth() * 100.f), FSensorPaint::Mono(14.f), .5f,
			Van->GetHealth() < .3f || Van->Fuel < .12f ? Amber : White);
		if (const FVanNavigator* Way = Van->GetNavigator())
		{
			// The friend with the map is this one
			const float Side = 330.f;
			DrawVanMap(Pen, FVector2f(54.f + Side * .5f, Low - 54.f - Side * .5f), Side, 28000.0, *Way, Van->GetActorLocation(), Van->GetActorForwardVector());
			Pen.Up();
			Pen.Text(54.f + Side * .5f, Low - Side - 110.f, Way->Next, FSensorPaint::Bold(18.f), .5f, Way->bTurnBack ? Amber : White);
		}
		if (Me->AreKeysShown())
		{
			const FString Keys = PadInput::Say(TEXT("LEFT: FIRE   RIGHT: AIM   R: LOAD   N: NIGHT VISION   H: KEYS"), TEXT("RT: FIRE   LT: AIM   X: LOAD   PAD UP: NIGHT VISION   VIEW: KEYS"));
			Pen.Text(X, Low - 82.f, Keys, FSensorPaint::Mono(12.f), .5f, Amber);
		}
	}
	Pen.Up();
	Pen.Text(X, 34.f, Hub->Objective.ToString().ToUpper(), FSensorPaint::Mono(13.f, 60), .5f, White);
	const FString Said = Me->GetSaid();
	if (!Said.IsEmpty())
	{
		Pen.Text(X, 72.f, Said, FSensorPaint::Bold(17.f), .5f, White);
	}
	return Pen.GetLayer();
}
