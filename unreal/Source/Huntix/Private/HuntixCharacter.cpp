#include "HuntixCharacter.h"

#include "HuntixAndroidBridge.h"
#include "HuntixTileSubsystem.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/ConstructorHelpers.h"

AHuntixCharacter::AHuntixCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	Move->bUseControllerDesiredRotation = false;
	Move->MaxWalkSpeed = 400.f;
	Move->MaxWalkSpeedCrouched = 200.f;
	Move->JumpZVelocity = 460.f;
	Move->AirControl = 0.2f;
	Move->GravityScale = 1.f;
	Move->SetWalkableFloorAngle(50.f);
	Move->BrakingDecelerationWalking = 2048.f;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetCapsuleComponent());
	CameraBoom->TargetArmLength = 0.f;
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bInheritPitch = true;
	CameraBoom->bInheritYaw = true;
	CameraBoom->bInheritRoll = false;
	CameraBoom->bDoCollisionTest = true;
	CameraBoom->ProbeSize = 10.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
	Camera->FieldOfView = 95.f;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> RemyMesh(TEXT("/Game/Huntix/Characters/Remy/Remy.Remy"));
	if (RemyMesh.Succeeded() && GetMesh())
	{
		GetMesh()->SetSkeletalMesh(RemyMesh.Object);
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -88.f));
		GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		GetMesh()->SetOwnerNoSee(true);
		GetMesh()->SetVisibility(true, true);
	}

	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Idle_mixamo_com.Idle_mixamo_com"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Walk_mixamo_com.Walk_mixamo_com"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> RunObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Run_mixamo_com.Run_mixamo_com"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> JumpObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Jump_mixamo_com.Jump_mixamo_com"));
	if (IdleObj.Succeeded()) IdleAnim = IdleObj.Object;
	if (WalkObj.Succeeded()) WalkAnim = WalkObj.Object;
	if (RunObj.Succeeded()) RunAnim = RunObj.Object;
	if (JumpObj.Succeeded()) JumpAnim = JumpObj.Object;
}

void AHuntixCharacter::BeginPlay()
{
	Super::BeginPlay();
	ApplyCameraMode();
	if (GetMesh())
	{
		GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		if (IdleAnim)
		{
			GetMesh()->PlayAnimation(IdleAnim, true);
			CurrentAnimState = 0;
		}
	}
	FHuntixAndroidBridge::Diag(TEXT("[Character] BeginPlay"));
}

void AHuntixCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateThirdPersonAnim();
}

void AHuntixCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	PlayerInputComponent->BindAxis(
		TEXT("MoveForward"), this, &AHuntixCharacter::MoveForward);
	PlayerInputComponent->BindAxis(
		TEXT("MoveRight"), this, &AHuntixCharacter::MoveRight);
	PlayerInputComponent->BindAxis(
		TEXT("Turn"), this, &AHuntixCharacter::Turn);
	PlayerInputComponent->BindAxis(
		TEXT("LookUp"), this, &AHuntixCharacter::LookUp);
}

void AHuntixCharacter::ToggleCameraMode()
{
	SetThirdPerson(!bThirdPerson);
}

void AHuntixCharacter::SetThirdPerson(bool bEnable)
{
	bThirdPerson = bEnable;
	ApplyCameraMode();
	FHuntixAndroidBridge::SendToAndroid(TEXT("CameraModeChanged"),
		bThirdPerson ? TEXT("{\"mode\":\"third\"}") : TEXT("{\"mode\":\"first\"}"));
}

void AHuntixCharacter::ApplyCameraMode()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bThirdPerson)
	{
		bUseControllerRotationYaw = false;
		if (Move)
		{
			Move->bOrientRotationToMovement = true;
			Move->RotationRate = FRotator(0.f, 540.f, 0.f);
		}
		CameraBoom->TargetArmLength = ThirdPersonArmLength;
		CameraBoom->SocketOffset = ThirdPersonSocketOffset;
		CameraBoom->bEnableCameraLag = true;
		CameraBoom->CameraLagSpeed = 12.f;
	}
	else
	{
		bUseControllerRotationYaw = true;
		if (Move)
		{
			Move->bOrientRotationToMovement = false;
		}
		CameraBoom->TargetArmLength = 0.f;
		CameraBoom->SocketOffset = FVector::ZeroVector;
		CameraBoom->bEnableCameraLag = false;
		Camera->SetRelativeLocation(FirstPersonCameraOffset);
	}
	if (GetMesh())
	{
		GetMesh()->SetOwnerNoSee(!bThirdPerson);
	}
	CurrentAnimState = 255;
}

void AHuntixCharacter::MoveForward(float Value)
{
	if (FMath::IsNearlyZero(Value)) return;
	const FRotator Yaw(0.f, Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw, 0.f);
	const FVector Forward = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X);
	AddMovementInput(Forward, Value);
}

void AHuntixCharacter::MoveRight(float Value)
{
	if (FMath::IsNearlyZero(Value)) return;
	const FRotator Yaw(0.f, Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw, 0.f);
	const FVector Right = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
	AddMovementInput(Right, Value);
}

void AHuntixCharacter::Turn(float Value)
{
	AddControllerYawInput(Value * LookSensitivity);
}

void AHuntixCharacter::LookUp(float Value)
{
	AddControllerPitchInput(Value * LookSensitivity);
}


void AHuntixCharacter::UpdateThirdPersonAnim()
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!MeshComp || !Move) return;

	uint8 Desired = 0;
	UAnimSequence* DesiredAnim = IdleAnim;
	const bool bFalling = Move->IsFalling();
	const float Speed2D = GetVelocity().Size2D();

	if (bFalling && JumpAnim)
	{
		Desired = 3;
		DesiredAnim = JumpAnim;
	}
	else if (Speed2D > 250.f && RunAnim)
	{
		Desired = 2;
		DesiredAnim = RunAnim;
	}
	else if (Speed2D > 10.f && WalkAnim)
	{
		Desired = 1;
		DesiredAnim = WalkAnim;
	}
	else
	{
		Desired = 0;
		DesiredAnim = IdleAnim;
	}

	if (Desired == CurrentAnimState || !DesiredAnim) return;
	CurrentAnimState = Desired;
	MeshComp->PlayAnimation(DesiredAnim, true);
}
