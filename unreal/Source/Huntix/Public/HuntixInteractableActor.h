#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntixInteractable.h"
#include "HuntixInteractableActor.generated.h"

class UStaticMeshComponent;
class USceneComponent;
class UPointLightComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/**
 * Oggetto interattivo universale (arredo, elettrodomestico, porta, seduta...).
 * Un solo attore con comportamento data-driven per categoria: aggiungere un
 * frigorifero in un bar non richiede una nuova classe.
 *
 * Collisione: QueryOnly sul canale Visibility (per il raycast del player).
 * Non blocca il pawn per default: gli arredi demo non devono intrappolare il
 * giocatore; le porte possono bloccare il pawn con bBlockPawnWhenClosed.
 */
UCLASS()
class HUNTIX_API AHuntixInteractableActor : public AActor, public IHuntixInteractable
{
	GENERATED_BODY()

public:
	AHuntixInteractableActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	// ── Configurazione (GameMode) ────────────────────────────────────────────
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") FString InteractableId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") EHuntixInteractableKind Kind = EHuntixInteractableKind::Generic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") bool bOpen = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") bool bOn = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") bool bLocked = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") bool bBroken = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") bool bCollected = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") bool bRunning = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") int32 Amount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") float Value = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") float Value2 = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") FString Extra;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") FString LockItem = TEXT("key_home");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") FString SafeCode = TEXT("1234");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") bool bBlockPawnWhenClosed = false;

	/** Angolo di apertura (gradi) per anta/porta. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") float OpenAngle = 95.f;
	/** Se > 0 il pezzo mobile scorre invece di ruotare (cassetti, ante scorrevoli). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") float SlideDistance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") FVector SlideAxis = FVector(1.f, 0.f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") FVector MovingOffset = FVector::ZeroVector;
	/** Altezza (locale) della superficie di seduta/letto rispetto all'origine. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") float SurfaceHeight = 45.f;
	/** Arredo spostabile dal giocatore (long-press o azione "Sposta"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") bool bAdjustable = true;
	/** Materiale superfici del kit (texture legno/tessuto/metallo...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact")
	TObjectPtr<UMaterialInterface> SurfaceMaterial;
	/** Intensita' della luce interna quando l'oggetto e' acceso. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Interact") float LampIntensity = 260.f;

	// ── Animazione (layer retargettato Motifect) ────────────────────────────
	/**
	 * Override clip per singola azione: ActionId -> package path
	 * (/Game/Animations/Retargeted/...). Vuoto = catalogo per categoria.
	 * Cosi' lo stesso attore generico puo' usare clip diverse per porta,
	 * frigorifero, cassetto... senza duplicare classi.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Animation")
	TMap<FString, FString> ActionAnimations;

	/** Clip idle in loop mentre si e' seduti (sedia, scrivania, TV). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Animation")
	FString IdleAnimationPath;

	/** Distanza (cm) a cui il player si ferma davanti all'oggetto. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Animation")
	float InteractionDistance = 80.f;

	/** Distanza (cm) dal centro della seduta a cui si trova il bacino. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Animation")
	float SeatEntryDistance = 58.f;

	/**
	 * Velocita' dell'anta (alpha/secondo). Se <= 0 viene calcolata dalla durata
	 * della clip al momento dell'azione, per muovere il pezzo in sincrono.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Animation")
	float OpenSpeed = 0.f;

	/** Path override dichiarato dall'arredo per un'azione (vuoto = catalogo). */
	FString GetActionAnimationPath(const FString& ActionId) const;

	/** Applica i default per categoria (clip, distanze, idle) se non impostati. */
	void ApplyAnimationDefaults();

	/** Configura mesh e materiali dopo lo spawn. */
	void ConfigureVisual(UStaticMesh* BodyMesh, const FVector& BodyScale, const FLinearColor& BodyColor,
		UStaticMesh* MovingMesh, const FVector& MovingScale, const FLinearColor& MovingColor,
		bool bCreateLight = false);

	// ── IHuntixInteractable ─────────────────────────────────────────────────
	virtual FString GetInteractableId() const override { return InteractableId; }
	virtual FString GetInteractableName() const override { return DisplayName; }
	virtual EHuntixInteractableKind GetInteractableKind() const override { return Kind; }
	virtual TArray<FInteractAction> GetInteractActions(AHuntixCharacter* User) const override;
	virtual FString ExecuteInteractAction(const FString& ActionId, AHuntixCharacter* User) override;
	virtual FInteractableState CaptureInteractableState() const override;
	virtual void ApplyInteractableState(const FInteractableState& State) override;
	virtual bool IsCarryableInteractable() const override { return Kind == EHuntixInteractableKind::Pickup; }

	/** Punto/rotazione per sedersi o dormire. */
	FVector GetSurfaceSpot() const;
	FRotator GetSurfaceRotation() const;

	/** Esclude temporaneamente la seduta occupata dal trace della camera. */
	void SetCameraCollisionIgnoredForView(bool bIgnore);

	/** Riapplica lo stato della luce interna (dopo la configurazione). */
	void RefreshLight() { ApplyLight(); }

	/** Stato cambiato: notifica Android (persistenza). */
	void NotifyChanged();

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> BodyMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> MovingMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> WindowCollision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> LampLight;

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BodyMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MovingMID;

	float OpenAlpha = 0.f;
	float TargetAlpha = 0.f;
	float WasherRemaining = 0.f;
	/** Oscillazione del quadro (secondi rimanenti + ampiezza). */
	float SwingRemaining = 0.f;
	float SwingAmplitude = 7.f;
	bool bAnimDefaultsApplied = false;
	bool bCameraCollisionIgnoredForView = false;
	ECollisionResponse SavedBodyCameraResponse = ECR_Block;
	ECollisionResponse SavedMovingCameraResponse = ECR_Block;
	FRotator BodyHomeRotation = FRotator::ZeroRotator;
	FLinearColor BodyBase = FLinearColor(0.4f, 0.4f, 0.4f, 1.f);
	FLinearColor MovingBase = FLinearColor(0.5f, 0.5f, 0.5f, 1.f);

	void ApplyOpenAnimation();
	void ApplyLight();
	void SetOpen(bool bNewOpen);
	void ApplySwing();
	/** Sincronizza la corsa dell'anta con la durata della clip aperta/chiusa. */
	void SyncOpenSpeedToAction(const FString& ActionId);
	bool ShouldAnimateAction(const FString& ActionId) const;
	void AddAction(TArray<FInteractAction>& Out, const TCHAR* Id, const TCHAR* Label,
		const TCHAR* Icon, bool bPrimary = false, bool bEnabled = true) const;
	UMaterialInstanceDynamic* MakeTint(UObject* Outer, UStaticMeshComponent* Target, const FLinearColor& Color);
	FString Panel(const FString& Title, const FString& Body) const;
};
