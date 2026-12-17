#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HuntixAvatarComponent.generated.h"

class USkeletalMeshComponent;
class UMaterialInstanceDynamic;

/** Slot modulari (ordine stabile = usato nel save). */
UENUM(BlueprintType)
enum class EHuntixAvatarSlot : uint8
{
	Hair,
	Beard,
	HeadAccessory,
	Top,
	Hoodie,
	Jacket,
	Pants,
	Shoes,
	Hat,
	Glasses,
	Accessory,
	Count UMETA(Hidden)
};

USTRUCT(BlueprintType)
struct FHuntixAvatarSlotState
{
	GENERATED_BODY()

	/** Path asset SkeletalMesh (vuoto = slot vuoto). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString MeshPath;

	/** Tinta (linear RGB). Alpha ignorato; usata se il materiale espone "Tint"/"BaseColor". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FLinearColor Tint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bHasTint = false;
};

USTRUCT(BlueprintType)
struct FHuntixAvatarOutfit
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TMap<FString, FHuntixAvatarSlotState> Slots;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString PresetId;
};

/**
 * Personalizzazione avatar modulare (stile GTA Online) per Remy.
 * - Remy resta il corpo/leader (mesh + animazioni Mixamo esistenti).
 * - Ogni slot è una SkeletalMeshComponent che segue il leader via LeaderPose
 *   (niente duplicazione animazioni).
 * - Colore applicato via MID (parametro "Tint" / "BaseColor" se presente).
 * - Outfit salvato/caricato da JSON su disco (persistente al riavvio).
 */
UCLASS(ClassGroup=(Huntix), meta=(BlueprintSpawnableComponent))
class HUNTIX_API UHuntixAvatarComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHuntixAvatarComponent();

	virtual void BeginPlay() override;

	/** Collega i componenti slot al leader (mesh di Remy). Sicuro se chiamato più volte. */
	UFUNCTION(BlueprintCallable, Category="Huntix|Avatar")
	void Initialize(USkeletalMeshComponent* InLeaderMesh);

	UFUNCTION(BlueprintCallable, Category="Huntix|Avatar")
	void SetSlotMesh(EHuntixAvatarSlot Slot, const FString& MeshPath);

	UFUNCTION(BlueprintCallable, Category="Huntix|Avatar")
	void ClearSlot(EHuntixAvatarSlot Slot);

	UFUNCTION(BlueprintCallable, Category="Huntix|Avatar")
	void SetSlotTint(EHuntixAvatarSlot Slot, FLinearColor Tint);

	UFUNCTION(BlueprintCallable, Category="Huntix|Avatar")
	void ClearSlotTint(EHuntixAvatarSlot Slot);

	UFUNCTION(BlueprintPure, Category="Huntix|Avatar")
	FString GetSlotMesh(EHuntixAvatarSlot Slot) const;

	UFUNCTION(BlueprintPure, Category="Huntix|Avatar")
	bool GetSlotTint(EHuntixAvatarSlot Slot, FLinearColor& OutTint) const;

	UFUNCTION(BlueprintCallable, Category="Huntix|Avatar")
	void ApplyOutfit(const FHuntixAvatarOutfit& Outfit);

	UFUNCTION(BlueprintPure, Category="Huntix|Avatar")
	FHuntixAvatarOutfit GetCurrentOutfit() const;

	UFUNCTION(BlueprintCallable, Category="Huntix|Avatar")
	bool SaveOutfit() const;

	UFUNCTION(BlueprintCallable, Category="Huntix|Avatar")
	bool LoadOutfit();

	/** Catalogo entry disponibili (scan Content/Huntix/Characters/Remy/Modular). */
	UFUNCTION(BlueprintCallable, Category="Huntix|Avatar")
	TArray<FString> ListAvailableMeshes(EHuntixAvatarSlot Slot) const;

	static FString SlotKey(EHuntixAvatarSlot Slot);
	static bool SlotFromKey(const FString& Key, EHuntixAvatarSlot& OutSlot);
	static FString SlotDisplayName(EHuntixAvatarSlot Slot);
	static FString SlotFolder(EHuntixAvatarSlot Slot);

	USkeletalMeshComponent* GetSlotComponent(EHuntixAvatarSlot Slot) const;

private:
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> LeaderMesh;

	UPROPERTY(Transient)
	TMap<uint8, TObjectPtr<USkeletalMeshComponent>> SlotComponents;

	UPROPERTY()
	TMap<uint8, FHuntixAvatarSlotState> SlotStates;

	void EnsureSlotComponent(EHuntixAvatarSlot Slot);
	void ApplySlotState(EHuntixAvatarSlot Slot);
	void ApplyTintToComponent(USkeletalMeshComponent* Comp, const FHuntixAvatarSlotState& State);
	static FString OutfitFilePath();
};
