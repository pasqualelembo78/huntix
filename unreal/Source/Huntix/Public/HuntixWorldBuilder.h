#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "GameFramework/Actor.h"
#include "HuntixWorldBuilder.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USceneComponent;
struct FHuntixTileGeo;

/**
 * Costruisce e aggiorna la geometria 3D dei chunk OSM attorno al giocatore.
 *
 * Strade come segmenti istanziati, edifici come scatole estrose dall'outline
 * OSM, parchi come lastre verdi e alberi come coni. Il raggio e' espresso in
 * chunk da 1 km per mantenere contenuto il costo di spawn. Quando il
 * giocatore cambia chunk la fascia viene ricostruita attorno a lui: i chunk
 * fuori raggio vengono scaricati e quelli nuovi popolati.
 */
UCLASS()
class HUNTIX_API AHuntixWorldBuilder : public AActor
{
	GENERATED_BODY()

public:
	AHuntixWorldBuilder();

	/** Costruisce subito se le tile sono gia' pronte (idempotente). */
	void BuildIfReady();

	/** Raggio di chunk (1 km) costruito attorno al centro dello streaming. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Mondo")
	int32 BuildRadiusChunks = 2;

	/** Sposta il centro dello streaming e ricostruisce la fascia di mondo. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Mondo")
	void StreamToChunk(int32 I, int32 J);

	/** Chunk attualmente al centro dello streaming. */
	UFUNCTION(BlueprintPure, Category = "Huntix|Mondo")
	FIntPoint GetStreamCenter() const { return FIntPoint(CenterI, CenterJ); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleTilesReady();
	void BuildFromTiles();
	void UpdateStreaming();
	void RebuildAround(int32 I, int32 J);
	bool BuildTerrainSection(const FHuntixTileGeo& Geo, int32 SectionIndex);
	void RunStreamingSelfTest();
	void ClearInstances();
	void SetupMaterials();

	FVector ToLocal(double Lat, double Lng, float Z = 0.f) const;
	float ElevationAt(double Lat, double Lng) const;
	bool InBuildRing(int32 I, int32 J) const;
	bool TryGetPlayerGeo(double& OutLat, double& OutLng) const;
	float BuildingHeight(const FString& Type, int64 Id) const;
	float RoadWidth(const FString& Highway) const;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UProceduralMeshComponent> Terrain;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UInstancedStaticMeshComponent> Roads;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UInstancedStaticMeshComponent> Buildings;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UInstancedStaticMeshComponent> Roofs;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UInstancedStaticMeshComponent> Parks;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UInstancedStaticMeshComponent> Trees;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RoadMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BuildingMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ParkMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TreeMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RoofMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TerrainMaterial;

	bool bBuilt = false;
	bool bHasCenter = false;
	bool bStreamingSelfTest = false;
	int32 CenterI = 0;
	int32 CenterJ = 0;
	FTimerHandle StreamTimer;
	FTimerHandle StreamTestTimer;
	double LastRebuildTime = -1000.0;
	double LastStreamCheckTime = -1000.0;
	double LastAreaRequestTime = -1000.0;
};
