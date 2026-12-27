#include "Audio/SoundDirector.h"

#include "AudioDevice.h"
#include "Audio/GameAudio.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gunship.h"
#include "Shared/GunshipBases.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "Sound/SoundWave.h"

#include <initializer_list>

namespace SoundDirectorPrivate
{
	struct FTake
	{
		const TCHAR* Id;
		int32 Take;
		const TCHAR* Speaker;
		const TCHAR* Words;
	};

	const FTake AllTakes[] =
	{
#include "Audio/RadioLines.inl"
	};

	const TCHAR* const Effects[] =
	{
		TEXT("gun25_loop"), TEXT("gun25_tail"), TEXT("gun40"), TEXT("gun105"), TEXT("reload_105"), TEXT("clip_40"),
		TEXT("case_25"), TEXT("case_40_1"), TEXT("case_40_2"), TEXT("case_105_1"), TEXT("case_105_2"),
		TEXT("blast_25"), TEXT("blast_40"), TEXT("blast_105"), TEXT("collapse"), TEXT("crack_far"),
		TEXT("plane_loop"), TEXT("wind_loop"), TEXT("missile_whoosh"), TEXT("warning_loop"), TEXT("flares"), TEXT("plane_hit"),
		TEXT("radio_in"), TEXT("radio_out"), TEXT("ui_click"), TEXT("ui_hover"), TEXT("ui_switch"), TEXT("ui_dry"),
		TEXT("music_menu"), TEXT("sting_win"), TEXT("sting_lost")
	};

	constexpr float PlaneVolume = 0.24f;
	constexpr float WindVolume = 0.1f;
	constexpr float Gun25Volume = 0.5f;
	/** The real 4 to 5 seconds would feel broken. */
	constexpr double TravelPart = 0.22;
	constexpr double TravelMost = 1.2;
	constexpr double SoundSpeed = 34300.0;

	FName VoiceName(const FTake& Take)
	{
		return FName(*FString::Printf(TEXT("vo_%s_%d"), Take.Id, Take.Take));
	}

	bool SaysOneOf(const FString& Id, std::initializer_list<const TCHAR*> Starts)
	{
		for (const TCHAR* Start : Starts)
		{
			if (Id.StartsWith(Start))
			{
				return true;
			}
		}
		return false;
	}

	/** 3 breaks into whatever is on the air, 0 is small talk. */
	int32 PriorityOf(const FString& Id)
	{
		if (SaysOneOf(Id, {TEXT("missile_warning"), TEXT("friendly_hit"), TEXT("mission_")}))
		{
			return 3;
		}
		if (SaysOneOf(Id, {TEXT("brief_"), TEXT("weapons_free"), TEXT("danger_close"), TEXT("missile_"), TEXT("plane_hit"), TEXT("helo_"), TEXT("air_"), TEXT("squad_air_"),
			TEXT("squad_pinned"), TEXT("squad_armor"), TEXT("squad_checkpoint"), TEXT("squad_lz"), TEXT("squad_man_down"), TEXT("squad_aboard")}))
		{
			return 2;
		}
		return SaysOneOf(Id, {TEXT("squad_"), TEXT("kill_multi"), TEXT("kill_vehicle")}) ? 1 : 0;
	}

	double PatienceOf(const FString& Id, int32 Priority)
	{
		if (SaysOneOf(Id, {TEXT("mission_"), TEXT("brief_")}))
		{
			return 60.0;
		}
		return Priority == 0 ? 2.5 : Priority == 1 ? 6.0 : Priority == 2 ? 15.0 : 5.0;
	}

	/** Answers to a key: only the newest one matters. */
	bool IsSwitchLine(const FString& Id)
	{
		return SaysOneOf(Id, {TEXT("gun_"), TEXT("vision_")});
	}
}

ASoundDirector::ASoundDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	// The volume can be changed in the pause menu
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ASoundDirector::BeginPlay()
{
	Super::BeginPlay();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(SoundDirectorPrivate::AllTakes); ++Index)
	{
		Takes.FindOrAdd(FName(SoundDirectorPrivate::AllTakes[Index].Id)).Add(Index);
	}
	UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub)
	{
		return;
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		for (const TCHAR* Name : SoundDirectorPrivate::Effects)
		{
			Loaded.Add(GameAudio::Find(Name));
		}
		for (const SoundDirectorPrivate::FTake& Take : SoundDirectorPrivate::AllTakes)
		{
			Loaded.Add(GameAudio::Find(SoundDirectorPrivate::VoiceName(Take)));
		}
		TArray<FName> Shouts;
		FEnemyVoices::GetSounds(Shouts);
		for (const FName Shout : Shouts)
		{
			Loaded.Add(GameAudio::Find(Shout));
		}
		Loaded.RemoveAll([](const TObjectPtr<USoundWave>& Wave) { return Wave == nullptr; });
		UE_LOG(LogGunship, Log, TEXT("Sound: %d of %d waves found"), Loaded.Num(),
			static_cast<int32>(UE_ARRAY_COUNT(SoundDirectorPrivate::Effects) + UE_ARRAY_COUNT(SoundDirectorPrivate::AllTakes)) + Shouts.Num());
	}

	Hub->OnShot.AddUObject(this, &ASoundDirector::HandleShot);
	Hub->OnBlast.AddUObject(this, &ASoundDirector::HandleBlast);
	Hub->OnGroundShot.AddUObject(this, &ASoundDirector::HandleGroundShot);
	Hub->OnCollapse.AddUObject(this, &ASoundDirector::HandleCollapse);
	Hub->OnMissile.AddUObject(this, &ASoundDirector::HandleMissile);
	Hub->OnSquadMissile.AddWeakLambda(this, [this](const FVector& From, APlaneBase*)
	{
		GameAudio::PlayToward(this, TEXT("missile_whoosh"), From, 0.35f, FMath::FRandRange(0.95f, 1.05f));
	});
	Hub->OnFlares.AddUObject(this, &ASoundDirector::HandleFlares);
	Hub->OnUnitKilled.AddUObject(this, &ASoundDirector::HandleUnitKilled);
	Hub->OnVision.AddUObject(this, &ASoundDirector::HandleVision);
	Hub->OnUiSound.AddUObject(this, &ASoundDirector::HandleUiSound);
	Hub->OnPhase.AddUObject(this, &ASoundDirector::HandlePhase);
	Hub->OnRadio.AddUObject(this, &ASoundDirector::HandleRadio);

	PlaneLoop = GameAudio::Start(this, TEXT("plane_loop"), SoundDirectorPrivate::PlaneVolume, 1.f, true);
	WindLoop = GameAudio::Start(this, TEXT("wind_loop"), SoundDirectorPrivate::WindVolume, 1.f, true);
	HandlePhase(Hub->Phase);
}

void ASoundDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnShot.RemoveAll(this);
		Hub->OnBlast.RemoveAll(this);
		Hub->OnGroundShot.RemoveAll(this);
		Hub->OnCollapse.RemoveAll(this);
		Hub->OnMissile.RemoveAll(this);
		Hub->OnFlares.RemoveAll(this);
		Hub->OnUnitKilled.RemoveAll(this);
		Hub->OnVision.RemoveAll(this);
		Hub->OnUiSound.RemoveAll(this);
		Hub->OnPhase.RemoveAll(this);
		Hub->OnRadio.RemoveAll(this);
	}
	for (UAudioComponent* Playing : {PlaneLoop.Get(), WindLoop.Get(), Gun25Loop.Get(), WarningLoop.Get(), Music.Get(), Voice.Get()})
	{
		if (IsValid(Playing))
		{
			Playing->Stop();
		}
	}
	Super::EndPlay(Reason);
}

void ASoundDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	const UGunshipSettings* Settings = UGunshipSettings::Get(this);
	const float Wanted = Settings ? FMath::Clamp(Settings->Volume, 0.f, 1.f) : 1.f;
	if (Wanted != AppliedVolume)
	{
		// The whole device, so sounds other systems start through GameAudio follow too
		if (FAudioDevice* Device = World->GetAudioDeviceRaw())
		{
			Device->SetTransientPrimaryVolume(Wanted);
			AppliedVolume = Wanted;
		}
	}
	if (World->IsPaused())
	{
		return;
	}

	if (bGun25 && Now() - LastShot25 > 0.13)
	{
		StopGun25(true);
	}
	if (ReloadSoundAt >= 0.0 && Now() >= ReloadSoundAt)
	{
		ReloadSoundAt = -1.0;
		GameAudio::Start(this, TEXT("reload_105"), 0.5f);
	}
	for (int32 Index = Casings.Num() - 1; Index >= 0; --Index)
	{
		if (Now() >= Casings[Index].Time)
		{
			const FCasing Casing = Casings[Index];
			Casings.RemoveAt(Index);
			GameAudio::Start(this, Casing.Sound, Casing.Volume, Casing.Pitch);
		}
	}
	if (const UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		EnemyVoices.Tick(*this, *Hub, Now());
	}
	WatchPlane();
	PlayLateSounds();
	UpdateRadio();
	UpdateLevels(DeltaSeconds);
}

double ASoundDirector::Now() const
{
	return GetWorld()->GetTimeSeconds();
}

// ---------------------------------------------------------------- the plane

void ASoundDirector::HandleShot(EGunWeapon Weapon, const FVector& Muzzle)
{
	const double Time = Now();
	const float Quieter = FMath::Lerp(0.6f, 1.f, Duck);
	switch (Weapon)
	{
	case EGunWeapon::Gun25:
		LastShot25 = Time;
		if (!bGun25)
		{
			bGun25 = true;
			FirstShot25 = Time;
			if (IsValid(Gun25Loop))
			{
				Gun25Loop->Play();
			}
			else
			{
				Gun25Loop = GameAudio::Start(this, TEXT("gun25_loop"), SoundDirectorPrivate::Gun25Volume, 1.f, true);
			}
		}
		break;
	case EGunWeapon::Gun40:
		if (Time - LastShot40 > 0.08)
		{
			LastShot40 = Time;
			GameAudio::Start(this, TEXT("gun40"), 0.75f * Quieter, FMath::FRandRange(0.95f, 1.05f));
			DropCasing(FMath::RandBool() ? TEXT("case_40_1") : TEXT("case_40_2"), FMath::FRandRange(0.4, 0.55), 0.16f, FMath::FRandRange(0.9f, 1.06f));
		}
		break;
	case EGunWeapon::Gun105:
		GameAudio::Start(this, TEXT("gun105"), 1.f, FMath::FRandRange(0.97f, 1.03f));
		// Case out, a new shell in, breech shut: ends just before the gun is ready
		DropCasing(FMath::RandBool() ? TEXT("case_105_1") : TEXT("case_105_2"), 1.7, 0.3f, FMath::FRandRange(0.94f, 1.04f));
		ReloadSoundAt = Time + 4.5;
		SayOwn(TEXT("reload_105"), 25.0);
		break;
	default:
		break;
	}
}

void ASoundDirector::StopGun25(bool bTail)
{
	if (bGun25)
	{
		bGun25 = false;
		if (IsValid(Gun25Loop))
		{
			Gun25Loop->FadeOut(0.04f, 0.f);
		}
		if (bTail)
		{
			GameAudio::Start(this, TEXT("gun25_tail"), 0.6f, FMath::FRandRange(0.97f, 1.03f));
			// A few rounds leave nothing worth hearing
			if (LastShot25 - FirstShot25 > 0.35)
			{
				DropCasing(TEXT("case_25"), 0.2, 0.14f, FMath::FRandRange(0.94f, 1.06f));
			}
		}
	}
}

void ASoundDirector::DropCasing(FName Sound, double Delay, float Volume, float Pitch)
{
	// The guns are up there, a player on foot cannot hear their floor
	if (!UGunshipHub::IsOnFoot(this) && Casings.Num() < 8)
	{
		Casings.Add({Now() + Delay, Sound, Volume, Pitch});
	}
}

void ASoundDirector::SayOwn(FName Line, double Pause)
{
	UGunshipHub* Hub = UGunshipHub::Get(this);
	const double* Last = OwnSaid.Find(Line);
	if (!Hub || !UGunshipHub::IsGuest(this) || Hub->Phase != EMissionPhase::Playing || (Last && Now() - *Last < Pause))
	{
		return;
	}
	OwnSaid.Add(Line, Now());
	Hub->Radio(Line);
}

void ASoundDirector::HandleVision(EVision Vision)
{
	const auto IsHot = [](EVision What) { return What == EVision::WhiteHot || What == EVision::BlackHot; };
	if (Vision == EVision::Night && OwnVision != EVision::Night)
	{
		SayOwn(TEXT("vision_night"), 6.0);
	}
	else if (IsHot(Vision) && !IsHot(OwnVision))
	{
		SayOwn(TEXT("vision_thermal"), 6.0);
	}
	OwnVision = Vision;
}

void ASoundDirector::HandleUnitKilled(AUnitBase* Unit, const FBlast& Cause)
{
	if (const UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		EnemyVoices.HearDeath(*this, *Hub, Unit, Now());
	}
}

void ASoundDirector::WatchPlane()
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const APlaneBase* Plane = Hub ? Hub->Plane.Get() : nullptr;
	if (!IsValid(Plane) || Hub->Phase == EMissionPhase::Menu)
	{
		SetWarning(false);
		return;
	}
	const FSensorView View = Plane->GetView();
	if (View.Weapon != OwnGun)
	{
		OwnGun = View.Weapon;
		SayOwn(OwnGun == EGunWeapon::Gun25 ? TEXT("gun_25") : OwnGun == EGunWeapon::Gun40 ? TEXT("gun_40") : TEXT("gun_105"), 25.0);
	}
	if (bOwnMissile && !View.bMissileComing && View.Hull > LastHull - 0.01f && Plane->AreFlaresOut())
	{
		SayOwn(TEXT("missile_defeated"), 3.0);
	}
	bOwnMissile = View.bMissileComing;
	if (View.Hull < LastHull - 0.01f)
	{
		SayOwn(TEXT("plane_hit"), 3.0);
		GameAudio::Start(this, TEXT("plane_hit"), 1.f);
		SetWarning(false);
	}
	LastHull = View.Hull;

	// A fresh belt or clip goes in. The 105 has its own, longer sound.
	for (int32 Gun = 0; Gun < 2; ++Gun)
	{
		if (LastReady[Gun] < 1.f && View.Ready[Gun] >= 1.f)
		{
			GameAudio::Start(this, TEXT("clip_40"), Gun ? 0.5f : 0.35f, Gun ? 1.f : 1.2f);
		}
		LastReady[Gun] = View.Ready[Gun];
	}

	if (bWarning)
	{
		// The plane may learn of the missile a moment later than we do
		bMissileSeen |= View.bMissileComing;
		if (Now() > WarningEnds || (bMissileSeen && !View.bMissileComing))
		{
			SetWarning(false);
		}
	}
}

void ASoundDirector::SetWarning(bool bOn)
{
	if (bOn == bWarning)
	{
		return;
	}
	bWarning = bOn;
	if (!bOn)
	{
		StopLoop(WarningLoop, 0.05f);
	}
	else if (IsValid(WarningLoop))
	{
		WarningLoop->Play();
	}
	else
	{
		WarningLoop = GameAudio::Start(this, TEXT("warning_loop"), 0.14f, 1.f, true);
	}
}

void ASoundDirector::HandleMissile(const FVector& From)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	if (!Hub || Hub->IsMissileForMe())
	{
		bMissileSeen = false;
		WarningEnds = Now() + 8.0;
		SetWarning(true);
		SayOwn(TEXT("missile_warning"), 4.0);
	}
	GameAudio::PlayToward(this, TEXT("missile_whoosh"), From, 0.45f, FMath::FRandRange(0.95f, 1.05f));
}

void ASoundDirector::HandleFlares()
{
	SetWarning(false);
	GameAudio::Start(this, TEXT("flares"), 0.7f, FMath::FRandRange(0.97f, 1.03f));
}

void ASoundDirector::StopLoop(TObjectPtr<UAudioComponent>& Loop, float Seconds)
{
	if (IsValid(Loop))
	{
		Loop->FadeOut(Seconds, 0.f);
	}
}

void ASoundDirector::UpdateLevels(float DeltaSeconds)
{
	Duck = FMath::FInterpTo(Duck, RadioState == ERadioState::Talking ? 0.5f : 1.f, DeltaSeconds, 7.f);
	// From the ground it is a hum far up
	const UGunshipHub* Mine = UGunshipHub::Get(this);
	const float Outside = Duck * (bInMenu ? 0.4f : 1.f) * (UGunshipHub::IsOnFoot(this) || (Mine && Mine->Plane && Mine->Plane->ActorHasTag(TEXT("InVan"))) ? 0.1f : 1.f);
	if (IsValid(PlaneLoop))
	{
		PlaneLoop->SetVolumeMultiplier(SoundDirectorPrivate::PlaneVolume * Outside);
	}
	if (IsValid(WindLoop))
	{
		WindLoop->SetVolumeMultiplier(SoundDirectorPrivate::WindVolume * Outside);
	}
	if (IsValid(Gun25Loop))
	{
		Gun25Loop->SetVolumeMultiplier(SoundDirectorPrivate::Gun25Volume * FMath::Lerp(0.6f, 1.f, Duck));
	}
}

// ---------------------------------------------------------------- the ground

void ASoundDirector::PlayFromGround(FName Sound, const FVector& Where, float Volume, float Pitch, float Floor)
{
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const APlaneBase* Plane = Hub ? Hub->Plane.Get() : nullptr;
	FLateSound Late;
	Late.Time = Now();
	Late.Sound = Sound;
	Late.Where = Where;
	Late.Volume = Volume;
	Late.Pitch = Pitch;
	if (IsValid(Plane))
	{
		const FSensorView View = Plane->GetView();
		const APlayerController* Player = GetWorld()->GetFirstPlayerController();
		const FVector Ear = UGunshipHub::IsOnFoot(this) && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation() : Plane->GetActorLocation();
		// 120 m from the aim it is half as loud. A tight picture brings it a little closer.
		const float Off = static_cast<float>(FVector::Dist2D(Where, View.Aim)) / 12000.f;
		Late.Volume *= FMath::Max(Floor, 1.f / (1.f + Off * Off)) * FMath::Lerp(0.85f, 1.15f, FMath::Clamp(View.Zoom, 0.f, 1.f));
		Late.Time += FMath::Min(FVector::Dist(Where, Ear) / SoundDirectorPrivate::SoundSpeed * SoundDirectorPrivate::TravelPart, SoundDirectorPrivate::TravelMost);
	}
	if (Late.Volume > 0.01f && LateSounds.Num() < 48)
	{
		LateSounds.Add(Late);
	}
}

void ASoundDirector::PlayLateSounds()
{
	const double Time = Now();
	for (int32 Index = 0; Index < LateSounds.Num();)
	{
		if (LateSounds[Index].Time <= Time)
		{
			const FLateSound Late = LateSounds[Index];
			LateSounds.RemoveAt(Index);
			GameAudio::PlayToward(this, Late.Sound, Late.Where, Late.Volume, Late.Pitch);
		}
		else
		{
			++Index;
		}
	}
}

void ASoundDirector::HandleBlast(const FBlast& Blast)
{
	const double Time = Now();
	if (const UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		EnemyVoices.HearBlast(*this, *Hub, Blast, Time);
	}
	switch (Blast.Weapon)
	{
	case EGunWeapon::Gun25:
		if (Time - LastBlast25 > 0.085)
		{
			LastBlast25 = Time;
			PlayFromGround(TEXT("blast_25"), Blast.Location, 0.32f, FMath::FRandRange(0.88f, 1.12f), 0.1f);
		}
		break;
	case EGunWeapon::Gun105:
		PlayFromGround(TEXT("blast_105"), Blast.Location, 1.f, FMath::FRandRange(0.94f, 1.06f), 0.5f);
		break;
	default:
		if (Time - LastBlast40 > 0.06)
		{
			LastBlast40 = Time;
			const bool bGround = Blast.Weapon == EGunWeapon::Ground;
			PlayFromGround(TEXT("blast_40"), Blast.Location, bGround ? 0.4f : 0.62f, FMath::FRandRange(0.92f, 1.08f) * (bGround ? 1.1f : 1.f), 0.2f);
		}
		break;
	}
}

void ASoundDirector::HandleGroundShot(const FVector& From, const FVector& To, ETeam Team)
{
	const double Time = Now();
	if (const UGunshipHub* Hub = Team == ETeam::Hostile ? UGunshipHub::Get(this) : nullptr)
	{
		EnemyVoices.HearShot(*this, *Hub, From, Time);
	}
	if (Time - LastCrack > 0.1)
	{
		LastCrack = Time;
		PlayFromGround(TEXT("crack_far"), From, 0.2f, FMath::FRandRange(0.85f, 1.15f), 0.f);
	}
}

void ASoundDirector::HandleCollapse(const FVector& Where)
{
	const double Time = Now();
	if (Time - LastCollapse > 0.3)
	{
		LastCollapse = Time;
		PlayFromGround(TEXT("collapse"), Where, 0.7f, FMath::FRandRange(0.92f, 1.08f), 0.25f);
	}
}

// ---------------------------------------------------------------- menus and phases

void ASoundDirector::HandleUiSound(FName What)
{
	const float Volume = What == FName(TEXT("hover")) ? 0.25f : 0.5f;
	GameAudio::Start(this, FName(*(TEXT("ui_") + What.ToString())), Volume, 1.f, false, true);
}

void ASoundDirector::HandlePhase(EMissionPhase Phase)
{
	bInMenu = Phase == EMissionPhase::Menu;
	if (bInMenu)
	{
		if (!IsValid(Music))
		{
			Music = GameAudio::Start(this, TEXT("music_menu"), 0.6f, 1.f, true, true);
		}
		else if (!Music->IsPlaying())
		{
			Music->Play();
		}
	}
	else
	{
		StopLoop(Music, 2.f);
	}

	if (Phase != EMissionPhase::Playing && Phase != EMissionPhase::Briefing)
	{
		StopGun25(false);
		SetWarning(false);
		ReloadSoundAt = -1.0;
		Casings.Reset();
	}
	if (Phase == EMissionPhase::Menu || Phase == EMissionPhase::Loading)
	{
		Queue.Reset();
		LateSounds.Reset();
		CutRadio();
		LastHull = 1.f;
	}
	else if (Phase == EMissionPhase::Won || Phase == EMissionPhase::Lost)
	{
		// Only what still matters now
		Queue.RemoveAll([](const FRadioCall& Call) { return Call.Priority < 3 || Call.Id == FName(TEXT("missile_warning")); });
		GameAudio::Start(this, Phase == EMissionPhase::Won ? TEXT("sting_win") : TEXT("sting_lost"), 0.55f, 1.f, false, true);
	}
}

// ---------------------------------------------------------------- the radio

void ASoundDirector::HandleRadio(FName Id)
{
	if (Id == TEXT("brief_3"))
	{
		if (UGunshipHub* ModeHub = UGunshipHub::Get(this); ModeHub && ModeHub->bZombies)
		{
			ModeHub->OnCaption.Broadcast(FText::FromString(TEXT("COMMANDER")),
				FText::FromString(TEXT("Infected are closing in. Keep them away from Badger until extraction.")), 5.f);
			return;
		}
	}
	if (!Takes.Contains(Id) || bInMenu)
	{
		return;
	}
	const double Time = Now();
	const FString Text = Id.ToString();
	const int32 Priority = SoundDirectorPrivate::PriorityOf(Text);
	const bool bSwitch = SoundDirectorPrivate::IsSwitchLine(Text);
	if ((RadioState != ERadioState::Silent && OnAir.Id == Id) || Queue.ContainsByPredicate([Id](const FRadioCall& Call) { return Call.Id == Id; }))
	{
		return;
	}
	if (const double* Said = LastSaid.Find(Id); Said && !bSwitch && Time - *Said < (Priority == 0 ? 5.0 : 3.0))
	{
		return;
	}
	if (bSwitch)
	{
		Queue.RemoveAll([](const FRadioCall& Call) { return SoundDirectorPrivate::IsSwitchLine(Call.Id.ToString()); });
	}
	FRadioCall Call;
	Call.Id = Id;
	Call.Priority = Priority;
	Call.Expires = Time + SoundDirectorPrivate::PatienceOf(Text, Priority);
	Queue.Add(Call);
	if (Priority == 3 && RadioState != ERadioState::Silent && OnAir.Priority < 3)
	{
		CutRadio();
	}
}

void ASoundDirector::CutRadio()
{
	if (RadioState != ERadioState::Silent)
	{
		if (IsValid(Voice))
		{
			Voice->FadeOut(0.05f, 0.f);
		}
		Voice = nullptr;
		RadioState = ERadioState::Silent;
		RadioNext = Now() + 0.08;
	}
}

void ASoundDirector::UpdateRadio()
{
	const double Time = Now();
	if (Time < RadioNext)
	{
		return;
	}
	if (RadioState == ERadioState::Opening)
	{
		StartTalking();
		return;
	}
	if (RadioState == ERadioState::Talking)
	{
		GameAudio::Start(this, TEXT("radio_out"), 0.3f);
		Voice = nullptr;
		RadioState = ERadioState::Silent;
		RadioNext = Time + 0.35;
		return;
	}

	Queue.RemoveAll([Time](const FRadioCall& Call) { return Call.Expires < Time; });
	int32 Best = INDEX_NONE;
	for (int32 Index = 0; Index < Queue.Num(); ++Index)
	{
		// Among equals the oldest goes first
		if (Best == INDEX_NONE || Queue[Index].Priority > Queue[Best].Priority)
		{
			Best = Index;
		}
	}
	if (Best != INDEX_NONE)
	{
		OnAir = Queue[Best];
		Queue.RemoveAt(Best);
		RadioState = ERadioState::Opening;
		RadioNext = Time + 0.12;
		GameAudio::Start(this, TEXT("radio_in"), 0.35f);
	}
}

void ASoundDirector::StartTalking()
{
	const TArray<int32>& Choices = Takes.FindChecked(OnAir.Id);
	int32 Pick = FMath::RandRange(0, Choices.Num() - 1);
	const int32* Last = LastTake.Find(OnAir.Id);
	if (Last && *Last == Pick && Choices.Num() > 1)
	{
		Pick = (Pick + 1) % Choices.Num();
	}
	LastTake.Add(OnAir.Id, Pick);
	LastSaid.Add(OnAir.Id, Now());

	const SoundDirectorPrivate::FTake& Take = SoundDirectorPrivate::AllTakes[Choices[Pick]];
	const FName Name = SoundDirectorPrivate::VoiceName(Take);
	const USoundWave* Wave = GameAudio::Find(Name);
	// Without a recording: about as long as it takes to say or read it
	const float Seconds = Wave ? Wave->GetDuration() : 0.6f + FCString::Strlen(Take.Words) * 0.06f;
	Voice = GameAudio::Start(this, Name, 0.9f);
	RadioState = ERadioState::Talking;
	RadioNext = Now() + Seconds;
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnCaption.Broadcast(FText::FromString(Take.Speaker), FText::FromString(Take.Words), Seconds + 0.6f);
	}
}
