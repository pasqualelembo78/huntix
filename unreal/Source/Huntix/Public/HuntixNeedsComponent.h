#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HuntixNeedsComponent.generated.h"

/**
 * Bisogni leggeri del personaggio + inventario di base.
 *
 * I valori vanno da 0 a 100 e rappresentano il BENESSERE (100 = pieno/soddisfatto).
 * Il decadimento e' lento: Huntix resta un open world, non un survival.
 * Il componente ticka una volta al secondo (nessun costo per frame).
 */
UCLASS(ClassGroup = (Huntix), meta = (BlueprintSpawnableComponent))
class HUNTIX_API UHuntixNeedsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHuntixNeedsComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Huntix|Needs") float Hunger = 80.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Huntix|Needs") float Thirst = 75.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Huntix|Needs") float Energy = 85.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Huntix|Needs") float Hygiene = 80.f;

	/** Modifica un bisogno per nome: hunger/thirst/energy/hygiene. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Needs")
	void ModifyNeed(const FString& Need, float Delta);

	UFUNCTION(BlueprintPure, Category = "Huntix|Needs")
	float GetNeed(const FString& Need) const;

	/** Inventario semplice: id oggetto -> quantita'. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Inventory")
	void AddInventory(const FString& Item, int32 Count);

	UFUNCTION(BlueprintCallable, Category = "Huntix|Inventory")
	bool ConsumeInventory(const FString& Item, int32 Count);

	UFUNCTION(BlueprintPure, Category = "Huntix|Inventory")
	int32 GetInventory(const FString& Item) const;

	const TMap<FString, int32>& GetInventoryMap() const { return Inventory; }

	/** Applica uno snapshot JSON {hunger,thirst,energy,hygiene}. */
	void ApplyNeedsSnapshot(const FString& Json);
	void ApplyInventorySnapshot(const FString& Json);

	/** Invia lo stato ad Android (persistenza). */
	void NotifyNeeds(bool bForce = false);
	void NotifyInventory();

private:
	UPROPERTY(Transient)
	TMap<FString, int32> Inventory;

	float NeedNotifyAccum = 0.f;
	float LastSentHunger = -1.f;
	float LastSentThirst = -1.f;
	float LastSentEnergy = -1.f;
	float LastSentHygiene = -1.f;
};
