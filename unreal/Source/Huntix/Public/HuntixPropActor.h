#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntixPropActor.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** Tipo oggetto interattivo della casa. */
UENUM(BlueprintType)
enum class EHuntixPropKind : uint8
{
	Generic UMETA(DisplayName = "Generico"),
	Glass UMETA(DisplayName = "Vetro"),
	CollectibleEgg UMETA(DisplayName = "Uovo")
};

/** Stato runtime di un oggetto della casa (persistito lato Android). */
USTRUCT(BlueprintType)
struct FHuntixPropState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString PropId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector Location = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bBroken = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bCollected = false;
};

/**
 * Oggetto di casa interattivo: prendi/posa/lancia/ruota.
 * Per i vetri: rompi e ripara (con kit riparazione gestito da Android).
 * Per gli oggetti "uovo": raccolta una-tantum (evento EggCapturedInCity).
 */
UCLASS()
class HUNTIX_API AHuntixPropActor : public AActor
{
	GENERATED_BODY()

public:
	AHuntixPropActor();
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Prop")
	FString PropId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Prop")
	FString DisplayName = TEXT("Oggetto");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Prop")
	EHuntixPropKind Kind = EHuntixPropKind::Generic;

	/** Massa simulata quando lanciato (kg-like, usata come densita' semplice). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Prop")
	float ThrowMass = 2.0f;

	/** Vetro gia' rotto all'avvio (o ripristinato da stato salvato). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Prop")
	bool bBroken = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Prop")
	bool bCollected = false;

	void SetupVisual(UStaticMesh* InMesh, const FVector& Scale, const FLinearColor& Color);

	/** Presa in mano: disabilita fisica e collisione mondo, resta attaccabile. */
	void BeginCarry();
	/** Rilascio/posa: riattiva collisione, niente fisica (resta dove lasciato). */
	void EndCarry(bool bEnablePhysics = false);
	/** Lancia in avanti. */
	void Throw(const FVector& Direction, float Strength);

	/** Rompe il vetro (solo Kind==Glass). Ritorna true se ha cambiato stato. */
	bool BreakGlass();
	/** Ripara il vetro (solo Kind==Glass, se rotto). Ritorna true se riparato. */
	bool RepairGlass();

	bool IsCarryable() const;
	FString PromptVerb() const;

	FHuntixPropState CaptureState() const;
	void ApplyState(const FHuntixPropState& State);

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);

	void ApplyBrokenVisual();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID;

	FVector HomeLocation = FVector::ZeroVector;
	FRotator HomeRotation = FRotator::ZeroRotator;
	FLinearColor BaseColor = FLinearColor(0.5f, 0.5f, 0.5f, 1.f);
};
