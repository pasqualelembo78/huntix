#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "HuntixCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UAnimSequence;

/**
 * Pedone giocabile: cammina davvero (gravita, collisioni, capsule) e guarda
 * in prima o terza persona. Input tastiera + joystick virtuale mobile.
 */
UCLASS()
class HUNTIX_API AHuntixCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AHuntixCharacter();

	UFUNCTION(BlueprintCallable, Category = "Huntix|Camera")
	void ToggleCameraMode();

	UFUNCTION(BlueprintCallable, Category = "Huntix|Camera")
	void SetThirdPerson(bool bEnable);

	UFUNCTION(BlueprintPure, Category = "Huntix|Camera")
	bool IsThirdPerson() const { return bThirdPerson; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void MoveForward(float Value);
	void MoveRight(float Value);
	void Turn(float Value);
	void LookUp(float Value);

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Camera")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, Category = "Huntix|Pedone")
	float LookSensitivity = 2.0f;

	UPROPERTY(EditAnywhere, Category = "Huntix|Camera")
	float ThirdPersonArmLength = 320.0f;

	UPROPERTY(EditAnywhere, Category = "Huntix|Camera")
	FVector FirstPersonCameraOffset = FVector(0.f, 0.f, 64.f);

	UPROPERTY(EditAnywhere, Category = "Huntix|Camera")
	FVector ThirdPersonSocketOffset = FVector(0.f, 0.f, 40.f);

	void UpdateThirdPersonAnim();

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdleAnim;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> WalkAnim;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> RunAnim;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> JumpAnim;

private:
	void ApplyCameraMode();
	void LogMoveAxis(const TCHAR* AxisName, float Value, float& LastLoggedValue);

	bool bThirdPerson = false;
	uint8 CurrentAnimState = 255;
	bool bLoggedMoveInput = false;
	float UndergroundLogCooldown = 3.f;
	float MoveDiagCooldown = 2.f;
	float LastMoveForward = 0.f;
	float LastMoveRight = 0.f;
	float LastLoggedMoveForward = 0.f;
	float LastLoggedMoveRight = 0.f;

};
