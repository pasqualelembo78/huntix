#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "HuntixInteractable.generated.h"

class AHuntixCharacter;

/** Categoria universale di oggetto interattivo (case, negozi, uffici...). */
UENUM(BlueprintType)
enum class EHuntixInteractableKind : uint8
{
	Generic UMETA(DisplayName = "Generico"),
	Door UMETA(DisplayName = "Porta"),
	Window UMETA(DisplayName = "Finestra"),
	Light UMETA(DisplayName = "Luce"),
	Drawer UMETA(DisplayName = "Cassetto"),
	Wardrobe UMETA(DisplayName = "Armadio"),
	Fridge UMETA(DisplayName = "Frigorifero"),
	Seat UMETA(DisplayName = "Seduta"),
	Bed UMETA(DisplayName = "Letto"),
	TV UMETA(DisplayName = "Televisore"),
	Radio UMETA(DisplayName = "Radio"),
	Computer UMETA(DisplayName = "Computer"),
	Phone UMETA(DisplayName = "Telefono"),
	Sink UMETA(DisplayName = "Lavandino"),
	Shower UMETA(DisplayName = "Doccia"),
	Toilet UMETA(DisplayName = "WC"),
	Mirror UMETA(DisplayName = "Specchio"),
	Safe UMETA(DisplayName = "Cassaforte"),
	Painting UMETA(DisplayName = "Quadro"),
	Calendar UMETA(DisplayName = "Calendario"),
	Document UMETA(DisplayName = "Documento"),
	Washer UMETA(DisplayName = "Lavatrice"),
	Thermostat UMETA(DisplayName = "Termostato"),
	Vending UMETA(DisplayName = "Distributore"),
	Counter UMETA(DisplayName = "Bancone"),
	Pickup UMETA(DisplayName = "Oggetto raccoglibile"),
	Glass UMETA(DisplayName = "Vetro"),
	Egg UMETA(DisplayName = "Uovo"),
	/** Piante e vasi: si annaffiano/curano. */
	Plant UMETA(DisplayName = "Pianta"),
	/** Strumenti musicali (pianoforte, chitarra...). */
	Instrument UMETA(DisplayName = "Strumento"),
	/** Elettrodomestici generici (bollitore, forno, microonde...). */
	Appliance UMETA(DisplayName = "Elettrodomestico"),
	/** Decorazione generica (soprammobile, scultura, candela...). */
	Decor UMETA(DisplayName = "Decorazione")
};

/** Una singola azione contestuale mostrata all'utente. */
USTRUCT(BlueprintType)
struct HUNTIX_API FInteractAction
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) FString Id;
	UPROPERTY(BlueprintReadWrite) FString Label;
	/** Icona testuale/emoji (l'HUD usa font di sistema). */
	UPROPERTY(BlueprintReadWrite) FString Icon;
	UPROPERTY(BlueprintReadWrite) bool bPrimary = false;
	UPROPERTY(BlueprintReadWrite) bool bEnabled = true;
};

/** Stato serializzabile e persistibile di un oggetto interattivo. */
USTRUCT(BlueprintType)
struct HUNTIX_API FInteractableState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) FString Id;
	UPROPERTY(BlueprintReadWrite) int32 Kind = 0;
	UPROPERTY(BlueprintReadWrite) FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite) FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadWrite) bool bOpen = false;
	UPROPERTY(BlueprintReadWrite) bool bOn = false;
	UPROPERTY(BlueprintReadWrite) bool bLocked = false;
	UPROPERTY(BlueprintReadWrite) bool bBroken = false;
	UPROPERTY(BlueprintReadWrite) bool bCollected = false;
	UPROPERTY(BlueprintReadWrite) bool bRunning = false;
	UPROPERTY(BlueprintReadWrite) int32 Amount = 0;
	UPROPERTY(BlueprintReadWrite) float Value = 0.f;
	UPROPERTY(BlueprintReadWrite) float Value2 = 0.f;
	UPROPERTY(BlueprintReadWrite) FString Extra;
};

UINTERFACE(MinimalAPI, Blueprintable)
class UHuntixInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Interfaccia unica per qualunque oggetto interattivo di Huntix.
 * Il player non conosce il tipo concreto: chiede azioni e le esegue qui.
 */
class HUNTIX_API IHuntixInteractable
{
	GENERATED_BODY()

public:
	virtual FString GetInteractableId() const = 0;
	virtual FString GetInteractableName() const = 0;
	virtual EHuntixInteractableKind GetInteractableKind() const = 0;

	/** Azioni contestuali valide adesso per questo utente. */
	virtual TArray<FInteractAction> GetInteractActions(AHuntixCharacter* User) const = 0;
	/** Esegue l'azione; ritorna un messaggio per l'HUD (vuoto = nessun toast). */
	virtual FString ExecuteInteractAction(const FString& ActionId, AHuntixCharacter* User) = 0;

	virtual FInteractableState CaptureInteractableState() const = 0;
	virtual void ApplyInteractableState(const FInteractableState& State) = 0;

	/** True solo per oggetti che si possono prendere in mano e spostare. */
	virtual bool IsCarryableInteractable() const { return false; }
};
