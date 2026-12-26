#pragma once

#include "CoreMinimal.h"

class UGunshipSettings;

/** Keeps what the player picked in the user's settings file. */
namespace SettingsStore
{
	void Load(UGunshipSettings& Settings);
	void Save(const UGunshipSettings& Settings);
}
