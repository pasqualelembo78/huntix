#include "HuntixTileSubsystem.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "HuntixChunkSubsystem.h"
#include "HuntixEggActor.h"
#include "HuntixEggSubsystem.h"
#include "HuntixGeo.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TimerManager.h"

namespace
{
	FString TileToJsonString(const TSharedPtr<FJsonObject>& Object)
	{
		FString Out;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Object.ToSharedRef(), Writer);
		return Out;
	}

	TSharedPtr<FJsonObject> TileFromJsonString(const FString& Json)
	{
		TSharedPtr<FJsonObject> Object;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, Object)) return nullptr;
		return Object;
	}

	int64 JsonBytes(const FString& Json)
	{
		return static_cast<int64>(FTCHARToUTF8(*Json).Length());
	}

	EHuntixRarity RarityForPoi(const FString& Type)
	{
		if (Type == TEXT("rampa")) return EHuntixRarity::Epic;
		if (Type == TEXT("hospital") || Type == TEXT("school")) return EHuntixRarity::Rare;
		if (Type == TEXT("dealer") || Type == TEXT("garage") ||
			Type == TEXT("repair")) return EHuntixRarity::Uncommon;
		return EHuntixRarity::Common;
	}

	bool TileReadNumberOrString(const TSharedPtr<FJsonObject>& Object,
		const TCHAR* Field, double& Out)
	{
		if (Object->TryGetNumberField(Field, Out)) return true;
		FString Text;
		if (!Object->TryGetStringField(Field, Text)) return false;
		Out = FCString::Atod(*Text);
		return true;
	}

	bool ReadGeoPoint(const TSharedPtr<FJsonValue>& Value, FHuntixGeoPoint& Out)
	{
		if (!Value.IsValid()) return false;
		const TSharedPtr<FJsonObject> Obj = Value->AsObject();
		if (!Obj.IsValid()) return false;
		return Obj->TryGetNumberField(TEXT("a"), Out.Lat) &&
			Obj->TryGetNumberField(TEXT("o"), Out.Lng);
	}

	void ReadPoints(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field,
		TArray<FHuntixGeoPoint>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object->TryGetArrayField(Field, Values) || Values == nullptr) return;
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			FHuntixGeoPoint Point;
			if (ReadGeoPoint(Value, Point)) Out.Add(Point);
		}
	}
}

void UHuntixTileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FHuntixAndroidBridge::Diag(TEXT("[Subsystem] HuntixTileSubsystem::Initialize"));
	CacheDirectory = FPaths::Combine(FPaths::ProjectPersistentDownloadDir(),
		TEXT("huntix_tiles"));
	ServerUrl = HuntixGeo::TileServerBaseUrl();
	UE_LOG(LogHuntix, Log,
		TEXT("Client tile Unreal pronto (cache v%d, %s)."),
		HuntixGeo::TileCacheVersion, *ServerUrl);
}

void UHuntixTileSubsystem::SetCacheDirectory(const FString& Directory)
{
	if (Directory.IsEmpty()) return;
	CacheDirectory = Directory;
	IFileManager::Get().MakeDirectory(*CacheDirectory, true);
}

void UHuntixTileSubsystem::SetTileServerBaseUrl(const FString& Url)
{
	if (!Url.IsEmpty()) ServerUrl = Url;
}

bool UHuntixTileSubsystem::IsTileLoaded(double Lat, double Lng) const
{
	return LoadedTiles.Contains(HuntixGeo::TileKey(Lat, Lng));
}

double UHuntixTileSubsystem::GetElevationAt(double Lat, double Lng) const
{
	for (const FHuntixTileGeo& Geo : LoadedGeos)
	{
		if (Geo.EleRows < 2 || Geo.EleCols < 2) continue;
		if (Geo.Elevation.Num() != Geo.EleRows * Geo.EleCols) continue;
		if (Lat < Geo.LatMin || Lat > Geo.LatMax) continue;
		if (Lng < Geo.LngMin || Lng > Geo.LngMax) continue;
		return Geo.ElevationAt(Lat, Lng);
	}
	return 0.0;
}

bool UHuntixTileSubsystem::HasElevationAt(double Lat, double Lng) const
{
	for (const FHuntixTileGeo& Geo : LoadedGeos)
	{
		if (!Geo.bHasElevation) continue;
		if (Geo.EleRows < 2 || Geo.EleCols < 2) continue;
		if (Geo.Elevation.Num() != Geo.EleRows * Geo.EleCols) continue;
		if (Lat < Geo.LatMin || Lat > Geo.LatMax) continue;
		if (Lng < Geo.LngMin || Lng > Geo.LngMax) continue;
		return true;
	}
	return false;
}

FString UHuntixTileSubsystem::CacheFilePath(const FString& Key) const
{
	return FPaths::Combine(CacheDirectory,
		FString::Printf(TEXT("%s.v%d.geo.json"), *Key, HuntixGeo::TileCacheVersion));
}

UWorld* UHuntixTileSubsystem::FindGameWorld()
{
	if (GEngine == nullptr) return nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if ((Context.WorldType == EWorldType::Game ||
			Context.WorldType == EWorldType::PIE) && Context.World() != nullptr)
		{
			return Context.World();
		}
	}
	return nullptr;
}

void UHuntixTileSubsystem::SetGeoOrigin(double Lat, double Lng)
{
	// L'origine puo' essere aggiornata solo tra batch: GeoOrigin viene inviato
	// all'avvio di una nuova sessione, mai durante lo streaming attivo.
	// LoadArea non la modifica quando il giocatore attraversa i chunk.
	if (PendingTiles > 0) return;
	RefLat = Lat;
	RefLng = Lng;
	bGeoOriginInitialized = true;
}

void UHuntixTileSubsystem::LoadArea(double Lat, double Lng, int32 RadiusTiles)
{
	int32 CenterILat = 0;
	int32 CenterILng = 0;
	const FString CenterKey = HuntixGeo::TileKey(Lat, Lng);
	if (!HuntixGeo::ParseTileKey(CenterKey, CenterILat, CenterILng))
	{
		UE_LOG(LogHuntix, Warning, TEXT("Coordinate non valide per il caricamento tile."));
		return;
	}

	CenterLat = Lat;
	CenterLng = Lng;
	// Fallback solo al primo caricamento, se Android non ha inviato GeoOrigin.
	if (!bGeoOriginInitialized)
	{
		RefLat = Lat;
		RefLng = Lng;
		bGeoOriginInitialized = true;
	}

	RadiusTiles = FMath::Clamp(RadiusTiles, 0, 3);
	const int32 BatchId = ++ActiveBatch;
	TArray<FString> Keys;
	for (int32 DLat = -RadiusTiles; DLat <= RadiusTiles; ++DLat)
	{
		for (int32 DLng = -RadiusTiles; DLng <= RadiusTiles; ++DLng)
		{
			Keys.Add(FString::Printf(TEXT("IT_%03d_%03d"),
				CenterILat + DLat, CenterILng + DLng));
		}
	}

	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Tile] LoadArea lat=%.6f lng=%.6f raggio=%d tile=%d cache=%s"),
		Lat, Lng, RadiusTiles, Keys.Num(), *CacheDirectory));

	LoadedTiles.Reset();
	LoadedGeos.Reset();
	TotalBytes = 0;
	FailedTiles = 0;
	EggsRegisteredThisBatch = 0;
	PendingTiles = ExpectedTiles = Keys.Num();
	bCityReadySent = false;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Tile] LoadArea start lat=%.6f lng=%.6f radius=%d keys=%d ref=%.6f,%.6f"),
		Lat, Lng, RadiusTiles, Keys.Num(), RefLat, RefLng));
	LastPlayerReportTime = -1000.0;
	LastPlayerReportLocation = FVector::ZeroVector;
	ReportProgress(TEXT("Mappa"), 0, TEXT("Tile OSM"));

	for (const FString& Key : Keys)
	{
		RequestTile(Key, BatchId);
	}
}

void UHuntixTileSubsystem::RequestTile(const FString& Key, int32 BatchId,
	int32 RetryAttempt, bool bSkipCache)
{
	const FString Path = CacheFilePath(Key);
	FString Cached;
	if (!bSkipCache && FFileHelper::LoadFileToString(Cached, *Path))
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Tile] %s: cache HIT (%d byte)"), *Key, Cached.Len()));
		OnTileReady(Key, Cached, JsonBytes(Cached), true, BatchId);
		return;
	}

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request =
		FHttpModule::Get().CreateRequest();
	Request->SetURL(ServerUrl + TEXT("/api/tiles/") + Key + TEXT("/geo"));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Tile] %s: cache MISS, GET %s"), *Key, *Request->GetURL()));
	Request->SetVerb(TEXT("GET"));
	Request->SetTimeout(240.f);
	Request->OnProcessRequestComplete().BindLambda(
		[this, Key, BatchId, RetryAttempt, bSkipCache](FHttpRequestPtr, FHttpResponsePtr Response, bool bSuccess)
		{
			if (BatchId != ActiveBatch) return;

			if (!bSuccess || !Response.IsValid() ||
				Response->GetResponseCode() != 200)
			{
				const int32 Code = Response.IsValid() ? Response->GetResponseCode() : -1;
				constexpr int32 MaxRetries = 3;
				if (RetryAttempt < MaxRetries)
				{
					const float DelaySeconds = static_cast<float>(1 << RetryAttempt);
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[Tile] retry %d/%d key=%s http=%d delay=%.1fs"),
						RetryAttempt + 1, MaxRetries, *Key, Code, DelaySeconds));
					if (UWorld* World = FindGameWorld())
					{
						FTimerHandle RetryHandle;
						World->GetTimerManager().SetTimer(RetryHandle,
							[this, Key, BatchId, RetryAttempt, bSkipCache]()
							{
								if (BatchId == ActiveBatch)
								{
									RequestTile(Key, BatchId, RetryAttempt + 1, bSkipCache);
								}
							},
							DelaySeconds, false);
						return;
					}
					// Se il World non e' disponibile, il batch non deve bloccarsi.
					RequestTile(Key, BatchId, RetryAttempt + 1, bSkipCache);
					return;
				}

				++FailedTiles;
				UE_LOG(LogHuntix, Warning,
					TEXT("Tile %s non scaricata dopo %d tentativi (HTTP %d)."),
					*Key, MaxRetries + 1, Code);
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[Tile] DOWNLOAD FAILED FINAL key=%s attempts=%d success=%d http=%d failed=%d pending=%d"),
					*Key, MaxRetries + 1, bSuccess ? 1 : 0, Code,
					FailedTiles, PendingTiles - 1));
				--PendingTiles;
				ReportProgress(TEXT("Mappa"),
					FMath::Clamp((ExpectedTiles - PendingTiles) * 40 /
						FMath::Max(1, ExpectedTiles), 0, 40), TEXT("Tile OSM"));
				if (PendingTiles <= 0) FinalizeAreaLoad(BatchId);
				return;
			}

			const FString Json = Response->GetContentAsString();
			IFileManager::Get().MakeDirectory(*CacheDirectory, true);
			FFileHelper::SaveStringToFile(Json, *CacheFilePath(Key),
				FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			OnTileReady(Key, Json, JsonBytes(Json), false, BatchId);
		});
	Request->ProcessRequest();
}

void UHuntixTileSubsystem::OnTileReady(const FString& Key, const FString& Json,
	int64 Bytes, bool bFromCache, int32 BatchId)
{
	if (BatchId != ActiveBatch) return;
	TotalBytes += Bytes;

	FHuntixTileGeo Geo;
	const bool bParsed = ParseGeo(Json, Geo);
	if (bParsed && Geo.Key.IsEmpty()) Geo.Key = Key;
	if (Geo.IsValid())
	{
		int32 RoadPointCount = 0;
		for (const FHuntixRoadRec& Road : Geo.RoadShapes)
		{
			RoadPointCount += Road.Points.Num();
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[ROAD_DIAG] tile_parsed key=%s cache=%d bytes=%lld roadsArray=%d roadShapes=%d roadPoints=%d bbox=(%.6f,%.6f,%.6f,%.6f)"),
			*Key, bFromCache ? 1 : 0, (long long)Bytes, Geo.Roads,
			Geo.RoadShapes.Num(), RoadPointCount,
			Geo.LatMin, Geo.LngMin, Geo.LatMax, Geo.LngMax));
		LoadedTiles.Add(Key);
		LoadedGeos.Add(Geo);
		RegisterPoiEggs(Geo);
	}
	else
	{
		// Non conservare risposte/cache non interpretabili come se fossero tile.
		IFileManager::Get().Delete(*CacheFilePath(Key));
		if (bFromCache)
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Tile] cache geo invalida rimossa; nuovo download key=%s"), *Key));
			RequestTile(Key, BatchId, 0, true);
			return;
		}
		++FailedTiles;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Tile] geo invalida key=%s parsed=%d cache=%d jsonBytes=%lld failed=%d"),
			*Key, bParsed ? 1 : 0, bFromCache ? 1 : 0,
			(long long)Bytes, FailedTiles));
	}

	--PendingTiles;
	ReportProgress(TEXT("Mappa"),
		FMath::Clamp((ExpectedTiles - PendingTiles) * 40 /
			FMath::Max(1, ExpectedTiles), 0, 40),
		bFromCache ? TEXT("Cache tile") : TEXT("Tile OSM"));

	if (PendingTiles <= 0) FinalizeAreaLoad(BatchId);
}

void UHuntixTileSubsystem::FinalizeAreaLoad(int32 BatchId)
{
	if (BatchId != ActiveBatch || bCityReadySent) return;
	bCityReadySent = true;
	ReportProgress(TEXT("Costruzione"), 90, TEXT("Chunk e uova POI"));

	UWorld* World = FindGameWorld();
	UGameInstance* GameInstance = World != nullptr ? World->GetGameInstance() : nullptr;
	UHuntixChunkSubsystem* Chunks = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixChunkSubsystem>() : nullptr;
	if (Chunks != nullptr) Chunks->RebuildFromTiles();

	// Finalizzazione unica sia con tutte le tile valide sia con caricamento
	// parziale/fallito: il GameMode riceve sempre il segnale di completamento.
	int32 RoadShapesTotal = 0;
	int32 RoadPointsTotal = 0;
	for (const FHuntixTileGeo& Geo : LoadedGeos)
	{
		RoadShapesTotal += Geo.RoadShapes.Num();
		for (const FHuntixRoadRec& Road : Geo.RoadShapes)
		{
			RoadPointsTotal += Road.Points.Num();
		}
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[ROAD_DIAG] tiles_final valid=%d expected=%d failed=%d roadShapes=%d roadPoints=%d bytes=%lld"),
		LoadedTiles.Num(), ExpectedTiles, FailedTiles, RoadShapesTotal,
		RoadPointsTotal, (long long)TotalBytes));
	OnTilesLoaded.Broadcast();
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Tile] area completata: %d/%d tile valide, fallite=%d, %d uova POI, bytes=%lld"),
		LoadedTiles.Num(), ExpectedTiles, FailedTiles,
		EggsRegisteredThisBatch, (long long)TotalBytes));
	SendPlayerPosition(CenterLat, CenterLng);
	FHuntixAndroidBridge::SendToAndroid(TEXT("CityReady"), TEXT("{}"));
	UE_LOG(LogHuntix, Log, TEXT("Area Unreal pronta: %d/%d tile valide."),
		LoadedTiles.Num(), ExpectedTiles);
}

bool UHuntixTileSubsystem::ParseGeo(const FString& Json, FHuntixTileGeo& Out) const
{
	TSharedPtr<FJsonObject> Root = TileFromJsonString(Json);
	if (!Root.IsValid()) return false;

	Root->TryGetStringField(TEXT("tile"), Out.Key);

	const TArray<TSharedPtr<FJsonValue>>* Bbox = nullptr;
	if (Root->TryGetArrayField(TEXT("bbox"), Bbox) && Bbox != nullptr && Bbox->Num() >= 4)
	{
		Out.LatMin = (*Bbox)[0]->AsNumber();
		Out.LngMin = (*Bbox)[1]->AsNumber();
		Out.LatMax = (*Bbox)[2]->AsNumber();
		Out.LngMax = (*Bbox)[3]->AsNumber();
	}

	const TArray<TSharedPtr<FJsonValue>>* Roads = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Buildings = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Parks = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Pois = nullptr;
	if (Root->TryGetArrayField(TEXT("roads"), Roads) && Roads != nullptr) Out.Roads = Roads->Num();
	if (Root->TryGetArrayField(TEXT("buildings"), Buildings) && Buildings != nullptr) Out.Buildings = Buildings->Num();
	if (Root->TryGetArrayField(TEXT("parks"), Parks) && Parks != nullptr) Out.Parks = Parks->Num();
	Out.bHasElevation = Root->HasField(TEXT("ele"));

	if (Root->TryGetArrayField(TEXT("pois"), Pois) && Pois != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Pois)
		{
			if (!Value.IsValid()) continue;
			const TSharedPtr<FJsonObject> Item = Value->AsObject();
			if (!Item.IsValid()) continue;

			FHuntixTilePoi Poi;
			double Id = 0.0;
			Item->TryGetNumberField(TEXT("id"), Id);
			Poi.Id = static_cast<int64>(Id);
			Item->TryGetStringField(TEXT("t"), Poi.Type);
			Item->TryGetStringField(TEXT("nm"), Poi.Name);

			const TArray<TSharedPtr<FJsonValue>>* Point = nullptr;
			if (Item->TryGetArrayField(TEXT("p"), Point) && Point != nullptr && Point->Num() >= 2)
			{
				Poi.Lat = (*Point)[0]->AsNumber();
				Poi.Lng = (*Point)[1]->AsNumber();
				Out.Pois.Add(Poi);
			}
		}
	}
	// Geometria completa: strade, edifici, aree verdi, alberi e griglia DEM.
	const TArray<TSharedPtr<FJsonValue>>* RoadValues = nullptr;
	if (Root->TryGetArrayField(TEXT("roads"), RoadValues) && RoadValues != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *RoadValues)
		{
			if (!Value.IsValid()) continue;
			const TSharedPtr<FJsonObject> Item = Value->AsObject();
			if (!Item.IsValid()) continue;

			FHuntixRoadRec Road;
			Item->TryGetStringField(TEXT("nm"), Road.Name);
			Item->TryGetStringField(TEXT("hw"), Road.Highway);
			Item->TryGetBoolField(TEXT("br"), Road.bBridge);
			Item->TryGetBoolField(TEXT("tu"), Road.bTunnel);
			ReadPoints(Item, TEXT("pts"), Road.Points);
			if (Road.Points.Num() > 0) Out.RoadShapes.Add(Road);
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* BuildingValues = nullptr;
	if (Root->TryGetArrayField(TEXT("buildings"), BuildingValues) && BuildingValues != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *BuildingValues)
		{
			if (!Value.IsValid()) continue;
			const TSharedPtr<FJsonObject> Item = Value->AsObject();
			if (!Item.IsValid()) continue;

			FHuntixBuildingRec Building;
			double Id = 0.0;
			Item->TryGetNumberField(TEXT("id"), Id);
			Building.Id = static_cast<int64>(Id);
			Item->TryGetStringField(TEXT("t"), Building.Type);
			Item->TryGetStringField(TEXT("nm"), Building.Name);

			const TArray<TSharedPtr<FJsonValue>>* Dimensions = nullptr;
			if (Item->TryGetArrayField(TEXT("d"), Dimensions) &&
				Dimensions != nullptr && Dimensions->Num() >= 2)
			{
				Building.Width = static_cast<float>((*Dimensions)[0]->AsNumber());
				Building.Depth = static_cast<float>((*Dimensions)[1]->AsNumber());
			}
			double Rotation = 0.0;
			if (Item->TryGetNumberField(TEXT("r"), Rotation))
			{
				Building.Rotation = static_cast<float>(Rotation);
			}
			double Levels = 0.0;
			if (Item->TryGetNumberField(TEXT("l"), Levels))
			{
				Building.Levels = static_cast<int32>(Levels);
			}
			double HeightM = 0.0;
			if (Item->TryGetNumberField(TEXT("h"), HeightM))
			{
				Building.HeightMeters = static_cast<float>(HeightM);
			}

			const TArray<TSharedPtr<FJsonValue>>* Center = nullptr;
			if (Item->TryGetArrayField(TEXT("c"), Center) && Center != nullptr && Center->Num() >= 2)
			{
				Building.Center.Lat = (*Center)[0]->AsNumber();
				Building.Center.Lng = (*Center)[1]->AsNumber();
			}
			ReadPoints(Item, TEXT("pts"), Building.Outline);
			Out.BuildingShapes.Add(Building);
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* ParkValues = nullptr;
	if (Root->TryGetArrayField(TEXT("parks"), ParkValues) && ParkValues != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *ParkValues)
		{
			if (!Value.IsValid()) continue;
			const TSharedPtr<FJsonObject> Item = Value->AsObject();
			if (!Item.IsValid()) continue;

			FHuntixParkRec Park;
			double Id = 0.0;
			Item->TryGetNumberField(TEXT("id"), Id);
			Park.Id = static_cast<int64>(Id);
			Item->TryGetStringField(TEXT("kd"), Park.Kind);
			Item->TryGetStringField(TEXT("nm"), Park.Name);
			ReadPoints(Item, TEXT("poly"), Park.Polygon);
			Out.ParkShapes.Add(Park);
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* TreeValues = nullptr;
	if (Root->TryGetArrayField(TEXT("trees"), TreeValues) && TreeValues != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *TreeValues)
		{
			FHuntixGeoPoint Point;
			if (ReadGeoPoint(Value, Point)) Out.Trees.Add(Point);
		}
	}

	double Rows = 0.0;
	double Cols = 0.0;
	if (Root->TryGetNumberField(TEXT("ele_nrow"), Rows)) Out.EleRows = static_cast<int32>(Rows);
	if (Root->TryGetNumberField(TEXT("ele_ncol"), Cols)) Out.EleCols = static_cast<int32>(Cols);
	const TArray<TSharedPtr<FJsonValue>>* ElevationValues = nullptr;
	if (Root->TryGetArrayField(TEXT("ele"), ElevationValues) && ElevationValues != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *ElevationValues)
		{
			if (Value.IsValid()) Out.Elevation.Add(Value->AsNumber());
		}
	}

	return Out.IsValid();
}

void UHuntixTileSubsystem::RegisterPoiEggs(const FHuntixTileGeo& Geo)
{
	static const TSet<FString> PoiTypes = []()
	{
		TSet<FString> Types;
		Types.Add(TEXT("dealer"));
		Types.Add(TEXT("repair"));
		Types.Add(TEXT("garage"));
		Types.Add(TEXT("hospital"));
		Types.Add(TEXT("school"));
		Types.Add(TEXT("bar"));
		Types.Add(TEXT("bank"));
		Types.Add(TEXT("rampa"));
		return Types;
	}();

	UWorld* World = FindGameWorld();
	UGameInstance* GameInstance = World != nullptr ? World->GetGameInstance() : nullptr;
	UHuntixEggSubsystem* Eggs = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixEggSubsystem>() : nullptr;
	if (Eggs == nullptr) return;

	int32 Spawned = 0;
	for (const FHuntixTilePoi& Poi : Geo.Pois)
	{
		if (Spawned >= 6) break;
		if (!PoiTypes.Contains(Poi.Type)) continue;

		FHuntixEggRecord Egg;
		Egg.Id = FString::Printf(TEXT("tile_%s_%lld"), *Geo.Key,
			static_cast<long long>(Poi.Id));
		// Snapshot Android: un uovo gia' raccolto non torna in scena.
		if (Eggs->IsEggCollected(Egg.Id)) continue;
		// Conta anche gli ID gia' registrati: il limite e' per POI candidati,
		// non soltanto per gli AddEgg riusciti in questo caricamento.
		++Spawned;
		Egg.Label = Poi.Name.IsEmpty()
			? FString::Printf(TEXT("Uovo del POI %s"), *Poi.Type) : Poi.Name;
		Egg.Place = Poi.Name.IsEmpty()
			? FString::Printf(TEXT("%s→%s"), *Geo.Key, *Poi.Type)
			: FString::Printf(TEXT("%s→%s (%s)"), *Geo.Key, *Poi.Type, *Poi.Name);
		Egg.Rarity = RarityForPoi(Poi.Type);
		Egg.Lat = Poi.Lat;
		Egg.Lng = Poi.Lng;

		if (!Eggs->AddEgg(Egg)) continue; // idempotente: era gia' presente.
		EggsRegisteredThisBatch++;

		if (World == nullptr) continue;
		const double EggZ = GetElevationAt(Poi.Lat, Poi.Lng) * 100.0 + 100.0;
		FVector Local = HuntixGeo::ToLocalUE(Poi.Lat, Poi.Lng, RefLat, RefLng, EggZ);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AHuntixEggActor* Actor = World->SpawnActor<AHuntixEggActor>(
			AHuntixEggActor::StaticClass(), Local, FRotator::ZeroRotator, Params);
		if (Actor != nullptr)
		{
			Actor->Configure(Egg.Id, Egg.Label, Egg.Place, Egg.Rarity);
		}
	}
}

void UHuntixTileSubsystem::ReportProgress(const FString& Phase,
	int32 Percent, const FString& Section)
{
	TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("phase"), Phase);
	Json->SetNumberField(TEXT("percent"), Percent);
	Json->SetNumberField(TEXT("bytes"), static_cast<double>(TotalBytes));
	Json->SetStringField(TEXT("section"), Section);
	FHuntixAndroidBridge::SendToAndroid(TEXT("CityProgress"), TileToJsonString(Json));
}

void UHuntixTileSubsystem::SendPlayerPosition(double Lat, double Lng)
{
	TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("lat"), FString::Printf(TEXT("%.6f"), Lat));
	Json->SetStringField(TEXT("lng"), FString::Printf(TEXT("%.6f"), Lng));
	FHuntixAndroidBridge::SendToAndroid(TEXT("PlayerPosition"), TileToJsonString(Json));
}

void UHuntixTileSubsystem::NotifyPlayerMoved(const FVector& WorldLocation)
{
	UWorld* World = FindGameWorld();
	const double Now = World != nullptr ? World->GetTimeSeconds() : 0.0;
	const bool bMovedFar =
		FVector::DistSquared(WorldLocation, LastPlayerReportLocation) >
		(1500.f * 1500.f);
	if (!bMovedFar && (Now - LastPlayerReportTime) < 3.0) return;

	// Il mondo Unreal e' in cm con X=est e Y=nord; ToGeo si aspetta metri.
	double Lat = RefLat;
	double Lng = RefLng;
	HuntixGeo::ToGeo(WorldLocation / 100.0, RefLat, RefLng, Lat, Lng);

	LastPlayerReportTime = Now;
	LastPlayerReportLocation = WorldLocation;
	SendPlayerPosition(Lat, Lng);
}

void UHuntixTileSubsystem::HandleAndroidEvent(const FString& Event, const FString& Json)
{
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Tile] HandleAndroidEvent: %s"), *Event));
	TSharedPtr<FJsonObject> Object = TileFromJsonString(Json);
	if (!Object.IsValid()) return;

	if (Event == TEXT("setMode") || Event == TEXT("SetMode"))
	{
		// Spawn scelto in MiCitta' e cache dir arrivano dentro setMode quando
		// l'app usa il vecchio percorso (BridgeActivity); GameActivity li manda
		// anche come eventi dedicati, quindi qui e' solo un fallback.
		double Lat = 0.0;
		double Lng = 0.0;
		if (!bGeoOriginInitialized &&
			TileReadNumberOrString(Object, TEXT("spawnLat"), Lat) &&
			TileReadNumberOrString(Object, TEXT("spawnLng"), Lng) &&
			FMath::Abs(Lat) > 0.001 && FMath::Abs(Lng) > 0.001)
		{
			// Fallback legacy: dopo GeoOrigin l'origine non viene piu' cambiata
			// da un semplice cambio di modalita' o da un nuovo setMode.
			SetGeoOrigin(Lat, Lng);
		}
		FString Dir;
		if (Object->TryGetStringField(TEXT("tileCacheDir"), Dir) && !Dir.IsEmpty())
		{
			SetCacheDirectory(Dir);
		}
		bool bFirst = false;
		if (Object->TryGetBoolField(TEXT("firstGame"), bFirst))
		{
			bFirstGame = bFirst;
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Tile] firstGame=%d"), bFirstGame ? 1 : 0));
		}
		return;
	}

	if (Event == TEXT("GeoOrigin"))
	{
		double Lat = 0.0;
		double Lng = 0.0;
		if (TileReadNumberOrString(Object, TEXT("lat"), Lat) &&
			TileReadNumberOrString(Object, TEXT("lng"), Lng))
		{
			SetGeoOrigin(Lat, Lng);
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Tile] GeoOrigin %.6f,%.6f"), Lat, Lng));
		}
		return;
	}

	if (Event == TEXT("TileCacheDir") || Event == TEXT("TileCacheDirectory"))
	{
		FString Path;
		if (Object->TryGetStringField(TEXT("path"), Path) ||
			Object->TryGetStringField(TEXT("dir"), Path))
		{
			SetCacheDirectory(Path);
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Tile] TileCacheDir %s"), *Path));
		}
		return;
	}

	if (Event == TEXT("PlayerPosition"))
	{
		double Lat = 0.0;
		double Lng = 0.0;
		if (TileReadNumberOrString(Object, TEXT("lat"), Lat) &&
			TileReadNumberOrString(Object, TEXT("lng"), Lng))
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Tile] PlayerPosition -> LoadArea %.6f,%.6f"), Lat, Lng));
			LoadArea(Lat, Lng, 1);
		}
		else
		{
			FHuntixAndroidBridge::Diag(
				TEXT("[Tile] PlayerPosition senza lat/lng validi: LoadArea NON avviato"));
		}
	}
}
