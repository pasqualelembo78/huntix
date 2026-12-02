#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntixEggTypes.h"
#include "HuntixEggActor.generated.h"

/** Rappresentazione 3D di un uovo posizionale: raccolta per overlapping. */
UCLASS()
class HUNTIX_API AHuntixEggActor : public AActor
{
	GENERATED_BODY()

public:
	AHuntixEggActor();

	UFUNCTION(BlueprintCallable, Category = "Huntix|Uova")
	void Configure(const FString& InId, const FString& InLabel,
		const FString& InPlace, EHuntixRarity InRarity);

	/** Cattura canonica: invia EggCapturedInCity e rimuove l'uovo dalla scena. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Uova")
	bool Collect();

	/** Id stabile dell'uovo (per ripristinare gli stati raccolti da Android). */
	UFUNCTION(BlueprintPure, Category = "Huntix|Uova")
	FString GetEggId() const { return EggId; }

protected:
	UFUNCTION()
	void OnOverlap(AActor* Self, AActor* Other);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Huntix|Uova")
	UStaticMeshComponent* Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	FString EggId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	FString Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	FString Place;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	EHuntixRarity Rarity = EHuntixRarity::Common;
};
