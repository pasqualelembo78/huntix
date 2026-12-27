#include "HuntixPlayerController.h"

#include "HuntixAndroidBridge.h"
#include "HuntixCharacter.h"

#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "GameFramework/TouchInterface.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "Layout/Geometry.h"
#include "Misc/ConfigCacheIni.h"
#include "Slate/DeferredCleanupSlateBrush.h"
#include "Widgets/Input/SVirtualJoystick.h"

#include <cmath>

namespace
{
	/**
	 * Joystick virtuale strumentato (diagnostica) con supporto a 2 levette:
	 * - sinistra: movimento (Gamepad_LeftX/Y)
	 * - destra: camera (Gamepad_RightX/Y)
	 *
	 * Non cambia la logica di movimento/camera: solo inoltra gli assi UE.
	 */
	class SHuntixVirtualJoystick : public SVirtualJoystick
	{
	public:
		virtual FReply OnTouchStarted(const FGeometry& MyGeometry,
			const FPointerEvent& Event) override
		{
			const FVector2D ScreenPos = Event.GetScreenSpacePosition();
			const FReply Reply = SVirtualJoystick::OnTouchStarted(MyGeometry, Event);
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Joy] TOUCH_START finger=%d screen=%.0f,%.0f joystick=%d"),
				Event.GetPointerIndex(), ScreenPos.X, ScreenPos.Y,
				Reply.IsEventHandled() ? 1 : 0));
			return Reply;
		}

		virtual FReply OnTouchMoved(const FGeometry& MyGeometry,
			const FPointerEvent& Event) override
		{
			const FReply Reply = SVirtualJoystick::OnTouchMoved(MyGeometry, Event);
			const double Now = FPlatformTime::Seconds();
			if (Reply.IsEventHandled() && (Now - LastMoveLogTime) >= 0.2)
			{
				LastMoveLogTime = Now;
				const FVector2D ScreenPos = Event.GetScreenSpacePosition();
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Joy] TOUCH_MOVE finger=%d screen=%.0f,%.0f"),
					Event.GetPointerIndex(), ScreenPos.X, ScreenPos.Y));
			}
			return Reply;
		}

		virtual FReply OnTouchEnded(const FGeometry& MyGeometry,
			const FPointerEvent& Event) override
		{
			const FReply Reply = SVirtualJoystick::OnTouchEnded(MyGeometry, Event);
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Joy] TOUCH_END finger=%d joystick=%d (assi a zero)"),
				Event.GetPointerIndex(), Reply.IsEventHandled() ? 1 : 0));
			return Reply;
		}

	protected:
		virtual bool HandleTouch(int32 ControlIndex, const FVector2D& LocalCoord,
			const FVector2D& ScreenSize) override
		{
			const bool bHandled = SVirtualJoystick::HandleTouch(ControlIndex, LocalCoord, ScreenSize);
			if (!bHandled || !Controls.IsValidIndex(ControlIndex)) return bHandled;

			const FControlData& Control = Controls[ControlIndex];
			const double Now = FPlatformTime::Seconds();
			if ((Now - LastAxisLogTime) < 0.2 && Control.CapturedPointerIndex >= 0) return bHandled;
			LastAxisLogTime = Now;

			float AxisX = 0.f;
			float AxisY = 0.f;
			if (Control.CorrectedVisualSize.X > 1.f && Control.CorrectedVisualSize.Y > 1.f)
			{
				AxisX = FMath::Clamp(Control.ThumbPosition.X * 2.f / Control.CorrectedVisualSize.X, -1.f, 1.f);
				AxisY = FMath::Clamp(-Control.ThumbPosition.Y * 2.f / Control.CorrectedVisualSize.Y, -1.f, 1.f);
			}

			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Joy] ASSI ctrl=%d touch=%d local=%.0f,%.0f axisX=%.2f axisY=%.2f"),
				ControlIndex, Control.CapturedPointerIndex, LocalCoord.X, LocalCoord.Y, AxisX, AxisY));
			return bHandled;
		}

	private:
		double LastMoveLogTime = 0.0;
		double LastAxisLogTime = 0.0;
	};

	static void ConfigureStickControl(SVirtualJoystick::FControlInfo& Out,
		const FVector2D& Center, const FVector2D& VisualSize, const FKey& MainKey, const FKey& AltKey,
		const UTouchInterface* TouchIface)
	{
		Out.Center = Center;
		Out.VisualSize = VisualSize;
		Out.ThumbSize = VisualSize * 0.42f;
		Out.InteractionSize = FVector2D(VisualSize.X * 1.35f, VisualSize.Y * 1.35f);
		Out.InputScale = FVector2D(1.f, 1.f);
		Out.MainInputKey = MainKey;
		Out.AltInputKey = AltKey;
		Out.bTreatAsButton = false;

		// Riusa le immagini del touch interface di default (sfondo + thumb).
		if (TouchIface && TouchIface->Controls.Num() > 0)
		{
			const FTouchInputControl& Src = TouchIface->Controls[0];
			Out.Image1 = Src.Image1
				? StaticCastSharedRef<ISlateBrushSource>(FDeferredCleanupSlateBrush::CreateBrush(Src.Image1))
				: TSharedPtr<ISlateBrushSource>();
			Out.Image2 = Src.Image2
				? StaticCastSharedRef<ISlateBrushSource>(FDeferredCleanupSlateBrush::CreateBrush(Src.Image2))
				: TSharedPtr<ISlateBrushSource>();
		}
	}
}

void ConfigureDualJoysticks(const TSharedPtr<SVirtualJoystick>& Joy,
	const UTouchInterface* TouchIface)
{
	if (!Joy.IsValid()) return;

	// Parametri globali: opacità visibile ma discreta, nessun reset aggressivo,
	// attivazione immediata per risposta naturale su touch.
	Joy->SetGlobalParameters(
		0.55f,  // ActiveOpacity
		0.18f,  // InactiveOpacity
		0.6f,   // TimeUntilDeactive
		0.6f,   // TimeUntilReset
		0.0f,   // ActivationDelay (nessun ritardo: risposta immediata)
		false,  // bPreventReCenter (il centro segue il primo tocco nell'area)
		0.0f);  // StartupDelay

	// Dimensioni/posizioni in coordinate Slate normalizzate (0..1, Y verso il basso).
	// Calcoliamo il diametro dal lato corto dello schermo per avere levette
	// circolari (non ovali) sia in landscape sia in portrait su smartphone.
	FVector2D ViewportSize(2400.f, 1080.f);
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D RealSize(0.f, 0.f);
		GEngine->GameViewport->GetViewportSize(RealSize);
		if (RealSize.X > 100.f && RealSize.Y > 100.f) ViewportSize = RealSize;
	}
	const float ShortSide = FMath::Min(ViewportSize.X, ViewportSize.Y);
	const float DiameterPx = FMath::Clamp(ShortSide * 0.23f, 140.f, 250.f);
	const FVector2D StickSize(DiameterPx / ViewportSize.X, DiameterPx / ViewportSize.Y);
	const float CenterY = 1.f - (DiameterPx * 0.85f) / ViewportSize.Y;

	// Sinistra = movimento, destra = camera; area di presa generosa per il pollice.
	SVirtualJoystick::FControlInfo Left;
	ConfigureStickControl(Left, FVector2D(0.16f, CenterY), StickSize,
		EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY, TouchIface);
	Left.InteractionSize = StickSize * 1.45f;

	SVirtualJoystick::FControlInfo Right;
	ConfigureStickControl(Right, FVector2D(0.84f, CenterY), StickSize,
		EKeys::Gamepad_RightX, EKeys::Gamepad_RightY, TouchIface);
	Right.InteractionSize = StickSize * 1.45f;

	// Pulsante azione salto/vault: tondo, compatto, sopra la levetta camera.
	// SVirtualJoystick genera SpaceBar al tocco; il Character usa lo stesso
	// binding del PC/controller e decide automaticamente tra salto e traversal.
	SVirtualJoystick::FControlInfo JumpButton;
	ConfigureStickControl(JumpButton,
		FVector2D(0.86f, FMath::Clamp(CenterY - StickSize.Y * 1.35f, 0.12f, 0.72f)),
		StickSize * 0.62f, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom, TouchIface);
	JumpButton.bTreatAsButton = true;
	JumpButton.ThumbSize = JumpButton.VisualSize * 0.9f;
	JumpButton.InteractionSize = JumpButton.VisualSize * 1.55f;

	TArray<SVirtualJoystick::FControlInfo> Controls;
	Controls.Add(Left);
	Controls.Add(Right);
	Controls.Add(JumpButton);
	Joy->SetControls(Controls);
}

TSharedPtr<SVirtualJoystick> AHuntixPlayerController::CreateVirtualJoystick()
{
	FHuntixAndroidBridge::Diag(TEXT("[Joy] creazione joystick virtuale DUAL (move sx + camera dx)"));
	return SNew(SHuntixVirtualJoystick);
}

void AHuntixPlayerController::ActivateTouchInterface(UTouchInterface* NewTouchInterface)
{
	Super::ActivateTouchInterface(NewTouchInterface);

	// UTouchInterface::Activate (chiamato da Super) sovrascrive i controlli con
	// quelli dell'asset di default (una sola levetta): riponiamo qui la
	// configurazione DUAL, che e' l'unica valida per il gioco 3D.
	const UTouchInterface* TouchIface = CurrentTouchInterface != nullptr
		? CurrentTouchInterface.Get() : NewTouchInterface;
	if (!TouchIface)
	{
		TouchIface = LoadObject<UTouchInterface>(nullptr,
			TEXT("/Engine/MobileResources/HUD/DefaultVirtualJoysticks.DefaultVirtualJoysticks"));
	}
	ConfigureDualJoysticks(VirtualJoystick, TouchIface);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Joy] DUAL applicato: controls=%d"),
		VirtualJoystick.IsValid() ? 2 : 0));
}

bool AHuntixPlayerController::InputTouch(uint32 Handle, ETouchType::Type Type,
	const FVector2D& TouchLocation, float Force, FDateTime DeviceTimestamp, uint32 TouchpadIndex)
{
	// Lascia funzionare la catena input standard (Touch1, UI, ecc.).
	const bool bResult = Super::InputTouch(Handle, Type, TouchLocation, Force,
		DeviceTimestamp, TouchpadIndex);

	// Inoltra i tocchi al character per tap/interazione oggetti.
	// - Handle 0: comportamento storico (tap su oggetti/arredi).
	// - Handle >= 1: inoltrato solo per aggiornare posizione/drag detection,
	//   senza avviare nuove interazioni (evita conflitti con il secondo joystick).
	AHuntixCharacter* Character = Cast<AHuntixCharacter>(GetPawn());
	if (!Character) return bResult;

	if (Handle == 0)
	{
		switch (Type)
		{
		case ETouchType::Began:
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Touch] begin screen=%.0f,%.0f force=%.2f"),
				TouchLocation.X, TouchLocation.Y, Force));
			Character->TouchBeginAt(TouchLocation);
			break;
		case ETouchType::Moved:
			Character->TouchMoveAt(TouchLocation);
			break;
		case ETouchType::Ended:
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Touch] end screen=%.0f,%.0f type=%d"),
				TouchLocation.X, TouchLocation.Y, (int32)Type));
			Character->TouchEndAt(TouchLocation);
			break;
		default:
			break;
		}
	}
	return bResult;
}
