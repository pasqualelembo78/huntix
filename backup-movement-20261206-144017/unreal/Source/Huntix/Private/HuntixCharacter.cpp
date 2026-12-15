#include "HuntixCharacter.h"

#include "HuntixAndroidBridge.h"
#include "HuntixGeo.h"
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
	// Movimento su terreno 3D: nessun vincolo a piano Z=0 (rompeva la quota).
	Move->bConstrainToPlane = false;
	Move->MaxStepHeight = 60.f;
	Move->SetWalkableFloorAngle(55.f);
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
	// Posiziona il pedone sulla quota terreno nota (se disponibile), altrimenti
	// lo tiene alto e lascia che la gravita' lo appoggi quando il terreno e' pronto.
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
			{
			if (UHuntixTileSubsystem* Tiles = GI->GetSubsystem<UHuntixTileSubsystem>())
			{
				const double GroundZ = Tiles->GetElevationAt(Tiles->GetRefLat(), Tiles->GetRefLng()) * 100.0;
				FVector Loc = GetActorLocation();
				const double TargetZ = GroundZ > -100000.0 ? GroundZ + 150.0 : 5000.0;
				Loc.Z = FMath::Max(Loc.Z, TargetZ);
				SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
							const UCharacterMovementComponent* Move = GetCharacterMovement();
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Character] BeginPlay aligned Z=%.0f groundZ=%.0f loc=%.0f,%.0f,%.0f mode=%d constrain=%d grav=%.2f"),
					Loc.Z, GroundZ, Loc.X, Loc.Y, Loc.Z,
					Move ? (int32)Move->MovementMode : -1,
					(Move && Move->bConstrainToPlane) ? 1 : 0,
					Move ? Move->GravityScale : -1.f));
				return;
			}
		}
	}
	FVector SafeLoc = GetActorLocation();
	SafeLoc.Z = FMath::Max(SafeLoc.Z, 5000.f);
	SetActorLocation(SafeLoc, false, nullptr, ETeleportType::TeleportPhysics);
	{
		const UCharacterMovementComponent* Move = GetCharacterMovement();
		const FVector Loc = GetActorLocation();
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Character] BeginPlay fallback Z=%.0f loc=%.0f,%.0f,%.0f mode=%d constrain=%d grav=%.2f"),
			Loc.Z, Loc.X, Loc.Y, Loc.Z,
			Move ? (int32)Move->MovementMode : -1,
			(Move && Move->bConstrainToPlane) ? 1 : 0,
			Move ? Move->GravityScale : -1.f));
	}
}

void AHuntixCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateThirdPersonAnim();

	// Ground clamp DEM: la collisione del ProceduralMesh terreno puo' non essere affidabile su mobile.
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UHuntixTileSubsystem* Tiles = GI->GetSubsystem<UHuntixTileSubsystem>())
			{
				const FVector Loc = GetActorLocation();
				double Lat = Tiles->GetRefLat();
				double Lng = Tiles->GetRefLng();
				HuntixGeo::ToGeo(Loc / 100.0, Tiles->GetRefLat(), Tiles->GetRefLng(), Lat, Lng);
				const double GroundZ = Tiles->GetElevationAt(Lat, Lng) * 100.0;
				const double MinZ = GroundZ + 100.0;
				UCharacterMovementComponent* Move = GetCharacterMovement();
				const float Vz = (Move != nullptr) ? Move->Velocity.Z : 0.f;
				const bool bJumpingUp = Vz > 150.f;
				const bool bBelowGround = Loc.Z < MinZ;
				// Pin anche quando e' appena sopra il terreno ma in Falling (collisione mesh inaffidabile su mobile):
				// senza questo oscilla Walking/Falling e il movimento risulta bloccato.
				const bool bFallingNearGround = (Move != nullptr) && Move->IsFalling() && (Loc.Z < MinZ + 220.0) && !bJumpingUp;
				if ((bBelowGround && !bJumpingUp) || bFallingNearGround)
				{
					FVector Fix = Loc;
					Fix.Z = MinZ;
					SetActorLocation(Fix, false, nullptr, ETeleportType::TeleportPhysics);
					if (Move != nullptr)
					{
						FVector V = Move->Velocity;
						if (V.Z < 0.f) { V.Z = 0.f; Move->Velocity = V; }
						// Forza Walking ogni frame: il CMC torna Falling se non trova floor fisico.
						Move->SetMovementMode(MOVE_Walking);
					}
					UndergroundLogCooldown -= DeltaSeconds;
					if (UndergroundLogCooldown <= 0.f)
					{
						UndergroundLogCooldown = 5.f;
						FHuntixAndroidBridge::Diag(FString::Printf(
							TEXT("[Character] ground-clamp pawnZ=%.0f -> %.0f groundZ=%.0f lat=%.6f lng=%.6f"),
							Loc.Z, MinZ, GroundZ, Lat, Lng));
					}
				}
				else
				{
					UndergroundLogCooldown = FMath::Max(0.f, UndergroundLogCooldown - DeltaSeconds);
				}

				// Movimento diagnostico periodico (dimostra input+spostamento).
				MoveDiagCooldown -= DeltaSeconds;
				if (MoveDiagCooldown <= 0.f)
				{
					MoveDiagCooldown = 3.f;
					const FVector V = Move ? Move->Velocity : FVector::ZeroVector;
					const float Speed2D = FVector(V.X, V.Y, 0.f).Size();
					const FVector P = GetActorLocation();
					const FVector Pending = Move ? Move->GetPendingInputVector() : FVector::ZeroVector;
					const FVector Accel = Move ? Move->GetCurrentAcceleration() : FVector::ZeroVector;
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Character] pos=%.0f,%.0f,%.0f speed2D=%.0f velZ=%.0f mode=%d grounded=%d joyFwd=%.2f joyRight=%.2f pending=%.2f,%.2f,%.2f accel=%.0f,%.0f"),
						P.X, P.Y, P.Z, Speed2D, V.Z,
						Move ? (int32)Move->MovementMode : -1,
						(Move && Move->IsMovingOnGround()) ? 1 : 0,
						LastMoveForward, LastMoveRight,
						Pending.X, Pending.Y, Pending.Z,
						Accel.X, Accel.Y));
				}
			}
		}
	}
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

void AHuntixCharacter::LogMoveAxis(const TCHAR* AxisName, float Value, float& LastLoggedValue)
{
	const bool bNowZero = FMath::IsNearlyZero(Value, 0.01f);
	const bool bWasZero = FMath::IsNearlyZero(LastLoggedValue, 0.01f);
	if ((bNowZero != bWasZero) || FMath::Abs(Value - LastLoggedValue) >= 0.25f)
	{
		LastLoggedValue = Value;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Input] RICEVUTO %s=%.2f (asse Unreal, GameThread)"), AxisName, Value));
	}
}

void AHuntixCharacter::MoveForward(float Value)
{
	const bool bWasZero = FMath::IsNearlyZero(LastMoveForward);
	LastMoveForward = Value;
	LogMoveAxis(TEXT("MoveForward"), Value, LastLoggedMoveForward);
	if (FMath::IsNearlyZero(Value)) return;
	const FRotator Yaw(0.f, Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw, 0.f);
	const FVector Forward = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X);
	if (!bLoggedMoveInput || bWasZero)
	{
		bLoggedMoveInput = true;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Input] APPLY AddMovementInput MoveForward=%.2f dir=%.2f,%.2f,%.2f"),
			Value, Forward.X, Forward.Y, Forward.Z));
	}
	AddMovementInput(Forward, Value);
}

void AHuntixCharacter::MoveRight(float Value)
{
	const bool bWasZero = FMath::IsNearlyZero(LastMoveRight);
	LastMoveRight = Value;
	LogMoveAxis(TEXT("MoveRight"), Value, LastLoggedMoveRight);
	if (FMath::IsNearlyZero(Value)) return;
	const FRotator Yaw(0.f, Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw, 0.f);
	const FVector Right = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
	if (!bLoggedMoveInput || bWasZero)
	{
		bLoggedMoveInput = true;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Input] APPLY AddMovementInput MoveRight=%.2f dir=%.2f,%.2f,%.2f"),
			Value, Right.X, Right.Y, Right.Z));
	}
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
