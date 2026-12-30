#include "HuntixHUDWidget.h"

#include "HuntixAndroidBridge.h"
#include "HuntixVehiclePawn.h"
#include "EngineUtils.h"
#include "HuntixAvatarComponent.h"
#include "HuntixCharacter.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HuntixEggSubsystem.h"
#include "HuntixEggTypes.h"
#include "HuntixTileSubsystem.h"
#include "HuntixTileTypes.h"
#include "HuntixGeo.h"
#include "HuntixInteractable.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/SlateTypes.h"

namespace
{
	FSlateFontInfo HudFont(int32 Size)
	{
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
		return Font;
	}

	void SetupCanvasSlot(UCanvasPanelSlot* Slot, const FVector2D& Pos, const FVector2D& Size,
		const FAnchors& Anchors, const FVector2D& Align)
	{
		if (!Slot) return;
		Slot->SetAnchors(Anchors);
		Slot->SetAlignment(Align);
		Slot->SetPosition(Pos);
		Slot->SetSize(Size);
		Slot->SetAutoSize(false);
	}
}

TSharedRef<SWidget> UHuntixHUDWidget::RebuildWidget()
{
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;
	// L'HUD e' a schermo intero: senza questo il CanvasPanel (Visibile) intercetta
	// i tocchi nell'area vuota e li sottrae al virtual joystick sottostante.
	// SelfHitTestInvisible lascia cliccabili i pulsanti/figli ma fa passare i tocchi
	// sullo sfondo (joystick, camera, mira).
	RootCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// Top-left: 1st/3rd person toggle
	{
		const FAnchors Anchors(0.f, 0.f);
		{ UButton* B = AddButton(RootCanvas, TEXT("BtnCamera"), TEXT("3P"),
			FLinearColor(0.12f, 0.14f, 0.18f, 0.85f),
			FVector2D(24.f, 24.f), FVector2D(110.f, 64.f),
			Anchors, FVector2D(0.f, 0.f),
			&CameraButtonText, 28); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnCameraToggleClicked); }
	}

	// Hamburger button - middle right
	{
		UButton* Btn = AddButton(RootCanvas, TEXT("BtnHamburger"), TEXT("MENU"),
			FLinearColor(0.28f, 0.30f, 0.34f, 0.92f),
			FVector2D(-88.f, -36.f), FVector2D(88.f, 72.f),
			FAnchors(1.f, 0.5f, 1.f, 0.5f), FVector2D(1.f, 0.5f),
			nullptr, 20); Btn->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnHamburgerClicked);
		(void)Btn;
	}

	// Bottom action button
	{
		{ UButton* B = AddButton(RootCanvas, TEXT("BtnAction"), TEXT("AZIONI"),
			FLinearColor(0.95f, 0.75f, 0.20f, 0.95f),
			FVector2D(0.f, -100.f), FVector2D(180.f, 74.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
			&ActionButtonText, 26); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnActionClicked); }
	}

	// Top-right: reward ad + bestiario (come vecchia HUD Unity)
	{
		{ UButton* B = AddButton(RootCanvas, TEXT("BtnReward"), TEXT("VIDEO +EUR25"),
			FLinearColor(0.90f, 0.70f, 0.10f, 0.88f),
			FVector2D(-24.f, 24.f), FVector2D(190.f, 54.f),
			FAnchors(1.f, 0.f, 1.f, 0.f), FVector2D(1.f, 0.f),
			nullptr, 20); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnRewardClicked); }
		{ UButton* B = AddButton(RootCanvas, TEXT("BtnBestiary"), TEXT("BESTIARIO"),
			FLinearColor(0.40f, 0.55f, 0.85f, 0.88f),
			FVector2D(-224.f, 24.f), FVector2D(150.f, 54.f),
			FAnchors(1.f, 0.f, 1.f, 0.f), FVector2D(1.f, 0.f),
			nullptr, 20); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnBestiaryClicked); }
	}

	// Toast
	{
		ToastBg = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("ToastBg"));
		ToastBg->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.0f));
		UCanvasPanelSlot* BgSlot = RootCanvas->AddChildToCanvas(ToastBg);
		SetupCanvasSlot(BgSlot, FVector2D(0.f, -180.f), FVector2D(700.f, 56.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f));

		ToastText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ToastText"));
		ToastText->SetText(FText::GetEmpty());
		ToastText->SetJustification(ETextJustify::Center);
		ToastText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.f)));
		ToastText->SetFont(HudFont(24));
		UCanvasPanelSlot* TxtSlot = RootCanvas->AddChildToCanvas(ToastText);
		SetupCanvasSlot(TxtSlot, FVector2D(0.f, -180.f), FVector2D(680.f, 56.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f));
	}

	// Prompt interazione contestuale (casa)
	{
		InteractPromptBg = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("InteractPromptBg"));
		InteractPromptBg->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.0f));
		UCanvasPanelSlot* BgSlot = RootCanvas->AddChildToCanvas(InteractPromptBg);
		SetupCanvasSlot(BgSlot, FVector2D(0.f, -250.f), FVector2D(860.f, 48.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f));

		InteractPromptText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InteractPromptText"));
		InteractPromptText->SetText(FText::GetEmpty());
		InteractPromptText->SetJustification(ETextJustify::Center);
		InteractPromptText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.96f, 0.78f, 0.f)));
		InteractPromptText->SetFont(HudFont(22));
		UCanvasPanelSlot* TxtSlot = RootCanvas->AddChildToCanvas(InteractPromptText);
		SetupCanvasSlot(TxtSlot, FVector2D(0.f, -250.f), FVector2D(840.f, 48.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f));
	}

	// Hamburger panel
	HamburgerPanel = AddPanel(RootCanvas, TEXT("HamburgerPanel"),
		FVector2D(-180.f, 0.f), FVector2D(360.f, 760.f),
		FAnchors(1.f, 0.5f, 1.f, 0.5f), FVector2D(1.f, 0.5f),
		FLinearColor(0.09f, 0.11f, 0.16f, 0.97f), false);
	if (HamburgerPanel)
	{
		HamburgerList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HamburgerList"));
		UCanvasPanelSlot* ListSlot = HamburgerPanel->AddChildToCanvas(HamburgerList);
		ListSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ListSlot->SetOffsets(FMargin(8.f, 8.f, 8.f, 8.f));
	}

	// Action panel
	ActionPanel = AddPanel(RootCanvas, TEXT("ActionPanel"),
		FVector2D(0.f, -190.f), FVector2D(380.f, 360.f),
		FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
		FLinearColor(0.11f, 0.12f, 0.14f, 0.96f), false);
	if (ActionPanel)
	{
		ActionList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ActionList"));
		UCanvasPanelSlot* ListSlot = ActionPanel->AddChildToCanvas(ActionList);
		ListSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ListSlot->SetOffsets(FMargin(8.f, 8.f, 8.f, 8.f));
	}

	// Exit confirm panel
	ExitPanel = AddPanel(RootCanvas, TEXT("ExitPanel"),
		FVector2D(0.f, 0.f), FVector2D(560.f, 260.f),
		FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FLinearColor(0.11f, 0.12f, 0.14f, 0.97f), false);
	if (ExitPanel)
	{
		AddLabel(ExitPanel, TEXT("ExitTitle"), TEXT("Tornare alla Home?"), 34,
			FLinearColor::White, FVector2D(0.f, 20.f), FVector2D(560.f, 50.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		AddLabel(ExitPanel, TEXT("ExitSub"), TEXT("Il gioco verra chiuso e tornerai alla schermata principale."), 20,
			FLinearColor(1.f, 1.f, 1.f, 0.7f), FVector2D(0.f, 80.f), FVector2D(520.f, 40.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		{ UButton* B = AddButton(ExitPanel, TEXT("BtnExitYes"), TEXT("Si, esci"),
			FLinearColor(0.75f, 0.20f, 0.20f, 0.95f),
			FVector2D(-110.f, -30.f), FVector2D(180.f, 56.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
			nullptr, 24); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnExitConfirm); }
		{ UButton* B = AddButton(ExitPanel, TEXT("BtnExitNo"), TEXT("Annulla"),
			FLinearColor(0.28f, 0.30f, 0.34f, 1.f),
			FVector2D(110.f, -30.f), FVector2D(180.f, 56.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
			nullptr, 24); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnExitCancel); }
	}

	// Legal panel (simple)
	LegalPanel = AddPanel(RootCanvas, TEXT("LegalPanel"),
		FVector2D(0.f, 0.f), FVector2D(720.f, 520.f),
		FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FLinearColor(0.09f, 0.10f, 0.13f, 0.98f), false);
	if (LegalPanel)
	{
		AddLabel(LegalPanel, TEXT("LegalTitle"), TEXT("Note legali"), 32,
			FLinearColor::White, FVector2D(0.f, 18.f), FVector2D(680.f, 44.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		{ UButton* B = AddButton(LegalPanel, TEXT("BtnLegalClose"), TEXT("Chiudi"),
			FLinearColor(0.28f, 0.30f, 0.34f, 1.f),
			FVector2D(0.f, -24.f), FVector2D(160.f, 52.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
			nullptr, 24); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnLegalClose); }
		UTextBlock* LegalBody = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LegalBody"));
		LegalBody->SetText(FText::FromString(
			TEXT("Huntix / Life\n\n")
			TEXT("Dati mappa: (c) OpenStreetMap contributors - ODbL.\n")
			TEXT("Alcuni asset 3D: Kenney / DowntownKit / asset con licenza progetto.\n\n")
			TEXT("Questa schermata raggruppa le note legali principali della build Unreal.\n")
			TEXT("Per documentazione completa fare riferimento alla sezione legale dell'app.")
		));
		LegalBody->SetAutoWrapText(true);
		LegalBody->SetFont(HudFont(20));
		LegalBody->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.92f, 0.92f, 1.f)));
		UCanvasPanelSlot* BodySlot = LegalPanel->AddChildToCanvas(LegalBody);
		BodySlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		BodySlot->SetOffsets(FMargin(24.f, 72.f, 24.f, 90.f));
	}

	// Nav label (top-center)
	NavLabel = AddLabel(RootCanvas, TEXT("NavLabel"), TEXT(""), 22,
		FLinearColor(1.f, 0.95f, 0.5f, 1.f),
		FVector2D(0.f, 24.f), FVector2D(700.f, 40.f),
		FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
	if (NavLabel) NavLabel->SetVisibility(ESlateVisibility::Collapsed);

	// Bestiary panel
	BestiaryPanel = AddPanel(RootCanvas, TEXT("BestiaryPanel"),
		FVector2D(0.f, 0.f), FVector2D(760.f, 560.f),
		FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FLinearColor(0.09f, 0.10f, 0.13f, 0.98f), false);
	if (BestiaryPanel)
	{
		AddLabel(BestiaryPanel, TEXT("BestiaryTitle"), TEXT("Bestiario Uova"), 32,
			FLinearColor::White, FVector2D(0.f, 18.f), FVector2D(680.f, 44.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		BestiarySummary = AddLabel(BestiaryPanel, TEXT("BestiarySummary"), TEXT(""), 20,
			FLinearColor(0.9f,0.9f,0.6f,1.f), FVector2D(0.f, 58.f), FVector2D(680.f, 30.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		{ UButton* B = AddButton(BestiaryPanel, TEXT("BtnBestiaryClose"), TEXT("Chiudi"),
			FLinearColor(0.28f, 0.30f, 0.34f, 1.f),
			FVector2D(0.f, -24.f), FVector2D(160.f, 52.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
			nullptr, 24); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnBestiaryClose); }
		BestiaryList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("BestiaryList"));
		UCanvasPanelSlot* Slot = BestiaryPanel->AddChildToCanvas(BestiaryList);
		Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		Slot->SetOffsets(FMargin(20.f, 96.f, 20.f, 90.f));
	}

	// Jobs panel
	JobsPanel = AddPanel(RootCanvas, TEXT("JobsPanel"),
		FVector2D(0.f, 0.f), FVector2D(720.f, 460.f),
		FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FLinearColor(0.09f, 0.10f, 0.13f, 0.98f), false);
	if (JobsPanel)
	{
		AddLabel(JobsPanel, TEXT("JobsTitle"), TEXT("Lavori"), 32,
			FLinearColor::White, FVector2D(0.f, 18.f), FVector2D(680.f, 44.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		{ UButton* B = AddButton(JobsPanel, TEXT("BtnJobsClose"), TEXT("Chiudi"),
			FLinearColor(0.28f, 0.30f, 0.34f, 1.f),
			FVector2D(0.f, -24.f), FVector2D(160.f, 52.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
			nullptr, 24); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnJobsClose); }
		JobsList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("JobsList"));
		UCanvasPanelSlot* Slot = JobsPanel->AddChildToCanvas(JobsList);
		Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		Slot->SetOffsets(FMargin(24.f, 76.f, 24.f, 90.f));
	}

	// Map panel
	MapPanel = AddPanel(RootCanvas, TEXT("MapPanel"),
		FVector2D(0.f, 0.f), FVector2D(760.f, 520.f),
		FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FLinearColor(0.09f, 0.10f, 0.13f, 0.98f), false);
	if (MapPanel)
	{
		AddLabel(MapPanel, TEXT("MapTitle"), TEXT("Mappa espansa"), 32,
			FLinearColor::White, FVector2D(0.f, 18.f), FVector2D(680.f, 44.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		{ UButton* B = AddButton(MapPanel, TEXT("BtnMapClose"), TEXT("Chiudi"),
			FLinearColor(0.28f, 0.30f, 0.34f, 1.f),
			FVector2D(0.f, -24.f), FVector2D(160.f, 52.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
			nullptr, 24); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnMapClose); }
		MapBody = AddLabel(MapPanel, TEXT("MapBody"), TEXT(""), 20,
			FLinearColor(0.92f,0.92f,0.92f,1.f), FVector2D(24.f, 72.f), FVector2D(712.f, 360.f),
			FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f));
		if (MapBody)
		{
			MapBody->SetJustification(ETextJustify::Left);
			MapBody->SetAutoWrapText(true);
		}
	}

	// Indicatore bisogni (fame, sete, energia, igiene): solo numeri, no barre.
	NeedsText = AddLabel(RootCanvas, TEXT("NeedsText"), TEXT(""), 20,
		FLinearColor(1.f, 0.95f, 0.75f, 0.92f),
		FVector2D(24.f, 96.f), FVector2D(360.f, 34.f),
		FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f));
	if (NeedsText) NeedsText->SetJustification(ETextJustify::Left);

	// Menu contestuale oggetto (tap su porta, luce, frigo, sedia...).
	FocusPanel = AddPanel(RootCanvas, TEXT("FocusPanel"),
		FVector2D(0.f, -200.f), FVector2D(420.f, 320.f),
		FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
		FLinearColor(0.11f, 0.13f, 0.16f, 0.97f), false);
	if (FocusPanel)
	{
		FocusTitleText = AddLabel(FocusPanel, TEXT("FocusTitle"), TEXT(""), 24,
			FLinearColor(1.f, 0.96f, 0.78f, 1.f),
			FVector2D(0.f, 10.f), FVector2D(400.f, 40.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		FocusList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("FocusList"));
		UCanvasPanelSlot* ListSlot = FocusPanel->AddChildToCanvas(FocusList);
		ListSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ListSlot->SetOffsets(FMargin(10.f, 54.f, 10.f, 10.f));
	}

	// Pannello informativo / keypad cassaforte.
	InfoPanel = AddPanel(RootCanvas, TEXT("InfoPanel"),
		FVector2D(0.f, 0.f), FVector2D(660.f, 480.f),
		FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FLinearColor(0.09f, 0.10f, 0.13f, 0.98f), false);
	if (InfoPanel)
	{
		InfoTitleText = AddLabel(InfoPanel, TEXT("InfoTitle"), TEXT(""), 30,
			FLinearColor::White, FVector2D(0.f, 16.f), FVector2D(620.f, 44.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		InfoBodyText = AddLabel(InfoPanel, TEXT("InfoBody"), TEXT(""), 22,
			FLinearColor(0.92f, 0.92f, 0.92f, 1.f), FVector2D(0.f, 68.f), FVector2D(600.f, 150.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		if (InfoBodyText) InfoBodyText->SetAutoWrapText(true);
		KeypadEntryText = AddLabel(InfoPanel, TEXT("KeypadEntry"), TEXT(""), 34,
			FLinearColor(1.f, 0.95f, 0.6f, 1.f), FVector2D(0.f, 210.f), FVector2D(600.f, 44.f),
			FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f));
		{ UButton* B = AddButton(InfoPanel, TEXT("BtnInfoClose"), TEXT("Chiudi"),
			FLinearColor(0.28f, 0.30f, 0.34f, 1.f),
			FVector2D(0.f, -20.f), FVector2D(160.f, 48.f),
			FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
			nullptr, 24); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnPanelClose); }
	}

	return Super::RebuildWidget();
}

void UHuntixHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	TArray<FMenuEntry> Entries;
	BuildHamburgerEntries(Entries);
	for (const FMenuEntry& E : Entries) AddHamburgerRow(E);
	RebuildActionList();
	FHuntixAndroidBridge::Diag(TEXT("[HUD] NativeConstruct ready"));
}

void UHuntixHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (ToastRemaining > 0.f)
	{
		ToastRemaining -= InDeltaTime;
		const float Alpha = FMath::Clamp(ToastRemaining / 0.3f, 0.f, 1.f);
		if (ToastText)
			ToastText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, Alpha)));
		if (ToastBg)
			ToastBg->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f * Alpha));
		if (ToastRemaining <= 0.f)
		{
			if (ToastText) ToastText->SetText(FText::GetEmpty());
		}
	}
	UpdateNavLabel();
	UpdateNeedsLabel();

	// Menu contestuale richiesto dal player (tap su oggetto con piu' azioni).
	if (AHuntixCharacter* MenuChar = GetHuntixCharacter())
	{
		const int32 Serial = MenuChar->GetFocusMenuSerial();
		if (Serial != LastFocusMenuSerial)
		{
			LastFocusMenuSerial = Serial;
			if (Serial > 0)
			{
				SetFocusMenuOpen(true);
				RebuildFocusList();
			}
		}
		// Messaggi pendenti dal sistema interazione (toast/pannello/keypad).
		const FString Pending = MenuChar->ConsumePendingToast();
		if (!Pending.IsEmpty()) HandlePendingMessage(Pending);
	}

	// Prompt interazione casa
	{
		AHuntixCharacter* CtxChar = GetHuntixCharacter();
		const FString Prompt = CtxChar ? CtxChar->GetInteractPrompt() : FString();
		const bool bShow = !Prompt.IsEmpty();
		if (InteractPromptText)
		{
			InteractPromptText->SetText(FText::FromString(Prompt));
			InteractPromptText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.96f, 0.78f, bShow ? 1.f : 0.f)));
		}
		if (InteractPromptBg)
		{
			InteractPromptBg->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, bShow ? 0.45f : 0.f));
		}
	}
}

AHuntixCharacter* UHuntixHUDWidget::GetHuntixCharacter() const
{
	if (!GetWorld()) return nullptr;
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	return PC ? Cast<AHuntixCharacter>(PC->GetPawn()) : nullptr;
}

void UHuntixHUDWidget::ShowToast(const FString& Message)
{
	if (ToastText)
	{
		ToastText->SetText(FText::FromString(Message));
		ToastText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	}
	if (ToastBg) ToastBg->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f));
	ToastRemaining = 2.2f;
}

void UHuntixHUDWidget::OnCameraToggleClicked()
{
	AHuntixCharacter* C = GetHuntixCharacter();
	if (!C) return;
	C->ToggleCameraMode();
	if (CameraButtonText)
	{
		CameraButtonText->SetText(FText::FromString(C->IsThirdPerson() ? TEXT("1P") : TEXT("3P")));
	}
	ShowToast(C->IsThirdPerson() ? TEXT("Terza persona") : TEXT("Prima persona"));
}

void UHuntixHUDWidget::OnHamburgerClicked()
{
	SetHamburgerOpen(!bHamburgerOpen);
}

void UHuntixHUDWidget::SetHamburgerOpen(bool bOpen)
{
	bHamburgerOpen = bOpen;
	if (HamburgerPanel) HamburgerPanel->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UHuntixHUDWidget::OnActionClicked()
{
	SetActionOpen(!bActionOpen);
}

void UHuntixHUDWidget::SetActionOpen(bool bOpen)
{
	bActionOpen = bOpen;
	if (ActionPanel) ActionPanel->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (bOpen) RebuildActionList();
}

void UHuntixHUDWidget::OnActionMenuClose()
{
	SetActionOpen(false);
}

void UHuntixHUDWidget::OnExitClicked()
{
	SetHamburgerOpen(false);
	if (ExitPanel) ExitPanel->SetVisibility(ESlateVisibility::Visible);
}

void UHuntixHUDWidget::OnExitConfirm()
{
	if (ExitPanel) ExitPanel->SetVisibility(ESlateVisibility::Collapsed);
	FHuntixAndroidBridge::SendToAndroid(TEXT("ExitToHome"), TEXT("{}"));
	ShowToast(TEXT("Uscita richiesta..."));
}

void UHuntixHUDWidget::OnExitCancel()
{
	if (ExitPanel) ExitPanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UHuntixHUDWidget::OnLegalClicked()
{
	SetHamburgerOpen(false);
	if (LegalPanel) LegalPanel->SetVisibility(ESlateVisibility::Visible);
}

void UHuntixHUDWidget::OnLegalClose()
{
	if (LegalPanel) LegalPanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UHuntixHUDWidget::OnRewardClicked()
{
	FHuntixAndroidBridge::SendToAndroid(TEXT("ShowRewardedAd"), TEXT("{}"));
	ShowToast(TEXT("Caricamento video..."));
}

void UHuntixHUDWidget::OnBestiaryClicked()
{
	OpenBestiary();
}

void UHuntixHUDWidget::OnBestiaryClose()
{
	if (BestiaryPanel) BestiaryPanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UHuntixHUDWidget::OnJobsClose()
{
	if (JobsPanel) JobsPanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UHuntixHUDWidget::OnMapClose()
{
	if (MapPanel) MapPanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UHuntixHUDWidget::BuildHamburgerEntries(TArray<FMenuEntry>& Out) const
{
	Out.Add({TEXT("Lavoro (guadagna EUR)"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetHamburgerOpen(false);
		FHuntixAndroidBridge::SendToAndroid(TEXT("OpenJobs"), TEXT("{}"));
		const_cast<UHuntixHUDWidget*>(this)->ShowToast(TEXT("Lavori: disponibile nell'app"));
	}});
	Out.Add({TEXT("Mappa espansa"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetHamburgerOpen(false);
		FHuntixAndroidBridge::SendToAndroid(TEXT("OpenMap"), TEXT("{}"));
		const_cast<UHuntixHUDWidget*>(this)->ShowToast(TEXT("Mappa espansa"));
	}});
	auto Nav = [this](const TCHAR* Kind, const TCHAR* Display) {
		UHuntixHUDWidget* Self = const_cast<UHuntixHUDWidget*>(this);
		Self->SetHamburgerOpen(false);
		// Calcola destinazione locale (imposta freccia HUD) e notifica Android.
		Self->NavigateToNearestPoi(Kind, Display);
	};
	Out.Add({TEXT("ATM / Banca (freccia)"), [Nav]() { Nav(TEXT("bank"), TEXT("ATM / Banca")); }});
	Out.Add({TEXT("Bar (freccia)"), [Nav]() { Nav(TEXT("bar"), TEXT("Bar")); }});
	Out.Add({TEXT("Officina (freccia)"), [Nav]() { Nav(TEXT("repair"), TEXT("Officina")); }});
	Out.Add({TEXT("Concessionaria (freccia)"), [Nav]() { Nav(TEXT("dealer"), TEXT("Concessionaria")); }});
	Out.Add({TEXT("Garage (freccia)"), [Nav]() { Nav(TEXT("garage"), TEXT("Garage")); }});
	Out.Add({TEXT("Ospedale (freccia)"), [Nav]() { Nav(TEXT("hospital"), TEXT("Ospedale")); }});
	Out.Add({TEXT("Scuola (freccia)"), [Nav]() { Nav(TEXT("school"), TEXT("Scuola")); }});
	Out.Add({TEXT("Guardaroba (3D)"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetHamburgerOpen(false);
		const_cast<UHuntixHUDWidget*>(this)->OpenWardrobe();
	}});
	Out.Add({TEXT("Note legali"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->OnLegalClicked();
	}});
	Out.Add({TEXT("Esci dal gioco"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->OnExitClicked();
	}});
}

void UHuntixHUDWidget::BuildActionEntries(TArray<FMenuEntry>& Out) const
{
	AHuntixCharacter* C = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter();
	const bool bHolding = C && C->IsHoldingProp();
	const FString Prompt = C ? C->GetInteractPrompt() : FString();

	if (bHolding)
	{
		Out.Add({TEXT("POSA OGGETTO"), [this]() {
			const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
			if (AHuntixCharacter* CC = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter()) CC->DropHeld();
		}});
		Out.Add({TEXT("LANCIA OGGETTO"), [this]() {
			const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
			if (AHuntixCharacter* CC = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter()) CC->ThrowHeld();
		}});
		Out.Add({TEXT("RUOTA OGGETTO"), [this]() {
			if (AHuntixCharacter* CC = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter()) CC->RotateHeld(30.f);
			const_cast<UHuntixHUDWidget*>(this)->ShowToast(TEXT("Ruotato"));
		}});
	}
	else
	{
		Out.Add({TEXT("INTERAGISCI (PRENDI / RIPARA)"), [this]() {
			const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
			if (AHuntixCharacter* CC = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter()) CC->Interact();
		}});
		if (C && C->IsSeatedOrSleeping())
		{
			Out.Add({TEXT("ALZATI / SVEGLIA"), [this]() {
				const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
				if (AHuntixCharacter* CC = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter()) CC->StandUp();
			}});
		}
	}

	Out.Add({TEXT("SALTO"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
		if (AHuntixCharacter* CC = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter()) CC->Jump();
	}});
	Out.Add({TEXT("FISCHIO"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
		FHuntixAndroidBridge::SendToAndroid(TEXT("WhistleTaxi"), TEXT("{}"));
		const_cast<UHuntixHUDWidget*>(this)->ShowToast(TEXT("Fischio!"));
	}});
	{
		const bool bRun = (C && C->IsRunEnabled());
		Out.Add({bRun ? TEXT("CORSA: ON (tocca per camminare)") : TEXT("CORSA: OFF (tocca per correre)"), [this]() {
			const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
			if (AHuntixCharacter* CC = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter())
			{
				const bool bEnableRun = !CC->IsRunEnabled();
				CC->SetRunEnabled(bEnableRun);
				const_cast<UHuntixHUDWidget*>(this)->ShowToast(bEnableRun ? TEXT("Corsa attiva") : TEXT("Camminata"));
			}
		}});
	}
	{
		const bool bSuper = (C && C->IsSuperSpeedEnabled());
		Out.Add({bSuper ? TEXT("SUPERVELOCITA: ON") : TEXT("SUPERVELOCITA: OFF"), [this]() {
			const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
			if (AHuntixCharacter* CC = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter())
			{
				const bool bEnable = !CC->IsSuperSpeedEnabled();
				CC->SetSuperSpeedEnabled(bEnable);
				const_cast<UHuntixHUDWidget*>(this)->ShowToast(bEnable ? TEXT("Supervelocita attiva") : TEXT("Supervelocita disattivata"));
			}
		}});
	}
	{
		// Guida auto vicina / scendi dall'auto.
		UWorld* World = GetWorld();
		APawn* ControlledPawn = World && World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
		AHuntixVehiclePawn* MountedVehicle = Cast<AHuntixVehiclePawn>(ControlledPawn);
		if (MountedVehicle != nullptr)
		{
			Out.Add({TEXT("SCENDI DALL'AUTO"), [this]() {
				const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
				if (UWorld* W = GetWorld())
				{
					for (TActorIterator<AHuntixVehiclePawn> It(W); It; ++It)
					{
						It->ExitToPlayer();
						const_cast<UHuntixHUDWidget*>(this)->ShowToast(TEXT("Sei sceso dall'auto"));
						break;
					}
				}
			}});
		}
		else if (World != nullptr && C != nullptr)
		{
			AHuntixVehiclePawn* Nearest = nullptr;
			float BestDist = 1500.f; // cm, accessibile a pochi passi
			for (TActorIterator<AHuntixVehiclePawn> It(World); It; ++It)
			{
				const float D = FVector::Dist2D(It->GetActorLocation(), C->GetActorLocation());
				if (D < BestDist) { BestDist = D; Nearest = *It; }
			}
			if (Nearest != nullptr)
			{
				TWeakObjectPtr<AHuntixVehiclePawn> WeakVehicle(Nearest);
				Out.Add({TEXT("GUIDA AUTO VICINA"), [this, WeakVehicle]() {
					const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
					if (AHuntixVehiclePawn* V = WeakVehicle.Get())
					{
						const bool bOk = V->EnterFromPlayer();
						const_cast<UHuntixHUDWidget*>(this)->ShowToast(bOk ? TEXT("Alla guida") : TEXT("Auto non accessibile"));
					}
				}});
			}
		}
	}
	Out.Add({TEXT("LAVORI"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
		FHuntixAndroidBridge::SendToAndroid(TEXT("OpenJobs"), TEXT("{}"));
		const_cast<UHuntixHUDWidget*>(this)->ShowToast(TEXT("Lavori: disponibile nell'app"));
	}});
	Out.Add({TEXT("CHIUDI"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
	}});
}

void UHuntixHUDWidget::RebuildActionList()
{
	if (!ActionList) return;
	ActionList->ClearChildren();
	ActionProxies.Reset();
	TArray<FMenuEntry> Entries;
	BuildActionEntries(Entries);
	for (const FMenuEntry& E : Entries) AddActionRow(E);
}

UButton* UHuntixHUDWidget::AddButton(UWidget* Parent, const FString& Name, const FString& Label,
	const FLinearColor& Bg, const FVector2D& Pos, const FVector2D& Size,
	const FAnchors& Anchors, const FVector2D& Align,
	UTextBlock** OutText, int32 FontSize)
{
	UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(*Name));
	FButtonStyle Style = Btn->GetStyle();
	FSlateBrush Brush;
	Brush.TintColor = FSlateColor(Bg);
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(8.f, 8.f, 8.f, 8.f);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Style.SetNormal(Brush);
	FSlateBrush Hover = Brush; Hover.TintColor = FSlateColor(Bg + FLinearColor(0.08f,0.08f,0.08f,0.f));
	Style.SetHovered(Hover);
	FSlateBrush Pressed = Brush; Pressed.TintColor = FSlateColor(Bg * 0.8f);
	Style.SetPressed(Pressed);
	Btn->SetStyle(Style);

	UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(*(Name + TEXT("_Text"))));
	Txt->SetText(FText::FromString(Label));
	Txt->SetJustification(ETextJustify::Center);
	Txt->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Txt->SetFont(HudFont(FontSize));
	Btn->AddChild(Txt);
	if (OutText) *OutText = Txt;

	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(Parent))
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Btn);
		SetupCanvasSlot(Slot, Pos, Size, Anchors, Align);
	}
	else if (UVerticalBox* VBox = Cast<UVerticalBox>(Parent))
	{
		UVerticalBoxSlot* Slot = VBox->AddChildToVerticalBox(Btn);
		Slot->SetPadding(FMargin(4.f, 4.f, 4.f, 4.f));
		Slot->SetHorizontalAlignment(HAlign_Fill);
	}
	else if (UOverlay* Overlay = Cast<UOverlay>(Parent))
	{
		Overlay->AddChildToOverlay(Btn);
	}
	return Btn;
}

UCanvasPanel* UHuntixHUDWidget::AddPanel(UCanvasPanel* Parent, const FString& Name,
	const FVector2D& Pos, const FVector2D& Size, const FAnchors& Anchors,
	const FVector2D& Align, const FLinearColor& Bg, bool bVisible)
{
	UCanvasPanel* Panel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), FName(*Name));
	UImage* BgImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), FName(*(Name + TEXT("_Bg"))));
	FSlateBrush Brush;
	Brush.TintColor = FSlateColor(Bg);
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(10.f, 10.f, 10.f, 10.f);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	BgImage->SetBrush(Brush);
	UCanvasPanelSlot* BgSlot = Panel->AddChildToCanvas(BgImage);
	BgSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	BgSlot->SetOffsets(FMargin(0.f));

	UCanvasPanelSlot* Slot = Parent->AddChildToCanvas(Panel);
	SetupCanvasSlot(Slot, Pos, Size, Anchors, Align);
	Panel->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	return Panel;
}

UTextBlock* UHuntixHUDWidget::AddLabel(UWidget* Parent, const FString& Name, const FString& Text,
	int32 FontSize, const FLinearColor& Color,
	const FVector2D& Pos, const FVector2D& Size,
	const FAnchors& Anchors, const FVector2D& Align)
{
	UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(*Name));
	Txt->SetText(FText::FromString(Text));
	Txt->SetFont(HudFont(FontSize));
	Txt->SetColorAndOpacity(FSlateColor(Color));
	Txt->SetJustification(ETextJustify::Center);
	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(Parent))
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Txt);
		SetupCanvasSlot(Slot, Pos, Size, Anchors, Align);
	}
	return Txt;
}

void UHuntixHUDWidget::AddHamburgerRow(const FMenuEntry& Entry)
{
	if (!HamburgerList) return;
	UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	FButtonStyle Style = Btn->GetStyle();
	FSlateBrush Brush;
	Brush.TintColor = FSlateColor(FLinearColor(0.20f, 0.22f, 0.26f, 1.f));
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(6.f,6.f,6.f,6.f);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Style.SetNormal(Brush);
	FSlateBrush Hov = Brush; Hov.TintColor = FSlateColor(FLinearColor(0.30f,0.32f,0.36f,1.f));
	Style.SetHovered(Hov);
	Btn->SetStyle(Style);
	UHuntixMenuActionProxy* Proxy = NewObject<UHuntixMenuActionProxy>(this);
	Proxy->Action = Entry.Action;
	MenuProxies.Add(Proxy);
	Btn->OnClicked.AddDynamic(Proxy, &UHuntixMenuActionProxy::HandleClick);

	UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Txt->SetText(FText::FromString(Entry.Label));
	Txt->SetFont(HudFont(24));
	Txt->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Txt->SetJustification(ETextJustify::Left);
	Btn->AddChild(Txt);

	UVerticalBoxSlot* Slot = HamburgerList->AddChildToVerticalBox(Btn);
	Slot->SetPadding(FMargin(2.f, 3.f, 2.f, 3.f));
	Slot->SetHorizontalAlignment(HAlign_Fill);
}

void UHuntixHUDWidget::AddActionRow(const FMenuEntry& Entry)
{
	if (!ActionList) return;
	UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	FButtonStyle Style = Btn->GetStyle();
	FSlateBrush Brush;
	Brush.TintColor = FSlateColor(FLinearColor(0.25f, 0.55f, 0.45f, 1.f));
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(6.f,6.f,6.f,6.f);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Style.SetNormal(Brush);
	FSlateBrush Hov = Brush; Hov.TintColor = FSlateColor(FLinearColor(0.32f,0.62f,0.52f,1.f));
	Style.SetHovered(Hov);
	Btn->SetStyle(Style);
	UHuntixMenuActionProxy* Proxy = NewObject<UHuntixMenuActionProxy>(this);
	Proxy->Action = Entry.Action;
	ActionProxies.Add(Proxy);
	Btn->OnClicked.AddDynamic(Proxy, &UHuntixMenuActionProxy::HandleClick);

	UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Txt->SetText(FText::FromString(Entry.Label));
	Txt->SetFont(HudFont(24));
	Txt->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Txt->SetJustification(ETextJustify::Center);
	Btn->AddChild(Txt);

	UVerticalBoxSlot* Slot = ActionList->AddChildToVerticalBox(Btn);
	Slot->SetPadding(FMargin(2.f, 3.f, 2.f, 3.f));
	Slot->SetHorizontalAlignment(HAlign_Fill);
}


void UHuntixHUDWidget::OpenBestiary()
{
	RebuildBestiary();
	if (BestiaryPanel) BestiaryPanel->SetVisibility(ESlateVisibility::Visible);
}

void UHuntixHUDWidget::RebuildBestiary()
{
	if (!BestiaryList) return;
	BestiaryList->ClearChildren();
	int32 Total = 0, Collected = 0;
	if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		if (UHuntixEggSubsystem* Eggs = GI->GetSubsystem<UHuntixEggSubsystem>())
		{
			const TArray<FHuntixEggRecord> All = Eggs->GetEggs();
			Total = All.Num();
			for (const FHuntixEggRecord& E : All)
			{
				if (E.bCollected) ++Collected;
				const FString Rarity = StaticEnum<EHuntixRarity>()->GetNameStringByValue((int64)E.Rarity);
				const FString Line = FString::Printf(TEXT("%s [%s] %s - %s"),
					E.bCollected ? TEXT("[X]") : TEXT("[ ]"),
					*Rarity, *E.Label, *E.Place);
				UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
				T->SetText(FText::FromString(Line));
				T->SetFont(HudFont(20));
				T->SetColorAndOpacity(FSlateColor(E.bCollected ? FLinearColor(0.7f,1.f,0.7f,1.f) : FLinearColor(0.9f,0.9f,0.9f,1.f)));
				T->SetAutoWrapText(true);
				BestiaryList->AddChild(T);
			}
		}
	}
	if (BestiarySummary)
	{
		BestiarySummary->SetText(FText::FromString(FString::Printf(TEXT("Raccolte: %d / %d"), Collected, Total)));
	}
}

void UHuntixHUDWidget::OpenJobsPanel()
{
	if (!JobsPanel) return;
	if (JobsList)
	{
		JobsList->ClearChildren();
		auto Add = [this](const FString& Txt, const FLinearColor& C) {
			UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			T->SetText(FText::FromString(Txt));
			T->SetFont(HudFont(22));
			T->SetAutoWrapText(true);
			T->SetColorAndOpacity(FSlateColor(C));
			UVerticalBoxSlot* S = JobsList->AddChildToVerticalBox(T);
			S->SetPadding(FMargin(4.f, 6.f, 4.f, 6.f));
		};
		Add(TEXT("Lavori disponibili (porting Unreal):"), FLinearColor::White);
		Add(TEXT("- Raccoglitore uova: raccogli le uova nel mondo."), FLinearColor(0.85f,0.95f,0.85f,1.f));
		Add(TEXT("- Esploratore: visita POI e landmark della citta."), FLinearColor(0.85f,0.95f,0.85f,1.f));
		Add(TEXT("- Corriere: raggiungi i punti indicati dalla navigazione."), FLinearColor(0.85f,0.95f,0.85f,1.f));
		Add(TEXT("La logica avanzata JobManager/NPC Unity e in fase di porting; le ricompense complete vengono gestite via app/bridge."), FLinearColor(1.f,0.9f,0.6f,1.f));
	}
	JobsPanel->SetVisibility(ESlateVisibility::Visible);
}

void UHuntixHUDWidget::OpenMapPanel()
{
	if (!MapPanel) return;
	FString Body = TEXT("Mappa espansa (porting Unreal)\n\n");
	if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		if (UHuntixTileSubsystem* Tiles = GI->GetSubsystem<UHuntixTileSubsystem>())
		{
			Body += FString::Printf(TEXT("Riferimento: %.5f, %.5f\nTile caricate: %d\n\n"), Tiles->GetRefLat(), Tiles->GetRefLng(), Tiles->GetLoadedTileCount());
			Body += TEXT("POI vicini (dalle tile caricate):\n");
			int32 Count = 0;
			for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
			{
				for (const FHuntixTilePoi& P : Geo.Pois)
				{
					Body += FString::Printf(TEXT("- %s [%s] (%.5f, %.5f)\n"), *P.Name, *P.Type, P.Lat, P.Lng);
					if (++Count >= 20) break;
				}
				if (Count >= 20) break;
			}
			if (Count == 0) Body += TEXT("- Nessun POI caricato nell'area corrente.\n");
		}
	}
	Body += TEXT("\nUsa il menu per impostare una destinazione su categorie POI.");
	if (MapBody) MapBody->SetText(FText::FromString(Body));
	MapPanel->SetVisibility(ESlateVisibility::Visible);
}

void UHuntixHUDWidget::NavigateToNearestPoi(const FString& Kind, const FString& Display)
{
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GI ? GI->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	AHuntixCharacter* C = GetHuntixCharacter();
	if (!Tiles || !C)
	{
		ShowToast(FString::Printf(TEXT("%s: dati non disponibili"), *Display));
		return;
	}

	double PLat = Tiles->GetRefLat(), PLng = Tiles->GetRefLng();
	HuntixGeo::ToGeo(C->GetActorLocation() / 100.0, Tiles->GetRefLat(), Tiles->GetRefLng(), PLat, PLng);

	const FHuntixTilePoi* Best = nullptr;
	double BestD2 = 1e18;
	FString KindLower = Kind.ToLower();
	for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
	{
		for (const FHuntixTilePoi& P : Geo.Pois)
		{
			const FString T = P.Type.ToLower();
			if (!T.Contains(KindLower) && !KindLower.Contains(T)) continue;
			const double DLat = (P.Lat - PLat) * 111320.0;
			const double DLng = (P.Lng - PLng) * 111320.0 * FMath::Cos(FMath::DegreesToRadians(PLat));
			const double D2 = DLat * DLat + DLng * DLng;
			if (D2 < BestD2) { BestD2 = D2; Best = &P; }
		}
	}
	if (!Best)
	{
		bHasNavTarget = false;
		if (NavLabel) NavLabel->SetVisibility(ESlateVisibility::Collapsed);
		FHuntixAndroidBridge::SendToAndroid(TEXT("NavigateToPoiKind"), FString::Printf(TEXT("{\"kind\":\"%s\",\"label\":\"%s\",\"found\":false}"), *Kind, *Display));
		ShowToast(FString::Printf(TEXT("Nessun %s nelle tile caricate"), *Display));
		return;
	}
	bHasNavTarget = true;
	NavLat = Best->Lat;
	NavLng = Best->Lng;
	NavName = Best->Name.IsEmpty() ? Display : Best->Name;
	FHuntixAndroidBridge::SendToAndroid(TEXT("NavigateToPoiKind"),
		FString::Printf(TEXT("{\"kind\":\"%s\",\"label\":\"%s\",\"found\":true,\"lat\":%.6f,\"lng\":%.6f}"), *Kind, *NavName, NavLat, NavLng));
	ShowToast(FString::Printf(TEXT("Destinazione: %s"), *NavName));
	UpdateNavLabel();

	// Prompt interazione casa
	{
		AHuntixCharacter* CtxChar = GetHuntixCharacter();
		const FString Prompt = CtxChar ? CtxChar->GetInteractPrompt() : FString();
		const bool bShow = !Prompt.IsEmpty();
		if (InteractPromptText)
		{
			InteractPromptText->SetText(FText::FromString(Prompt));
			InteractPromptText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.96f, 0.78f, bShow ? 1.f : 0.f)));
		}
		if (InteractPromptBg)
		{
			InteractPromptBg->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, bShow ? 0.45f : 0.f));
		}
	}
}

void UHuntixHUDWidget::UpdateNavLabel()
{
	if (!bHasNavTarget || !NavLabel) return;
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GI ? GI->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	AHuntixCharacter* C = GetHuntixCharacter();
	if (!Tiles || !C) { NavLabel->SetVisibility(ESlateVisibility::Collapsed); return; }
	double PLat = Tiles->GetRefLat(), PLng = Tiles->GetRefLng();
	HuntixGeo::ToGeo(C->GetActorLocation() / 100.0, Tiles->GetRefLat(), Tiles->GetRefLng(), PLat, PLng);
	const double DLat = (NavLat - PLat) * 111320.0;
	const double DLng = (NavLng - PLng) * 111320.0 * FMath::Cos(FMath::DegreesToRadians(PLat));
	const double Dist = FMath::Sqrt(DLat * DLat + DLng * DLng);
	const double Bearing = FMath::Atan2(DLng, DLat) * 180.0 / PI; // 0=N, 90=E
	double Rel = Bearing;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		Rel = Bearing - PC->GetControlRotation().Yaw;
	}
	while (Rel > 180.0) Rel -= 360.0;
	while (Rel < -180.0) Rel += 360.0;
	const TCHAR* Arrow = TEXT("^");
	if (Rel > 45.0 && Rel <= 135.0) Arrow = TEXT(">");
	else if (Rel < -45.0 && Rel >= -135.0) Arrow = TEXT("<");
	else if (FMath::Abs(Rel) > 135.0) Arrow = TEXT("v");
	NavLabel->SetText(FText::FromString(FString::Printf(TEXT("%s %s: %.0fm"), Arrow, *NavName, Dist)));
	NavLabel->SetVisibility(ESlateVisibility::Visible);
	if (Dist < 15.0)
	{
		ShowToast(FString::Printf(TEXT("Arrivato: %s"), *NavName));
		bHasNavTarget = false;
		NavLabel->SetVisibility(ESlateVisibility::Collapsed);
	}
}

// ══════════════════════════════════════════════════════════════════════════
// Sistema universale di interazione: menu contestuale, pannelli, bisogni
// ══════════════════════════════════════════════════════════════════════════

void UHuntixHUDWidget::BuildFocusEntries(TArray<FMenuEntry>& Out)
{
	AHuntixCharacter* C = GetHuntixCharacter();
	if (!C) return;
	const TArray<FInteractAction> Actions = C->GetFocusActions();
	// Cattura l'oggetto: se la camera si muove mentre il menu e' aperto,
	// l'azione deve comunque agire sull'oggetto toccato.
	const TWeakObjectPtr<AActor> Target = C->GetFocusTarget();
	for (const FInteractAction& A : Actions)
	{
		if (!A.bEnabled) continue;
		// Niente emoji: il font Slate di bordo non le garantisce su tutti i
		// device e i "quadratini" sarebbero peggio di un'etichetta pulita.
		FString Label = A.Label;
		if (A.bPrimary) Label += TEXT("  (principale)");
		const FString ActionId = A.Id;
		Out.Add({Label, [this, ActionId, Target]() {
			UHuntixHUDWidget* Self = const_cast<UHuntixHUDWidget*>(this);
			Self->SetFocusMenuOpen(false);
			if (AHuntixCharacter* CC = Self->GetHuntixCharacter())
			{
				CC->ExecuteActionOnActor(Target.Get(), ActionId);
			}
		}});
	}
	Out.Add({TEXT("CHIUDI"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetFocusMenuOpen(false);
	}});
}

void UHuntixHUDWidget::RebuildFocusList()
{
	if (!FocusList) return;
	FocusList->ClearChildren();
	ActionProxies.Reset();
	TArray<FMenuEntry> Entries;
	BuildFocusEntries(Entries);
	for (const FMenuEntry& E : Entries) AddFocusRow(E);
	if (Entries.Num() == 0 && FocusList->GetChildrenCount() == 0)
	{
		SetFocusMenuOpen(false);
	}
}

void UHuntixHUDWidget::SetFocusMenuOpen(bool bOpen)
{
	bFocusMenuOpen = bOpen;
	if (FocusPanel)
	{
		FocusPanel->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (bOpen)
	{
		AHuntixCharacter* C = GetHuntixCharacter();
		if (FocusTitleText)
		{
			const FString Name = C ? C->GetFocusName() : FString();
			FocusTitleText->SetText(FText::FromString(Name.IsEmpty() ? TEXT("Oggetto") : Name));
		}
	}
}

void UHuntixHUDWidget::AddFocusRow(const FMenuEntry& Entry)
{
	if (!FocusList) return;
	UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	FButtonStyle Style = Btn->GetStyle();
	FSlateBrush Brush;
	Brush.TintColor = FSlateColor(FLinearColor(0.20f, 0.45f, 0.58f, 1.f));
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(6.f, 6.f, 6.f, 6.f);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Style.SetNormal(Brush);
	FSlateBrush Hov = Brush;
	Hov.TintColor = FSlateColor(FLinearColor(0.27f, 0.54f, 0.68f, 1.f));
	Style.SetHovered(Hov);
	Btn->SetStyle(Style);

	UHuntixMenuActionProxy* Proxy = NewObject<UHuntixMenuActionProxy>(this);
	Proxy->Action = Entry.Action;
	ActionProxies.Add(Proxy);
	Btn->OnClicked.AddDynamic(Proxy, &UHuntixMenuActionProxy::HandleClick);

	UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Txt->SetText(FText::FromString(Entry.Label));
	Txt->SetFont(HudFont(22));
	Txt->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Txt->SetJustification(ETextJustify::Left);
	Btn->AddChild(Txt);

	UVerticalBoxSlot* Slot = FocusList->AddChildToVerticalBox(Btn);
	Slot->SetPadding(FMargin(2.f, 3.f, 2.f, 3.f));
	Slot->SetHorizontalAlignment(HAlign_Fill);
}

void UHuntixHUDWidget::OpenInfoPanel(const FString& Title, const FString& Body)
{
	if (!InfoPanel) return;
	bKeypadMode = false;
	KeypadBuffer.Reset();
	if (InfoTitleText) InfoTitleText->SetText(FText::FromString(Title));
	if (InfoBodyText)
	{
		InfoBodyText->SetText(FText::FromString(Body));
		InfoBodyText->SetVisibility(ESlateVisibility::Visible);
	}
	if (KeypadEntryText)
	{
		KeypadEntryText->SetText(FText::GetEmpty());
		KeypadEntryText->SetVisibility(ESlateVisibility::Collapsed);
	}
	InfoPanel->SetVisibility(ESlateVisibility::Visible);
}

void UHuntixHUDWidget::OpenKeypadPanel(const FString& Title, const FString& Prompt)
{
	if (!InfoPanel) return;
	bKeypadMode = true;
	KeypadBuffer.Reset();
	if (InfoTitleText) InfoTitleText->SetText(FText::FromString(Title));
	if (InfoBodyText)
	{
		InfoBodyText->SetText(FText::FromString(Prompt));
		InfoBodyText->SetVisibility(ESlateVisibility::Visible);
	}
	if (KeypadEntryText)
	{
		KeypadEntryText->SetText(FText::FromString(TEXT("_")));
		KeypadEntryText->SetVisibility(ESlateVisibility::Visible);
	}

	// Ripulisce i tasti della volta precedente (il pannello e' riusato).
	for (UWidget* W : KeypadWidgets)
	{
		if (W) InfoPanel->RemoveChild(W);
	}
	KeypadWidgets.Reset();

	// Tastierino 1-9, C, 0, OK.
	const TCHAR* Rows[4][3] = {
		{TEXT("1"), TEXT("2"), TEXT("3")},
		{TEXT("4"), TEXT("5"), TEXT("6")},
		{TEXT("7"), TEXT("8"), TEXT("9")},
		{TEXT("C"), TEXT("0"), TEXT("OK")}
	};
	for (int32 R = 0; R < 4; ++R)
	{
		for (int32 Col = 0; Col < 3; ++Col)
		{
			const FString Label = Rows[R][Col];
			AddKeypadKey(Label, FVector2D((Col - 1) * 118.f, 232.f + R * 58.f));
		}
	}
	InfoPanel->SetVisibility(ESlateVisibility::Visible);
}

void UHuntixHUDWidget::AddKeypadKey(const FString& Label, const FVector2D& Pos)
{
	if (!InfoPanel) return;
	const bool bOk = Label == TEXT("OK");
	const FLinearColor Bg = bOk ? FLinearColor(0.25f, 0.60f, 0.35f, 1.f)
		: FLinearColor(0.22f, 0.24f, 0.28f, 1.f);
	UButton* Btn = AddButton(InfoPanel, TEXT("Keypad_") + Label, Label, Bg,
		Pos, FVector2D(104.f, 48.f),
		FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f),
		nullptr, 26);
	if (!Btn) return;

	UHuntixMenuActionProxy* Proxy = NewObject<UHuntixMenuActionProxy>(this);
	const FString Key = Label;
	Proxy->Action = [this, Key]() {
		UHuntixHUDWidget* Self = const_cast<UHuntixHUDWidget*>(this);
		if (Key == TEXT("C"))
		{
			Self->KeypadBuffer.Reset();
			if (Self->KeypadEntryText) Self->KeypadEntryText->SetText(FText::FromString(TEXT("_")));
		}
		else if (Key == TEXT("OK"))
		{
			Self->SubmitKeypad();
		}
		else if (Self->KeypadBuffer.Len() < 8)
		{
			Self->KeypadBuffer += Key;
			if (Self->KeypadEntryText)
			{
				Self->KeypadEntryText->SetText(FText::FromString(Self->KeypadBuffer + TEXT("_")));
			}
		}
	};
	ActionProxies.Add(Proxy);
	Btn->OnClicked.AddDynamic(Proxy, &UHuntixMenuActionProxy::HandleClick);
	KeypadWidgets.Add(Btn);
}

void UHuntixHUDWidget::SubmitKeypad()
{
	AHuntixCharacter* C = GetHuntixCharacter();
	const FString Code = KeypadBuffer;
	KeypadBuffer.Reset();
	if (InfoPanel) InfoPanel->SetVisibility(ESlateVisibility::Collapsed);
	bKeypadMode = false;
	if (C && !Code.IsEmpty()) C->SubmitPanelCode(Code);
}

void UHuntixHUDWidget::OnPanelClose()
{
	if (InfoPanel) InfoPanel->SetVisibility(ESlateVisibility::Collapsed);
	bKeypadMode = false;
	KeypadBuffer.Reset();
}

void UHuntixHUDWidget::UpdateNeedsLabel()
{
	if (!NeedsText) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastNeedsUpdateTime < 1.0) return;
	LastNeedsUpdateTime = Now;
	AHuntixCharacter* C = GetHuntixCharacter();
	if (!C)
	{
		NeedsText->SetText(FText::GetEmpty());
		return;
	}
	const FString Text = FString::Printf(TEXT("Fame %.0f   Sete %.0f   Energia %.0f   Igiene %.0f"),
		C->GetNeed(TEXT("hunger")), C->GetNeed(TEXT("thirst")),
		C->GetNeed(TEXT("energy")), C->GetNeed(TEXT("hygiene")));
	NeedsText->SetText(FText::FromString(Text));
}

void UHuntixHUDWidget::HandlePendingMessage(const FString& Msg)
{
	if (Msg.StartsWith(TEXT("@panel:")))
	{
		const FString Rest = Msg.Mid(7);
		FString Title = Rest;
		FString Body;
		if (Rest.Split(TEXT("|"), &Title, &Body))
		{
			OpenInfoPanel(Title, Body);
		}
		else
		{
			OpenInfoPanel(TEXT("Info"), Rest);
		}
		return;
	}
	if (Msg.StartsWith(TEXT("@keypad:")))
	{
		const FString Rest = Msg.Mid(8);
		FString Title = Rest;
		FString Body;
		if (Rest.Split(TEXT("|"), &Title, &Body))
		{
			OpenKeypadPanel(Title, Body);
		}
		else
		{
			OpenKeypadPanel(TEXT("Codice"), Rest);
		}
		return;
	}
	if (Msg == TEXT("@wardrobe:open"))
	{
		OpenWardrobe();
		return;
	}
	ShowToast(Msg);
}

// ── Guardaroba 3D (avatar modulare, stile Sims) ─────────────────────────────

namespace
{
	struct FWardrobeCategory
	{
		const TCHAR* Label;
		int32 Slot; // -1 = Personaggi (speciale)
		const TCHAR* FolderOverride; // nullptr = usa slot folder
	};

	static const FWardrobeCategory GWardrobeCats[] = {
		{ TEXT("Personaggi"),   -1, nullptr },
		{ TEXT("Acconciature"), (int32)EHuntixAvatarSlot::Hair,      nullptr },
		{ TEXT("Barba"),        (int32)EHuntixAvatarSlot::Beard,     nullptr },
		{ TEXT("Magliette"),    (int32)EHuntixAvatarSlot::Top,       nullptr },
		{ TEXT("Felpe"),        (int32)EHuntixAvatarSlot::Hoodie,    nullptr },
		{ TEXT("Giacche"),      (int32)EHuntixAvatarSlot::Jacket,    nullptr },
		{ TEXT("Pantaloni"),    (int32)EHuntixAvatarSlot::Pants,     nullptr },
		{ TEXT("Scarpe"),       (int32)EHuntixAvatarSlot::Shoes,     nullptr },
		{ TEXT("Cappelli"),     (int32)EHuntixAvatarSlot::Hat,       nullptr },
		{ TEXT("Occhiali"),     (int32)EHuntixAvatarSlot::Glasses,   nullptr },
		{ TEXT("Accessori"),    (int32)EHuntixAvatarSlot::Accessory, nullptr },
	};
	static const int32 GWardrobeCatCount = UE_ARRAY_COUNT(GWardrobeCats);
}

void UHuntixHUDWidget::BuildWardrobePanel()
{
	if (WardrobePanel || !RootCanvas) return;

	// Contenitore root (trasparente, lascia vedere il personaggio al centro)
	WardrobePanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("WardrobeRoot"));
	RootCanvas->AddChildToCanvas(WardrobePanel);
	if (UCanvasPanelSlot* RS = Cast<UCanvasPanelSlot>(WardrobePanel->Slot))
	{
		RS->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		RS->SetOffsets(FMargin(0.f));
	}
	WardrobePanel->SetVisibility(ESlateVisibility::Collapsed);

	// Pannello sinistro (categorie) - stile pulito
	WardrobeLeftPanel = AddPanel(WardrobePanel, TEXT("WardrobeLeft"),
		FVector2D(20.f, 20.f), FVector2D(320.f, -40.f),
		FAnchors(0.f, 0.f, 0.f, 1.f), FVector2D(0.f, 0.f),
		FLinearColor(0.06f, 0.07f, 0.10f, 0.94f), true);
	if (UCanvasPanelSlot* LS = Cast<UCanvasPanelSlot>(WardrobeLeftPanel->Slot))
	{
		LS->SetAnchors(FAnchors(0.f, 0.f, 0.f, 1.f));
		LS->SetOffsets(FMargin(20.f, 20.f, 320.f, -40.f));
	}

	WardrobeTitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("WardrobeTitle"));
	WardrobeTitleText->SetText(FText::FromString(TEXT("GUARDAROBA")));
	WardrobeTitleText->SetFont(HudFont(34));
	WardrobeTitleText->SetColorAndOpacity(FSlateColor(FLinearColor(0.98f, 0.93f, 0.78f, 1.f)));
	{ UCanvasPanelSlot* S = WardrobeLeftPanel->AddChildToCanvas(WardrobeTitleText); SetupCanvasSlot(S, FVector2D(20.f, 16.f), FVector2D(280.f, 42.f), FAnchors(0.f,0.f), FVector2D(0.f,0.f)); }

	UTextBlock* Sub = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("WardrobeSub"));
	Sub->SetText(FText::FromString(TEXT("Personalizza Remy")));
	Sub->SetFont(HudFont(18));
	Sub->SetColorAndOpacity(FSlateColor(FLinearColor(0.75f,0.80f,0.88f,1.f)));
	{ UCanvasPanelSlot* S = WardrobeLeftPanel->AddChildToCanvas(Sub); SetupCanvasSlot(S, FVector2D(20.f, 56.f), FVector2D(280.f, 24.f), FAnchors(0.f,0.f), FVector2D(0.f,0.f)); }

	UScrollBox* SlotScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("WardrobeSlotScroll"));
	{ UCanvasPanelSlot* S = WardrobeLeftPanel->AddChildToCanvas(SlotScroll); SetupCanvasSlot(S, FVector2D(14.f, 96.f), FVector2D(292.f, -170.f), FAnchors(0.f,0.f,0.f,1.f), FVector2D(0.f,0.f)); S->SetOffsets(FMargin(14.f,96.f,292.f,-170.f)); }
	WardrobeSlotList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("WardrobeSlotList"));
	SlotScroll->AddChild(WardrobeSlotList);

	// Pulsanti sotto lista categorie
	{ UButton* B = AddButton(WardrobeLeftPanel, TEXT("BtnWardrobeBack"), TEXT("INDIETRO"), FLinearColor(0.30f,0.20f,0.20f,1.f), FVector2D(14.f, -60.f), FVector2D(136.f, 46.f), FAnchors(0.f,1.f,0.f,1.f), FVector2D(0.f,1.f), nullptr, 20); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnWardrobeBack); }
	{ UButton* B = AddButton(WardrobeLeftPanel, TEXT("BtnWardrobeConfirm"), TEXT("CONFERMA"), FLinearColor(0.18f,0.45f,0.28f,1.f), FVector2D(160.f, -60.f), FVector2D(146.f, 46.f), FAnchors(0.f,1.f,0.f,1.f), FVector2D(0.f,1.f), nullptr, 20); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnWardrobeSave); }

	// Pannello destro (capi / colori / anteprima selezione)
	WardrobeRightPanel = AddPanel(WardrobePanel, TEXT("WardrobeRight"),
		FVector2D(-20.f, 20.f), FVector2D(360.f, -40.f),
		FAnchors(1.f, 0.f, 1.f, 1.f), FVector2D(1.f, 0.f),
		FLinearColor(0.06f, 0.07f, 0.10f, 0.94f), true);
	if (UCanvasPanelSlot* R = Cast<UCanvasPanelSlot>(WardrobeRightPanel->Slot))
	{
		R->SetAnchors(FAnchors(1.f, 0.f, 1.f, 1.f));
		R->SetOffsets(FMargin(-380.f, 20.f, 360.f, -40.f));
		R->SetAlignment(FVector2D(0.f,0.f));
	}

	WardrobeStatusText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("WardrobeStatus"));
	WardrobeStatusText->SetText(FText::FromString(TEXT("Scegli una categoria")));
	WardrobeStatusText->SetFont(HudFont(20));
	WardrobeStatusText->SetAutoWrapText(true);
	WardrobeStatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.90f,0.93f,0.97f,1.f)));
	{ UCanvasPanelSlot* S = WardrobeRightPanel->AddChildToCanvas(WardrobeStatusText); SetupCanvasSlot(S, FVector2D(16.f, 16.f), FVector2D(328.f, 52.f), FAnchors(0.f,0.f), FVector2D(0.f,0.f)); }

	UScrollBox* ItemScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("WardrobeItemScroll"));
	{ UCanvasPanelSlot* S = WardrobeRightPanel->AddChildToCanvas(ItemScroll); SetupCanvasSlot(S, FVector2D(14.f, 76.f), FVector2D(332.f, -90.f), FAnchors(0.f,0.f,0.f,1.f), FVector2D(0.f,0.f)); S->SetOffsets(FMargin(14.f,76.f,332.f,-90.f)); }
	WardrobeItemList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("WardrobeItemList"));
	ItemScroll->AddChild(WardrobeItemList);

	// Barra rotazione in basso al centro (sopra il bordo)
	{ UButton* B = AddButton(WardrobePanel, TEXT("BtnWardrobeRotL"), TEXT("< RUOTA"), FLinearColor(0.20f,0.22f,0.28f,0.95f), FVector2D(-130.f, -30.f), FVector2D(120.f, 48.f), FAnchors(0.5f,1.f,0.5f,1.f), FVector2D(0.5f,1.f), nullptr, 20); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnWardrobeRotateLeft); }
	{ UButton* B = AddButton(WardrobePanel, TEXT("BtnWardrobeRotR"), TEXT("RUOTA >"), FLinearColor(0.20f,0.22f,0.28f,0.95f), FVector2D(130.f, -30.f), FVector2D(120.f, 48.f), FAnchors(0.5f,1.f,0.5f,1.f), FVector2D(0.5f,1.f), nullptr, 20); B->OnClicked.AddDynamic(this, &UHuntixHUDWidget::OnWardrobeRotateRight); }
}

static FString WardrobeSnapshotPath()
{
	return FPaths::ProjectSavedDir() / TEXT("Avatar") / TEXT("outfit.json");
}

void UHuntixHUDWidget::OpenWardrobe()
{
	BuildWardrobePanel();
	if (!WardrobePanel) return;
	bWardrobeOpen = true;
	// snapshot outfit corrente (su disco = ultimo confermato) per "INDIETRO"
	WardrobeSnapshotJson.Reset();
	FFileHelper::LoadFileToString(WardrobeSnapshotJson, *WardrobeSnapshotPath());
	WardrobeSelectedCategory = 0;
	WardrobePanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (WardrobeLeftPanel) WardrobeLeftPanel->SetVisibility(ESlateVisibility::Visible);
	if (WardrobeRightPanel) WardrobeRightPanel->SetVisibility(ESlateVisibility::Visible);
	SetHamburgerOpen(false);
	SetActionOpen(false);
	RefreshWardrobeSlots();
	RefreshWardrobeItems();
	if (AHuntixCharacter* C = Cast<AHuntixCharacter>(GetOwningPlayerPawn()))
	{
		C->SetWardrobePreviewMode(true);
	}
	ShowToast(TEXT("Guardaroba: personalizza Remy"));
}

void UHuntixHUDWidget::CloseWardrobe(bool bSave)
{
	AHuntixCharacter* C = Cast<AHuntixCharacter>(GetOwningPlayerPawn());
	UHuntixAvatarComponent* Av = C ? C->GetAvatar() : nullptr;
	if (bSave)
	{
		if (Av) { Av->SaveOutfit(); }
	}
	else
	{
		// INDIETRO: ripristina l'ultimo outfit salvato (non perdere quello precedente)
		if (Av)
		{
			if (!WardrobeSnapshotJson.IsEmpty())
			{
				// ripristina snapshot su disco e ricarica
				IFileManager::Get().MakeDirectory(*FPaths::GetPath(WardrobeSnapshotPath()), true);
				FFileHelper::SaveStringToFile(WardrobeSnapshotJson, *WardrobeSnapshotPath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
				Av->LoadOutfit();
			}
			else
			{
				// nessun outfit salvato prima: svuota anteprima
				for (uint8 i = 0; i < static_cast<uint8>(EHuntixAvatarSlot::Count); ++i)
				{
					Av->ClearSlot(static_cast<EHuntixAvatarSlot>(i));
					Av->ClearSlotTint(static_cast<EHuntixAvatarSlot>(i));
				}
			}
		}
	}
	if (C) { C->SetWardrobePreviewMode(false); }
	bWardrobeOpen = false;
	if (WardrobePanel) WardrobePanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UHuntixHUDWidget::OnWardrobeClose() { CloseWardrobe(false); }
void UHuntixHUDWidget::OnWardrobeBack()
{
	CloseWardrobe(false);
	ShowToast(TEXT("Modifiche annullate (outfit precedente mantenuto)"));
}
void UHuntixHUDWidget::OnWardrobeSave()
{
	CloseWardrobe(true);
	ShowToast(TEXT("Outfit confermato e salvato"));
}

void UHuntixHUDWidget::OnWardrobeRotateLeft()
{
	if (AHuntixCharacter* C = Cast<AHuntixCharacter>(GetOwningPlayerPawn())) C->AddWardrobePreviewYaw(-30.f);
}
void UHuntixHUDWidget::OnWardrobeRotateRight()
{
	if (AHuntixCharacter* C = Cast<AHuntixCharacter>(GetOwningPlayerPawn())) C->AddWardrobePreviewYaw(30.f);
}

void UHuntixHUDWidget::OnWardrobeSlotClicked() {}
void UHuntixHUDWidget::OnWardrobeItemClicked() {}
void UHuntixHUDWidget::OnWardrobeColorClicked() {}

void UHuntixHUDWidget::RefreshWardrobeSlots()
{
	if (!WardrobeSlotList) return;
	WardrobeSlotList->ClearChildren();
	for (int32 i = 0; i < GWardrobeCatCount; ++i)
	{
		const FWardrobeCategory& Cat = GWardrobeCats[i];
		const bool bSel = (i == WardrobeSelectedCategory);
		UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(*FString::Printf(TEXT("WardrobeCat_%d"), i)));
		FButtonStyle Style = Btn->GetStyle();
		FSlateBrush Brush; Brush.DrawAs = ESlateBrushDrawType::RoundedBox; Brush.OutlineSettings.CornerRadii = FVector4(10.f,10.f,10.f,10.f); Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.TintColor = FSlateColor(bSel ? FLinearColor(0.24f,0.46f,0.78f,1.f) : FLinearColor(0.14f,0.16f,0.20f,1.f));
		Style.SetNormal(Brush); Style.SetHovered(Brush); Style.SetPressed(Brush);
		Btn->SetStyle(Style);
		UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Txt->SetText(FText::FromString((bSel ? TEXT("▸  ") : TEXT("   ")) + FString(Cat.Label)));
		Txt->SetFont(HudFont(22));
		Txt->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		Btn->AddChild(Txt);
		UHuntixMenuActionProxy* Proxy = NewObject<UHuntixMenuActionProxy>(this);
		Proxy->Action = [this, i]() { WardrobeSelectedCategory = i; RefreshWardrobeSlots(); RefreshWardrobeItems(); };
		ActionProxies.Add(Proxy);
		Btn->OnClicked.AddDynamic(Proxy, &UHuntixMenuActionProxy::HandleClick);
		UVerticalBoxSlot* V = WardrobeSlotList->AddChildToVerticalBox(Btn);
		V->SetPadding(FMargin(4.f,4.f,4.f,4.f));
	}
}

static UButton* MakeWardrobeCard(UWidgetTree* Tree, UObject* Owner, TArray<TObjectPtr<UHuntixMenuActionProxy>>& Proxies,
	const FString& Name, const FString& Label, const FLinearColor& Tint, const TFunction<void()>& OnClick)
{
	UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), FName(*Name));
	FButtonStyle Style = Btn->GetStyle();
	FSlateBrush Brush; Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(10.f,10.f,10.f,10.f); Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Brush.TintColor = FSlateColor(Tint);
	Style.SetNormal(Brush);
	FSlateBrush H = Brush; H.TintColor = FSlateColor(Tint + FLinearColor(0.08f,0.08f,0.08f,0.f));
	Style.SetHovered(H); Style.SetPressed(Brush);
	Btn->SetStyle(Style);
	UTextBlock* Txt = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Txt->SetText(FText::FromString(Label));
	Txt->SetFont(HudFont(20));
	Txt->SetAutoWrapText(true);
	Txt->SetJustification(ETextJustify::Center);
	Txt->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Btn->AddChild(Txt);
	UHuntixMenuActionProxy* Proxy = NewObject<UHuntixMenuActionProxy>(Owner);
	Proxy->Action = OnClick;
	Proxies.Add(Proxy);
	Btn->OnClicked.AddDynamic(Proxy, &UHuntixMenuActionProxy::HandleClick);
	return Btn;
}

void UHuntixHUDWidget::RefreshWardrobeItems()
{
	if (!WardrobeItemList) return;
	WardrobeItemList->ClearChildren();
	AHuntixCharacter* C = Cast<AHuntixCharacter>(GetOwningPlayerPawn());
	UHuntixAvatarComponent* Av = C ? C->GetAvatar() : nullptr;
	const int32 CatIdx = FMath::Clamp(WardrobeSelectedCategory, 0, GWardrobeCatCount - 1);
	const FWardrobeCategory& Cat = GWardrobeCats[CatIdx];

	if (Cat.Slot < 0)
	{
		// Personaggi
		if (WardrobeStatusText) WardrobeStatusText->SetText(FText::FromString(TEXT("Personaggio attivo")));
		WardrobeItemList->AddChildToVerticalBox(MakeWardrobeCard(WidgetTree, this, ActionProxies, TEXT("CharRemy"),
			TEXT("REMY\n(attivo)"), FLinearColor(0.18f,0.42f,0.30f,1.f), [this]() {
				ShowToast(TEXT("Remy è il personaggio attivo"));
			}))->SetPadding(FMargin(4,6,4,6));
		WardrobeItemList->AddChildToVerticalBox(MakeWardrobeCard(WidgetTree, this, ActionProxies, TEXT("CharMore"),
			TEXT("Altri personaggi\n(in arrivo)"), FLinearColor(0.16f,0.16f,0.18f,1.f), [this]() {
				ShowToast(TEXT("Altri personaggi: in arrivo"));
			}))->SetPadding(FMargin(4,6,4,6));
		return;
	}

	const EHuntixAvatarSlot Slot = static_cast<EHuntixAvatarSlot>(Cat.Slot);
	const FString SlotName = FString(Cat.Label);
	const FString Cur = Av ? Av->GetSlotMesh(Slot) : FString();
	if (WardrobeStatusText)
	{
		WardrobeStatusText->SetText(FText::FromString(FString::Printf(TEXT("%s\nAttuale: %s"), *SlotName,
			Cur.IsEmpty() ? TEXT("nessuno") : *FPaths::GetBaseFilename(Cur))));
	}

	// Nessuno / rimuovi
	WardrobeItemList->AddChildToVerticalBox(MakeWardrobeCard(WidgetTree, this, ActionProxies,
		FString::Printf(TEXT("WardrobeNone_%d"), CatIdx), TEXT("Nessuno\n(rimuovi)"),
		FLinearColor(0.28f,0.16f,0.16f,1.f), [this, Av, Slot]() {
			if (Av) { Av->ClearSlot(Slot); ShowToast(TEXT("Capo rimosso (anteprima)")); RefreshWardrobeItems(); }
		}))->SetPadding(FMargin(4,6,4,6));

	// Candidati reali / convenzionali (nessun asset inventato)
	const FString Base = FString::Printf(TEXT("/Game/Huntix/Characters/Remy/Modular/%s/"), *UHuntixAvatarComponent::SlotFolder(Slot));
	const TCHAR* Names[] = { TEXT("Default"), TEXT("StyleA"), TEXT("StyleB"), TEXT("StyleC") };
	for (const TCHAR* N : Names)
	{
		const FString Path = Base + N + TEXT(".") + N;
		const FString Short = FString(N);
		const bool bEquipped = (Cur == Path);
		WardrobeItemList->AddChildToVerticalBox(MakeWardrobeCard(WidgetTree, this, ActionProxies,
			FString::Printf(TEXT("WardrobeItem_%d_%s"), CatIdx, N),
			bEquipped ? (Short + TEXT("\n[indossato]")) : (Short + TEXT("\n(tocca per provare)")),
			bEquipped ? FLinearColor(0.20f,0.50f,0.34f,1.f) : FLinearColor(0.18f,0.20f,0.26f,1.f),
			[this, Av, Slot, Path, Short]() {
				if (!Av) return;
				Av->SetSlotMesh(Slot, Path);
				USkeletalMeshComponent* Comp = Av->GetSlotComponent(Slot);
				if (Comp && Comp->GetSkeletalMeshAsset())
				{
					ShowToast(FString::Printf(TEXT("Anteprima: %s"), *Short));
				}
				else
				{
					ShowToast(FString::Printf(TEXT("Asset non disponibile: %s (da importare)"), *Short));
					if (WardrobeStatusText) WardrobeStatusText->SetText(FText::FromString(
						TEXT("Asset non trovato. Importa mesh compatibile Remy in:\n") + Path));
				}
				RefreshWardrobeItems();
			}))->SetPadding(FMargin(4,6,4,6));
	}

	// Colori
	UTextBlock* ColorHdr = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	ColorHdr->SetText(FText::FromString(TEXT("COLORE CAPO")));
	ColorHdr->SetFont(HudFont(20));
	ColorHdr->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f,0.88f,0.62f,1.f)));
	WardrobeItemList->AddChildToVerticalBox(ColorHdr)->SetPadding(FMargin(6,18,6,6));

	// griglia semplice di colori (bottoni verticali compatti)
	struct FCol { const TCHAR* Name; FLinearColor C; };
	const FCol Colors[] = {
		{TEXT("Originale"), FLinearColor(0,0,0,0)},
		{TEXT("Bianco"), FLinearColor::White},
		{TEXT("Nero"), FLinearColor(0.05f,0.05f,0.05f,1.f)},
		{TEXT("Rosso"), FLinearColor(0.85f,0.15f,0.12f,1.f)},
		{TEXT("Blu"), FLinearColor(0.12f,0.28f,0.85f,1.f)},
		{TEXT("Verde"), FLinearColor(0.15f,0.6f,0.2f,1.f)},
		{TEXT("Giallo"), FLinearColor(0.95f,0.8f,0.1f,1.f)},
		{TEXT("Rosa"), FLinearColor(0.95f,0.45f,0.65f,1.f)},
		{TEXT("Arancione"), FLinearColor(0.95f,0.45f,0.1f,1.f)},
	};
	for (const FCol& Col : Colors)
	{
		const bool bOriginal = (Col.Name[0] == 'O' && Col.Name[1] == 'r');
		const FLinearColor Bg = bOriginal ? FLinearColor(0.22f,0.22f,0.22f,1.f)
			: FLinearColor(Col.C.R*0.35f, Col.C.G*0.35f, Col.C.B*0.35f, 1.f);
		WardrobeItemList->AddChildToVerticalBox(MakeWardrobeCard(WidgetTree, this, ActionProxies,
			FString::Printf(TEXT("WardrobeCol_%d_%s"), CatIdx, Col.Name),
			FString(Col.Name), Bg,
			[this, Av, Slot, Col, bOriginal]() {
				if (!Av) return;
				if (bOriginal) { Av->ClearSlotTint(Slot); ShowToast(TEXT("Colore originale")); }
				else { Av->SetSlotTint(Slot, Col.C); ShowToast(FString::Printf(TEXT("Colore: %s"), Col.Name)); }
				RefreshWardrobeItems();
			}))->SetPadding(FMargin(4,3,4,3));
	}
}
