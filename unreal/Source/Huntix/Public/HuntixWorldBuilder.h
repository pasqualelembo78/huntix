#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Containers/Map.h"
#include "GameFramework/Actor.h"
#include "HuntixWorldBuilder.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USceneComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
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
	int32 BuildRadiusChunks = 3;

	/** Sposta il centro dello streaming e ricostruisce la fascia di mondo. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Mondo")
	void StreamToChunk(int32 I, int32 J);

	/** Chunk attualmente al centro dello streaming. */
	UFUNCTION(BlueprintPure, Category = "Huntix|Mondo")
	FIntPoint GetStreamCenter() const { return FIntPoint(CenterI, CenterJ); }
	int32 GetBuildRadiusChunks() const { return BuildRadiusChunks; }
	int32 GetRetainedChunkCount() const { return BuiltChunks.Num(); }
	int32 GetBuiltChunkCount() const
	{
		int32 Count = 0;
		for (const FIntPoint& Chunk : BuiltChunks)
		{
			if (FMath::Abs(Chunk.X - CenterI) <= BuildRadiusChunks &&
				FMath::Abs(Chunk.Y - CenterJ) <= BuildRadiusChunks)
			{
				++Count;
			}
		}
		return Count;
	}
	bool IsWorldBuilt() const { return bBuilt; }
	int32 GetPendingRoadBatches() const { return PendingRoadBatches.Num() - PendingRoadBatchIndex; }
	bool IsRoadBuildInProgress() const { return bRoadBuildInProgress; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FTrafficLane
	{
		TArray<FVector> Points;
		TArray<float> Cumulative;
		float Length = 0.0f;
	};

	struct FTrafficVehicle
	{
		int32 LaneIndex = INDEX_NONE;
		float Distance = 0.0f;
		float Speed = 0.0f;
		int32 Direction = 1;
		int32 InstanceIndex = INDEX_NONE;
	};

	void HandleTilesReady();
	void BuildFromTiles();
	struct FPendingRoadBatch
	{
		TWeakObjectPtr<class UHierarchicalInstancedStaticMeshComponent> Comp;
		TArray<FTransform> Transforms;
		uint32 Generation = 0;
		int32 ProbeTransformIndex = INDEX_NONE;
	};

	void UpdateStreaming();
	void RebuildAround(int32 I, int32 J);
	bool BuildTerrainSection(const FHuntixTileGeo& Geo, int32 SectionIndex);
	void SeedTraffic(TArray<TArray<FVector>>& Lanes);
	void UpdateTraffic(float DeltaSeconds);
	void TickIncrementalRoadBuild(double BudgetSeconds);
	FTransform TrafficTransform(const FTrafficVehicle& Vehicle) const;
	static bool IsDrivableRoad(const FString& Highway);
	void RunStreamingSelfTest();
	void ClearInstances();
	void SetupMaterials();

	FVector ToLocal(double Lat, double Lng, float Z = 0.f) const;
	float ElevationAt(double Lat, double Lng) const;
	bool InBuildRing(int32 I, int32 J) const;
	bool TryGetPlayerGeo(double& OutLat, double& OutLng) const;
	float BuildingHeight(const FString& Type, int64 Id, int32 Levels = 0, float HeightMeters = 0.0f) const;
	float RoadWidth(const FString& Highway) const;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UProceduralMeshComponent> Terrain;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Diagnostica")
	TObjectPtr<UStaticMeshComponent> RoadProbeRoadMarker;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Diagnostica")
	TObjectPtr<UStaticMeshComponent> RoadProbeStaticRoadControl;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Diagnostica")
	TObjectPtr<UStaticMeshComponent> RoadProbeDebugMaterialControl;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Diagnostica")
	TObjectPtr<UStaticMeshComponent> RoadProbeRoadMaterialCubeControl;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Diagnostica")
	TObjectPtr<UStaticMeshComponent> RoadProbeStaticCubeControl;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Diagnostica")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RoadProbeHismCubeControl;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Roads;

	/** Marciapiedi ai lati delle strade (lastre chiare, nessuna collisione). */
	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Sidewalks;

	/** Linea di mezzeria gialla/bianca sopra l'asfalto. */
	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RoadLines;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RoadCrossroads;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RoadIntersections;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RoadEnds;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BuildingsSmall;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BuildingsMedium;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BuildingsLarge;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Roofs;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Parks;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Trees;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Bushes;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Grass;

	/**
	 * Collisione degli edifici: cubi nascosti con BlockAll. I mesh DowntownKit
	 * sono troppo dettagliati per la collisione complessa su mobile, quindi la
	 * collisione e' un volume semplice allineato all'impronta OSM.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BuildingColliders;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Vehicles;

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

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SidewalkMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LineMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VehicleMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> BuildingMaterials;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> BuildingAccentMaterials;

	TArray<FTrafficLane> TrafficLanes;
	TArray<FTrafficVehicle> TrafficVehicles;
	float TrafficAccumulator = 0.0f;
	FVector VehicleInstanceScale = FVector(4.5f, 1.8f, 1.5f);
	float VehicleMeshCenterOffsetZ = 75.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextRenderComponent>> StreetLabels;

	bool bBuilt = false;
	// Chunk gia' presenti nelle HISM: consente di aggiungere solo la fascia nuova.
	TSet<FIntPoint> BuiltChunks;
	bool bTerrainDirty = true;
	int32 TerrainSectionCount = 0;
	TArray<FPendingRoadBatch> PendingRoadBatches;
	int32 PendingRoadBatchIndex = 0;
	int32 PendingRoadInnerIndex = 0;
	int32 RoadBuildAddedInstances = 0;
	int32 RoadBuildTotalInstances = 0;
	bool bRoadBuildInProgress = false;
	uint32 RoadBuildGeneration = 0;
	double RoadBuildStartSeconds = 0.0;
	double LastRoadProgressLogSeconds = 0.0;
	mutable TMap<int64, float> ElevationCache;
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
