#include "HuntixCharacter.h"

#include "HuntixAndroidBridge.h"
#include "HuntixTileSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

AHuntixCharacter::AHuntixCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	Move->MaxWalkSpeed = 400.f;
	Move->MaxWalkSpeedCrouched = 200.f;
	Move->JumpZVelocity = 460.f;
	Move->AirControl = 0.2f;
	Move->GravityScale = 1.f;
	Move->SetWalkableFloorAngle(50.f);
	Move->BrakingDecelerationWalking = 2048.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
	Camera->bUsePawnControlRotation = true;
	Camera->FieldOfView = 95.f;
}

void AHuntixCharacter::BeginPlay()
{
	Super::BeginPlay();
	FHuntixAndroidBridge::Diag(TEXT("[Character] BeginPlay"));
}

void AHuntixCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Bridge Android -> posizione continua: il throttle (3 s / 15 m) vive nel
	// tile subsystem, cosi' worldPos e diario si aggiornano senza spammare JNI.
	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World != nullptr ? World->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles != nullptr)
	{
		Tiles->NotifyPlayerMoved(GetActorLocation());
	}
}

void AHuntixCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (PlayerInputComponent == nullptr) return;

	PlayerInputComponent->BindAxis(
		TEXT("MoveForward"), this, &AHuntixCharacter::MoveForward);
	PlayerInputComponent->BindAxis(
		TEXT("MoveRight"), this, &AHuntixCharacter::MoveRight);
	PlayerInputComponent->BindAxis(
		TEXT("Turn"), this, &AHuntixCharacter::Turn);
	PlayerInputComponent->BindAxis(
		TEXT("LookUp"), this, &AHuntixCharacter::LookUp);
}

void AHuntixCharacter::MoveForward(float Value)
{
	AController* Ctrl = GetController();
	if (Ctrl == nullptr || FMath::IsNearlyZero(Value)) return;

	const FRotator YawRotation(0.f, Ctrl->GetControlRotation().Yaw, 0.f);
	const FVector Direction =
		FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	AddMovementInput(Direction, Value);
}

void AHuntixCharacter::MoveRight(float Value)
{
	AController* Ctrl = GetController();
	if (Ctrl == nullptr || FMath::IsNearlyZero(Value)) return;

	const FRotator YawRotation(0.f, Ctrl->GetControlRotation().Yaw, 0.f);
	const FVector Direction =
		FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	AddMovementInput(Direction, Value);
}

void AHuntixCharacter::Turn(float Value)
{
	AddControllerYawInput(Value * LookSensitivity);
}

void AHuntixCharacter::LookUp(float Value)
{
	AddControllerPitchInput(Value * LookSensitivity);
}
