#include "HuntixGeo.h"

const TCHAR* HuntixGeo::TileServerBaseUrl()
{
	return TEXT("http://82.165.218.56:5100");
}

FString HuntixGeo::TileKey(double Lat, double Lng)
{
	const int32 ILat = FMath::FloorToInt((Lat - GridOriginLat) / TileLatStep);
	const int32 ILng = FMath::FloorToInt((Lng - GridOriginLng) / TileLngStep);
	return FString::Printf(TEXT("IT_%03d_%03d"), ILat, ILng);
}

bool HuntixGeo::ParseTileKey(const FString& Key, int32& OutLatIndex, int32& OutLngIndex)
{
	if (!Key.StartsWith(TEXT("IT_"))) return false;

	TArray<FString> Parts;
	Key.ParseIntoArray(Parts, TEXT("_"), true);
	if (Parts.Num() != 3) return false;

	OutLatIndex = FCString::Atoi(*Parts[1]);
	OutLngIndex = FCString::Atoi(*Parts[2]);
	return true;
}

void HuntixGeo::ChunkIndex(double Lat, double Lng, int32& OutI, int32& OutJ)
{
	OutI = FMath::FloorToInt((Lat - GridOriginLat) / ChunkLatStep);
	OutJ = FMath::FloorToInt((Lng - GridOriginLng) / ChunkLngStep);
}

void HuntixGeo::ChunkCenter(int32 I, int32 J, double& OutLat, double& OutLng)
{
	OutLat = GridOriginLat + (static_cast<double>(I) + 0.5) * ChunkLatStep;
	OutLng = GridOriginLng + (static_cast<double>(J) + 0.5) * ChunkLngStep;
}

void HuntixGeo::TileBBox(const FString& Key, double& LatMin, double& LngMin,
	double& LatMax, double& LngMax)
{
	int32 ILat = 0;
	int32 ILng = 0;
	if (!ParseTileKey(Key, ILat, ILng))
	{
		LatMin = LngMin = LatMax = LngMax = 0.0;
		return;
	}

	LatMin = GridOriginLat + static_cast<double>(ILat) * TileLatStep;
	LngMin = GridOriginLng + static_cast<double>(ILng) * TileLngStep;
	LatMax = LatMin + TileLatStep;
	LngMax = LngMin + TileLngStep;
}

FVector HuntixGeo::ToLocal(double Lat, double Lng, double RefLat, double RefLng)
{
	const double Y = (Lat - RefLat) * MetersPerDegLat;
	const double CosLat = FMath::Max(0.01,
		FMath::Cos(FMath::DegreesToRadians(RefLat)));
	const double X = (Lng - RefLng) * MetersPerDegLonBase * CosLat;
	return FVector(X, Y, 0.0);
}

void HuntixGeo::ToGeo(const FVector& Local, double RefLat, double RefLng,
	double& OutLat, double& OutLng)
{
	OutLat = RefLat + static_cast<double>(Local.Y) / MetersPerDegLat;
	const double CosLat = FMath::Max(0.01,
		FMath::Cos(FMath::DegreesToRadians(OutLat)));
	OutLng = RefLng + static_cast<double>(Local.X) / (MetersPerDegLonBase * CosLat);
}
