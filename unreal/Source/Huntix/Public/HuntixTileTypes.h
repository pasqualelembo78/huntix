#pragma once

#include "CoreMinimal.h"

/** POI della geo OSM: id, tipo, nome e coordinata [lat,lng]. */
struct FHuntixTilePoi
{
	int64 Id = 0;
	FString Type;
	FString Name;
	double Lat = 0.0;
	double Lng = 0.0;
};

/** Sottoinsieme della geo utile al client: POI + conteggi + bbox + DEM. */
struct FHuntixTileGeo
{
	FString Key;
	double LatMin = 0.0;
	double LngMin = 0.0;
	double LatMax = 0.0;
	double LngMax = 0.0;
	int32 Roads = 0;
	int32 Buildings = 0;
	int32 Parks = 0;
	bool bHasElevation = false;
	TArray<FHuntixTilePoi> Pois;

	bool IsValid() const { return !Key.IsEmpty(); }
};
