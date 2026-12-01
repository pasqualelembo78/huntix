#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "HuntixTileTypes.h"
#include "HuntixChunkSubsystem.generated.h"

/**
 * Indice dei chunk IIS 1x1 ricavato dalle geo OSM caricate.
 * Il raggio di streaming resta quello misurato su Unity (3/4 chunk).
 * Ogni area riceve un uovo posizionale: riflesso obbligatorio del Mandato §4.
 */
UCLASS()
class HUNTIX_API UHuntixChunkSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Ricostruisce l'indice dalle tile gia' in memoria e registra le uova. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Chunk")
	void RebuildFromTiles();

	/** Statistiche di streaming verso Android (ChunkStreamingStats). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Chunk")
	void ReportStats();

	UFUNCTION(BlueprintCallable, Category = "Huntix|Chunk")
	void HandleAndroidEvent(const FString& Event, const FString& Json);

	UFUNCTION(BlueprintPure, Category = "Huntix|Chunk")
	int32 GetChunkCount() const { return Chunks.Num(); }

private:
	TMap<FIntPoint, FHuntixChunkInfo> Chunks;
	bool bDiagnostics = false;
	int32 EggsRegistered = 0;
};
