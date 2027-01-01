#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "HuntixTileTypes.h"
#include "HuntixTileSubsystem.generated.h"

/**
 * Client tile/POI Unreal: scarica le geo OSM dallo stesso tile server di Unity,
 * le cache su disco con lo schema v6 e genera uova posizionali nei POI.
 *
 * Riflesso della caccia alle uova (Mandato §4): ogni tile caricata registra
 * uova con id stabile, luogo e coordinate, e le notifica via bridge Android.
 */
DECLARE_MULTICAST_DELEGATE(FHuntixTilesLoaded);

UCLASS()
class HUNTIX_API UHuntixTileSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Notifica quando tutte le tile dell'area sono pronte. */
	FHuntixTilesLoaded OnTilesLoaded;

	/** True quando l'ultima area richiesta ha finito il caricamento. */
	UFUNCTION(BlueprintPure, Category = "Huntix|Tile")
	bool IsAreaReady() const { return bCityReadySent; }

	/** Cartella cache locale (viene comunicata anche al preloader Android). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Tile")
	void SetCacheDirectory(const FString& Directory);

	/** Base URL del tile server; default identico al client Unity. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Tile")
	void SetTileServerBaseUrl(const FString& Url);

	/** True se la tile che contiene la coordinata e' gia' in memoria. */
	UFUNCTION(BlueprintPure, Category = "Huntix|Tile")
	bool IsTileLoaded(double Lat, double Lng) const;

	/** Quota DEM assoluta in metri alla coordinata (0 se non disponibile). */
	UFUNCTION(BlueprintPure, Category = "Huntix|Tile")
	double GetElevationAt(double Lat, double Lng) const;

	/** True solo se la coordinata cade dentro una tile con griglia DEM valida. */
	UFUNCTION(BlueprintPure, Category = "Huntix|Tile")
	bool HasElevationAt(double Lat, double Lng) const;

	/**
	 * Carica le tile attorno a una coordinata. RadiusTiles=1 => 3x3 tile.
	 * Cache-first: la rete viene usata solo per i file mancanti.
	 */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Tile")
	void LoadArea(double Lat, double Lng, int32 RadiusTiles = 1);

	/** Eventi Android -> Unreal (cache, posizione GPS, snapshot). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Tile")
	void HandleAndroidEvent(const FString& Event, const FString& Json);

	/**
	 * Posizione del pedone in unita' Unreal: la converte in coordinate geo e la
	 * invia ad Android (throttle 3 s / 15 m) per worldPos e diario.
	 */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Tile")
	void NotifyPlayerMoved(const FVector& WorldLocation);

	UFUNCTION(BlueprintPure, Category = "Huntix|Tile")
	int32 GetLoadedTileCount() const { return LoadedTiles.Num(); }

	UFUNCTION(BlueprintPure, Category = "Huntix|Tile")
	int64 GetTotalBytes() const { return TotalBytes; }

	/** Geometria completa delle tile caricata (per il builder dei chunk). */
	const TArray<FHuntixTileGeo>& GetLoadedGeos() const { return LoadedGeos; }
	/** Origine geografica esplicita (Android/GameMode) prima del LoadArea. */
	void SetGeoOrigin(double Lat, double Lng);

	double GetRefLat() const { return RefLat; }
	double GetRefLng() const { return RefLng; }

	/** True al primo avvio senza posizione salvata (spawn casa iniziale). */
	bool IsFirstGame() const { return bFirstGame; }

private:
	void RequestTile(const FString& Key, int32 BatchId, int32 RetryAttempt = 0,
		bool bSkipCache = false);
	void OnTileReady(const FString& Key, const FString& Json,
		int64 Bytes, bool bFromCache, int32 BatchId);
	void FinalizeAreaLoad(int32 BatchId);
	bool ParseGeo(const FString& Json, FHuntixTileGeo& Out) const;
	void RegisterPoiEggs(const FHuntixTileGeo& Geo);
	void ReportProgress(const FString& Phase, int32 Percent, const FString& Section);
	void SendPlayerPosition(double Lat, double Lng);

	FString CacheFilePath(const FString& Key) const;
	static UWorld* FindGameWorld();

	FString CacheDirectory;
	FString ServerUrl;
	double RefLat = 41.9028;
	double RefLng = 12.4964;
	double CenterLat = 0.0;
	double CenterLng = 0.0;
	int32 ActiveBatch = 0;
	int32 PendingTiles = 0;
	int32 ExpectedTiles = 0;
	int32 EggsRegisteredThisBatch = 0;
	int32 FailedTiles = 0;
	int64 TotalBytes = 0;
	bool bCityReadySent = false;
	bool bGeoOriginInitialized = false;
	bool bFirstGame = false;
	double LastPlayerReportTime = -1000.0;
	FVector LastPlayerReportLocation = FVector::ZeroVector;
	TArray<FString> LoadedTiles;
	TArray<FHuntixTileGeo> LoadedGeos;
};
