#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

class APlayerController;
class FSensorPaint;

enum class EMenuPage : uint8
{
	Main,
	Settings,
	Controls,
	Pause,
	End,
	/** Host or join. */
	Online,
	/** A town of the player's own address. */
	Address,
	/** Waits for an answer. */
	Joining
};

enum class EMenuChoice : uint8
{
	/** Start with what is picked, also for "again". */
	Play,
	Resume,
	/** Also with guests: they come along. */
	MainMenu,
	Quit,
	/** Lets others in. */
	Host,
	/** Alone again. */
	Leave
};

DECLARE_DELEGATE_OneParam(FOnMenuChoice, EMenuChoice);

/** Main menu, pause menu and end screen. Drawn by hand in the style of the gun camera; mouse, keyboard and controller. */
class SGunshipMenu : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGunshipMenu) : _Page(EMenuPage::Main) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Player)
		SLATE_ARGUMENT(EMenuPage, Page)
		SLATE_EVENT(FOnMenuChoice, OnChoice)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual FReply OnKeyChar(const FGeometry& MyGeometry, const FCharacterEvent& InCharacterEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	struct FPlace
	{
		FName Id;
		FString Name;
		FString Biome;
		bool bReal = false;
	};

	/** One row. Which functions it has says what it is: a button, a choice or a slider. */
	struct FRow
	{
		FString Label;
		TFunction<void()> Press;
		/** Choice: -1 or 1. */
		TFunction<void(int32)> Step;
		TFunction<FString()> Value;
		/** Slider: 0 to 1. */
		TFunction<float()> Part;
		TFunction<void(float)> SetPart;
		/** Text to type in: a letter, or 8 for backspace. */
		TFunction<void(TCHAR)> Type;
		bool bBig = false;
	};

	void FindPlaces();
	void OpenPage(EMenuPage New);
	void GoBack();
	void Choose(EMenuChoice What);
	void Pick(int32 Row, bool bSound = true);
	void PressRow(int32 Row);
	void StepRow(int32 Row, int32 Way);
	void Sound(const TCHAR* Name) const;
	void Save() const;
	const FPlace* CurrentPlace() const;

	float RowTop(int32 Row) const;
	float RowHeight(int32 Row) const;
	int32 RowAt(const FVector2f& Point) const;
	void Drag(const FVector2f& Point);

	void DrawRows(FSensorPaint& Pen) const;
	void DrawControls(FSensorPaint& Pen) const;
	void DrawPlaceCard(FSensorPaint& Pen) const;
	void DrawResult(FSensorPaint& Pen) const;
	void DrawOnline(FSensorPaint& Pen) const;
	void DrawAddress(FSensorPaint& Pen) const;
	void FindAddress();
	void HandleFound(FName Id);
	void Join();

	TWeakObjectPtr<APlayerController> Player;
	FOnMenuChoice OnChoice;
	EMenuPage Page = EMenuPage::Main;
	/** Where "back" goes. */
	EMenuPage Root = EMenuPage::Main;
	TStrongObjectPtr<class UTexture2D> FlightLine;
	FSlateBrush BaseBrush;
	int32 NextPlace = INDEX_NONE;
	TArray<FRow> Rows;
	TArray<FPlace> Places;
	int32 Picked = 0;
	/** Slider that the mouse holds, or -1. */
	int32 Dragged = INDEX_NONE;
	double Opened = 0.0;
	/** A level is being opened: no second press. */
	bool bChosen = false;
	/** In somebody else's game, or others may come into ours. */
	bool bGuest = false;
	bool bHosting = false;
};
