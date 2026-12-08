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
 *
 * La locomozione usa MOVE_Flying + aggancio verticale alla quota DEM: cosi'
 * l'input viene consumato dal CharacterMovementComponent anche quando il
 * ProceduralMesh del terreno non espone un floor camminabile (mobile).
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

	/** Salto manuale: in MOVE_Flying il salto nativo del Character non si applica. */
	virtual void Jump() override;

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
	float ThirdPersonArmLength = 400.0f;

	UPROPERTY(EditAnywhere, Category = "Huntix|Camera")
	FVector FirstPersonCameraOffset = FVector(0.f, 0.f, 64.f);

	UPROPERTY(EditAnywhere, Category = "Huntix|Camera")
	FVector ThirdPersonSocketOffset = FVector(0.f, 0.f, 50.f);

	/** Distanza in cm tra i piedi e la quota DEM stimata (evita micro-penetrazioni). */
	UPROPERTY(EditAnywhere, Category = "Huntix|Pedone")
	float GroundClearance = 2.0f;

	/** Velocita' massima di caduta in cm/s (solo per il clamp verticale manuale). */
	UPROPERTY(EditAnywhere, Category = "Huntix|Pedone")
	float MaxFallSpeed = 2500.0f;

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

	/** Gravita' manuale + aggancio alla quota DEM (MOVE_Flying non la applica). */
	void UpdateVerticalMovement(float DeltaSeconds);

	/** Diagnostica una tantum: pawn/controller/CMC effettivamente usati. */
	void LogMovementAudit();

	bool bThirdPerson = false;
	uint8 CurrentAnimState = 255;
	bool bLoggedMoveInput = false;
	bool bMovementAuditLogged = false;
	bool bGrounded = false;
	// Sorgente di verita' per Z: PhysFlying azzera/attenua Velocity.Z con la
	// sua braking, quindi non possiamo usare Move->Velocity.Z come accumulatore.
	float VerticalVelocity = 0.f;
	float GroundLogCooldown = 5.f;
	float MoveDiagCooldown = 2.f;
	float LastMoveForward = 0.f;
	float LastMoveRight = 0.f;
	float LastLoggedMoveForward = 0.f;
	float LastLoggedMoveRight = 0.f;

};
