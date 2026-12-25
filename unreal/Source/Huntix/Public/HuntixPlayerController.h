#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "HuntixPlayerController.generated.h"

class SVirtualJoystick;

/**
 * PlayerController del gioco: usa una versione strumentata del joystick
 * virtuale Slate, cosi' i log mostrano tocco, coordinate e assi prima che
 * vengano trasformati in MoveForward/MoveRight.
 */
UCLASS()
class HUNTIX_API AHuntixPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual TSharedPtr<SVirtualJoystick> CreateVirtualJoystick() override;
	virtual void ActivateTouchInterface(UTouchInterface* NewTouchInterface) override;

	/**
	 * I tocchi Android arrivano qui (SceneViewport -> ViewportClient ->
	 * PlayerController) con la posizione schermo reale: li inoltriamo al
	 * character, perche' su mobile GetMousePosition() non e' disponibile.
	 */
	virtual bool InputTouch(uint32 Handle, ETouchType::Type Type, const FVector2D& TouchLocation,
		float Force, FDateTime DeviceTimestamp, uint32 TouchpadIndex) override;
};
