#pragma once

#include "CoreMinimal.h"

/**
 * Griglia globale e conversioni geografiche, identiche al client Unity.
 * Origine griglia 34N/5E, tile 0.090° x 0.121°, chunk 10x10 per tile.
 */
namespace HuntixGeo
{
	constexpr double GridOriginLat = 34.0;
	constexpr double GridOriginLng = 5.0;
	constexpr double TileLatStep = 0.090;
	constexpr double TileLngStep = 0.121;
	constexpr double ChunkLatStep = 0.009;
	constexpr double ChunkLngStep = 0.0121;
	constexpr int32 ChunksPerTile = 10;
	constexpr double MetersPerDegLat = 110540.0;
	constexpr double MetersPerDegLonBase = 111320.0;

	/**
	 * Versione della cache lato client: same di CityTilePreloader.kt.
	 * 6 = geo con `l`/`h` (altezze reali degli edifici, GEO_FORMAT_BASE 3).
	 */
	constexpr int32 TileCacheVersion = 6;

	const TCHAR* TileServerBaseUrl();

	/** Chiave canonica IT_lll_ccc (indici di tile con floor corretto). */
	FString TileKey(double Lat, double Lng);
	bool ParseTileKey(const FString& Key, int32& OutLatIndex, int32& OutLngIndex);

	/** Indice e centro del chunk IIS 1x1. */
	void ChunkIndex(double Lat, double Lng, int32& OutI, int32& OutJ);
	void ChunkCenter(int32 I, int32 J, double& OutLat, double& OutLng);

	/** Bbox [latmin, lngmin, latmax, lngmax] della tile. */
	void TileBBox(const FString& Key, double& LatMin, double& LngMin,
		double& LatMax, double& LngMax);

	/** Coordinate -> metri locali: X = est, Y = nord. */
	FVector ToLocal(double Lat, double Lng, double RefLat, double RefLng);

	/** Coordinate -> unita' Unreal (cm): X = est, Y = nord, Z = altezza. */
	FVector ToLocalUE(double Lat, double Lng, double RefLat, double RefLng,
		double Z = 0.0);

	/** metri locali -> coordinata, inverso di ToLocal. */
	void ToGeo(const FVector& Local, double RefLat, double RefLng,
		double& OutLat, double& OutLng);
}
