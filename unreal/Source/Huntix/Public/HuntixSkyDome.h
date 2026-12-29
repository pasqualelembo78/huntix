#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntixSkyDome.generated.h"

class UStaticMeshComponent;

/**
 * Cielo per Android: una sfera con materiale taggato IsSky che segue la camera.
 * Il renderer mobile non disegna SkyAtmosphere a schermo intero: richiede una
 * mesh con materiale IsSky e nodi SkyAtmosphere per visualizzare l'atmosfera.
 */
UCLASS()
class HUNTIX_API AHuntixSkyDome : public AActor
{
	GENERATED_BODY()

public:
	AHuntixSkyDome();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Huntix|Cielo")
	TObjectPtr<UStaticMeshComponent> SkyMesh;

	UPROPERTY(VisibleAnywhere, Category = "Huntix|Cielo")
	TObjectPtr<UStaticMeshComponent> SunMesh;

	void FollowView();
};
