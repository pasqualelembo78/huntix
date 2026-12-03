#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "HuntixCharacter.generated.h"

class UCameraComponent;

/**
 * Pedone giocabile: cammina davvero (gravita', collisioni, capsule) e guarda
 * in prima persona. Input tastiera + joystick virtuale mobile.
 */
UCLASS()
class HUNTIX_API AHuntixCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AHuntixCharacter();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void MoveForward(float Value);
	void MoveRight(float Value);
	void Turn(float Value);
	void LookUp(float Value);

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Pedone")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, Category = "Huntix|Pedone")
	float LookSensitivity = 2.0f;
};
