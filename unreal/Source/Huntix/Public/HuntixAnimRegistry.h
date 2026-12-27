#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HuntixAnimRegistry.generated.h"

class UAnimSequence;

/**
 * Registro data-driven delle animazioni di Remy (anim_registry.json).
 *
 * Il codice di gioco richiama solo RUOLI LOGICI (es. "jump.full",
 * "traversal.vault", "locomotion.walk"): per aggiungere una nuova animazione
 * basta aggiungere una voce al JSON + importarla con unreal/Tools/import_anim.py,
 * senza modificare alcun file C++.
 */
UCLASS()
class HUNTIX_API UHuntixAnimRegistry : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Carica (o ricarica) anim_registry.json da Content. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Animation")
	static bool Reload();

	/** Risolve un ruolo logico (o un alias runtime) nell'asset UAnimSequence corrispondente. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Animation")
	static UAnimSequence* GetRoleSequence(FName LogicalRole);

	/** Percorso UE dell'asset associato al ruolo (es. /Game/.../Jump_mixamo_com). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Animation")
	static FString GetRoleAssetPath(FName LogicalRole);

	/** Intervallo di frame opzionale dichiarato nel registro (per clip derivate). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Animation")
	static bool GetRoleFrameRange(FName LogicalRole, int32& OutStartFrame, int32& OutEndFrame);

	/** PlayRate dichiarato nel registro, oppure 1.f. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Animation")
	static float GetRolePlayRate(FName LogicalRole);

	/** Tutti i ruoli logici caricati (usato dal verificatore). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Animation")
	static TArray<FName> GetKnownRoles();

	/** Risolve alias runtime -> ruolo logico; ritorna NAME_None se sconosciuto. */
	static FName ResolveRole(FName LogicalRole);

private:
	static void EnsureLoaded();
};
