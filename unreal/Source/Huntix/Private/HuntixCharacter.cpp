#include "HuntixCharacter.h"

#include "HuntixAndroidBridge.h"
#include "HuntixAnimRegistry.h"
#include "Animation/AnimInstance.h"
#include "UObject/UnrealType.h"
#include "HuntixGeo.h"
#include "HuntixInteractable.h"
#include "HuntixInteractableActor.h"
#include "HuntixInteractionSubsystem.h"
#include "HuntixStarterHouse.h"
#include "HuntixNeedsComponent.h"
#include "HuntixAvatarComponent.h"
#include "HuntixPropActor.h"
#include "HuntixTileSubsystem.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/AnimEnums.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FrameRate.h"
#include "CollisionShape.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/**
	 * AddControllerYawInput/PitchInput moltiplicano il valore per gli scale
	 * legacy di configurazione (InputYawScale=2.5, InputPitchScale=-2.5 con
	 * bEnableLegacyInputScales=True). Dividiamo per il modulo di tale scala
	 * affinche' LookYawRate/LookPitchRate esprimano gradi/sec reali, senza
	 * alterare il segno (e quindi la direzione) dello sguardo corrente.
	 */
	static float GetLegacyLookScaleDivisor(const AController* ForController, bool bPitch)
	{
		const APlayerController* LookPC = Cast<APlayerController>(ForController);
		if (!LookPC) return 1.f;
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		const float Scale = bPitch ? LookPC->GetDeprecatedInputPitchScale()
		                           : LookPC->GetDeprecatedInputYawScale();
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
		return FMath::Max(FMath::Abs(Scale), 0.001f);
	}

	/**
	 * Diagnostica temporanea POSITION-JUMP (sola lettura: non tocca movimento,
	 * animazioni o fisica). 0 = disattivata, 1 = una riga [POSFRAME] per frame.
	 * Disattivarla a caldo con `huntix.PositionDiag 0` se serve ridurre il log.
	 */
	static TAutoConsoleVariable<int32> CVarHuntixPositionDiag(
		TEXT("huntix.PositionDiag"), 1,
		TEXT("Huntix: log per-frame delle coordinate della capsule (diagnosi scatti)."));

	// Sensibilita' e inversione del joystick destro, regolabili a runtime
	// (es. `huntix.LookSensitivity 0.7`, `huntix.InvertLookY 1` via UECommandLine.txt).
	static TAutoConsoleVariable<float> CVarHuntixLookSensitivity(
		TEXT("huntix.LookSensitivity"), 1.0f,
		TEXT("Huntix: moltiplicatore di sensibilita' della camera da joystick destro (default 1.0)."));
	static TAutoConsoleVariable<int32> CVarHuntixInvertLookY(
		TEXT("huntix.InvertLookY"), 0,
		TEXT("Huntix: inverte l'asse verticale del joystick destro (0 = naturale, 1 = invertito)."));

	// Stima il tempo positivo per raggiungere una quota con gravita' costante.
	static float EstimateBallisticTimeToHeight(float CurrentZ, float TargetZ,
		float VelocityZ, float GravityAccel)
	{
		const float G = FMath::Max(1.f, GravityAccel);
		const float HeightAboveTarget = CurrentZ - TargetZ;
		const float Discriminant = VelocityZ * VelocityZ + 2.f * G * HeightAboveTarget;
		if (Discriminant <= 0.f) return 0.03f;
		return FMath::Max(0.03f, (VelocityZ + FMath::Sqrt(Discriminant)) / G);
	}

	/**
	 * Zona di interazione delle due levette virtuali. Replica la geometria
	 * di ConfigureDualJoysticks (HuntixPlayerController.cpp): le due
	 * levette hanno centro x=0.16 (sinistra, movimento) e x=0.84 (destra,
	 * camera), entrambe a y=CenterY, con half-extent di InterSize =
	 * StickSize * 1.45 / 2. Serve per non confondere un tocco nelle zone
	 * delle levette con tap/interazione sugli oggetti.
	 */
	bool IsVirtualJoystickZone(const FVector2D& ScreenPos, const FVector2D& ViewportSize)
	{
		if (ViewportSize.X <= 100.f || ViewportSize.Y <= 100.f) return false;
		const float ShortSide = FMath::Min(ViewportSize.X, ViewportSize.Y);
		const float DiameterPx = FMath::Clamp(ShortSide * 0.23f, 140.f, 250.f);
		const float CenterY = 1.f - (DiameterPx * 0.85f) / ViewportSize.Y;
		const FVector2D StickSize(DiameterPx / ViewportSize.X, DiameterPx / ViewportSize.Y);
		const FVector2D InterHalf(StickSize.X * 1.45f * 0.5f, StickSize.Y * 1.45f * 0.5f);
		const float Nx = ScreenPos.X / ViewportSize.X;
		const float Ny = ScreenPos.Y / ViewportSize.Y;
		const bool bLeft = FMath::Abs(Nx - 0.16f) <= InterHalf.X
			&& Ny >= CenterY - InterHalf.Y && Ny <= CenterY + InterHalf.Y;
		const bool bRight = FMath::Abs(Nx - 0.84f) <= InterHalf.X
			&& Ny >= CenterY - InterHalf.Y && Ny <= CenterY + InterHalf.Y;
		return bLeft || bRight;
	}
}

AHuntixCharacter::AHuntixCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);

	Needs = CreateDefaultSubobject<UHuntixNeedsComponent>(TEXT("Needs"));

	// Avatar modulare (slot SkeletalMesh con LeaderPose su Remy).
	Avatar = CreateDefaultSubobject<UHuntixAvatarComponent>(TEXT("Avatar"));

	// Layer animazioni domestiche: una clip alla volta, intervalli ritagliati e
	// continuita' del bacino. Separato dal Character per riusarlo su NPC.
	InteractionAnim = CreateDefaultSubobject<UHuntixInteractionAnimComponent>(TEXT("InteractionAnim"));

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	Move->bUseControllerDesiredRotation = false;
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxWalkSpeedCrouched = 180.f;
	Move->MaxFlySpeed = WalkSpeed;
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
	// ATTENZIONE (semantica engine): con bUsePawnControlRotation=true la
	// rotazione finale e' il control rotation, MA i flag bInherit* la
	// sovrascrivono con la rotazione RELATIVA del boom quando valgono false
	// (SpringArmComponent.cpp, GetTargetRotation). Con false la camera
	// resterebbe inchiodata a yaw/pitch 0: devono restare true.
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
		GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		SyncMeshToCapsule();
		GetMesh()->SetOwnerNoSee(true);
		GetMesh()->SetVisibility(true, true);
	}

	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Idle_mixamo_com.Idle_mixamo_com"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Walk_mixamo_com.Walk_mixamo_com"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> RunObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Run_mixamo_com.Run_mixamo_com"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> JumpObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Jump_mixamo_com.Jump_mixamo_com"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> TurnLeftObj(TEXT("/Game/Animations/Retargeted/Locomotion/TurnLeft90_Mixamo.TurnLeft90_Mixamo"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> TurnRightObj(TEXT("/Game/Animations/Retargeted/Locomotion/TurnRight90_Mixamo.TurnRight90_Mixamo"));
	static ConstructorHelpers::FClassFinder<UAnimInstance> LocoBPObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Remy_Locomotion_AnimBP.Remy_Locomotion_AnimBP_C"));
	static ConstructorHelpers::FObjectFinder<UBlendSpace1D> LocoBSObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Remy_Locomotion_1D.Remy_Locomotion_1D"));
	static ConstructorHelpers::FObjectFinder<UBlendSpace> LocoBS2DObj(TEXT("/Game/Huntix/Characters/Remy/Animations/Remy_Locomotion_2D.Remy_Locomotion_2D"));
	if (IdleObj.Succeeded()) IdleAnim = IdleObj.Object;
	if (WalkObj.Succeeded()) WalkAnim = WalkObj.Object;
	if (RunObj.Succeeded()) RunAnim = RunObj.Object;
	if (JumpObj.Succeeded()) JumpAnim = JumpObj.Object;
	if (TurnLeftObj.Succeeded()) TurnLeftAnim = TurnLeftObj.Object;
	if (TurnRightObj.Succeeded()) TurnRightAnim = TurnRightObj.Object;
	if (LocoBPObj.Succeeded()) LocomotionAnimClass = LocoBPObj.Class;
	if (LocoBSObj.Succeeded()) LocomotionBlendSpace = LocoBSObj.Object;
	if (LocoBS2DObj.Succeeded()) LocomotionBlendSpace2D = LocoBS2DObj.Object;
}

void AHuntixCharacter::SyncMeshToCapsule()
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!MeshComp || !Capsule) return;

	// La mesh Remy ha origine ai piedi. Il suo offset locale deve seguire
	// la semialtezza reale della capsula: -88 cm in piedi, circa -34 cm
	// quando la capsula viene ridotta per sedersi.
	FVector MeshLocation = MeshComp->GetRelativeLocation();
	MeshLocation.Z = -Capsule->GetUnscaledCapsuleHalfHeight();
	MeshComp->SetRelativeLocation(MeshLocation);
}

void AHuntixCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Registro additivo: il codice richiede solo ruoli logici, mai path di asset.
	// I ConstructorHelpers qui sopra restano come fallback per il cook, ma e' il
	// JSON a decidere quali clip vengono riprodotte a runtime.
	UHuntixAnimRegistry::Reload();
	if (UAnimSequence* Seq = UHuntixAnimRegistry::GetRoleSequence(TEXT("locomotion.idle"))) IdleAnim = Seq;
	if (UAnimSequence* Seq = UHuntixAnimRegistry::GetRoleSequence(TEXT("locomotion.walk"))) WalkAnim = Seq;
	if (UAnimSequence* Seq = UHuntixAnimRegistry::GetRoleSequence(TEXT("locomotion.run"))) RunAnim = Seq;
	if (UAnimSequence* Seq = UHuntixAnimRegistry::GetRoleSequence(TEXT("jump.full"))) JumpAnim = Seq;
	if (UAnimSequence* Seq = UHuntixAnimRegistry::GetRoleSequence(TEXT("traversal.vault"))) TraversalVaultAnim = Seq;
	if (UAnimSequence* Seq = UHuntixAnimRegistry::GetRoleSequence(TEXT("traversal.jump_forward"))) TraversalJumpAnim = Seq;

	if (InteractionAnim)
	{
		InteractionAnim->SetSkeletalMesh(GetMesh());
		InteractionAnim->OnFinished.AddDynamic(this, &AHuntixCharacter::HandleInteractionAnimFinished);
	}

	// Inizializza avatar modulare (leader = mesh Remy) e carica outfit salvato.
	if (Avatar)
	{
		Avatar->Initialize(GetMesh());
	}

	// Il CMC parte in MOVE_Flying: il movimento orizzontale non dipende dal
	// floor trace del terreno e quindi non puo' restare bloccato da FindFloor.
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetMovementMode(MOVE_Flying);
		Move->MaxFlySpeed = bRunEnabled ? RunSpeed : WalkSpeed;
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
		if (!LocomotionBlendSpace2D)
		{
			LocomotionBlendSpace2D = LoadObject<UBlendSpace>(nullptr, TEXT("/Game/Huntix/Characters/Remy/Animations/Remy_Locomotion_2D.Remy_Locomotion_2D"));
		}
		if (!LocomotionBlendSpace)
		{
			LocomotionBlendSpace = LoadObject<UBlendSpace1D>(nullptr, TEXT("/Game/Huntix/Characters/Remy/Animations/Remy_Locomotion_1D.Remy_Locomotion_1D"));
		}
		if (LocomotionBlendSpace2D)
		{
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			GetMesh()->PlayAnimation(LocomotionBlendSpace2D, true);
			bUsesLocomotionBlendSpace2D = true;
			CurrentAnimState = 255;
			if (UAnimSingleNodeInstance* Single = GetMesh()->GetSingleNodeInstance())
			{
				Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
				Single->SetBlendSpacePosition(FVector::ZeroVector);
			}
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Character] locomotion BlendSpace2D=%s"), *GetNameSafe(LocomotionBlendSpace2D)));
		}
		else if (LocomotionBlendSpace)
		{
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			GetMesh()->PlayAnimation(LocomotionBlendSpace, true);
			bUsesLocomotionBlendSpace = true;
			CurrentAnimState = 255;
			if (UAnimSingleNodeInstance* Single = GetMesh()->GetSingleNodeInstance())
			{
				Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
				Single->SetBlendSpacePosition(FVector(0.f, 0.f, 0.f));
			}
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Character] locomotion BlendSpace=%s"), *GetNameSafe(LocomotionBlendSpace)));
		}
		if (!bUsesLocomotionBlendSpace2D && !bUsesLocomotionBlendSpace && !LocomotionAnimClass)
		{
			LocomotionAnimClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Huntix/Characters/Remy/Animations/Remy_Locomotion_AnimBP.Remy_Locomotion_AnimBP_C"));
		}
		if (!bUsesLocomotionBlendSpace2D && !bUsesLocomotionBlendSpace && LocomotionAnimClass)
		{
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			GetMesh()->SetAnimInstanceClass(LocomotionAnimClass);
			bUsesLocomotionAnimBP = true;
			CurrentAnimState = 255;
			if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
			{
				Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
			}
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Character] locomotion AnimBP=%s"), *GetNameSafe(LocomotionAnimClass)));
		}
		else if (!bUsesLocomotionBlendSpace2D && !bUsesLocomotionBlendSpace && !bUsesLocomotionAnimBP)
		{
			FHuntixAndroidBridge::Diag(TEXT("[Character] locomotion MISSING -> SingleNode fallback"));
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			if (IdleAnim)
			{
				GetMesh()->PlayAnimation(IdleAnim, true);
				CurrentAnimState = 0;
			}
			// Le clip Mixamo (Walk/Run/Idle/Jump) contengono traslazione root: la locomozione
			// e' guidata da codice (AddMovementInput + snap Z manuale), quindi il root motion
			// va ignorato o il loop/cambio clip produce scatti/ritorni indietro del personaggio.
			if (UAnimSingleNodeInstance* Single = GetMesh()->GetSingleNodeInstance())
			{
				Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Character] anim rootMotionMode=IgnoreRootMotion(%d) singleNode=1"),
					static_cast<int32>(ERootMotionMode::IgnoreRootMotion)));
			}
			else
			{
				FHuntixAndroidBridge::Diag(TEXT("[Character] anim rootMotionMode=NO_SINGLE_NODE"));
			}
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

				// Il pavimento FISICO (villa, marciapiede, terreno con collisione)
				// ha priorita' sul DEM: dentro la villa il DEM passa sotto il
				// pavimento e faceva sprofondare/oscillare il pawn.
				FString FloorHit;
				float FloorZ = 0.f;
				bool bPhysical = TracePhysicalFloor(Loc, HalfHeight,
					MaxStepUp, FloorZ, &FloorHit);
				if (!bPhysical)
				{
					// Spawn/teleport puo' lasciare il pawn sospeso sopra lo slab
					// (collisione non pronta o DEM incoerente): cerca slab/step sotto.
					float BelowZ = 0.f;
					FString BelowHit;
					if (TracePhysicalFloor(Loc, HalfHeight, -2.f, BelowZ, &BelowHit))
					{
						const bool bStructuralBelow = BelowHit.Contains(TEXT("VillaGroundSlab"))
							|| BelowHit.Contains(TEXT("VillaSlabS"))
							|| BelowHit.Contains(TEXT("VillaSlabN"))
							|| BelowHit.Contains(TEXT("VillaStepWalk"))
							|| BelowHit.Contains(TEXT("VillaFloor"))
							|| BelowHit.Contains(TEXT("Ground"));
						const float BelowFeetGap = (Loc.Z - HalfHeight) - BelowZ;
						if (bStructuralBelow && BelowFeetGap > 2.f && BelowFeetGap < 350.f)
						{
							bPhysical = true;
							FloorZ = BelowZ;
							FloorHit = BelowHit + TEXT("(below)");
						}
					}
				}
				const float SpawnFeetZ = Loc.Z - HalfHeight;
				double PawnLat2 = RefLat, PawnLng2 = RefLng;
				HuntixGeo::ToGeo(Loc / 100.0, RefLat, RefLng, PawnLat2, PawnLng2);
				const double PawnGroundZ2 = Tiles->GetElevationAt(PawnLat2, PawnLng2) * 100.0;
				const float DemCenterZ = static_cast<float>(PawnGroundZ2) + HalfHeight + GroundClearance;
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Character] BeginPlay floorProbe phys=%d floorZ=%.0f hit=%s feetZ=%.0f refDemZ=%.0f pawnDemZ=%.0f demCenterZ=%.0f loc=%.0f,%.0f,%.0f tileReady=%d"),
					bPhysical ? 1 : 0, FloorZ, bPhysical ? *FloorHit : TEXT("none"),
					SpawnFeetZ, GroundZ, PawnGroundZ2, DemCenterZ, Loc.X, Loc.Y, Loc.Z, bTileReady ? 1 : 0));
				if (bPhysical)
				{
					Loc.Z = FloorZ + HalfHeight + GroundClearance;
					bGrounded = true;
				}
				else if (bTileReady)
				{
					// Non abbassare un pawn gia' posizionato piu' in alto dallo
					// spawn della casa (il pavimento non era ancora colliso).
					const float DemDelta = DemCenterZ - Loc.Z;
					if (DemDelta > -5.f)
					{
						Loc.Z = DemCenterZ;
						bGrounded = true;
					}
					else
					{
						// DEM molto sotto e nessun floor fisico: probabile slab villa non
						// ancora rilevato. Non ancorare al DEM (causa affossamento), lascia
						// cadere: UpdateVerticalMovement aggancerà lo slab quando lo vede.
						bGrounded = false;
						VerticalVelocity = 0.f;
						FHuntixAndroidBridge::Diag(FString::Printf(
							TEXT("[Character] BeginPlay NO_PHYS_FLOOR demBelow keepZ fallToSlab demDelta=%.0f spawnZ=%.0f demCenterZ=%.0f"),
							DemDelta, Loc.Z, DemCenterZ));
					}
				}
				DiagMarkPositionCorrection(GetActorLocation(), Loc, TEXT("beginplay-align"));
				SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
				VerticalVelocity = 0.f;
				const UCharacterMovementComponent* Move = GetCharacterMovement();
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Character] BeginPlay aligned Z=%.0f groundZ=%.0f physical=%d floorZ=%.0f "
						"floorHit=%s loc=%.0f,%.0f,%.0f tileReady=%d mode=%d grav=%.2f grounded=%d demCenterZ=%.0f"),
					Loc.Z, GroundZ, bPhysical ? 1 : 0, FloorZ,
					bPhysical ? *FloorHit : TEXT("none"),
					Loc.X, Loc.Y, Loc.Z,
					bTileReady ? 1 : 0,
					Move ? (int32)Move->MovementMode : -1,
					Move ? Move->GravityScale : -1.f,
					bGrounded ? 1 : 0, DemCenterZ));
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

void AHuntixCharacter::FaceRotation(FRotator NewControlRotation, float DeltaTime)
{
	// Terza persona: il corpo ruota verso la direzione di movimento (camera-relative).
	// La camera resta indipendente (nessun SetControlRotation qui).
	if (bThirdPerson)
	{
		if (IsSeatedOrSleeping() || bInteractionLocked)
		{
			return;
		}

		UCharacterMovementComponent* Move = GetCharacterMovement();
		const FVector Accel = Move ? Move->GetCurrentAcceleration() : FVector::ZeroVector;
		const FVector Vel2D(Move ? Move->Velocity.X : 0.f, Move ? Move->Velocity.Y : 0.f, 0.f);
		FVector Dir = Accel.SizeSquared2D() > 1.f ? Accel : Vel2D;
		Dir.Z = 0.f;
		FRotator BodyRotation = GetActorRotation();
		const float YawRate = Move ? Move->RotationRate.Yaw : 540.f;
		if (Dir.SizeSquared2D() > 1.f)
		{
			const float TargetYaw = Dir.Rotation().Yaw;
			const float DeltaYaw = FMath::FindDeltaAngleDegrees(BodyRotation.Yaw, TargetYaw);
			BodyRotation.Yaw = FMath::FixedTurn(BodyRotation.Yaw, TargetYaw,
				YawRate * FMath::Max(0.f, DeltaTime));
			SetActorRotation(BodyRotation);
			const double NowS = FPlatformTime::Seconds();
			if (NowS - LastFaceRotLogS > 0.25 || FMath::Abs(DeltaYaw) > 5.f)
			{
				LastFaceRotLogS = NowS;
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[FaceRot] ctrlYaw=%.1f targetYaw=%.1f bodyYaw=%.1f delta=%.1f rate=%.0f ")
					TEXT("joy=(%.2f,%.2f) inputActive=%d look=%d velYaw=%.1f"),
					NewControlRotation.Yaw, TargetYaw, BodyRotation.Yaw, DeltaYaw, YawRate,
					LastMoveForward, LastMoveRight, bMoveInputActive ? 1 : 0,
					bLookInputThisFrame ? 1 : 0, GetVelocity().Rotation().Yaw));
			}
		}
		return;
	}

	Super::FaceRotation(NewControlRotation, DeltaTime);
}

void AHuntixCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Diagnostica: posizione ALL'INIZIO del frame, prima delle eventuali
	// correzioni SetActorLocation fatte qui sotto (snap-Z/landing/teleport).
	DiagPreTickPos = GetActorLocation();

	const bool bFrozen = IsSeatedOrSleeping() || bInteractionLocked || bWardrobePreviewMode;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move != nullptr)
	{
		if (bFrozen)
		{
			// Seduto/a letto: nessun input, nessuna caduta.
			Move->Velocity = FVector::ZeroVector;
			Move->StopMovementImmediately();
		}
		else
		{
			// Se qualcosa (teleport, possesso tardivo, altro componente) rimette il
			// CMC in Walking/Falling, riportiamolo in Flying: e' la modalita' che
			// consuma l'input senza richiedere un floor camminabile.
			if (Move->MovementMode != MOVE_Flying)
			{
				Move->SetMovementMode(MOVE_Flying);
			}
			// Velocita' stile gioco: camminata/corsa toggle, con energia.
			const float EnergyNow = Needs ? Needs->Energy : 100.f;
			const float MoveInputMag = FVector2D(LastMoveForward, LastMoveRight).Size();
			const bool bHasMoveInput = MoveInputMag > 0.05f;
			const bool bCanRun = EnergyNow > 5.f;
			const bool bIsRunningNow = bRunEnabled && bHasMoveInput && bCanRun;
			// Anche a energia esaurita il passo resta giocabile (non si azzera).
			float TargetSpeed = (EnergyNow < 3.f) ? 180.f : ((bRunEnabled && bCanRun) ? RunSpeed : WalkSpeed);
			if (bSuperSpeedEnabled)
			{
				TargetSpeed = SuperSpeed;
			}
			Move->MaxWalkSpeed = TargetSpeed;
			Move->MaxFlySpeed = TargetSpeed;
			// Corsa reale: consumo energia moderato (solo quando si muove a terra).
			if (bIsRunningNow && bGrounded && Needs != nullptr && !bSuperSpeedEnabled)
			{
				Needs->Energy = FMath::Clamp(Needs->Energy - 0.35f * DeltaSeconds, 0.f, 100.f);
			}
			// PhysFlying altrimenti azzera Z (braking) e l'animazione resta "jump".
			Move->BrakingDecelerationFlying = 0.f;
			Move->Velocity.Z = VerticalVelocity;
		}
	}

	if (!bFrozen)
	{
		UpdateVerticalMovement(DeltaSeconds);
		// Superamento automatico e senza input dedicato di ostacoli bassi (<= 50 cm).
		TryAutoStepUp(DeltaSeconds);
		// Dopo la frenata manuale: se il pawn e' incastrato contro un collider,
		// impediamo che MOVE_Flying continui a tenere Velocity.XY a 190 (che
		// verrebbe rilasciata tutta insieme allo scatto di ripartenza).
		UpdateBlockedMovement(DeltaSeconds);
		// Il traversal non parte piu' in automatico quando il pawn si blocca:
		// viene richiesto esplicitamente dal comando Jump/Vault.
		UpdateTraversal(DeltaSeconds);
	}

	// Transizione seduta/alzata: muove la capsula in modo fluido (la clip e' in-place).
	if (bSitTransitionActive)
	{
		SitTransitionElapsed += DeltaSeconds;
		const float Alpha = (SitTransitionDuration > 0.f)
			? FMath::Clamp(SitTransitionElapsed / SitTransitionDuration, 0.f, 1.f) : 1.f;
		const float Smooth = Alpha * Alpha * (3.f - 2.f * Alpha); // smoothstep
		SetActorLocation(FMath::Lerp(SitTransitionStart, SitTransitionEnd, Smooth),
			true, nullptr, ETeleportType::None);
		if (Alpha >= 1.f)
		{
			bSitTransitionActive = false;
			const FVector FinalLocation = GetActorLocation();
			const float RemainingDistance = FVector::Dist(FinalLocation, SitTransitionEnd);
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[SitTrace] transition-complete standingUp=%d pos=%.0f,%.0f,%.0f target=%.0f,%.0f,%.0f remaining=%.0f"),
				bSitTransitionStandingUp ? 1 : 0,
				FinalLocation.X, FinalLocation.Y, FinalLocation.Z,
				SitTransitionEnd.X, SitTransitionEnd.Y, SitTransitionEnd.Z,
				RemainingDistance));
		}
	}

	UpdateThirdPersonAnim();

	UpdateInteractionFocus();
	TryApplySnapshot();
	HandleTouchHold();
	if (HeldProp)
	{
		const FVector HoldPos = Camera->GetComponentLocation()
			+ Camera->GetForwardVector() * 120.f
			+ Camera->GetRightVector() * 35.f
			- Camera->GetUpVector() * 20.f;
		HeldProp->SetActorLocation(HoldPos);
	}
	if (MovingInteractable.IsValid())
	{
		// L'arredo segue il player all'altezza dei piedi: si vede subito dove
		// finira' e un tap lo posa (nessun menu, nessuna attesa).
		AActor* Moved = MovingInteractable.Get();
		const FVector Foot = GetActorLocation() - FVector(0.f, 0.f, SavedCapsuleHalfHeight);
		FVector Fwd = Camera ? Camera->GetForwardVector() : GetActorForwardVector();
		Fwd.Z = 0.f;
		if (Fwd.IsNearlyZero()) Fwd = GetActorForwardVector();
		Fwd.Normalize();
		const FVector Target = Foot + Fwd * 150.f + FVector(0.f, 0.f, 2.f);
		Moved->SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
	}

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

	// ── Sorveglianza camera ─────────────────────────────────────────────
	// Il control rotation puo' cambiare per lo sguardo o per la rotazione
	// accoppiata al movimento; ogni altra variazione e' inattesa. Verifichiamo
	// inoltre che la vista resti allineata al control rotation.
	if (APlayerController* CamPC = Cast<APlayerController>(GetController()))
	{
		const FRotator Ctrl = CamPC->GetControlRotation();
		if (!bCameraDiagPrimed)
		{
			bCameraDiagPrimed = true;
			LastCtrlYaw = Ctrl.Yaw;
			LastCtrlPitch = Ctrl.Pitch;
			LogCameraState(TEXT("init"));
		}
		const float DYaw = FMath::FindDeltaAngleDegrees(LastCtrlYaw, Ctrl.Yaw);
		const float DPitch = FMath::Abs(FMath::FindDeltaAngleDegrees(LastCtrlPitch, Ctrl.Pitch));
		TurnAnimYawRate = (DeltaSeconds > 0.001f) ? (DYaw / DeltaSeconds) : 0.f;
		if (!bLookInputThisFrame
			&& (FMath::Abs(DYaw) > 0.5f || FMath::Abs(DPitch) > 0.5f))
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Camera] CTRL-CAMBIO senza sguardo dyaw=%.1f dpitch=%.1f touch=%d seated=%d mode=%s ctrl=%.1f,%.1f"),
				DYaw, DPitch, bTouchDown ? 1 : 0, IsSeatedOrSleeping() ? 1 : 0,
				bThirdPerson ? TEXT("third") : TEXT("first"), Ctrl.Pitch, Ctrl.Yaw));
		}
		else if (bLookInputThisFrame && (FMath::Abs(DYaw) > 25.f || FMath::Abs(DPitch) > 25.f))
		{
			// Delta enorme in un frame: tipico di un "reset" dell'asse al
			// rilascio (es. cursore/joystick riportato al centro).
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Camera] LOOK-SALTO dyaw=%.1f dpitch=%.1f touch=%d mode=%s ctrl=%.1f,%.1f"),
				DYaw, DPitch, bTouchDown ? 1 : 0,
				bThirdPerson ? TEXT("third") : TEXT("first"), Ctrl.Pitch, Ctrl.Yaw));
		}
		const bool bLookInputFrame = bLookInputThisFrame;
		LastCtrlYaw = Ctrl.Yaw;
		LastCtrlPitch = Ctrl.Pitch;
		bLookInputThisFrame = false;

		// La vista della camera (figlia del socket del boom) deve seguire il
		// control rotation: con bInheritYaw/Pitch=true e rotazione relativa
		// nulla, la rotazione della camera e' quella del control rotation.
		// NB: la rotazione del componente boom e' solo quella di appartenenza
		// alla capsule (il boom e' agnostato al capsule): confrontarla con
		// il control rotation genera falsi disallineamenti.
		if (bThirdPerson && Camera != nullptr)
		{
			const FRotator CamRot = Camera->GetComponentRotation();
			const float CamDYaw = FMath::Abs(FMath::FindDeltaAngleDegrees(CamRot.Yaw, Ctrl.Yaw));
			const float CamDPitch = FMath::Abs(FMath::FindDeltaAngleDegrees(CamRot.Pitch, Ctrl.Pitch));
			const double NowS = GetWorld() != nullptr ? GetWorld()->GetTimeSeconds() : 0.0;
			if ((CamDYaw > 5.f || CamDPitch > 5.f) && (NowS - CameraDesyncLogTime) > 1.0)
			{
				CameraDesyncLogTime = NowS;
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Camera] CAMERA-DISALLINEATO dyaw=%.1f dpitch=%.1f cam=%.1f,%.1f ctrl=%.1f,%.1f look=%d"),
					CamDYaw, CamDPitch, CamRot.Pitch, CamRot.Yaw,
					Ctrl.Pitch, Ctrl.Yaw, bLookInputFrame ? 1 : 0));
			}
			// Niente correzione forzata: lo SpringArm segue gia' il control rotation
			// (bUsePawnControlRotation=true, orient-to-movement disattivato in 3a persona).
			// La vecchia correzione forzava snap-back visibili ("torna indietro") quando
			// c'era disallineamento transitorio da ordine tick/input.
		}
	}

	// Campione sincronizzato dei quattro valori per diagnosticare cambi di
	// direzione senza modificare input, velocita' o rotazione del personaggio.
	MoveTraceCooldown -= DeltaSeconds;
	if (bThirdPerson && MoveTraceCooldown <= 0.f)
	{
		const FVector Velocity = Move ? Move->Velocity : FVector::ZeroVector;
		const float Speed2D = FVector(Velocity.X, Velocity.Y, 0.f).Size();
		const bool bHasInput = !FMath::IsNearlyZero(LastMoveForward, 0.05f)
			|| !FMath::IsNearlyZero(LastMoveRight, 0.05f);
		if (bHasInput || Speed2D > 10.f)
		{
			MoveTraceCooldown = 0.15f;
			const FRotator ControlRotation = GetController()
				? GetController()->GetControlRotation() : GetActorRotation();
			const FRotator ControlYaw(0.f,
				bMoveInputActive ? MoveInputYaw : ControlRotation.Yaw, 0.f);
			FVector InputDirection =
				FRotationMatrix(ControlYaw).GetUnitAxis(EAxis::X) * LastMoveForward
				+ FRotationMatrix(ControlYaw).GetUnitAxis(EAxis::Y) * LastMoveRight;
			const float InputMagnitude = InputDirection.Size();
			const float InputYaw = InputMagnitude > 0.05f
				? InputDirection.Rotation().Yaw : GetActorRotation().Yaw;
			const float VelocityYaw = Speed2D > 1.f
				? Velocity.Rotation().Yaw : GetActorRotation().Yaw;
			const FVector VelocityDirection =
				FVector(Velocity.X, Velocity.Y, 0.f).GetSafeNormal();
			FVector ActorForward = GetActorForwardVector();
			ActorForward.Z = 0.f;
			ActorForward.Normalize();
			// Forward visivo: la mesh e' ruotata di -90° (convenzione mannequin, riga 94),
			// quindi il "davanti" visivo e' l'asse +Y del componente (RightVector), non +X.
			FVector MeshForward = GetMesh() ? GetMesh()->GetRightVector() : ActorForward;
			MeshForward.Z = 0.f;
			MeshForward.Normalize();
			const float MoveDotActor = FVector::DotProduct(VelocityDirection, ActorForward);
			const float MoveDotMesh = FVector::DotProduct(VelocityDirection, MeshForward);
			const float MeshYaw = GetMesh() ? GetMesh()->GetComponentRotation().Yaw
				: GetActorRotation().Yaw;
			const float AnimPosition = GetMesh() ? GetMesh()->GetPosition() : 0.f;
			const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
			const FVector Pos = GetActorLocation();
			const FVector PosDelta = bHasLastTracePos ? (Pos - LastTracePos) : FVector::ZeroVector;
			const float Dt = (bHasLastTracePos && LastTraceTime > 0.f) ? (Time - LastTraceTime) : 0.f;
			// Velocita' MEDIA fra i due campioni: usare solo quella finale faceva
			// sembrare "drift" enorme ogni accelerazione/frenata (falso allarme).
			const FVector AvgVel = bHasLastTracePos ? (LastTraceVel + Velocity) * 0.5f : Velocity;
			const FVector ExpectedDelta = AvgVel * Dt;
			const FVector DriftVec(PosDelta.X - ExpectedDelta.X, PosDelta.Y - ExpectedDelta.Y, 0.f);
			const float Drift = DriftVec.Size();
			// Backstep: spostamento reale che va CONTRO la direzione d'input
			// (o contro la velocita' se l'input e' a zero). E' il segnale che
			// distingue un'inversione vera da una semplice frenata.
			FVector RefDir = InputDirection;
			RefDir.Z = 0.f;
			if (RefDir.IsNearlyZero()) RefDir = Velocity;
			RefDir.Z = 0.f;
			const bool bBackstep = bHasLastTracePos && !RefDir.IsNearlyZero()
				&& PosDelta.SizeSquared() > FMath::Square(3.f)
				&& FVector::DotProduct(PosDelta.GetSafeNormal(), RefDir.GetSafeNormal()) < -0.3f;
			const bool bRootMotion = GetMesh() ? GetMesh()->IsPlayingRootMotion() : false;
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[MoveTrace] t=%.2f in=(fwd=%.2f,right=%.2f) inYaw=%.1f "
					"vel=(%.1f,%.1f,%.1f) spd=%.1f velYaw=%.1f actorYaw=%.1f ctrlYaw=%.1f "
					"inVelD=%.1f velActD=%.1f dotAct=%.2f dotMesh=%.2f meshYaw=%.1f "
					"anim=%u animPos=%.2f rootMotion=%d pos=(%.0f,%.0f,%.0f) dPos=(%.1f,%.1f) "
					"drift=%.1f backstep=%d blocked=%d run=%d super=%d nrj=%.0f max=%.0f"),
				Time, LastMoveForward, LastMoveRight, InputYaw,
				Velocity.X, Velocity.Y, Velocity.Z, Speed2D, VelocityYaw,
				GetActorRotation().Yaw, ControlRotation.Yaw,
				FMath::FindDeltaAngleDegrees(InputYaw, VelocityYaw),
				FMath::FindDeltaAngleDegrees(VelocityYaw, GetActorRotation().Yaw),
				MoveDotActor, MoveDotMesh, MeshYaw,
				static_cast<uint32>(CurrentAnimState), AnimPosition,
				bRootMotion ? 1 : 0,
				Pos.X, Pos.Y, Pos.Z, PosDelta.X, PosDelta.Y, Drift,
				bBackstep ? 1 : 0, bMoveBlocked ? 1 : 0,
				bRunEnabled ? 1 : 0,
				bSuperSpeedEnabled ? 1 : 0,
				Needs ? Needs->Energy : 100.f,
				Move ? Move->MaxFlySpeed : -1.f));
			LastTracePos = Pos;
			LastTraceVel = Velocity;
			LastTraceTime = Time;
			bHasLastTracePos = true;
		}
		else
		{
			MoveTraceCooldown = 0.f;
			bHasLastTracePos = false;
		}
	}
	else if (!bThirdPerson)
	{
		bHasLastTracePos = false;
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
		// Floor probe for diag (no side effects)
		const float HalfH = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
		float DiagFloorZ = 0.f; FString DiagFloorHit;
		const bool bDiagPhys = TracePhysicalFloor(P, HalfH, bGrounded ? MaxStepUp : 2.f, DiagFloorZ, &DiagFloorHit);
		float DiagDemZ = 0.f;
		if (UGameInstance* GI2 = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
		{
			if (UHuntixTileSubsystem* T2 = GI2->GetSubsystem<UHuntixTileSubsystem>())
			{
				double La=T2->GetRefLat(), Lo=T2->GetRefLng(); HuntixGeo::ToGeo(P/100.0,La,Lo,La,Lo);
				DiagDemZ = static_cast<float>(T2->GetElevationAt(La,Lo) * 100.0);
			}
		}
		const bool bDiagRM = GetMesh() ? GetMesh()->IsPlayingRootMotion() : false;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Character] pos=%.0f,%.0f,%.0f speed2D=%.0f vel=%.0f,%.0f,%.0f mode=%d grounded=%d phys=%d floorZ=%.0f demZ=%.0f hit=%s joyFwd=%.2f joyRight=%.2f rm=%d"),
			P.X, P.Y, P.Z, Speed2D, V.X, V.Y, V.Z,
			Move ? (int32)Move->MovementMode : -1,
			bGrounded ? 1 : 0,
			bDiagPhys ? 1 : 0, DiagFloorZ, DiagDemZ,
			bDiagPhys ? *DiagFloorHit : TEXT("none"),
			LastMoveForward, LastMoveRight,
			bDiagRM ? 1 : 0));
	}

	// Diagnostica per-frame: SEMPRE alla fine del Tick, dopo ogni aggiornamento
	// di movimento/collisione, cosi' le coordinate confrontate sono quelle reali
	// finali del frame. Non modifica movimento/animazioni/fisica.
	LogPositionDiagFrame(DeltaSeconds);
}

void AHuntixCharacter::Jump()
{
	if (bInteractionLocked || bSeated || bSleeping || bWardrobePreviewMode || bTraversalActive) return;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move == nullptr || !bGrounded)
	{
		return;
	}

	// Un solo comando: se davanti c'e' un ostacolo superabile avvia vault/jump
	// con la relativa animazione; altrimenti esegue il salto normale.
	if (TryStartTraversal(GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f))
	{
		return;
	}

	// Salto manuale: MOVE_Flying non usa la fisica di salto del Character.
	bGrounded = false;
	bPrevGrounded = false;
	VerticalVelocity = Move->JumpZVelocity > 0.f ? Move->JumpZVelocity : 460.f;
	bJumpAnimationActive = true;
	JumpAnimationElapsed = 0.f;
	JumpAnimationStartZ = GetActorLocation().Z;
	JumpAnimationRemaining = EstimateBallisticTimeToHeight(
		JumpAnimationStartZ, JumpAnimationStartZ, VerticalVelocity,
		FMath::Abs(Move->GetGravityZ()));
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
	// Durante seduta/letto/animazione il personaggio è ancorato: niente snap DEM/pavimento.
	if (bInteractionLocked || bSeated || bSleeping)
	{
		Move->Velocity = FVector::ZeroVector;
		VerticalVelocity = 0.f;
		bGrounded = true;
		return;
	}

	if (bJumpAnimationActive && !bGrounded) JumpAnimationElapsed += DeltaSeconds;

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
	// Uso gli assi d'input reali (LastMoveForward/LastMoveRight), NON
	// GetCurrentAcceleration(): il CMC consuma l'accelerazione nel suo tick e
	// leggerla qui la faceva risultare zero anche col joystick premuto, quindi
	// il pedone accelerava e frenava a scatti ("scatto e stop").
	const bool bHasMoveInput = !FMath::IsNearlyZero(LastMoveForward, 0.05f)
		|| !FMath::IsNearlyZero(LastMoveRight, 0.05f);
	if (!bHasMoveInput)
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
		// Anche senza DEM la collisione fisica puo' offrire un pavimento valido
		// (interni, scale, pavimentazioni). Se non c'e' nessun appoggio, non
		// dichiarare il pawn grounded: applica gravita' finche' una superficie
		// o una tile non diventano disponibili.
		const float HalfHeight = GetCapsuleComponent() != nullptr
			? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
		float PhysicalGroundZ = 0.f;
		FString PhysicalGroundHit;
		if (TracePhysicalFloor(Loc, HalfHeight, bGrounded ? MaxStepUp : 2.f,
			PhysicalGroundZ, &PhysicalGroundHit))
		{
			GroundZ = PhysicalGroundZ;
			bHasGround = true;
		}
		else
		{
			if (bGrounded || bPrevGrounded)
			{
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Ground] TRANSITION grounded=0 reason=no-dem-no-floor pos=%.0f,%.0f,%.0f prevHit=%s"),
					Loc.X, Loc.Y, Loc.Z, *PrevFloorHit));
			}
			bGrounded = false;
			bPrevGrounded = false;
			PrevFloorHit = TEXT("none");
			const float GravityZ = Move->GetGravityZ();
			const float GravityAccel = GravityZ < 0.f ? -GravityZ : 980.f;
			if (bJumpAnimationActive)
			{
				JumpAnimationRemaining = EstimateBallisticTimeToHeight(
					Loc.Z, JumpAnimationStartZ, VerticalVelocity, GravityAccel);
			}
			VerticalVelocity = FMath::Max(
				VerticalVelocity - GravityAccel * DeltaSeconds, -MaxFallSpeed);
			Move->Velocity.Z = VerticalVelocity;
			return;
		}
	}

	const float HalfHeight = GetCapsuleComponent() != nullptr
		? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
	float GroundCenterZ = static_cast<float>(GroundZ) + HalfHeight + GroundClearance;

	// Pavimento fisico: trace da SOPRA la testa verso il basso. Partire dal
	// centro capsula non trovava il pavimento della villa quando il pawn era
	// gia' sotto di esso (DEM piu' basso) e il player restava sprofondato.
	// In salita si accetta solo un gradino (MaxStepUp); in caduta atterra solo
	// su cio' che e' ai piedi o sotto (2 cm di tolleranza).
	FString FloorHit;
	float FloorZ = 0.f;
	bool bPhysicalFloor = TracePhysicalFloor(Loc, HalfHeight,
		bGrounded ? MaxStepUp : 2.f, FloorZ, &FloorHit);
	const float FeetZ = Loc.Z - HalfHeight;
	if (bGrounded)
	{
		// Recovery: se siamo sprofondati dentro un pavimento (il trace con MaxStepUp
		// non lo vede perche' il pavimento e' > MaxStepUp sopra i piedi), prova con
		// una finestra piu' ampia ma accetta SOLO un pavimento sopra i piedi.
		// Se il trace ha gia' trovato un pavimento a livello piedi o sotto (normale
		// appoggio/terreno), NON recuperare su top di mobili: evita hover ~80cm.
		const bool bFloorBelowFeet = bPhysicalFloor && (FloorZ < FeetZ + 1.f);
		if (!bPhysicalFloor)
		{
			float RecoverZ = 0.f;
			FString RecoverHit;
			// Finestra ampia: il pawn puo' essere stato spinto sotto lo slab dal DEM
			// (delta tipico 100-180cm). Accetta solo piani strutturali, non mobili.
			if (TracePhysicalFloor(Loc, HalfHeight, 260.f, RecoverZ, &RecoverHit)
				&& RecoverZ > FeetZ + 1.f)
			{
				const bool bStructural = RecoverHit.Contains(TEXT("VillaGroundSlab"))
					|| RecoverHit.Contains(TEXT("VillaSlabS"))
					|| RecoverHit.Contains(TEXT("VillaSlabN"))
					|| RecoverHit.Contains(TEXT("VillaStepWalk"))
					|| RecoverHit.Contains(TEXT("VillaFloor"));
				if (bStructural)
				{
					bPhysicalFloor = true;
					FloorZ = RecoverZ;
					FloorHit = RecoverHit + TEXT("(recover)");
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Floor] RECOVER-UP phys struct hit=%s floorZ=%.0f feetZ=%.0f delta=%.0f"),
						*FloorHit, FloorZ, FeetZ, FloorZ - FeetZ));
				}
				else
				{
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Floor] RECOVER-UP ignored non-struct hit=%s floorZ=%.0f feetZ=%.0f"),
						*RecoverHit, RecoverZ, FeetZ));
				}
			}
		}
		else if (bFloorBelowFeet)
		{
			// Pavimento/terreno trovato sotto i piedi: cerca un vero pavimento
			// strutturale (box/slab) sopra i piedi, ignorando mesh di arredi.
			float RecoverZ = 0.f;
			FString RecoverHit;
			if (TracePhysicalFloor(Loc, HalfHeight, 90.f, RecoverZ, &RecoverHit)
				&& RecoverZ > FeetZ + 1.f)
			{
				const bool bStructural = RecoverHit.Contains(TEXT("VillaGroundSlab"))
					|| RecoverHit.Contains(TEXT("VillaSlabS"))
					|| RecoverHit.Contains(TEXT("VillaSlabN"))
					|| RecoverHit.Contains(TEXT("VillaStepWalk"))
					|| RecoverHit.Contains(TEXT("VillaFloor"));
				if (bStructural)
				{
					bPhysicalFloor = true;
					FloorZ = RecoverZ;
					FloorHit = RecoverHit + TEXT("(recover)");
				}
			}
		}
	}
	if (bPhysicalFloor)
	{
		// Il pavimento FISICO vince sempre sul DEM: dentro la villa il DEM e'
		// inclinato e puo' passare sopra o sotto il pavimento piatto (sprofondare
		// o galleggiare e sbattere la testa negli architravi).
		GroundCenterZ = FloorZ + HalfHeight + GroundClearance;
	}
	else
	{
		// Nessun pavimento fisico nella finestra di passo: ma potremmo essere
		// sospesi sul DEM sopra un pavimento reale piu' in basso (caso villa:
		// DEM inclinato sopra lo slab, o collisione casa non pronta allo spawn).
		// Cerca un pavimento strutturale sotto i piedi (fino a 350cm).
		float BelowZ = 0.f;
		FString BelowHit;
		if (TracePhysicalFloor(Loc, HalfHeight, -2.f, BelowZ, &BelowHit))
		{
			const float BelowFeetGap = FeetZ - BelowZ;
			const bool bStructuralBelow = BelowHit.Contains(TEXT("VillaGroundSlab"))
				|| BelowHit.Contains(TEXT("VillaSlabS"))
				|| BelowHit.Contains(TEXT("VillaSlabN"))
				|| BelowHit.Contains(TEXT("VillaStepWalk"))
				|| BelowHit.Contains(TEXT("VillaFloor"))
				|| BelowHit.Contains(TEXT("Ground"));
			if (bStructuralBelow && BelowFeetGap > 2.f && BelowFeetGap < 350.f)
			{
				bPhysicalFloor = true;
				FloorZ = BelowZ;
				FloorHit = BelowHit + TEXT("(below)");
				GroundCenterZ = FloorZ + HalfHeight + GroundClearance;
			}
		}
	}

	// Cambio pavimento (slab <-> terrain <-> altro): utile per diagnosticare
	// passaggi villa/esterno e "snap" su collider diversi.
	if (bGrounded && bPhysicalFloor && !FloorHit.IsEmpty() && FloorHit != PrevFloorHit)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Ground] FLOOR-CHANGE prev=%s now=%s floorZ=%.0f feetZ=%.0f demZ=%.0f"),
			PrevFloorHit.IsEmpty() ? TEXT("none") : *PrevFloorHit,
			*FloorHit, FloorZ, FeetZ, static_cast<float>(GroundZ)));
		PrevFloorHit = FloorHit;
	}
	if (bGrounded) { bPrevGrounded = true; }

	if (bJumpAnimationActive)
	{
		const float GravityAccel = FMath::Max(1.f, FMath::Abs(Move->GetGravityZ()));
		const float TargetZ = bPhysicalFloor
			? (FloorZ + HalfHeight + GroundClearance) : GroundCenterZ;
		JumpAnimationRemaining = EstimateBallisticTimeToHeight(
			Loc.Z, TargetZ, VerticalVelocity, GravityAccel);
	}

	// Gradini e lievi dislivelli: aggancio. Oltre la soglia il pawn si stacca
	// (caduta reale) invece di essere teletrasportato di piano.
	constexpr float SnapLimit = 180.f;
	if (bGrounded)
	{
		const float DeltaZ = GroundCenterZ - Loc.Z;
		// In salita si sale SOLO di un gradino. Se "il pavimento" e' piu' su di
		// MaxStepUp, non e' un pavimento: e' il fallback DEM che passa sopra il
		// collider vero (o un collider estraneo). Se il pavimento e' FISICO (collider
		// reale sotto i piedi, es. spawn dentro casa) e non siamo sospesi in aria,
		// riallinea: evita il personaggio "affossato" nel piano che non puo' muoversi.
		if (DeltaZ > MaxStepUp)
		{
			const bool bSunkInFloor = bPhysicalFloor && (FloorZ > Loc.Z - HalfHeight + 1.f)
				&& FMath::Abs(VerticalVelocity) < 50.f;
			if (bSunkInFloor)
			{
				const FVector V = Move ? Move->Velocity : FVector::ZeroVector;
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Ground] CORRECT reason=sunk-in-floor before=(%.0f,%.0f,%.0f) afterZ=%.0f floorZ=%.0f hit=%s vel=(%.1f,%.1f,%.1f)"),
					Loc.X, Loc.Y, Loc.Z, GroundCenterZ, FloorZ, *FloorHit, V.X, V.Y, V.Z));
				DiagSetActorLocationXY(GetActorLocation(), Loc, TEXT("sunk-in-floor"));
				Loc.Z = GroundCenterZ;
				SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
				VerticalVelocity = 0.f;
				Move->Velocity.Z = 0.f;
				bGrounded = true;
				GroundLogCooldown = FMath::Max(0.f, GroundLogCooldown - DeltaSeconds);
				return;
			}
			// Non usare questo branch come "pavimento sopra": puo' essere DEM/fallback.
			// Lascia decidere il movimento/collisione; se siamo gia' a terra su floor fisico, resta grounded.
			if (!bPhysicalFloor)
			{
				VerticalVelocity = FMath::Min(VerticalVelocity, 0.f);
				Move->Velocity.Z = FMath::Min(Move->Velocity.Z, 0.f);
				GroundLogCooldown = FMath::Max(0.f, GroundLogCooldown - DeltaSeconds);
				return;
			}
			// Salita reale oltre un gradino: stacca il pawn e lascia che la
			// gravita'/salto/collisione gestiscano (evita di restare incollati a Z
			// costante mentre il movimento XY viene bloccato da mesh/step).
			if (DeltaZ > MaxStepUp + 8.f)
			{
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Ground] TRANSITION grounded=0 reason=step-too-high deltaZ=%.0f maxStep=%.0f floorZ=%.0f phys=%d hit=%s"),
					DeltaZ, MaxStepUp, FloorZ, bPhysicalFloor ? 1 : 0, bPhysicalFloor ? *FloorHit : TEXT("none")));
				bGrounded = false;
				bPrevGrounded = false;
			}
			VerticalVelocity = FMath::Min(VerticalVelocity, 0.f);
			Move->Velocity.Z = FMath::Min(Move->Velocity.Z, 0.f);
			GroundLogCooldown = FMath::Max(0.f, GroundLogCooldown - DeltaSeconds);
			return;
		}
		if (FMath::Abs(DeltaZ) <= SnapLimit)
		{
			// Fuori dalla casa il DEM è la fonte vera del terreno. Non usare
				// il ramo HOLD della villa: su un'uscita lato sud farebbe restare
				// il pawn a quota casa e poi continuare a cadere nel vuoto.
			if (!bPhysicalFloor)
			{
				const FVector V = Move ? Move->Velocity : FVector::ZeroVector;
				if (FMath::Abs(DeltaZ) > 0.5f)
				{
					Loc.Z = GroundCenterZ;
					SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Ground] OUTDOOR-SNAP deltaZ=%.1f beforeZ=%.0f afterZ=%.0f demZ=%.0f loc=%.0f,%.0f vel=(%.1f,%.1f,%.1f)"),
						DeltaZ, Loc.Z - DeltaZ, Loc.Z, static_cast<float>(GroundZ),
						Loc.X, Loc.Y, V.X, V.Y, V.Z));
				}
				VerticalVelocity = 0.f;
				Move->Velocity.Z = 0.f;
				bGrounded = true;
				bPrevGrounded = true;
				return;
			}
			// Il teleport tocca solo Z e non passa da OnTeleported, quindi non
			// altera il CMC.
			if (FMath::Abs(DeltaZ) > 0.5f)
			{
				if (FMath::Abs(DeltaZ) > 2.0f)
				{
					const FVector V = Move ? Move->Velocity : FVector::ZeroVector;
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Ground] SNAP-Z reason=snap-z deltaZ=%.1f before=(%.0f,%.0f,%.0f) afterZ=%.0f floorZ=%.0f demZ=%.0f phys=%d hit=%s vel=(%.1f,%.1f,%.1f)"),
						DeltaZ, Loc.X, Loc.Y, Loc.Z, GroundCenterZ, FloorZ, static_cast<float>(GroundZ),
						bPhysicalFloor ? 1 : 0, bPhysicalFloor ? *FloorHit : TEXT("none"),
						V.X, V.Y, V.Z));
				}
				DiagSetActorLocationXY(GetActorLocation(), Loc, TEXT("snap-z"));
				Loc.Z = GroundCenterZ;
				SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
			}
			VerticalVelocity = 0.f;
			Move->Velocity.Z = 0.f;
		}
		else
		{
			// Il pavimento e' molto sotto (bordo/scalinata): stacca e lascia
			// agire la gravita' manuale. Ma se non c'e' pavimento fisico, potrebbe
			// essere un edificio sopra il DEM: non cadere nel vuoto DEM.
			if (!bPhysicalFloor)
			{
				VerticalVelocity = 0.f;
				Move->Velocity.Z = 0.f;
				if (GroundLogCooldown <= 0.f)
				{
					GroundLogCooldown = 2.f;
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Floor] HOLD noPhysFloor bigDeltaZ=%.0f pawnZ=%.0f demCenterZ=%.0f feetZ=%.0f loc=%.0f,%.0f,%.0f"),
						GroundCenterZ - Loc.Z, Loc.Z, GroundCenterZ, FeetZ, Loc.X, Loc.Y, Loc.Z));
				}
				else { GroundLogCooldown = FMath::Max(0.f, GroundLogCooldown - DeltaSeconds); }
				return;
			}
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Ground] TRANSITION grounded=0 reason=edge-drop deltaZ=%.0f floorZ=%.0f hit=%s"),
				GroundCenterZ - Loc.Z, FloorZ, *FloorHit));
			bGrounded = false;
			bPrevGrounded = false;
			VerticalVelocity = -120.f;
		}
		if (bGrounded)
		{
			GroundLogCooldown = FMath::Max(0.f, GroundLogCooldown - DeltaSeconds);
			return;
		}
	}

	// In aria: gravita' manuale (PhysFlying non la applica). Usiamo
	// VerticalVelocity come sorgente di verita' perche' PhysFlying/CMC puo'
	// modificare Velocity.Z.
	const float GravityZ = Move->GetGravityZ();
	const float GravityAccel = GravityZ < 0.f ? -GravityZ : 980.f;
	VerticalVelocity = FMath::Max(VerticalVelocity - GravityAccel * DeltaSeconds, -MaxFallSpeed);
	Move->Velocity.Z = VerticalVelocity;

	const float FeetZNow = Loc.Z - HalfHeight;
	const bool bNearPhysicalFloor = bPhysicalFloor && FeetZNow <= FloorZ + 6.f && FeetZNow >= FloorZ - 40.f;
	const bool bAtDemGround = !bPhysicalFloor && Loc.Z <= GroundCenterZ + 2.f;
	if (VerticalVelocity <= 0.f && (bNearPhysicalFloor || bAtDemGround || Loc.Z <= GroundCenterZ + 2.f))
	{
		// Atterraggio: mai "salire" piu' di un gradino. Se il solo fallback DEM
		// risulta molto sopra i piedi e' un dato incoerente col collider reale
		// (DEM stantio): meglio restare dove si e' che galleggiare.
		const bool bDemRise = !bPhysicalFloor && GroundCenterZ > Loc.Z + MaxStepUp;
		const float LandZ = bPhysicalFloor ? (FloorZ + HalfHeight + GroundClearance) : GroundCenterZ;
		if (!bDemRise)
		{
			const FVector V = Move ? Move->Velocity : FVector::ZeroVector;
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Ground] CORRECT reason=landing before=(%.0f,%.0f,%.0f) afterZ=%.0f floorZ=%.0f phys=%d hit=%s vel=(%.1f,%.1f,%.1f)"),
				Loc.X, Loc.Y, Loc.Z, LandZ, FloorZ, bPhysicalFloor ? 1 : 0,
				bPhysicalFloor ? *FloorHit : TEXT("none"), V.X, V.Y, V.Z));
			DiagSetActorLocationXY(GetActorLocation(), Loc, TEXT("landing"));
			Loc.Z = LandZ;
			SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
		}
		VerticalVelocity = 0.f;
		Move->Velocity.Z = 0.f;
		const bool bWasGrounded = bGrounded;
		bGrounded = true;
		if (!bWasGrounded)
		{
			// Richiede una sola volta la breve sezione di atterraggio del clip Jump.
			// La capsula e' gia' stata portata sul pavimento; la mesh completa la posa
			// di contatto prima di tornare alla locomozione.
			bLandingAnimationPending = true;
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Ground] TRANSITION grounded=1 reason=landing pawnZ=%.0f floorZ=%.0f phys=%d hit=%s"),
				Loc.Z, FloorZ, bPhysicalFloor ? 1 : 0, bPhysicalFloor ? *FloorHit : TEXT("none")));
		}
		bPrevGrounded = true;
		if (bPhysicalFloor) { PrevFloorHit = FloorHit; }

		GroundLogCooldown = FMath::Max(0.f, GroundLogCooldown - DeltaSeconds);
		if (GroundLogCooldown <= 0.f)
		{
			GroundLogCooldown = 5.f;
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Character] atterraggio pawnZ=%.0f groundZ=%.0f centerZ=%.0f phys=%d floorZ=%.0f floorHit=%s lat=%.6f lng=%.6f"),
				Loc.Z, GroundZ, GroundCenterZ, bPhysicalFloor ? 1 : 0, FloorZ,
				bPhysicalFloor ? *FloorHit : TEXT("none"), Lat, Lng));
		}
	}
}


bool AHuntixCharacter::TryAutoStepUp(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f || bTraversalActive || bInteractionLocked
		|| bSeated || bSleeping || bWardrobePreviewMode || !bGrounded
		|| !bMoveInputActive)
	{
		return false;
	}

	UWorld* World = GetWorld();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!World || !Move || !Capsule) return false;

	const double Now = World->GetTimeSeconds();
	if (Now - LastAutoStepTime < 0.22) return false;
	auto LogAutoStepFailure = [this, World](const TCHAR* Reason, const FHitResult* Hit)
	{
		static double LastLogTime = -1000.0;
		const double LogTime = World->GetTimeSeconds();
		if (LogTime - LastLogTime < 0.75) return;
		LastLogTime = LogTime;
		const UPrimitiveComponent* Component = Hit ? Hit->GetComponent() : nullptr;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[AutoStep] reject reason=%s input=(%.2f,%.2f) grounded=%d pos=(%.0f,%.0f,%.0f) hit=%s/%s object=%d pawnResponse=%d z=%.1f normalZ=%.2f"),
			Reason, LastMoveForward, LastMoveRight, bGrounded ? 1 : 0,
			GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z,
			Hit && Hit->GetActor() ? *Hit->GetActor()->GetName() : TEXT("none"),
			Component ? *Component->GetName() : TEXT("none"),
			Component ? static_cast<int32>(Component->GetCollisionObjectType()) : -1,
			Component ? static_cast<int32>(Component->GetCollisionResponseToChannel(ECC_Pawn)) : -1,
			Hit ? Hit->ImpactPoint.Z : 0.f, Hit ? Hit->ImpactNormal.Z : 0.f));
	};

	const float ForwardInput = LastMoveForward;
	const float RightInput = LastMoveRight;
	const FRotator Yaw(0.f, MoveInputYaw, 0.f);
	FVector Direction = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X) * ForwardInput
		+ FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y) * RightInput;
	Direction = Direction.GetSafeNormal2D();
	if (Direction.IsNearlyZero()) return false;

	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float StepHeightLimit = FMath::Clamp(MaxAutoStepHeight, 2.f, 50.f);
	const FVector StartLocation = GetActorLocation();
	const float FeetZ = StartLocation.Z - HalfHeight;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal2D();

	FCollisionQueryParams Params(FName(TEXT("HuntixAutoStep")), false, this);
	Params.bFindInitialOverlaps = false;
	FCollisionObjectQueryParams ObjectQuery;
	ObjectQuery.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectQuery.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectQuery.AddObjectTypesToQuery(ECC_PhysicsBody);
	const FCollisionShape CapsuleShape = FCollisionShape::MakeCapsule(Radius, HalfHeight);

	// Interroga i tipi di oggetto realmente presenti nel livello, non soltanto
	// il canale WorldStatic. Il filtro Pawn viene verificato esplicitamente:
	// così static mesh, componenti dinamici e corpi fisici sono trattati in modo
	// coerente, senza tentare di salire su componenti che ignorano il personaggio.
	FHitResult ObstacleHit;
	TArray<FHitResult> ObstacleHits;
	const FVector ProbeEnd = StartLocation + Direction * (Radius + 22.f);
	World->SweepMultiByObjectType(ObstacleHits, StartLocation, ProbeEnd,
		FQuat::Identity, ObjectQuery, CapsuleShape, Params);
	bool bFoundBlockingObstacle = false;
	for (const FHitResult& Hit : ObstacleHits)
	{
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (!Hit.bBlockingHit || !Component
			|| Component->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block
			|| FMath::Abs(Hit.ImpactNormal.Z) >= 0.65f)
		{
			continue;
		}
		ObstacleHit = Hit;
		bFoundBlockingObstacle = true;
		break;
	}
	if (!bFoundBlockingObstacle)
	{
		if (bMoveBlocked || BlockedFrameCount >= 2)
		{
			LogAutoStepFailure(TEXT("no-blocking-obstacle-object-query"),
				ObstacleHits.Num() > 0 ? &ObstacleHits[0] : nullptr);
		}
		return false;
	}

	// Campiona tre punti sulla sommità. Le query includono superfici statiche,
	// dinamiche e physics body; viene accettato soltanto un piano calpestabile
	// che blocca davvero il canale Pawn.
	float BestTopZ = -TNumericLimits<float>::Max();
	FHitResult LastTopHit;
	bool bHadTopHit = false;
	for (int32 Side = -1; Side <= 1; ++Side)
	{
		const FVector Sample = StartLocation + Direction * (Radius + 22.f)
			+ Right * (static_cast<float>(Side) * Radius * 0.45f);
		const FVector TraceStart = Sample + FVector(0.f, 0.f, -HalfHeight + StepHeightLimit + 8.f);
		const FVector TraceEnd = Sample + FVector(0.f, 0.f, -HalfHeight - 3.f);
		TArray<FHitResult> TopHits;
		World->LineTraceMultiByObjectType(TopHits, TraceStart, TraceEnd, ObjectQuery, Params);
		for (const FHitResult& TopHit : TopHits)
		{
			LastTopHit = TopHit;
			bHadTopHit = true;
			const UPrimitiveComponent* Component = TopHit.GetComponent();
			if (TopHit.ImpactNormal.Z < 0.65f || !Component
				|| Component->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block)
			{
				continue;
			}
			const float Height = TopHit.ImpactPoint.Z - FeetZ;
			if (Height >= 2.f && Height <= StepHeightLimit)
			{
				BestTopZ = FMath::Max(BestTopZ, TopHit.ImpactPoint.Z);
			}
		}
	}
	if (BestTopZ <= -TNumericLimits<float>::Max() * 0.5f)
	{
		LogAutoStepFailure(bHadTopHit ? TEXT("top-not-walkable-or-pawn-ignored")
			: TEXT("no-top-hit-any-object-type"), bHadTopHit ? &LastTopHit : &ObstacleHit);
		return false;
	}

	const float TargetCenterZ = BestTopZ + HalfHeight + GroundClearance + 2.f;
	const float Rise = TargetCenterZ - StartLocation.Z;
	if (Rise < 2.f || Rise > StepHeightLimit + GroundClearance + 2.1f) return false;

	const FVector TargetLocation = StartLocation + Direction * (Radius + 22.f)
		+ FVector(0.f, 0.f, TargetCenterZ - StartLocation.Z);
	auto HasExpectedSupport = [this, World, HalfHeight, BestTopZ, &Params, &ObjectQuery](
		const FVector& Candidate, FHitResult& OutSupportHit)
	{
		const FVector TraceStart = Candidate + FVector(0.f, 0.f, HalfHeight + 45.f);
		const FVector TraceEnd = Candidate - FVector(0.f, 0.f, HalfHeight + 400.f);
		TArray<FHitResult> SupportHits;
		World->LineTraceMultiByObjectType(SupportHits, TraceStart, TraceEnd,
			ObjectQuery, Params);
		const float FeetZ = Candidate.Z - HalfHeight;
		for (const FHitResult& Hit : SupportHits)
		{
			const UPrimitiveComponent* Component = Hit.GetComponent();
			if (Hit.ImpactNormal.Z < 0.65f
				|| FMath::Abs(Hit.ImpactPoint.Z - BestTopZ) > 6.f
				|| !Component
				|| Component->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block)
			{
				continue;
			}
			OutSupportHit = Hit;
			return FeetZ >= Hit.ImpactPoint.Z + GroundClearance - 1.f
				&& FeetZ <= Hit.ImpactPoint.Z + GroundClearance + 6.f;
		}
		return false;
	};

	FHitResult DestinationSupportHit;
	if (!HasExpectedSupport(TargetLocation, DestinationSupportHit))
	{
		LogAutoStepFailure(TEXT("no-support-at-destination"),
			DestinationSupportHit.GetComponent() ? &DestinationSupportHit : &LastTopHit);
		return false;
	}

	// Mantiene gli sweep della capsula: l'auto-step non può attraversare
	// soffitti, pareti o altri collider durante il sollevamento e l'avanzamento.
	FHitResult LiftHit;
	const FVector LiftedLocation(StartLocation.X, StartLocation.Y, TargetCenterZ);
	SetActorLocation(LiftedLocation, true, &LiftHit, ETeleportType::None);
	if (GetActorLocation().Z < TargetCenterZ - 2.f)
	{
		LogAutoStepFailure(TEXT("lift-blocked"), &LiftHit);
		SetActorLocation(StartLocation, false, nullptr, ETeleportType::None);
		return false;
	}

	FHitResult ForwardHit;
	SetActorLocation(TargetLocation, true, &ForwardHit, ETeleportType::None);
	const FVector FinalLocation = GetActorLocation();
	if (FVector::Dist(FinalLocation, TargetLocation) > 3.f)
	{
		LogAutoStepFailure(TEXT("forward-blocked"), &ForwardHit);
		SetActorLocation(StartLocation, false, nullptr, ETeleportType::None);
		return false;
	}
	FHitResult FinalSupportHit;
	if (!HasExpectedSupport(FinalLocation, FinalSupportHit))
	{
		LogAutoStepFailure(TEXT("no-support-after-move"),
			FinalSupportHit.GetComponent() ? &FinalSupportHit : &LastTopHit);
		SetActorLocation(StartLocation, false, nullptr, ETeleportType::None);
		return false;
	}

	Move->Velocity.Z = 0.f;
	VerticalVelocity = 0.f;
	bGrounded = true;
	bPrevGrounded = true;
	BlockedFrameCount = 0;
	bMoveBlocked = false;
	LastAutoStepTime = Now;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[AutoStep] success height=%.1fcm rise=%.1f direction=%.2f,%.2f pos=%.0f,%.0f,%.0f"),
		BestTopZ - FeetZ, Rise, Direction.X, Direction.Y,
		GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z));
	return true;
}
void AHuntixCharacter::UpdateBlockedMovement(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move == nullptr || DeltaSeconds <= 0.f)
	{
		return;
	}

	const FVector Pos = GetActorLocation();
	const FVector VelocityXY(Move->Velocity.X, Move->Velocity.Y, 0.f);
	const float Speed2D = VelocityXY.Size();

	// Nessun input (o input troppo debole): la frenata manuale in
	// UpdateVerticalMovement ha gia' azzerato/attenuato la velocita'.
	// Uscire dallo stato di blocco e' importante per ripartire subito
	// quando l'ostacolo viene superato.
	const bool bHasMoveInput = !FMath::IsNearlyZero(LastMoveForward, 0.05f)
		|| !FMath::IsNearlyZero(LastMoveRight, 0.05f);
	if (!bHasMoveInput)
	{
		if (bMoveBlocked)
		{
			const double NowS = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[BLOCKED] clear reason=no-input pos=%.0f,%.0f,%.0f speed=%.1f frames=%d t=%.2f"),
				Pos.X, Pos.Y, Pos.Z, Speed2D, BlockedFrameCount, NowS));
			LastBlockedLogS = NowS;
		}
		bMoveBlocked = false;
		BlockedFrameCount = 0;
		LastFramePos = Pos;
		LastFrameTime = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
		bHasLastFramePos = true;
		return;
	}

	if (!bHasLastFramePos)
	{
		LastFramePos = Pos;
		LastFrameTime = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
		bHasLastFramePos = true;
		return;
	}

	// dt del frame (non quello del trace a 0.15s): se il motore clampa
	// DeltaSeconds, il tempo di world reale e' piu' affidabile per confrontare
	// spostamento e velocita'.
	const double NowS = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const float FrameDt = (LastFrameTime > 0.0)
		? FMath::Clamp(static_cast<float>(NowS - LastFrameTime), 0.001f, 0.2f)
		: DeltaSeconds;
	const FVector FrameDeltaXY(Pos.X - LastFramePos.X, Pos.Y - LastFramePos.Y, 0.f);
	const float Moved = FrameDeltaXY.Size();
	const float Expected = Speed2D * FrameDt;
	// Soglia proporzionale alla velocita' attesa: una camminata normale
	// percorre ~Expected ogni frame; se si muove meno del 30% (e comunque
	// meno di 1.5 cm) e' un urto reale contro la geometria.
	const float BlockThreshold = FMath::Min(1.5f, Expected * 0.30f);
	const bool bBlockedThisFrame = Speed2D > 80.f && Moved < BlockThreshold;

	if (!bBlockedThisFrame)
	{
		if (bMoveBlocked)
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[BLOCKED] clear reason=moving pos=%.0f,%.0f,%.0f speed=%.1f dPos=%.1f t=%.2f"),
				Pos.X, Pos.Y, Pos.Z, Speed2D, Moved, NowS));
			LastBlockedLogS = NowS;
		}
		bMoveBlocked = false;
		BlockedFrameCount = 0;
	}
	else
	{
		++BlockedFrameCount;
		// Tre frame consecutivi evitano falsi positivi all'avvio (velocita'
		// ancora bassa e primo frame di integrazione). Dopo, l'azione e'
		// per-frame: la velocita' non ha il tempo di risalire a 190.
		if (BlockedFrameCount >= 3)
		{
			const bool bJustEntered = !bMoveBlocked;
			bMoveBlocked = true;
			Move->Velocity.Z = FMath::Min(Move->Velocity.Z, 0.f);

			// Azzera SOLO XY: Z e' gestita da UpdateVerticalMovement.
			Move->Velocity.X = 0.f;
			Move->Velocity.Y = 0.f;

			if (bJustEntered || (NowS - LastBlockedLogS) > 0.7)
			{
				LastBlockedLogS = NowS;
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[BLOCKED] %s pos=%.0f,%.0f,%.0f in=(%.2f,%.2f) "
						"velBefore=(%.1f,%.1f) speed=%.1f dPos=%.1f frames=%d dt=%.3f t=%.2f"),
					bJustEntered ? TEXT("start") : TEXT("hold"),
					Pos.X, Pos.Y, Pos.Z, LastMoveForward, LastMoveRight,
					VelocityXY.X, VelocityXY.Y, Speed2D, Moved, BlockedFrameCount,
					FrameDt, NowS));
			}
		}
	}

	LastFramePos = Pos;
	LastFrameTime = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
}

bool AHuntixCharacter::UpdateTraversal(float DeltaSeconds)
{
	if (!bTraversalActive) return false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		bTraversalActive = false;
		return false;
	}
	TraversalElapsed += FMath::Max(0.f, DeltaSeconds);
	const float Alpha = (TraversalDuration > 0.f)
		? FMath::Clamp(TraversalElapsed / TraversalDuration, 0.f, 1.f) : 1.f;
	const float Smooth = Alpha * Alpha * (3.f - 2.f * Alpha);
	FVector Target = FMath::Lerp(TraversalStart, TraversalTarget, Smooth);
	Target.Z += TraversalArcHeight * (4.f * Alpha * (1.f - Alpha));
	Move->Velocity.X = 0.f;
	Move->Velocity.Y = 0.f;
	Move->Velocity.Z = 0.f;
	VerticalVelocity = 0.f;
	const FVector Prev = GetActorLocation();
	FHitResult SweepHit;
	SetActorLocation(Target, true, &SweepHit, ETeleportType::None);
	const FVector Actual = GetActorLocation();
	const float Moved = FVector::Dist2D(Actual, Prev);
	const float Expected = FVector::Dist2D(Target, Prev);
	const bool bTraversalStalled = Alpha > 0.35f && SweepHit.bBlockingHit
		&& Moved < FMath::Max(8.f, Expected * 0.25f);
	TraversalBlockedFrames = bTraversalStalled ? (TraversalBlockedFrames + 1) : 0;
	// Una singola collisione di sweep puo' essere transitoria (spigoli/gradini).
	// Interrompi solo dopo piu' frame consecutivi realmente bloccati.
	if (Alpha >= 1.f || TraversalBlockedFrames >= 4)
	{
		FVector Land = Actual;
		const UCapsuleComponent* Cap = GetCapsuleComponent();
		const float HalfH = Cap ? Cap->GetScaledCapsuleHalfHeight() : 88.f;
		float FloorZ = 0.f;
		const bool bLanded = TracePhysicalFloor(FVector(Actual.X, Actual.Y, Actual.Z + 120.f), HalfH, 320.f, FloorZ);
		if (bLanded)
		{
			Land.Z = FloorZ + HalfH + 2.f;
			SetActorLocation(Land, true, nullptr, ETeleportType::None);
		}
		bTraversalActive = false;
		TraversalBlockedFrames = 0;
		TraversalAnim = nullptr;
		CurrentAnimState = 255;
		bGrounded = bLanded;
		VerticalVelocity = 0.f;
		if (Move)
		{
			Move->Velocity = FVector::ZeroVector;
		}
		LastTraversalTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Traversal] end pos=%.0f,%.0f,%.0f alpha=%.2f blocked=%d landed=%d t=%.2f"),
			Land.X, Land.Y, Land.Z, Alpha, SweepHit.bBlockingHit ? 1 : 0, bLanded ? 1 : 0, LastTraversalTime));
	}
	return true;
}

bool AHuntixCharacter::TryStartTraversal(float DeltaSeconds)
{
	if (bTraversalActive || bInteractionLocked || bSeated || bSleeping || bWardrobePreviewMode) return false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	UWorld* World = GetWorld();
	if (!Move || !World || !bGrounded) return false;
	const float Speed2D = FVector(Move->Velocity.X, Move->Velocity.Y, 0.f).Size();
	const bool bHasIntent = bMoveInputActive
		|| !FMath::IsNearlyZero(LastMoveForward, 0.05f)
		|| !FMath::IsNearlyZero(LastMoveRight, 0.05f)
		|| Speed2D > 30.f;
	if (!bHasIntent) return false;
	const double NowS = World->GetTimeSeconds();
	if (NowS - LastTraversalTime < 0.8) return false;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	const float HalfH = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 88.f;
	const float Radius = Capsule ? Capsule->GetScaledCapsuleRadius() : 34.f;
	const FVector Loc = GetActorLocation();
	const float FeetZ = Loc.Z - HalfH;
	const FRotator ControlYaw(0.f, GetControlRotation().Yaw, 0.f);
	FVector Dir = (FRotationMatrix(ControlYaw).GetUnitAxis(EAxis::X) * LastMoveForward
		+ FRotationMatrix(ControlYaw).GetUnitAxis(EAxis::Y) * LastMoveRight).GetSafeNormal2D();
	if (Dir.IsNearlyZero()) Dir = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal2D();
	FCollisionQueryParams Params(FName(TEXT("HuntixTraversal")), false, this);

	bool bWallAhead = false;
	for (float ZOff : { 20.f, 55.f, 95.f })
	{
		for (int32 Lat = -1; Lat <= 1; ++Lat)
		{
			const FVector Start = Loc + Right * (Lat * Radius * 0.4f) + FVector(0.f, 0.f, -HalfH + ZOff);
			const FVector End = Start + Dir * (Radius + 70.f);
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
			{
				bWallAhead = true;
				break;
			}
		}
		if (bWallAhead) break;
	}
	// Il comando e' esplicito: non serve attendere che la collisione
	// abbia gia' fermato il personaggio. Basta un ostacolo rilevato davanti.
	if (!bWallAhead) return false;

	float ObstacleTopZ = -1e9f;
	for (float D = Radius + 6.f; D <= Radius + 95.f; D += 14.f)
	{
		for (int32 Lat = -1; Lat <= 1; ++Lat)
		{
			const FVector Base = Loc + Dir * D + Right * (Lat * Radius * 0.45f);
			const FVector Start = Base + FVector(0.f, 0.f, 160.f);
			const FVector End = Base - FVector(0.f, 0.f, 220.f);
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params)
				&& Hit.ImpactPoint.Z > FeetZ + MaxStepUp + 5.f
				&& Hit.ImpactPoint.Z < FeetZ + 190.f)
			{
				ObstacleTopZ = FMath::Max(ObstacleTopZ, Hit.ImpactPoint.Z);
			}
		}
	}

	const bool bFoundObstacle = ObstacleTopZ > -1e8f;
	const float Height = bFoundObstacle ? (ObstacleTopZ - FeetZ) : 0.f;
	const bool bTallObstacle = bFoundObstacle && Height > MaxStepUp + 8.f && Height <= 185.f;
	// Gli ostacoli bassi che rientrano nel normale step height restano gestiti
	// dal movimento; per un vault serve un ostacolo basso ma realmente bloccante.
	const bool bLowObstacleBlock = !bTallObstacle && bWallAhead
		&& (bMoveBlocked || BlockedFrameCount >= 1 || Speed2D < 90.f);
	if (!bTallObstacle && !bLowObstacleBlock) return false;

	auto LoadRole = [](FName Role, TObjectPtr<UAnimSequence>& Cache) -> UAnimSequence*
	{
		if (!Cache)
		{
			Cache = UHuntixAnimRegistry::GetRoleSequence(Role);
		}
		return Cache.Get();
	};

	FString Kind;
	float ForwardDist = 95.f;
	float ArcHeight = 0.f;
	float Duration = 0.9f;
	float PlayRate = 1.5f;
	if (bTallObstacle && Height > 125.f)
	{
		Kind = TEXT("jump");
		TraversalAnim = LoadRole(TEXT("traversal.jump_forward"), TraversalJumpAnim);
		ForwardDist = Radius + 120.f;
		ArcHeight = FMath::Clamp(Height + 35.f, 100.f, 190.f);
		Duration = 1.1f;
		PlayRate = UHuntixAnimRegistry::GetRolePlayRate(TEXT("traversal.jump_forward"));
	}
	else
	{
		Kind = TEXT("vault");
		TraversalAnim = LoadRole(TEXT("traversal.vault"), TraversalVaultAnim);
		ForwardDist = Radius + (bTallObstacle ? 95.f : 85.f);
		ArcHeight = bTallObstacle ? FMath::Clamp(Height + 45.f, 80.f, 150.f) : 70.f;
		Duration = bTallObstacle ? 1.05f : 0.95f;
		PlayRate = UHuntixAnimRegistry::GetRolePlayRate(TEXT("traversal.vault"));
	}
	if (!TraversalAnim) return false;

	const FVector LandXY = Loc + Dir * ForwardDist;
	float LandingFloorZ = FeetZ;
	float LandFloorZ = 0.f;
	FString LandHit;
	const bool bHasLanding = TracePhysicalFloor(FVector(LandXY.X, LandXY.Y, Loc.Z + 80.f), HalfH, 260.f, LandFloorZ, &LandHit);
	if (bHasLanding)
	{
		LandingFloorZ = LandFloorZ;
	}
	else
	{
		LandingFloorZ = ObstacleTopZ;
	}
	const FVector Target(LandXY.X, LandXY.Y, LandingFloorZ + HalfH + 2.f);
	if (FVector::Dist2D(Target, Loc) < 12.f) return false;
	if (!bHasLanding && bTallObstacle) return false;
	if (bLowObstacleBlock && !bHasLanding) return false;

	bTraversalActive = true;
	TraversalBlockedFrames = 0;
	TraversalElapsed = 0.f;
	TraversalDuration = Duration;
	TraversalArcHeight = ArcHeight;
	TraversalStart = Loc;
	TraversalTarget = Target;
	bMoveBlocked = false;
	BlockedFrameCount = 0;
	bGrounded = false;
	Move->Velocity = FVector::ZeroVector;
	VerticalVelocity = 0.f;
	CurrentAnimState = 6;
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (MeshComp)
	{
		MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		MeshComp->PlayAnimation(TraversalAnim, false);
		if (UAnimSingleNodeInstance* Single = MeshComp->GetSingleNodeInstance())
		{
			Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
			const FName RoleName = (Kind == TEXT("jump")) ? TEXT("traversal.jump_forward") : TEXT("traversal.vault");
			int32 StartFrame = 0, EndFrame = 0;
			if (UHuntixAnimRegistry::GetRoleFrameRange(RoleName, StartFrame, EndFrame))
			{
				const int32 NumSamples = FMath::Max(2, TraversalAnim->GetNumberOfSampledKeys());
				const double FrameDur = FMath::Max(0.001, TraversalAnim->GetSamplingFrameRate().AsInterval());
				const float StartTime = static_cast<float>(FMath::Clamp(StartFrame, 0, NumSamples - 1) * FrameDur);
				const int32 EndFrameExclusive = FMath::Clamp(EndFrame + 1, 1, NumSamples);
				const float EndTime = FMath::Min(static_cast<float>(EndFrameExclusive * FrameDur),
					static_cast<float>(TraversalAnim->GetPlayLength()));
				const float SegLen = FMath::Max(0.01f, EndTime - StartTime);
				Single->SetPosition(StartTime, false);
				MeshComp->SetPlayRate(SegLen / FMath::Max(0.1f, TraversalDuration));
			}
			else
			{
				MeshComp->SetPlayRate(PlayRate);
			}
		}
		else
		{
				MeshComp->SetPlayRate(PlayRate);
		}
	}
	LastTraversalTime = NowS;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Traversal] start kind=%s height=%.1f arc=%.1f dist=%.1f dur=%.2f rate=%.2f pos=%.0f,%.0f,%.0f target=%.0f,%.0f,%.0f"),
		*Kind, Height, ArcHeight, FVector::Dist2D(Target, Loc), Duration, PlayRate,
		Loc.X, Loc.Y, Loc.Z, Target.X, Target.Y, Target.Z));
	return true;
}

bool AHuntixCharacter::TracePhysicalFloor(const FVector& Loc, float HalfHeight,
	float MaxUp, float& OutFloorZ, FString* OutHitName) const
{
	UWorld* World = GetWorld();
	if (World == nullptr) return false;

	FCollisionQueryParams Params(FName(TEXT("HuntixGroundTrace")), false, this);
	Params.bReturnPhysicalMaterial = false;
	// Partenza SOPRA la testa: trova il pavimento anche se il pawn e' sotto di
	// esso (spawn/teleport con DEM inclinato che lo faceva sprofondare).
	// Fine trace profonda (400cm sotto i piedi): copre il caso in cui il pawn
	// resta sospeso ~170cm sopra il pavimento (spawn prima che la casa abbia
	// collisione / DEM incoerente) senza perdere il pavimento reale.
	const FVector TraceStart = Loc + FVector(0.f, 0.f, HalfHeight + 45.f);
	const FVector TraceEnd = Loc - FVector(0.f, 0.f, HalfHeight + 400.f);
	TArray<FHitResult> Hits;
	World->LineTraceMultiByChannel(Hits, TraceStart, TraceEnd, ECC_WorldStatic, Params);
	// Sweep di backup: alcuni box possono non rispondere al line trace in certi stati.
	if (Hits.Num() == 0)
	{
		const FCollisionShape Sweep = FCollisionShape::MakeSphere(18.f);
		World->SweepMultiByChannel(Hits, TraceStart, TraceEnd, FQuat::Identity, ECC_WorldStatic, Sweep, Params);
	}

	const float HeadZ = Loc.Z + HalfHeight + 2.f;
	const float FeetZNow = Loc.Z - HalfHeight;
	// Si puo' salire solo di MaxUp: una superficie 80-180 cm sopra i piedi non
	// e' un gradino, e' un collider estraneo (tetto di un edificio OSM dentro
	// la villa). Prendiamo il piano piu' alto fra quelli raggiungibili.
	const float MaxZ = FMath::Min(HeadZ, FeetZNow + FMath::Max(0.f, MaxUp));
	const FHitResult* Best = nullptr;
	const FHitResult* BestStructural = nullptr;
	auto IsStructural = [](const FHitResult& Hit) -> bool
	{
		const FString CompName = Hit.GetComponent() != nullptr ? Hit.GetComponent()->GetName() : FString();
		const FString ActorName = Hit.GetActor() != nullptr ? Hit.GetActor()->GetName() : FString();
		const auto Has = [&](const TCHAR* Needle)
			{ return CompName.Contains(Needle) || ActorName.Contains(Needle); };
		// I box generici della casa sono muri, soffitti, parapetti o box tecnici:
		// nessuno deve essere promosso a pavimento per IsA(UBoxComponent).
		// Sono ammessi solo i nomi dei piani/gradini costruiti per il passo.
		return Has(TEXT("VillaGroundSlab")) || Has(TEXT("VillaSlabS"))
			|| Has(TEXT("VillaSlabN")) || Has(TEXT("VillaStepWalk"))
			|| Has(TEXT("VillaFloor")) || Has(TEXT("Ground"));
	};
	for (const FHitResult& Hit : Hits)
	{
		// Solo superfici calpestabili (non pareti/soffitti).
		if (Hit.ImpactNormal.Z < 0.35f) continue;
		// Mai un piano sopra la testa: il solaio superiore non e' il pavimento.
		// Si scarta l'hit e si continua: sotto un soppalco basso il pavimento
		// vero e' piu' giu'.
		if (Hit.ImpactPoint.Z > HeadZ) continue;
		// Fuori portata a gradino: non ci si sale camminando.
		if (Hit.ImpactPoint.Z > MaxZ) continue;
		if (IsStructural(Hit))
		{
			if (BestStructural == nullptr || Hit.ImpactPoint.Z > BestStructural->ImpactPoint.Z)
				BestStructural = &Hit;
		}
		else if (Best == nullptr || Hit.ImpactPoint.Z > Best->ImpactPoint.Z)
		{
			Best = &Hit;
		}
	}
	// Preferisci pavimenti/slab/gradini rispetto ai top di mobili (tavoli ecc.).
	FHitResult BestCopy;
	if (BestStructural != nullptr)
	{
		Best = BestStructural;
	}
	// Caso villa: il terrain mesh puo' stare SOPRA lo slab della casa (stessa XY).
	// Se il miglior hit e' terreno/non-strutturale, cerca uno slab strutturale
	// subito sotto (anche oltre MaxZ di passo, entro 250cm sotto i piedi).
	if (Best != nullptr && BestStructural == nullptr)
	{
		const FString BestComp = Best->GetComponent() ? Best->GetComponent()->GetName() : FString();
		const FString BestActor = Best->GetActor() ? Best->GetActor()->GetName() : FString();
		const bool bBestIsTerrain = BestComp.Contains(TEXT("Terrain")) || BestActor.Contains(TEXT("WorldBuilder"));
		if (bBestIsTerrain)
		{
			for (const FHitResult& Hit : Hits)
			{
				if (Hit.ImpactNormal.Z < 0.35f) continue;
				if (Hit.ImpactPoint.Z > HeadZ) continue;
				if (Hit.ImpactPoint.Z < FeetZNow - 250.f) continue;
				if (!IsStructural(Hit)) continue;
				if (Hit.ImpactPoint.Z > Best->ImpactPoint.Z + 2.f) continue;
				if (BestStructural == nullptr || Hit.ImpactPoint.Z > BestStructural->ImpactPoint.Z)
					BestStructural = &Hit;
			}
			if (BestStructural != nullptr)
			{
				// Log diagnostico throttled: questa condizione e' vera per molti
				// frame consecutivi (terreno sopra lo slab) e spammava il log.
				static double LastSlabLogS = -100.0;
				const double SlabNowS = FPlatformTime::Seconds();
				if (SlabNowS - LastSlabLogS > 8.0)
				{
					LastSlabLogS = SlabNowS;
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Floor] prefer slab under terrain terrainZ=%.0f slabZ=%.0f slab=%s/%s"),
						Best->ImpactPoint.Z, BestStructural->ImpactPoint.Z,
						BestStructural->GetActor() ? *BestStructural->GetActor()->GetName() : TEXT("null"),
						BestStructural->GetComponent() ? *BestStructural->GetComponent()->GetName() : TEXT("null")));
				}
				Best = BestStructural;
			}
			else
			{
				TArray<FHitResult> Hits2;
				FCollisionQueryParams P2(FName(TEXT("HuntixGroundTrace2")), false, this);
				P2.AddIgnoredActor(Best->GetActor());
				World->LineTraceMultiByChannel(Hits2, TraceStart, TraceEnd, ECC_WorldStatic, P2);
				for (const FHitResult& Hit : Hits2)
				{
					if (Hit.ImpactNormal.Z < 0.35f) continue;
					if (Hit.ImpactPoint.Z > HeadZ) continue;
					if (Hit.ImpactPoint.Z < FeetZNow - 250.f) continue;
					if (Hit.ImpactPoint.Z > FeetZNow + FMath::Max(0.f, MaxUp)) continue;
					if (!IsStructural(Hit)) continue;
					if (BestStructural == nullptr || Hit.ImpactPoint.Z > BestStructural->ImpactPoint.Z)
						BestStructural = &Hit;
				}
				if (BestStructural != nullptr)
				{
					BestCopy = *BestStructural; // copia: Hits2 esce dallo scope
					BestStructural = &BestCopy;
					static double LastSlabLog2S = -100.0;
					const double Slab2NowS = FPlatformTime::Seconds();
					if (Slab2NowS - LastSlabLog2S > 8.0)
					{
						LastSlabLog2S = Slab2NowS;
						FHuntixAndroidBridge::Diag(FString::Printf(
							TEXT("[Floor] slab under terrain pass2 terrainZ=%.0f slabZ=%.0f slab=%s/%s"),
							Best->ImpactPoint.Z, BestStructural->ImpactPoint.Z,
							BestStructural->GetActor() ? *BestStructural->GetActor()->GetName() : TEXT("null"),
							BestStructural->GetComponent() ? *BestStructural->GetComponent()->GetName() : TEXT("null")));
					}
					Best = BestStructural;
				}
			}
		}
	}
	if (Best == nullptr)
	{
		// Diag throttled: spiega perche' nessun pavimento e' stato agganciato.
		static double LastNoFloorLogS = -100.0;
		const double NowS = FPlatformTime::Seconds();
		if (NowS - LastNoFloorLogS > 2.0)
		{
			LastNoFloorLogS = NowS;
			FString TopHits;
			const int32 N = FMath::Min(Hits.Num(), 4);
			for (int32 i = 0; i < N; ++i)
			{
				const FHitResult& H = Hits[i];
				TopHits += FString::Printf(TEXT("[%s/%s z=%.0f nz=%.2f st=%d]"),
					H.GetActor() ? *H.GetActor()->GetName() : TEXT("null"),
					H.GetComponent() ? *H.GetComponent()->GetName() : TEXT("null"),
					H.ImpactPoint.Z, H.ImpactNormal.Z, H.bStartPenetrating ? 1 : 0);
			}
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Floor] NOHIT hits=%d feetZ=%.0f maxZ=%.0f headZ=%.0f maxUp=%.0f loc=%.0f,%.0f,%.0f %s"),
				Hits.Num(), FeetZNow, MaxZ, HeadZ, MaxUp, Loc.X, Loc.Y, Loc.Z, *TopHits));
		}
		return false;
	}

	OutFloorZ = static_cast<float>(Best->ImpactPoint.Z);
	if (OutHitName != nullptr)
	{
		*OutHitName = FString::Printf(TEXT("%s/%s"),
			Best->GetActor() != nullptr ? *Best->GetActor()->GetName() : TEXT("null"),
			Best->GetComponent() != nullptr ? *Best->GetComponent()->GetName() : TEXT("null"));
	}
	return true;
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

void AHuntixCharacter::DiagSetActorLocationXY(const FVector& OldLoc,
	const FVector& NewLoc, const TCHAR* Tag)
{
	// Registra SEMPRE la correzione (usata dalla diagnostica per-frame).
	bDiagPosCorrectedThisFrame = true;
	DiagCorrectionCountThisFrame++;
	DiagCorrectionReason = Tag ? FString(Tag) : FString(TEXT("unknown"));
	DiagCorrectionFrom = OldLoc;
	DiagCorrectionTo = NewLoc;

	const float XYDelta = FVector(NewLoc.X - OldLoc.X, NewLoc.Y - OldLoc.Y, 0.f).Size();
	const double NowS = FPlatformTime::Seconds();
	// Log immediato della correzione (posizione + velocita' + motivo), anche se
	// solo Z: e' una prova esplicita di SetActorLocation/correzione posizione.
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector V = Move ? Move->Velocity : FVector::ZeroVector;
	const bool bXY = XYDelta > 0.5f;
	if (bXY && (NowS - LastXYRewriteLogS) < 0.25) return; // anti-spam XY
	if (bXY) LastXYRewriteLogS = NowS;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[POS-CORRECT] tag=%s xy=%d old=(%.1f,%.1f,%.1f) new=(%.1f,%.1f,%.1f) dXY=%.1f dZ=%.1f "
			"vel=(%.1f,%.1f,%.1f) joy=(%.2f,%.2f) mode=%d grounded=%d t=%.2f"),
		Tag ? Tag : TEXT("?"), bXY ? 1 : 0,
		OldLoc.X, OldLoc.Y, OldLoc.Z, NewLoc.X, NewLoc.Y, NewLoc.Z, XYDelta,
		NewLoc.Z - OldLoc.Z, V.X, V.Y, V.Z, LastMoveForward, LastMoveRight,
		Move ? (int32)Move->MovementMode : -1, bGrounded ? 1 : 0, NowS));
}

void AHuntixCharacter::DiagMarkPositionCorrection(const FVector& From, const FVector& To, const TCHAR* Reason)
{
	bDiagPosCorrectedThisFrame = true;
	DiagCorrectionCountThisFrame++;
	DiagCorrectionReason = Reason ? FString(Reason) : FString(TEXT("SetActorLocation"));
	DiagCorrectionFrom = From;
	DiagCorrectionTo = To;
	const double NowS = FPlatformTime::Seconds();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector V = Move ? Move->Velocity : FVector::ZeroVector;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[POS-CORRECT] tag=%s xy=%d old=(%.1f,%.1f,%.1f) new=(%.1f,%.1f,%.1f) d=(%.1f,%.1f,%.1f) dist=%.1f vel=(%.1f,%.1f,%.1f) joy=(%.2f,%.2f) t=%.3f"),
		Reason ? Reason : TEXT("?"),
		(FMath::Abs(To.X-From.X) > 0.5f || FMath::Abs(To.Y-From.Y) > 0.5f) ? 1 : 0,
		From.X, From.Y, From.Z, To.X, To.Y, To.Z,
		To.X-From.X, To.Y-From.Y, To.Z-From.Z, FVector(To-From).Size(),
		V.X, V.Y, V.Z, LastMoveForward, LastMoveRight, NowS));
}

void AHuntixCharacter::LogPositionDiagFrame(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	UWorld* World = GetWorld();
	const double NowS = World ? World->GetTimeSeconds() : FPlatformTime::Seconds();
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	const FVector Pos = Cap ? Cap->GetComponentLocation() : GetActorLocation(); // capsula (centro)
	const FVector ActorPos = GetActorLocation();
	const FVector Prev = bDiagHasPrevPos ? DiagPrevCapsulePos : Pos;
	const FVector Delta = Pos - Prev;
	const float Dist = Delta.Size();
	const FVector Vel = Move ? Move->Velocity : FVector::ZeroVector;
	const FVector Accel = Move ? Move->GetCurrentAcceleration() : FVector::ZeroVector;
	const float Speed2D = FVector(Vel.X, Vel.Y, 0.f).Size();

	const bool bHasInput = !FMath::IsNearlyZero(LastMoveForward, 0.05f)
		|| !FMath::IsNearlyZero(LastMoveRight, 0.05f);
	const bool bReleaseEdge = bDiagPrevMoveInputActive && !bHasInput;
	bDiagPrevMoveInputActive = bHasInput;

	// Finestra "2s prima + 3s dopo" il rilascio del joystick.
	if (bReleaseEdge)
	{
		DiagLastReleaseTime = NowS;
		DiagReleaseWindowUntil = NowS + 3.0;
		// Svuota il ring pre-rilascio nel log come contesto (>=2s prima).
		for (const FString& Line : DiagFrameLines)
		{
			FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[POS-PRE] %s"), *Line));
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[POS-RELEASE] t=%.3f pos=(%.1f,%.1f,%.1f) vel=(%.1f,%.1f,%.1f) speed2D=%.1f joy=(%.2f,%.2f) reason=joystick-release"),
			NowS, Pos.X, Pos.Y, Pos.Z, Vel.X, Vel.Y, Vel.Z, Speed2D, LastMoveForward, LastMoveRight));
	}

	const bool bInWindow = (NowS <= DiagReleaseWindowUntil);

	// Distingui movimento normale da correzione/teletrasporto:
	// - "correction": SetActorLocation/teleport esplicito marcato questo frame.
	// - "collision/dep": delta reale >> movimento atteso da velocita' senza correzione esplicita.
	// - "normal": coerente con velocita'/input.
	const float ExpectedDist = Vel.Size() * FMath::Max(DeltaSeconds, 0.f);
	const float Unexpected = Dist - FMath::Max(ExpectedDist, 2.0f); // tolleranza 2cm
	const bool bBigMove = Dist > 5.0f;
	const bool bSudden = bBigMove && (Unexpected > 8.0f || (bDiagPosCorrectedThisFrame && Dist > 2.0f) || (!bHasInput && Dist > 3.0f && Unexpected > 3.0f));
	const TCHAR* MoveKind = TEXT("normal");
	if (bDiagPosCorrectedThisFrame) MoveKind = TEXT("correction/teleport");
	else if (bSudden) MoveKind = TEXT("collision-or-unexpected");
	else if (!bHasInput && Speed2D < 1.f && Dist <= 1.0f) MoveKind = TEXT("idle");

	// Actor / Controller / Camera
	const FRotator ActorRot = GetActorRotation();
	const AController* C = GetController();
	const FVector CtrlPos = C ? C->GetPawn() ? C->GetPawn()->GetActorLocation() : Pos : FVector::ZeroVector;
	const FRotator CtrlRot = C ? C->GetControlRotation() : FRotator::ZeroRotator;
	const FVector CamPos = Camera ? Camera->GetComponentLocation() : FVector::ZeroVector;
	const FRotator CamRot = Camera ? Camera->GetComponentRotation() : FRotator::ZeroRotator;

	const int32 Mode = Move ? static_cast<int32>(Move->MovementMode) : -1;
	const FString ModeName = Move ? Move->GetMovementName() : FString(TEXT("none"));
	const uint8 MoveFlags = (Move && Move->IsMovingOnGround() ? 1 : 0)
		| (Move && Move->IsFalling() ? 2 : 0)
		| (Move && Move->IsFlying() ? 4 : 0)
		| (Move && Move->IsSwimming() ? 8 : 0);

	const FString Line = FString::Printf(
		TEXT("t=%.3f dt=%.4f cap=(%.2f,%.2f,%.2f) prev=(%.2f,%.2f,%.2f) d=(%.2f,%.2f,%.2f) dist=%.2f preTick=(%.1f,%.1f,%.1f) vel=(%.2f,%.2f,%.2f) acc=(%.2f,%.2f,%.2f) joy=(%.3f,%.3f) input=%d mode=%s(%d) flags=%u grounded=%d corr=%d corrN=%d corrReason=%s corrFrom=(%.1f,%.1f,%.1f) corrTo=(%.1f,%.1f,%.1f) actorPos=(%.1f,%.1f,%.1f) actorRot=(%.1f,%.1f,%.1f) ctrlPos=(%.1f,%.1f,%.1f) ctrlRot=(%.1f,%.1f,%.1f) camPos=(%.1f,%.1f,%.1f) camRot=(%.1f,%.1f,%.1f) kind=%s"),
		NowS, DeltaSeconds,
		Pos.X, Pos.Y, Pos.Z, Prev.X, Prev.Y, Prev.Z,
		Delta.X, Delta.Y, Delta.Z, Dist,
		DiagPreTickPos.X, DiagPreTickPos.Y, DiagPreTickPos.Z,
		Vel.X, Vel.Y, Vel.Z, Accel.X, Accel.Y, Accel.Z,
		LastMoveForward, LastMoveRight, bHasInput ? 1 : 0,
		*ModeName, Mode, static_cast<uint32>(MoveFlags), bGrounded ? 1 : 0,
		bDiagPosCorrectedThisFrame ? 1 : 0, DiagCorrectionCountThisFrame,
		bDiagPosCorrectedThisFrame ? *DiagCorrectionReason : TEXT("-"),
		DiagCorrectionFrom.X, DiagCorrectionFrom.Y, DiagCorrectionFrom.Z,
		DiagCorrectionTo.X, DiagCorrectionTo.Y, DiagCorrectionTo.Z,
		ActorPos.X, ActorPos.Y, ActorPos.Z,
		ActorRot.Pitch, ActorRot.Yaw, ActorRot.Roll,
		CtrlPos.X, CtrlPos.Y, CtrlPos.Z,
		CtrlRot.Pitch, CtrlRot.Yaw, CtrlRot.Roll,
		CamPos.X, CamPos.Y, CamPos.Z,
		CamRot.Pitch, CamRot.Yaw, CamRot.Roll,
		MoveKind);

	// Evidenzia scatto improvviso (anche a joystick a zero).
	if (bSudden)
	{
		const TCHAR* Dir = TEXT("sideways");
		if (bDiagHasPrevPos)
		{
			const FVector VelDir = DiagPrevVelocity.Size2D() > 1.f ? FVector(DiagPrevVelocity.X, DiagPrevVelocity.Y, 0.f).GetSafeNormal() : FVector::ZeroVector;
			if (!VelDir.IsNearlyZero())
			{
				const float Dot = FVector::DotProduct(FVector(Delta.X, Delta.Y, 0.f).GetSafeNormal(), VelDir);
				if (Dot < -0.3f) Dir = TEXT("BACKWARD");
				else if (Dot > 0.3f) Dir = TEXT("forward");
			}
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[POSITION-JUMP] dir=%s dist=%.2f d=(%.2f,%.2f,%.2f) input=%d joy=(%.3f,%.3f) corrected=%d reason=%s t=%.3f | %s"),
			Dir, Dist, Delta.X, Delta.Y, Delta.Z, bHasInput ? 1 : 0,
			LastMoveForward, LastMoveRight, bDiagPosCorrectedThisFrame ? 1 : 0,
			bDiagPosCorrectedThisFrame ? *DiagCorrectionReason : MoveKind, NowS, *Line));
	}

	// Log per-frame (richiesto): sempre attivo con cvar=1.
	const bool bDoFrameLog = (CVarHuntixPositionDiag.GetValueOnGameThread() != 0);
	if (bDoFrameLog)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[POSFRAME] %s"), *Line));
	}

	// Ring buffer ~2.5s (cap a 180 frame per sicurezza memoria).
	DiagFrameTimes.Add(NowS);
	DiagFrameLines.Add(Line);
	while (DiagFrameTimes.Num() > 0 && (NowS - DiagFrameTimes[0]) > 2.5)
	{
		DiagFrameTimes.RemoveAt(0);
		DiagFrameLines.RemoveAt(0);
	}
	while (DiagFrameLines.Num() > 180)
	{
		DiagFrameTimes.RemoveAt(0);
		DiagFrameLines.RemoveAt(0);
	}

	// Marca fine finestra post-rilascio (solo log informativo una volta).
	if (!bInWindow && DiagReleaseWindowUntil > 0.0 && DiagLastReleaseTime > 0.0
		&& NowS > DiagReleaseWindowUntil && NowS < DiagReleaseWindowUntil + 0.1)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[POS-WINDOW-END] t=%.3f releaseT=%.3f (+3s completati)"), NowS, DiagLastReleaseTime));
	}

	// Stato per frame successivo.
	DiagPrevCapsulePos = Pos;
	DiagPrevVelocity = Vel;
	bDiagHasPrevPos = true;
	bDiagPosCorrectedThisFrame = false;
	DiagCorrectionCountThisFrame = 0;
	DiagCorrectionReason.Reset();
	DiagCorrectionFrom = FVector::ZeroVector;
	DiagCorrectionTo = FVector::ZeroVector;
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
	PlayerInputComponent->BindAxis(
		TEXT("TurnRate"), this, &AHuntixCharacter::TurnRate);
	PlayerInputComponent->BindAxis(
		TEXT("LookUpRate"), this, &AHuntixCharacter::LookUpRate);

	// Salto/vault: stesso comando su tastiera e controller.
	PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AHuntixCharacter::Jump);
	PlayerInputComponent->BindKey(EKeys::Gamepad_FaceButton_Bottom, IE_Pressed, this, &AHuntixCharacter::Jump);

	// Interazione casa (desktop/test): E prendi/posa, F lancia, R ruota, G posa.
	PlayerInputComponent->BindKey(EKeys::E, IE_Pressed, this, &AHuntixCharacter::Interact);
	PlayerInputComponent->BindKey(EKeys::F, IE_Pressed, this, &AHuntixCharacter::ThrowHeld);
	PlayerInputComponent->BindKey(EKeys::R, IE_Pressed, this, &AHuntixCharacter::RotateHeldStep);
	PlayerInputComponent->BindKey(EKeys::G, IE_Pressed, this, &AHuntixCharacter::DropHeld);

	// Tap/long-press su oggetto (mobile + mouse)
	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AHuntixCharacter::OnTouchPressed);
	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AHuntixCharacter::OnTouchReleased);
}

void AHuntixCharacter::ToggleCameraMode()
{
	SetThirdPerson(!bThirdPerson);
}

void AHuntixCharacter::SetRunEnabled(bool bEnable)
{
	bRunEnabled = bEnable;
	const float Speed = bRunEnabled ? RunSpeed : WalkSpeed;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = Speed;
		Move->MaxFlySpeed = Speed;
	}
}

void AHuntixCharacter::ToggleRun()
{
	SetRunEnabled(!bRunEnabled);
}

void AHuntixCharacter::SetSuperSpeedEnabled(bool bEnable)
{
	bSuperSpeedEnabled = bEnable;
	const float Speed = bSuperSpeedEnabled ? SuperSpeed : (bRunEnabled ? RunSpeed : WalkSpeed);
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = Speed;
		Move->MaxFlySpeed = Speed;
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 1.5f, bSuperSpeedEnabled ? FColor::Cyan : FColor::Silver,
			bSuperSpeedEnabled ? TEXT("SUPERVELOCITA: ON") : TEXT("SUPERVELOCITA: OFF"));
	}
	FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Character] superSpeed=%d speed=%.0f"), bSuperSpeedEnabled?1:0, Speed));
}

void AHuntixCharacter::ToggleSuperSpeed()
{
	SetSuperSpeedEnabled(!bSuperSpeedEnabled);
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
	const bool bSeatedNow = IsSeatedOrSleeping();

	// La rotazione della camera viene SEMPRE dal control rotation (mouse/touch
	// look). Il boom non deve ereditare yaw/pitch dal capsule (che ruota con
	// l'orientamento al movimento): con i flag a true e bUsePawnControlRotation
	// attivo la rotazione finale resta comunque il control rotation, ma cosi'
	// non c'e' nessun percorso in cui il capsule possa trascinare la camera.
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bInheritPitch = true;
	CameraBoom->bInheritYaw = true;
	CameraBoom->bInheritRoll = false;
	// Nessun residuo di rotazione relativa fra prima e terza persona.
	CameraBoom->SetRelativeRotation(FRotator::ZeroRotator);

	if (bThirdPerson)
	{
		// Terza persona: FaceRotation e' l'unico proprietario dello yaw del
		// corpo e lo porta gradualmente verso il control rotation (telecamera).
		// I tre flag engine restano false per evitare conflitti: nessuna
		// rotazione implicita da controller, da velocita' o da desired rotation.
		bUseControllerRotationYaw = false;
		if (Move)
		{
			Move->bOrientRotationToMovement = false;
			Move->bUseControllerDesiredRotation = false;
			Move->RotationRate = FRotator(0.f, 540.f, 0.f);
		}
		// Da seduto manteniamo quasi la stessa distanza della visuale in piedi:
		// il vecchio valore di 170 cm portava la camera troppo vicino al corpo.
		CameraBoom->TargetArmLength = bSeatedNow ? 280.f : ThirdPersonArmLength;
		CameraBoom->SocketOffset = bSeatedNow ? FVector(0.f, 0.f, 25.f) : ThirdPersonSocketOffset;
		// La collisione resta attiva contro pareti e ostacoli. Solo la mesh della
		// seduta occupata viene esclusa dal canale Camera (vedi SeatActor).
		CameraBoom->bDoCollisionTest = true;
		// Niente lag di posizione/rotazione: su mobile il ritardo si vede come
		// uno scatto quando si smette di guardare o di muoversi.
		CameraBoom->bEnableCameraLag = false;
		CameraBoom->bEnableCameraRotationLag = false;
		// La prima persona lascia la camera a (0,0,64): senza reset in terza
		// persona il punto di vista restava 64 cm sopra il socket e "sballava".
		Camera->SetRelativeLocation(FVector::ZeroVector);
		Camera->SetRelativeRotation(FRotator::ZeroRotator);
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
		CameraBoom->bDoCollisionTest = false;
		CameraBoom->bEnableCameraLag = false;
		CameraBoom->bEnableCameraRotationLag = false;
		// Seduto: occhi piu' bassi (capsula ridotta) per una visuale seduta credibile.
		Camera->SetRelativeLocation(bSeatedNow ? FVector(0.f, 0.f, 28.f) : FirstPersonCameraOffset);
		Camera->SetRelativeRotation(FRotator::ZeroRotator);
	}
	if (GetMesh())
	{
		GetMesh()->SetOwnerNoSee(!bThirdPerson);
	}
	CurrentAnimState = 255;
	LogCameraState(TEXT("apply"));
}

void AHuntixCharacter::LogCameraState(const TCHAR* Tag)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	const FRotator Ctrl = PC != nullptr ? PC->GetControlRotation() : GetActorRotation();
	const FRotator Boom = CameraBoom != nullptr
		? CameraBoom->GetComponentRotation() : FRotator::ZeroRotator;
	const FRotator Cam = Camera != nullptr
		? Camera->GetComponentRotation() : FRotator::ZeroRotator;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Camera] %s mode=%s seated=%d ctrl=%.1f,%.1f boom=%.1f,%.1f cam=%.1f,%.1f arm=%.0f capsuleYaw=%.1f"),
		Tag, bThirdPerson ? TEXT("third") : TEXT("first"),
		IsSeatedOrSleeping() ? 1 : 0,
		Ctrl.Pitch, Ctrl.Yaw, Boom.Pitch, Boom.Yaw, Cam.Pitch, Cam.Yaw,
		CameraBoom != nullptr ? CameraBoom->TargetArmLength : 0.f,
		GetActorRotation().Yaw));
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
	if (IsSeatedOrSleeping() || bInteractionLocked || bWardrobePreviewMode)
	{
		LastMoveForward = LastMoveRight = 0.f;
		bMoveInputActive = false;
		return;
	}
	// Dead zone software del joystick di movimento: valori sotto la
	// soglia (es. micro-deflessioni vicino al centro) vengono trattati
	// come zero, cosi' il personaggio non "scivola" appena si tocca
	// il bordo della levetta.
	const float MoveDeadZone = FMath::Clamp(MoveStickDeadZone, 0.f, 0.9f);
	if (FMath::Abs(Value) <= MoveDeadZone)
	{
		Value = 0.f;
	}
	const bool bWasZero = FMath::IsNearlyZero(LastMoveForward);
	const float PrevMoveForward = LastMoveForward;
	const float PrevMoveRight = LastMoveRight;
	LastMoveForward = Value;
	bMoveInputActive = !FMath::IsNearlyZero(LastMoveForward, 0.05f)
		|| !FMath::IsNearlyZero(LastMoveRight, 0.05f);
	// Movimento sempre relativo alla visuale corrente (joystick destro = camera).
	MoveInputYaw = Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw;
	LogMoveAxis(TEXT("MoveForward"), Value, LastLoggedMoveForward);
	if (FMath::IsNearlyZero(Value))
	{
		// Rilascio del joystick (transizione input attivo -> 0): ferma
		// subito il moto XY residuo solo quando ENTRAMBI gli assi sono a
		// zero (vero rilascio), non quando un asse torna a zero mentre
		// l'altro e' ancora premuto.
		if (!bWasZero && !bMoveInputActive)
		{
			StopOnInputRelease(PrevMoveForward, PrevMoveRight);
		}
		return;
	}
	const FRotator Yaw(0.f, MoveInputYaw, 0.f);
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
	if (IsSeatedOrSleeping() || bInteractionLocked || bWardrobePreviewMode)
	{
		LastMoveForward = LastMoveRight = 0.f;
		bMoveInputActive = false;
		return;
	}
	// Dead zone software del joystick di movimento (vedi MoveForward).
	const float MoveDeadZone = FMath::Clamp(MoveStickDeadZone, 0.f, 0.9f);
	if (FMath::Abs(Value) <= MoveDeadZone)
	{
		Value = 0.f;
	}
	const bool bWasZero = FMath::IsNearlyZero(LastMoveRight);
	const float PrevMoveForward = LastMoveForward;
	const float PrevMoveRight = LastMoveRight;
	LastMoveRight = Value;
	bMoveInputActive = !FMath::IsNearlyZero(LastMoveForward, 0.05f)
		|| !FMath::IsNearlyZero(LastMoveRight, 0.05f);
	// Movimento sempre relativo alla visuale corrente (joystick destro = camera).
	MoveInputYaw = Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw;
	LogMoveAxis(TEXT("MoveRight"), Value, LastLoggedMoveRight);
	if (FMath::IsNearlyZero(Value))
	{
		// Rilascio del joystick: ferma il moto XY residuo solo quando
		// entrambi gli assi sono a zero (vero rilascio).
		if (!bWasZero && !bMoveInputActive)
		{
			StopOnInputRelease(PrevMoveForward, PrevMoveRight);
		}
		return;
	}
	const FRotator Yaw(0.f, MoveInputYaw, 0.f);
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

void AHuntixCharacter::StopOnInputRelease(float PrevMoveForward, float PrevMoveRight)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector VelBefore = Move ? Move->Velocity : FVector::ZeroVector;
	const float SpeedBefore = FVector(VelBefore.X, VelBefore.Y, 0.f).Size();
	const FVector Pos = GetActorLocation();

	// Azzera SOLO XY: Z e' gestita da UpdateVerticalMovement (gravita'/snap).
	// Lo stop e' "pulito": il pawn resta dove si trova al frame del rilascio,
	// senza il glide residuo che faceva deviare la posizione (scatto indietro)
	// e senza rilasciare tutta la velocita' in un frame successivo.
	if (Move)
	{
		Move->Velocity.X = 0.f;
		Move->Velocity.Y = 0.f;
	}

	const double NowS = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Stop-Rel] reason=input-released prevFwd=%.2f prevRight=%.2f "
			"pos=(%.0f,%.0f,%.0f) velBefore=(%.1f,%.1f,%.1f) speedBefore=%.1f "
			"mode=%d grounded=%d t=%.2f"),
		PrevMoveForward, PrevMoveRight, Pos.X, Pos.Y, Pos.Z,
		VelBefore.X, VelBefore.Y, VelBefore.Z, SpeedBefore,
		Move ? static_cast<int32>(Move->MovementMode) : -1,
		bGrounded ? 1 : 0, NowS));
}

void AHuntixCharacter::Turn(float Value)
{
	if (!FMath::IsNearlyZero(Value, 0.001f)) bLookInputThisFrame = true;
	AddControllerYawInput(Value * LookSensitivity);
}

void AHuntixCharacter::LookUp(float Value)
{
	if (!FMath::IsNearlyZero(Value, 0.001f)) bLookInputThisFrame = true;
	AddControllerPitchInput(Value * LookSensitivity);
}

void AHuntixCharacter::TurnRate(float Value)
{
	const float DeadZone = FMath::Clamp(LookStickDeadZone, 0.f, 0.9f);
	const float AbsValue = FMath::Abs(Value);
	if (AbsValue <= DeadZone) return;

	const float Sign = Value > 0.f ? 1.f : -1.f;
	// Normalizza su [0,1]: la deflessione piena e' 1.0 (valori oltre 1,
	// se presenti, vengono saturati).
	const float Normalized = FMath::Clamp((AbsValue - DeadZone) / (1.f - DeadZone), 0.f, 1.f);
	bLookInputThisFrame = true;
	const float Dt = GetWorld() ? FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f) : (1.f / 60.f);
	const float Sensitivity = FMath::Clamp(CVarHuntixLookSensitivity.GetValueOnGameThread(), 0.1f, 5.0f);
	const float DeltaYaw = Sign * Normalized * LookYawRate * Sensitivity * Dt;
	if (bWardrobePreviewMode)
	{
		// In guardaroba la levetta destra ruota il personaggio a 360° (camera frontale).
		AddWardrobePreviewYaw(DeltaYaw);
	}
	else
	{
		AddControllerYawInput(DeltaYaw / GetLegacyLookScaleDivisor(GetController(), false));
	}
}

void AHuntixCharacter::LookUpRate(float Value)
{
	if (bWardrobePreviewMode) return;
	const float DeadZone = FMath::Clamp(LookStickDeadZone, 0.f, 0.9f);
	const float AbsValue = FMath::Abs(Value);
	if (AbsValue <= DeadZone) return;

	const float Sign = Value > 0.f ? 1.f : -1.f;
	// Normalizza su [0,1] e satura i valori oltre 1 (deflessione piena = 1).
	const float Normalized = FMath::Clamp((AbsValue - DeadZone) / (1.f - DeadZone), 0.f, 1.f);
	bLookInputThisFrame = true;
	const float Dt = GetWorld() ? FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f) : (1.f / 60.f);
	const float Sensitivity = FMath::Clamp(CVarHuntixLookSensitivity.GetValueOnGameThread(), 0.1f, 5.0f);
	const float Invert = CVarHuntixInvertLookY.GetValueOnGameThread() != 0 ? -1.f : 1.f;
	AddControllerPitchInput(
		(Sign * Invert * Normalized * LookPitchRate * Sensitivity * Dt)
		/ GetLegacyLookScaleDivisor(GetController(), true));
}


void AHuntixCharacter::UpdateThirdPersonAnim()
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!MeshComp || !Move) return;

	// In guardaroba l'Idle e' forzato (vedi SetWardrobePreviewMode): non
	// sovrascriverlo con la locomozione/il layer di interazione.
	if (bWardrobePreviewMode) return;

	// Durante una clip di interazione il layer dedicato possiede la mesh:
	// la locomozione non deve sovrascriverla.
	if (bInteractionLocked || bSeated || bSleeping) return;
	if (bTraversalActive) return;

	if (bGrounded && bJumpAnimationActive)
	{
		bJumpAnimationActive = false;
		JumpAnimationElapsed = 0.f;
		JumpAnimationRemaining = 0.f;
		JumpAnimPhase = 255;
	}

	// Transizione di atterraggio: usa il frame range dichiarato nel registro
	// (jump.land), senza inventare un nuovo asset o alterare la traiettoria.
	if (bLandingAnimationPending)
	{
		bLandingAnimationPending = false;
		int32 StartFrame = INDEX_NONE;
		int32 EndFrame = INDEX_NONE;
		const bool bHasLandingRange = JumpAnim
			&& UHuntixAnimRegistry::GetRoleFrameRange(TEXT("jump.land"), StartFrame, EndFrame);
		if (bHasLandingRange && EndFrame > StartFrame)
		{
			const int32 NumSamples = FMath::Max(2, JumpAnim->GetNumberOfSampledKeys());
			const double FrameDuration = FMath::Max(0.001, JumpAnim->GetSamplingFrameRate().AsInterval());
			const float StartTime = static_cast<float>(FMath::Clamp(StartFrame, 0, NumSamples - 1) * FrameDuration);
			const int32 EndFrameExclusive = FMath::Clamp(EndFrame + 1, 1, NumSamples);
			const float EndTime = FMath::Min(static_cast<float>(EndFrameExclusive * FrameDuration),
				static_cast<float>(JumpAnim->GetPlayLength()));
			if (EndTime > StartTime + 0.01f)
			{
				MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				MeshComp->PlayAnimation(JumpAnim, false);
				if (UAnimSingleNodeInstance* Single = MeshComp->GetSingleNodeInstance())
				{
					Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
					Single->SetPosition(StartTime, false);
				}
				LandingAnimationEndTime = EndTime;
				MeshComp->SetPlayRate(1.f);
				CurrentAnimState = 7;
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Anim] LANDING range=%d-%d time=%.3f-%.3f"),
					StartFrame, EndFrame, StartTime, EndTime));
				return;
			}
		}
		FHuntixAndroidBridge::Diag(TEXT("[Anim] LANDING range unavailable; locomotion fallback"));
	}

	// Mantieni la posa di atterraggio fino al termine della sezione one-shot.
	if (CurrentAnimState == 7)
	{
		UAnimSingleNodeInstance* LandingSingle = MeshComp->GetSingleNodeInstance();
		if (LandingSingle && LandingSingle->IsPlaying()
			&& LandingSingle->GetCurrentTime() < LandingAnimationEndTime - 0.01f)
		{
			return;
		}
		MeshComp->Stop();
		CurrentAnimState = 255;
	}

	if (bUsesLocomotionBlendSpace2D || bUsesLocomotionBlendSpace || bUsesLocomotionAnimBP)
	{
		const float Speed2D = GetVelocity().Size2D();
		const bool bAirborne = !bGrounded;
		const bool bHasMoveInput = !FMath::IsNearlyZero(LastMoveForward, 0.05f) || !FMath::IsNearlyZero(LastMoveRight, 0.05f);
		const bool bTurningRight = !bAirborne && !bHasMoveInput && Speed2D <= 3.f && TurnAnimYawRate > 90.f && TurnRightAnim != nullptr;
		const bool bTurningLeft = !bAirborne && !bHasMoveInput && Speed2D <= 3.f && TurnAnimYawRate < -90.f && TurnLeftAnim != nullptr;
		const bool bTurning = bTurningRight || bTurningLeft;
		if (bTurning)
		{
			UAnimSequence* TurnAnim = bTurningRight ? TurnRightAnim : TurnLeftAnim;
			const uint8 TurnState = bTurningRight ? 4 : 5;
			if (CurrentAnimState == 4 || CurrentAnimState == 5)
			{
				if (MeshComp->IsPlaying()) return;
				CurrentAnimState = 255;
			}
			if (MeshComp->GetAnimationMode() != EAnimationMode::AnimationSingleNode)
			{
				MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			}
			CurrentAnimState = TurnState;
			MeshComp->PlayAnimation(TurnAnim, false);
			MeshComp->SetPlayRate(1.f);
			if (UAnimSingleNodeInstance* Single = MeshComp->GetSingleNodeInstance())
			{
				Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
			}
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Anim] TURN_START dir=%s yawRate=%.1f spd=%.1f in=(%.2f,%.2f)"),
				bTurningRight ? TEXT("R") : TEXT("L"), TurnAnimYawRate, Speed2D, LastMoveForward, LastMoveRight));
			return;
		}
		if ((CurrentAnimState == 4 || CurrentAnimState == 5) && MeshComp->IsPlaying())
		{
			if (bHasMoveInput || Speed2D > 3.f)
			{
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Anim] TURN_CANCEL reason=%s spd=%.1f in=(%.2f,%.2f)"),
					bHasMoveInput ? TEXT("input") : TEXT("speed"), Speed2D, LastMoveForward, LastMoveRight));
				MeshComp->Stop();
				CurrentAnimState = 255;
			}
			else
			{
				return;
			}
		}

		if (bUsesLocomotionBlendSpace2D && LocomotionBlendSpace2D)
		{
			UAnimSingleNodeInstance* Single = MeshComp->GetSingleNodeInstance();
			UAnimationAsset* CurrentAsset = Single ? Single->GetAnimationAsset() : nullptr;
			if (bAirborne && JumpAnim)
			{
				// Una sola riproduzione continua: le vecchie tre fasi riposizionavano
				// la stessa clip sugli stessi frame quando cambiava il segno di Vz,
				// causando salti di posa e discontinuita' del bacino.
				const float ClipLength = FMath::Max(0.01f, JumpAnim->GetPlayLength());

				if (MeshComp->GetAnimationMode() != EAnimationMode::AnimationSingleNode
					|| CurrentAsset != JumpAnim || JumpAnimPhase == 255)
				{
					MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
					MeshComp->PlayAnimation(JumpAnim, false);
					Single = MeshComp->GetSingleNodeInstance();
					JumpAnimPhase = 0;
					if (Single && bJumpAnimationActive) Single->SetPlayRate(0.f);
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Anim] JUMP duration-sync length=%.2f active=%d"),
						ClipLength, bJumpAnimationActive ? 1 : 0));
				}

				if (!Single) Single = MeshComp->GetSingleNodeInstance();
				if (Single)
				{
					Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
					if (bJumpAnimationActive)
					{
						const float TotalFlight = FMath::Max(
							0.03f, JumpAnimationElapsed + JumpAnimationRemaining);
						const float Progress = FMath::Clamp(
							JumpAnimationElapsed / TotalFlight, 0.f, 1.f);
						Single->SetPlayRate(0.f);
						Single->SetPosition(ClipLength * Progress, false);
					}
					else if (!MeshComp->IsPlaying())
					{
						// Fallback per cadute non iniziate dal comando Jump.
						Single->SetPosition(FMath::Max(0.f, ClipLength - 0.01f), false);
					}
				}
				CurrentAnimState = 3;
				return;
			}
			if (MeshComp->GetAnimationMode() != EAnimationMode::AnimationSingleNode || CurrentAsset != LocomotionBlendSpace2D)
			{
				MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				MeshComp->PlayAnimation(LocomotionBlendSpace2D, true);
				Single = MeshComp->GetSingleNodeInstance();
				FHuntixAndroidBridge::Diag(TEXT("[Anim] STATE locomotion-blendspace2D"));
			}
			JumpAnimPhase = 255;
			float LocalFwd = 0.f, LocalRight = 0.f;
			if (Single)
			{
				Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
				const FVector Vel2D(GetVelocity().X, GetVelocity().Y, 0.f);
				const FRotator ActorYaw(0.f, GetActorRotation().Yaw, 0.f);
				LocalFwd = FVector::DotProduct(Vel2D, FRotationMatrix(ActorYaw).GetUnitAxis(EAxis::X));
				LocalRight = FVector::DotProduct(Vel2D, FRotationMatrix(ActorYaw).GetUnitAxis(EAxis::Y));
				Single->SetBlendSpacePosition(FVector(
					FMath::Clamp(LocalRight, -520.f, 520.f),
					FMath::Clamp(LocalFwd, -520.f, 520.f), 0.f));
			}
			const float WalkNativeSpeed = 330.5f;
			const float RunNativeSpeed = 840.4f;
			const float MoveAlpha = FMath::Clamp((Speed2D - 190.f) / (520.f - 190.f), 0.f, 1.f);
			const float NativeSpeed = FMath::Lerp(WalkNativeSpeed, RunNativeSpeed, MoveAlpha);
			const float PlayRate = Speed2D > 10.f
				? FMath::Clamp(Speed2D / FMath::Max(1.f, NativeSpeed), 0.55f, 1.15f)
				: 1.f;
			MeshComp->SetPlayRate(PlayRate);
			const uint8 NewState = (Speed2D > 10.f) ? 1 : 0;
			static const TCHAR* DirNames[8] = {
				TEXT("B"), TEXT("BR"), TEXT("R"), TEXT("FR"),
				TEXT("F"), TEXT("FL"), TEXT("L"), TEXT("BL")
			};
			const int32 Sector = Speed2D > 10.f
				? (FMath::RoundToInt(FMath::FindDeltaAngleDegrees(0.f, FMath::RadiansToDegrees(FMath::Atan2(LocalRight, LocalFwd))) / 45.f) + 8) % 8
				: 0;
			const double NowS = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
			if (CurrentAnimState != NewState || DirSectorLogged != Sector || (NowS - DirDiagLogS) > 0.5)
			{
				DirSectorLogged = Sector;
				DirDiagLogS = NowS;
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Anim] DIRECTION dir=%s spd=%.1f rate=%.2f local=(fwd=%.1f,right=%.1f) ")
					TEXT("in=(%.2f,%.2f) actorYaw=%.1f ctrlYaw=%.1f velYaw=%.1f"),
					Speed2D > 10.f ? DirNames[Sector] : TEXT("IDLE"), Speed2D, PlayRate, LocalFwd, LocalRight,
					LastMoveForward, LastMoveRight, GetActorRotation().Yaw, MoveInputYaw,
					GetVelocity().Rotation().Yaw));
			}
			CurrentAnimState = NewState;
			return;
		}

		if (bUsesLocomotionBlendSpace && LocomotionBlendSpace)
		{
			UAnimSingleNodeInstance* Single = MeshComp->GetSingleNodeInstance();
			UAnimationAsset* CurrentAsset = Single ? Single->GetAnimationAsset() : nullptr;
			if (bAirborne && JumpAnim)
			{
				// Una sola riproduzione continua: le vecchie tre fasi riposizionavano
				// la stessa clip sugli stessi frame quando cambiava il segno di Vz,
				// causando salti di posa e discontinuita' del bacino.
				const float ClipLength = FMath::Max(0.01f, JumpAnim->GetPlayLength());

				if (MeshComp->GetAnimationMode() != EAnimationMode::AnimationSingleNode
					|| CurrentAsset != JumpAnim || JumpAnimPhase == 255)
				{
					MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
					MeshComp->PlayAnimation(JumpAnim, false);
					Single = MeshComp->GetSingleNodeInstance();
					JumpAnimPhase = 0;
					if (Single && bJumpAnimationActive) Single->SetPlayRate(0.f);
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Anim] JUMP duration-sync length=%.2f active=%d"),
						ClipLength, bJumpAnimationActive ? 1 : 0));
				}

				if (!Single) Single = MeshComp->GetSingleNodeInstance();
				if (Single)
				{
					Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
					if (bJumpAnimationActive)
					{
						const float TotalFlight = FMath::Max(
							0.03f, JumpAnimationElapsed + JumpAnimationRemaining);
						const float Progress = FMath::Clamp(
							JumpAnimationElapsed / TotalFlight, 0.f, 1.f);
						Single->SetPlayRate(0.f);
						Single->SetPosition(ClipLength * Progress, false);
					}
					else if (!MeshComp->IsPlaying())
					{
						// Fallback per cadute non iniziate dal comando Jump.
						Single->SetPosition(FMath::Max(0.f, ClipLength - 0.01f), false);
					}
				}
				CurrentAnimState = 3;
				return;
			}
			if (MeshComp->GetAnimationMode() != EAnimationMode::AnimationSingleNode || CurrentAsset != LocomotionBlendSpace)
			{
				MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				MeshComp->PlayAnimation(LocomotionBlendSpace, true);
				Single = MeshComp->GetSingleNodeInstance();
				FHuntixAndroidBridge::Diag(TEXT("[Anim] STATE locomotion-blendspace"));
			}
			JumpAnimPhase = 255;
			if (Single)
			{
				Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
				const float TargetSpeed = FMath::Clamp(Speed2D, 0.f, 520.f);
				Single->SetBlendSpacePosition(FVector(TargetSpeed, 0.f, 0.f));
			}
			const float MoveAlpha1D = FMath::Clamp((Speed2D - 190.f) / (520.f - 190.f), 0.f, 1.f);
			const float NativeSpeed1D = FMath::Lerp(330.5f, 840.4f, MoveAlpha1D);
			MeshComp->SetPlayRate(Speed2D > 10.f
				? FMath::Clamp(Speed2D / FMath::Max(1.f, NativeSpeed1D), 0.55f, 1.15f)
				: 1.f);
			const uint8 NewState = (Speed2D > 10.f) ? 1 : 0;
			if (CurrentAnimState != NewState)
			{
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Anim] LOCOMOTION state=%s spd=%.1f in=(%.2f,%.2f) velYaw=%.1f actorYaw=%.1f"),
					NewState == 0 ? TEXT("idle") : TEXT("move"), Speed2D, LastMoveForward, LastMoveRight,
					GetVelocity().Rotation().Yaw, GetActorRotation().Yaw));
			}
			CurrentAnimState = NewState;
			return;
		}

		if (MeshComp->GetAnimationMode() != EAnimationMode::AnimationBlueprint)
		{
			MeshComp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			if (LocomotionAnimClass)
			{
				MeshComp->SetAnimInstanceClass(LocomotionAnimClass);
			}
			if (UAnimInstance* Anim = MeshComp->GetAnimInstance())
			{
				Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
			}
		}
		if (UAnimInstance* Anim = MeshComp->GetAnimInstance())
		{
			auto SetBool = [Anim](const FName Name, bool Value)
			{
				if (FProperty* P = Anim->GetClass()->FindPropertyByName(Name))
				{
					if (FBoolProperty* BP = CastField<FBoolProperty>(P)) { BP->SetPropertyValue_InContainer(Anim, Value); }
				}
			};
			auto SetFloat = [Anim](const FName Name, float Value)
			{
				if (FProperty* P = Anim->GetClass()->FindPropertyByName(Name))
				{
					if (FFloatProperty* FP = CastField<FFloatProperty>(P)) { FP->SetPropertyValue_InContainer(Anim, Value); }
					else if (FDoubleProperty* DP = CastField<FDoubleProperty>(P)) { DP->SetPropertyValue_InContainer(Anim, (double)Value); }
				}
			};
			SetFloat(TEXT("GroundSpeed"), Speed2D);
			SetFloat(TEXT("Speed"), Speed2D);
			SetBool(TEXT("IsMoving"), Speed2D > 3.f);
			SetBool(TEXT("ShouldMove"), Speed2D > 3.f);
			SetBool(TEXT("IsFalling"), bAirborne);
			SetBool(TEXT("IsInAir"), bAirborne);
		}
		CurrentAnimState = 255;
		return;
	}

	// Anche il percorso di animazione fallback (senza BlendSpace/AnimBP) deve
	// seguire la durata reale del salto, non riprodurre la clip a velocita' fissa.
	const bool bAirborne = !bGrounded;
	if (bAirborne && JumpAnim && bJumpAnimationActive)
	{
		UAnimSingleNodeInstance* Single = MeshComp->GetSingleNodeInstance();
		UAnimationAsset* CurrentAsset = Single ? Single->GetAnimationAsset() : nullptr;
		const float ClipLength = FMath::Max(0.01f, JumpAnim->GetPlayLength());
		if (MeshComp->GetAnimationMode() != EAnimationMode::AnimationSingleNode
			|| CurrentAsset != JumpAnim || CurrentAnimState != 3)
		{
			MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			MeshComp->PlayAnimation(JumpAnim, false);
			Single = MeshComp->GetSingleNodeInstance();
			FHuntixAndroidBridge::Diag(TEXT("[Anim] JUMP duration-sync fallback"));
		}
		if (!Single) Single = MeshComp->GetSingleNodeInstance();
		if (Single)
		{
			const float TotalFlight = FMath::Max(
				0.03f, JumpAnimationElapsed + JumpAnimationRemaining);
			const float Progress = FMath::Clamp(
				JumpAnimationElapsed / TotalFlight, 0.f, 1.f);
			Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
			Single->SetPlayRate(0.f);
			Single->SetPosition(ClipLength * Progress, false);
		}
		CurrentAnimState = 3;
		return;
	}

	uint8 Desired = 0;
	UAnimSequence* DesiredAnim = IdleAnim;
	// In MOVE_Flying IsFalling() e' sempre false: usiamo il nostro stato verticale.

	const float Speed2D = GetVelocity().Size2D();

	if (bAirborne && JumpAnim)
	{
		Desired = 3;
		DesiredAnim = JumpAnim; // fallback: clip intera (path blendspace usa 3 fasi)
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
		const bool bTurningRight = TurnAnimYawRate > 60.f;
		const bool bTurningLeft = TurnAnimYawRate < -60.f;
		if (CurrentAnimState == 4 || CurrentAnimState == 5)
		{
			// Una svolta è un gesto one-shot: non interromperlo quando il mouse
			// si ferma o quando il delta scende sotto la soglia.
			if (MeshComp->IsPlaying()) return;
			CurrentAnimState = 255;
		}
		if (bTurningRight && TurnRightAnim)
		{
			Desired = 4;
			DesiredAnim = TurnRightAnim;
		}
		else if (bTurningLeft && TurnLeftAnim)
		{
			Desired = 5;
			DesiredAnim = TurnLeftAnim;
		}
		else
		{
			Desired = 0;
			DesiredAnim = IdleAnim;
		}
	}

	const bool bTurnState = Desired == 4 || Desired == 5;
	float DesiredPlayRate = 1.f;
	if (Desired == 1)
	{
		const float WalkReferenceSpeed = FMath::Max(1.f, FMath::Min(Move->MaxWalkSpeed, 190.f));
		DesiredPlayRate = FMath::Clamp(Speed2D / WalkReferenceSpeed, 0.5f, 1.25f);
	}
	else if (Desired == 2)
	{
		const float RunReferenceSpeed = FMath::Max(250.f, Move->MaxFlySpeed);
		DesiredPlayRate = FMath::Clamp(Speed2D / RunReferenceSpeed, 0.5f, 1.25f);
	}

	const bool bSameState = (Desired == CurrentAnimState);
	if (!DesiredAnim) return;
	if (bSameState && !(bTurnState && !MeshComp->IsPlaying()))
	{
		if (Desired == 1 || Desired == 2)
		{
			MeshComp->SetPlayRate(DesiredPlayRate);
		}
		return;
	}
	CurrentAnimState = Desired;
	MeshComp->PlayAnimation(DesiredAnim, !bTurnState);
	MeshComp->SetPlayRate(DesiredPlayRate);
	// Sicurezza: le clip Mixamo hanno root motion; la locomozione e' code-driven.
	if (UAnimSingleNodeInstance* Single = MeshComp->GetSingleNodeInstance())
	{
		Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}
}

void AHuntixCharacter::UpdateInteractionFocus()
{
	InteractTraceCooldown -= GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	if (InteractTraceCooldown > 0.f) return;
	InteractTraceCooldown = 0.1f;
	if (HeldProp) { FocusedProp = nullptr; FocusedInteractable = nullptr; return; }

	FocusedProp = TraceProp();
	FocusedInteractable = nullptr;
	if (FocusedProp || !Camera) return;

	UWorld* World = GetWorld();
	if (!World) return;
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * 280.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HuntixInteract), false, this);
	FHitResult Hit;
	Params.bTraceComplex = true;
	if (World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility,
		FCollisionShape::MakeSphere(26.f), Params))
	{
		AActor* A = Hit.GetActor();
		if (A && A != this && Cast<AHuntixPropActor>(A) == nullptr)
		{
			if (Cast<IHuntixInteractable>(A) != nullptr || A->IsA(AHuntixStarterHouse::StaticClass()))
			{
				FocusedInteractable = A;
			}
		}
	}
}

AHuntixPropActor* AHuntixCharacter::TraceProp() const
{
	if (!Camera) return nullptr;
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * 260.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HuntixInteract), false, this);
	if (HeldProp) Params.AddIgnoredActor(HeldProp);
	FHitResult Hit;
	const bool bHit = World->SweepSingleByChannel(
		Hit, Start, End, FQuat::Identity, ECC_Visibility,
		FCollisionShape::MakeSphere(28.f), Params);
	if (!bHit) return nullptr;
	AHuntixPropActor* Prop = Cast<AHuntixPropActor>(Hit.GetActor());
	return (Prop && !Prop->bCollected) ? Prop : nullptr;
}

FString AHuntixCharacter::GetInteractPrompt() const
{
	if (MovingInteractable.IsValid())
	{
		return TEXT("[Tap] Posa arredo  |  [AZIONI] Ruota");
	}
	if (HeldProp)
	{
		return FString::Printf(TEXT("[Tap] Posa  |  [AZIONI] Lancia / Ruota  |  %s"), *HeldProp->DisplayName);
	}
	if (FocusedProp)
	{
		if (FocusedProp->Kind == EHuntixPropKind::Glass && FocusedProp->bBroken)
		{
			return FString::Printf(TEXT("[Tap] Ripara vetro (%d kit)  |  %s"), RepairKitCount, *FocusedProp->DisplayName);
		}
		return FString::Printf(TEXT("[Tap] %s  |  %s"), *FocusedProp->PromptVerb(), *FocusedProp->DisplayName);
	}
	if (FocusedInteractable)
	{
		if (const IHuntixInteractable* Inter = Cast<IHuntixInteractable>(FocusedInteractable.Get()))
		{
			const TArray<FInteractAction> Actions =
				Inter->GetInteractActions(const_cast<AHuntixCharacter*>(this));
			FString Primary;
			for (const FInteractAction& A : Actions)
			{
				if (!A.bEnabled) continue;
				if (Primary.IsEmpty() || A.bPrimary) Primary = A.Label;
			}
			if (!Primary.IsEmpty())
			{
				return FString::Printf(TEXT("[Tap] %s  |  %s"), *Primary, *Inter->GetInteractableName());
			}
			return Inter->GetInteractableName();
		}
	}
	if (bSleeping) return TEXT("[AZIONI] SVEGLIA");
	if (bSeated) return TEXT("[AZIONI] ALZATI");
	return FString();
}

void AHuntixCharacter::NotifyPropState(const AHuntixPropActor* Prop, const TCHAR* Action) const
{
	if (!Prop) return;
	const FVector P = Prop->GetActorLocation();
	const FString Json = FString::Printf(
		TEXT("{\"propId\":\"%s\",\"action\":\"%s\",\"name\":\"%s\",\"kind\":\"%d\",\"broken\":%s,\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"yaw\":%.1f}"),
		*Prop->PropId, Action, *Prop->DisplayName, static_cast<int32>(Prop->Kind),
		Prop->bBroken ? TEXT("true") : TEXT("false"),
		P.X, P.Y, P.Z, Prop->GetActorRotation().Yaw);
	FHuntixAndroidBridge::SendToAndroid(TEXT("HousePropState"), Json);
}

void AHuntixCharacter::HoldProp(AHuntixPropActor* Prop)
{
	if (!Prop || !Prop->IsCarryable()) return;
	HeldProp = Prop;
	FocusedProp = nullptr;
	Prop->BeginCarry();
	NotifyPropState(Prop, TEXT("pickup"));
}

void AHuntixCharacter::DropHeld()
{
	if (!HeldProp) return;
	AHuntixPropActor* Prop = HeldProp;
	HeldProp = nullptr;
	Prop->EndCarry(false);
	NotifyPropState(Prop, TEXT("drop"));
}

void AHuntixCharacter::ThrowHeld()
{
	if (!HeldProp) return;
	AHuntixPropActor* Prop = HeldProp;
	HeldProp = nullptr;
	const FVector Dir = Camera ? Camera->GetForwardVector() : GetActorForwardVector();
	Prop->Throw(Dir, 9000.f);
	NotifyPropState(Prop, TEXT("throw"));
}

void AHuntixCharacter::RotateHeld(float Degrees)
{
	if (!HeldProp) return;
	HeldProp->AddActorLocalRotation(FRotator(0.f, Degrees, 0.f));
	NotifyPropState(HeldProp, TEXT("rotate"));
}

void AHuntixCharacter::Interact()
{
	if (bInteractionLocked) return;
	// Se tengo un oggetto: posalo.
	if (HeldProp)
	{
		DropHeld();
		return;
	}

	// Fixture/generico sotto focus: usa il sistema universale (tap / menu).
	if (!FocusedProp && FocusedInteractable)
	{
		RequestFocusInteraction();
		return;
	}

	AHuntixPropActor* Prop = FocusedProp ? FocusedProp.Get() : TraceProp();
	if (!Prop) return;

	// Vetro rotto: ripara (consuma kit, gestito anche lato Android).
	if (Prop->Kind == EHuntixPropKind::Glass && Prop->bBroken)
	{
		if (RepairKitCount <= 0)
		{
			FHuntixAndroidBridge::SendToAndroid(TEXT("HouseRepairNeedKit"),
				FString::Printf(TEXT("{\"propId\":\"%s\"}"), *Prop->PropId));
			return;
		}
		RepairKitCount = FMath::Max(0, RepairKitCount - 1);
		Prop->RepairGlass();
		NotifyPropState(Prop, TEXT("repair"));
		FHuntixAndroidBridge::SendToAndroid(TEXT("HouseRepairKitUsed"),
			FString::Printf(TEXT("{\"propId\":\"%s\",\"remaining\":%d}"), *Prop->PropId, RepairKitCount));
		return;
	}

	// Uovo collezionabile: raccogli (una volta) e manda evento uovo.
	if (Prop->Kind == EHuntixPropKind::CollectibleEgg)
	{
		Prop->bCollected = true;
		Prop->SetActorHiddenInGame(true);
		Prop->SetActorEnableCollision(false);
		const FVector L = Prop->GetActorLocation();
		double Lat = 0.0, Lng = 0.0;
		// coordinate casa (starter) come riferimento posizione
		Lat = 41.45636; Lng = 15.53784;
		const FString Json = FString::Printf(
			TEXT("{\"eggId\":\"house_%s\",\"kind\":\"house\",\"rarityId\":\"rare\",\"fantasyName\":\"Uovo di Casa\",\"power\":3,\"xpReward\":30,\"gems\":5,\"tsMt\":%lld,\"lat\":\"%.8f\",\"lng\":\"%.8f\",\"place\":\"casa_starter:atrio\"}"),
			*Prop->PropId,
			(long long)FDateTime::UtcNow().ToUnixTimestamp() * 1000LL,
			Lat, Lng);
		FHuntixAndroidBridge::SendToAndroid(TEXT("EggCapturedInCity"), Json);
		NotifyPropState(Prop, TEXT("collect"));
		return;
	}

	// Oggetto generico/vetro integro: prendi.
	HoldProp(Prop);
}


AHuntixPropActor* AHuntixCharacter::TracePropAtScreenPosition(const FVector2D& ScreenPos) const
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	UWorld* World = GetWorld();
	if (!PC || !World) return nullptr;
	FVector WorldOrigin, WorldDir;
	if (!PC->DeprojectScreenPositionToWorld(ScreenPos.X, ScreenPos.Y, WorldOrigin, WorldDir))
	{
		return nullptr;
	}
	const FVector End = WorldOrigin + WorldDir * 800.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HuntixTap), false, this);
	Params.bTraceComplex = true;
	if (HeldProp) Params.AddIgnoredActor(HeldProp);
	FHitResult Hit;
	const bool bHit = World->SweepSingleByChannel(
		Hit, WorldOrigin, End, FQuat::Identity, ECC_Visibility,
		FCollisionShape::MakeSphere(24.f), Params);
	if (!bHit) return nullptr;
	AHuntixPropActor* Prop = Cast<AHuntixPropActor>(Hit.GetActor());
	return (Prop && !Prop->bCollected) ? Prop : nullptr;
}

void AHuntixCharacter::OnTouchPressed()
{
	// Fallback desktop/editor: il click sinistro non passa da InputTouch.
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	float X = 0.f, Y = 0.f;
	if (!PC->GetMousePosition(X, Y)) return;
	TouchBeginAt(FVector2D(X, Y));
}

void AHuntixCharacter::TouchBeginAt(const FVector2D& ScreenPos)
{
	TouchDownScreenPos = ScreenPos;
	TouchCurrentScreenPos = ScreenPos;
	TouchLastLookPos = ScreenPos;
	TouchDownTime = FPlatformTime::Seconds();
	bTouchDown = true;
	bLongPressGrabbed = false;
	bTouchLookDrag = false;
	bTouchIsJoystickZone = false;

	// Le due levette virtuali occupano gli angoli bassi (stessa geometria di
	// ConfigureDualJoysticks): un tocco che nasce lì appartiene al
	// joystick (movimento/camera), non a tap/interazione.
	FVector2D ViewportSize(0.f, 0.f);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
	}
	bTouchIsJoystickZone = IsVirtualJoystickZone(ScreenPos, ViewportSize);

	// Se sto gia' tenendo un oggetto (o spostando un arredo), il tap/release
	// gestira' la posa: nessun grab nuovo.
	if (HeldProp || MovingInteractable.IsValid())
	{
		TouchDownProp = nullptr;
		TouchDownInteractable = nullptr;
		return;
	}

	// Tocco su joystick: non fare trace interazione (evita falsi focus/tap).
	if (bTouchIsJoystickZone)
	{
		TouchDownProp = nullptr;
		TouchDownInteractable = nullptr;
		return;
	}

	AHuntixPropActor* Hit = TracePropAtScreenPosition(TouchDownScreenPos);
	TouchDownProp = Hit;
	if (Hit)
	{
		FocusedProp = Hit; // feedback prompt immediato
		FocusedInteractable = nullptr;
		TouchDownInteractable = nullptr;
	}
	else if (AActor* A = TraceInteractableAtScreenPosition(TouchDownScreenPos))
	{
		FocusedProp = nullptr;
		FocusedInteractable = A;
		TouchDownInteractable = A;
	}
	else
	{
		TouchDownInteractable = nullptr;
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Touch] begin screen=%.0f,%.0f prop=%s interactable=%s joyZone=%d"),
		ScreenPos.X, ScreenPos.Y,
		*GetNameSafe(TouchDownProp.Get()), *GetNameSafe(TouchDownInteractable.Get()),
		bTouchIsJoystickZone ? 1 : 0));
}

void AHuntixCharacter::TouchMoveAt(const FVector2D& ScreenPos)
{
	if (!bTouchDown) return;
	const FVector2D Prev = TouchCurrentScreenPos;
	TouchCurrentScreenPos = ScreenPos;

	// Durante spostamento arredo / long-press grab non gestire drag.
	if (MovingInteractable.IsValid() || HeldProp || bLongPressGrabbed) return;

	const float TotalDist = FVector2D::Distance(TouchCurrentScreenPos, TouchDownScreenPos);

	// I due joystick virtuali gestiscono movimento (sinistro) e camera (destro).
	// Qui NON applichiamo più il drag-camera manuale: eviterebbe interferenze e
	// doppio input con la levetta destra. Teniamo solo il tracciamento distanza
	// per distinguere tap da drag.
	if (bTouchIsJoystickZone)
	{
		if (TotalDist > 18.f) bTouchLookDrag = true; // marca come "non tap"
		return;
	}

	// Fuori dalle zone joystick: manteniamo il drag solo per casi speciali
	// (es. anteprima guardaroba), senza controllare la camera di gameplay.
	if (!bTouchLookDrag)
	{
		if (TotalDist > 18.f)
		{
			bTouchLookDrag = true;
			TouchLastLookPos = Prev;
		}
	}
	if (bTouchLookDrag && bWardrobePreviewMode)
	{
		const FVector2D Delta = TouchCurrentScreenPos - TouchLastLookPos;
		TouchLastLookPos = TouchCurrentScreenPos;
		const float TouchSensitivity = 0.12f;
		if (!FMath::IsNearlyZero(Delta.X))
		{
			AddWardrobePreviewYaw(Delta.X * TouchSensitivity);
			bLookInputThisFrame = true;
		}
	}
}

void AHuntixCharacter::HandleTouchHold()
{
	if (!bTouchDown || bLongPressGrabbed || bTouchIsJoystickZone) return;
	if (HeldProp || MovingInteractable.IsValid()) return;
	AHuntixPropActor* Prop = TouchDownProp.Get();

	const double Elapsed = FPlatformTime::Seconds() - TouchDownTime;
	if (Elapsed < 0.5) return;

	// Verifica che il dito non si sia spostato troppo (non e' drag camera).
	const float Dist = FVector2D::Distance(TouchCurrentScreenPos, TouchDownScreenPos);
	if (Dist > 35.f) return;

	if (Prop && !Prop->bCollected)
	{
		// Long-press su oggetto: prendi subito (grab diretto).
		bLongPressGrabbed = true;
		HoldProp(Prop);
		return;
	}

	// Long-press su arredo/interattivo: entra in modalita' spostamento.
	AActor* Inter = TouchDownInteractable.Get();
	if (Inter)
	{
		AHuntixInteractableActor* Furn = Cast<AHuntixInteractableActor>(Inter);
		if (Furn && Furn->bAdjustable)
		{
			bLongPressGrabbed = true;
			FocusedProp = nullptr;
			FocusedInteractable = Furn;
			MovingInteractable = Furn;
			QueueToast(TEXT("Sposta l'arredo, poi tocca per posarlo"));
			FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Interact] long-press move id=%s"), *Furn->InteractableId));
			return;
		}
	}

	// Long-press su un arredo della casa: entra in modalita' spostamento.
	AActor* Target = TouchDownInteractable.Get();
	AHuntixInteractableActor* Furniture = Cast<AHuntixInteractableActor>(Target);
	if (Furniture && Furniture->bAdjustable)
	{
		bLongPressGrabbed = true;
		BeginMoveInteractable(Furniture);
	}
}

void AHuntixCharacter::BeginMoveInteractable(AActor* Actor)
{
	if (!Actor) return;
	if (HeldProp) DropHeld();
	MovingInteractable = Actor;
	TouchDownProp = nullptr;
	TouchDownInteractable = nullptr;
	FocusedInteractable = Actor;
	FocusedProp = nullptr;
	QueueToast(TEXT("Sposta: tocca il pavimento per posare"));
}

void AHuntixCharacter::RotateInteractable(AActor* Actor, float Degrees)
{
	if (!Actor) return;
	FRotator R = Actor->GetActorRotation();
	R.Yaw += Degrees;
	Actor->SetActorRotation(R);
	if (AHuntixInteractableActor* A = Cast<AHuntixInteractableActor>(Actor))
	{
		A->NotifyChanged();
	}
}

void AHuntixCharacter::OnTouchReleased()
{
	// Fallback desktop/editor: il click sinistro non passa da InputTouch.
	if (!bTouchDown) return;
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	float X = 0.f, Y = 0.f;
	if (!PC->GetMousePosition(X, Y)) return;
	TouchEndAt(FVector2D(X, Y));
}

void AHuntixCharacter::TouchEndAt(const FVector2D& ScreenPos)
{
	if (!bTouchDown) return;
	bTouchDown = false;
	TouchCurrentScreenPos = ScreenPos;
	// Ancora diagnostica: se la camera scatta al rilascio, qui vediamo lo
	// stato esatto (control rotation + boom) del frame di rilascio.
	LogCameraState(TEXT("touch-end"));

	// Long-press appena scattato: l'oggetto/arredo resta in mano, il rilascio
	// non lo posa (si posa con un tap successivo).
	if (bLongPressGrabbed)
	{
		bLongPressGrabbed = false;
		TouchDownProp = nullptr;
		TouchDownInteractable = nullptr;
		return;
	}

	// Tocco nato su una levetta virtuale: mai trattarlo come tap/interazione.
	if (bTouchIsJoystickZone)
	{
		bTouchIsJoystickZone = false;
		bTouchLookDrag = false;
		TouchDownProp = nullptr;
		TouchDownInteractable = nullptr;
		return;
	}

	// Drag look: era uno sguardo, non un tap/interazione.
	if (bTouchLookDrag)
	{
		bTouchLookDrag = false;
		TouchDownProp = nullptr;
		TouchDownInteractable = nullptr;
		return;
	}

	// Posa di un arredo in spostamento: il primo tap lo appoggia.
	if (MovingInteractable.IsValid())
	{
		AActor* Moved = MovingInteractable.Get();
		MovingInteractable.Reset();
		if (Moved)
		{
			// Aggancia il pavimento sotto l'oggetto (mai l'hit piu' alto:
			// solo il canale WorldStatic degli slab).
			UWorld* World = GetWorld();
			const FVector Start = Moved->GetActorLocation() + FVector(0.f, 0.f, 60.f);
			const FVector End = Start - FVector(0.f, 0.f, 360.f);
			FCollisionQueryParams Params(SCENE_QUERY_STAT(HuntixPlaceFurniture), false, this);
			Params.AddIgnoredActor(Moved);
			FHitResult Hit;
			if (World && World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params)
				&& Hit.ImpactPoint.Z > Start.Z - 340.f)
			{
				FVector P = Moved->GetActorLocation();
				P.Z = Hit.ImpactPoint.Z + 1.f;
				Moved->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
			}
			if (AHuntixInteractableActor* A = Cast<AHuntixInteractableActor>(Moved))
			{
				A->NotifyChanged();
			}
		}
		TouchDownProp = nullptr;
		TouchDownInteractable = nullptr;
		QueueToast(TEXT("Arredo posato"));
		return;
	}

	// Se il long-press ha gia' agganciato l'oggetto, il rilascio NON lo posa:
	// resta in mano (modalita' spostamento) finche' l'utente fa tap su vuoto/azione posa.
	if (bLongPressGrabbed)
	{
		bLongPressGrabbed = false;
		TouchDownProp = nullptr;
		return;
	}

	const FVector2D UpPos = ScreenPos;
	const float Dist = FVector2D::Distance(UpPos, TouchDownScreenPos);
	const double Elapsed = FPlatformTime::Seconds() - TouchDownTime;

	// Movimento ampio = drag camera/joystick, non tap.
	if (Dist > 35.f || Elapsed >= 0.5)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Interact] tap ignorato dist=%.0f elapsed=%.2f"), Dist, Elapsed));
		TouchDownProp = nullptr;
		return;
	}

	// Tap breve.
	if (HeldProp)
	{
		// Tap breve mentre tieni un oggetto: se tocchi un punto vuoto, posa.
		AHuntixPropActor* Hit = TracePropAtScreenPosition(UpPos);
		if (!Hit)
		{
			DropHeld();
		}
		// Se tocchi un altro prop mentre ne tieni uno, ignora (evita pasticci).
		TouchDownProp = nullptr;
		return;
	}

	AHuntixPropActor* Prop = TracePropAtScreenPosition(UpPos);
	if (!Prop)
	{
		// Nessun prop: prova un oggetto generico (porta, luce, frigo...).
		AActor* A = TraceInteractableAtScreenPosition(UpPos);
		// Tap sul guscio della casa (pavimenti/muri HISM) o a vuoto: se c'e'
		// un arredo interattivo vicino al player, dai la precedenza a quello.
		// E' la rete di sicurezza per il tocco impreciso su mobile.
		if (!A || A->IsA(AHuntixStarterHouse::StaticClass()))
		{
			if (AActor* Near = FindNearestInteractable(400.f))
			{
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Interact] tap nearest=%s dist=%.0f"),
					*GetNameSafe(Near),
					FVector::Dist(GetActorLocation(), Near->GetActorLocation())));
				A = Near;
			}
		}
		if (A)
		{
			FocusedProp = nullptr;
			FocusedInteractable = A;
			const TArray<FInteractAction> Actions = GetFocusActions();
			FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Interact] tap hit=%s actions=%d"), *GetNameSafe(A), Actions.Num()));
			if (Actions.Num() > 0)
			{
				// Sempre menu: l'utente vede chiaramente che l'oggetto e' interattivo
				// e puo' scegliere (sposta, ruota, usa, ecc.).
				OpenFocusMenu();
			}
		}
		else
		{
			FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Interact] tap vuoto screen=%.0f,%.0f"), UpPos.X, UpPos.Y));
		}
		TouchDownProp = nullptr;
		return;
	}
	FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Interact] tap prop=%s"), *GetNameSafe(Prop)));

	// Tap su oggetto: azione contestuale primaria (fluida, no menu obbligatorio).
	FocusedProp = Prop;
	if (Prop->Kind == EHuntixPropKind::Glass && Prop->bBroken)
	{
		// Ripara direttamente
		if (RepairKitCount <= 0)
		{
			FHuntixAndroidBridge::SendToAndroid(TEXT("HouseRepairNeedKit"),
				FString::Printf(TEXT("{\"propId\":\"%s\"}"), *Prop->PropId));
		}
		else
		{
			RepairKitCount = FMath::Max(0, RepairKitCount - 1);
			Prop->RepairGlass();
			NotifyPropState(Prop, TEXT("repair"));
			FHuntixAndroidBridge::SendToAndroid(TEXT("HouseRepairKitUsed"),
				FString::Printf(TEXT("{\"propId\":\"%s\",\"remaining\":%d}"), *Prop->PropId, RepairKitCount));
		}
		TouchDownProp = nullptr;
		return;
	}
	if (Prop->Kind == EHuntixPropKind::CollectibleEgg)
	{
		Prop->bCollected = true;
		Prop->SetActorHiddenInGame(true);
		Prop->SetActorEnableCollision(false);
		const double Lat = 41.45636;
		const double Lng = 15.53784;
		const FString Json = FString::Printf(
			TEXT("{\"eggId\":\"house_%s\",\"kind\":\"house\",\"rarityId\":\"rare\",\"fantasyName\":\"Uovo di Casa\",\"power\":3,\"xpReward\":30,\"gems\":5,\"tsMt\":%lld,\"lat\":\"%.8f\",\"lng\":\"%.8f\",\"place\":\"casa_starter:atrio\"}"),
			*Prop->PropId,
			(long long)FDateTime::UtcNow().ToUnixTimestamp() * 1000LL,
			Lat, Lng);
		FHuntixAndroidBridge::SendToAndroid(TEXT("EggCapturedInCity"), Json);
		NotifyPropState(Prop, TEXT("collect"));
		TouchDownProp = nullptr;
		return;
	}

	// Generico: tap = prendi subito (fluido). Per menu/alternative usare AZIONI.
	HoldProp(Prop);
	TouchDownProp = nullptr;
}


// ══════════════════════════════════════════════════════════════════════════
// Sistema universale di interazione
// ══════════════════════════════════════════════════════════════════════════

AActor* AHuntixCharacter::TraceInteractableAtScreenPosition(const FVector2D& ScreenPos) const
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	UWorld* World = GetWorld();
	if (!PC || !World) return nullptr;
	FVector WorldOrigin, WorldDir;
	if (!PC->DeprojectScreenPositionToWorld(ScreenPos.X, ScreenPos.Y, WorldOrigin, WorldDir))
	{
		return nullptr;
	}
	const FVector End = WorldOrigin + WorldDir * 900.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HuntixTapInteract), false, this);
	Params.bTraceComplex = true;
	Params.bReturnPhysicalMaterial = false;
	if (HeldProp) Params.AddIgnoredActor(HeldProp);

	auto AcceptHit = [this](AActor* A) -> AActor*
	{
		if (!A || A == this) return nullptr;
		if (Cast<AHuntixPropActor>(A) != nullptr) return nullptr;
		if (Cast<IHuntixInteractable>(A) != nullptr) return A;
		// Guscio casa (pavimenti/soffitti/scale HISM): l'attore e' la casa stessa.
		if (A->IsA(AHuntixStarterHouse::StaticClass())) return A;
		return nullptr;
	};

	// Sphere sweep: tollera il tap impreciso su mobile.
	FHitResult Hit;
	if (World->SweepSingleByChannel(Hit, WorldOrigin, End, FQuat::Identity, ECC_Visibility,
		FCollisionShape::MakeSphere(28.f), Params))
	{
		if (AActor* A = AcceptHit(Hit.GetActor())) return A;
	}
	// Fallback line trace (complex) per mesh senza simple collision affidabile.
	FHitResult LineHit;
	if (World->LineTraceSingleByChannel(LineHit, WorldOrigin, End, ECC_Visibility, Params))
	{
		if (AActor* A = AcceptHit(LineHit.GetActor())) return A;
	}
	return nullptr;
}

AActor* AHuntixCharacter::FindNearestInteractable(float MaxDistance) const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	const FVector Self = GetActorLocation();
	const float MaxDistSq = MaxDistance * MaxDistance;
	AActor* Best = nullptr;
	float BestDistSq = MaxDistSq;
	for (TActorIterator<AHuntixInteractableActor> It(World); It; ++It)
	{
		AHuntixInteractableActor* A = *It;
		if (!A || A->IsHidden() || !A->GetActorEnableCollision()) continue;
		const float D = FVector::DistSquared(Self, A->GetActorLocation());
		if (D < BestDistSq)
		{
			BestDistSq = D;
			Best = A;
		}
	}
	return Best;
}

FString AHuntixCharacter::GetFocusName() const
{
	if (FocusedProp) return FocusedProp->DisplayName;
	if (FocusedInteractable)
	{
		if (const IHuntixInteractable* Inter = Cast<IHuntixInteractable>(FocusedInteractable.Get()))
		{
			return Inter->GetInteractableName();
		}
		if (AHuntixStarterHouse* House = Cast<AHuntixStarterHouse>(FocusedInteractable.Get()))
		{
			return House->GetHouseInteractableName();
		}
	}
	return FString();
}

TArray<FInteractAction> AHuntixCharacter::GetFocusActions() const
{
	TArray<FInteractAction> Out;
	if (FocusedProp)
	{
		FInteractAction A;
		A.Id = TEXT("prop_primary");
		A.Icon = TEXT("");
		A.bPrimary = true;
		if (FocusedProp->Kind == EHuntixPropKind::Glass && FocusedProp->bBroken) A.Label = TEXT("Ripara");
		else if (FocusedProp->Kind == EHuntixPropKind::CollectibleEgg) A.Label = TEXT("Raccogli");
		else A.Label = TEXT("Prendi");
		Out.Add(A);
		return Out;
	}
	if (FocusedInteractable)
	{
		if (const IHuntixInteractable* Inter = Cast<IHuntixInteractable>(FocusedInteractable.Get()))
		{
			return Inter->GetInteractActions(const_cast<AHuntixCharacter*>(this));
		}
		if (AHuntixStarterHouse* House = Cast<AHuntixStarterHouse>(FocusedInteractable.Get()))
		{
			return House->GetHouseActions();
		}
	}
	return Out;
}

bool AHuntixCharacter::HasFocusInteractable() const
{
	return FocusedProp != nullptr || FocusedInteractable != nullptr;
}

void AHuntixCharacter::OpenFocusMenu()
{
	++FocusMenuSerial;
}

void AHuntixCharacter::RequestFocusInteraction()
{
	if (bInteractionLocked) return;
	if (HeldProp)
	{
		DropHeld();
		QueueToast(TEXT("Oggetto posato"));
		return;
	}
	if (FocusedProp)
	{
		Interact();
		return;
	}
	if (!FocusedInteractable) return;

	const TArray<FInteractAction> Actions = GetFocusActions();
	if (Actions.Num() == 0) return;
	if (Actions.Num() == 1)
	{
		ExecuteFocusAction(Actions[0].Id);
		return;
	}
	OpenFocusMenu();
}

void AHuntixCharacter::ExecuteFocusAction(const FString& ActionId)
{
	if (FocusedProp)
	{
		Interact();
		return;
	}
	if (!FocusedInteractable) return;
	IHuntixInteractable* Inter = Cast<IHuntixInteractable>(FocusedInteractable.Get());
	if (!Inter) return;

	// Casa (guscio) come fallback interattivo.
	if (AHuntixStarterHouse* House = Cast<AHuntixStarterHouse>(FocusedInteractable.Get()))
	{
		const FString Msg = House->ExecuteHouseAction(ActionId);
		if (!Msg.IsEmpty()) QueueToast(Msg);
		return;
	}

	if (!Inter) return;

	// Cassaforte bloccata: chiedi il codice con il keypad.
	if (ActionId == TEXT("safe_open"))
	{
		if (AHuntixInteractableActor* Safe = Cast<AHuntixInteractableActor>(FocusedInteractable.Get()))
		{
			if (Safe->bLocked)
			{
				// Memorizza il bersaglio: digitare il codice richiede secondi e
				// il focus della camera nel frattempo puo' cambiare.
				CodeTarget = Safe;
				QueueToast(TEXT("@keypad:Cassaforte|Inserisci il codice"));
				return;
			}
		}
	}

	const FString Msg = Inter->ExecuteInteractAction(ActionId, this);
	if (!Msg.IsEmpty())
	{
		QueueToast(Msg);
	}
}

void AHuntixCharacter::ExecuteActionOnActor(AActor* Target, const FString& ActionId)
{
	if (!Target) return;
	FocusedInteractable = Target;
	ExecuteFocusAction(ActionId);
}

void AHuntixCharacter::SubmitPanelCode(const FString& Code)
{
	AHuntixInteractableActor* Safe = Cast<AHuntixInteractableActor>(CodeTarget.Get());
	if (!Safe) Safe = Cast<AHuntixInteractableActor>(FocusedInteractable.Get());
	if (!Safe)
	{
		QueueToast(TEXT("Nessuna cassaforte selezionata"));
		return;
	}
	if (Code == Safe->SafeCode)
	{
		Safe->bLocked = false;
		const FString Msg = Safe->ExecuteInteractAction(TEXT("safe_open"), this);
		QueueToast(Msg.IsEmpty() ? TEXT("Cassaforte aperta") : Msg);
	}
	else
	{
		QueueToast(TEXT("Codice errato"));
	}
}

void AHuntixCharacter::SitOn(AActor* Seat)
{
	if (!Seat) return;
	if (bInteractionLocked || bSeated || bSleeping)
	{
		// Durante una clip non si cambia seduta a meta': prima ci si alza.
		if (bSeated || bSleeping) StandUp();
		return;
	}
	bHasPendingSeatedSpec = false;
	SitOnInternal(Seat, nullptr);
}

void AHuntixCharacter::SitOnInternal(AActor* Seat, AActor* FacingTarget)
{
	if (!Seat) return;
	AHuntixInteractableActor* SeatIA = Cast<AHuntixInteractableActor>(Seat);
	const FVector SeatLoc = Seat->GetActorLocation();

	// Direzione in cui il personaggio guardera' da seduto. Per TV/PC si guarda
	// lo schermo; per una seduta normale si guarda verso chi ha toccato l'arredo
	// (cioè il lato frontale da cui si arriva).
	FVector Fwd = FacingTarget
		? (FacingTarget->GetActorLocation() - SeatLoc)
		: (GetActorLocation() - SeatLoc);
	Fwd.Z = 0.f;
	if (Fwd.SizeSquared() < 25.f)
	{
		Fwd = Seat->GetActorForwardVector();
		Fwd.Z = 0.f;
	}
	if (Fwd.IsNearlyZero()) Fwd = FVector::ForwardVector;
	Fwd.Normalize();

	const float SurfaceZ = SeatIA ? SeatIA->GetSurfaceSpot().Z : (SeatLoc.Z + 45.f);
	// Ancora finale sopra la superficie reale della sedia. A fine clip la quota
	// viene comunque verificata usando le anche della posa retargettata.
	FVector Anchor = SeatLoc;
	Anchor.Z = SurfaceZ + 39.f;

	// La capsula parte dalla posizione reale del player e viene portata alla
	// superficie della seduta. La capsula va ridotta per non intersecare il
	// pavimento: il root della posa seduta e' piu' basso di quello in piedi.
	const FVector SitStart = GetActorLocation();
	SitExitZ = SitStart.Z;
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		SavedCapsuleHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
		SavedCapsuleRadius = Capsule->GetUnscaledCapsuleRadius();
		const float SeatedHalfHeight = FMath::Max(SavedCapsuleRadius,
			FMath::Min(40.f, SavedCapsuleHalfHeight));
		Capsule->SetCapsuleSize(SavedCapsuleRadius, SeatedHalfHeight, true);
		SyncMeshToCapsule();
		bSeatCapsuleReduced = true;
	}

	SeatActor = Seat;
	if (SeatIA)
	{
		SeatIA->SetCameraCollisionIgnoredForView(true);
	}
	bSeated = true;
	bSleeping = false;
	bSeatedDown = true;
	bStandingUp = false;
	bLieDownHold = false;
	VerticalVelocity = 0.f;
	bGrounded = true;
	SetActorRotation(Fwd.Rotation());
	SetInteractionLocked(true);
	ApplyCameraMode();
	CurrentInteractionAction = TEXT("sit");

	// Breve allineamento finale alla seduta; la clip difettosa non viene piu' usata.
	bSitTransitionActive = true;
	bSitTransitionStandingUp = false;
	SitTransitionStart = SitStart;
	SitTransitionEnd = Anchor;
	SitTransitionElapsed = 0.f;
	SitTransitionDuration = 0.65f;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[SitTrace] seat=%s start=%.0f,%.0f,%.0f target=%.0f,%.0f,%.0f surfaceZ=%.0f"),
		SeatIA ? *SeatIA->InteractableId : *Seat->GetName(),
		SitStart.X, SitStart.Y, SitStart.Z, Anchor.X, Anchor.Y, Anchor.Z, SurfaceZ));

	if (Needs) Needs->ModifyNeed(TEXT("energy"), 1.f);

	FHuntixAnimSpec Spec = HuntixAnimCatalog::ForAction(
		SeatIA ? SeatIA->Kind : EHuntixInteractableKind::Seat, TEXT("sit"), SeatLoc.Z);
	if (SeatIA)
	{
		const FString Override = SeatIA->GetActionAnimationPath(TEXT("sit"));
		if (!Override.IsEmpty()) Spec.Path = Override;
	}
	if (UAnimSequence* Seq = HuntixAnimCatalog::LoadSequence(Spec.Path))
	{
		const float ClipLen = Seq->GetPlayLength();
		const float RStart = FMath::Clamp(Spec.StartTime, 0.f, FMath::Max(0.f, ClipLen - 0.001f));
		const float REnd = Spec.EndTime < 0.f ? FMath::Max(0.f, ClipLen - 0.001f)
			: FMath::Clamp(Spec.EndTime, 0.f, FMath::Max(0.f, ClipLen - 0.001f));
		const float Rate = FMath::Max(0.05f, FMath::Abs(Spec.PlayRate));
		SitTransitionDuration = FMath::Clamp((REnd - RStart) / Rate, 0.45f, 0.90f);

		bool bSitPoseStarted = false;
		if (InteractionAnim)
		{
			bSitPoseStarted = InteractionAnim->PlayRange(Seq, Spec.StartTime, Spec.EndTime,
				Spec.PlayRate, false, Spec.bHoldAtEnd, false);
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[AnimTrace] action=sit anim=%s len=%.2f range=%.2f-%.2f rate=%.2f hold=%d seated=1 started=%d"),
				*Seq->GetName(), Seq->GetPlayLength(), Spec.StartTime, Spec.EndTime,
				Spec.PlayRate, Spec.bHoldAtEnd ? 1 : 0, bSitPoseStarted ? 1 : 0));
		}
		if (!bSitPoseStarted)
		{
			// Fallback: non lasciare il player bloccato in una transizione
			// senza callback se l'asset non e' compatibile o non parte.
			bSeatedDown = false;
			bSitTransitionActive = false;
			DiagMarkPositionCorrection(GetActorLocation(), Anchor, TEXT("sleep-fallback-anchor"));
			SetActorLocation(Anchor, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	else
	{
		// Nessuna clip: posa finale immediata, senza bloccare il gioco.
		bSeatedDown = false;
		bSitTransitionActive = false;
		DiagMarkPositionCorrection(GetActorLocation(), Anchor, TEXT("sleep-noclip-anchor"));
		SetActorLocation(Anchor, false, nullptr, ETeleportType::TeleportPhysics);
	}
	NotifyAnimationEvent(TEXT("start"));
}

void AHuntixCharacter::LieOn(AActor* Bed)
{
	if (!Bed) return;
	if (bInteractionLocked || bSeated || bSleeping)
	{
		if (bSeated || bSleeping) StandUp();
		return;
	}
	LieOnInternal(Bed);
}

void AHuntixCharacter::LieOnInternal(AActor* Bed)
{
	AHuntixInteractableActor* BedIA = Cast<AHuntixInteractableActor>(Bed);

	// Il letto puo' essere ruotato: usiamo il bound mondiale per capire qual e'
	// l'asse lungo e da quale estremita' il player si e' avvicinato.
	FBox Bounds = Bed->GetComponentsBoundingBox(true);
	if (Bounds.GetSize().IsNearlyZero())
	{
		const FVector C = Bed->GetActorLocation();
		Bounds = FBox(C - FVector(100.f, 200.f, 0.f), C + FVector(100.f, 200.f, 100.f));
	}
	const FVector Center = Bounds.GetCenter();
	const FVector Extent = Bounds.GetExtent();
	const bool bAlongX = Extent.X >= Extent.Y;
	const FVector Axis = bAlongX ? FVector::ForwardVector : FVector::RightVector;
	const float HalfLength = bAlongX ? Extent.X : Extent.Y;
	const float Side = FVector::DotProduct(GetActorLocation() - Center, Axis);
	const FVector Fwd = Side >= 0.f ? -Axis : Axis;
	const FVector Anchor = Center - Fwd * (HalfLength + 30.f);

	SeatActor = Bed;
	if (BedIA)
	{
		BedIA->SetCameraCollisionIgnoredForView(true);
	}
	bSleeping = true;
	bSeated = false;
	bSeatedDown = false;
	bStandingUp = false;
	bLieDownHold = true;
	VerticalVelocity = 0.f;
	bGrounded = true;

	const float BedSurfaceZ = BedIA ? BedIA->GetSurfaceSpot().Z : (Bounds.Min.Z + 52.f);
	FVector NewLoc = Anchor;
	// Clip sdraiata resa in-place: il bacino (Hips scalato ~94.6 unita' * 0.46
	// = 43.5 cm sopra l'origine mesh posta a -88 cm, quindi -44.5) cade sulla
	// superficie del letto.
	NewLoc.Z = BedSurfaceZ + 44.f;
	DiagMarkPositionCorrection(GetActorLocation(), NewLoc, TEXT("teleport-street"));
	SetActorLocation(NewLoc, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(Fwd.Rotation());
	SetInteractionLocked(true);
	ApplyCameraMode();
	CurrentInteractionAction = TEXT("sleep");

	FHuntixAnimSpec Spec = HuntixAnimCatalog::ForAction(
		BedIA ? BedIA->Kind : EHuntixInteractableKind::Bed, TEXT("sleep"), NewLoc.Z);
	if (BedIA)
	{
		const FString Override = BedIA->GetActionAnimationPath(TEXT("sleep"));
		if (!Override.IsEmpty()) Spec.Path = Override;
	}
	if (UAnimSequence* Seq = HuntixAnimCatalog::LoadSequence(Spec.Path))
	{
		if (InteractionAnim)
		{
			InteractionAnim->PlayRange(Seq, Spec.StartTime, Spec.EndTime, Spec.PlayRate,
				false, true, false);
		}
	}
	else
	{
		bLieDownHold = false;
	}

	// Dormire fa passare il tempo e recupera energia (persistito su Android).
	if (Needs) Needs->ModifyNeed(TEXT("energy"), 100.f);
	FHuntixAndroidBridge::SendToAndroid(TEXT("HouseTimeAdvance"), TEXT("{\"minutes\":480}"));
	NotifyAnimationEvent(TEXT("start"));
}

void AHuntixCharacter::StandUp()
{
	if (bStandingUp) return;

	if (bSeated)
	{
		// Clip dedicata per rialzarsi: non invertire la clip di seduta
		// (ora sostituita da una posa statica sicura).
		FHuntixAnimSpec Spec;
		Spec.Path = TEXT("/Game/Animations/Retargeted/Sitting/StandUpFromChair");
		Spec.StartTime = 0.f;
		Spec.EndTime = -1.f;
		Spec.PlayRate = 1.f;
		Spec.bLoop = false;
		UAnimSequence* Seq = HuntixAnimCatalog::LoadSequence(Spec.Path);
		if (!Seq || !InteractionAnim)
		{
			// Nessuna clip: rialza subito la capsula.
			{ const FVector _From = GetActorLocation(); const FVector _To = _From + FVector(0,0,50.f);
			DiagMarkPositionCorrection(_From, _To, TEXT("respawn-nudge"));
			SetActorLocation(_To, false, nullptr, ETeleportType::TeleportPhysics); }
			FinishStandUp();
			return;
		}
		bStandingUp = true;
		bSeatedDown = false;
		bHasPendingSeatedSpec = false;
		SetInteractionLocked(true);
		CurrentInteractionAction = TEXT("stand");

		// Transizione fluida fuori dal sedile e ritorno alla quota da cui ci si
		// era seduti, evitando che l'offset della posa resti anche in piedi.
		{
			const FVector SeatedPos = GetActorLocation();
			const FVector Fwd = GetActorForwardVector();
			const AHuntixInteractableActor* SeatIA =
				Cast<AHuntixInteractableActor>(SeatActor.Get());
			const float ExitDistance = SeatIA
				? FMath::Max(SeatIA->SeatEntryDistance, SavedCapsuleRadius * 2.f)
				: 80.f;
			FVector StandPos = SeatedPos + Fwd * ExitDistance;
			StandPos.Z = SitExitZ;
			bSitTransitionActive = true;
			bSitTransitionStandingUp = true;
			SitTransitionStart = SeatedPos;
			SitTransitionEnd = StandPos;
			SitTransitionElapsed = 0.f;
			const float ClipLen = Seq->GetPlayLength();
			const float RStart = FMath::Clamp(Spec.StartTime, 0.f, FMath::Max(0.f, ClipLen - 0.001f));
			const float REnd = Spec.EndTime < 0.f ? FMath::Max(0.f, ClipLen - 0.001f)
				: FMath::Clamp(Spec.EndTime, 0.f, FMath::Max(0.f, ClipLen - 0.001f));
			const float Rate = FMath::Max(0.05f, FMath::Abs(Spec.PlayRate));
			SitTransitionDuration = FMath::Max(0.1f, (REnd - RStart) / Rate);
		}

		// Alzata dedicata, riprodotta in avanti dall'inizio alla fine.
		InteractionAnim->SwitchPreservingHips(Seq, Spec.StartTime, Spec.EndTime,
			Spec.PlayRate, false, false, false);
		NotifyAnimationEvent(TEXT("start"));
		return;
	}

	if (bSleeping)
	{
		FHuntixAnimSpec Spec;
		Spec.Path = TEXT("/Game/Animations/Retargeted/Bed/GetUpFromBed");
		Spec.StartTime = 5.7f;
		Spec.EndTime = 9.9f;
		Spec.PlayRate = 1.1f;
		Spec.bLoop = false;
		UAnimSequence* Seq = HuntixAnimCatalog::LoadSequence(Spec.Path);
		if (!Seq || !InteractionAnim)
		{
			// Nessuna clip: rialza subito il personaggio alla quota di ingresso.
			FinishStandUp();
			return;
		}
		bStandingUp = true;
		bSeatedDown = false;
		bLieDownHold = false;
		SetInteractionLocked(true);
		CurrentInteractionAction = TEXT("getup");
		InteractionAnim->SwitchPreservingHips(Seq, Spec.StartTime, Spec.EndTime,
			Spec.PlayRate, false, false, false);
		NotifyAnimationEvent(TEXT("start"));
		return;
	}

	// Clip generica in corso: annullala senza toccare lo stato seduto/letto.
	if (bInteractionLocked)
	{
		if (InteractionAnim) InteractionAnim->StopPlayback();
		SetInteractionLocked(false);
		CurrentInteractionAction.Reset();
		CurrentAnimState = 255;
		QueueToast(TEXT("Azione interrotta"));
		NotifyAnimationEvent(TEXT("end"));
	}
}

void AHuntixCharacter::FinishStandUp()
{
	if (bSeated)
	{
		FVector StandingLocation = GetActorLocation();
		StandingLocation.Z = SitExitZ;
		DiagMarkPositionCorrection(GetActorLocation(), StandingLocation, TEXT("interact-stand"));
		SetActorLocation(StandingLocation, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (bSeatCapsuleReduced)
	{
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			Capsule->SetCapsuleSize(SavedCapsuleRadius, SavedCapsuleHalfHeight, true);
			SyncMeshToCapsule();
		}
		bSeatCapsuleReduced = false;
	}
	bStandingUp = false;
	bSeated = false;
	bSleeping = false;
	bSeatedDown = false;
	bLieDownHold = false;
	bSitTransitionActive = false;
	bSitTransitionStandingUp = false;
	bHasPendingSeatedSpec = false;
	if (AHuntixInteractableActor* PreviousSeat = Cast<AHuntixInteractableActor>(SeatActor.Get()))
	{
		PreviousSeat->SetCameraCollisionIgnoredForView(false);
	}
	SeatActor = nullptr;
	CurrentInteractionAction.Reset();
	SetInteractionLocked(false);
	ApplyCameraMode();
	CurrentAnimState = 255;
	QueueToast(TEXT("Ti sei alzato"));
	NotifyAnimationEvent(TEXT("end"));
}

void AHuntixCharacter::SetInteractionLocked(bool bLocked)
{
	bInteractionLocked = bLocked;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (bLocked)
		{
			Move->StopMovementImmediately();
			Move->Velocity = FVector::ZeroVector;
		}
		else if (!bSeated && !bSleeping)
		{
			Move->SetMovementMode(MOVE_Flying);
			Move->Velocity = FVector::ZeroVector;
			VerticalVelocity = 0.f;
		}
	}
}

void AHuntixCharacter::HandleInteractionAnimFinished()
{
	if (bStandingUp)
	{
		FinishStandUp();
		return;
	}

	if (bSeatedDown)
	{
		bSeatedDown = false;
		bSitTransitionActive = false;

		// La posa retargettata puo' avere un offset root diverso tra asset.
		// Allinea le anche alla superficie reale della seduta invece di fidarsi
		// di una quota fissa che lasciava alcuni personaggi sospesi o a terra.
		USkeletalMeshComponent* MeshComp = GetMesh();
		const int32 HipsIndex = MeshComp ? MeshComp->GetBoneIndex(TEXT("Hips")) : INDEX_NONE;
		if (HipsIndex != INDEX_NONE)
		{
			const FVector Hips = MeshComp->GetBoneLocation(TEXT("Hips"), EBoneSpaces::WorldSpace);
			const AActor* Seat = SeatActor.Get();
			const AHuntixInteractableActor* SeatIA = Cast<AHuntixInteractableActor>(Seat);
			const float SurfaceZ = SeatIA
				? SeatIA->GetSurfaceSpot().Z
				: (Seat ? Seat->GetActorLocation().Z + 45.f : Hips.Z);
			const float CorrectionZ = SurfaceZ + 3.f - Hips.Z;
			if (FMath::IsFinite(CorrectionZ) && FMath::Abs(CorrectionZ) <= 120.f)
			{
				FVector AlignedLocation = GetActorLocation();
				AlignedLocation.Z += CorrectionZ;
				DiagMarkPositionCorrection(GetActorLocation(), AlignedLocation, TEXT("sit-align"));
				SetActorLocation(AlignedLocation, false, nullptr, ETeleportType::TeleportPhysics);
			}
			else
			{
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Sit] offset anche non valido: %.1f cm, allineamento saltato"),
					CorrectionZ));
			}
		}
		else
		{
			FHuntixAndroidBridge::Diag(
				TEXT("[Sit] osso Hips assente, impossibile allineare la seduta"));
		}

		FHuntixAnimSpec Next;
		if (bHasPendingSeatedSpec)
		{
			Next = PendingSeatedSpec;
			bHasPendingSeatedSpec = false;
			PendingSeatedSpec = FHuntixAnimSpec();
		}
		else
		{
			// Idle seduto: usa l'override dell'arredo se presente.
			if (AHuntixInteractableActor* SeatIA = Cast<AHuntixInteractableActor>(SeatActor.Get()))
			{
				Next.Path = SeatIA->IdleAnimationPath;
			}
			// Nessun override: mantieni la posa finale della clip di seduta
			// (gia' in hold). Evita lo scatto verso SitIdleUpright, che su
			// questo scheletro retargettato apre le braccia in V.
			if (Next.Path.IsEmpty())
			{
				SetInteractionLocked(true);
				CurrentInteractionAction = TEXT("seated");
				NotifyAnimationEvent(TEXT("seated"));
				return;
			}
			Next.bLoop = true;
			Next.PlayRate = 1.f;
			Next.bSeatedPose = true;
		}

		if (UAnimSequence* Seq = HuntixAnimCatalog::LoadSequence(Next.Path))
		{
			if (InteractionAnim)
			{
				InteractionAnim->SwitchPreservingHips(Seq, Next.StartTime, Next.EndTime,
					Next.PlayRate, Next.bLoop, Next.bHoldAtEnd, Next.bReverse);
			}
			CurrentInteractionAction = Next.bSeatedPose ? TEXT("seated") : TEXT("idle");
		}
		SetInteractionLocked(true);
		NotifyAnimationEvent(TEXT("seated"));
		return;
	}

	if (bLieDownHold)
	{
		// Posa supina trattenuta: la fine clip non deve rimettere in piedi.
		bLieDownHold = false;
		CurrentInteractionAction = TEXT("sleep");
		NotifyAnimationEvent(TEXT("hold"));
		return;
	}

	// Fine clip generica (apri porta, prendi oggetto, saluta...).
	SetInteractionLocked(false);
	CurrentInteractionAction.Reset();
	InteractionTarget = nullptr;
	CurrentAnimState = 255;
	NotifyAnimationEvent(TEXT("end"));
}

void AHuntixCharacter::AlignToInteractable(AActor* Target)
{
	if (!Target) return;

	const FVector TargetLoc = Target->GetActorLocation();
	const FVector Mine = GetActorLocation();
	FVector ToMe = Mine - TargetLoc;
	ToMe.Z = 0.f;
	if (ToMe.SizeSquared() < 25.f)
	{
		ToMe = -Target->GetActorForwardVector();
		ToMe.Z = 0.f;
	}
	if (ToMe.IsNearlyZero()) ToMe = FVector::ForwardVector;
	ToMe.Normalize();

	float Distance = 75.f;
	if (const AHuntixInteractableActor* IA = Cast<AHuntixInteractableActor>(Target))
	{
		Distance = FMath::Clamp(IA->InteractionDistance, 45.f, 130.f);
	}

	const float CurrentDistance = FVector::Dist2D(Mine, TargetLoc);
	if (CurrentDistance > Distance * 1.25f || CurrentDistance < Distance * 0.45f)
	{
		FVector Anchor = TargetLoc + ToMe * Distance;
		Anchor.Z = Mine.Z;
		DiagMarkPositionCorrection(GetActorLocation(), Anchor, TEXT("interact-anchor"));
		SetActorLocation(Anchor, false, nullptr, ETeleportType::TeleportPhysics);
	}
	// Guarda l'oggetto: -ToMe e' la direzione dal player verso il target.
	SetActorRotation((-ToMe).Rotation());
}

AActor* AHuntixCharacter::FindNearestSeat(const FVector& From, float MaxDistance) const
{
	AActor* Best = nullptr;
	float BestDistance = MaxDistance;
	for (TActorIterator<AHuntixInteractableActor> It(GetWorld()); It; ++It)
	{
		AHuntixInteractableActor* Candidate = *It;
		if (!Candidate || Candidate->Kind != EHuntixInteractableKind::Seat || Candidate->bCollected)
		{
			continue;
		}
		const float D = FVector::Dist2D(From, Candidate->GetActorLocation());
		if (D <= BestDistance)
		{
			BestDistance = D;
			Best = Candidate;
		}
	}
	return Best;
}

bool AHuntixCharacter::PlayInteractionSpec(const FHuntixAnimSpec& Spec, AActor* Target)
{
	if (!Spec.IsValid() || !InteractionAnim) return false;
	UAnimSequence* Seq = HuntixAnimCatalog::LoadSequence(Spec.Path);
	if (!Seq) return false;

	SetInteractionLocked(true);
	InteractionTarget = Target;
	CurrentAnimState = 255;
	const bool bOk = InteractionAnim->PlayRange(Seq, Spec.StartTime, Spec.EndTime,
		Spec.PlayRate, Spec.bLoop, Spec.bHoldAtEnd, Spec.bReverse);
	if (!bOk)
	{
		SetInteractionLocked(false);
		return false;
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[AnimTrace] action=%s anim=%s len=%.2f range=%.2f-%.2f rate=%.2f loop=%d hold=%d reverse=%d seated=%d"),
		*CurrentInteractionAction, *Seq->GetName(), Seq->GetPlayLength(),
		Spec.StartTime, Spec.EndTime, Spec.PlayRate,
		Spec.bLoop ? 1 : 0, Spec.bHoldAtEnd ? 1 : 0,
		Spec.bReverse ? 1 : 0, bSeated ? 1 : 0));
	if (const AHuntixInteractableActor* IA = Cast<AHuntixInteractableActor>(Target))
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[InteractTrace] action=%s id=%s kind=%d open=%d actor=%.0f,%.0f,%.0f"),
			*CurrentInteractionAction, *IA->InteractableId, static_cast<int32>(IA->Kind),
			IA->bOpen ? 1 : 0, IA->GetActorLocation().X, IA->GetActorLocation().Y,
			IA->GetActorLocation().Z));
	}
	NotifyAnimationEvent(TEXT("start"));
	return true;
}

void AHuntixCharacter::BeginSeatedAction(AActor* Source, const FString& ActionId,
	const FHuntixAnimSpec& Spec)
{
	if (!Source || !Spec.IsValid()) return;

	// Gia' seduto: cambia direttamente la clip mantenendo il bacino.
	if (bSeated)
	{
		if (UAnimSequence* Seq = HuntixAnimCatalog::LoadSequence(Spec.Path))
		{
			if (InteractionAnim)
			{
				SetInteractionLocked(true);
				InteractionAnim->SwitchPreservingHips(Seq, Spec.StartTime, Spec.EndTime,
					Spec.PlayRate, Spec.bLoop, Spec.bHoldAtEnd, Spec.bReverse);
				CurrentInteractionAction = ActionId;
				NotifyAnimationEvent(TEXT("start"));
			}
		}
		return;
	}
	if (bSleeping)
	{
		QueueToast(TEXT("Svegliati prima di usare questo oggetto"));
		return;
	}

	const float Radius = (Cast<AHuntixInteractableActor>(Source) &&
		Cast<AHuntixInteractableActor>(Source)->Kind == EHuntixInteractableKind::TV) ? 700.f : 500.f;
	AActor* Seat = FindNearestSeat(Source->GetActorLocation(), Radius);
	if (!Seat)
	{
		QueueToast(TEXT("Serve una sedia o un divano vicino"));
		return;
	}

	PendingSeatedSpec = Spec;
	bHasPendingSeatedSpec = true;
	SitOnInternal(Seat, Source);
}

void AHuntixCharacter::TriggerInteractionAnimation(AActor* Target, const FString& ActionId)
{
	if (!Target || bStandingUp) return;
	// Durante un'azione in piedi non si incastrano altre clip.
	if (bInteractionLocked && !bSeated && !bSleeping) return;
	// Sedersi/dormire sono gia' gestiti da SitOn/LieOn (chiamati dall'oggetto).
	if (ActionId == TEXT("sit") || ActionId == TEXT("sleep")) return;

	AHuntixInteractableActor* IA = Cast<AHuntixInteractableActor>(Target);
	const EHuntixInteractableKind Kind = IA ? IA->Kind : EHuntixInteractableKind::Generic;

	FHuntixAnimSpec Spec = HuntixAnimCatalog::ForAction(Kind, ActionId,
		Target->GetActorLocation().Z);
	if (IA)
	{
		const FString Override = IA->GetActionAnimationPath(ActionId);
		if (!Override.IsEmpty()) Spec.Path = Override;
	}
	if (!Spec.IsValid()) return;

	if (Spec.bSeatedPose)
	{
		BeginSeatedAction(Target, ActionId, Spec);
		return;
	}

	if (bSeated || bSleeping)
	{
		QueueToast(TEXT("Alzati prima di fare questa azione"));
		return;
	}

	AlignToInteractable(Target);
	CurrentInteractionAction = ActionId;
	if (!PlayInteractionSpec(Spec, Target))
	{
		CurrentInteractionAction.Reset();
	}
}

void AHuntixCharacter::PlayEmote(const FString& EmoteId)
{
	if (bInteractionLocked || bSeated || bSleeping) return;
	const FHuntixAnimSpec Spec = HuntixAnimCatalog::ForEmote(EmoteId);
	if (!Spec.IsValid()) return;
	CurrentInteractionAction = FString::Printf(TEXT("emote_%s"), *EmoteId);
	PlayInteractionSpec(Spec, nullptr);
}

FString AHuntixCharacter::GetCurrentAnimationName() const
{
	if (InteractionAnim && InteractionAnim->GetCurrentSequence())
	{
		return InteractionAnim->GetCurrentSequence()->GetName();
	}
	return FString();
}

void AHuntixCharacter::NotifyAnimationEvent(const TCHAR* Phase) const
{
	const FString Json = FString::Printf(
		TEXT("{\"action\":\"%s\",\"anim\":\"%s\",\"phase\":\"%s\",\"seated\":%s,\"sleeping\":%s}"),
		*CurrentInteractionAction, *GetCurrentAnimationName(), Phase,
		bSeated ? TEXT("true") : TEXT("false"),
		bSleeping ? TEXT("true") : TEXT("false"));
	FHuntixAndroidBridge::SendToAndroid(TEXT("HouseInteractionAnim"), Json);
}

void AHuntixCharacter::ModifyNeed(const FString& Need, float Delta)
{
	if (Needs) Needs->ModifyNeed(Need, Delta);
}

float AHuntixCharacter::GetNeed(const FString& Need) const
{
	return Needs ? Needs->GetNeed(Need) : 100.f;
}

void AHuntixCharacter::AddInventory(const FString& Item, int32 Count)
{
	if (Needs) Needs->AddInventory(Item, Count);
}

bool AHuntixCharacter::ConsumeInventory(const FString& Item, int32 Count)
{
	return Needs ? Needs->ConsumeInventory(Item, Count) : false;
}

void AHuntixCharacter::TryApplySnapshot()
{
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	if (!GI) return;
	UHuntixInteractionSubsystem* Inter = GI->GetSubsystem<UHuntixInteractionSubsystem>();
	if (!Inter) return;
	const int32 V = Inter->GetSnapshotVersion();
	if (V == AppliedSnapshotVersion) return;
	AppliedSnapshotVersion = V;

	if (Needs)
	{
		const FString N = Inter->GetNeedsSnapshot();
		if (!N.IsEmpty()) Needs->ApplyNeedsSnapshot(N);
		const FString I = Inter->GetInventorySnapshot();
		if (!I.IsEmpty()) Needs->ApplyInventorySnapshot(I);
	}
	RepairKitCount = Inter->GetRepairKits();
}

FString AHuntixCharacter::ConsumePendingToast()
{
	if (PendingToast.IsEmpty()) return FString();
	FString Out = PendingToast;
	PendingToast.Reset();
	return Out;
}

void AHuntixCharacter::QueueToast(const FString& Msg)
{
	PendingToast = Msg;
}

void AHuntixCharacter::ApplyMovementPenalty()
{
	// L'energia viene applicata nel Tick (MaxFlySpeed): qui nessuna azione extra.
}

void AHuntixCharacter::SetWardrobePreviewMode(bool bEnable)
{
	bWardrobePreviewMode = bEnable;
	if (bWardrobePreviewMode)
	{
		WardrobePreviewYaw = GetActorRotation().Yaw;
		// Camera frontale a figura intera (terza persona, davanti al personaggio).
		bThirdPerson = true;
		ApplyCameraMode();
		if (CameraBoom)
		{
			// Figura intera centrata (più distante per non tagliare testa/piedi).
			CameraBoom->TargetArmLength = 360.f;
			CameraBoom->SocketOffset = FVector(0.f, 0.f, 10.f);
		}
		// Piazza la camera davanti al personaggio (control rotation opposta al facing).
		if (AController* C = GetController())
		{
			C->SetControlRotation(FRotator(-5.f, WardrobePreviewYaw + 180.f, 0.f));
		}
		SetActorRotation(FRotator(0.f, WardrobePreviewYaw, 0.f));

		// Guardaroba: animazione Idle di Remy in loop (stessa clip usata in gameplay,
		// nessuna duplicazione, nessun Animation Blueprint nuovo).
		if (GetMesh())
		{
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			GetMesh()->SetPlayRate(1.f);
			GetMesh()->SetPosition(0.f);
			if (IdleAnim)
			{
				GetMesh()->PlayAnimation(IdleAnim, true);
				CurrentAnimState = 0;
			}
			if (UAnimSingleNodeInstance* Single = GetMesh()->GetSingleNodeInstance())
			{
				Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
			}
		}
		// Un'eventuale clip di interazione in hold non deve bloccare la posa in T/rest.
		if (InteractionAnim && InteractionAnim->IsActive())
		{
			InteractionAnim->StopPlayback();
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Wardrobe] preview idle active=%d idleAnim=%s"),
			IdleAnim ? 1 : 0, IdleAnim ? *IdleAnim->GetName() : TEXT("none")));

		// Blocca input movimento mentre si prova l'outfit.
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
		{
			Move->StopMovementImmediately();
			Move->Velocity = FVector::ZeroVector;
		}
	}
	else
	{
		// Ripristina camera/movimento normale. La locomozione riprende la sua animazione.
		CurrentAnimState = 255;
		if (bUsesLocomotionBlendSpace && GetMesh() && LocomotionBlendSpace)
		{
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			GetMesh()->PlayAnimation(LocomotionBlendSpace, true);
			if (UAnimSingleNodeInstance* Single = GetMesh()->GetSingleNodeInstance())
			{
				Single->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
				Single->SetBlendSpacePosition(FVector(0.f, 0.f, 0.f));
			}
		}
		else if (bUsesLocomotionAnimBP && GetMesh())
		{
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			if (LocomotionAnimClass)
			{
				GetMesh()->SetAnimInstanceClass(LocomotionAnimClass);
			}
		}
		ApplyCameraMode();
	}
}

void AHuntixCharacter::AddWardrobePreviewYaw(float DeltaYaw)
{
	if (!bWardrobePreviewMode) return;
	WardrobePreviewYaw = FMath::UnwindDegrees(WardrobePreviewYaw + DeltaYaw);
	SetActorRotation(FRotator(0.f, WardrobePreviewYaw, 0.f));
	// Mantieni la camera frontale mentre il personaggio ruota.
	if (AController* C = GetController())
	{
		C->SetControlRotation(FRotator(-5.f, WardrobePreviewYaw + 180.f, 0.f));
	}
}
