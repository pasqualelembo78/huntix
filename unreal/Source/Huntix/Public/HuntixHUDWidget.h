#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "HuntixHUDWidget.generated.h"

class UButton;
class UCanvasPanel;
class UCanvasPanelSlot;
class UImage;
class UOverlay;
class UTextBlock;
class UVerticalBox;
class UWidget;
class UScrollBox;
class AHuntixCharacter;

UCLASS()
class HUNTIX_API UHuntixMenuActionProxy : public UObject
{
	GENERATED_BODY()
public:
	TFunction<void()> Action;
	UFUNCTION() void HandleClick() { if (Action) Action(); }
};

UCLASS()
class HUNTIX_API UHuntixHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	void ShowToast(const FString& Message);

protected:
	UFUNCTION() void OnCameraToggleClicked();
	UFUNCTION() void OnHamburgerClicked();
	UFUNCTION() void OnActionClicked();
	UFUNCTION() void OnExitClicked();
	UFUNCTION() void OnExitConfirm();
	UFUNCTION() void OnExitCancel();
	UFUNCTION() void OnLegalClicked();
	UFUNCTION() void OnLegalClose();
	UFUNCTION() void OnActionMenuClose();
	UFUNCTION() void OnRewardClicked();
	UFUNCTION() void OnBestiaryClicked();
	UFUNCTION() void OnBestiaryClose();
	UFUNCTION() void OnJobsClose();
	UFUNCTION() void OnMapClose();
	UFUNCTION() void OnPanelClose();
	UFUNCTION() void OnWardrobeClose();
	UFUNCTION() void OnWardrobeRotateLeft();
	UFUNCTION() void OnWardrobeRotateRight();
	UFUNCTION() void OnWardrobeSave();
	UFUNCTION() void OnWardrobeBack();
	UFUNCTION() void OnWardrobeSlotClicked();
	UFUNCTION() void OnWardrobeItemClicked();
	UFUNCTION() void OnWardrobeColorClicked();

private:
	struct FMenuEntry
	{
		FString Label;
		TFunction<void()> Action;
	};

	UCanvasPanel* RootCanvas = nullptr;
	UTextBlock* CameraButtonText = nullptr;
	UTextBlock* ActionButtonText = nullptr;
	UTextBlock* ToastText = nullptr;
	UImage* ToastBg = nullptr;
	UTextBlock* InteractPromptText = nullptr;
	UImage* InteractPromptBg = nullptr;

	UCanvasPanel* HamburgerPanel = nullptr;
	UVerticalBox* HamburgerList = nullptr;
	bool bHamburgerOpen = false;

	UCanvasPanel* ActionPanel = nullptr;
	UVerticalBox* ActionList = nullptr;
	bool bActionOpen = false;

	UCanvasPanel* ExitPanel = nullptr;
	UCanvasPanel* LegalPanel = nullptr;
	UScrollBox* LegalScroll = nullptr;

	UCanvasPanel* BestiaryPanel = nullptr;
	UScrollBox* BestiaryList = nullptr;
	UTextBlock* BestiarySummary = nullptr;

	UCanvasPanel* JobsPanel = nullptr;
	UVerticalBox* JobsList = nullptr;

	UCanvasPanel* MapPanel = nullptr;
	UTextBlock* MapBody = nullptr;

	/** Menu contestuale dell'oggetto sotto focus (tap su arredo/porta/...). */
	UCanvasPanel* FocusPanel = nullptr;
	UVerticalBox* FocusList = nullptr;
	UTextBlock* FocusTitleText = nullptr;
	bool bFocusMenuOpen = false;
	int32 LastFocusMenuSerial = 0;

	/** Guardaroba 3D (personalizzazione avatar). */
	UCanvasPanel* WardrobePanel = nullptr;
	UCanvasPanel* WardrobeLeftPanel = nullptr;
	UCanvasPanel* WardrobeRightPanel = nullptr;
	UVerticalBox* WardrobeSlotList = nullptr;
	UVerticalBox* WardrobeItemList = nullptr;
	UTextBlock* WardrobeTitleText = nullptr;
	UTextBlock* WardrobeStatusText = nullptr;
	int32 WardrobeSelectedCategory = 0;
	bool bWardrobeOpen = false;
	FString WardrobeSnapshotJson;
	void BuildWardrobePanel();
	void RefreshWardrobeSlots();
	void RefreshWardrobeItems();
	void OpenWardrobe();
	void CloseWardrobe(bool bSave);

	/** Pannello informativo generico (@panel:) e keypad cassaforte (@keypad:). */
	UCanvasPanel* InfoPanel = nullptr;
	UTextBlock* InfoTitleText = nullptr;
	UTextBlock* InfoBodyText = nullptr;
	UTextBlock* KeypadEntryText = nullptr;
	FString KeypadBuffer;
	bool bKeypadMode = false;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWidget>> KeypadWidgets;

	/** Indicatore bisogni (non invasivo, in alto a sinistra). */
	UTextBlock* NeedsText = nullptr;
	/** Aggiornamento a 1 Hz: formattare testo ogni frame e' spreco su Android. */
	double LastNeedsUpdateTime = 0.0;

	UTextBlock* NavLabel = nullptr;
	bool bHasNavTarget = false;
	double NavLat = 0.0;
	double NavLng = 0.0;
	FString NavName;

	float ToastRemaining = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHuntixMenuActionProxy>> MenuProxies;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UHuntixMenuActionProxy>> ActionProxies;

	AHuntixCharacter* GetHuntixCharacter() const;
	void SetHamburgerOpen(bool bOpen);
	void SetActionOpen(bool bOpen);
	void BuildHamburgerEntries(TArray<FMenuEntry>& Out) const;
	void BuildActionEntries(TArray<FMenuEntry>& Out) const;
	void RebuildActionList();
	void BuildFocusEntries(TArray<FMenuEntry>& Out);
	void RebuildFocusList();
	void SetFocusMenuOpen(bool bOpen);
	void OpenInfoPanel(const FString& Title, const FString& Body);
	void OpenKeypadPanel(const FString& Title, const FString& Prompt);
	void SubmitKeypad();
	void UpdateNeedsLabel();
	void HandlePendingMessage(const FString& Msg);

	UButton* AddButton(UWidget* Parent, const FString& Name, const FString& Label,
		const FLinearColor& Bg, const FVector2D& Pos, const FVector2D& Size,
		const FAnchors& Anchors, const FVector2D& Align,
		UTextBlock** OutText = nullptr, int32 FontSize = 24);

	UCanvasPanel* AddPanel(UCanvasPanel* Parent, const FString& Name,
		const FVector2D& Pos, const FVector2D& Size, const FAnchors& Anchors,
		const FVector2D& Align, const FLinearColor& Bg, bool bVisible = true);

	UTextBlock* AddLabel(UWidget* Parent, const FString& Name, const FString& Text,
		int32 FontSize, const FLinearColor& Color,
		const FVector2D& Pos, const FVector2D& Size,
		const FAnchors& Anchors, const FVector2D& Align);

	void AddHamburgerRow(const FMenuEntry& Entry);
	void AddActionRow(const FMenuEntry& Entry);
	void AddFocusRow(const FMenuEntry& Entry);
	void AddKeypadKey(const FString& Label, const FVector2D& Pos);

	void OpenBestiary();
	void RebuildBestiary();
	void OpenJobsPanel();
	void OpenMapPanel();
	void UpdateNavLabel();
	void NavigateToNearestPoi(const FString& Kind, const FString& Display);
};
