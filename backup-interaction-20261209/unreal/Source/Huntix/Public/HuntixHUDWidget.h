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

	void OpenBestiary();
	void RebuildBestiary();
	void OpenJobsPanel();
	void OpenMapPanel();
	void UpdateNavLabel();
	void NavigateToNearestPoi(const FString& Kind, const FString& Display);
};
