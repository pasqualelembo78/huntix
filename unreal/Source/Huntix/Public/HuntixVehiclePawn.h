#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Engine/StaticMesh.h"
#include "HuntixVehiclePawn.generated.h"

class UStaticMeshComponent;
class USpringArmComponent;
class UCameraComponent;

UCLASS()
class HUNTIX_API AHuntixVehiclePawn : public APawn
{
	GENERATED_BODY()

public:
	AHuntixVehiclePawn();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void SetVehicleVariant(int32 Variant);
	bool EnterFromPlayer();
	void SetThrottle(float Value);
	void SetSteer(float Value);
	void SetBrake(float Value);
	void ExitToPlayer();

	FVector GetStoredPlayerLocation() const { return StoredPlayerLocation; }
	int32 GetVariant() const { return VehicleVariant; }

private:
	void MoveForward(float Value);
	void MoveRight(float Value);
	void BrakePressed(float Value);
	void ExitVehicle();

	UPROPERTY(VisibleAnywhere, Category="Huntix|Veicolo")
	UStaticMeshComponent* Body;

	UPROPERTY(VisibleAnywhere, Category="Huntix|Veicolo")
	USpringArmComponent* CameraBoom;

	UPROPERTY(VisibleAnywhere, Category="Huntix|Veicolo")
	UCameraComponent* FollowCamera;

	// Mesh caricati una sola volta nel costruttore: FObjectFinder non e' lecito
	// a runtime (UE_CLOG Fatal "FObjectFinders can't be used outside of constructors").
	UPROPERTY()
	TObjectPtr<UStaticMesh> VariantMeshes[3];

	float ThrottleInput = 0.f;
	float SteerInput = 0.f;
	float BrakeInput = 0.f;
	float CurrentSpeedCmS = 0.f;
	float CurrentYaw = 0.f;
	int32 VehicleVariant = 0;
	bool bMounted = false;
	FVector StoredPlayerLocation = FVector::ZeroVector;
	float StateSendAccumulator = 0.f;
};
