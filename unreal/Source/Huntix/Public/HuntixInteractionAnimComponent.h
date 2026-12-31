#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HuntixInteractable.h"
#include "HuntixInteractionAnimComponent.generated.h"

class UAnimSequence;
class USkeletalMeshComponent;

/**
 * Descrizione data-driven di una clip di interazione.
 *
 * La stessa clip viene usata da oggetti diversi: qui vivono i parametri che
 * rendono l'animazione "giusta" per quel gesto (intervallo utile, velocita',
 * loop, posa seduta, riproduzione inversa). I path sono in
 * /Game/Animations/Retargeted, gia' retargettati sullo scheletro di Remy.
 */
USTRUCT(BlueprintType)
struct HUNTIX_API FHuntixAnimSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Path;
	/** Primo frame utile della clip (secondi). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float StartTime = 0.f;
	/** Ultimo frame utile (secondi); < 0 = fine clip. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float EndTime = -1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float PlayRate = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bLoop = false;
	/** Mantiene l'ultima posa invece di tornare alla locomozione. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bHoldAtEnd = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bReverse = false;
	/** La clip e' pensata per un personaggio seduto (PC, mangiare, TV...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bSeatedPose = false;
	/**
	 * Politica root motion esplicita:
	 * - false (default): forza IgnoreRootMotion. Usare per clip in-place/prop.
	 * - true: lascia ExtractRootMotion. Usare solo per clip con movimento root
	 *   gestito dal gameplay (traversal/locomozione dedicata).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bAllowRootMotion = false;

	bool IsValid() const { return !Path.IsEmpty(); }
};

/**
 * Catalogo condiviso delle clip retargettate. Implementato nel componente,
 * dichiarato qui perche' personaggio e arredi usano gli stessi path/intervalli.
 */
namespace HuntixAnimCatalog
{
	HUNTIX_API FHuntixAnimSpec ForAction(EHuntixInteractableKind Kind,
		const FString& ActionId, float TargetZ);
	HUNTIX_API FHuntixAnimSpec ForEmote(const FString& EmoteId);
	HUNTIX_API TMap<FString, FString> DefaultActionAnimations(EHuntixInteractableKind Kind);
	HUNTIX_API FString DefaultIdleAnimation(EHuntixInteractableKind Kind);
	HUNTIX_API UAnimSequence* LoadSequence(const FString& Path);
}

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FHuntixInteractionAnimFinished);

/**
 * Layer di animazione per le interazioni.
 *
 * Non duplica l'AnimBP: usa AnimationSingleNode con intervalli ritagliati
 * (le clip Motifect hanno lunghi tratti di attesa), mantiene la continuità
 * della posa passando da una clip all'altra e preserva la posizione del bacino
 * (SwitchPreservingHips) per evitare scatti tra "mi siedo" e "seduto".
 * Il costo su Android resta basso: una sola clip attiva, nessun grafo
 * complesso, sequence caricate on-demand e tenute in cache.
 */
UCLASS(ClassGroup = (Huntix), meta = (BlueprintSpawnableComponent))
class HUNTIX_API UHuntixInteractionAnimComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHuntixInteractionAnimComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	void SetSkeletalMesh(USkeletalMeshComponent* InMesh);
	USkeletalMeshComponent* GetSkeletalMesh() const { return Mesh; }

	/** Riproduce una clip/intervallo. Ritorna false se la clip non e' valida. */
	bool PlayRange(UAnimSequence* Sequence, float StartTime, float EndTime, float PlayRate,
		bool bLoop, bool bHoldAtEnd, bool bReverse, bool bAllowRootMotion = false);

	/**
	 * Cambia clip conservando la posizione mondiale del bacino: elimina il
	 * salto visivo quando la posa di arrivo di una clip e quella di partenza
	 * della successiva non hanno lo stesso offset di root.
	 */
	bool SwitchPreservingHips(UAnimSequence* Sequence, float StartTime, float EndTime,
		float PlayRate, bool bLoop, bool bHoldAtEnd, bool bReverse, bool bAllowRootMotion = false);

	void StopPlayback();
	void ReleaseHold();

	bool IsActive() const { return bActive; }
	bool IsHolding() const { return bHolding; }
	UAnimSequence* GetCurrentSequence() const { return CurrentSequence; }
	float GetClipPosition() const;
	float GetRemainingTime() const;

	UPROPERTY(BlueprintAssignable, Category = "Huntix|Animation")
	FHuntixInteractionAnimFinished OnFinished;

	UPROPERTY(EditAnywhere, Category = "Huntix|Animation")
	FName HipsBoneName = TEXT("Hips");

private:
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> CurrentSequence;

	bool bActive = false;
	bool bHolding = false;
	bool bLooping = false;
	bool bHoldAtEnd = false;
	bool bReverse = false;
	FTransform BaseMeshRelativeTransform = FTransform::Identity;
	bool bHasBaseMeshTransform = false;
	float PlayRate = 1.f;
	float RangeStart = 0.f;
	float RangeEnd = 0.f;
	float Elapsed = 0.f;
	float Duration = 0.f;

	void ApplyPose(float Position);
	void Finish();
};
