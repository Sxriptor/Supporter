#include "UI/SGunshipMenu.h"

#include "Air/AirFlight.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "GameFramework/PlayerController.h"
#include "Gunship.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Rendering/DrawElements.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Online/OnlineGame.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "Shared/PadInput.h"
#include "UI/SensorPaint.h"
#include "UI/SettingsStore.h"
#include "World/PlaceFinder.h"

namespace MenuLocal
{
	static const FLinearColor Bright(1.f, 1.f, 1.f, 0.95f);
	static const FLinearColor Soft(1.f, 1.f, 1.f, 0.55f);
	static const FLinearColor Faint(1.f, 1.f, 1.f, 0.18f);
	static const FLinearColor PickedInk(0.f, 0.f, 0.f, 0.92f);
	static constexpr float RowsX = 112.f;
	static constexpr float RowsW = 620.f;
	/** Where values and sliders begin, from the left of the row. */
	static constexpr float ValueX = 290.f;
	static constexpr float SliderW = 230.f;
	static const TCHAR* const Levels[3] = {TEXT("EASY"), TEXT("NORMAL"), TEXT("HARD")};
	static const TCHAR* const Missions[4] = {TEXT("ESCORT"), TEXT("EYES AHEAD"), TEXT("DEAD AIR"), TEXT("AIR OPS")};
	static const TCHAR* const LevelNotes[3] = {TEXT("FEWER ATTACKERS, MISSILES HURT LESS"), TEXT("THE WAY IT IS MEANT"), TEXT("BIG WAVES, MORE ARMOR")};
	static const TCHAR* const Keys[9][2] = {
		{TEXT("MOUSE"), TEXT("AIM")},
		{TEXT("LEFT BUTTON"), TEXT("FIRE")},
		{TEXT("RIGHT BUTTON"), TEXT("ZOOM")},
		{TEXT("1 2 3 / WHEEL"), TEXT("25 MM, 40 MM, 105 MM")},
		{TEXT("V"), TEXT("NEXT PICTURE")},
		{TEXT("N / T"), TEXT("NIGHT VISION / THERMAL")},
		{TEXT("F"), TEXT("FLARES")},
		{TEXT("M, [ ]"), TEXT("SQUAD MARKS, HELMET CAMERA")},
		{TEXT("ESC / P"), TEXT("PAUSE")}};
	/** For the player on the ground. */
	static const TCHAR* const SquadKeys[9][2] = {
		{TEXT("W A S D / SPACE"), TEXT("WALK, JUMP")},
		{TEXT("SHIFT / CTRL"), TEXT("RUN, CROUCH")},
		{TEXT("LEFT BUTTON"), TEXT("FIRE")},
		{TEXT("RIGHT BUTTON"), TEXT("AIM")},
		{TEXT("R / Q"), TEXT("RELOAD / SWAP WEAPON")},
		{TEXT("N"), TEXT("NIGHT VISION")},
		{TEXT("1 2 3 / WHEEL"), TEXT("CHOOSE THE GUNSHIP'S GUN")},
		{TEXT("F"), TEXT("MARK A TARGET FOR IT")},
		{TEXT("[ ] / ESC"), TEXT("HELMET CAMERA / PAUSE")}};
	static const TCHAR* const BoatKeys[9][2] = {
		{TEXT("W / S"), TEXT("GAS / BRAKE, REVERSE")},
		{TEXT("A / D"), TEXT("STEER")},
		{TEXT("SHIFT"), TEXT("BOOST")},
		{TEXT("MOUSE"), TEXT("AIM")},
		{TEXT("LEFT BUTTON"), TEXT("FIRE")},
		{TEXT("C"), TEXT("LOOK BACK")},
		{TEXT("L"), TEXT("SEARCHLIGHT")},
		{TEXT("N"), TEXT("NIGHT VISION")},
		{TEXT("ESC / P"), TEXT("PAUSE")}};
	static const TCHAR* const PadBoatKeys[9][2] = {
		{TEXT("RT / LT"), TEXT("GAS / BRAKE, REVERSE")},
		{TEXT("LEFT STICK"), TEXT("STEER")},
		{TEXT("A"), TEXT("BOOST")},
		{TEXT("RIGHT STICK"), TEXT("AIM")},
		{TEXT("RB"), TEXT("FIRE")},
		{TEXT("RIGHT STICK CLICK"), TEXT("LOOK BACK")},
		{TEXT("X"), TEXT("SEARCHLIGHT")},
		{TEXT("D-PAD UP"), TEXT("NIGHT VISION")},
		{TEXT("MENU BUTTON"), TEXT("PAUSE")}};
	static const TCHAR* const HelicopterKeys[9][2] = {
		{TEXT("SHIFT / SPACE"), TEXT("COLLECTIVE UP / DOWN")},
		{TEXT("MOUSE, W S, Q E"), TEXT("PITCH AND ROLL")},
		{TEXT("A / D"), TEXT("PEDALS: TURN")},
		{TEXT("LEFT BUTTON"), TEXT("GUN")},
		{TEXT("RIGHT BUTTON"), TEXT("ROCKETS")},
		{TEXT("F"), TEXT("FLARES")},
		{TEXT("X"), TEXT("HOVER HOLD")},
		{TEXT("C V N T B"), TEXT("LOOK, VIEW, NIGHT, HEAT, DAY")},
		{TEXT("ESC / P"), TEXT("PAUSE")}};
	static const TCHAR* const JetKeys[9][2] = {
		{TEXT("W / S, SHIFT"), TEXT("THROTTLE, AFTERBURNER")},
		{TEXT("MOUSE, A / D"), TEXT("STICK: ROLL AND PULL")},
		{TEXT("SPACE / CTRL, Q / E"), TEXT("PULL, PUSH, RUDDER")},
		{TEXT("LEFT BUTTON"), TEXT("GUN")},
		{TEXT("RIGHT BUTTON"), TEXT("ROCKETS")},
		{TEXT("MIDDLE BUTTON"), TEXT("MISSILE, WITH A LOCK")},
		{TEXT("F"), TEXT("FLARES")},
		{TEXT("C V N T B"), TEXT("LOOK, VIEW, NIGHT, HEAT, DAY")},
		{TEXT("ESC / P"), TEXT("PAUSE")}};
	/** The same for the Xbox controller. */
	static const TCHAR* const PadKeys[9][2] = {
		{TEXT("RIGHT STICK"), TEXT("AIM")},
		{TEXT("RT"), TEXT("FIRE")},
		{TEXT("LT"), TEXT("ZOOM")},
		{TEXT("LB / RB"), TEXT("25 MM, 40 MM, 105 MM")},
		{TEXT("Y"), TEXT("NEXT PICTURE")},
		{TEXT("A / X"), TEXT("NIGHT VISION / THERMAL")},
		{TEXT("B"), TEXT("FLARES")},
		{TEXT("D-PAD DOWN, < >"), TEXT("SQUAD MARKS, HELMET CAMERA")},
		{TEXT("MENU BUTTON"), TEXT("PAUSE")}};
	static const TCHAR* const PadSquadKeys[9][2] = {
		{TEXT("LEFT STICK, CLICK"), TEXT("WALK, RUN")},
		{TEXT("A / B"), TEXT("JUMP / CROUCH")},
		{TEXT("RT / LT"), TEXT("FIRE / AIM")},
		{TEXT("X / Y"), TEXT("RELOAD / SWAP WEAPON")},
		{TEXT("D-PAD UP"), TEXT("NIGHT VISION")},
		{TEXT("LB"), TEXT("CHOOSE THE GUNSHIP'S GUN")},
		{TEXT("RB"), TEXT("MARK A TARGET FOR IT")},
		{TEXT("D-PAD DOWN, < >"), TEXT("SQUAD MARKS, HELMET CAMERA")},
		{TEXT("MENU BUTTON"), TEXT("PAUSE")}};
	static const TCHAR* const PadHelicopterKeys[9][2] = {
		{TEXT("LEFT STICK"), TEXT("PITCH AND ROLL")},
		{TEXT("RIGHT STICK"), TEXT("COLLECTIVE AND PEDALS")},
		{TEXT("RT / LT"), TEXT("GUN / ROCKETS")},
		{TEXT("A"), TEXT("HOVER HOLD")},
		{TEXT("B"), TEXT("FLARES")},
		{TEXT("LB + RIGHT STICK"), TEXT("LOOK ROUND")},
		{TEXT("Y / X"), TEXT("OUTSIDE VIEW / NEXT PICTURE")},
		{TEXT("D-PAD DOWN, < >"), TEXT("SQUAD MARKS, HELMET CAMERA")},
		{TEXT("MENU BUTTON"), TEXT("PAUSE")}};
	static const TCHAR* const PadJetKeys[9][2] = {
		{TEXT("LEFT STICK"), TEXT("ROLL AND PULL")},
		{TEXT("RIGHT STICK"), TEXT("THROTTLE AND RUDDER")},
		{TEXT("RB"), TEXT("AFTERBURNER")},
		{TEXT("RT / LT"), TEXT("GUN / ROCKETS")},
		{TEXT("A"), TEXT("MISSILE, WITH A LOCK")},
		{TEXT("B"), TEXT("FLARES")},
		{TEXT("LB + RIGHT STICK"), TEXT("LOOK ROUND")},
		{TEXT("Y / X"), TEXT("OUTSIDE VIEW / NEXT PICTURE")},
		{TEXT("MENU BUTTON"), TEXT("PAUSE")}};
}

void SGunshipMenu::Construct(const FArguments& InArgs)
{
	Player = InArgs._Player;
	bGuest = UGunshipHub::IsGuest(Player.Get());
	const UOnlineGame* Online = UOnlineGame::Get(Player.Get());
	bHosting = Online && Online->IsHosting();
	OnChoice = InArgs._OnChoice;
	Root = InArgs._Page;
	ForceVolatile(true);
	if (Root == EMenuPage::Main || Root == EMenuPage::End)
	{
		const FString Path = FPlatformProperties::RequiresCookedData()
			? FPaths::ProjectContentDir() / TEXT("UI/FlightLine.png")
			: FPaths::ProjectDir() / TEXT("Source/Gunship/UI/FlightLine.png");
		FlightLine.Reset(FImageUtils::ImportFileAsTexture2D(Path));
		if (FlightLine.IsValid())
		{
			BaseBrush.SetResourceObject(FlightLine.Get());
			BaseBrush.DrawAs = ESlateBrushDrawType::Image;
		}
	}
	FindPlaces();
	OpenPage(Root);
	if (UPlaceFinder* Finder = UPlaceFinder::Get(Player.Get()))
	{
		Finder->OnFound.AddSP(this, &SGunshipMenu::HandleFound);
		if (Root == EMenuPage::Main && !bGuest && (Finder->IsBusy() || FParse::Param(FCommandLine::Get(), TEXT("ShowAddress"))))
		{
			OpenPage(EMenuPage::Address);
		}
	}
	if (Root == EMenuPage::Main && Online && !bGuest && (!Online->Problem.IsEmpty() || FParse::Param(FCommandLine::Get(), TEXT("ShowOnline"))))
	{
		// Straight to where it says what went wrong
		OpenPage(EMenuPage::Online);
	}
}

void SGunshipMenu::FindPlaces()
{
	Places.Reset();
	// The player's own first
	for (const FName Id : PlaceFiles::GetMine())
	{
		FPlace Place;
		Place.Id = Id;
		Place.bReal = true;
		if (PlaceFiles::GetTitle(Id, Place.Name, Place.Biome))
		{
			Places.Add(MoveTemp(Place));
		}
	}
	const int32 Mine = Places.Num();
	const FString Folder = FPaths::ProjectContentDir() / TEXT("Places");
	FString Text;
	TArray<TSharedPtr<FJsonValue>> Entries;
	if (FFileHelper::LoadFileToString(Text, *(Folder / TEXT("index.json")), FFileHelper::EHashOptions::None, FILEREAD_Silent))
	{
		TSharedPtr<FJsonValue> Whole;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (FJsonSerializer::Deserialize(Reader, Whole) && Whole.IsValid())
		{
			const TSharedPtr<FJsonValue>& Top = Whole;
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Top->Type == EJson::Array)
			{
				Entries = Top->AsArray();
			}
			else if (Top->Type == EJson::Object && Top->AsObject()->TryGetArrayField(TEXT("places"), List) && List)
			{
				Entries = *List;
			}
		}
	}
	for (const TSharedPtr<FJsonValue>& Entry : Entries)
	{
		if (!Entry.IsValid() || Entry->Type != EJson::Object)
		{
			continue;
		}
		const TSharedPtr<FJsonObject> Object = Entry->AsObject();
		FString Id;
		if (!Object.IsValid() || !Object->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty())
		{
			continue;
		}
		FPlace& Place = Places.AddDefaulted_GetRef();
		Place.Id = FName(*Id);
		Place.Name = Id;
		Object->TryGetStringField(TEXT("name"), Place.Name);
		Object->TryGetStringField(TEXT("biome"), Place.Biome);
		Object->TryGetBoolField(TEXT("real"), Place.bReal);
	}
	if (Places.Num() == Mine)
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.json")), true, false);
		Files.Sort();
		for (const FString& File : Files)
		{
			const FString Id = FPaths::GetBaseFilename(File);
			if (Id != TEXT("index"))
			{
				FPlace& Place = Places.AddDefaulted_GetRef();
				Place.Id = FName(*Id);
				Place.Name = Id.Replace(TEXT("_"), TEXT(" "));
			}
		}
	}
	UE_LOG(LogGunship, Log, TEXT("Menu: %d places"), Places.Num());

	UGunshipSettings* Settings = UGunshipSettings::Get(Player.Get());
	if (Settings && !Places.IsEmpty() && !CurrentPlace())
	{
		Settings->PlaceId = Places[Mine < Places.Num() ? Mine : 0].Id;
	}
}

const SGunshipMenu::FPlace* SGunshipMenu::CurrentPlace() const
{
	const UGunshipSettings* Settings = UGunshipSettings::Get(Player.Get());
	return Settings ? Places.FindByPredicate([Settings](const FPlace& Place) { return Place.Id == Settings->PlaceId; }) : nullptr;
}

void SGunshipMenu::Save() const
{
	if (const UGunshipSettings* Settings = UGunshipSettings::Get(Player.Get()))
	{
		SettingsStore::Save(*Settings);
	}
}

void SGunshipMenu::OpenPage(EMenuPage New)
{
	const EMenuPage Old = Page;
	Page = New;
	Opened = FPlatformTime::Seconds();
	Dragged = INDEX_NONE;
	Picked = 0;
	Rows.Reset();

	const auto Button = [this](const TCHAR* Label, TFunction<void()> Press, bool bBig = false)
	{
		FRow& Row = Rows.AddDefaulted_GetRef();
		Row.Label = Label;
		Row.Press = MoveTemp(Press);
		Row.bBig = bBig;
	};
	const auto Choice = [this](const TCHAR* Label, TFunction<FString()> Value, TFunction<void(int32)> Step)
	{
		FRow& Row = Rows.AddDefaulted_GetRef();
		Row.Label = Label;
		Row.Value = MoveTemp(Value);
		Row.Step = MoveTemp(Step);
	};
	const auto Slider = [this](const TCHAR* Label, TFunction<FString()> Value, TFunction<float()> Part, TFunction<void(float)> SetPart)
	{
		FRow& Row = Rows.AddDefaulted_GetRef();
		Row.Label = Label;
		Row.Value = MoveTemp(Value);
		Row.Part = MoveTemp(Part);
		Row.SetPart = MoveTemp(SetPart);
	};

	const TWeakObjectPtr<UGunshipSettings> Settings = UGunshipSettings::Get(Player.Get());
	// The boat is a role with one mission, for one player alone
	const auto Boat = [this, Settings] { return !bGuest && Settings.IsValid() && Settings->FieldOp == 5; };
	const auto Role = [this, Choice, Settings, Boat]
	{
		if (IConsoleVariable* Air = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Air")))
		{
			const bool Foot = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Ground")) != nullptr;
			Choice(TEXT("ROLE"),
				[Settings, Air, Foot, Boat]() -> FString
				{
					if (Boat()) return TEXT("BOAT");
					if (Air->GetInt()) return Air->GetInt()==2 ? TEXT("JET") : TEXT("HELICOPTER");
					return Foot && Settings.IsValid() && Settings->bSquad ? TEXT("SQUAD") : TEXT("GUNNER");
				},
				[this, Settings, Air, Foot, Boat](int32 Dir)
				{
					if (!Settings.IsValid()) return;
					const int32 Roles = Foot ? 4 : 3, Count = Roles + (bGuest || bHosting ? 0 : 1);
					const int32 Old = Boat() ? Roles : Air->GetInt() ? Air->GetInt() : Foot && Settings->bSquad ? 3 : 0;
					const int32 Next = (Old + Count + Dir) % Count;
					const bool bWasBoat = Boat();
					if (Next == Roles || bWasBoat) Settings->FieldOp = Next == Roles ? 5 : 0;
					Settings->bSquad = Next == 3 && Foot;
					Air->Set(Next >= 3 || Next == Roles ? 0 : Next, ECVF_SetByCode);
				});
		}
	};

	switch (New)
	{
	case EMenuPage::Main:
		if (bGuest)
		{
			Role();
			Button(TEXT("SETTINGS"), [this] { OpenPage(EMenuPage::Settings); });
			Button(TEXT("CONTROLS"), [this] { OpenPage(EMenuPage::Controls); });
			Button(TEXT("LEAVE THE GAME"), [this] { Choose(EMenuChoice::Leave); });
			break;
		}
		Button(TEXT("PLAY"), [this] { Choose(EMenuChoice::Play); }, true);
		Role();
		if (IConsoleVariable* Wing = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Wingman")))
		{
			Choice(TEXT("WINGMAN"),
				[Wing]() -> FString { return Wing->GetInt()==2 ? TEXT("JET") : Wing->GetInt()==1 ? TEXT("HELICOPTER") : TEXT("OFF"); },
				[Wing](int32 Dir) { Wing->Set((Wing->GetInt()+Dir+3)%3, ECVF_SetByCode); });
		}
		Choice(TEXT("PLACE"),
			[this, Settings]() -> FString
			{
				if (const FPlace* Place = CurrentPlace())
				{
					return Place->Name.ToUpper();
				}
				return Settings.IsValid() ? Settings->PlaceId.ToString().ToUpper() : FString();
			},
			[this, Settings](int32 Way)
			{
				if (Settings.IsValid() && !Places.IsEmpty())
				{
					const FPlace* Place = CurrentPlace();
					const int32 Index = Place ? static_cast<int32>(Place - Places.GetData()) : 0;
					Settings->PlaceId = Places[(Index + Way + Places.Num()) % Places.Num()].Id;
				}
			});
		Button(TEXT("PLAY AT YOUR ADDRESS"), [this] { OpenPage(EMenuPage::Address); });
		Choice(TEXT("MISSION"),
			[Settings, Boat]() -> FString
			{
				if (Boat()) return TEXT("RIVER RUN");
				const int32 Mode = Settings.IsValid() ? FMath::Clamp(Settings->FieldOp, 0, 4) : 0;
				if (Mode < 4)
				{
					return MenuLocal::Missions[Mode];
				}
				const IConsoleVariable* Air = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Air"));
				const int32 Flown = Air && !Settings->bSquad ? Air->GetInt() : 0;
				return Flown == 2 ? TEXT("LAST LIGHT") : Flown == 1 ? TEXT("ONE SEAT LEFT") : Settings->bSquad ? TEXT("WRONG TURN") : TEXT("PILOTS OR SQUAD");
			},
			[Settings, Boat](int32 Way) { if (Settings.IsValid() && !Boat()) { Settings->FieldOp = (FMath::Clamp(Settings->FieldOp, 0, 4) + Way + 5) % 5; } });
		Choice(TEXT("ENEMIES"),
			[Settings]() -> FString { return Settings.IsValid() && Settings->bZombies ? TEXT("ZOMBIES") : TEXT("MILITARY"); },
			[Settings](int32) { if (Settings.IsValid()) Settings->bZombies = !Settings->bZombies; });
		Choice(TEXT("TIME"),
			[Settings]() -> FString { return Settings.IsValid() && Settings->bZombies ? TEXT("NIGHT ONLY") : Settings.IsValid() && !Settings->bNight ? TEXT("DAY") : TEXT("NIGHT"); },
			[Settings](int32) { if (Settings.IsValid() && !Settings->bZombies) { Settings->bNight = !Settings->bNight; } });
		Choice(TEXT("DIFFICULTY"),
			[Settings]() -> FString { return MenuLocal::Levels[Settings.IsValid() ? FMath::Clamp(Settings->Difficulty, 0, 2) : 1]; },
			[Settings](int32 Way) { if (Settings.IsValid()) { Settings->Difficulty = (FMath::Clamp(Settings->Difficulty, 0, 2) + Way + 3) % 3; } });
		Button(bHosting ? TEXT("ONLINE: OPEN") : TEXT("PLAY ONLINE"), [this] { OpenPage(EMenuPage::Online); });
		Button(TEXT("SETTINGS"), [this] { OpenPage(EMenuPage::Settings); });
		Button(TEXT("CONTROLS"), [this] { OpenPage(EMenuPage::Controls); });
		Button(TEXT("QUIT"), [this] { Choose(EMenuChoice::Quit); });
		break;

	case EMenuPage::Online:
		if (bHosting)
		{
			Button(TEXT("STOP HOSTING"), [this] { Choose(EMenuChoice::Leave); });
			Button(TEXT("BACK"), [this] { GoBack(); });
			break;
		}
		Button(TEXT("HOST A GAME"), [this] { Choose(EMenuChoice::Host); });
		{
			FRow& Row = Rows.AddDefaulted_GetRef();
			Row.Label = TEXT("ADDRESS");
			Row.Value = [Settings]() -> FString { return Settings.IsValid() ? Settings->LastAddress : FString(); };
			Row.Press = [this] { Join(); };
			Row.Type = [Settings](TCHAR Letter)
			{
				if (!Settings.IsValid())
				{
					return;
				}
				FString& Address = Settings->LastAddress;
				if (Letter == 8)
				{
					Address.LeftChopInline(1);
				}
				else if (Address.Len() < 64 && (FChar::IsAlnum(Letter) || Letter == TEXT('.') || Letter == TEXT(':') || Letter == TEXT('-')))
				{
					Address.AppendChar(Letter);
				}
			};
		}
		Button(TEXT("JOIN"), [this] { Join(); });
		Button(TEXT("BACK"), [this] { GoBack(); });
		break;

	case EMenuPage::Address:
		{
			FRow& Row = Rows.AddDefaulted_GetRef();
			Row.Label = TEXT("ADDRESS");
			Row.Value = [Settings]() -> FString { return Settings.IsValid() ? Settings->HomeAddress : FString(); };
			Row.Press = [this] { FindAddress(); };
			Row.Type = [Settings](TCHAR Letter)
			{
				if (!Settings.IsValid())
				{
					return;
				}
				FString& Address = Settings->HomeAddress;
				if (Letter == 8)
				{
					Address.LeftChopInline(1);
				}
				else if (Letter >= 32 && Letter != 127 && Address.Len() < 120)
				{
					Address.AppendChar(Letter);
				}
			};
		}
		Button(TEXT("BUILD MY TOWN"), [this] { FindAddress(); });
		if (!PlaceFiles::GetMine().IsEmpty())
		{
			Button(TEXT("DELETE MY TOWNS FROM THIS PC"), [this]
			{
				PlaceFiles::DeleteMine();
				FindPlaces();
				Save();
				OpenPage(EMenuPage::Address);
			});
		}
		Button(TEXT("BACK"), [this] { GoBack(); });
		break;

	case EMenuPage::Joining:
		Button(TEXT("CANCEL"), [this] { GoBack(); });
		break;

	case EMenuPage::Settings:
		Slider(TEXT("MOUSE SPEED"),
			[Settings] { return FString::Printf(TEXT("%.2f"), Settings.IsValid() ? Settings->MouseSpeed : 1.f); },
			[Settings] { return Settings.IsValid() ? (Settings->MouseSpeed - 0.2f) / 2.8f : 0.3f; },
			[Settings](float Part) { if (Settings.IsValid()) { Settings->MouseSpeed = 0.2f + FMath::Clamp(Part, 0.f, 1.f) * 2.8f; } });
		Slider(TEXT("STICK SPEED"),
			[Settings] { return FString::Printf(TEXT("%.2f"), Settings.IsValid() ? Settings->StickSpeed : 1.f); },
			[Settings] { return Settings.IsValid() ? (Settings->StickSpeed - 0.2f) / 2.8f : 0.3f; },
			[Settings](float Part) { if (Settings.IsValid()) { Settings->StickSpeed = 0.2f + FMath::Clamp(Part, 0.f, 1.f) * 2.8f; } });
		Slider(TEXT("VOLUME"),
			[Settings] { return FString::Printf(TEXT("%.0f%%"), (Settings.IsValid() ? Settings->Volume : 1.f) * 100.f); },
			[Settings] { return Settings.IsValid() ? Settings->Volume : 1.f; },
			[Settings](float Part) { if (Settings.IsValid()) { Settings->Volume = FMath::Clamp(Part, 0.f, 1.f); } });
		Button(TEXT("BACK"), [this] { GoBack(); });
		break;

	case EMenuPage::Controls:
		Button(TEXT("BACK"), [this] { GoBack(); });
		break;

	case EMenuPage::Pause:
		Button(TEXT("RESUME"), [this] { Choose(EMenuChoice::Resume); }, true);
		if (!bGuest)
		{
			Button(TEXT("RESTART"), [this] { Choose(EMenuChoice::Play); });
		}
		Button(TEXT("SETTINGS"), [this] { OpenPage(EMenuPage::Settings); });
		Button(TEXT("CONTROLS"), [this] { OpenPage(EMenuPage::Controls); });
		Button(bGuest ? TEXT("LEAVE THE GAME") : TEXT("MAIN MENU"), [this] { Choose(bGuest ? EMenuChoice::Leave : EMenuChoice::MainMenu); });
		break;

	case EMenuPage::End:
		if (bGuest)
		{
			Button(TEXT("LEAVE THE GAME"), [this] { Choose(EMenuChoice::Leave); });
			break;
		}
		if (Settings.IsValid() && Places.Num() > 1)
		{
			const FPlace* Current = CurrentPlace();
			NextPlace = Current ? (Current - Places.GetData() + 1) % Places.Num() : 0;
			Button(TEXT("NEXT MISSION"), [this, Settings]
			{
				if (Settings.IsValid() && Places.IsValidIndex(NextPlace))
				{
					Settings->PlaceId = Places[NextPlace].Id;
					Choose(EMenuChoice::Play);
				}
			}, true);
		}
		Button(TEXT("REPLAY"), [this] { Choose(EMenuChoice::Play); });
		Button(TEXT("MAIN MENU"), [this] { Choose(EMenuChoice::MainMenu); });
		break;
	}

	// Coming back: stand on the row that led there
	if (Old == EMenuPage::Address && New == EMenuPage::Main)
	{
		Picked = FMath::Max(Rows.IndexOfByPredicate([](const FRow& Row) { return Row.Label == TEXT("PLAY AT YOUR ADDRESS"); }), 0);
	}
	if (Old == EMenuPage::Settings || Old == EMenuPage::Controls || (Old == EMenuPage::Online && New == EMenuPage::Main))
	{
		const FString From = Old == EMenuPage::Settings ? TEXT("SETTINGS") : Old == EMenuPage::Controls ? TEXT("CONTROLS") : bHosting ? TEXT("ONLINE: OPEN") : TEXT("PLAY ONLINE");
		Picked = FMath::Max(Rows.IndexOfByPredicate([&From](const FRow& Row) { return Row.Label == From; }), 0);
	}
}

void SGunshipMenu::Join()
{
	const UGunshipSettings* Settings = UGunshipSettings::Get(Player.Get());
	UOnlineGame* Online = UOnlineGame::Get(Player.Get());
	Save();
	if (Settings && Online && Online->Join(Settings->LastAddress))
	{
		OpenPage(EMenuPage::Joining);
	}
}

void SGunshipMenu::FindAddress()
{
	const UGunshipSettings* Settings = UGunshipSettings::Get(Player.Get());
	UPlaceFinder* Finder = UPlaceFinder::Get(Player.Get());
	if (Settings && Finder)
	{
		Finder->Find(Settings->HomeAddress);
	}
}

void SGunshipMenu::HandleFound(FName Id)
{
	UGunshipSettings* Settings = UGunshipSettings::Get(Player.Get());
	if (!Settings || bChosen)
	{
		return;
	}
	Settings->PlaceId = Id;
	FindPlaces();
	Save();
	if (Page == EMenuPage::Address)
	{
		// PLAY is the first row there
		OpenPage(EMenuPage::Main);
		Picked = 0;
	}
}

void SGunshipMenu::GoBack()
{
	if (Page == EMenuPage::Address)
	{
		if (UPlaceFinder* Finder = UPlaceFinder::Get(Player.Get()))
		{
			Finder->Cancel();
		}
	}
	UOnlineGame* Online = UOnlineGame::Get(Player.Get());
	if (Page == EMenuPage::Joining)
	{
		if (Online)
		{
			Online->CancelJoin();
		}
		OpenPage(EMenuPage::Online);
		return;
	}
	if (Page == EMenuPage::Online && Online)
	{
		Online->Problem.Reset();
	}
	if (Page != Root)
	{
		Save();
		OpenPage(Root);
	}
	else if (Page == EMenuPage::Pause)
	{
		Choose(EMenuChoice::Resume);
	}
}

void SGunshipMenu::Choose(EMenuChoice What)
{
	if (bChosen)
	{
		return;
	}
	bChosen = true;
	Save();
	const UGunshipSettings* Settings = UGunshipSettings::Get(Player.Get());
	IConsoleVariable* Role = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Ground"));
	if (What == EMenuChoice::Play && Settings && Role)
	{
		Role->Set(Settings->bSquad ? 1 : 0, ECVF_SetByCode);
	}
	// May take this widget off the screen: nothing may come after it
	OnChoice.ExecuteIfBound(What);
}

void SGunshipMenu::Sound(const TCHAR* Name) const
{
	if (UGunshipHub* Hub = UGunshipHub::Get(Player.Get()))
	{
		Hub->OnUiSound.Broadcast(FName(Name));
	}
}

void SGunshipMenu::Pick(int32 Row, bool bSound)
{
	if (Rows.IsValidIndex(Row) && Row != Picked)
	{
		Picked = Row;
		if (bSound)
		{
			Sound(TEXT("hover"));
		}
	}
}

void SGunshipMenu::PressRow(int32 Row)
{
	if (!Rows.IsValidIndex(Row))
	{
		return;
	}
	if (Rows[Row].Press)
	{
		Sound(TEXT("click"));
		// A copy: the function may throw all rows away
		const TFunction<void()> Press = Rows[Row].Press;
		Press();
	}
	else if (Rows[Row].Step)
	{
		StepRow(Row, 1);
	}
}

void SGunshipMenu::StepRow(int32 Row, int32 Way)
{
	if (!Rows.IsValidIndex(Row))
	{
		return;
	}
	if (Rows[Row].Step)
	{
		Sound(TEXT("click"));
		Rows[Row].Step(Way);
		Save();
	}
	else if (Rows[Row].SetPart && Rows[Row].Part)
	{
		Sound(TEXT("hover"));
		Rows[Row].SetPart(Rows[Row].Part() + Way * 0.05f);
	}
}

FReply SGunshipMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	FKey Key = InKeyEvent.GetKey();
	PadInput::Saw(Key, 1.f);
	const bool bPad = Key.IsGamepadKey();
	if (bPad)
	{
		// From here on it is the key it stands for
		Key = Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up ? EKeys::Up
			: Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down ? EKeys::Down
			: Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left ? EKeys::Left
			: Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right ? EKeys::Right
			: Key == EKeys::Gamepad_FaceButton_Bottom ? EKeys::Enter
			: Key == EKeys::Gamepad_FaceButton_Right || (Key == EKeys::Gamepad_Special_Right && Root == EMenuPage::Pause) ? EKeys::Escape
			: EKeys::Invalid;
		if (Key == EKeys::Invalid)
		{
			// Slate would move the focus away with some of the others
			return FReply::Handled();
		}
	}
	const int32 Count = FMath::Max(Rows.Num(), 1);
	if (Rows.IsValidIndex(Picked) && Rows[Picked].Type)
	{
		// Letters are letters here
		if (Key == EKeys::V && InKeyEvent.IsControlDown())
		{
			FString Pasted;
			FPlatformApplicationMisc::ClipboardPaste(Pasted);
			for (const TCHAR Letter : Pasted.Left(120))
			{
				Rows[Picked].Type(Letter);
			}
			return FReply::Handled();
		}
		if (Key != EKeys::Up && Key != EKeys::Down && Key != EKeys::Enter && Key != EKeys::Escape)
		{
			return bPad ? FReply::Handled() : FReply::Unhandled();
		}
	}
	if (Key == EKeys::Up || Key == EKeys::W)
	{
		Pick((Picked + Count - 1) % Count);
	}
	else if (Key == EKeys::Down || Key == EKeys::S)
	{
		Pick((Picked + 1) % Count);
	}
	else if (Key == EKeys::Left || Key == EKeys::A)
	{
		StepRow(Picked, -1);
	}
	else if (Key == EKeys::Right || Key == EKeys::D)
	{
		StepRow(Picked, 1);
	}
	else if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
	{
		if (!InKeyEvent.IsRepeat())
		{
			PressRow(Picked);
		}
	}
	else if (Key == EKeys::Escape || (Key == EKeys::P && Root == EMenuPage::Pause))
	{
		if (!InKeyEvent.IsRepeat())
		{
			GoBack();
		}
	}
	else
	{
		return FReply::Unhandled();
	}
	return FReply::Handled();
}

FReply SGunshipMenu::OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent)
{
	// The sticks also come as buttons, see OnKeyDown. Slate must not look for another widget with them
	return FReply::Handled();
}

FReply SGunshipMenu::OnKeyChar(const FGeometry& MyGeometry, const FCharacterEvent& InCharacterEvent)
{
	if (Rows.IsValidIndex(Picked) && Rows[Picked].Type && !InCharacterEvent.IsControlDown())
	{
		Rows[Picked].Type(InCharacterEvent.GetCharacter());
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SGunshipMenu::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f Point = FSensorPaint::ToDesign(MyGeometry, FVector2f(MouseEvent.GetScreenSpacePosition()));
	if (Dragged != INDEX_NONE)
	{
		Drag(Point);
		return FReply::Handled();
	}
	// Only a mouse that really moves: else it would fight with the arrow keys
	const int32 Row = MouseEvent.GetCursorDelta().IsNearlyZero() ? INDEX_NONE : RowAt(Point);
	if (!MouseEvent.GetCursorDelta().IsNearlyZero())
	{
		PadInput::bInUse = false;
	}
	if (Row != INDEX_NONE)
	{
		Pick(Row);
	}
	return FReply::Handled();
}

void SGunshipMenu::Drag(const FVector2f& Point)
{
	if (Rows.IsValidIndex(Dragged) && Rows[Dragged].SetPart)
	{
		Rows[Dragged].SetPart((Point.X - MenuLocal::RowsX - MenuLocal::ValueX) / MenuLocal::SliderW);
	}
}

FReply SGunshipMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const TSharedRef<SWidget> Me = AsShared();
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const FVector2f Point = FSensorPaint::ToDesign(MyGeometry, FVector2f(MouseEvent.GetScreenSpacePosition()));
		const int32 Row = RowAt(Point);
		if (Row != INDEX_NONE)
		{
			Pick(Row, false);
			if (Rows[Row].SetPart)
			{
				Sound(TEXT("click"));
				Dragged = Row;
				Drag(Point);
				return FReply::Handled().CaptureMouse(Me).SetUserFocus(Me);
			}
			if (Rows[Row].Step)
			{
				// The arrow on the left goes back, all the rest goes on
				const float X = Point.X - MenuLocal::RowsX - MenuLocal::ValueX;
				StepRow(Row, X > -20.f && X < 40.f ? -1 : 1);
			}
			else if (!Rows[Row].Type)
			{
				PressRow(Row);
				// The menu may be closed by now, then the game has the focus
				return FReply::Handled();
			}
		}
	}
	return FReply::Handled().SetUserFocus(Me);
}

FReply SGunshipMenu::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SGunshipMenu::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Dragged != INDEX_NONE)
	{
		Dragged = INDEX_NONE;
		Save();
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Handled();
}

float SGunshipMenu::RowHeight(int32 Row) const
{
	return Rows.IsValidIndex(Row) && Rows[Row].bBig ? 72.f : (Page == EMenuPage::Main ? 40.f : 50.f);
}

float SGunshipMenu::RowTop(int32 Row) const
{
	float Top = Page == EMenuPage::Main ? 350.f : 390.f;
	if (Page == EMenuPage::Controls)
	{
		Top = 760.f;
	}
	else if (Page == EMenuPage::End)
	{
		Top = 720.f;
	}
	else if (Page == EMenuPage::Online || Page == EMenuPage::Address)
	{
		Top = 660.f;
	}
	for (int32 Index = 0; Index < Row; ++Index)
	{
		Top += RowHeight(Index) + (Rows[Index].bBig ? 16.f : 6.f);
	}
	return Top;
}

int32 SGunshipMenu::RowAt(const FVector2f& Point) const
{
	for (int32 Row = 0; Row < Rows.Num(); ++Row)
	{
		const float Top = RowTop(Row);
		if (Point.X >= MenuLocal::RowsX && Point.X <= MenuLocal::RowsX + MenuLocal::RowsW && Point.Y >= Top && Point.Y <= Top + RowHeight(Row))
		{
			return Row;
		}
	}
	return INDEX_NONE;
}

int32 SGunshipMenu::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace MenuLocal;
	FSensorPaint Pen(AllottedGeometry, OutDrawElements, LayerId);
	Pen.bShadow = false;
	const FVector2f Size = Pen.Size;
	const float In = FMath::Clamp(static_cast<float>(FPlatformTime::Seconds() - Opened) * 6.f, 0.f, 1.f);

	if (FlightLine.IsValid())
	{
		const FVector2f View = AllottedGeometry.GetLocalSize();
		const FVector2f Image(FlightLine->GetSizeX(), FlightLine->GetSizeY());
		const FVector2f Extent = Image * FMath::Max(View.X / Image.X, View.Y / Image.Y);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform((View - Extent) * 0.5f)),
			&BaseBrush);
		Pen.Up();
	}
	Pen.Box(0.f, 0.f, Size.X, Size.Y, FLinearColor(0.f, 0.f, 0.f, FlightLine.IsValid() ? 0.12f : 0.5f));
	Pen.Up();
	Pen.Fade(0.f, 0.f, FMath::Min(1150.f, Size.X), Size.Y, FLinearColor(0.f, 0.f, 0.f, 0.9f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
	Pen.Up();
	Pen.Corners(44.f, 44.f, Size.X - 88.f, Size.Y - 88.f, 54.f, 3.f, Bright);

	// Name of the page
	FString Title = TEXT("GUNSHIP");
	FString Under = TEXT("HOME BASE   /   FLIGHT OPERATIONS");
	if (Page == EMenuPage::Settings)
	{
		Title = TEXT("SETTINGS");
		Under = TEXT("KEPT FOR NEXT TIME");
	}
	else if (Page == EMenuPage::Controls)
	{
		Title = TEXT("CONTROLS");
		const UGunshipSettings* Mine = UGunshipSettings::Get(Player.Get());
		Under = Mine && Mine->FieldOp == 5 ? TEXT("YOU HAVE THE TILLER, YOUR CREW HAS THE RIFLES") : TEXT("YOU ARE THE GUNNER, THE PLANE FLIES ITSELF");
	}
	else if (Page == EMenuPage::Pause)
	{
		const bool bAlone = !bGuest && !bHosting;
		Title = bAlone ? TEXT("PAUSED") : TEXT("MENU");
		Under = bAlone ? TEXT("HOLDING THE ORBIT") : TEXT("THE OTHERS PLAY ON");
	}
	else if (Page == EMenuPage::Online)
	{
		Title = TEXT("ONLINE");
		Under = TEXT("COVER THE SQUAD TOGETHER, UP TO FOUR PLAYERS");
	}
	else if (Page == EMenuPage::Address)
	{
		Title = TEXT("YOUR ADDRESS");
		Under = TEXT("A MISSION IN YOUR OWN STREET");
	}
	else if (Page == EMenuPage::Joining)
	{
		Title = TEXT("CONNECTING");
		Under = TEXT("WAITING FOR AN ANSWER");
	}
	else if (Page == EMenuPage::Main && bGuest)
	{
		Title = TEXT("CONNECTED");
		Under = TEXT("WAITING FOR THE HOST TO START");
	}
	else if (Page == EMenuPage::End)
	{
		const UGunshipHub* Hub = UGunshipHub::Get(Player.Get());
		const bool bWon = Hub && Hub->Phase == EMissionPhase::Won;
		const bool bOwnWords = Hub && !Hub->EndReason.IsEmpty();
		Title = !bWon ? TEXT("MISSION LOST") : bOwnWords ? TEXT("MISSION DONE") : TEXT("SQUAD OUT");
		Under = TEXT("THEY ARE ON THEIR WAY HOME");
		if (!bWon || bOwnWords)
		{
			Under = Hub ? Hub->EndReason.ToString().ToUpper() : FString();
		}
	}
	Pen.Text(RowsX - 6.f, 150.f, Title, FSensorPaint::Heavy(66.f, 90), 0.f, Bright);
	Pen.Text(RowsX, 268.f, Under, FSensorPaint::Mono(13.f, 160), 0.f, Soft);
	// A range scale as the dividing line
	Pen.Box(RowsX, 318.f, RowsW, 2.f, Soft);
	for (int32 Notch = 0; Notch <= 20; ++Notch)
	{
		Pen.Box(RowsX + Notch * (RowsW - 2.f) / 20.f, 320.f, 2.f, Notch % 5 == 0 ? 14.f : 7.f, Soft);
	}

	Pen.Opacity = In;
	if (Page == EMenuPage::Controls)
	{
		DrawControls(Pen);
	}
	else if (Page == EMenuPage::End)
	{
		DrawResult(Pen);
		if (Places.IsValidIndex(NextPlace))
		{
			const FPlace& Next = Places[NextPlace];
			Pen.Text(Size.X - 90.f, Size.Y - 220.f, TEXT("NEXT MISSION   /   ") + PlaceFiles::GetOperation(Next.Id),
				FSensorPaint::Mono(13.f, 100), 1.f, Bright);
			Pen.Text(Size.X - 90.f, Size.Y - 184.f, Next.Name.ToUpper(), FSensorPaint::Heavy(28.f, 60), 1.f, Bright);
		}
	}
	else if (Page == EMenuPage::Online)
	{
		DrawOnline(Pen);
	}
	else if (Page == EMenuPage::Address)
	{
		DrawAddress(Pen);
	}
	else if (Page == EMenuPage::Main && !bGuest)
	{
		DrawPlaceCard(Pen);
	}
	DrawRows(Pen);
	Pen.Opacity = 1.f;

	Pen.Text(RowsX, Size.Y - 92.f, TEXT("MAP DATA \u00A9 OPENSTREETMAP CONTRIBUTORS"), FSensorPaint::Mono(8.f, 80), 0.f, Soft);
	return Pen.GetLayer();
}

void SGunshipMenu::DrawRows(FSensorPaint& Pen) const
{
	using namespace MenuLocal;
	// First all the bars, then all the text over them
	for (int32 Row = 0; Row < Rows.Num(); ++Row)
	{
		const float Top = RowTop(Row), Height = RowHeight(Row);
		if (Row == Picked)
		{
			Pen.Box(RowsX, Top, RowsW, Height, Bright);
		}
		else
		{
			Pen.Box(RowsX, Top, 3.f, Height, Rows[Row].bBig ? Bright : Faint);
		}
	}
	Pen.Up();
	for (int32 Row = 0; Row < Rows.Num(); ++Row)
	{
		const FRow& Item = Rows[Row];
		const float Top = RowTop(Row), Height = RowHeight(Row);
		const float Middle = Top + Height * 0.5f;
		const bool bPicked = Row == Picked;
		const FLinearColor Color = bPicked ? PickedInk : Bright;
		const FSlateFontInfo Font = Item.bBig ? FSensorPaint::Bold(28.f, 160) : FSensorPaint::Mono(16.f, 90);
		Pen.Text(RowsX + 24.f, Middle - FSensorPaint::Measure(Item.Label, Font).Y * 0.5f, Item.Label, Font, 0.f, Color);
		if (Item.bBig && bPicked)
		{
			// The small box cross of the 40 mm
			const float X = RowsX + RowsW - 46.f;
			Pen.Corners(X - 16.f, Middle - 14.f, 32.f, 28.f, 8.f, 3.f, Color);
			Pen.Box(X - 6.f, Middle - 1.f, 12.f, 2.f, Color);
			Pen.Box(X - 1.f, Middle - 6.f, 2.f, 12.f, Color);
		}
		if (!Item.Value)
		{
			continue;
		}
		const FString Value = Item.Value();
		const float X = RowsX + ValueX;
		if (Item.Part)
		{
			const float Part = FMath::Clamp(Item.Part(), 0.f, 1.f);
			Pen.Box(X, Middle - 1.f, SliderW, 2.f, FLinearColor(Color.R, Color.G, Color.B, 0.4f));
			Pen.Box(X, Middle - 3.f, SliderW * Part, 6.f, Color);
			Pen.Box(X + SliderW * Part - 4.f, Middle - 11.f, 8.f, 22.f, Color);
			Pen.Text(RowsX + RowsW - 20.f, Middle - FSensorPaint::Measure(Value, Font).Y * 0.5f, Value, Font, 1.f, Color);
			continue;
		}
		if (Item.Type)
		{
			// A blinking end while it is picked
			const bool bEnd = bPicked && FMath::Fmod(FPlatformTime::Seconds(), 1.0) < 0.5;
			const FString Typed = Value.IsEmpty() && !bPicked ? TEXT("TYPE OR PASTE IT") : Value + (bEnd ? TEXT("_") : TEXT(""));
			Pen.Text(X, Middle - FSensorPaint::Measure(TEXT("0"), Font).Y * 0.5f, Typed, Value.Len() > 22 ? FSensorPaint::Mono(8.f, 0) : FSensorPaint::Mono(16.f, 0), 0.f, Value.IsEmpty() && !bPicked ? Soft : Color);
			continue;
		}
		// Long names of places get smaller letters instead of running out
		const float Right = RowsX + RowsW - 24.f;
		float Points = 16.f;
		while (Points > 8.f && FSensorPaint::Measure(Value, FSensorPaint::Mono(Points, 40)).X > Right - X - 52.f)
		{
			Points -= 1.f;
		}
		const FSlateFontInfo ValueFont = FSensorPaint::Mono(Points, 40);
		Pen.Text((X + Right) * 0.5f, Middle - FSensorPaint::Measure(Value, ValueFont).Y * 0.5f, Value, ValueFont, 0.5f, Color);
		const FLinearColor Arrow = bPicked ? Color : Soft;
		Pen.Path({FVector2f(X + 9.f, Middle - 8.f), FVector2f(X, Middle), FVector2f(X + 9.f, Middle + 8.f)}, 2.f, Arrow);
		Pen.Path({FVector2f(Right - 9.f, Middle - 8.f), FVector2f(Right, Middle), FVector2f(Right - 9.f, Middle + 8.f)}, 2.f, Arrow);
	}
}

void SGunshipMenu::DrawControls(FSensorPaint& Pen) const
{
	using namespace MenuLocal;
	const FSlateFontInfo Font = FSensorPaint::Mono(14.f, 50);
	const UGunshipSettings* Settings = UGunshipSettings::Get(Player.Get());
	const int32 Flies = UAirSession::GetWish();
	const bool bSquad = Settings && Settings->bSquad && IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Ground"));
	const bool bBoat = Settings && Settings->FieldOp == 5;
	const auto& Board = bBoat ? BoatKeys : Flies == 1 ? HelicopterKeys : Flies == 2 ? JetKeys : bSquad ? SquadKeys : Keys;
	const auto& Pad = bBoat ? PadBoatKeys : Flies == 1 ? PadHelicopterKeys : Flies == 2 ? PadJetKeys : bSquad ? PadSquadKeys : PadKeys;
	const auto& Shown = PadInput::bInUse ? Pad : Board;
	float Y = 370.f;
	for (int32 Line = 0; Line < 9; ++Line)
	{
		Pen.Text(RowsX, Y, Shown[Line][0], Font, 0.f, Bright);
		Pen.Text(RowsX + ValueX, Y, Shown[Line][1], Font, 0.f, Soft);
		Pen.Box(RowsX, Y + 30.f, RowsW, 1.f, Faint);
		Y += 40.f;
	}
}

void SGunshipMenu::DrawOnline(FSensorPaint& Pen) const
{
	using namespace MenuLocal;
	const UOnlineGame* Online = UOnlineGame::Get(Player.Get());
	if (!Online)
	{
		return;
	}
	TArray<FString> Lines;
	if (bHosting)
	{
		const int32 Guests = Online->CountGuests();
		Lines.Add(FString::Printf(TEXT("GUESTS HERE: %d"), Guests));
		Lines.Add(TEXT("BACK, THEN PLAY: EVERYBODY STARTS TOGETHER."));
		Lines.Add(TEXT("GUESTS CAN ALSO COME IN DURING A MISSION."));
		Lines.Add(FString::Printf(TEXT("SAME HOUSE: THEY JOIN %s"), *Online->GetHomeAddress()));
		Lines.Add(TEXT("INTERNET: THEY JOIN YOUR PUBLIC ADDRESS."));
	}
	else
	{
		Lines.Add(TEXT("HOST: FORWARD UDP PORT 7777 ON YOUR ROUTER"));
		Lines.Add(TEXT("TO THIS PC, AND LET THE GAME THROUGH THE FIREWALL."));
		Lines.Add(FString::Printf(TEXT("THIS PC IS %s"), *Online->GetHomeAddress()));
		Lines.Add(TEXT("JOIN: TYPE THE ADDRESS OF THE HOST, PRESS ENTER."));
	}
	float Y = 370.f;
	for (const FString& Line : Lines)
	{
		Pen.Text(RowsX, Y, Line, FSensorPaint::Mono(12.f, 40), 0.f, Soft);
		Y += 36.f;
	}
	if (!Online->Problem.IsEmpty())
	{
		Pen.Text(RowsX, 590.f, Online->Problem, FSensorPaint::Bold(15.f, 60), 0.f, Bright);
	}
}

void SGunshipMenu::DrawAddress(FSensorPaint& Pen) const
{
	using namespace MenuLocal;
	const TCHAR* const Lines[] = {
		TEXT("STREET, TOWN, COUNTRY. ANY ADDRESS ON EARTH."),
		TEXT("HOUSES STAND WHERE THE REAL ONES ARE. THEY DO NOT LOOK"),
		TEXT("LIKE THEM. NOTHING IS MADE UP: WHAT IS MISSING ON THE MAP"),
		TEXT("IS MISSING HERE. THE ADDRESS GOES TO OPENSTREETMAP, IS NOT"),
		TEXT("SAVED. FRIENDS WHO JOIN YOU THERE SEE THE STREETS.")};
	float Y = 370.f;
	for (const TCHAR* Line : Lines)
	{
		Pen.Text(RowsX, Y, Line, FSensorPaint::Mono(12.f, 40), 0.f, Soft);
		Y += 34.f;
	}
	const UPlaceFinder* Finder = UPlaceFinder::Get(Player.Get());
	if (Finder && !Finder->GetStatus().IsEmpty())
	{
		Pen.Text(RowsX, 566.f, Finder->GetStatus(), FSensorPaint::Bold(15.f, 60), 0.f, Bright);
		if (Finder->IsBusy())
		{
			const int32 Lit = FMath::FloorToInt32(FPlatformTime::Seconds() * 10.0) % 20;
			for (int32 Index = 0; Index < 20; ++Index)
			{
				Pen.Box(RowsX + Index * 16.f, 612.f, 11.f, 11.f, Index < Finder->GetPart() * 20.f || Index == Lit ? Bright : Faint);
			}
		}
	}
}

void SGunshipMenu::DrawPlaceCard(FSensorPaint& Pen) const
{
	using namespace MenuLocal;
	const UGunshipSettings* Settings = UGunshipSettings::Get(Player.Get());
	const float Right = Pen.Size.X - 84.f;
	const float Y = Pen.Size.Y - 250.f;
	Pen.bShadow = true;
	if (const FPlace* Place = CurrentPlace())
	{
		Pen.Text(Right, Y, Place->bReal ? TEXT("REAL TOWN") : TEXT("MADE UP TOWN"), FSensorPaint::Mono(11.f, 160), 1.f, Soft);
		const FString Whole = Place->Name.ToUpper();
		FString Town, Country;
		if (!Whole.Split(TEXT(","), &Town, &Country))
		{
			Town = Whole;
		}
		Country.TrimStartAndEndInline();
		Pen.Text(Right, Y + 22.f, Town, FSensorPaint::Heavy(34.f, 60), 1.f, Bright);
		if (!Country.IsEmpty() && !Place->Biome.IsEmpty())
		{
			Country += TEXT(" / ");
		}
		Pen.Text(Right, Y + 82.f, Country + Place->Biome.ToUpper(), FSensorPaint::Mono(13.f, 100), 1.f, Bright);
	}
	if (Settings)
	{
		Pen.Text(Right, Y - 30.f, PlaceFiles::GetOperation(Settings->PlaceId), FSensorPaint::Mono(15.f, 160), 1.f, Bright);
		Pen.Text(Right, Y + 114.f, LevelNotes[FMath::Clamp(Settings->Difficulty, 0, 2)], FSensorPaint::Mono(10.f, 80), 1.f, Soft);
	}
	Pen.bShadow = false;
}

void SGunshipMenu::DrawResult(FSensorPaint& Pen) const
{
	using namespace MenuLocal;
	const UGunshipHub* Hub = UGunshipHub::Get(Player.Get());
	if (!Hub)
	{
		return;
	}
	float Y = 370.f;
	const auto Line = [&](const TCHAR* Label, const FString& Value)
	{
		Pen.Text(RowsX, Y + 8.f, Label, FSensorPaint::Mono(14.f, 100), 0.f, Soft);
		Pen.Text(RowsX + RowsW, Y, Value, FSensorPaint::Bold(22.f, 40), 1.f, Bright);
		Pen.Box(RowsX, Y + 46.f, RowsW, 1.f, Faint);
		Y += 60.f;
	};
	const int32 Seconds = FMath::FloorToInt32(Hub->MissionTime);
	Line(TEXT("SCORE"), FString::FromInt(FMath::Max(Hub->Score, 0)));
	Line(TEXT("KILLS"), FString::FromInt(Hub->Kills));
	Line(TEXT("VEHICLES"), FString::FromInt(Hub->VehicleKills));
	if (Hub->SquadTotal > 0)
		Line(Hub->Phase == EMissionPhase::Won && !Hub->EndReason.IsEmpty() ? TEXT("RESCUED") : TEXT("SQUAD ALIVE"), FString::Printf(TEXT("%d OF %d"), Hub->SquadAlive, Hub->SquadTotal));
	Line(TEXT("TIME"), FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60));
}
