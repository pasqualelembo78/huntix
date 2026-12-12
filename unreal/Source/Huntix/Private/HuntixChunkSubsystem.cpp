#include "HuntixChunkSubsystem.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "HuntixEggActor.h"
#include "HuntixEggSubsystem.h"
#include "HuntixGeo.h"
#include "HuntixTileSubsystem.h"
#include "HuntixWorldBuilder.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	constexpr int32 BuildRing = 3;
	constexpr int32 UnloadRing = 4;

	FString ChunkToJsonString(const TSharedPtr<FJsonObject>& Object)
	{
		FString Out;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Object.ToSharedRef(), Writer);
		return Out;
	}

	TSharedPtr<FJsonObject> ChunkFromJsonString(const FString& Json)
	{
		TSharedPtr<FJsonObject> Object;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, Object)) return nullptr;
		return Object;
	}

	EHuntixRarity RarityForChunk(int32 Pois)
	{
		if (Pois >= 6) return EHuntixRarity::Epic;
		if (Pois >= 3) return EHuntixRarity::Rare;
		return EHuntixRarity::Common;
	}

	UWorld* FindChunkGameWorld()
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
}

void UHuntixChunkSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FHuntixAndroidBridge::Diag(TEXT("[Subsystem] HuntixChunkSubsystem::Initialize"));
	UE_LOG(LogHuntix, Log,
		TEXT("Indice chunk Unreal pronto (raggio %d/%d)."), BuildRing, UnloadRing);
}

void UHuntixChunkSubsystem::RebuildFromTiles()
{
	Chunks.Empty();
	EggsRegistered = 0;

	UWorld* World = FindChunkGameWorld();
	UGameInstance* GameInstance = World != nullptr ? World->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr) return;

	auto InfoAt = [this](double Lat, double Lng, const FString& TileKey) -> FHuntixChunkInfo&
	{
		int32 I = 0;
		int32 J = 0;
		HuntixGeo::ChunkIndex(Lat, Lng, I, J);
		FHuntixChunkInfo& Info = Chunks.FindOrAdd(FIntPoint(I, J));
		if (Info.TileKey.IsEmpty())
		{
			Info.I = I;
			Info.J = J;
			Info.TileKey = TileKey;
			HuntixGeo::ChunkCenter(I, J, Info.CenterLat, Info.CenterLng);
		}
		return Info;
	};

	for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
	{
		for (const FHuntixRoadRec& Road : Geo.RoadShapes)
		{
			if (Road.Points.Num() > 0)
			{
				InfoAt(Road.Points[0].Lat, Road.Points[0].Lng, Geo.Key).Roads++;
			}
		}
		for (const FHuntixBuildingRec& Building : Geo.BuildingShapes)
		{
			InfoAt(Building.Center.Lat, Building.Center.Lng, Geo.Key).Buildings++;
		}
		for (const FHuntixTilePoi& Poi : Geo.Pois)
		{
			InfoAt(Poi.Lat, Poi.Lng, Geo.Key).Pois++;
		}
		for (const FHuntixGeoPoint& Tree : Geo.Trees)
		{
			InfoAt(Tree.Lat, Tree.Lng, Geo.Key).Trees++;
		}
	}

	UHuntixEggSubsystem* Eggs = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixEggSubsystem>() : nullptr;
	if (Eggs != nullptr)
	{
		TArray<FHuntixChunkInfo*> Sorted;
		for (TPair<FIntPoint, FHuntixChunkInfo>& Pair : Chunks)
		{
			Sorted.Add(&Pair.Value);
		}
		Sorted.Sort([](const FHuntixChunkInfo& A, const FHuntixChunkInfo& B)
		{
			if (A.Pois != B.Pois) return A.Pois > B.Pois;
			if (A.I != B.I) return A.I < B.I;
			return A.J < B.J;
		});

		for (int32 Index = 0; Index < FMath::Min(8, Sorted.Num()); ++Index)
		{
			FHuntixChunkInfo& Info = *Sorted[Index];
			FHuntixEggRecord Egg;
			Egg.Id = FString::Printf(TEXT("chunk_%d_%d"), Info.I, Info.J);
			Egg.Label = FString::Printf(TEXT("Uovo del quartiere %d,%d"),
				Info.I, Info.J);
			Egg.Place = FString::Printf(TEXT("chunk→%s (%d,%d)"),
				*Info.TileKey, Info.I, Info.J);
			Egg.Rarity = RarityForChunk(Info.Pois);
			Egg.Lat = Info.CenterLat;
			Egg.Lng = Info.CenterLng;

			if (!Eggs->AddEgg(Egg)) continue;
			Info.EggId = Egg.Id;
			EggsRegistered++;

			if (World == nullptr) continue;
			const double EggZ =
				Tiles->GetElevationAt(Egg.Lat, Egg.Lng) * 100.0 + 100.0;
			FVector Local = HuntixGeo::ToLocalUE(Egg.Lat, Egg.Lng,
				Tiles->GetRefLat(), Tiles->GetRefLng(), EggZ);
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

	ReportStats();
	UE_LOG(LogHuntix, Log,
		TEXT("Chunk Unreal indicizzati: %d chunk, %d uova di quartiere."),
		Chunks.Num(), EggsRegistered);
}

void UHuntixChunkSubsystem::ReportStats()
{
	UWorld* World = FindChunkGameWorld();
	UGameInstance* GameInstance = World != nullptr ? World->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;

	int32 BuiltChunks = 0;
	int32 CenterI = 0;
	int32 CenterJ = 0;
	int32 ActiveBuildRadius = BuildRing;
	int32 RetainedChunks = 0;
	bool bWorldBuilt = false;
	if (World != nullptr)
	{
		for (TActorIterator<AHuntixWorldBuilder> It(World); It; ++It)
		{
			if (!It->IsWorldBuilt()) continue;
			bWorldBuilt = true;
			const FIntPoint Center = It->GetStreamCenter();
			CenterI = Center.X;
			CenterJ = Center.Y;
			ActiveBuildRadius = It->GetBuildRadiusChunks();
			RetainedChunks = It->GetRetainedChunkCount();
			for (const TPair<FIntPoint, FHuntixChunkInfo>& Pair : Chunks)
			{
				if (FMath::Abs(Pair.Key.X - CenterI) <= ActiveBuildRadius &&
					FMath::Abs(Pair.Key.Y - CenterJ) <= ActiveBuildRadius)
				{
					++BuiltChunks;
				}
			}
			break;
		}
	}

	TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetNumberField(TEXT("loaded"), Chunks.Num());
	Json->SetNumberField(TEXT("built"), BuiltChunks);
	// Il builder corrente e' sincrono: zero pending/active e' reale solo
	// quando ReportStats viene eseguito sul game thread, fuori dal rebuild.
	Json->SetNumberField(TEXT("pending"), 0);
	Json->SetNumberField(TEXT("activeBuilds"), 0);
	Json->SetNumberField(TEXT("tiles"), Tiles != nullptr ? Tiles->GetLoadedTileCount() : 0);
	Json->SetNumberField(TEXT("maxBuilds"), 1);
	Json->SetNumberField(TEXT("buildRing"), ActiveBuildRadius);
	Json->SetNumberField(TEXT("unloadRing"), UnloadRing);
	Json->SetNumberField(TEXT("centerI"), CenterI);
	Json->SetNumberField(TEXT("centerJ"), CenterJ);
	Json->SetNumberField(TEXT("worldBuilt"), bWorldBuilt ? 1 : 0);
	Json->SetNumberField(TEXT("retainedChunks"), RetainedChunks);
	Json->SetNumberField(TEXT("yieldEveryBuildings"), 0);
	Json->SetNumberField(TEXT("buildBudgetMs"), 0);
	Json->SetNumberField(TEXT("diagnostics"), bDiagnostics ? 1 : 0);
	FHuntixAndroidBridge::SendToAndroid(TEXT("ChunkStreamingStats"), ChunkToJsonString(Json));
}

void UHuntixChunkSubsystem::HandleAndroidEvent(const FString& Event, const FString& Json)
{
	TSharedPtr<FJsonObject> Object = ChunkFromJsonString(Json);
	if (!Object.IsValid()) return;

	if (Event == TEXT("ChunkStreamingConfig"))
	{
		bool bValue = false;
		if (Object->TryGetBoolField(TEXT("diagnostics"), bValue))
		{
			bDiagnostics = bValue;
		}
		ReportStats();
		return;
	}

	if (Event == TEXT("ChunkStatsRequest"))
	{
		ReportStats();
	}
}
