#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "InputCoreTypes.h"

/** The Xbox controller. Buttons are bound next to the keys they stand for; here is what everybody needs for the sticks and the hints. */
namespace PadInput
{
	/** The last thing touched was the controller: hints name its buttons. */
	inline bool bInUse = false;

	inline void Saw(const FKey& Key, float Amount)
	{
		if (Key.IsGamepadKey())
		{
			// A stick at rest is never quite still
			bInUse |= !Key.IsAnalog() || FMath::Abs(Amount) > 0.3f;
		}
		else if (!Key.IsAnalog() || Amount != 0.f)
		{
			bInUse = false;
		}
	}

	inline const TCHAR* Say(const TCHAR* Keyboard, const TCHAR* Pad)
	{
		return bInUse ? Pad : Keyboard;
	}

	/** Right and up are positive, never longer than 1. Bend makes it finer around the middle. */
	inline FVector2D Stick(const APlayerController& Player, bool bRight, double Bend = 1.6)
	{
		if (!Player.PlayerInput)
		{
			return FVector2D::ZeroVector;
		}
		// Raw: Unreal cuts a cross out of the middle, axis by axis, and slow diagonals suffer
		const FVector2D Raw(Player.PlayerInput->GetRawKeyValue(bRight ? EKeys::Gamepad_RightX : EKeys::Gamepad_LeftX),
			// FSceneViewport turns the right one upside down on its way in, and only that one
			bRight ? -Player.PlayerInput->GetRawKeyValue(EKeys::Gamepad_RightY) : Player.PlayerInput->GetRawKeyValue(EKeys::Gamepad_LeftY));
		constexpr double Dead = 0.2, Full = 0.96;
		const double Size = Raw.Size();
		return Size <= Dead ? FVector2D::ZeroVector : Raw / Size * FMath::Pow(FMath::Min((Size - Dead) / (Full - Dead), 1.0), Bend);
	}
}
