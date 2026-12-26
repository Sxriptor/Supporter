#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "Ground/GroundPawn.h"
#include "Units/SoldierUnit.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

// Owned only by the viewing controller. No camera possession or streamed pixels.
class FSquadHelmet
{
public:
	FSquadHelmet(APlayerController& PC, UGameViewportClient& View, bool bLeft)
		: Viewport(&View), Texture(NewObject<UTextureRenderTarget2D>())
	{
		Texture->RenderTargetFormat = RTF_RGBA8_SRGB;
		Texture->ClearColor = FLinearColor::Black;
		Texture->InitAutoFormat(512, 288);
		Brush.SetResourceObject(Texture.Get());
		Brush.ImageSize = FVector2D(512, 288);
		Brush.DrawAs = ESlateBrushDrawType::Image;

		USceneCaptureComponent2D* C = NewObject<USceneCaptureComponent2D>(&PC);
		Capture = C;
		C->bCaptureEveryFrame = false;
		C->bCaptureOnMovement = false;
		C->bAlwaysPersistRenderingState = true;
		C->CaptureSource = SCS_FinalColorLDR;
		C->TextureTarget = Texture.Get();
		C->FOVAngle = 99.f;
		C->ShowFlags.SetMotionBlur(false);
		// A small picture does not need what makes the big one slow
		C->ShowFlags.SetLumenGlobalIllumination(false);
		C->ShowFlags.SetLumenReflections(false);
		C->ShowFlags.SetScreenSpaceReflections(false);
		C->ShowFlags.SetVolumetricFog(false);
		C->MaxViewDistanceOverride = 60000.f;
		C->ShowFlags.SetPostProcessMaterial(false);
		C->PostProcessSettings.bOverride_VignetteIntensity = true;
		C->PostProcessSettings.VignetteIntensity = .36f;
		C->RegisterComponent();

		const auto* White = FCoreStyle::Get().GetBrush("WhiteBrush");
		SAssignNew(Root, SBox).Visibility(EVisibility::HitTestInvisible)
			.VAlign(VAlign_Center).Padding(18)
		[
			SAssignNew(Frame, SBox)
			[
				SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(.11f,.14f,.13f,.95f)).Padding(2)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[ SAssignNew(Picture, SImage).Image(&Brush) ]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(6)
					[
						SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0,0,0,.72f)).Padding(FMargin(6,3))
						[
							SAssignNew(Label, STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
							.ColorAndOpacity(FLinearColor(.72f,.93f,.78f)).Text(FText::FromString(TEXT("HELM  /  SEARCHING")))
						]
					]
				]
			]
		];
		Move(bLeft);
		Resize(View);
		View.AddViewportWidgetContent(Root.ToSharedRef(), 15);
	}

	~FSquadHelmet()
	{
		if (Viewport.IsValid()) Viewport->RemoveViewportWidgetContent(Root.ToSharedRef());
		Picture->SetImage(nullptr);
		if (Capture.IsValid()) Capture->DestroyComponent();
	}

	bool IsLeft() const { return bOnLeft; }
	void Move(bool bLeft)
	{
		bOnLeft = bLeft;
		Root->SetHAlign(bLeft ? HAlign_Left : HAlign_Right);
	}

	void Tick(APlayerController& PC, float Dt, bool bMenu)
	{
		const UGunshipHub* Hub = UGunshipHub::Get(&PC);
		auto* C = Capture.Get();
		const bool bShow = C && Viewport.IsValid() && !bMenu && Hub && Hub->Phase == EMissionPhase::Playing;
		Root->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		if (!bShow) return;
		TimeLeft -= Dt;
		if (TimeLeft > 0.f) return;
		TimeLeft = FMath::Max(0.f, TimeLeft + 1.f / 15.f);
		Resize(*Viewport.Get());

		const auto* Local = Cast<AGroundPawn>(PC.GetPawn());
		const auto* Self = Local ? Local->HelmetUnit() : nullptr;
		TArray<AUnitBase*> Squad;
		if (IsValid(Hub->Force.Get())) Hub->Force->GetUnits(ETeam::Friendly, Squad);
		TMap<const AUnitBase*, AGroundPawn*> Players;
		for (TActorIterator<AGroundPawn> It(PC.GetWorld()); It; ++It)
			if (*It != Local && It->GetPlayerState() && It->HelmetUnit())
				Players.Add(It->HelmetUnit(), *It);

		ASoldierUnit* Pick = nullptr;
		int32 Best = -1, Ties = 0;
		for (auto* Unit : Squad)
		{
			auto* S = Cast<ASoldierUnit>(Unit);
			if (!IsValid(S) || S == Self || !S->IsAlive() || S->IsGone() || S->IsHidden() || !S->IsTarget()) continue;
			// A human beats any AI. Stick to the current helmet within its tier.
			const int32 Rank = (Players.Contains(S) ? 2 : 0) + (Current.Get() == S ? 1 : 0);
			if (Rank > Best) { Best = Rank; Ties = 1; Pick = S; }
			else if (Rank == Best && Random.RandRange(1, ++Ties) == 1) Pick = S;
		}
		if (!Pick)
		{
			Current.Reset();
			Picture->SetVisibility(EVisibility::Hidden);
			Label->SetText(FText::FromString(TEXT("HELM  /  NO SIGNAL")));
			TimeLeft = .25f;
			return;
		}
		AGroundPawn* Friend = Players.FindRef(Pick);
		const bool bCut = Current.Get() != Pick || Wearer.Get() != Friend || Picture->GetVisibility() == EVisibility::Hidden;
		if (bCut)
		{
			Current = Pick;
			Wearer = Friend;
			C->bCameraCutThisFrame = true;
			C->HiddenActors.Reset();
			C->HiddenActors.Add(Pick);
			if (Friend) C->HiddenActors.Add(Friend);
			if (PC.GetPawn()) C->HiddenActors.Add(PC.GetPawn());
			Label->SetText(FText::FromString(FString::Printf(TEXT("HELM  /  %s %02d"),
				Friend ? TEXT("PLAYER") : TEXT("SQD"), Pick->GetNumber())));
		}
		FTransform Pose = Pick->HelmetPose();
		if (Friend)
		{
			Pose.SetLocation(Friend->GetFeet() + FVector(0,0, Friend->bIsCrouched ? 108 : 186));
			Pose.SetRotation(Friend->GetBaseAimRotation().Quaternion());
		}
		C->SetWorldTransform(Pose);
		C->CaptureScene();
		Picture->SetVisibility(EVisibility::HitTestInvisible);
	}

private:
	void Resize(UGameViewportClient& View)
	{
		FVector2D Size(0,0);
		View.GetViewportSize(Size);
		const float W = FMath::Clamp(float(FMath::Min(Size.X * .25, Size.Y * .50)), 160.f, 480.f);
		if (W == Width) return;
		Width = W;
		Frame->SetWidthOverride(W + 4);
		Frame->SetHeightOverride(W * 9.f / 16.f + 4);
	}

	float Width = 0, TimeLeft = 0;
	bool bOnLeft = false;
	FRandomStream Random{int32(FPlatformTime::Cycles())};
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TStrongObjectPtr<UTextureRenderTarget2D> Texture;
	TWeakObjectPtr<USceneCaptureComponent2D> Capture;
	TWeakObjectPtr<ASoldierUnit> Current;
	TWeakObjectPtr<AGroundPawn> Wearer;
	FSlateBrush Brush;
	TSharedPtr<SBox> Root, Frame;
	TSharedPtr<SImage> Picture;
	TSharedPtr<STextBlock> Label;
};
