#pragma once

#include "CoreMinimal.h"
#include "HuntixEggTypes.generated.h"

/**
 * Scala di rarita' UNICA del Mandato (COMMON -> LEGENDARY).
 * La stessa usata dal profilo Android: nessuna scala parallela.
 */
UENUM(BlueprintType)
enum class EHuntixRarity : uint8
{
	Common		UMETA(DisplayName = "COMMON"),
	Uncommon	UMETA(DisplayName = "UNCOMMON"),
	Rare		UMETA(DisplayName = "RARE"),
	Epic		UMETA(DisplayName = "EPIC"),
	Legendary	UMETA(DisplayName = "LEGENDARY")
};

/** Uovo posizionale: viaggia sul bridge con lat/lng, luogo e timestamp. */
USTRUCT(BlueprintType)
struct FHuntixEggRecord
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	FString Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	FString Label;

	/** Luogo testuale per il diario: es. "stadio→tribuna ovest". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	FString Place;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	EHuntixRarity Rarity = EHuntixRarity::Common;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	double Lat = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	double Lng = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	int64 TimestampMs = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Uova")
	bool bCollected = false;
};
