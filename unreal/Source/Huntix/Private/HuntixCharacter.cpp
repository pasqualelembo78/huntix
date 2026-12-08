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
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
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
	Move->MaxFlySpeed = 400.f;
	Move->JumpZVelocity = 460.f;
	Move->AirControl = 0.2f;
	Move->GravityScale = 1.f;
	// Movimento su terreno 3D: nessun vincolo a piano Z=0 (rompeva la quota).
	Move->bConstrainToPlane = false;
	Move->MaxStepHeight = 60.f;
	Move->SetWalkableFloorAngle(55.f);
	Move->BrakingDecelerationWalking = 2048.f;
	// Locomozione in MOVE_Flying: PhysFlying integra l'input e sposta il pawn
	// anche se il ProceduralMesh del terreno non fornisce un floor camminabile.
	// Gravita' e Z sono gestiti manualmente (UpdateVerticalMovement): la braking
	// di PhysFlying e' disattivata per non annullare la gravita', la frenata XY
	// la applichiamo noi.
	Move->BrakingDecelerationFlying = 0.f;
	// Consente al CMC di simulare anche se il possesso arriva in ritardo.
	Move->bRunPhysicsWithNoController = true;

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
		// La mesh Remy e' alta ~378 cm (origini ai piedi): la capsula e' 176 cm.
		// Senza questa scala il personaggio sembra un gigante (2.1x). 0.46 -> ~174 cm.
		GetMesh()->SetRelativeScale3D(FVector(0.46f));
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

	// Il CMC parte in MOVE_Flying: il movimento orizzontale non dipende dal
	// floor trace del terreno e quindi non puo' restare bloccato da FindFloor.
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetMovementMode(MOVE_Flying);
		Move->MaxFlySpeed = Move->MaxWalkSpeed;
		Move->BrakingDecelerationFlying = 0.f;
		Move->bRunPhysicsWithNoController = true;
	}
	bGrounded = false;
	VerticalVelocity = 0.f;

	ApplyCameraMode();
	if (GetMesh() != nullptr && GetMesh()->GetSkeletalMeshAsset() != nullptr)
	{
		const FBoxSphereBounds MeshBounds = GetMesh()->GetSkeletalMeshAsset()->GetBounds();
		const float MeshScaleZ = GetMesh()->GetRelativeScale3D().Z;
		const float CapsuleHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 2.f;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Character] mesh=%s altezzaMesh=%.0fcm scala=%.2f capsula=%.0fcm boundsExtent=(%.0f,%.0f,%.0f)"),
			*GetMesh()->GetSkeletalMeshAsset()->GetName(),
			MeshBounds.BoxExtent.Z * 2.f * MeshScaleZ,
			MeshScaleZ, CapsuleHeight,
			MeshBounds.BoxExtent.X, MeshBounds.BoxExtent.Y, MeshBounds.BoxExtent.Z));
	}
	if (GetMesh())
	{
		GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		if (IdleAnim)
		{
			GetMesh()->PlayAnimation(IdleAnim, true);
			CurrentAnimState = 0;
		}
	}
	// Posiziona il pedone sulla quota terreno nota (se disponibile).
	// Parte "a terra" (non sospeso): la gravita' manuale gestisce solo le
	// cadute reali/salti, evitando il personaggio bloccato in aria.
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UHuntixTileSubsystem* Tiles = GI->GetSubsystem<UHuntixTileSubsystem>())
			{
				const double RefLat = Tiles->GetRefLat();
				const double RefLng = Tiles->GetRefLng();
				const bool bTileReady = Tiles->IsTileLoaded(RefLat, RefLng);
				const double GroundZ = Tiles->GetElevationAt(RefLat, RefLng) * 100.0;
				FVector Loc = GetActorLocation();
				const float HalfHeight = GetCapsuleComponent()
					? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
				if (bTileReady)
				{
					Loc.Z = GroundZ + HalfHeight + GroundClearance;
					bGrounded = true;
				}
				SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
				VerticalVelocity = 0.f;
				const UCharacterMovementComponent* Move = GetCharacterMovement();
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Character] BeginPlay aligned Z=%.0f groundZ=%.0f loc=%.0f,%.0f,%.0f tileReady=%d mode=%d grav=%.2f grounded=%d"),
					Loc.Z, GroundZ, Loc.X, Loc.Y, Loc.Z,
					bTileReady ? 1 : 0,
					Move ? (int32)Move->MovementMode : -1,
					Move ? Move->GravityScale : -1.f,
					bGrounded ? 1 : 0));
				return;
			}
		}
	}
	// Fallback: nessun tile/DEM ancora. Resta in aria finche' il DEM arriva
	// (UpdateVerticalMovement lo aggancera'); niente quota fissa "in cielo".
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Loc = GetActorLocation();
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Character] BeginPlay fallback (DEM non pronto) loc=%.0f,%.0f,%.0f mode=%d grav=%.2f grounded=%d"),
		Loc.X, Loc.Y, Loc.Z,
		Move ? (int32)Move->MovementMode : -1,
		Move ? Move->GravityScale : -1.f,
		bGrounded ? 1 : 0));
}

void AHuntixCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move != nullptr)
	{
		// Se qualcosa (teleport, possesso tardivo, altro componente) rimette il
		// CMC in Walking/Falling, riportiamolo in Flying: e' la modalita' che
		// consuma l'input senza richiedere un floor camminabile.
		if (Move->MovementMode != MOVE_Flying)
		{
			Move->SetMovementMode(MOVE_Flying);
		}
		// Lo sprint dell'HUD cambia MaxWalkSpeed; in Flying il limite e' MaxFlySpeed.
		Move->MaxFlySpeed = Move->MaxWalkSpeed;
		// PhysFlying altrimenti azzera Z (braking) e l'animazione resta "jump".
		Move->BrakingDecelerationFlying = 0.f;
		Move->Velocity.Z = VerticalVelocity;
	}

	UpdateVerticalMovement(DeltaSeconds);
	UpdateThirdPersonAnim();

	// Diagnostica una tantum (pawn/controller/CMC realmente in uso).
	if (!bMovementAuditLogged)
	{
		const bool bHaveController = GetController() != nullptr;
		const bool bTimedOut = GetWorld() != nullptr && GetWorld()->GetTimeSeconds() > 3.0f;
		if (bHaveController || bTimedOut)
		{
			bMovementAuditLogged = true;
			LogMovementAudit();
		}
	}

	// Diagnostica periodica: input -> acceleration -> velocity -> posizione.
	MoveDiagCooldown -= DeltaSeconds;
	if (MoveDiagCooldown <= 0.f)
	{
		MoveDiagCooldown = 5.f;
		const FVector V = Move ? Move->Velocity : FVector::ZeroVector;
		const float Speed2D = FVector(V.X, V.Y, 0.f).Size();
		const FVector P = GetActorLocation();
		const FVector Pending = Move ? Move->GetPendingInputVector() : FVector::ZeroVector;
		const FVector Accel = Move ? Move->GetCurrentAcceleration() : FVector::ZeroVector;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Character] pos=%.0f,%.0f,%.0f speed2D=%.0f vel=%.0f,%.0f,%.0f mode=%d grounded=%d joyFwd=%.2f joyRight=%.2f pending=%.2f,%.2f,%.2f accel=%.0f,%.0f"),
			P.X, P.Y, P.Z, Speed2D, V.X, V.Y, V.Z,
			Move ? (int32)Move->MovementMode : -1,
			bGrounded ? 1 : 0,
			LastMoveForward, LastMoveRight,
			Pending.X, Pending.Y, Pending.Z,
			Accel.X, Accel.Y));
	}
}

void AHuntixCharacter::Jump()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move == nullptr || !bGrounded)
	{
		return;
	}

	// Salto manuale: MOVE_Flying non usa la fisica di salto del Character.
	bGrounded = false;
	VerticalVelocity = Move->JumpZVelocity > 0.f ? Move->JumpZVelocity : 460.f;
	Move->Velocity.Z = VerticalVelocity;
	const FVector P = GetActorLocation();
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Character] JUMP vz=%.0f pos=%.0f,%.0f,%.0f"), VerticalVelocity, P.X, P.Y, P.Z));
}

void AHuntixCharacter::UpdateVerticalMovement(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move == nullptr || DeltaSeconds <= 0.f)
	{
		return;
	}

	UWorld* World = GetWorld();
	UGameInstance* GI = World != nullptr ? World->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GI != nullptr ? GI->GetSubsystem<UHuntixTileSubsystem>() : nullptr;

	FVector Loc = GetActorLocation();
	bool bHasGround = false;
	double GroundZ = 0.0;
	double Lat = Tiles != nullptr ? Tiles->GetRefLat() : 0.0;
	double Lng = Tiles != nullptr ? Tiles->GetRefLng() : 0.0;

	if (Tiles != nullptr)
	{
		HuntixGeo::ToGeo(Loc / 100.0, Tiles->GetRefLat(), Tiles->GetRefLng(), Lat, Lng);
		// Se la tile sotto il pawn non e' caricata GetElevationAt restituisce 0:
		// non usiamola per non teletrasportare il pawn a quota zero.
		if (Tiles->IsTileLoaded(Lat, Lng))
		{
			GroundZ = Tiles->GetElevationAt(Lat, Lng) * 100.0;
			bHasGround = true;
		}
	}

	// Frenata XY manuale (BrakingDecelerationFlying e' 0 per non azzerare Z).
	const FVector Acc = Move->GetCurrentAcceleration();
	if (Acc.SizeSquared2D() < 1.f)
	{
		const float Speed2D = FVector(Move->Velocity.X, Move->Velocity.Y, 0.f).Size();
		if (Speed2D > 1.f)
		{
			const float Brake = (Move->BrakingDecelerationWalking > 0.f)
				? Move->BrakingDecelerationWalking : 2048.f;
			const float NewSpeed = FMath::Max(0.f, Speed2D - Brake * DeltaSeconds);
			const float Scale = NewSpeed / Speed2D;
			Move->Velocity.X *= Scale;
			Move->Velocity.Y *= Scale;
		}
		else
		{
			Move->Velocity.X = 0.f;
			Move->Velocity.Y = 0.f;
		}
	}

	if (!bHasGround)
	{
		// DEM non ancora disponibile: mantieni la quota e considera il pawn a
		// terra (niente gravita' nel vuoto). Il movimento orizzontale continua.
		bGrounded = true;
		VerticalVelocity = 0.f;
		Move->Velocity.Z = 0.f;
		return;
	}

	const float HalfHeight = GetCapsuleComponent() != nullptr
		? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
	float GroundCenterZ = static_cast<float>(GroundZ) + HalfHeight + GroundClearance;

	// Preferisci un pavimento fisico reale (es. pavimento della villa, che e'
	// piatto) rispetto alla quota DEM, che puo' essere inclinata/sotto il
	// pavimento dell'edificio e fare "sprofondare" il player.
	if (World != nullptr)
	{
		FCollisionQueryParams Params(FName(TEXT("HuntixGroundTrace")), false, this);
		const FVector TraceStart = Loc;
		const FVector TraceEnd = Loc - FVector(0.f, 0.f, HalfHeight + 120.f);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, Params)
			&& Hit.ImpactNormal.Z > 0.35f)
		{
			const float HitCenterZ = Hit.ImpactPoint.Z + HalfHeight + GroundClearance;
			// Usa il piano piu' alto tra DEM e pavimento fisico: evita di
			// sprofondare sotto il pavimento piatto della villa quando il DEM
			// sotto e' piu' basso.
			if (HitCenterZ > GroundCenterZ)
			{
				GroundCenterZ = HitCenterZ;
			}
		}
	}

	if (bGrounded)
	{
		// Aggancia i piedi alla quota DEM (salite/discese comprese). Il teleport
		// tocca solo Z e non passa da OnTeleported, quindi non altera il CMC.
		if (FMath::Abs(Loc.Z - GroundCenterZ) > 0.5f)
		{
			Loc.Z = GroundCenterZ;
			SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
		}
		VerticalVelocity = 0.f;
		Move->Velocity.Z = 0.f;
		// Se il terreno scende sotto i piedi (dislivello brusco), stacca.
		if (Loc.Z > GroundCenterZ + 120.f)
		{
			bGrounded = false;
		}
		GroundLogCooldown = FMath::Max(0.f, GroundLogCooldown - DeltaSeconds);
		return;
	}

	// In aria: gravita' manuale (PhysFlying non la applica). Usiamo
	// VerticalVelocity come sorgente di verita' perche' PhysFlying/CMC puo'
	// modificare Velocity.Z.
	const float GravityZ = Move->GetGravityZ();
	const float GravityAccel = GravityZ < 0.f ? -GravityZ : 980.f;
	VerticalVelocity = FMath::Max(VerticalVelocity - GravityAccel * DeltaSeconds, -MaxFallSpeed);
	Move->Velocity.Z = VerticalVelocity;

	if (VerticalVelocity <= 0.f && Loc.Z <= GroundCenterZ)
	{
		Loc.Z = GroundCenterZ;
		SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
		VerticalVelocity = 0.f;
		Move->Velocity.Z = 0.f;
		bGrounded = true;

		GroundLogCooldown = FMath::Max(0.f, GroundLogCooldown - DeltaSeconds);
		if (GroundLogCooldown <= 0.f)
		{
			GroundLogCooldown = 5.f;
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Character] atterraggio DEM pawnZ=%.0f groundZ=%.0f lat=%.6f lng=%.6f"),
				Loc.Z, GroundZ, Lat, Lng));
		}
	}
}

void AHuntixCharacter::LogMovementAudit()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	APlayerController* PC = GetWorld() != nullptr ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* OwnedPawn = PC != nullptr ? PC->GetPawn() : nullptr;
	AController* C = GetController();

	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Move] AUDIT pawn=%s controller=%s local=%d pc=%s pcPawn=%s possess=%d updComp=%s tick=%d mode=%d maxWalk=%.0f maxFly=%.0f maxAccel=%.0f runNoCtrl=%d"),
		*GetNameSafe(this),
		C != nullptr ? *C->GetName() : TEXT("null"),
		IsLocallyControlled() ? 1 : 0,
		PC != nullptr ? *PC->GetName() : TEXT("null"),
		OwnedPawn != nullptr ? *OwnedPawn->GetName() : TEXT("null"),
		(OwnedPawn == this) ? 1 : 0,
		(Move != nullptr && Move->UpdatedComponent != nullptr) ? *Move->UpdatedComponent->GetName() : TEXT("null"),
		(Move != nullptr && Move->PrimaryComponentTick.IsTickFunctionEnabled()) ? 1 : 0,
		Move != nullptr ? (int32)Move->MovementMode : -1,
		Move != nullptr ? Move->MaxWalkSpeed : -1.f,
		Move != nullptr ? Move->MaxFlySpeed : -1.f,
		Move != nullptr ? Move->MaxAcceleration : -1.f,
		(Move != nullptr && Move->bRunPhysicsWithNoController) ? 1 : 0));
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
	// In MOVE_Flying IsFalling() e' sempre false: usiamo il nostro stato verticale.
	const bool bAirborne = !bGrounded;
	const float Speed2D = GetVelocity().Size2D();

	if (bAirborne && JumpAnim)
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
