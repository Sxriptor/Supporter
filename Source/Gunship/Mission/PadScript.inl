#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "UnrealClient.h"

/**
 * For tests without a controller in the hand: -PadScript="3:A=1,3.1:A=0,20:RX=0.5,22:RX=0". Seconds since the game started, the button
 * or stick, how far. SHOT=1 takes a picture into Saved/Tour, QUIT=1 ends the game. Goes in where Windows would put it, so the menu gets it too.
 */
namespace PadScript
{
	struct FMove { double At; FString Name; float Value; };

	static void Step(const APlayerController& Player)
	{
		const bool bMenu = Player.ShouldShowMouseCursor();
		static TArray<FMove> Moves;
		static TMap<FString, float> Sticks;
		static double Start = -1.0, LogAt = 0.0;
		if (Start < 0.0)
		{
			Start = FPlatformTime::Seconds();
			FString Line;
			TArray<FString> Parts;
			FParse::Value(FCommandLine::Get(), TEXT("PadScript="), Line, false);
			Line.TrimQuotes().ParseIntoArray(Parts, TEXT(","));
			for (const FString& Part : Parts)
			{
				FString At, Rest, Name, Value;
				if (Part.Split(TEXT(":"), &At, &Rest) && Rest.Split(TEXT("="), &Name, &Value))
				{
					Moves.Add({FCString::Atod(*At), Name, FCString::Atof(*Value)});
				}
			}
		}
		if (Moves.IsEmpty() && Sticks.IsEmpty())
		{
			return;
		}
		static const TMap<FString, FKey> Names = {
			{TEXT("A"), EKeys::Gamepad_FaceButton_Bottom}, {TEXT("B"), EKeys::Gamepad_FaceButton_Right}, {TEXT("X"), EKeys::Gamepad_FaceButton_Left}, {TEXT("Y"), EKeys::Gamepad_FaceButton_Top},
			{TEXT("LB"), EKeys::Gamepad_LeftShoulder}, {TEXT("RB"), EKeys::Gamepad_RightShoulder}, {TEXT("LT"), EKeys::Gamepad_LeftTrigger}, {TEXT("RT"), EKeys::Gamepad_RightTrigger},
			{TEXT("LS"), EKeys::Gamepad_LeftThumbstick}, {TEXT("RS"), EKeys::Gamepad_RightThumbstick}, {TEXT("MENU"), EKeys::Gamepad_Special_Right}, {TEXT("VIEW"), EKeys::Gamepad_Special_Left},
			{TEXT("UP"), EKeys::Gamepad_DPad_Up}, {TEXT("DOWN"), EKeys::Gamepad_DPad_Down}, {TEXT("LEFT"), EKeys::Gamepad_DPad_Left}, {TEXT("RIGHT"), EKeys::Gamepad_DPad_Right},
			{TEXT("LX"), EKeys::Gamepad_LeftX}, {TEXT("LY"), EKeys::Gamepad_LeftY}, {TEXT("RX"), EKeys::Gamepad_RightX}, {TEXT("RY"), EKeys::Gamepad_RightY},
			{TEXT("LTA"), EKeys::Gamepad_LeftTriggerAxis}, {TEXT("RTA"), EKeys::Gamepad_RightTriggerAxis}};
		FSlateApplication& Slate = FSlateApplication::Get();
		const FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
		const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
		const double Now = FPlatformTime::Seconds() - Start;
		while (!Moves.IsEmpty() && Moves[0].At <= Now)
		{
			const FMove Move = Moves[0];
			Moves.RemoveAt(0);
			if (Move.Name == TEXT("SHOT"))
			{
				FString Tag = TEXT("pad");
				FParse::Value(FCommandLine::Get(), TEXT("PadName="), Tag);
				FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tour") / FString::Printf(TEXT("%s_%02.0f.png"), *Tag, Move.Value)), true, false);
				continue;
			}
			if (Move.Name.StartsWith(TEXT("TYPE_")))
			{
				// TYPE_Main_Street;_Town=1
				for (const TCHAR Letter : Move.Name.RightChop(5).Replace(TEXT("_"), TEXT(" ")).Replace(TEXT(";"), TEXT(",")))
				{
					Slate.ProcessKeyCharEvent(FCharacterEvent(Letter, FModifierKeysState(), 0, false));
				}
				continue;
			}
			if (Move.Name == TEXT("QUIT"))
			{
				FPlatformMisc::RequestExit(false);
				return;
			}
			const FKey* Key = Names.Find(Move.Name);
			UE_LOG(LogGunship, Log, TEXT("Pad %.1f s: %s %.2f%s"), Now, *Move.Name, Move.Value, Key ? TEXT("") : TEXT(" UNKNOWN"));
			if (Key && Key->IsAnalog())
			{
				Sticks.Add(Move.Name, Move.Value);
			}
			else if (Key && Move.Value > 0.f)
			{
				Slate.OnControllerButtonPressed(Key->GetFName(), User, Device, false);
			}
			else if (Key)
			{
				Slate.OnControllerButtonReleased(Key->GetFName(), User, Device, false);
			}
		}
		// A stick that is held reports every frame
		for (const TPair<FString, float>& Stick : Sticks)
		{
			Slate.OnControllerAnalog(Names[Stick.Key].GetFName(), User, Device, Stick.Value);
		}
		if (Now >= LogAt)
		{
			LogAt = Now + 1.0;
			const APawn* Pawn = Player.GetPawn();
			const FRotator Look = Player.PlayerCameraManager ? Player.PlayerCameraManager->GetCameraRotation() : FRotator::ZeroRotator;
			UE_LOG(LogGunship, Log, TEXT("Pad %.1f s: %s, menu %d, paused %d, hints %d, look %.1f %.1f %.1f, fov %.0f, at %s, speed %.0f"), Now, *GetNameSafe(Pawn), bMenu, Player.IsPaused(), PadInput::bInUse,
				Look.Pitch, Look.Yaw, Look.Roll, Player.PlayerCameraManager ? Player.PlayerCameraManager->GetFOVAngle() : 0.f, Pawn ? *Pawn->GetActorLocation().ToCompactString() : TEXT("-"), Pawn ? Pawn->GetVelocity().Size() : 0.0);
		}
	}

	/** A ticker, because a controller sleeps while the game is paused. */
	static void Begin(APlayerController& Player)
	{
		static TWeakObjectPtr<APlayerController> Now;
		static bool bRuns = false;
		Now = &Player;
		if (!bRuns && FCString::Stristr(FCommandLine::Get(), TEXT("-PadScript=")))
		{
			bRuns = true;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
			{
				if (Now.IsValid())
				{
					Step(*Now);
				}
				return true;
			}));
		}
	}
}
#endif
