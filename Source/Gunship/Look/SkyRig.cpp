#include "Look/SkyRig.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gunship.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Shared/GunshipHub.h"
#include "Shared/GunshipSettings.h"
#include "Shared/LowPoly.h"

namespace SkyRigLocal
{
	/** Colour of the haze and of the light that comes back from the ground. */
	struct FBiome
	{
		FLinearColor Haze = FLinearColor(0.16f, 0.22f, 0.30f);
		FLinearColor Ground = FLinearColor(0.17f, 0.18f, 0.13f);
		FLinearColor Sun = FLinearColor(1.f, 0.94f, 0.83f);
	};

	static FBiome FindBiome(FName PlaceId)
	{
		const FString Id = PlaceId.ToString().ToLower();
		const auto HasAny = [&Id](std::initializer_list<const TCHAR*> Words)
		{
			for (const TCHAR* Word : Words)
			{
				if (Id.Contains(Word))
				{
					return true;
				}
			}
			return false;
		};
		FBiome Biome;
		if (HasAny({TEXT("ouarzazate"), TEXT("desert"), TEXT("sand"), TEXT("morocco"), TEXT("dune")}))
		{
			Biome.Haze = FLinearColor(0.30f, 0.25f, 0.18f);
			Biome.Ground = FLinearColor(0.28f, 0.21f, 0.14f);
			Biome.Sun = FLinearColor(1.f, 0.91f, 0.76f);
		}
		else if (HasAny({TEXT("longyearbyen"), TEXT("snow"), TEXT("arctic"), TEXT("winter"), TEXT("glacier")}))
		{
			Biome.Haze = FLinearColor(0.24f, 0.28f, 0.34f);
			Biome.Ground = FLinearColor(0.30f, 0.33f, 0.38f);
			Biome.Sun = FLinearColor(1.f, 0.96f, 0.90f);
		}
		return Biome;
	}
}

ASkyRig::ASkyRig()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the camera has moved
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->bAtmosphereSunLight = true;
	Sun->DynamicShadowDistanceMovableLight = 260000.f;
	// One for the air in front of the ground, one for what is seen. See FitShadows
	Sun->DynamicShadowCascades = 2;
	Sun->CascadeDistributionExponent = 1.f;
	Sun->CascadeTransitionFraction = 0.05f;
	Sun->ShadowDistanceFadeoutFraction = 0.02f;

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->bLowerHemisphereIsBlack = true;

	Air = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Air"));
	Air->SetupAttachment(Root);
	// Less haze than the real thing: everything here is 1.5 km away and has to stay crisp
	Air->AerialPespectiveViewDistanceScale = 0.5f;

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(Root);
	Fog->SetMobility(EComponentMobility::Movable);
	Fog->FogDensity = 0.003f;
	Fog->FogHeightFalloff = 0.12f;
	Fog->FogMaxOpacity = 0.85f;

	Lens = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Lens"));
	Lens->SetupAttachment(Root);
	Lens->bUnbound = true;
	Lens->Priority = 10.f;
	FPostProcessSettings& S = Lens->Settings;
	S.bOverride_AutoExposureMethod = true;
	S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = 0.f;
	S.bOverride_BloomIntensity = true;
	S.BloomIntensity = 0.4f;
	S.bOverride_BloomThreshold = true;
	S.BloomThreshold = 1.f;
	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = 0.f;
	S.bOverride_LensFlareIntensity = true;
	S.LensFlareIntensity = 0.f;
	S.bOverride_MotionBlurAmount = true;
	S.MotionBlurAmount = 0.f;
	// Cannot be seen from here
	S.bOverride_AmbientOcclusionIntensity = true;
	S.AmbientOcclusionIntensity = 0.f;
	S.bOverride_ColorSaturation = true;
	S.bOverride_ColorContrast = true;
}

void ASkyRig::BeginPlay()
{
	Super::BeginPlay();

	// By default things below 1 % of the screen cast no shadow. From here that is every person and most houses
	if (IConsoleVariable* Smallest = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.RadiusThreshold")))
	{
		Smallest->Set(0.0006f, ECVF_SetByCode);
	}

	Thermal = MakeScreen(TEXT("M_Thermal"));
	ThermalScreen = MakeScreen(TEXT("M_ThermalScreen"));
	NightVision = MakeScreen(TEXT("M_NightVision"));
	DayCamera = MakeScreen(TEXT("M_DayCamera"));

	bool bNight = true;
	EVision Vision = EVision::Day;
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		bNight = Hub->bNight;
		Hub->OnVision.AddUObject(this, &ASkyRig::ApplyVision);
		if (Hub->Plane)
		{
			Vision = Hub->Plane->GetView().Vision;
		}
	}
	Shown = Vision;
	ApplyTime(bNight);
}

UMaterialInstanceDynamic* ASkyRig::MakeScreen(const TCHAR* Name)
{
	UMaterialInterface* Parent = LowPoly::FindMaterial(FName(Name));
	return Parent ? UMaterialInstanceDynamic::Create(Parent, this) : nullptr;
}

void ASkyRig::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (const UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		if (Hub->bNight != bShownNight)
		{
			ApplyTime(Hub->bNight);
		}
		// The plane is made after the sky and may have picked its first mode without telling
		if (Hub->Plane)
		{
			const EVision Vision = Hub->Plane->GetView().Vision;
			if (Vision != Shown)
			{
				ApplyVision(Vision);
			}
		}
	}
	const UGunshipHub* AirHub = UGunshipHub::Get(this);
	const bool bOnFoot = UGunshipHub::IsOnFoot(this)
		|| (AirHub && AirHub->Plane && AirHub->Plane->ActorHasTag(TEXT("AirPilot")));
	if (bOnFoot != bShownOnFoot)
	{
		bShownOnFoot = bOnFoot;
		// Somebody else set the shadows meanwhile: start over
		FitNear = FitFar = 0.f;
		ApplyVision(Shown);
	}
	// Down there Ground/ sets them, for things that are near
	if (!UGunshipHub::IsOnFoot(this))
	{
		FitShadows();
	}
}

void ASkyRig::ApplyTime(bool bNight)
{
	bShownNight = bNight;
	const UGunshipSettings* Settings = UGunshipSettings::Get(this);
	const SkyRigLocal::FBiome Biome = SkyRigLocal::FindBiome(Settings ? Settings->PlaceId : NAME_None);

	if (bNight)
	{
		Sun->SetWorldRotation(FRotator(-48.f, 215.f, 0.f));
		Sun->SetIntensity(1.0f);
		Sun->SetLightColor(FLinearColor(0.55f, 0.70f, 1.f));
		SkyLight->SetIntensity(4.5f);
		SkyLight->SetLowerHemisphereColor(FLinearColor(0.006f, 0.008f, 0.013f));
		Fog->SetFogInscatteringColor(FLinearColor(0.004f, 0.006f, 0.011f));
	}
	else
	{
		Sun->SetWorldRotation(FRotator(-40.f, 130.f, 0.f));
		Sun->SetIntensity(4.6f);
		Sun->SetLightColor(Biome.Sun);
		SkyLight->SetIntensity(1.7f);
		SkyLight->SetLowerHemisphereColor(Biome.Ground);
		Fog->SetFogInscatteringColor(Biome.Haze);
	}
	if (NightVision)
	{
		// Too much light by day, but not a white screen
		NightVision->SetScalarParameterValue(TEXT("Gain"), bNight ? 4.5f : 0.8f);
	}
	ApplyVision(Shown);
}

void ASkyRig::SetDusk(float Part)
{
	if (bShownNight)
	{
		return;
	}
	const UGunshipSettings* Settings = UGunshipSettings::Get(this);
	const SkyRigLocal::FBiome Biome = SkyRigLocal::FindBiome(Settings ? Settings->PlaceId : NAME_None);
	Sun->SetWorldRotation(FRotator(FMath::Lerp(-32.f, -3.f, Part), 130.f, 0.f));
	Sun->SetIntensity(FMath::Lerp(4.6f, 2.2f, Part));
	Sun->SetLightColor(FMath::Lerp(Biome.Sun, FLinearColor(1.f, 0.42f, 0.16f), Part));
	SkyLight->SetIntensity(FMath::Lerp(1.7f, 0.9f, Part));
	Fog->SetFogInscatteringColor(FMath::Lerp(Biome.Haze, FLinearColor(0.30f, 0.13f, 0.07f), Part * 0.8f));
}

void ASkyRig::ApplyVision(EVision Vision)
{
	Shown = Vision;
	FPostProcessSettings& S = Lens->Settings;
	S.WeightedBlendables.Array.Reset();
	const auto Add = [&S](UMaterialInstanceDynamic* Material)
	{
		if (Material)
		{
			UMaterialInterface* Screen = Material;
			S.AddBlendable(Screen, 1.f);
		}
	};
	const bool bThermal = Vision == EVision::WhiteHot || Vision == EVision::BlackHot;
	// Without the materials it is at least grey
	const float Saturation = bThermal && !Thermal ? 0.f : (Vision == EVision::Day && !bShownNight ? 1.12f : 1.f);
	S.ColorSaturation = FVector4(1.0, 1.0, 1.0, Saturation);
	S.ColorContrast = FVector4(1.0, 1.0, 1.0, Vision == EVision::Day && !bShownNight ? 1.05 : 1.0);
	switch (Vision)
	{
	case EVision::WhiteHot:
	case EVision::BlackHot:
		if (ThermalScreen)
		{
			ThermalScreen->SetScalarParameterValue(TEXT("Polarity"), Vision == EVision::BlackHot ? 1.f : 0.f);
		}
		Add(Thermal);
		Add(ThermalScreen);
		S.BloomIntensity = 0.45f;
		break;
	case EVision::Night:
		Add(NightVision);
		S.BloomIntensity = 0.9f;
		break;
	default:
		if (!bShownOnFoot)
		{
			Add(DayCamera);
		}
		S.BloomIntensity = bShownNight ? 0.6f : 0.35f;
		break;
	}
}

void ASkyRig::FitShadows()
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager.Get() : nullptr;
	if (!Camera)
	{
		return;
	}
	const FVector Eye = Camera->GetCameraLocation();
	const FRotationMatrix Axes(Camera->GetCameraRotation());
	const FVector Ahead = Axes.GetScaledAxis(EAxis::X), Side = Axes.GetScaledAxis(EAxis::Y), Up = Axes.GetScaledAxis(EAxis::Z);
	const double TanX = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Camera->GetFOVAngle(), 1.f, 150.f) * 0.5));
	const double TanY = TanX / 1.6;
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const APlaceBase* Place = Hub ? Hub->Place.Get() : nullptr;

	// Where the corners of the picture meet the ground, as distance along the view
	constexpr double Farthest = 400000.0;
	double Near = Farthest, Far = 0.0;
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		const FVector Ray = Ahead + Side * (Corner & 1 ? TanX : -TanX) + Up * (Corner & 2 ? TanY : -TanY);
		if (Ray.Z > -0.02)
		{
			Far = Farthest;
			continue;
		}
		const FVector Hit = Eye + Ray * FMath::Min(Eye.Z / -Ray.Z, Farthest);
		const double Ground = Place && Place->IsReady() ? Place->GroundZ(Hit.X, Hit.Y) : 0.0;
		// Room for houses, trees and slopes
		Near = FMath::Min(Near, (Eye.Z - Ground - 3500.0) / -Ray.Z);
		Far = FMath::Max(Far, (Eye.Z - Ground + 1500.0) / -Ray.Z);
	}
	Far = FMath::Clamp(Far, 2000.0, Farthest);
	Near = FMath::Clamp(Near, 200.0, Far * 0.97);

	// A change makes the light anew, so only when it no longer fits
	const double Range = Far - Near;
	if (FitNear <= Near && FitFar >= Far && Range > 0.42 * (FitFar - FitNear))
	{
		return;
	}
	FitNear = static_cast<float>(FMath::Max(Near - Range * 0.3, 100.0));
	FitFar = static_cast<float>(Far + Range * 0.3);
	Sun->DynamicShadowDistanceMovableLight = FitFar;
	Sun->CascadeDistributionExponent = (FitFar - FitNear) / FitNear;
	Sun->MarkRenderStateDirty();
}
