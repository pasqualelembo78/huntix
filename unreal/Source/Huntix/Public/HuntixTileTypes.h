#pragma once

#include "CoreMinimal.h"

/** Punto geografico (coppia {a,o} nel wire format OSM). */
struct FHuntixGeoPoint
{
	double Lat = 0.0;
	double Lng = 0.0;
};

/** Strada con geometria e marcatori bridge/tunnel del formato geo v5. */
struct FHuntixRoadRec
{
	FString Name;
	FString Highway;
	bool bBridge = false;
	bool bTunnel = false;
	TArray<FHuntixGeoPoint> Points;
};

struct FHuntixBuildingRec
{
	int64 Id = 0;
	FString Type;
	FString Name;
	FHuntixGeoPoint Center;
	TArray<FHuntixGeoPoint> Outline;
	/** Dimensioni del rettangolo minimo OSM (metri) e rotazione in gradi. */
	float Width = 0.0f;
	float Depth = 0.0f;
	float Rotation = 0.0f;
	/** Altezza edificio: levels (piani) e/o metri da OSM (0 = non disponibile). */
	int32 Levels = 0;
	float HeightMeters = 0.0f;
};

struct FHuntixParkRec
{
	int64 Id = 0;
	FString Kind;
	FString Name;
	TArray<FHuntixGeoPoint> Polygon;
};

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
	int32 EleRows = 0;
	int32 EleCols = 0;
	TArray<double> Elevation;
	TArray<FHuntixTilePoi> Pois;
	TArray<FHuntixRoadRec> RoadShapes;
	TArray<FHuntixBuildingRec> BuildingShapes;
	TArray<FHuntixParkRec> ParkShapes;
	TArray<FHuntixGeoPoint> Trees;

	bool IsValid() const { return !Key.IsEmpty(); }

	/** DEM bilineare sulla bbox della tile; 0 se la griglia non c'e'. */
	double ElevationAt(double Lat, double Lng) const;
};

/** Stato aggregato di un chunk IIS 1x1 (10x10 per tile). */
struct FHuntixChunkInfo
{
	int32 I = 0;
	int32 J = 0;
	FString TileKey;
	int32 Roads = 0;
	int32 Buildings = 0;
	int32 Pois = 0;
	int32 Trees = 0;
	double CenterLat = 0.0;
	double CenterLng = 0.0;
	FString EggId;
};
