#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntixLandmarkBuilding.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UBoxComponent;
class USceneComponent;
class UPointLightComponent;
class UMaterialInterface;

/**
 * Edificio civico entrabile costruito a runtime con i moduli DowntownKit.
 * Stanza 6x6 m, altezza 3 m, porta aperta sul lato sud (Via Silvio Pellico).
 * Collisioni esplicite (box) su pavimento, pareti e tetto.
 */
UCLASS()
class HUNTIX_API AHuntixLandmarkBuilding : public AActor
{
	GENERATED_BODY()

public:
	AHuntixLandmarkBuilding();

	/** Costruisce geometria e collisioni della stanza. Idempotente. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Edificio")
	void Build();

protected:
	virtual void BeginPlay() override;

private:
	void AddMesh(UStaticMesh* Mesh, const FVector& RelLocation,
		float YawDegrees, const TCHAR* DebugName);
	void AddShape(UStaticMesh* Mesh, const FVector& RelLocation,
		const FVector& Scale, float YawDegrees, UMaterialInterface* Material,
		const TCHAR* DebugName);
	void AddBox(const FVector& Center, const FVector& Extent,
		const TCHAR* DebugName);

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Edificio")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> MeshComps;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> BoxComps;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> WallMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> FloorMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> RoofMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> DoorFrameMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> DoorMesh;

	/** Lampada a soffitto: illumina l'interno quando il giocatore entra. */
	UPROPERTY(VisibleAnywhere, Category = "Huntix|Edificio")
	TObjectPtr<UPointLightComponent> CeilingLight;

	bool bBuilt = false;
};
