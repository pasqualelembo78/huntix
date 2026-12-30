#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "HuntixPlaces.h"
#include "HuntixVehiclePawn.h"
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
	double LandmarkLat = HuntixPlaces::LandmarkLat;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Huntix|Edificio")
	double LandmarkLng = HuntixPlaces::LandmarkLng;

private:
	void HandleTilesReady();
	void AlignPlayerToTerrain();
	void SpawnStadiumEggs();
	void SpawnLandmarkBuilding();
	void SpawnStarterHouse();
	void SpawnHouseProps(const FVector& HouseLocation, double GroundZ);
	void SpawnStarterVehicle();

	/** Porta il pedone davanti alla porta del landmark quando il pawn esiste. */
	void TeleportPlayerToLandmark();
	void TeleportPlayerToStarterHouse();

	/** Rende sole e skylight mobili e luminosi, adatti al renderer mobile. */
	void SetupSceneLighting();

	bool bStadiumEggsSpawned = false;
	bool bLandmarkSpawned = false;
	bool bStarterHouseSpawned = false;
	/** Se falso il landmark viene creato ma il pedone non ci viene teletrasportato. */
	bool bTeleportToLandmark = false;
	/** Casa di partenza: prioritaria rispetto al landmark. */
	bool bTeleportToStarterHouse = true;

	/** Punto libero davanti alla porta sud del landmark (unita' Unreal). */
	FVector LandmarkDoorSpot = FVector::ZeroVector;
	/** Vero finche' il pedone non e' stato portato davanti alla porta. */
	bool bPendingLandmarkTeleport = false;
	FTimerHandle LandmarkTeleportTimer;
	FVector StarterHouseSpawnPoint = FVector::ZeroVector;
	bool bPendingStarterTeleport = false;
	TObjectPtr<AHuntixVehiclePawn> StarterVehicle;
	/** Tentativi di teleport alla casa in attesa che il pawn esista (diagnostica). */
	int32 StarterTeleportAttempts = 0;
};
