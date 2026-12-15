#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntixStarterHouse.generated.h"

class UBoxComponent;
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

	/** Kit e nome mostrato. Da chiamare prima di FinishSpawning (Build gira in BeginPlay). */
	void SetHouseKit(EHuntixHouseKit InKit, const FString& InLabel);
	/** Solo la casa del giocatore ha trigger di salvataggio e spawn dedicato. */
	void SetStarterHome(bool bInStarter) { bStarterHome = bInStarter; }

	EHuntixHouseKit GetHouseKit() const { return HouseKit; }
	const FString& GetHouseLabel() const { return HouseLabel; }
	int32 GetMeshCount() const { return MeshComps.Num(); }
	int32 GetMissingMeshCount() const { return MissingMeshes; }

	/** Punto di spawn/respawn (davanti alla porta, interno sicuro). */
	FVector GetPlayerSpawnPoint() const;

	/** Punto interno per il trigger salvataggio. */
	FVector GetSavePoint() const;

	bool IsBuilt() const { return bBuilt; }

private:
	UFUNCTION()
	void OnSaveTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void Build();
	void BuildCozyHome();
	void BuildNeighborDowntown(EHuntixHouseKit Kit, const FString& Label);
	void BuildNeighborKenney();
	void BuildNeighborLoafbrr();

	UStaticMesh* LoadMesh(const FString& Path) const;
	UStaticMesh* LoadKitMesh(EHuntixHouseKit Kit, const FName& Name) const;
	UStaticMeshComponent* AddMesh(UStaticMesh* Mesh, const FVector& RelLocation,
		const FRotator& RelRotation, const FVector& Scale, bool bCollision, const FName& Name);
	UStaticMeshComponent* AddKitMesh(EHuntixHouseKit Kit, const FName& Name,
		const FVector& RelLocation, float Yaw = 0.f, bool bCollision = false,
		const FVector& Scale = FVector(1.f));
	void AddBox(const FVector& Center, const FVector& Extent, const FName& Name);
	void AddFurniture(EHuntixHouseKit Kit, const FName& Name, const FVector& RelLocation,
		float Yaw = 0.f, bool bSnapToFloor = true, bool bCollision = true);
	void AddRoomLight(const FVector& RelLocation, float Intensity = 2200.f, float Radius = 900.f);
	void AddLabel(const FString& Text, const FVector& RelLocation, float Yaw = 180.f);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> MeshComps;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> BoxComps;

	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> SaveTrigger;

	UPROPERTY(Transient)
	TArray<TObjectPtr<class UPointLightComponent>> LightComps;

	EHuntixHouseKit HouseKit = EHuntixHouseKit::CozyHome;
	FString HouseLabel = TEXT("CASA HUNTIX");
	bool bStarterHome = true;
	bool bBuilt = false;
	/** Arredi interni non trovati nella cook/pak (diagnostica). */
	int32 MissingMeshes = 0;
};
