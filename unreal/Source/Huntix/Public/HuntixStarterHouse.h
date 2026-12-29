#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntixInteractable.h"
#include "HuntixStarterHouse.generated.h"

class AHuntixInteractableActor;
class UBoxComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/** Kit con cui viene costruita una casa del mondo. */
UENUM(BlueprintType)
enum class EHuntixHouseKit : uint8
{
	/** Casa di partenza: kit CC0 "Cozy Home Interiors" (3dassets.dev). */
	CozyHome UMETA(DisplayName = "Cozy Home"),
	/** Vicinato: arredi Quaternius "Ultimate House Interior" su guscio DowntownKit. */
	Quaternius UMETA(DisplayName = "Quaternius"),
	/** Vicinato: kit CC0 Kenney Furniture 2.0 (guscio e arredi). */
	Kenney UMETA(DisplayName = "Kenney"),
	/** Vicinato: guscio modulare loafbrr "Interiors A" + arredi Cozy Home. */
	Loafbrr UMETA(DisplayName = "Loafbrr")
};

UCLASS()
class HUNTIX_API AHuntixStarterHouse : public AActor
{
	GENERATED_BODY()

public:
	AHuntixStarterHouse();
	virtual void BeginPlay() override;

	/** Config variante deterministica (basata su seed/property). Default = villa starter. */
	struct FHouseVariantConfig
	{
		int32 Floors = 3;          // 1..3
		bool bHasBasement = false;
		bool bHasTerrace = true;
		bool bHasGarage = false;
		bool bHasSecondEntrance = false;
		bool bDiningEntry = false;
		int32 LivingRooms = 1;     // 1..2
		int32 Seed = 0;
	};

	/** Kit e nome mostrato. Da chiamare prima di FinishSpawning (Build gira in BeginPlay). */
	void SetHouseKit(EHuntixHouseKit InKit, const FString& InLabel);
	/** Solo la casa del giocatore ha trigger di salvataggio e spawn dedicato. */
	void SetStarterHome(bool bInStarter) { bStarterHome = bInStarter; }
	/** Variante deterministica (solo per CozyHome/villa modulare). */
	void SetVariantConfig(const FHouseVariantConfig& In) { Variant = In; }
	const FHouseVariantConfig& GetVariantConfig() const { return Variant; }

	EHuntixHouseKit GetHouseKit() const { return HouseKit; }
	const FString& GetHouseLabel() const { return HouseLabel; }
	int32 GetMeshCount() const { return MeshComps.Num(); }
	int32 GetMissingMeshCount() const { return MissingMeshes; }

	/** Punto di spawn/respawn (davanti alla porta, interno sicuro). */
	FVector GetPlayerSpawnPoint() const;

	/** Punto interno per il trigger salvataggio. */
	FVector GetSavePoint() const;

	bool IsBuilt() const { return bBuilt; }

	FString GetHouseInteractableName() const;
	TArray<FInteractAction> GetHouseActions() const;
	FString ExecuteHouseAction(const FString& ActionId);

private:
	UFUNCTION()
	void OnSaveTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void Build();
	/** Villa di partenza monumentale: 3 piani, ~1.250 m2 lordi. */
	void BuildStarterVilla();
	void BuildNeighborDowntown(EHuntixHouseKit Kit, const FString& Label);
	void BuildNeighborKenney();
	void BuildNeighborLoafbrr();

	UStaticMesh* LoadMesh(const FString& Path) const;
	UStaticMesh* LoadKitMesh(EHuntixHouseKit Kit, const FName& Name) const;
	UMaterialInterface* LoadTintBase() const;
	/** MID condiviso per chiave di tinta (evita un MID per ogni mesh). */
	UMaterialInstanceDynamic* GetTint(const FName& Key, const FLinearColor& Color);
	/** Tutte le istanze in un solo componente: 1 draw call per gruppo. */
	UHierarchicalInstancedStaticMeshComponent* AddInstanceBatch(UStaticMesh* Mesh,
		const TArray<FTransform>& Xforms, const FName& Name, const FName& TintKey = NAME_None);
	UStaticMeshComponent* AddMesh(UStaticMesh* Mesh, const FVector& RelLocation,
		const FRotator& RelRotation, const FVector& Scale, bool bCollision, const FName& Name);
	UStaticMeshComponent* AddKitMesh(EHuntixHouseKit Kit, const FName& Name,
		const FVector& RelLocation, float Yaw = 0.f, bool bCollision = false,
		const FVector& Scale = FVector(1.f));
	void AddBox(const FVector& Center, const FVector& Extent, const FName& Name);
	void AddFurniture(EHuntixHouseKit Kit, const FName& Name, const FVector& RelLocation,
		float Yaw = 0.f, bool bSnapToFloor = true, bool bCollision = true,
		const FName& TintKey = NAME_None);
	/** Arredo interattivo (attore dedicato): ogni pezzo ha nome, azioni e stato. */
	AHuntixInteractableActor* SpawnFurnitureActor(EHuntixHouseKit Kit, const FName& Name,
		const FVector& RelLocation, float Yaw, bool bSnapToFloor,
		EHuntixInteractableKind ForcedKind, UStaticMesh* ForcedMesh,
		const FVector& ForcedScale, const FString& ForcedId, const FString& ForcedName,
		const FName& ForcedTint, bool bCreateLight);
	/**
	 * Muro continuo con varchi larghi (porta/arco). bAlongX: muro lungo X,
	 * altrimenti lungo Y. Openings: X = centro, Y = larghezza, Z = altezza varco.
	 * La collisione e' a scatole esatte sui tronchi pieni e sugli architravi:
	 * nessun collider invisibile nei passaggi.
	 */
	void BuildWallLine(bool bAlongX, float Fixed, float From, float To, float BaseZ,
		const TArray<FVector>& Openings, bool bWindows, bool bInterior = false);
	/** Rampa piena (collisione a blocchi) + parapetti laterali. */
	void BuildStaircase(float BaseZ, float XMin, float XMax, float YStart, float YEnd,
		bool bWestRail, bool bEastRail);
	void AddRoomLight(const FVector& RelLocation, float Intensity = 220.f, float Radius = 900.f);
	void AddLabel(const FString& Text, const FVector& RelLocation, float Yaw = 180.f,
		float WorldSize = 42.f);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> MeshComps;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> InstancedComps;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> BoxComps;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UMaterialInstanceDynamic>> TintCache;

	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> SaveTrigger;

	UPROPERTY(Transient)
	TArray<TObjectPtr<class UPointLightComponent>> LightComps;

	/** Arredi interattivi della casa (uno per pezzo visibile). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AHuntixInteractableActor>> FurnitureActors;

	int32 FurnitureSerial = 0;

	EHuntixHouseKit HouseKit = EHuntixHouseKit::CozyHome;
	FString HouseLabel = TEXT("CASA HUNTIX");
	bool bStarterHome = true;
	FHouseVariantConfig Variant;
	bool bBuilt = false;
	/** Arredi interni non trovati nella cook/pak (diagnostica). */
	int32 MissingMeshes = 0;
};
