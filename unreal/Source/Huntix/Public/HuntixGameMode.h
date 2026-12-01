#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "HuntixGameMode.generated.h"

/**
 * Modalita' iniziale Unreal: registro le uova dello stadio e le mostra in scena.
 * Sostituisce progressivamente le scene 3D di unity-project (conservato).
 */
UCLASS()
class HUNTIX_API AHuntixGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AHuntixGameMode();
	virtual void BeginPlay() override;

	/** Coordinate del centro impianto, inviate da Android all'apertura. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Mondo")
	double OriginLat = 41.9028;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Mondo")
	double OriginLng = 12.4964;

private:
	void HandleTilesReady();
	void AlignPlayerToTerrain();
	void SpawnStadiumEggs();

	bool bStadiumEggsSpawned = false;
};
