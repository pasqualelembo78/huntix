#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntixWorldBuilder.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class USceneComponent;

/**
 * Costruisce la geometria 3D dei chunk OSM attorno all'origine del mondo.
 *
 * Strade come segmenti istanziati, edifici come scatole estrose dall'outline
 * OSM, parchi come lastre verdi e alberi come coni. Il raggio e' espresso in
 * chunk da 1 km per mantenere contenuto il costo di spawn.
 */
UCLASS()
class HUNTIX_API AHuntixWorldBuilder : public AActor
{
	GENERATED_BODY()

public:
	AHuntixWorldBuilder();

	/** Costruisce subito se le tile sono gia' pronte (idempotente). */
	void BuildIfReady();

	/** Raggio di chunk (1 km) costruito attorno all'origine del caricamento. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Mondo")
	int32 BuildRadiusChunks = 2;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleTilesReady();
	void BuildFromTiles();
	void ClearInstances();
	void SetupMaterials();

	FVector ToLocal(double Lat, double Lng, float Z = 0.f) const;
	bool InBuildRing(int32 I, int32 J) const;
	float BuildingHeight(const FString& Type, int64 Id) const;
	float RoadWidth(const FString& Highway) const;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UInstancedStaticMeshComponent> Ground;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UInstancedStaticMeshComponent> Roads;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Mondo")
	TObjectPtr<UInstancedStaticMeshComponent> Buildings;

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
	TObjectPtr<UMaterialInstanceDynamic> GroundMaterial;

	bool bBuilt = false;
	int32 CenterI = 0;
	int32 CenterJ = 0;
};
