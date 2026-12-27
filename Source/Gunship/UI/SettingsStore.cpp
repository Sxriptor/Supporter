#include "UI/SettingsStore.h"

#include "Misc/ConfigCacheIni.h"
#include "Shared/GunshipSettings.h"

void SettingsStore::Load(UGunshipSettings& Settings)
{
	if (!GConfig)
	{
		return;
	}
	const TCHAR* Section = TEXT("Gunship");
	FString Place;
	if (GConfig->GetString(Section, TEXT("Place"), Place, GGameUserSettingsIni) && !Place.IsEmpty())
	{
		Settings.PlaceId = FName(*Place);
	}
	GConfig->GetBool(Section, TEXT("Night"), Settings.bNight, GGameUserSettingsIni);
	GConfig->GetBool(Section, TEXT("Squad"), Settings.bSquad, GGameUserSettingsIni);
	GConfig->GetInt(Section, TEXT("Difficulty"), Settings.Difficulty, GGameUserSettingsIni);
	GConfig->GetFloat(Section, TEXT("MouseSpeed"), Settings.MouseSpeed, GGameUserSettingsIni);
	GConfig->GetFloat(Section, TEXT("StickSpeed"), Settings.StickSpeed, GGameUserSettingsIni);
	GConfig->GetFloat(Section, TEXT("Volume"), Settings.Volume, GGameUserSettingsIni);
	GConfig->GetString(Section, TEXT("LastAddress"), Settings.LastAddress, GGameUserSettingsIni);
	Settings.Difficulty = FMath::Clamp(Settings.Difficulty, 0, 2);
	Settings.MouseSpeed = FMath::Clamp(Settings.MouseSpeed, 0.2f, 3.f);
	Settings.StickSpeed = FMath::Clamp(Settings.StickSpeed, 0.2f, 3.f);
	Settings.Volume = FMath::Clamp(Settings.Volume, 0.f, 1.f);
}

void SettingsStore::Save(const UGunshipSettings& Settings)
{
	if (!GConfig)
	{
		return;
	}
	const TCHAR* Section = TEXT("Gunship");
	GConfig->SetString(Section, TEXT("Place"), *Settings.PlaceId.ToString(), GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("Night"), Settings.bNight, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("Squad"), Settings.bSquad, GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Difficulty"), Settings.Difficulty, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("MouseSpeed"), Settings.MouseSpeed, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("StickSpeed"), Settings.StickSpeed, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("Volume"), Settings.Volume, GGameUserSettingsIni);
	GConfig->SetString(Section, TEXT("LastAddress"), *Settings.LastAddress, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}
