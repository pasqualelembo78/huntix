#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "HuntixInteractable.h"
#include "HuntixInteractionAnimComponent.h"
#include "HuntixCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UAnimSequence;
class AHuntixPropActor;
class UHuntixNeedsComponent;
class UHuntixAvatarComponent;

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

	/** Corsa (stile gioco mobile): toggle da menu/HUD. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Movement")
	void SetRunEnabled(bool bEnable);

	UFUNCTION(BlueprintCallable, Category = "Huntix|Movement")
	void ToggleRun();

	UFUNCTION(BlueprintPure, Category = "Huntix|Movement")
	bool IsRunEnabled() const { return bRunEnabled; }

	UFUNCTION(BlueprintCallable, Category = "Huntix|Character")
	void SetSuperSpeedEnabled(bool bEnable);
	UFUNCTION(BlueprintCallable, Category = "Huntix|Character")
	void ToggleSuperSpeed();
	bool IsSuperSpeedEnabled() const { return bSuperSpeedEnabled; }

	/** Salto manuale: in MOVE_Flying il salto nativo del Character non si applica. */
	virtual void Jump() override;

	/** Interazione casa: prendi/posa/raccogli/ripara in base al contesto. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void Interact();

	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void DropHeld();

	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void ThrowHeld();

	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void RotateHeld(float Degrees = 30.f);

	void RotateHeldStep() { RotateHeld(30.f); }

	UFUNCTION(BlueprintPure, Category = "Huntix|Interact")
	bool IsHoldingProp() const { return HeldProp != nullptr; }

	UFUNCTION(BlueprintPure, Category = "Huntix|Avatar")
	UHuntixAvatarComponent* GetAvatar() const { return Avatar; }

	/** Modalita' guardaroba 3D: camera frontale + rotazione personaggio. */
	void SetWardrobePreviewMode(bool bEnable);
	bool IsWardrobePreviewMode() const { return bWardrobePreviewMode; }
	void AddWardrobePreviewYaw(float DeltaYaw);

	UFUNCTION(BlueprintPure, Category = "Huntix|Interact")
	FString GetInteractPrompt() const;

	/** Numero di kit riparazione vetri (sincronizzato da Android). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact")
	int32 RepairKitCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Movement")
	float WalkSpeed = 320.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Movement")
	float RunSpeed = 650.f;

	/** Super velocita' (debug/fun): attivabile dal menu Azioni. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Movement")
	float SuperSpeed = 1800.f;

	// ── Sistema universale di interazione ──────────────────────────────────
	/** Nome dell'oggetto sotto focus (vuoto se nessuno). */
	UFUNCTION(BlueprintPure, Category = "Huntix|Interact")
	FString GetFocusName() const;

	/** Azioni contestuali disponibili sull'oggetto sotto focus. */
	UFUNCTION(BlueprintPure, Category = "Huntix|Interact")
	TArray<FInteractAction> GetFocusActions() const;

	UFUNCTION(BlueprintPure, Category = "Huntix|Interact")
	bool HasFocusInteractable() const;

	/** Serial del menu contestuale richiesto (l'HUD lo osserva). */
	UFUNCTION(BlueprintPure, Category = "Huntix|Interact")
	int32 GetFocusMenuSerial() const { return FocusMenuSerial; }

	/** Messaggio pendente da mostrare (toast/pannello), consumato dall'HUD. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	FString ConsumePendingToast();

	void QueueToast(const FString& Msg);

	/** Codice inserito nel keypad per la cassaforte sotto focus. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void SubmitPanelCode(const FString& Code);

	/** Esegue un'azione dell'oggetto sotto focus (id da GetFocusActions). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void ExecuteFocusAction(const FString& ActionId);

	/** Tap su oggetto: singola azione -> esegue, piu' azioni -> apre menu HUD. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void RequestFocusInteraction();

	/** Apre il menu contestuale nell'HUD per il focus corrente. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void OpenFocusMenu();

	/** Attore attualmente sotto focus (fixture/generico), o null. */
	UFUNCTION(BlueprintPure, Category = "Huntix|Interact")
	AActor* GetFocusTarget() const { return FocusedInteractable.Get(); }

	/**
	 * Esegue un'azione su un bersaglio esplicito: il menu HUD cattura
	 * l'oggetto quando si apre, cosi' muovere la camera non cambia il target.
	 */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void ExecuteActionOnActor(AActor* Target, const FString& ActionId);

	/**
	 * Inoltro dei tocchi dal PlayerController (InputTouch): qui arriva la
	 * posizione schermo reale del dito, che su Android GetMousePosition()
	 * non fornisce.
	 */
	void TouchBeginAt(const FVector2D& ScreenPos);
	void TouchMoveAt(const FVector2D& ScreenPos);
	void TouchEndAt(const FVector2D& ScreenPos);

	/** Prende in mano un arredo (long-press) per spostarlo nella casa. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void BeginMoveInteractable(AActor* Actor);

	/** Ruota di N gradi un arredo (azione contestuale). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void RotateInteractable(AActor* Actor, float Degrees = 45.f);

	UFUNCTION(BlueprintPure, Category = "Huntix|Interact")
	bool IsMovingInteractable() const { return MovingInteractable.IsValid(); }

	// ── Seduta / letto ──────────────────────────────────────────────────────
	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void SitOn(AActor* Seat);

	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void LieOn(AActor* Bed);

	UFUNCTION(BlueprintCallable, Category = "Huntix|Interact")
	void StandUp();

	UFUNCTION(BlueprintPure, Category = "Huntix|Interact")
	bool IsSeatedOrSleeping() const { return bSeated || bSleeping; }

	// ── Animazioni di interazione (clip retargettate Motifect) ─────────────
	/**
	 * Esegue la clip associata a un'azione dell'oggetto (catalogo + override
	 * dichiarati dall'arredo). Gestisce allineamento, blocco movimento,
	 * posa seduta e ritorno alla locomozione.
	 */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Animation")
	void TriggerInteractionAnimation(AActor* Target, const FString& ActionId);

	/** Emote one-shot (saluto, stiramento, scopa...). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Animation")
	void PlayEmote(const FString& EmoteId);

	UFUNCTION(BlueprintPure, Category = "Huntix|Animation")
	bool IsInteractionAnimLocked() const { return bInteractionLocked; }

	UFUNCTION(BlueprintPure, Category = "Huntix|Animation")
	FString GetCurrentInteractionAction() const { return CurrentInteractionAction; }

	/** Nome clip per l'HUD/diagnostica (vuoto se nessuna). */
	UFUNCTION(BlueprintPure, Category = "Huntix|Animation")
	FString GetCurrentAnimationName() const;

	// ── Bisogni / inventario (delega al componente) ────────────────────────
	UFUNCTION(BlueprintCallable, Category = "Huntix|Needs")
	void ModifyNeed(const FString& Need, float Delta);

	UFUNCTION(BlueprintPure, Category = "Huntix|Needs")
	float GetNeed(const FString& Need) const;

	UFUNCTION(BlueprintCallable, Category = "Huntix|Inventory")
	void AddInventory(const FString& Item, int32 Count);

	UFUNCTION(BlueprintCallable, Category = "Huntix|Inventory")
	bool ConsumeInventory(const FString& Item, int32 Count);

	UHuntixNeedsComponent* GetNeedsComponent() const { return Needs; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void FaceRotation(FRotator NewControlRotation, float DeltaTime = 0.f) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void MoveForward(float Value);
	void MoveRight(float Value);
	void Turn(float Value);
	void LookUp(float Value);
	/** Camera da joystick analogico destro (valore continuo -1..1, scalato per dt). */
	void TurnRate(float Value);
	void LookUpRate(float Value);
	/**
	 * Rilascio del joystick (transizione input attivo -> 0): ferma
	 * immediatamente il moto XY residuo (zero velocity, niente glide
	 * e nessun scatto indietro dopo il rilascio).
	 */
	void StopOnInputRelease(float PrevMoveForward, float PrevMoveRight);

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** Sensibilita' look da mouse (delta). */
	UPROPERTY(EditAnywhere, Category = "Huntix|Character")
	float LookSensitivity = 2.0f;

	/** AnimBlueprint di locomozione (Remy_Locomotion_AnimBP). Se valido, sostituisce il playback manuale. */
	UPROPERTY(EditDefaultsOnly, Category = "Huntix|Animation")
	TSubclassOf<UAnimInstance> LocomotionAnimClass;

	/** BlendSpace1D locomozione (Idle/Walk/Run) guidato direttamente da codice. */
	UPROPERTY(Transient)
	TObjectPtr<class UBlendSpace1D> LocomotionBlendSpace;

	/** BlendSpace2D locomozione direzionale (avanti/indietro/strafe/diagonali). */
	UPROPERTY(Transient)
	TObjectPtr<class UBlendSpace> LocomotionBlendSpace2D;

	/** True quando la locomozione usa direttamente il BlendSpace1D (bypass AnimBP). */
	bool bUsesLocomotionBlendSpace = false;

	/** True quando la locomozione usa il BlendSpace2D direzionale. */
	bool bUsesLocomotionBlendSpace2D = false;

	int32 DirSectorLogged = -1;
	double DirDiagLogS = 0.0;

	/** Velocita' yaw camera per joystick analogico destro (gradi/sec reali a deflessione piena). */
	UPROPERTY(EditAnywhere, Category = "Huntix|Character")
	float LookYawRate = 140.0f;

	/** Velocita' pitch camera per joystick analogico destro (gradi/sec reali a deflessione piena). */
	UPROPERTY(EditAnywhere, Category = "Huntix|Character")
	float LookPitchRate = 110.0f;

	/**
	 * Dead zone software per il look analogico (0..1). Deve essere >= la dead
	 * zone dell'asse nel DefaultInput.ini (0.15 per Gamepad_RightX/Y) per non
	 * essere effettivamente inefficace: il valore reale e' la piu' alta tra
	 * le due.
	 */
	UPROPERTY(EditAnywhere, Category = "Huntix|Character")
	float LookStickDeadZone = 0.15f;

	/**
	 * Dead zone software per i joystick di movimento (0..1). Deve essere
	 * >= la dead zone dell'asse nel DefaultInput.ini (0.25 per
	 * Gamepad_LeftX/Y) cosi' le micro-deflessioni vicino al centro non
	 * generano movimento.
	 */
	UPROPERTY(EditAnywhere, Category = "Huntix|Character")
	float MoveStickDeadZone = 0.25f;

	/** Braccio piu' corto: negli interni (stanze 330 cm) evita di incastrarsi. */
	UPROPERTY(EditAnywhere, Category = "Huntix|Camera")
	float ThirdPersonArmLength = 380.0f;

	UPROPERTY(EditAnywhere, Category = "Huntix|Camera")
	FVector FirstPersonCameraOffset = FVector(0.f, 0.f, 64.f);

	/** Pivot appena sopra la capsula: camera all'altezza degli occhi, stabile. */
	UPROPERTY(EditAnywhere, Category = "Huntix|Camera")
	FVector ThirdPersonSocketOffset = FVector(0.f, 0.f, 30.f);

	/** Distanza in cm tra i piedi e il pavimento (0 = piedi a contatto). */
	UPROPERTY(EditAnywhere, Category = "Huntix|Pedone")
	float GroundClearance = 0.0f;

	/**
	 * Massimo dislivello in salita che si sale "a gradino" (cm). Oltre questa
	 * soglia la superficie sopra i piedi viene ignorata: senza limite il pawn
	 * veniva teletrasportato di 80-180 cm in su su qualunque collider (tetti
	 * degli edifici OSM dentro la villa) e sembrava "in aria".
	 */
	UPROPERTY(EditAnywhere, Category = "Huntix|Pedone")
	float MaxStepUp = 45.0f;

	/** Limite indipendente dell'auto-step; non amplia lo snap del pavimento. */
	UPROPERTY(EditAnywhere, Category = "Huntix|Pedone", meta = (ClampMin = "2.0", ClampMax = "50.0"))
	float MaxAutoStepHeight = 50.0f;

	/** Velocita' massima di caduta in cm/s (solo per il clamp verticale manuale). */
	UPROPERTY(EditAnywhere, Category = "Huntix|Pedone")
	float MaxFallSpeed = 2500.0f;

	void UpdateThirdPersonAnim();
	bool UpdateTraversal(float DeltaSeconds);
	bool TryAutoStepUp(float DeltaSeconds);
	bool TryStartTraversal(float DeltaSeconds);

	UFUNCTION()
	void HandleInteractionAnimFinished();

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdleAnim;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> WalkAnim;

	/** True quando la locomozione e' guidata dall'AnimBP (BlendSpace). */
	bool bUsesLocomotionAnimBP = false;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> RunAnim;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> JumpAnim;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> TurnLeftAnim;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> TurnRightAnim;

private:
	void ApplyCameraMode();
	/** Mantiene l’origine ai piedi della mesh allineata al fondo della capsula. */
	void SyncMeshToCapsule();
	/** Diagnostica camera: control rotation, rotazione boom/camera, braccio. */
	void LogCameraState(const TCHAR* Tag);
	void LogMoveAxis(const TCHAR* AxisName, float Value, float& LastLoggedValue);

	/** Gravita' manuale + aggancio alla quota DEM (MOVE_Flying non la applica). */
	void UpdateVerticalMovement(float DeltaSeconds);

	/**
	 * Rileva il blocco reale del movimento contro la geometria.
	 *
	 * In MOVE_Flying (usato perche' il terreno procedurale non e' un floor
	 * camminabile) il CMC NON azzera Velocity quando SafeMoveUpdatedComponent
	 * viene bloccato da un collider: la velocita' resta a MaxFlySpeed (~190)
	 * e quando l'ostacolo cede viene rilasciata tutta insieme -> "scatto".
	 * Con input premuto, velocita' XY alta e spostamento reale ~0 per piu'
	 * frame consecutivi, azzeriamo la sola componente XY di Velocity finche'
	 * il blocco persiste. Z (gravita'/snap manuale) non viene toccata.
	 */
	void UpdateBlockedMovement(float DeltaSeconds);

	void UpdateInteractionFocus();
	AHuntixPropActor* TraceProp() const;
	void HoldProp(AHuntixPropActor* Prop);
	void ReleaseHeld(bool bThrow);
	void NotifyPropState(const AHuntixPropActor* Prop, const TCHAR* Action) const;

	void OnTouchPressed();
	void OnTouchReleased();
	void HandleTouchHold();
	AHuntixPropActor* TracePropAtScreenPosition(const FVector2D& ScreenPos) const;
	AActor* TraceInteractableAtScreenPosition(const FVector2D& ScreenPos) const;
	/** Arredo interattivo piu' vicino al player (tap impreciso su mobile). */
	AActor* FindNearestInteractable(float MaxDistance) const;
	void UpdateFocusFromTrace();
	void ApplyMovementPenalty();
	void TryApplySnapshot();

	/**
	 * Traccia il pavimento fisico calpestabile (villa, gradini, terreno) partendo
	 * da SOPRA la testa: cosi' lo trova anche se il pawn e' sprofondato sotto di
	 * esso (spawn/teleport + DEM inclinato). Scarta soffitti e superfici sopra la
	 * testa. MaxUp = quanto si puo' salire a gradino (cm): le superfici piu' alte
	 * dei piedi + MaxUp non sono "pavimento" e vengono ignorate. OutFloorZ =
	 * quota del piano trovato, OutHitName = attore/componente colpito (diag).
	 */
	bool TracePhysicalFloor(const FVector& Loc, float HalfHeight, float MaxUp,
		float& OutFloorZ, FString* OutHitName = nullptr) const;

	/** Diagnostica una tantum: pawn/controller/CMC effettivamente usati. */
	void LogMovementAudit();

	/** Diagnostica: logga (throttled) un SetActorLocation che cambia XY. */
	void DiagSetActorLocationXY(const FVector& OldLoc, const FVector& NewLoc, const TCHAR* Tag);
	/** Diagnostica temporanea: una riga per frame, confronto coordinate reali. */
	void LogPositionDiagFrame(float DeltaSeconds);
	void DiagMarkPositionCorrection(const FVector& From, const FVector& To, const TCHAR* Reason);

	bool bThirdPerson = false;
	uint8 CurrentAnimState = 255;
	uint8 JumpAnimPhase = 255;
	// Sincronizzazione della clip Jump con la traiettoria fisica reale.
	bool bJumpAnimationActive = false;
	bool bLandingAnimationPending = false;
	float LandingAnimationEndTime = 0.f;
	float JumpAnimationElapsed = 0.f;
	float JumpAnimationRemaining = 0.f;
	float JumpAnimationStartZ = 0.f;
	float TurnAnimYawRate = 0.f;
	bool bLoggedMoveInput = false;
	bool bMovementAuditLogged = false;
	bool bGrounded = false;

	// ── Diagnostica camera ──────────────────────────────────────────────
	// Il control rotation deve cambiare solo per input di sguardo (Turn/
	// LookUp) o per un teleport esplicito: ogni altra variazione e' uno
	// "scatto" della camera e viene loggata con il delta esatto.
	float LastCtrlYaw = 0.f;
	float LastCtrlPitch = 0.f;
	bool bLookInputThisFrame = false;
	bool bCameraDiagPrimed = false;
	double CameraDesyncLogTime = 0.0;
	// Sorgente di verita' per Z: PhysFlying azzera/attenua Velocity.Z con la
	// sua braking, quindi non possiamo usare Move->Velocity.Z come accumulatore.
	float VerticalVelocity = 0.f;
	float GroundLogCooldown = 5.f;
	float MoveDiagCooldown = 2.f;
	float MoveTraceCooldown = 0.f;
	bool bPrevGrounded = false;
	float AirborneElapsed = 0.f;
	FString PrevFloorHit;
	FVector LastTracePos = FVector::ZeroVector;
	FVector LastTraceVel = FVector::ZeroVector;
	float LastTraceTime = -1.f;
	bool bHasLastTracePos = false;
	double LastXYRewriteLogS = -100.0;
	double LastFaceRotLogS = -100.0;
	float LastMoveForward = 0.f;
	float LastMoveRight = 0.f;
	float MoveInputYaw = 0.f;
	bool bMoveInputActive = false;
	float LastLoggedMoveForward = 0.f;
	float LastLoggedMoveRight = 0.f;

	// Stato del rilevatore di blocco (vedi UpdateBlockedMovement).
	FVector LastFramePos = FVector::ZeroVector;
	float LastFrameTime = -1.f;
	bool bHasLastFramePos = false;
	int32 BlockedFrameCount = 0;
	bool bMoveBlocked = false;
	double LastBlockedLogS = -100.0;

	bool bTraversalActive = false;
	int32 TraversalBlockedFrames = 0;
	float TraversalElapsed = 0.f;
	double LastAutoStepTime = -100.0;
	float TraversalDuration = 0.f;
	float TraversalArcHeight = 0.f;
	FVector TraversalStart = FVector::ZeroVector;
	FVector TraversalTarget = FVector::ZeroVector;
	UAnimSequence* TraversalAnim = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> TraversalVaultAnim;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> TraversalJumpAnim;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> TraversalStepAnim;
	double LastTraversalTime = -100.0;

	// ── Diagnostica temporanea POSITION-JUMP (non altera movimento/fisica) ──
	FVector DiagPrevCapsulePos = FVector::ZeroVector;
	FVector DiagPrevVelocity = FVector::ZeroVector;
	bool bDiagHasPrevPos = false;
	double DiagReleaseWindowUntil = -1.0;
	double DiagLastReleaseTime = -100.0;
	bool bDiagPrevMoveInputActive = false;
	bool bDiagPosCorrectedThisFrame = false;
	FString DiagCorrectionReason;
	FVector DiagCorrectionFrom = FVector::ZeroVector;
	FVector DiagCorrectionTo = FVector::ZeroVector;
	int32 DiagCorrectionCountThisFrame = 0;
	FVector DiagPreTickPos = FVector::ZeroVector;
	TArray<double> DiagFrameTimes;
	TArray<FString> DiagFrameLines;

	UPROPERTY(Transient)
	TObjectPtr<AHuntixPropActor> HeldProp;

	UPROPERTY(Transient)
	TObjectPtr<AHuntixPropActor> FocusedProp;

	/** Fixture/generic interactable sotto focus (non-proprio). */
	UPROPERTY(Transient)
	TObjectPtr<AActor> FocusedInteractable;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Needs")
	TObjectPtr<UHuntixNeedsComponent> Needs;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Avatar")
	TObjectPtr<UHuntixAvatarComponent> Avatar;

	bool bWardrobePreviewMode = false;
	bool bRunEnabled = true;
	bool bSuperSpeedEnabled = false;
	float WardrobePreviewYaw = 0.f;

	float InteractTraceCooldown = 0.f;

	bool bSeated = false;
	bool bSleeping = false;
	TWeakObjectPtr<AActor> SeatActor;

	// ── Stato del layer di animazione interazione ──────────────────────────
	UPROPERTY(VisibleAnywhere, Category = "Huntix|Animation")
	TObjectPtr<UHuntixInteractionAnimComponent> InteractionAnim;

	/** Input/movimento bloccati durante una clip o mentre si e' seduti. */
	bool bInteractionLocked = false;
	/** Fase "mi sto sedendo": al termine passa all'idle/azione seduta. */
	bool bSeatedDown = false;
	/** Fase "mi sto alzando": al termine sblocca il movimento. */
	bool bStandingUp = false;
	/** Posa trattenuta (letto): nessun ritorno automatico. */
	bool bLieDownHold = false;
	// Transizione capsula durante seduta/alzata (rende visibile l'abbassamento).
	bool bSitTransitionActive = false;
	bool bSitTransitionStandingUp = false;
	bool bSeatCapsuleReduced = false;
	float SitTransitionElapsed = 0.f;
	float SitTransitionDuration = 0.f;
	float SitExitZ = 0.f;
	float SavedCapsuleRadius = 34.f;
	FVector SitTransitionStart = FVector::ZeroVector;
	FVector SitTransitionEnd = FVector::ZeroVector;
	FString CurrentInteractionAction;
	TWeakObjectPtr<AActor> InteractionTarget;

	/** Azione da avviare appena finita la seduta (PC, TV, mangiare). */
	FHuntixAnimSpec PendingSeatedSpec;
	bool bHasPendingSeatedSpec = false;

	void SitOnInternal(AActor* Seat, AActor* FacingTarget);
	void LieOnInternal(AActor* Bed);
	void FinishStandUp();
	bool PlayInteractionSpec(const FHuntixAnimSpec& Spec, AActor* Target);
	void BeginSeatedAction(AActor* Source, const FString& ActionId, const FHuntixAnimSpec& Spec);
	AActor* FindNearestSeat(const FVector& From, float MaxDistance) const;
	void AlignToInteractable(AActor* Target);
	void SetInteractionLocked(bool bLocked);
	void NotifyAnimationEvent(const TCHAR* Phase) const;

	/**
	 * Bersaglio del keypad: la cassaforte toccata resta memorizzata anche se
	 * il focus della camera cambia mentre l'utente digita il codice.
	 */
	TWeakObjectPtr<AActor> CodeTarget;
	float SavedCapsuleHalfHeight = 88.f;
	int32 AppliedSnapshotVersion = -1;
	int32 FocusMenuSerial = 0;
	FString PendingToast;

	// Tap/long-press su oggetto (Opzione 1)
	bool bTouchDown = false;
	bool bLongPressGrabbed = false;
	bool bTouchLookDrag = false;
	/** Il tocco e' iniziato su una zona joystick virtuale: ignora interazione/tap. */
	bool bTouchIsJoystickZone = false;
	FVector2D TouchDownScreenPos = FVector2D::ZeroVector;
	/** Ultima posizione del dito (Android non ha posizione mouse). */
	FVector2D TouchCurrentScreenPos = FVector2D::ZeroVector;
	FVector2D TouchLastLookPos = FVector2D::ZeroVector;
	double TouchDownTime = 0.0;
	TWeakObjectPtr<AHuntixPropActor> TouchDownProp;
	/** Arredo toccato al touch-down (long-press = spostamento diretto). */
	TWeakObjectPtr<AActor> TouchDownInteractable;
	/** Arredo attualmente in mano (segue il player, tap = posa). */
	TWeakObjectPtr<AActor> MovingInteractable;

};
