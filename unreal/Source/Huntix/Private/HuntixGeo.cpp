#include "HuntixGeo.h"
#include "HuntixTileTypes.h"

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

FVector HuntixGeo::ToLocalUE(double Lat, double Lng, double RefLat,
	double RefLng, double Z)
{
	FVector Local = ToLocal(Lat, Lng, RefLat, RefLng);
	Local *= 100.0; // metri -> centimetri Unreal
	Local.Z = Z;
	return Local;
}

void HuntixGeo::ToGeo(const FVector& Local, double RefLat, double RefLng,
	double& OutLat, double& OutLng)
{
	OutLat = RefLat + static_cast<double>(Local.Y) / MetersPerDegLat;
	const double CosLat = FMath::Max(0.01,
		FMath::Cos(FMath::DegreesToRadians(OutLat)));
	OutLng = RefLng + static_cast<double>(Local.X) / (MetersPerDegLonBase * CosLat);
}

double FHuntixTileGeo::ElevationAt(double Lat, double Lng) const
{
	// Tile senza ele = piatta: nessun proxy dalle altezze degli edifici.
	if (EleRows < 2 || EleCols < 2 ||
		Elevation.Num() != EleRows * EleCols) return 0.0;
	if (Lat < LatMin || Lat > LatMax || Lng < LngMin || Lng > LngMax) return 0.0;

	const double FR = (Lat - LatMin) / (LatMax - LatMin) * (EleRows - 1);
	const double FC = (Lng - LngMin) / (LngMax - LngMin) * (EleCols - 1);
	const int32 R = FMath::Clamp(FMath::FloorToInt(FR), 0, EleRows - 2);
	const int32 C = FMath::Clamp(FMath::FloorToInt(FC), 0, EleCols - 2);
	const double TR = FR - R;
	const double TC = FC - C;

	const double V00 = Elevation[R * EleCols + C];
	const double V01 = Elevation[R * EleCols + C + 1];
	const double V10 = Elevation[(R + 1) * EleCols + C];
	const double V11 = Elevation[(R + 1) * EleCols + C + 1];
	return FMath::Lerp(FMath::Lerp(V00, V01, TC), FMath::Lerp(V10, V11, TC), TR);
}
