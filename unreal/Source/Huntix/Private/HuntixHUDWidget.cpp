#include "HuntixHUDWidget.h"

#include "HuntixAndroidBridge.h"
#include "HuntixCharacter.h"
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
			TEXT("Huntix / Miacitta\n\n")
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

	return Super::RebuildWidget();
}

void UHuntixHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	TArray<FMenuEntry> Entries;
	BuildHamburgerEntries(Entries);
	for (const FMenuEntry& E : Entries) AddHamburgerRow(E);
	RebuildActionList();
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
	FHuntixAndroidBridge::SendToAndroid(TEXT("OpenBestiary"), TEXT("{}"));
	ShowToast(TEXT("Bestiario"));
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
		const_cast<UHuntixHUDWidget*>(this)->SetHamburgerOpen(false);
		const FString Json = FString::Printf(TEXT("{\"kind\":\"%s\",\"label\":\"%s\"}"), Kind, Display);
		FHuntixAndroidBridge::SendToAndroid(TEXT("NavigateToPoiKind"), Json);
		const_cast<UHuntixHUDWidget*>(this)->ShowToast(FString::Printf(TEXT("%s: destinazione richiesta"), Display));
	};
	Out.Add({TEXT("ATM / Banca (freccia)"), [Nav]() { Nav(TEXT("bank"), TEXT("ATM / Banca")); }});
	Out.Add({TEXT("Bar (freccia)"), [Nav]() { Nav(TEXT("bar"), TEXT("Bar")); }});
	Out.Add({TEXT("Officina (freccia)"), [Nav]() { Nav(TEXT("repair"), TEXT("Officina")); }});
	Out.Add({TEXT("Concessionaria (freccia)"), [Nav]() { Nav(TEXT("dealer"), TEXT("Concessionaria")); }});
	Out.Add({TEXT("Garage (freccia)"), [Nav]() { Nav(TEXT("garage"), TEXT("Garage")); }});
	Out.Add({TEXT("Ospedale (freccia)"), [Nav]() { Nav(TEXT("hospital"), TEXT("Ospedale")); }});
	Out.Add({TEXT("Scuola (freccia)"), [Nav]() { Nav(TEXT("school"), TEXT("Scuola")); }});
	Out.Add({TEXT("Note legali"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->OnLegalClicked();
	}});
	Out.Add({TEXT("Esci dal gioco"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->OnExitClicked();
	}});
}

void UHuntixHUDWidget::BuildActionEntries(TArray<FMenuEntry>& Out) const
{
	Out.Add({TEXT("SALTO"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
		if (AHuntixCharacter* C = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter()) C->Jump();
	}});
	Out.Add({TEXT("FISCHIO"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
		FHuntixAndroidBridge::SendToAndroid(TEXT("WhistleTaxi"), TEXT("{}"));
		const_cast<UHuntixHUDWidget*>(this)->ShowToast(TEXT("Fischio!"));
	}});
	Out.Add({TEXT("SPRINT"), [this]() {
		const_cast<UHuntixHUDWidget*>(this)->SetActionOpen(false);
		if (AHuntixCharacter* C = const_cast<UHuntixHUDWidget*>(this)->GetHuntixCharacter())
		{
			if (UCharacterMovementComponent* M = C->GetCharacterMovement())
			{
				const bool bFast = M->MaxWalkSpeed > 500.f;
				M->MaxWalkSpeed = bFast ? 400.f : 750.f;
				const_cast<UHuntixHUDWidget*>(this)->ShowToast(bFast ? TEXT("Sprint OFF") : TEXT("Sprint ON"));
			}
		}
	}});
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
