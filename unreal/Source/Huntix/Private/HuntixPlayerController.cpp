#include "HuntixPlayerController.h"

#include "HuntixAndroidBridge.h"
#include "HuntixCharacter.h"

#include "Input/Events.h"
#include "Input/Reply.h"
#include "Layout/Geometry.h"
#include "Widgets/Input/SVirtualJoystick.h"

#include <cmath>

namespace
{
	/**
	 * SVirtualJoystick standard + log dei punti esatti della catena touch:
	 * - OnTouchStarted: il tocco Android e' arrivato a Slate/joystick;
	 * - HandleTouch: coordinate del dito e assi normalizzati che il widget
	 *   sta per inviare come Gamepad_LeftX / Gamepad_LeftY;
	 * - OnTouchEnded: rilascio e azzeramento assi.
	 *
	 * Non cambia il comportamento del joystick: chiama sempre Super.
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
				// Il joystick Slate inverte Y quando invia Gamepad_LeftY.
				AxisY = FMath::Clamp(-Control.ThumbPosition.Y * 2.f / Control.CorrectedVisualSize.Y, -1.f, 1.f);
			}

			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Joy] ASSI touch=%d local=%.0f,%.0f axisX=%.2f axisY=%.2f -> Gamepad_LeftX/LeftY"),
				ControlIndex, LocalCoord.X, LocalCoord.Y, AxisX, AxisY));
			return bHandled;
		}

	private:
		double LastMoveLogTime = 0.0;
		double LastAxisLogTime = 0.0;
	};
}

TSharedPtr<SVirtualJoystick> AHuntixPlayerController::CreateVirtualJoystick()
{
	FHuntixAndroidBridge::Diag(TEXT("[Joy] creazione joystick virtuale strumentato"));
	return SNew(SHuntixVirtualJoystick);
}

bool AHuntixPlayerController::InputTouch(uint32 Handle, ETouchType::Type Type,
	const FVector2D& TouchLocation, float Force, FDateTime DeviceTimestamp, uint32 TouchpadIndex)
{
	// Lascia funzionare la catena input standard (Touch1, UI, ecc.).
	const bool bResult = Super::InputTouch(Handle, Type, TouchLocation, Force,
		DeviceTimestamp, TouchpadIndex);

	// Primo dito: inoltra al character la posizione reale sullo schermo.
	if (Handle == 0)
	{
		AHuntixCharacter* Character = Cast<AHuntixCharacter>(GetPawn());
		switch (Type)
		{
		case ETouchType::Began:
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Touch] begin screen=%.0f,%.0f force=%.2f"),
				TouchLocation.X, TouchLocation.Y, Force));
			if (Character) Character->TouchBeginAt(TouchLocation);
			break;
		case ETouchType::Moved:
		case ETouchType::FirstMove:
			if (Character) Character->TouchMoveAt(TouchLocation);
			break;
		case ETouchType::Ended:
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Touch] end screen=%.0f,%.0f type=%d"),
				TouchLocation.X, TouchLocation.Y, (int32)Type));
			if (Character) Character->TouchEndAt(TouchLocation);
			break;
		default:
			break;
		}
	}
	return bResult;
}
