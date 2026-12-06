#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntixStarterHouse.generated.h"

class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class HUNTIX_API AHuntixStarterHouse : public AActor
{
	GENERATED_BODY()

public:
	AHuntixStarterHouse();
	virtual void BeginPlay() override;

	/** Punto di spawn/respawn (davanti alla porta, interno sicuro). */
	FVector GetPlayerSpawnPoint() const;

	/** Punto interno per il trigger salvataggio. */
	FVector GetSavePoint() const { return GetActorLocation() + GetActorQuat().RotateVector(FVector(0.f, 0.f, 40.f)); }

	bool IsBuilt() const { return bBuilt; }

private:
	UFUNCTION()
	void OnSaveTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void Build();
	UStaticMesh* LoadMesh(const TCHAR* Path) const;
	UStaticMeshComponent* AddMesh(UStaticMesh* Mesh, const FVector& RelLocation,
		const FRotator& RelRotation, const FVector& Scale, bool bCollision, const FName& Name);
	void AddBox(const FVector& Center, const FVector& Extent, const FName& Name);
	void AddFurniture(const TCHAR* Name, const FVector& RelLocation, float Yaw = 0.f,
		const FVector& Scale = FVector(1.f), bool bCollision = true);
	void AddLabel(const FString& Text, const FVector& RelLocation);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> MeshComps;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> BoxComps;

	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> SaveTrigger;

	bool bBuilt = false;
};
