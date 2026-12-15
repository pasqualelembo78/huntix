#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "HuntixGameMode.generated.h"

/**
 * Modalita' iniziale Unreal: registro le uova dello stadio e le mostra in scena.
 * Il giocatore e' un pedone che cammina davvero tra gli edifici.
 */
UCLASS()
class HUNTIX_API AHuntixGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AHuntixGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options,
		FString& ErrorMessage) override;
	virtual void BeginPlay() override;

	/** Coordinate del centro impianto, inviate da Android all'apertura. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Mondo")
	double OriginLat = 41.45610;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Mondo")
	double OriginLng = 15.53770;

	/** Edificio civico entrabile (DowntownKit) da collocare in scena. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Edificio")
	bool bSpawnLandmarkBuilding = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Edificio")
	double LandmarkLat = 41.45631;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Edificio")
	double LandmarkLng = 15.53770;

private:
	void HandleTilesReady();
	void AlignPlayerToTerrain();
	void SpawnStadiumEggs();
	void SpawnLandmarkBuilding();

	/** Rende sole e skylight mobili e luminosi, adatti al renderer mobile. */
	void SetupSceneLighting();

	bool bStadiumEggsSpawned = false;
	bool bLandmarkSpawned = false;
	/** Se falso il landmark viene creato ma il pedone non ci viene teletrasportato. */
	bool bTeleportToLandmark = true;
};
