#include "HuntixWorldBuilder.h"

#include "HuntixStarterHouse.h"
#include "HuntixPlaces.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "HuntixGeo.h"
#include "HuntixPlaces.h"
#include "HuntixTileSubsystem.h"
#include "HuntixTileTypes.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MaterialDomain.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Mantiene l'asfalto nettamente sopra la triangolazione DEM: 5 cm erano insufficienti
	// nei punti in cui l'interpolazione della strada e quella del terreno divergevano,
	// causando z-fighting o tratti coperti dal terreno su Android.
	constexpr float RoadZ = 8.f;

	/**
	 * SAT (separating axis theorem) fra due rettangoli: A e' assi-allineato
	 * (centro CA, semiassi HA), B e' ruotato di YawRad (centro CB, semiassi
	 * HBx/HBy). Tutte le misure in METRI.
	 *
	 * Serve per lo sgombero della villa: il test sul solo centro lasciava
	 * passare i blocchi OSM grandi, il cui cubo di collisione entrava in casa.
	 */
	bool IsPointInsideGeoPolygon(double Lat, double Lng, const TArray<FHuntixGeoPoint>& Polygon)
	{
		bool bInside = false;
		const int32 Count = Polygon.Num();
		if (Count < 3) return false;
		for (int32 I = 0, J = Count - 1; I < Count; J = I++)
		{
			const double Yi = Polygon[I].Lat;
			const double Xi = Polygon[I].Lng;
			const double Yj = Polygon[J].Lat;
			const double Xj = Polygon[J].Lng;
			const bool bCrosses = ((Yi > Lat) != (Yj > Lat)) &&
				(Lng < (Xj - Xi) * (Lat - Yi) / ((Yj - Yi) + 1.0e-12) + Xi);
			if (bCrosses) bInside = !bInside;
		}
		return bInside;
	}

	bool FootprintsOverlap(const FVector2D& CA, const FVector2D& HA,
		const FVector2D& CB, float HBx, float HBy, float YawRad)
	{
		const FVector2D UE(FMath::Cos(YawRad), FMath::Sin(YawRad));
		const FVector2D UN(-FMath::Sin(YawRad), FMath::Cos(YawRad));
		const FVector2D Axes[4] = { FVector2D(1.f, 0.f), FVector2D(0.f, 1.f), UE, UN };
		const FVector2D D = CB - CA;
		for (const FVector2D& Ax : Axes)
		{
			const float RA = HA.X * FMath::Abs(Ax.X) + HA.Y * FMath::Abs(Ax.Y);
			const float RB = HBx * FMath::Abs(FVector2D::DotProduct(Ax, UE))
				+ HBy * FMath::Abs(FVector2D::DotProduct(Ax, UN));
			if (FMath::Abs(FVector2D::DotProduct(D, Ax)) > RA + RB) return false;
		}
		return true;
	}

	/** Hash deterministico dalle coordinate: varieta' stabile tra rebuild. */
	uint32 VegetationHash(double Lat, double Lng)
	{
		const int64 La = static_cast<int64>(FMath::FloorToDouble(Lat * 1.0e6));
		const int64 Ln = static_cast<int64>(FMath::FloorToDouble(Lng * 1.0e6));
		uint32 H = static_cast<uint32>((La * 73856093LL) ^ (Ln * 19349663LL));
		H ^= H >> 16;
		H *= 0x7feb352dU;
		H ^= H >> 15;
		H *= 0x846ca68bU;
		H ^= H >> 16;
		return H;
	}
}

AHuntixWorldBuilder::AHuntixWorldBuilder()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	auto MakeISM = [this](const TCHAR* Name) -> UHierarchicalInstancedStaticMeshComponent*
	{
		UHierarchicalInstancedStaticMeshComponent* ISM =
			CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(Name);
		ISM->SetupAttachment(Root);
		ISM->SetMobility(EComponentMobility::Movable);
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->SetGenerateOverlapEvents(false);
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetCastShadow(false);
		return ISM;
	};

	Terrain = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Terrain"));
	Terrain->SetupAttachment(Root);
	Terrain->SetMobility(EComponentMobility::Movable);
	// Il terreno e' statico: serve solo alle query (sweep del character), non
	// alla simulazione fisica. QueryOnly evita il costo del solver rigido.
	Terrain->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Terrain->SetCollisionObjectType(ECC_WorldStatic);
	Terrain->SetCollisionResponseToAllChannels(ECR_Block);
	Terrain->bUseComplexAsSimpleCollision = true;
	// Collisione sincrona: con async il pawn puo' cadere nel vuoto prima che il cook finisca.
	Terrain->bUseAsyncCooking = false;
	Terrain->SetCastShadow(false);

	Roads = MakeISM(TEXT("Roads"));
	Sidewalks = MakeISM(TEXT("Sidewalks"));
	RoadLines = MakeISM(TEXT("RoadLines"));
	RoadIntersectionsFourWay = MakeISM(TEXT("RoadIntersectionsFourWay"));
	RoadIntersectionsT = MakeISM(TEXT("RoadIntersectionsT"));
	BuildingsSmall = MakeISM(TEXT("BuildingsSmall"));
	BuildingsMedium = MakeISM(TEXT("BuildingsMedium"));
	BuildingsLarge = MakeISM(TEXT("BuildingsLarge"));
	Roofs = MakeISM(TEXT("Roofs"));
	Parks = MakeISM(TEXT("Parks"));
	TreesOak = MakeISM(TEXT("TreesOak"));
	TreesPine = MakeISM(TEXT("TreesPine"));
	TreesOlive = MakeISM(TEXT("TreesOlive"));
	BushesLow = MakeISM(TEXT("BushesLow"));
	BushesDense = MakeISM(TEXT("BushesDense"));
	BushesRound = MakeISM(TEXT("BushesRound"));
	BushesWide = MakeISM(TEXT("BushesWide"));
	GrassDense = MakeISM(TEXT("GrassDense"));
	GrassMedium = MakeISM(TEXT("GrassMedium"));
	GrassSmall = MakeISM(TEXT("GrassSmall"));
	FlowersPink = MakeISM(TEXT("FlowersPink"));
	FlowersYellow = MakeISM(TEXT("FlowersYellow"));
	Ferns01 = MakeISM(TEXT("Ferns01"));
	Ferns02 = MakeISM(TEXT("Ferns02"));
	VehiclesRed = MakeISM(TEXT("VehiclesRed"));
	VehiclesBlue = MakeISM(TEXT("VehiclesBlue"));
	VehiclesUtility = MakeISM(TEXT("VehiclesUtility"));

	// Collisione edifici: volume semplice e nascosto. Il mesh visibile resta
	// senza collisione (i DowntownKit hanno troppi triangoli per la collisione
	// complessa mobile).
	BuildingColliders = MakeISM(TEXT("BuildingColliders"));
	BuildingColliders->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BuildingColliders->SetCollisionObjectType(ECC_WorldStatic);
	BuildingColliders->SetCollisionResponseToAllChannels(ECR_Block);
	BuildingColliders->SetCollisionProfileName(TEXT("BlockAll"));
	BuildingColliders->SetGenerateOverlapEvents(false);
	BuildingColliders->SetHiddenInGame(true);
	BuildingColliders->SetCastShadow(false);

	// Culling per-istanza (HISM): le distanze sono in cm e vengono applicate
	// dal renderer mobile, evitando di disegnare tutta la citta' ogni frame.
	Roads->SetCullDistances(20000, 80000);
	Sidewalks->SetCullDistances(15000, 50000);
	RoadLines->SetCullDistances(15000, 50000);
	RoadIntersectionsFourWay->SetCullDistances(20000, 80000);
	RoadIntersectionsT->SetCullDistances(20000, 80000);
	BuildingsSmall->SetCullDistances(30000, 100000);
	BuildingsMedium->SetCullDistances(30000, 100000);
	BuildingsLarge->SetCullDistances(30000, 120000);
	Roofs->SetCullDistances(30000, 100000);
	Parks->SetCullDistances(15000, 50000);
	TreesOak->SetCullDistances(20000, 70000);
	TreesPine->SetCullDistances(20000, 70000);
	TreesOlive->SetCullDistances(20000, 70000);
	BushesLow->SetCullDistances(15000, 45000);
	BushesDense->SetCullDistances(15000, 45000);
	BushesRound->SetCullDistances(15000, 45000);
	BushesWide->SetCullDistances(15000, 45000);
	GrassDense->SetCullDistances(12000, 35000);
	GrassMedium->SetCullDistances(12000, 35000);
	GrassSmall->SetCullDistances(12000, 35000);
	FlowersPink->SetCullDistances(12000, 35000);
	FlowersYellow->SetCullDistances(12000, 35000);
	Ferns01->SetCullDistances(12000, 35000);
	Ferns02->SetCullDistances(12000, 35000);
	VehiclesRed->SetCullDistances(15000, 60000);
	VehiclesBlue->SetCullDistances(15000, 60000);
	VehiclesUtility->SetCullDistances(15000, 60000);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	// Vegetazione reale importata da OBJ (vedi unreal/Tools/import_vegetation.py).
	// Nessun fallback a coni/cilindri: se una mesh manca resta vuota e il
	// diagnostico [VEG_DIAG] segnala il percorso esatto mancante nell'app log.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> OakMesh(
		TEXT("/Game/Huntix/Vegetation/Meshes/Tree_Oak.Tree_Oak"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PineMesh(
		TEXT("/Game/Huntix/Vegetation/Meshes/Tree_Pine.Tree_Pine"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> OliveMesh(
		TEXT("/Game/Huntix/Vegetation/Meshes/Tree_Olive.Tree_Olive"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BushMesh(
		TEXT("/Game/Huntix/Vegetation/Meshes/Bush_Low.Bush_Low"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BushDenseMesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Bush_Dense.Bush_Dense"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BushRoundMesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Bush_Round.Bush_Round"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BushWideMesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Bush_Wide.Bush_Wide"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GrassDenseMesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Grass_Clump_Dense.Grass_Clump_Dense"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GrassMediumMesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Grass_Clump_Medium.Grass_Clump_Medium"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GrassSmallMesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Grass_Clump_Small.Grass_Clump_Small"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FlowersPinkMesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Wildflower_Pink.Wildflower_Pink"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FlowersYellowMesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Wildflower_Yellow.Wildflower_Yellow"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ferns01Mesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Fern_01.Fern_01"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ferns02Mesh(TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Fern_02.Fern_02"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CarRedMesh(TEXT("/Game/Huntix/Vehicles/Meshes/Huntix_Car_Red.Huntix_Car_Red"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CarBlueMesh(TEXT("/Game/Huntix/Vehicles/Meshes/Huntix_Car_Blue.Huntix_Car_Blue"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CarUtilityMesh(TEXT("/Game/Huntix/Vehicles/Meshes/Huntix_Utility_White.Huntix_Utility_White"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RoadMeshAsset(
		TEXT("/Game/DowntownKit/Meshes/Street_2Lane_noSidewalk.Street_2Lane_noSidewalk"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RoadFourWayAsset(
		TEXT("/Game/DowntownKit/Meshes/Street_4WayIntersection.Street_4WayIntersection"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RoadTAsset(
		TEXT("/Game/DowntownKit/Meshes/Street_TIntersection.Street_TIntersection"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SmallBld(
		TEXT("/Game/DowntownKit/Meshes/Building_Small_1.Building_Small_1"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> MediumBld(
		TEXT("/Game/DowntownKit/Meshes/Building_Medium_2_001.Building_Medium_2_001"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LargeBld(
		TEXT("/Game/DowntownKit/Meshes/Building_Large_2.Building_Large_2"));
	if (CubeMesh.Succeeded())
	{
		Roads->SetStaticMesh(CubeMesh.Object);
		Sidewalks->SetStaticMesh(CubeMesh.Object);
		RoadLines->SetStaticMesh(CubeMesh.Object);
		Roofs->SetStaticMesh(CubeMesh.Object);
		Parks->SetStaticMesh(CubeMesh.Object);
		BuildingColliders->SetStaticMesh(CubeMesh.Object);
	}
	if (RoadMeshAsset.Succeeded())
	{
		Roads->SetStaticMesh(RoadMeshAsset.Object);
	}
	if (RoadFourWayAsset.Succeeded())
	{
		RoadIntersectionsFourWay->SetStaticMesh(RoadFourWayAsset.Object);
	}
	if (RoadTAsset.Succeeded())
	{
		RoadIntersectionsT->SetStaticMesh(RoadTAsset.Object);
	}
	if (OakMesh.Succeeded()) TreesOak->SetStaticMesh(OakMesh.Object);
	if (PineMesh.Succeeded()) TreesPine->SetStaticMesh(PineMesh.Object);
	if (OliveMesh.Succeeded()) TreesOlive->SetStaticMesh(OliveMesh.Object);
	if (BushMesh.Succeeded()) BushesLow->SetStaticMesh(BushMesh.Object);
	if (BushDenseMesh.Succeeded()) BushesDense->SetStaticMesh(BushDenseMesh.Object);
	if (BushRoundMesh.Succeeded()) BushesRound->SetStaticMesh(BushRoundMesh.Object);
	if (BushWideMesh.Succeeded()) BushesWide->SetStaticMesh(BushWideMesh.Object);
	if (GrassDenseMesh.Succeeded()) GrassDense->SetStaticMesh(GrassDenseMesh.Object);
	if (GrassMediumMesh.Succeeded()) GrassMedium->SetStaticMesh(GrassMediumMesh.Object);
	if (GrassSmallMesh.Succeeded()) GrassSmall->SetStaticMesh(GrassSmallMesh.Object);
	if (FlowersPinkMesh.Succeeded()) FlowersPink->SetStaticMesh(FlowersPinkMesh.Object);
	if (FlowersYellowMesh.Succeeded()) FlowersYellow->SetStaticMesh(FlowersYellowMesh.Object);
	if (Ferns01Mesh.Succeeded()) Ferns01->SetStaticMesh(Ferns01Mesh.Object);
	if (Ferns02Mesh.Succeeded()) Ferns02->SetStaticMesh(Ferns02Mesh.Object);
	if (CarRedMesh.Succeeded()) VehiclesRed->SetStaticMesh(CarRedMesh.Object);
	if (CarBlueMesh.Succeeded()) VehiclesBlue->SetStaticMesh(CarBlueMesh.Object);
	if (CarUtilityMesh.Succeeded()) VehiclesUtility->SetStaticMesh(CarUtilityMesh.Object);
	// Edifici reali (porting DowntownKit): fallback su cubo se mesh mancanti.
	UStaticMesh* BSmall = SmallBld.Succeeded() ? SmallBld.Object.Get() : (CubeMesh.Succeeded() ? CubeMesh.Object.Get() : nullptr);
	UStaticMesh* BMedium = MediumBld.Succeeded() ? MediumBld.Object.Get() : (CubeMesh.Succeeded() ? CubeMesh.Object.Get() : nullptr);
	UStaticMesh* BLarge = LargeBld.Succeeded() ? LargeBld.Object.Get() : (CubeMesh.Succeeded() ? CubeMesh.Object.Get() : nullptr);
	if (BSmall) BuildingsSmall->SetStaticMesh(BSmall);
	if (BMedium) BuildingsMedium->SetStaticMesh(BMedium);
	if (BLarge) BuildingsLarge->SetStaticMesh(BLarge);
}

void AHuntixWorldBuilder::BeginPlay()
{
	Super::BeginPlay();
	FHuntixAndroidBridge::Diag(TEXT("[WorldBuilder] BeginPlay"));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[ROAD_DIAG] WorldBuilder BeginPlay actor=%s location=(%.0f,%.0f,%.0f)"),
		*GetName(), GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z));
	SetupMaterials();
	LogVegetationMeshes();
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Strade] begin: mesh=%s materiale=%s collisione=%d"),
		Roads->GetStaticMesh() ? *Roads->GetStaticMesh()->GetPathName() : TEXT("NULL"),
		RoadMaterial ? *RoadMaterial->GetPathName() : TEXT("NULL"),
		Roads->GetCollisionEnabled() != ECollisionEnabled::NoCollision ? 1 : 0));

	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World != nullptr
		? World->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr) return;

	Tiles->OnTilesLoaded.AddUObject(this, &AHuntixWorldBuilder::HandleTilesReady);

	if (World != nullptr)
	{
		World->GetTimerManager().SetTimer(StreamTimer, this,
			&AHuntixWorldBuilder::UpdateStreaming, 0.5f, true, 0.5f);

		// Test headless: sposta il centro di due chunk per verificare
		// caricamento della nuova fascia e scaricamento della vecchia.
		if (FParse::Param(FCommandLine::Get(), TEXT("HuntixStreamingTest")))
		{
			bStreamingSelfTest = true;
			World->GetTimerManager().SetTimer(StreamTestTimer, this,
				&AHuntixWorldBuilder::RunStreamingSelfTest, 1.0f, true, 1.0f);
		}
	}

	BuildIfReady();
}

void AHuntixWorldBuilder::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World != nullptr
		? World->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles != nullptr)
	{
		Tiles->OnTilesLoaded.RemoveAll(this);
	}
	if (World != nullptr)
	{
		World->GetTimerManager().ClearTimer(StreamTimer);
		World->GetTimerManager().ClearTimer(StreamTestTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void AHuntixWorldBuilder::HandleTilesReady()
{
	// Dopo un ricaricamento delle tile riparte dal chunk del giocatore,
	// altrimenti mantiene il centro streaming corrente.
	double Lat = 0.0;
	double Lng = 0.0;
	const bool bHasPlayerGeo = TryGetPlayerGeo(Lat, Lng);
	if (bHasPlayerGeo)
	{
		UGameInstance* GameInstance = GetWorld() != nullptr
			? GetWorld()->GetGameInstance() : nullptr;
		UHuntixTileSubsystem* Tiles = GameInstance != nullptr
			? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
		if (Tiles == nullptr || Tiles->IsTileLoaded(Lat, Lng))
		{
			HuntixGeo::ChunkIndex(Lat, Lng, CenterI, CenterJ);
			bHasCenter = true;
		}
	}
	// Tile ricaricate: anche la mesh del terreno va rigenerata.
	bTerrainDirty = true;
	bVisitSelectionDirty = true;
	{
		UGameInstance* GameInstance = GetWorld() != nullptr ? GetWorld()->GetGameInstance() : nullptr;
		UHuntixTileSubsystem* Tiles = GameInstance != nullptr ? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[WorldBuilder] HandleTilesReady geos=%d playerGeo=%d center=(%d,%d) radius=%d"),
			Tiles != nullptr ? Tiles->GetLoadedGeos().Num() : -1,
			bHasPlayerGeo ? 1 : 0, CenterI, CenterJ, BuildRadiusChunks));
	}
	BuildFromTiles();
}

void AHuntixWorldBuilder::BuildIfReady()
{
	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	const bool bReady = Tiles != nullptr && Tiles->IsAreaReady();
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[WorldBuilder] BuildIfReady ready=%d geos=%d"),
		bReady ? 1 : 0, Tiles != nullptr ? Tiles->GetLoadedGeos().Num() : -1));
	if (bReady)
	{
		BuildFromTiles();
	}
}

void AHuntixWorldBuilder::SetupMaterials()
{
	// Materiali dedicati HUNTIX (cotti con /Game/Huntix/Materials):
	//  - superficie "world aligned" per asfalto/erba/marciapiede, cosi' le
	//    texture non si stirano sulle strade lunghe e sui poligoni grandi;
	//  - colore piatto per veicoli e linee di mezzeria (la vegetazione usa i
	//    materiali dedicati cotti con le mesh, non tinte sostitutive).
	// Se un asset manca (build non cotta) si ricade su BasicShapeMaterial,
	// poi sul materiale di default: il mondo resta visibile, mai nero.
	auto LoadMat = [](const TCHAR* Path) -> UMaterialInterface*
	{
		return LoadObject<UMaterialInterface>(nullptr, Path);
	};
	UMaterialInterface* FlatBase = LoadMat(
		TEXT("/Game/Huntix/Materials/M_HuntixFlat.M_HuntixFlat"));
	UMaterialInterface* RoadBase = LoadMat(
		TEXT("/Game/Huntix/Materials/M_HuntixRoad.M_HuntixRoad"));
	if (RoadBase == nullptr)
	{
		RoadBase = LoadMat(TEXT("/Game/DowntownKit/Materials/M_Asphalt.M_Asphalt"));
	}
	UMaterialInterface* GrassBase = LoadMat(
		TEXT("/Game/Huntix/Materials/M_HuntixGrass.M_HuntixGrass"));
	UMaterialInterface* SidewalkBase = LoadMat(
		TEXT("/Game/Huntix/Materials/M_HuntixSidewalk.M_HuntixSidewalk"));

	UMaterialInterface* SurfaceBase = LoadMat(
		TEXT("/Game/Huntix/Materials/M_HuntixSurface.M_HuntixSurface"));
	UMaterialInterface* Legacy = LoadMat(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (Legacy == nullptr)
	{
		Legacy = LoadMat(TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
	}
	if (FlatBase == nullptr) FlatBase = Legacy;
	if (FlatBase == nullptr) FlatBase = UMaterial::GetDefaultMaterial(MD_Surface);
	if (RoadBase == nullptr) RoadBase = FlatBase;
	if (GrassBase == nullptr) GrassBase = FlatBase;
	if (SidewalkBase == nullptr) SidewalkBase = FlatBase;

#if PLATFORM_ANDROID
	// Su mobile usa materiali progetto (cotti) e evita dipendenze da parametri
	// non garantiti: terreno/parchi/strade/marciapiedi usano i materiali
	// texturizzati dedicati; i colori solidi (alberi/edifici/linee) usano
	// M_HuntixSurface/Flat con piu' nomi parametro per massima compatibilita'.
	const bool bPreferMobileSafeBase = true;
#else
	const bool bPreferMobileSafeBase = false;
#endif
	UMaterialInterface* SafeColorBase = (SurfaceBase != nullptr) ? SurfaceBase : FlatBase;
	if (SafeColorBase == nullptr) SafeColorBase = Legacy;
	if (bPreferMobileSafeBase && SafeColorBase != nullptr)
	{
		FlatBase = SafeColorBase;
	}

	UE_LOG(LogHuntix, Log,
		TEXT("[WorldBuilder] SetupMaterials flat=%s road=%s grass=%s side=%s safe=%s"),
		FlatBase != nullptr ? *FlatBase->GetPathName() : TEXT("NULL"),
		RoadBase != nullptr ? *RoadBase->GetPathName() : TEXT("NULL"),
		GrassBase != nullptr ? *GrassBase->GetPathName() : TEXT("NULL"),
		SidewalkBase != nullptr ? *SidewalkBase->GetPathName() : TEXT("NULL"),
		SafeColorBase != nullptr ? *SafeColorBase->GetPathName() : TEXT("NULL"));

	auto MakeMID = [this](TObjectPtr<UMaterialInstanceDynamic>& Out,
		UMaterialInterface* Parent)
	{
		if (Parent == nullptr) return;
		Out = UMaterialInstanceDynamic::Create(Parent, this);
	};
	auto MakeColor = [&MakeMID](TObjectPtr<UMaterialInstanceDynamic>& Out,
		UMaterialInterface* Parent, const FLinearColor& Color)
	{
		MakeMID(Out, Parent);
		if (Out != nullptr)
		{
			static const FName Names[] = {
				TEXT("Color"), TEXT("BaseColor"), TEXT("Tint"), TEXT("TintColor"),
				TEXT("Albedo"), TEXT("DiffuseColor"), TEXT("Base Color")
			};
			for (const FName& N : Names)
			{
				Out->SetVectorParameterValue(N, Color);
			}
			Out->SetScalarParameterValue(TEXT("Roughness"), 0.85f);
			Out->SetScalarParameterValue(TEXT("Metallic"), 0.0f);
		}
	};

	if (bPreferMobileSafeBase)
	{
		// Strada: tinta piatta scura affidabile per leggibilita' su mobile.
		// Terreno/parchi: verde solido affidabile (M_HuntixGrass su alcuni device
		// mobile non campiona correttamente la texture => erba invisibile/nera).
		// Marciapiede: materiale dedicato con fallback tinta.
		MakeColor(RoadMaterial, SafeColorBase, FLinearColor(0.16f, 0.16f, 0.17f));
		MakeColor(TerrainMaterial, SafeColorBase, FLinearColor(0.22f, 0.55f, 0.18f));
		MakeColor(ParkMaterial, SafeColorBase, FLinearColor(0.18f, 0.48f, 0.15f));
		MakeMID(SidewalkMaterial, SidewalkBase != nullptr ? SidewalkBase : SafeColorBase);
		if (SidewalkMaterial == nullptr) MakeColor(SidewalkMaterial, SafeColorBase, FLinearColor(0.62f, 0.62f, 0.60f));
	}
	else
	{
		MakeMID(RoadMaterial, RoadBase);
		MakeMID(TerrainMaterial, GrassBase);
		MakeMID(ParkMaterial, GrassBase);
		MakeMID(SidewalkMaterial, SidewalkBase);
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Strade] materiali: roadBase=%s roadMID=%d sidewalkMID=%d lineeMID=%d mobileSafe=%d safeBase=%s flatBase=%s"),
		RoadBase != nullptr ? *RoadBase->GetPathName() : TEXT("NULL"),
		RoadMaterial != nullptr ? 1 : 0,
		SidewalkMaterial != nullptr ? 1 : 0,
		LineMaterial != nullptr ? 1 : 0,
		bPreferMobileSafeBase ? 1 : 0,
		SafeColorBase != nullptr ? *SafeColorBase->GetPathName() : TEXT("NULL"),
		FlatBase != nullptr ? *FlatBase->GetPathName() : TEXT("NULL")));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[WORLD_MAT_DIAG] setup terrain=%s park=%s road=%s sidewalk=%s mobile=%d"),
		TerrainMaterial ? *TerrainMaterial->GetPathName() : TEXT("NULL"),
		ParkMaterial ? *ParkMaterial->GetPathName() : TEXT("NULL"),
		RoadMaterial ? *RoadMaterial->GetPathName() : TEXT("NULL"),
		SidewalkMaterial ? *SidewalkMaterial->GetPathName() : TEXT("NULL"),
		bPreferMobileSafeBase ? 1 : 0));
	// Palette variata per edifici OSM (fallback procedurale): evita quartieri "tutti uguali".
	BuildingMaterials.Reset();
	BuildingAccentMaterials.Reset();
	static const FLinearColor WallPalette[] = {
		FLinearColor(0.78f, 0.74f, 0.68f),
		FLinearColor(0.86f, 0.82f, 0.76f),
		FLinearColor(0.70f, 0.66f, 0.62f),
		FLinearColor(0.82f, 0.76f, 0.66f),
		FLinearColor(0.74f, 0.78f, 0.80f),
		FLinearColor(0.88f, 0.84f, 0.80f),
		FLinearColor(0.76f, 0.70f, 0.64f),
		FLinearColor(0.68f, 0.72f, 0.74f),
	};
	static const FLinearColor AccentPalette[] = {
		FLinearColor(0.26f, 0.20f, 0.17f),
		FLinearColor(0.34f, 0.24f, 0.20f),
		FLinearColor(0.22f, 0.28f, 0.34f),
		FLinearColor(0.30f, 0.34f, 0.28f),
	};
	for (const FLinearColor& C : WallPalette)
	{
		TObjectPtr<UMaterialInstanceDynamic> Mat;
		MakeColor(Mat, FlatBase, C);
		if (Mat != nullptr) BuildingMaterials.Add(Mat);
	}
	for (const FLinearColor& C : AccentPalette)
	{
		TObjectPtr<UMaterialInstanceDynamic> Mat;
		MakeColor(Mat, FlatBase, C);
		if (Mat != nullptr) BuildingAccentMaterials.Add(Mat);
	}
	UMaterialInterface* GoldMI = LoadMat(TEXT("/Game/Huntix/Materials/MI_HuntixGold.MI_HuntixGold"));
	MakeColor(BuildingMaterial, FlatBase, FLinearColor(0.78f, 0.74f, 0.68f));
	MakeColor(RoofMaterial, FlatBase, FLinearColor(0.24f, 0.19f, 0.16f));
	if (GoldMI != nullptr) { MakeMID(LineMaterial, GoldMI); }
	else { MakeColor(LineMaterial, FlatBase, FLinearColor(0.90f, 0.78f, 0.18f)); }
	MakeColor(VehicleMaterial, FlatBase, FLinearColor(0.65f, 0.18f, 0.12f));

	if (RoadMaterial != nullptr)
	{
		const int32 RoadMatSlots = Roads->GetStaticMesh() ? Roads->GetStaticMesh()->GetStaticMaterials().Num() : 1;
		for (int32 Slot = 0; Slot < FMath::Max(1, RoadMatSlots); ++Slot)
		{
			Roads->SetMaterial(Slot, RoadMaterial);
			RoadIntersectionsFourWay->SetMaterial(Slot, RoadMaterial);
			RoadIntersectionsT->SetMaterial(Slot, RoadMaterial);
		}
	}
	if (SidewalkMaterial != nullptr) Sidewalks->SetMaterial(0, SidewalkMaterial);
	if (LineMaterial != nullptr) RoadLines->SetMaterial(0, LineMaterial);
	// Edifici: applica materiale colorato (i materiali DowntownKit risultano neri su mobile).
	// Usa palette diverse per dare varieta' ai quartieri.
	{
		UMaterialInterface* WallA = BuildingMaterials.IsValidIndex(0) ? (UMaterialInterface*)BuildingMaterials[0].Get() : (UMaterialInterface*)BuildingMaterial.Get();
		UMaterialInterface* WallB = BuildingMaterials.IsValidIndex(2) ? (UMaterialInterface*)BuildingMaterials[2].Get() : WallA;
		UMaterialInterface* WallC = BuildingMaterials.IsValidIndex(4) ? (UMaterialInterface*)BuildingMaterials[4].Get() : WallA;
		if (WallA) BuildingsSmall->SetMaterial(0, WallA);
		if (WallB) BuildingsMedium->SetMaterial(0, WallB);
		if (WallC) BuildingsLarge->SetMaterial(0, WallC);
	}
	if (RoofMaterial != nullptr) Roofs->SetMaterial(0, RoofMaterial);
	if (ParkMaterial != nullptr) Parks->SetMaterial(0, ParkMaterial);
	// Le auto importate mantengono i materiali dedicati red/blue/white/black/glass;
	// nessun MID blu uniforme sovrascrive i slot del modello statico.
}

TArray<UHierarchicalInstancedStaticMeshComponent*> AHuntixWorldBuilder::VegetationComponents() const
{
	return { TreesOak.Get(), TreesPine.Get(), TreesOlive.Get(), BushesLow.Get() };
}

void AHuntixWorldBuilder::LogVegetationMeshes() const
{
	static const TCHAR* Paths[] = {
		TEXT("/Game/Huntix/Vegetation/Meshes/Tree_Oak.Tree_Oak"),
		TEXT("/Game/Huntix/Vegetation/Meshes/Tree_Pine.Tree_Pine"),
		TEXT("/Game/Huntix/Vegetation/Meshes/Tree_Olive.Tree_Olive"),
		TEXT("/Game/Huntix/Vegetation/Meshes/Bush_Low.Bush_Low")
	};
	static const TCHAR* Names[] = { TEXT("Oak"), TEXT("Pine"), TEXT("Olive"), TEXT("Bush") };
	const TArray<UHierarchicalInstancedStaticMeshComponent*> Veg = VegetationComponents();
	int32 Loaded = 0;
	for (int32 Index = 0; Index < Veg.Num(); ++Index)
	{
		UStaticMesh* Mesh = Veg[Index] != nullptr ? Veg[Index]->GetStaticMesh() : nullptr;
		if (Mesh == nullptr)
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[VEG_DIAG] ERRORE: mesh %s NON CARICATA, atteso %s"),
				Names[Index], Paths[Index]));
			continue;
		}
		++Loaded;
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		const FVector Size = Bounds.BoxExtent * 2.f;
		FString Slots;
		for (const FStaticMaterial& SM : Mesh->GetStaticMaterials())
		{
			const UMaterialInterface* Mat = SM.MaterialInterface;
			Slots += FString::Printf(TEXT("[%s=%s] "),
				*SM.MaterialSlotName.ToString(),
				Mat != nullptr ? *Mat->GetName() : TEXT("NULL"));
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[VEG_DIAG] mesh %s OK path=%s dims=(%.0f,%.0f,%.0f)cm minZ=%.0f materiali=%s"),
			Names[Index], Paths[Index], Size.X, Size.Y, Size.Z,
			Bounds.Origin.Z - Bounds.BoxExtent.Z, *Slots));
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[VEG_DIAG] riepilogo caricamento mesh reali: %d/%d (nessun fallback a coni/cilindri)"),
		Loaded, Veg.Num()));
}

void AHuntixWorldBuilder::ClearInstances()
{
	// Il terreno non dipende dallo streaming dei chunk: viene ricostruito solo
	// quando cambiano le tile (vedi bTerrainDirty in RebuildAround).
	TrafficLanes.Reset();
	TrafficVehicles.Reset();
	ElevationCache.Reset();

	for (TObjectPtr<UTextRenderComponent>& Label : StreetLabels)
	{
		if (Label != nullptr)
		{
			Label->DestroyComponent();
		}
	}
	StreetLabels.Reset();

	UHierarchicalInstancedStaticMeshComponent* Components[] =
		{ Roads.Get(), Sidewalks.Get(), RoadLines.Get(),
		  RoadIntersectionsFourWay.Get(), RoadIntersectionsT.Get(),
		  BuildingsSmall.Get(), BuildingsMedium.Get(), BuildingsLarge.Get(),
		  Roofs.Get(), Parks.Get(),
		  TreesOak.Get(), TreesPine.Get(), TreesOlive.Get(), BushesLow.Get(),
		  BushesDense.Get(), BushesRound.Get(), BushesWide.Get(),
		  GrassDense.Get(), GrassMedium.Get(), GrassSmall.Get(),
		  FlowersPink.Get(), FlowersYellow.Get(), Ferns01.Get(), Ferns02.Get(),
		  VehiclesRed.Get(), VehiclesBlue.Get(), VehiclesUtility.Get(),
		  BuildingColliders.Get() };
	for (UHierarchicalInstancedStaticMeshComponent* ISM : Components)
	{
		if (ISM != nullptr) ISM->ClearInstances();
	}
	BuiltChunks.Reset();
}

FVector AHuntixWorldBuilder::ToLocal(double Lat, double Lng, float Z) const
{
	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	const double RefLat = Tiles != nullptr ? Tiles->GetRefLat() : Lat;
	const double RefLng = Tiles != nullptr ? Tiles->GetRefLng() : Lng;
	return HuntixGeo::ToLocalUE(Lat, Lng, RefLat, RefLng, Z);
}

bool AHuntixWorldBuilder::InBuildRing(int32 I, int32 J) const
{
	return FMath::Abs(I - CenterI) <= BuildRadiusChunks &&
		FMath::Abs(J - CenterJ) <= BuildRadiusChunks;
}

float AHuntixWorldBuilder::BuildingHeight(const FString& Type, int64 Id, int32 Levels, float HeightMeters) const
{
	if (HeightMeters > 0.0f)
	{
		return FMath::Clamp(HeightMeters, 3.f, 200.f);
	}
	if (Levels > 0)
	{
		return FMath::Clamp(static_cast<float>(Levels) * 3.0f, 3.f, 200.f);
	}

	float Base = 9.f;
	if (Type.Contains(TEXT("apartments")) || Type.Contains(TEXT("residential")))
		Base = 22.f;
	else if (Type.Contains(TEXT("commercial")) || Type.Contains(TEXT("retail")))
		Base = 14.f;
	else if (Type.Contains(TEXT("industrial")))
		Base = 11.f;
	else if (Type.Contains(TEXT("church")) || Type.Contains(TEXT("cathedral")))
		Base = 20.f;
	else if (Type.Contains(TEXT("school")) || Type.Contains(TEXT("university")))
		Base = 15.f;
	else if (Type.Contains(TEXT("hospital")))
		Base = 24.f;
	else if (Type.Contains(TEXT("garage")) || Type.Contains(TEXT("garages")))
		Base = 6.f;

	const double Noise = FMath::Frac(
		FMath::Sin(static_cast<double>(Id) * 12.9898) * 43758.5453);
	return Base * static_cast<float>(0.75 + 0.5 * FMath::Abs(Noise));
}

float AHuntixWorldBuilder::RoadWidth(const FString& Highway) const
{
	if (Highway.Contains(TEXT("motorway"))) return 14.f;
	if (Highway.Contains(TEXT("trunk"))) return 12.f;
	if (Highway.Contains(TEXT("primary"))) return 10.f;
	if (Highway.Contains(TEXT("secondary"))) return 8.f;
	if (Highway.Contains(TEXT("tertiary"))) return 7.f;
	if (Highway.Contains(TEXT("residential"))) return 5.f;
	if (Highway.Contains(TEXT("service"))) return 4.f;
	if (Highway.Contains(TEXT("footway")) || Highway.Contains(TEXT("path")))
		return 2.5f;
	return 5.f;
}

bool AHuntixWorldBuilder::IsDrivableRoad(const FString& Highway)
{
	return Highway.Contains(TEXT("motorway")) ||
		Highway.Contains(TEXT("trunk")) ||
		Highway.Contains(TEXT("primary")) ||
		Highway.Contains(TEXT("secondary")) ||
		Highway.Contains(TEXT("tertiary")) ||
		Highway.Contains(TEXT("unclassified")) ||
		Highway.Contains(TEXT("residential")) ||
		Highway.Contains(TEXT("service")) ||
		Highway.Contains(TEXT("living_street"));
}

void AHuntixWorldBuilder::SeedTraffic(TArray<TArray<FVector>>& Lanes)
{
	if (Lanes.Num() == 0) return;

	FRandomStream Random(
		CenterI * 73856093 ^ CenterJ * 19349663);
	for (int32 Index = Lanes.Num() - 1; Index > 0; --Index)
	{
		Lanes.Swap(Index, Random.RandRange(0, Index));
	}

	// Densita' tarata per Mali-G68, con quota dedicata al vicinato dello spawn:
	// le strade residenziali vicine sono brevi (8-160 m), quindi abbassiamo la
	// lunghezza minima e diamo priorita' ai segmenti entro 300 m.
	constexpr int32 MaxVehicles = 160;
	constexpr int32 NearQuota = 100;
	constexpr float NearRadiusCm = 30000.f;
	constexpr float MinLaneLength = 1500.f;

	struct FLaneScore { int32 Index; float Score; };
	TArray<FLaneScore> Ranked;
	for (int32 Index = 0; Index < Lanes.Num(); ++Index)
	{
		const TArray<FVector>& Points = Lanes[Index];
		if (Points.Num() < 2) continue;
		float Length = 0.f;
		float MinDistSq = BIG_NUMBER;
		for (int32 k = 1; k < Points.Num(); ++k)
		{
			Length += FVector::Dist2D(Points[k - 1], Points[k]);
			const float D = FMath::Min(
				FVector2D(Points[k - 1].X, Points[k - 1].Y).SizeSquared(),
				FVector2D(Points[k].X, Points[k].Y).SizeSquared());
			MinDistSq = FMath::Min(MinDistSq, D);
		}
		if (Length < MinLaneLength) continue;
		// Ordine deterministico: distanza dallo spawn con piccolo jitter.
		Ranked.Add({ Index, FMath::Sqrt(MinDistSq) + Random.FRandRange(0.f, 12000.f) });
	}
	Ranked.Sort([](const FLaneScore& A, const FLaneScore& B) { return A.Score < B.Score; });

	int32 NearCount = 0;
	for (const FLaneScore& Entry : Ranked)
	{
		if (TrafficVehicles.Num() >= MaxVehicles) break;
		const TArray<FVector>& LanePoints = Lanes[Entry.Index];
		if (LanePoints.Num() < 2) continue;

		FTrafficLane Lane;
		Lane.Points = LanePoints;
		Lane.Cumulative.Add(0.f);
		for (int32 Index = 1; Index < Lane.Points.Num(); ++Index)
		{
			Lane.Length += FVector::Dist2D(
				Lane.Points[Index - 1], Lane.Points[Index]);
			Lane.Cumulative.Add(Lane.Length);
		}
		if (Lane.Length < MinLaneLength) continue;

		const float LaneMidDist = FVector2D(
			Lane.Points[0].X + Lane.Points.Last().X,
			Lane.Points[0].Y + Lane.Points.Last().Y).Size() * 0.5f;
		const bool bNear = LaneMidDist <= NearRadiusCm;
		// Prima si riempie la quota vicina, poi si completano i percorsi lontani.
		if (NearCount >= NearQuota && bNear) continue;

		const int32 LaneIndex = TrafficLanes.Add(MoveTemp(Lane));
		const FTrafficLane& Stored = TrafficLanes[LaneIndex];

		int32 VehiclesPerLane = 1;
		if (bNear) VehiclesPerLane = 2;
		else if (Stored.Length > 20000.f) VehiclesPerLane = 2;
		if (Stored.Length > 50000.f) VehiclesPerLane = 3;

		for (int32 Slot = 0; Slot < VehiclesPerLane; ++Slot)
		{
			if (TrafficVehicles.Num() >= MaxVehicles) break;

			FTrafficVehicle Vehicle;
			Vehicle.LaneIndex = LaneIndex;
			Vehicle.Distance = Random.FRandRange(0.f, Stored.Length);
			Vehicle.Speed = Random.FRandRange(700.f, 1600.f);
			Vehicle.Direction = Random.RandRange(0, 1) == 0 ? 1 : -1;
			Vehicle.Variant = Random.RandRange(0, 2);
			UHierarchicalInstancedStaticMeshComponent* CarComponent =
				Vehicle.Variant == 0 ? VehiclesRed.Get() :
				(Vehicle.Variant == 1 ? VehiclesBlue.Get() : VehiclesUtility.Get());
			Vehicle.InstanceIndex = CarComponent != nullptr
				? CarComponent->AddInstance(TrafficTransform(Vehicle)) : INDEX_NONE;
			TrafficVehicles.Add(Vehicle);
			if (bNear) ++NearCount;
		}
	}

	int32 Vicino100 = 0;
	int32 Vicino250 = 0;
	float PiuVicinoM = BIG_NUMBER;
	for (const FTrafficVehicle& V : TrafficVehicles)
	{
		const FTransform T = TrafficTransform(V);
		const float D = FVector2D(T.GetLocation().X, T.GetLocation().Y).Size() / 100.f;
		if (D <= 100.f) ++Vicino100;
		if (D <= 250.f) ++Vicino250;
		PiuVicinoM = FMath::Min(PiuVicinoM, D);
	}
	UE_LOG(LogHuntix, Log,
		TEXT("Traffico Unreal: %d veicoli su %d percorsi."),
		TrafficVehicles.Num(), TrafficLanes.Num());
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Traffic] veicoli=%d percorsi=%d vicino100m=%d vicino250m=%d piuVicino=%.1fm"),
		TrafficVehicles.Num(), TrafficLanes.Num(), Vicino100, Vicino250,
		PiuVicinoM < BIG_NUMBER ? PiuVicinoM : -1.f));
}

FTransform AHuntixWorldBuilder::TrafficTransform(
	const FTrafficVehicle& Vehicle) const
{
	if (!TrafficLanes.IsValidIndex(Vehicle.LaneIndex)) return FTransform::Identity;

	const FTrafficLane& Lane = TrafficLanes[Vehicle.LaneIndex];
	if (Lane.Points.Num() < 2 || Lane.Cumulative.Num() != Lane.Points.Num())
	{
		return FTransform::Identity;
	}

	const float Distance = FMath::Clamp(Vehicle.Distance, 0.f, Lane.Length);
	int32 Segment = 0;
	while (Segment + 2 < Lane.Cumulative.Num() &&
		Lane.Cumulative[Segment + 1] < Distance)
	{
		++Segment;
	}

	const float SegmentStart = Lane.Cumulative[Segment];
	const float SegmentLength = Lane.Cumulative[Segment + 1] - SegmentStart;
	const float Alpha = SegmentLength > KINDA_SMALL_NUMBER
		? (Distance - SegmentStart) / SegmentLength : 0.f;
	FVector Point = FMath::Lerp(
		Lane.Points[Segment], Lane.Points[Segment + 1], Alpha);
	FVector Direction = Lane.Points[Segment + 1] - Lane.Points[Segment];
	if (Vehicle.Direction < 0) Direction = -Direction;
	Direction.Z = 0.f;
	const float Yaw = FMath::RadiansToDegrees(
		FMath::Atan2(Direction.Y, Direction.X));
	Point.Z += 2.f; // pivot alla base, mesh reale circa 1.29 m per 4.12 m

	return FTransform(FRotator(0.f, Yaw - 90.f, 0.f), Point,
		FVector(1.f));
}

void AHuntixWorldBuilder::UpdateTraffic(float DeltaSeconds)
{
	if (TrafficVehicles.Num() == 0) return;

	// 5 Hz: la simulazione resta fluida ma il costo CPU scende di 4x.
	constexpr float UpdateInterval = 0.2f;
	constexpr float FarDistanceCm = 25000.f; // 250 m
	constexpr float FarDistanceSq = FarDistanceCm * FarDistanceCm;

	TrafficAccumulator += FMath::Min(DeltaSeconds, 0.5f);
	if (TrafficAccumulator < UpdateInterval) return;
	const float Step = TrafficAccumulator;
	TrafficAccumulator = 0.f;

	FVector PlayerLocation = FVector::ZeroVector;
	bool bHasPlayer = false;
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* Controller = World->GetFirstPlayerController())
		{
			if (APawn* Pawn = Controller->GetPawn())
			{
				PlayerLocation = Pawn->GetActorLocation();
				bHasPlayer = true;
			}
		}
	}

	for (FTrafficVehicle& Vehicle : TrafficVehicles)
	{
		if (!TrafficLanes.IsValidIndex(Vehicle.LaneIndex)) continue;
		const FTrafficLane& Lane = TrafficLanes[Vehicle.LaneIndex];

		Vehicle.Distance += Vehicle.Direction * Vehicle.Speed * Step;
		if (Vehicle.Distance >= Lane.Length)
		{
			Vehicle.Distance = Lane.Length;
			Vehicle.Direction = -1;
		}
		else if (Vehicle.Distance <= 0.f)
		{
			Vehicle.Distance = 0.f;
			Vehicle.Direction = 1;
		}

		const FTransform Transform = TrafficTransform(Vehicle);
		// I veicoli lontani sono gia' cullati dall'HISM: inutile aggiornarli.
		if (bHasPlayer &&
			FVector::DistSquared2D(Transform.GetLocation(), PlayerLocation) > FarDistanceSq)
		{
			continue;
		}

		UHierarchicalInstancedStaticMeshComponent* CarComponent =
			Vehicle.Variant == 0 ? VehiclesRed.Get() :
			(Vehicle.Variant == 1 ? VehiclesBlue.Get() : VehiclesUtility.Get());
		if (CarComponent != nullptr)
		{
			CarComponent->UpdateInstanceTransform(Vehicle.InstanceIndex,
				Transform, true, false, true);
		}
	}
}

uint32 AHuntixWorldBuilder::HashPropertySeed(const FString& S)
{
	// FNV-1a 32-bit (deterministico)
	uint32 H = 2166136261u;
	for (TCHAR C : S)
	{
		H ^= static_cast<uint32>(C);
		H *= 16777619u;
	}
	return H;
}

void AHuntixWorldBuilder::RefreshVisitPropertySelection()
{
	VisitProperties.Reset();
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GI ? GI->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr) return;

	struct FCand
	{
		FString Id;
		double Lat = 0.0;
		double Lng = 0.0;
		float Yaw = 0.0f;
		float AreaM2 = 0.0f;
	};
	TArray<FCand> Cands;

	for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
	{
		for (const FHuntixBuildingRec& B : Geo.BuildingShapes)
		{
			if (B.Outline.Num() < 3) continue;
			const double Lat = B.Center.Lat != 0.0 ? B.Center.Lat : 0.0;
			const double Lng = B.Center.Lng != 0.0 ? B.Center.Lng : 0.0;
			if (Lat == 0.0 && Lng == 0.0) continue;
			const float W = FMath::Max(B.Width, 0.0f);
			const float D = FMath::Max(B.Depth, 0.0f);
			const float Area = W * D;
			if (Area < 60.0f || Area > 1200.0f) continue;
			FCand C;
			C.Id = FString::Printf(TEXT("osm:%lld"), static_cast<long long>(B.Id));
			C.Lat = Lat;
			C.Lng = Lng;
			C.Yaw = B.Rotation;
			C.AreaM2 = Area;
			Cands.Add(MoveTemp(C));
		}
	}

	Cands.Sort([](const FCand& A, const FCand& B)
	{
		if (A.Id != B.Id) return A.Id < B.Id;
		if (A.Lat != B.Lat) return A.Lat < B.Lat;
		return A.Lng < B.Lng;
	});

	const double MinDistM = 550.0;
	const double CosRef = FMath::Cos(FMath::DegreesToRadians(Tiles->GetRefLat()));
	auto DistM = [CosRef](double Lat1, double Lng1, double Lat2, double Lng2) -> double
	{
		const double Dx = (Lng2 - Lng1) * HuntixGeo::MetersPerDegLonBase * CosRef;
		const double Dy = (Lat2 - Lat1) * HuntixGeo::MetersPerDegLat;
		return FMath::Sqrt(Dx * Dx + Dy * Dy);
	};

	TArray<FCand> Picked;
	Picked.Reserve(128);
	for (const FCand& C : Cands)
	{
		bool bTooClose = false;
		for (const FCand& P : Picked)
		{
			if (DistM(C.Lat, C.Lng, P.Lat, P.Lng) < MinDistM)
			{
				bTooClose = true;
				break;
			}
		}
		if (bTooClose) continue;
		// Evita starter/landmark/ref.
		const double dRefM = DistM(C.Lat, C.Lng, Tiles->GetRefLat(), Tiles->GetRefLng());
		const double dLandM = DistM(C.Lat, C.Lng, HuntixPlaces::LandmarkLat, HuntixPlaces::LandmarkLng);
		if (dRefM < 120.0 || dLandM < 150.0) continue;
		Picked.Add(C);
		if (Picked.Num() >= 200) break;
	}

	for (const FCand& P : Picked)
	{
		const uint32 Seed = HashPropertySeed(P.Id);
		FVisitProperty V;
		V.Id = P.Id;
		V.Lat = P.Lat;
		V.Lng = P.Lng;
		V.Yaw = P.Yaw;
		V.Seed = Seed;
		V.Floors = 1 + static_cast<int32>(Seed % 3);
		V.bHasBasement = ((Seed / 7u) % 4u) == 0u;
		V.bHasTerrace = ((Seed / 11u) % 3u) != 0u;
		V.bHasGarage = ((Seed / 13u) % 3u) == 0u;
		V.bHasSecondEntrance = ((Seed / 17u) % 4u) == 0u;
		V.LivingRooms = ((Seed / 19u) % 2u) == 0u ? 2 : 1;
		VisitProperties.Add(MoveTemp(V));
	}

	bVisitSelectionDirty = false;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Property] selezione deterministica: candidates=%d selected=%d (minDist=%.0fm)"),
		Cands.Num(), VisitProperties.Num(), MinDistM));
}

void AHuntixWorldBuilder::UpdateVisitProperties()
{
	UWorld* World = GetWorld();
	if (World == nullptr) return;
	UGameInstance* GI = World->GetGameInstance();
	UHuntixTileSubsystem* Tiles = GI ? GI->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr || Tiles->GetLoadedTileCount() == 0) return;

	if (bVisitSelectionDirty || VisitProperties.Num() == 0)
	{
		RefreshVisitPropertySelection();
	}

	double PlayerLat = Tiles->GetRefLat();
	double PlayerLng = Tiles->GetRefLng();
	TryGetPlayerGeo(PlayerLat, PlayerLng);
	const double CosRef = FMath::Cos(FMath::DegreesToRadians(Tiles->GetRefLat()));
	auto DistM2 = [CosRef](double Lat1, double Lng1, double Lat2, double Lng2) -> double
	{
		const double Dx = (Lng2 - Lng1) * HuntixGeo::MetersPerDegLonBase * CosRef;
		const double Dy = (Lat2 - Lat1) * HuntixGeo::MetersPerDegLat;
		return Dx * Dx + Dy * Dy;
	};

	const double SpawnRadiusM = 650.0;
	const double DespawnRadiusM = 800.0;
	const double SpawnRadiusM2 = SpawnRadiusM * SpawnRadiusM;
	const double DespawnRadiusM2 = DespawnRadiusM * DespawnRadiusM;

	for (auto It = SpawnedVisitHouses.CreateIterator(); It; ++It)
	{
		const FString Key = It.Key();
		AHuntixStarterHouse* House = It.Value().Get();
		const FVisitProperty* Prop = VisitProperties.FindByPredicate([&](const FVisitProperty& P){ return P.Id == Key; });
		const bool bFar = (Prop == nullptr) || (DistM2(PlayerLat, PlayerLng, Prop->Lat, Prop->Lng) > DespawnRadiusM2);
		if (bFar)
		{
			if (House != nullptr && !House->IsActorBeingDestroyed())
			{
				House->Destroy();
			}
			It.RemoveCurrent();
		}
	}

	int32 SpawnedNow = 0;
	for (const FVisitProperty& P : VisitProperties)
	{
		if (SpawnedVisitHouses.Contains(P.Id)) continue;
		if (DistM2(PlayerLat, PlayerLng, P.Lat, P.Lng) > SpawnRadiusM2) continue;
		if (SpawnedVisitHouses.Num() >= 12) break;

		// Quota DEM max sul footprint (come starter house) per evitare interramento su pendenze.
		double GroundZ = -1.0e9;
		const double HalfX = 12.0;
		const double HalfY = 8.0;
		const double Off[3] = { -1.0, 0.0, 1.0 };
		for (int32 oi = 0; oi < 3; ++oi)
		{
			for (int32 oj = 0; oj < 3; ++oj)
			{
				double SLat = P.Lat;
				double SLng = P.Lng;
				HuntixGeo::ToGeo(FVector(Off[oi] * HalfX, Off[oj] * HalfY, 0.0), P.Lat, P.Lng, SLat, SLng);
				GroundZ = FMath::Max(GroundZ, Tiles->GetElevationAt(SLat, SLng) * 100.0);
			}
		}
		GroundZ += 20.0;
		const FVector Loc = ToLocal(P.Lat, P.Lng, static_cast<float>(GroundZ));
		FTransform Xf(FRotator(0.0f, P.Yaw, 0.0f), Loc);
		AHuntixStarterHouse* House = World->SpawnActorDeferred<AHuntixStarterHouse>(
			AHuntixStarterHouse::StaticClass(), Xf, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (House == nullptr) continue;
		// Variante deterministica: mix di kit esistenti (tutti fisici/entrabili).
		EHuntixHouseKit Kit = EHuntixHouseKit::CozyHome;
		const uint32 K = P.Seed % 4u;
		if (K == 1u) Kit = EHuntixHouseKit::Quaternius;
		else if (K == 2u) Kit = EHuntixHouseKit::Kenney;
		else if (K == 3u) Kit = EHuntixHouseKit::Loafbrr;
		const TCHAR* KitName = TEXT("Villa");
		if (Kit == EHuntixHouseKit::Quaternius) KitName = TEXT("Casa");
		else if (Kit == EHuntixHouseKit::Kenney) KitName = TEXT("CasaK");
		else if (Kit == EHuntixHouseKit::Loafbrr) KitName = TEXT("CasaL");
		House->SetHouseKit(Kit, FString::Printf(TEXT("%s #%u"), KitName, (P.Seed % 1000u)));
		House->SetStarterHome(false);
		AHuntixStarterHouse::FHouseVariantConfig Cfg;
		Cfg.Floors = P.Floors;
		Cfg.bHasBasement = P.bHasBasement;
		Cfg.bHasTerrace = P.bHasTerrace;
		Cfg.bHasGarage = P.bHasGarage;
		Cfg.bHasSecondEntrance = P.bHasSecondEntrance;
		Cfg.LivingRooms = P.LivingRooms;
		Cfg.Seed = static_cast<int32>(P.Seed);
		House->SetVariantConfig(Cfg);
		House->FinishSpawning(Xf);
		SpawnedVisitHouses.Add(P.Id, House);
		++SpawnedNow;
	}

	if (SpawnedNow > 0)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Property] spawn visitabili: +%d active=%d (radius %.0fm)"),
			SpawnedNow, SpawnedVisitHouses.Num(), SpawnRadiusM));
	}
}

void AHuntixWorldBuilder::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateTraffic(DeltaSeconds);

	VisitPropertyRefreshAccum += DeltaSeconds;
	if (VisitPropertyRefreshAccum >= 2.0f)
	{
		VisitPropertyRefreshAccum = 0.0f;
		UpdateVisitProperties();
	}
}

void AHuntixWorldBuilder::BuildFromTiles()
{
	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr || Tiles->GetLoadedTileCount() == 0)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Strade] BuildFromTiles SALTATO: tiles=%d geos=%d (nessuna tile caricata)"),
			Tiles != nullptr ? Tiles->GetLoadedTileCount() : -1,
			Tiles != nullptr ? Tiles->GetLoadedGeos().Num() : -1));
		return;
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Strade] BuildFromTiles tiles=%d geos=%d bHasCenter=%d"),
		Tiles->GetLoadedTileCount(), Tiles->GetLoadedGeos().Num(),
		bHasCenter ? 1 : 0));

	if (!bHasCenter)
	{
		double Lat = Tiles->GetRefLat();
		double Lng = Tiles->GetRefLng();
		TryGetPlayerGeo(Lat, Lng);
		HuntixGeo::ChunkIndex(Lat, Lng, CenterI, CenterJ);
		bHasCenter = true;
	}

	RebuildAround(CenterI, CenterJ);
}

float AHuntixWorldBuilder::ElevationAt(double Lat, double Lng) const
{
	const FString CacheKey = FString::Printf(TEXT("%.5f|%.5f"), Lat, Lng);
	if (const float* Cached = ElevationCache.Find(CacheKey))
	{
		return *Cached;
	}

	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	const UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	const float Elevation = Tiles != nullptr
		? static_cast<float>(Tiles->GetElevationAt(Lat, Lng)) : 0.f;
	const_cast<AHuntixWorldBuilder*>(this)->ElevationCache.Add(CacheKey, Elevation);
	return Elevation;
}

bool AHuntixWorldBuilder::BuildTerrainSection(const FHuntixTileGeo& Geo,
	int32 SectionIndex)
{
	if (Geo.LatMax <= Geo.LatMin || Geo.LngMax <= Geo.LngMin)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[WorldBuilder] terreno SKIP key=%s bbox invalida"), *Geo.Key));
		return false;
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[WorldBuilder] terreno section=%d key=%s ele=%d rows=%d cols=%d"),
		SectionIndex, *Geo.Key, Geo.bHasElevation ? 1 : 0, Geo.EleRows, Geo.EleCols));

	int32 Rows = Geo.EleRows;
	int32 Cols = Geo.EleCols;
	const bool bHasGrid = Rows >= 2 && Cols >= 2 &&
		Geo.Elevation.Num() == Rows * Cols;
	if (!bHasGrid)
	{
		Rows = 2;
		Cols = 2;
	}

	const int32 VertexCount = Rows * Cols;
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	Vertices.SetNumUninitialized(VertexCount);
	Normals.SetNumUninitialized(VertexCount);
	UVs.SetNumUninitialized(VertexCount);

	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const double Alpha = Rows > 1
			? static_cast<double>(Row) / static_cast<double>(Rows - 1) : 0.0;
		const double Lat = FMath::Lerp(Geo.LatMin, Geo.LatMax, Alpha);
		for (int32 Col = 0; Col < Cols; ++Col)
		{
			const double Beta = Cols > 1
				? static_cast<double>(Col) / static_cast<double>(Cols - 1) : 0.0;
			const double Lng = FMath::Lerp(Geo.LngMin, Geo.LngMax, Beta);
			const double Elevation = bHasGrid
				? Geo.ElevationAt(Lat, Lng) : 0.0;
			const int32 Index = Row * Cols + Col;
			Vertices[Index] = ToLocal(Lat, Lng,
				static_cast<float>(Elevation * 100.0));
			UVs[Index] = FVector2D(Beta, Alpha);
		}
	}

	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const int32 RowPrev = FMath::Max(0, Row - 1);
		const int32 RowNext = FMath::Min(Rows - 1, Row + 1);
		for (int32 Col = 0; Col < Cols; ++Col)
		{
			const int32 ColPrev = FMath::Max(0, Col - 1);
			const int32 ColNext = FMath::Min(Cols - 1, Col + 1);
			const FVector DX = Vertices[Row * Cols + ColNext] -
				Vertices[Row * Cols + ColPrev];
			const FVector DY = Vertices[RowNext * Cols + Col] -
				Vertices[RowPrev * Cols + Col];
			FVector Normal = FVector::CrossProduct(DX, DY).GetSafeNormal();
			if (Normal.IsNearlyZero()) Normal = FVector::UpVector;
			Normals[Row * Cols + Col] = Normal;
		}
	}

	TArray<int32> Triangles;
	Triangles.Reserve((Rows - 1) * (Cols - 1) * 6);
	for (int32 Row = 0; Row < Rows - 1; ++Row)
	{
		for (int32 Col = 0; Col < Cols - 1; ++Col)
		{
			const int32 A = Row * Cols + Col;
			const int32 B = A + 1;
			const int32 C = A + Cols;
			const int32 D = C + 1;
			Triangles.Add(A);
			Triangles.Add(B);
			Triangles.Add(C);
			Triangles.Add(B);
			Triangles.Add(D);
			Triangles.Add(C);
		}
	}

	// Colori vertice come fallback robusto: anche se il materiale base manca
	// (es. BasicShapeMaterial non caricato in build cooked) il terreno non resta
	// grigio piatto. Il materiale, se presente, modula ulteriormente il colore.
	TArray<FLinearColor> Colors;
	Colors.Init(FLinearColor(0.20f, 0.26f, 0.16f, 1.0f), Vertices.Num());
	TArray<FProcMeshTangent> Tangents;
	Terrain->CreateMeshSection_LinearColor(SectionIndex, Vertices, Triangles,
		Normals, UVs, Colors, Tangents, true);
	if (TerrainMaterial != nullptr)
	{
		Terrain->SetMaterial(SectionIndex, TerrainMaterial);
	}
	return true;
}

void AHuntixWorldBuilder::RebuildAround(int32 InI, int32 InJ)
{
	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr || Tiles->GetLoadedTileCount() == 0) return;

	// Se il centro non e' cambiato e le tile non sono state ricaricate non
	// c'e' nulla da ricostruire.
	if (bBuilt && !bTerrainDirty && InI == CenterI && InJ == CenterJ)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[WorldBuilder] RebuildAround skip: center=(%d,%d) terrainDirty=0 built=1 geos=%d"),
			InI, InJ, Tiles->GetLoadedGeos().Num()));
		return;
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[WorldBuilder] RebuildAround start: in=(%d,%d) center=(%d,%d) built=%d terrainDirty=%d geos=%d"),
		InI, InJ, CenterI, CenterJ, bBuilt ? 1 : 0, bTerrainDirty ? 1 : 0, Tiles->GetLoadedGeos().Num()));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[ROAD_DIAG] rebuild_enter tiles=%d geos=%d fullRebuildPending=%d radius=%d center=(%d,%d)"),
		Tiles->GetLoadedTileCount(), Tiles->GetLoadedGeos().Num(),
		(!bBuilt || bTerrainDirty) ? 1 : 0, BuildRadiusChunks, InI, InJ));

	const bool bWasBuilt = bBuilt;
	CenterI = InI;
	CenterJ = InJ;
	bHasCenter = true;

	// Spostamento incrementale: le HISM dei chunk gia' renderizzati restano
	// intatte e vengono aggiunte soltanto le nuove celle entrate nell'anello.
	// Il reset completo avviene al cambio batch tile (terrainDirty) oppure
	// quando il set conservato supera due anelli, per mantenere memoria finita.
	const int32 RingSide = BuildRadiusChunks * 2 + 1;
	const int32 MaxRetainedChunks = RingSide * RingSide * 2;
	const bool bFullRebuild = !bWasBuilt || bTerrainDirty ||
		BuiltChunks.Num() >= MaxRetainedChunks;
	if (bFullRebuild)
	{
		ClearInstances();
	}
	else
	{
		// Il traffico e' indipendente dalla geometria statica: conserva le
		// corsie/istanze gia' attive e aggiunge traffico sui nuovi segmenti.
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[WorldBuilder] streaming incrementale: retained=%d center=(%d,%d)"),
			BuiltChunks.Num(), CenterI, CenterJ));
	}

	// Il terreno dipende solo dalle tile caricate, non dal centro streaming:
	// ricucinarlo ad ogni cambio chunk era il costo piu' grosso del rebuild.
	if (bTerrainDirty)
	{
		Terrain->ClearAllMeshSections();
		TerrainSectionCount = 0;
		int32 TerrainSkipped = 0;
		for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
		{
			if (BuildTerrainSection(Geo, TerrainSectionCount)) ++TerrainSectionCount;
			else ++TerrainSkipped;
		}
		bTerrainDirty = false;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[WorldBuilder] Terreno: geos=%d sezioni=%d scartate=%d"),
			Tiles->GetLoadedGeos().Num(), TerrainSectionCount, TerrainSkipped));
	}

	const double RefLat = Tiles->GetRefLat();
	const double RefLng = Tiles->GetRefLng();

	int32 RoadSegments = 0;
	int32 RoadTooShort = 0;
	int32 RoadPointsOutsideRing = 0;
	int32 BuildingCount = 0;
	int32 RoofCount = 0;
	int32 ParkCount = 0;
	int32 TreeCount = 0;
	int32 BushCount = 0;
	int32 BushDenseCount = 0;
	int32 BushRoundCount = 0;
	int32 BushWideCount = 0;
	int32 GrassCount = 0;
	int32 FlowerCount = 0;
	int32 FernCount = 0;
	int32 LandmarkBuildingsSkipped = 0;
	int32 StarterBuildingsSkipped = 0;
	TArray<TArray<FVector>> TrafficCandidates;

	// Vegetazione con mesh reali (nessun cono/cilindro di fallback): i pivot
	// delle mesh importate sono alla base (minZ=0), quindi poggiano su GroundZ.
	const TArray<UHierarchicalInstancedStaticMeshComponent*> Veg = VegetationComponents();
	auto SpawnTree = [&](double Lat, double Lng, int32 Variant, uint32 Hash, bool bAllowBush)
	{
		UHierarchicalInstancedStaticMeshComponent* Target = Veg.IsValidIndex(Variant)
			? Veg[Variant] : nullptr;
		if (Target == nullptr || Target->GetStaticMesh() == nullptr) return;
		const float Scale = 0.85f + static_cast<float>((Hash >> 8) % 41) * 0.01f;
		const float Yaw = static_cast<float>(Hash % 360);
		const float GroundZ = ElevationAt(Lat, Lng) * 100.f;
		Target->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f),
			ToLocal(Lat, Lng, GroundZ + 2.f), FVector(Scale)));
		++TreeCount;

		if (!bAllowBush || BushCount >= 400 ||
			BushesLow == nullptr || BushesLow->GetStaticMesh() == nullptr ||
			((Hash >> 22) % 3 != 0)) return;
		const double Angle = FMath::DegreesToRadians(static_cast<float>((Hash >> 12) % 360));
		const double CosLat = FMath::Max(0.2, FMath::Cos(FMath::DegreesToRadians(Lat)));
		const double BushLat = Lat + (260.0 / HuntixGeo::MetersPerDegLat) * FMath::Sin(Angle);
		const double BushLng = Lng + (260.0 / (HuntixGeo::MetersPerDegLonBase * CosLat)) * FMath::Cos(Angle);
		const float BushGroundZ = ElevationAt(BushLat, BushLng) * 100.f;
		const float BushScale = 0.75f + static_cast<float>((Hash >> 18) % 45) * 0.01f;
		BushesLow->AddInstance(FTransform(
			FRotator(0.f, static_cast<float>((Hash >> 24) % 360), 0.f),
			ToLocal(BushLat, BushLng, BushGroundZ + 2.f), FVector(BushScale)));
		++BushCount;
	};

	auto SpawnNatureDetails = [&](double Lat, double Lng, uint32 Hash)
	{
		const float GroundZ = ElevationAt(Lat, Lng) * 100.f;
		const FVector Location = ToLocal(Lat, Lng, GroundZ + 2.f);
		const float Yaw = static_cast<float>(Hash % 360);

		if ((Hash % 11) == 0)
		{
			UHierarchicalInstancedStaticMeshComponent* Bush =
				(Hash % 3) == 0 ? BushesDense.Get() : ((Hash % 3) == 1 ? BushesRound.Get() : BushesWide.Get());
			if (Bush != nullptr && Bush->GetStaticMesh() != nullptr && Bush->GetInstanceCount() < 180)
			{
				Bush->AddInstance(FTransform(FRotator(0.f,Yaw,0.f), Location,
					FVector(0.75f + static_cast<float>((Hash >> 7) % 31) * 0.01f)));
				if (Bush == BushesDense.Get()) ++BushDenseCount;
				else if (Bush == BushesRound.Get()) ++BushRoundCount;
				else ++BushWideCount;
			}
		}
		if ((Hash % 7) == 0)
		{
			UHierarchicalInstancedStaticMeshComponent* Grass =
				(Hash % 3) == 0 ? GrassDense.Get() : ((Hash % 3) == 1 ? GrassMedium.Get() : GrassSmall.Get());
			if (Grass != nullptr && Grass->GetStaticMesh() != nullptr && GrassCount < 300)
			{
				Grass->AddInstance(FTransform(FRotator(0.f,Yaw,0.f), Location,
					FVector(0.75f + static_cast<float>((Hash >> 5) % 35) * 0.01f)));
				++GrassCount;
			}
		}
		if ((Hash % 13) == 0)
		{
			UHierarchicalInstancedStaticMeshComponent* Flower =
				(Hash % 2) == 0 ? FlowersPink.Get() : FlowersYellow.Get();
			if (Flower != nullptr && Flower->GetStaticMesh() != nullptr && FlowerCount < 180)
			{
				Flower->AddInstance(FTransform(FRotator(0.f,Yaw,0.f), Location,
					FVector(0.85f + static_cast<float>((Hash >> 9) % 21) * 0.01f)));
				++FlowerCount;
			}
		}
		if ((Hash % 17) == 0)
		{
			UHierarchicalInstancedStaticMeshComponent* Fern =
				(Hash % 2) == 0 ? Ferns01.Get() : Ferns02.Get();
			if (Fern != nullptr && Fern->GetStaticMesh() != nullptr && FernCount < 120)
			{
				Fern->AddInstance(FTransform(FRotator(0.f,Yaw,0.f), Location,
					FVector(0.80f + static_cast<float>((Hash >> 11) % 31) * 0.01f)));
				++FernCount;
			}
		}
	};

	// Fotografia dell'input strade: se stradeOSM=0 il problema e' nei dati
	// (PBF/geo), se segmenti=0 con stradeOSM>0 e' nel filtro/anello/geometria.
	{
		int32 RoadShapesTotal = 0;
		int32 RoadPointsTotal = 0;
		for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
		{
			RoadShapesTotal += Geo.RoadShapes.Num();
			for (const FHuntixRoadRec& R : Geo.RoadShapes)
			{
				RoadPointsTotal += R.Points.Num();
			}
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Strade] rebuild start: geos=%d stradeOSM=%d punti=%d raggio=%d "
				"center=(%d,%d) mesh=%s mat=%s"),
			Tiles->GetLoadedGeos().Num(), RoadShapesTotal, RoadPointsTotal,
			BuildRadiusChunks, CenterI, CenterJ,
			Roads->GetStaticMesh() ? *Roads->GetStaticMesh()->GetName() : TEXT("NULL"),
			RoadMaterial ? TEXT("ok") : TEXT("NULL")));
	}

	// Precalcola i nodi OSM con 3+ rami e usa le mesh 3D dedicate di
	// DowntownKit: evita incroci rappresentati da sovrapposizioni di rettangoli.
	TMap<FString, FVector> JunctionLocations;
	TMap<FString, TArray<float>> JunctionDirections;
	TMap<FString, FIntPoint> JunctionChunks;
	auto JunctionKey = [](double Lat, double Lng)
	{
		return FString::Printf(TEXT("%.5f|%.5f"), Lat, Lng);
	};
	auto AddDirection = [](TArray<float>& Directions, float Bearing)
	{
		Bearing = FMath::Fmod(Bearing + 360.f, 360.f);
		for (const float Existing : Directions)
		{
			float Delta = FMath::Abs(FMath::Fmod(Existing - Bearing + 540.f, 360.f) - 180.f);
			if (Delta < 25.f) return;
		}
		Directions.Add(Bearing);
	};
	for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
	{
		for (const FHuntixRoadRec& Road : Geo.RoadShapes)
		{
			if (Road.Points.Num() < 2) continue;
			const FHuntixGeoPoint* Ends[2] = { &Road.Points[0], &Road.Points.Last() };
			const FHuntixGeoPoint* Neighbors[2] = { &Road.Points[1], &Road.Points[Road.Points.Num() - 2] };
			for (int32 EndIndex = 0; EndIndex < 2; ++EndIndex)
			{
				int32 JunctionI = 0;
				int32 JunctionJ = 0;
				HuntixGeo::ChunkIndex(Ends[EndIndex]->Lat, Ends[EndIndex]->Lng,
					JunctionI, JunctionJ);
				if (!InBuildRing(JunctionI, JunctionJ)) continue;
				const FString Key = JunctionKey(Ends[EndIndex]->Lat, Ends[EndIndex]->Lng);
				JunctionLocations.FindOrAdd(Key) =
					ToLocal(Ends[EndIndex]->Lat, Ends[EndIndex]->Lng,
						ElevationAt(Ends[EndIndex]->Lat, Ends[EndIndex]->Lng) * 100.f + RoadZ);
				JunctionChunks.FindOrAdd(Key) = FIntPoint(JunctionI, JunctionJ);
				FVector Delta = ToLocal(Neighbors[EndIndex]->Lat, Neighbors[EndIndex]->Lng, 0.f) -
					ToLocal(Ends[EndIndex]->Lat, Ends[EndIndex]->Lng, 0.f);
				AddDirection(JunctionDirections.FindOrAdd(Key),
					FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X)));
			}
		}
	}
	int32 FourWayIntersections = 0;
	int32 TIntersections = 0;
	for (const TPair<FString, TArray<float>>& Entry : JunctionDirections)
	{
		if (Entry.Value.Num() < 3) continue;
		const FVector* Location = JunctionLocations.Find(Entry.Key);
		if (Location == nullptr) continue;
		const FIntPoint* JunctionChunk = JunctionChunks.Find(Entry.Key);
		if (JunctionChunk != nullptr && !bFullRebuild &&
			BuiltChunks.Contains(*JunctionChunk)) continue;
		const float Width = 10.f;
		UHierarchicalInstancedStaticMeshComponent* Target =
			Entry.Value.Num() >= 4 ? RoadIntersectionsFourWay.Get() : RoadIntersectionsT.Get();
		UStaticMesh* Mesh = Target != nullptr ? Target->GetStaticMesh() : nullptr;
		if (Target == nullptr || Mesh == nullptr) continue;
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		const FVector Extent = Bounds.BoxExtent * 2.f;
		const FVector Scale(
			Extent.X > 1.f ? (Width * 100.f) / Extent.X : 1.f,
			Extent.Y > 1.f ? (Width * 100.f) / Extent.Y : 1.f,
			1.f);
		Target->AddInstance(FTransform(FRotator::ZeroRotator, *Location, Scale));
		if (Target == RoadIntersectionsFourWay.Get()) ++FourWayIntersections;
		else ++TIntersections;
	}

	for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
	{
		for (const FHuntixRoadRec& Road : Geo.RoadShapes)
		{
			const float Width = RoadWidth(Road.Highway);
			const bool bDrivable = IsDrivableRoad(Road.Highway);
			TArray<FVector> Lane;
			// Per il nome strada: teniamo il segmento piu' lungo nel raggio.
			float BestLabelLen = 0.f;
			FVector BestLabelMid = FVector::ZeroVector;
			float BestLabelYaw = 0.f;
			for (int32 Index = 1; Index < Road.Points.Num(); ++Index)
			{
				const FHuntixGeoPoint& P0 = Road.Points[Index - 1];
				const FHuntixGeoPoint& P1 = Road.Points[Index];
				int32 I = 0;
				int32 J = 0;
				HuntixGeo::ChunkIndex((P0.Lat + P1.Lat) * 0.5,
					(P0.Lng + P1.Lng) * 0.5, I, J);
				if (!InBuildRing(I, J))
				{
					++RoadPointsOutsideRing;
					if (bDrivable && Lane.Num() >= 2)
					{
						TrafficCandidates.Add(MoveTemp(Lane));
					}
					Lane.Reset();
					continue;
				}
				// Nei rebuild incrementali mantieni le istanze gia' presenti:
				// il segmento e' posseduto dal chunk del suo punto medio.
				if (!bFullRebuild && BuiltChunks.Contains(FIntPoint(I, J)))
				{
					if (bDrivable && Lane.Num() >= 2)
					{
						TrafficCandidates.Add(MoveTemp(Lane));
					}
					Lane.Reset();
					continue;
				}

				const FVector A = ToLocal(P0.Lat, P0.Lng,
					ElevationAt(P0.Lat, P0.Lng) * 100.f + RoadZ);
				const FVector B = ToLocal(P1.Lat, P1.Lng,
					ElevationAt(P1.Lat, P1.Lng) * 100.f + RoadZ);
				const FVector Delta = B - A;
				const float Length = Delta.Size2D();
				// Overlap minimo fra due istanze consecutive: elimina i micro-gap
				// visibili ai confini degli asset (mesh 6x6 e DEM irregolare).
				const float RoadLength = Length + FMath::Clamp(Width * 100.f * 0.08f, 20.f, 80.f);
				// Le coordinate OSM sono arrotondate a 5 decimali: elimina solo
				// segmenti realmente degeneri, non i normali nodi ravvicinati.
				if (Length < 10.f)
				{
					++RoadTooShort;
					continue;
				}

				// Rendering affidato alla mesh statica DowntownKit tramite HISM:
				// ripristina il percorso mobile usato prima della conversione procedurale.
				const FVector Mid = (A + B) * 0.5f;
				const float Yaw = FMath::RadiansToDegrees(
					FMath::Atan2(Delta.Y, Delta.X)) - 90.f;
				const FRotator SegmentRot(0.f, Yaw, 0.f);
				FVector RoadScale(1.f, 1.f, 1.f);
				float RoadPivotZCompensation = 15.0f;
				if (UStaticMesh* RoadMesh = Roads->GetStaticMesh())
				{
					const FBoxSphereBounds RoadMeshBounds = RoadMesh->GetBounds();
					const FVector RExt = RoadMeshBounds.BoxExtent * 2.f;
					RoadScale.X = RExt.X > 1.f ? (Width * 100.f) / RExt.X : 1.f;
					RoadScale.Y = RExt.Y > 1.f ? RoadLength / RExt.Y : 1.f;
					// Mantieni spessore strada sottile (mesh Kenney può essere spessa).
					const float DesiredThicknessCm = 20.f;
					RoadScale.Z = RExt.Z > 1.f ? (DesiredThicknessCm / RExt.Z) : 1.f;
					// Porta la faccia superiore della mesh a quota Mid.Z (che include RoadZ).
					const float TopLocalZ = RoadMeshBounds.Origin.Z + RoadMeshBounds.BoxExtent.Z;
					RoadPivotZCompensation = -(TopLocalZ * RoadScale.Z);
				}
				// Compensa pivot verticale mesh (Mid include gia' RoadZ).
				// Superficie superiore finale = Elevation + RoadZ.
				const FVector RoadMeshCenter = Mid + FVector(0.f, 0.f, RoadPivotZCompensation);
				const int32 RoadInstanceIndex = Roads->AddInstance(
					FTransform(SegmentRot, RoadMeshCenter, RoadScale));
				++RoadSegments;
				if (RoadSegments == 1)
				{
					const UStaticMesh* RoadMesh = Roads->GetStaticMesh();
					const FBoxSphereBounds RoadMeshBounds = RoadMesh
						? RoadMesh->GetBounds() : FBoxSphereBounds(FVector::ZeroVector, FVector::ZeroVector, 0.f);
					const int32 RoadMeshLODs = RoadMesh ? RoadMesh->GetNumLODs() : 0;
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[ROAD_DIAG] first_segment hw=%s len=%.0f width=%.1f mid=(%.0f,%.0f,%.0f) center=(%.0f,%.0f,%.0f) yaw=%.1f scale=(%.3f,%.3f,%.3f) meshBoundsOrigin=(%.1f,%.1f,%.1f) meshBoundsExtent=(%.1f,%.1f,%.1f) lods=%d instance=%d"),
						*Road.Highway, Length, Width,
						Mid.X, Mid.Y, Mid.Z,
						RoadMeshCenter.X, RoadMeshCenter.Y, RoadMeshCenter.Z,
						Yaw, RoadScale.X, RoadScale.Y, RoadScale.Z,
						RoadMeshBounds.Origin.X, RoadMeshBounds.Origin.Y, RoadMeshBounds.Origin.Z,
						RoadMeshBounds.BoxExtent.X, RoadMeshBounds.BoxExtent.Y, RoadMeshBounds.BoxExtent.Z,
						RoadMeshLODs, RoadInstanceIndex));
				}

				// Marciapiedi: due lastre chiare ai lati della carreggiata.
				// Solo strade carrabili larghe e segmenti non minuscoli, per
				// non riempire la scena di cubi inutili.
				if (bDrivable && Width >= 5.f && Length >= 500.f)
				{
					const float SideOffsetM = Width * 0.5f + 1.25f;
					// Con asse strada locale Y, l'asse X e' quello trasversale.
					const FVector SideAcross(SideOffsetM * 100.f, 0.f, 0.f);
					const FVector SideShift = SegmentRot.RotateVector(SideAcross);
					const FVector SideScale(2.5f, RoadLength * 0.01f, 0.16f);
					Sidewalks->AddInstance(FTransform(SegmentRot,
						Mid + SideShift + FVector(0.f, 0.f, 3.f), SideScale));
					Sidewalks->AddInstance(FTransform(SegmentRot,
						Mid - SideShift + FVector(0.f, 0.f, 3.f), SideScale));
				}

				// Linea di mezzeria: una striscia continua sopra l'asfalto.
				if (bDrivable && Width >= 6.f && Length >= 600.f)
				{
					RoadLines->AddInstance(FTransform(SegmentRot,
						Mid + FVector(0.f, 0.f, 11.5f),
						FVector(0.18f, RoadLength * 0.01f, 0.03f)));
				}

				if (Length > BestLabelLen)
				{
					BestLabelLen = Length;
					BestLabelMid = Mid;
					BestLabelYaw = Yaw;
				}

				if (bDrivable)
				{
					if (Lane.Num() == 0) Lane.Add(A);
					Lane.Add(B);
				}
			}
			if (bDrivable && Lane.Num() >= 2)
			{
				TrafficCandidates.Add(MoveTemp(Lane));
			}

			// Etichetta nome strada (una per strada, sul segmento piu' lungo).
			if (!Road.Name.IsEmpty() && BestLabelLen > 600.f && StreetLabels.Num() < 400)
			{
				UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
				if (Label != nullptr)
				{
					Label->SetupAttachment(Root);
					Label->SetHorizontalAlignment(EHTA_Center);
					Label->SetVerticalAlignment(EVerticalTextAligment::EVRTA_TextCenter);
					Label->SetWorldSize(180.f);
					Label->SetTextRenderColor(FColor(245, 245, 230));
					Label->SetText(FText::FromString(Road.Name));
					// Piatto sopra la strada, orientato come il segmento.
					Label->SetWorldLocation(BestLabelMid + FVector(0.f, 0.f, 40.f));
					Label->SetWorldRotation(FRotator(90.f, BestLabelYaw, 0.f));
					Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Label->SetCastShadow(false);
					Label->RegisterComponent();
					StreetLabels.Add(Label);
				}
			}
		}

		for (const FHuntixBuildingRec& Building : Geo.BuildingShapes)
		{
			if (Building.Outline.Num() < 3) continue;

			double LatMin = Building.Outline[0].Lat;
			double LatMax = LatMin;
			double LngMin = Building.Outline[0].Lng;
			double LngMax = LngMin;
			for (const FHuntixGeoPoint& Point : Building.Outline)
			{
				LatMin = FMath::Min(LatMin, Point.Lat);
				LatMax = FMath::Max(LatMax, Point.Lat);
				LngMin = FMath::Min(LngMin, Point.Lng);
				LngMax = FMath::Max(LngMax, Point.Lng);
			}

			const double Lat = Building.Center.Lat != 0.0
				? Building.Center.Lat : (LatMin + LatMax) * 0.5;
			const double Lng = Building.Center.Lng != 0.0
				? Building.Center.Lng : (LngMin + LngMax) * 0.5;
			int32 I = 0;
			int32 J = 0;
			HuntixGeo::ChunkIndex(Lat, Lng, I, J);
			if (!InBuildRing(I, J)) continue;
			if (!bFullRebuild && BuiltChunks.Contains(FIntPoint(I, J))) continue;

			// Il landmark demo ha la sua stanza 6x6 m: un edificio OSM qui
			// riempirebbe l'interno con un cubo di collisione invisibile e
			// bloccherebbe il pedone. Saltiamo cio' che cade nel raggio libero.
			const FVector LandmarkOffsetM = HuntixGeo::ToLocal(Lat, Lng,
				HuntixPlaces::LandmarkLat, HuntixPlaces::LandmarkLng);
			const double LandmarkDistM = FMath::Sqrt(
				LandmarkOffsetM.X * LandmarkOffsetM.X +
				LandmarkOffsetM.Y * LandmarkOffsetM.Y);
			if (LandmarkDistM < HuntixPlaces::LandmarkClearRadiusM)
			{
				++LandmarkBuildingsSkipped;
				continue;
			}

			const double CosLat = FMath::Cos(FMath::DegreesToRadians(Lat));
			const float BBoxWidth = FMath::Clamp(
				static_cast<float>((LngMax - LngMin) *
					HuntixGeo::MetersPerDegLonBase * CosLat), 4.f, 300.f);
			const float BBoxDepth = FMath::Clamp(
				static_cast<float>((LatMax - LatMin) *
					HuntixGeo::MetersPerDegLat), 4.f, 300.f);
			const float Width = Building.Width > 0.5f
				? FMath::Clamp(Building.Width, 3.f, 300.f) : BBoxWidth;
			const float Depth = Building.Depth > 0.5f
				? FMath::Clamp(Building.Depth, 3.f, 300.f) : BBoxDepth;
			const float Yaw = FMath::Fmod(
				180.f - Building.Rotation + 360.f, 360.f);

			// ── Sgombero per IMPRONTA della villa e del vicinato ────────────
			// Non basta il raggio dal centro: la villa e' 26 x 16 m e i blocchi
			// OSM possono essere 28 x 24 m con il centro a 30-60 m, ma il loro
			// cubo di collisione (nascosto) finisce DENTRO la casa. Era il
			// motivo per cui il pawn "galleggiava" camminando sui tetti degli
			// edifici cittadini invece che sul pavimento della villa.
			const double StarterLat = Tiles->GetRefLat() + 0.00018;
			const double StarterLng = Tiles->GetRefLng() + 0.00018;
			const FVector BldOffsetM = HuntixGeo::ToLocal(Lat, Lng,
				StarterLat, StarterLng);
			const FVector2D BldCenter(static_cast<float>(BldOffsetM.X),
				static_cast<float>(BldOffsetM.Y));
			const float BldYawRad = FMath::DegreesToRadians(Yaw);
			const float PadM = static_cast<float>(
				HuntixPlaces::StarterHouseFootprintPadM);
			bool bClippedByStarter = FootprintsOverlap(
				FVector2D::ZeroVector,
				FVector2D(
					static_cast<float>(HuntixPlaces::StarterHouseHalfWidthM) + PadM,
					static_cast<float>(HuntixPlaces::StarterHouseHalfDepthM) + PadM),
				BldCenter, Width * 0.5f, Depth * 0.5f, BldYawRad);
			if (!bClippedByStarter)
			{
				int32 NeighborCount = 0;
				const HuntixPlaces::FStarterNeighborFootprint* Neighbors =
					HuntixPlaces::StarterNeighborFootprints(NeighborCount);
				for (int32 n = 0; n < NeighborCount && !bClippedByStarter; ++n)
				{
					bClippedByStarter = FootprintsOverlap(
						FVector2D(static_cast<float>(Neighbors[n].OffsetXM),
							static_cast<float>(Neighbors[n].OffsetYM)),
						FVector2D(
							static_cast<float>(Neighbors[n].HalfWidthM) + PadM,
							static_cast<float>(Neighbors[n].HalfDepthM) + PadM),
						BldCenter, Width * 0.5f, Depth * 0.5f, BldYawRad);
				}
			}
			if (bClippedByStarter)
			{
				++StarterBuildingsSkipped;
				continue;
			}
			const float Height = BuildingHeight(Building.Type, Building.Id, Building.Levels, Building.HeightMeters);
			const float GroundZ = ElevationAt(Lat, Lng) * 100.f;

			// Porting vero: scegli mesh DowntownKit per dimensione
			const float Footprint = Width * Depth;
			UHierarchicalInstancedStaticMeshComponent* Target = BuildingsMedium;
			if (Footprint < 180.f) Target = BuildingsSmall;
			else if (Footprint > 900.f) Target = BuildingsLarge;
			if (Target == nullptr) Target = BuildingsMedium;

			FVector Scale(Width, Depth, Height);
			// I mesh DowntownKit non hanno il pivot al centro dell'impronta:
			// senza compensare l'origine il palazzo risulta spostato di 5-8 m
			// e si sovrappone alle strade vicine. Lo spostamento e' in spazio
			// locale e va ruotato con l'edificio.
			FVector LocalShift(0.f, 0.f, Height * 50.f);
			if (UStaticMesh* Mesh = Target->GetStaticMesh())
			{
				const FBoxSphereBounds B = Mesh->GetBounds();
				const FVector Ext = B.BoxExtent * 2.f;
				const float SX = Ext.X > 1.f ? (Width * 100.f) / Ext.X : Width;
				const float SY = Ext.Y > 1.f ? (Depth * 100.f) / Ext.Y : Depth;
				const float SZ = Ext.Z > 1.f ? (Height * 100.f) / Ext.Z : Height;
				Scale = FVector(SX, SY, SZ);
				// Centra l'impronta sull'origine e appoggia la base a GroundZ.
				const float MeshMinZ = B.Origin.Z - B.BoxExtent.Z;
				LocalShift = FVector(-B.Origin.X * SX, -B.Origin.Y * SY,
					-MeshMinZ * SZ);
			}

			const FRotator BuildingRot(0.f, Yaw, 0.f);
			const FVector WorldShift = BuildingRot.RotateVector(LocalShift);
			const FTransform Transform(BuildingRot,
				ToLocal(Lat, Lng, GroundZ) + WorldShift,
				Scale);
			Target->AddInstance(Transform);

			// Collisione semplice: cubo BlockAll allineato all'impronta OSM.
			// Il mesh visibile resta NoCollision (risparmio CPU/GPU mobile).
			BuildingColliders->AddInstance(FTransform(BuildingRot,
				ToLocal(Lat, Lng, GroundZ + Height * 50.f),
				FVector(Width, Depth, Height)));
			++BuildingCount;
			// Niente roof overlay: i mesh DowntownKit sono edifici completi.
		}

		for (const FHuntixParkRec& Park : Geo.ParkShapes)
		{
			if (Park.Polygon.Num() < 3) continue;

			double LatMin = Park.Polygon[0].Lat;
			double LatMax = LatMin;
			double LngMin = Park.Polygon[0].Lng;
			double LngMax = LngMin;
			for (const FHuntixGeoPoint& Point : Park.Polygon)
			{
				LatMin = FMath::Min(LatMin, Point.Lat);
				LatMax = FMath::Max(LatMax, Point.Lat);
				LngMin = FMath::Min(LngMin, Point.Lng);
				LngMax = FMath::Max(LngMax, Point.Lng);
			}

			const double Lat = (LatMin + LatMax) * 0.5;
			const double Lng = (LngMin + LngMax) * 0.5;
			int32 I = 0;
			int32 J = 0;
			HuntixGeo::ChunkIndex(Lat, Lng, I, J);
			if (!InBuildRing(I, J)) continue;
			if (!bFullRebuild && BuiltChunks.Contains(FIntPoint(I, J))) continue;

			const double CosLat = FMath::Cos(FMath::DegreesToRadians(Lat));
			const float Width = FMath::Clamp(
				static_cast<float>((LngMax - LngMin) *
					HuntixGeo::MetersPerDegLonBase * CosLat), 4.f, 120.f);
			const float Depth = FMath::Clamp(
				static_cast<float>((LatMax - LatMin) *
					HuntixGeo::MetersPerDegLat), 4.f, 120.f);

			const float GroundZ = ElevationAt(Lat, Lng) * 100.f;
			const FTransform Transform(FRotator::ZeroRotator,
				ToLocal(Lat, Lng, GroundZ + 2.f),
				FVector(Width, Depth, 0.04f));
			Parks->AddInstance(Transform);
			++ParkCount;

			// OSM descrive spesso boschi e aree verdi come poligoni, non come
			// singoli nodi natural=tree. Popola questi poligoni con alberi
			// deterministici, mantenuti rigorosamente all'interno del contorno.
			const bool bWooded = Park.Kind == TEXT("wood") || Park.Kind == TEXT("forest") ||
				Park.Kind == TEXT("orchard") || Park.Kind == TEXT("scrub");
			const bool bParkGreen = Park.Kind == TEXT("park") || Park.Kind == TEXT("garden") ||
				Park.Kind == TEXT("golf_course");
			if ((bWooded || bParkGreen) && TreeCount < 1200)
			{
				const double StepLat = bWooded ? 0.00018 : 0.00030; // circa 20/33 m
				const double StepLng = StepLat / FMath::Max(0.2, FMath::Cos(FMath::DegreesToRadians(Lat)));
				const double StartLat = LatMin + StepLat * 0.5;
				const double StartLng = LngMin + StepLng * 0.5;
				int32 SpawnedInPolygon = 0;
				for (double TreeLat = StartLat; TreeLat < LatMax && SpawnedInPolygon < 300 && TreeCount < 1200; TreeLat += StepLat)
				{
					for (double TreeLng = StartLng; TreeLng < LngMax && SpawnedInPolygon < 300 && TreeCount < 1200; TreeLng += StepLng)
					{
						if (!IsPointInsideGeoPolygon(TreeLat, TreeLng, Park.Polygon)) continue;
					int32 TreeI = 0;
					int32 TreeJ = 0;
					HuntixGeo::ChunkIndex(TreeLat, TreeLng, TreeI, TreeJ);
					if (!InBuildRing(TreeI, TreeJ)) continue;
					const uint32 Hash = VegetationHash(TreeLat, TreeLng);
					const int32 Variant = Park.Kind == TEXT("orchard") ? 2
						: ((bWooded && Park.Kind != TEXT("scrub"))
							? static_cast<int32>((Hash >> 16) % 2)
							: static_cast<int32>((Hash >> 16) % 3));
					SpawnTree(TreeLat, TreeLng, Variant, Hash, true);
					SpawnNatureDetails(TreeLat, TreeLng, Hash);
					++SpawnedInPolygon;
				}
				}
			}
		}

		for (const FHuntixGeoPoint& Tree : Geo.Trees)
		{
			int32 I = 0;
			int32 J = 0;
			HuntixGeo::ChunkIndex(Tree.Lat, Tree.Lng, I, J);
			if (!InBuildRing(I, J)) continue;
			if (!bFullRebuild && BuiltChunks.Contains(FIntPoint(I, J))) continue;

			const uint32 Hash = VegetationHash(Tree.Lat, Tree.Lng);
			SpawnTree(Tree.Lat, Tree.Lng, static_cast<int32>((Hash >> 16) % 3), Hash, true);
			SpawnNatureDetails(Tree.Lat, Tree.Lng, Hash);
		}
	}

	// ── Vegetazione deterministica nel vicinato dello spawn ──────────────────
	// I nodi OSM natural=tree/parchi sono lontani (oltre 150 m): senza questo
	// anello il player parte in un prato vuoto. Non spostiamo alcun dato OSM:
	// aggiungiamo solo istanze HISM in un anello 18-95 m, escludendo casa,
	// vicinato, landmark e corridoi stradali (rilevati dalle strade costruite).
	{
		TArray<FVector2D> NearRoadSegments;
		for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
		{
			for (const FHuntixRoadRec& Road : Geo.RoadShapes)
			{
				for (int32 k = 1; k < Road.Points.Num(); ++k)
				{
					const FVector A = ToLocal(Road.Points[k - 1].Lat, Road.Points[k - 1].Lng, 0.f);
					const FVector B = ToLocal(Road.Points[k].Lat, Road.Points[k].Lng, 0.f);
					const FVector2D A2(A.X / 100.f, A.Y / 100.f);
					const FVector2D B2(B.X / 100.f, B.Y / 100.f);
					if (FMath::Min(A2.Size(), B2.Size()) <= 120.f)
					{
						NearRoadSegments.Add(A2);
						NearRoadSegments.Add(B2);
					}
				}
			}
		}
		int32 StarterNatureCount = 0;
		FRandomStream NatureRandom(918273);
		for (int32 Sample = 0; Sample < 420; ++Sample)
		{
			const float RadiusM = 18.f + NatureRandom.FRandRange(0.f, 77.f);
			const float Angle = NatureRandom.FRandRange(0.f, 2.f * PI);
			const FVector2D P(RadiusM * FMath::Cos(Angle), RadiusM * FMath::Sin(Angle));
			// Rispetta casa (26x16 m + margine), vicinato e landmark.
			if (FootprintsOverlap(FVector2D::ZeroVector,
				FVector2D(HuntixPlaces::StarterHouseHalfWidthM + 3.f,
					HuntixPlaces::StarterHouseHalfDepthM + 3.f),
				P, 0.8f, 0.8f, 0.f)) continue;
			if (P.Size() < HuntixPlaces::LandmarkClearRadiusM + 2.f) continue;
			bool bExcluded = false;
			int32 NeighborCount = 0;
			const HuntixPlaces::FStarterNeighborFootprint* Neighbors =
				HuntixPlaces::StarterNeighborFootprints(NeighborCount);
			for (int32 n = 0; n < NeighborCount; ++n)
			{
				if (FootprintsOverlap(FVector2D(static_cast<float>(Neighbors[n].OffsetXM),
					static_cast<float>(Neighbors[n].OffsetYM)),
					FVector2D(static_cast<float>(Neighbors[n].HalfWidthM) + 2.f,
						static_cast<float>(Neighbors[n].HalfDepthM) + 2.f),
					P, 0.8f, 0.8f, 0.f)) { bExcluded = true; break; }
			}
			if (bExcluded) continue;
			// Niente vegetazione dentro la carreggiata / marciapiedi (+3.5 m).
			for (int32 s = 0; s + 1 < NearRoadSegments.Num(); s += 2)
			{
				const FVector2D& A = NearRoadSegments[s];
				const FVector2D& B = NearRoadSegments[s + 1];
				const FVector2D AB = B - A;
				const float LenSq = AB.SizeSquared();
				const float T = LenSq > 1.f
					? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / LenSq, 0.f, 1.f) : 0.f;
				if (FVector2D::Distance(P, A + AB * T) < 3.5f) { bExcluded = true; break; }
			}
			if (bExcluded) continue;

			double Lat = 0.0;
			double Lng = 0.0;
			HuntixGeo::ToGeo(FVector(P.X * 100.f, P.Y * 100.f, 0.f),
				Tiles->GetRefLat(), Tiles->GetRefLng(), Lat, Lng);
			const float GroundZ = ElevationAt(Lat, Lng) * 100.f;
			const FVector Loc = ToLocal(Lat, Lng, GroundZ + 2.f);
			const float Yaw = NatureRandom.FRandRange(0.f, 360.f);
			const int32 Roll = NatureRandom.RandRange(0, 99);
			if (Roll < 12 && RadiusM > 26.f)
			{
				UHierarchicalInstancedStaticMeshComponent* Target = Veg[Roll % 3];
				if (Target != nullptr && Target->GetStaticMesh() != nullptr)
				{
					Target->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), Loc,
						FVector(NatureRandom.FRandRange(0.75f, 1.15f))));
					++TreeCount;
					++StarterNatureCount;
				}
			}
			else if (Roll < 42)
			{
				UHierarchicalInstancedStaticMeshComponent* Bush =
					Roll < 22 ? BushesDense.Get() : (Roll < 32 ? BushesRound.Get() : BushesWide.Get());
				if (Bush != nullptr && Bush->GetStaticMesh() != nullptr)
				{
					Bush->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), Loc,
						FVector(NatureRandom.FRandRange(0.65f, 1.15f))));
					++BushCount;
					++StarterNatureCount;
				}
			}
			else if (Roll < 84)
			{
				UHierarchicalInstancedStaticMeshComponent* Grass =
					Roll < 60 ? GrassDense.Get() : (Roll < 72 ? GrassMedium.Get() : GrassSmall.Get());
				if (Grass != nullptr && Grass->GetStaticMesh() != nullptr)
				{
					Grass->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), Loc,
						FVector(NatureRandom.FRandRange(0.75f, 1.35f))));
					++GrassCount;
					++StarterNatureCount;
				}
			}
			else if (Roll < 94)
			{
				UHierarchicalInstancedStaticMeshComponent* Flower =
					Roll < 89 ? FlowersYellow.Get() : FlowersPink.Get();
				if (Flower != nullptr && Flower->GetStaticMesh() != nullptr)
				{
					Flower->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), Loc,
						FVector(NatureRandom.FRandRange(0.85f, 1.2f))));
					++FlowerCount;
					++StarterNatureCount;
				}
			}
			else
			{
				UHierarchicalInstancedStaticMeshComponent* Fern =
					Roll < 97 ? Ferns01.Get() : Ferns02.Get();
				if (Fern != nullptr && Fern->GetStaticMesh() != nullptr)
				{
					Fern->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), Loc,
						FVector(NatureRandom.FRandRange(0.8f, 1.15f))));
					++FernCount;
					++StarterNatureCount;
				}
			}
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[VEG_DIAG] vicinato villa: aggiunte=%d stradeVicine=%d"),
			StarterNatureCount, NearRoadSegments.Num() / 2));
	}

	// Aggiorna bounds/render state degli HISM: senza questo il renderer mobile
	// puo' frustum-cullare il componente (Bounds rimasti a 0,0,0 dopo AddInstance).
	for (UHierarchicalInstancedStaticMeshComponent* ISM :
		{ Roads.Get(), Sidewalks.Get(), RoadLines.Get(),
		  RoadIntersectionsFourWay.Get(), RoadIntersectionsT.Get(),
		  BuildingsSmall.Get(), BuildingsMedium.Get(), BuildingsLarge.Get(),
		  Roofs.Get(), Parks.Get(),
		  TreesOak.Get(), TreesPine.Get(), TreesOlive.Get(), BushesLow.Get(),
		  BushesDense.Get(), BushesRound.Get(), BushesWide.Get(),
		  GrassDense.Get(), GrassMedium.Get(), GrassSmall.Get(),
		  FlowersPink.Get(), FlowersYellow.Get(), Ferns01.Get(), Ferns02.Get(),
		  VehiclesRed.Get(), VehiclesBlue.Get(), VehiclesUtility.Get(),
		  BuildingColliders.Get() })
	{
		if (ISM != nullptr && ISM->GetInstanceCount() > 0)
		{
			ISM->UpdateBounds();
			ISM->MarkRenderStateDirty();
		}
	}

	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Strade] risultato: segmenti=%d istanze=%d marciapiedi=%d linee=%d "
			"scartatiCorti=%d puntiFuoriAnello=%d mesh=%s mat=%s"),
		RoadSegments, Roads->GetInstanceCount(),
		Sidewalks->GetInstanceCount(), RoadLines->GetInstanceCount(),
		RoadTooShort, RoadPointsOutsideRing,
		Roads->GetStaticMesh() ? TEXT("ok") : TEXT("NULL"),
		RoadMaterial ? TEXT("ok") : TEXT("NULL")));
	const FBoxSphereBounds StaticRoadBounds = Roads->Bounds;
	const FBoxSphereBounds StaticRoadCalcBounds = Roads->CalcBounds(Roads->GetComponentTransform());
	FTransform FirstRoadInstance;
	const bool bHasFirstRoadInstance = Roads->GetInstanceCount() > 0 &&
		Roads->GetInstanceTransform(0, FirstRoadInstance, true);
	const FVector FirstRoadLoc = bHasFirstRoadInstance
		? FirstRoadInstance.GetLocation() : FVector::ZeroVector;
	const FVector FirstRoadScale = bHasFirstRoadInstance
		? FirstRoadInstance.GetScale3D() : FVector::ZeroVector;
	UMaterialInterface* DiagRoadMat = Roads->GetMaterial(0);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[ROAD_RENDER_DIAG] static_mesh instances=%d registered=%d visible=%d "
			"mesh=%s material=%s boundsOrigin=(%.0f,%.0f,%.0f) boundsExtent=(%.0f,%.0f,%.0f) "
			"calcOrigin=(%.0f,%.0f,%.0f) calcExtent=(%.0f,%.0f,%.0f)"),
		Roads->GetInstanceCount(), Roads->IsRegistered() ? 1 : 0,
		Roads->IsVisible() ? 1 : 0,
		Roads->GetStaticMesh() ? *Roads->GetStaticMesh()->GetPathName() : TEXT("NULL"),
		DiagRoadMat ? *DiagRoadMat->GetPathName() : TEXT("NULL"),
		StaticRoadBounds.Origin.X, StaticRoadBounds.Origin.Y, StaticRoadBounds.Origin.Z,
		StaticRoadBounds.BoxExtent.X, StaticRoadBounds.BoxExtent.Y, StaticRoadBounds.BoxExtent.Z,
		StaticRoadCalcBounds.Origin.X, StaticRoadCalcBounds.Origin.Y, StaticRoadCalcBounds.Origin.Z,
		StaticRoadCalcBounds.BoxExtent.X, StaticRoadCalcBounds.BoxExtent.Y, StaticRoadCalcBounds.BoxExtent.Z));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[ROAD_RENDER_DIAG] firstInstance has=%d loc=(%.0f,%.0f,%.0f) scale=(%.3f,%.3f,%.3f) compLoc=(%.0f,%.0f,%.0f) compScale=(%.2f,%.2f,%.2f)"),
		bHasFirstRoadInstance ? 1 : 0,
		FirstRoadLoc.X, FirstRoadLoc.Y, FirstRoadLoc.Z,
		FirstRoadScale.X, FirstRoadScale.Y, FirstRoadScale.Z,
		Roads->GetComponentLocation().X, Roads->GetComponentLocation().Y, Roads->GetComponentLocation().Z,
		Roads->GetComponentScale().X, Roads->GetComponentScale().Y, Roads->GetComponentScale().Z));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[ROAD_DIAG] build_result tiles=%d geos=%d segments=%d instances=%d "
			"short=%d outsideRing=%d registered=%d visible=%d material=%s"),
		Tiles->GetLoadedTileCount(), Tiles->GetLoadedGeos().Num(),
		RoadSegments, Roads->GetInstanceCount(), RoadTooShort, RoadPointsOutsideRing,
		Roads->IsRegistered() ? 1 : 0, Roads->IsVisible() ? 1 : 0,
		DiagRoadMat ? *DiagRoadMat->GetPathName() : TEXT("NULL")));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[WORLD_MAT_DIAG] terrainMat=%s parkMat=%s parks=%d terrainSections=%d"),
		TerrainMaterial ? *TerrainMaterial->GetPathName() : TEXT("NULL"),
		Parks->GetMaterial(0) ? *Parks->GetMaterial(0)->GetPathName() : TEXT("NULL"),
		Parks->GetInstanceCount(), TerrainSectionCount));
	{
		int32 LoadedVeg = 0;
		FString VegCounts;
		for (int32 Index = 0; Index < Veg.Num(); ++Index)
		{
			const UHierarchicalInstancedStaticMeshComponent* C = Veg[Index];
			if (C != nullptr && C->GetStaticMesh() != nullptr) ++LoadedVeg;
			VegCounts += FString::Printf(TEXT("%s=%d "),
				Index == 0 ? TEXT("oak") : (Index == 1 ? TEXT("pine") : (Index == 2 ? TEXT("olive") : TEXT("bush"))),
				C != nullptr ? C->GetInstanceCount() : -1);
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[VEG_DIAG] dettagli natura reali: cespugliDense=%d round=%d wide=%d erba=%d fiori=%d felci=%d"),
			BushDenseCount, BushRoundCount, BushWideCount, GrassCount, FlowerCount, FernCount));
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[VEG_DIAG] istanze mesh reali: %s(alberi=%d cespugli=%d) meshCaricate=%d/4"),
			*VegCounts, TreeCount, BushCount, LoadedVeg));
		for (int32 Index = 0; Index < Veg.Num(); ++Index)
		{
			const UHierarchicalInstancedStaticMeshComponent* C = Veg[Index];
			if (C == nullptr || C->GetInstanceCount() == 0) continue;
			FTransform First;
			if (C->GetInstanceTransform(0, First, true))
			{
				FHuntixAndroidBridge::Diag(FString::Printf(
					TEXT("[VEG_DIAG] prima istanza %s mesh=%s loc=(%.0f,%.0f,%.0f) scale=%.2f yaw=%.0f"),
					Index == 0 ? TEXT("oak") : (Index == 1 ? TEXT("pine") : (Index == 2 ? TEXT("olive") : TEXT("bush"))),
					C->GetStaticMesh() ? *C->GetStaticMesh()->GetName() : TEXT("NULL"),
					First.GetLocation().X, First.GetLocation().Y, First.GetLocation().Z,
					First.GetScale3D().X, First.Rotator().Yaw));
			}
		}
		// Distanza degli alberi/cespugli reali dal punto di spawn (GeoOrigin =
		// (0,0) in coordinate locali; il player spawn a ~20 m). Serve a
		// verificare in app log che ci sia vegetazione vicino all'avvio.
		float BestTreeDist = BIG_NUMBER;
		FVector BestTreeLoc = FVector::ZeroVector;
		FString BestTreeMesh;
		float BestBushDist = BIG_NUMBER;
		FVector BestBushLoc = FVector::ZeroVector;
		int32 TreesNearSpawn = 0;
		int32 BushesNearSpawn = 0;
		for (int32 Index = 0; Index < Veg.Num(); ++Index)
		{
			const UHierarchicalInstancedStaticMeshComponent* C = Veg[Index];
			if (C == nullptr) continue;
			const bool bIsBush = (Index == 3);
			const FString MeshName = C->GetStaticMesh() ? C->GetStaticMesh()->GetName() : TEXT("NULL");
			for (int32 Inst = 0; Inst < C->GetInstanceCount(); ++Inst)
			{
				FTransform T;
				if (!C->GetInstanceTransform(Inst, T, true)) continue;
				const FVector Loc = T.GetLocation();
				const float DistM = FVector2D(Loc.X, Loc.Y).Size() / 100.f;
				if (DistM <= 50.f)
				{
					if (bIsBush) ++BushesNearSpawn; else ++TreesNearSpawn;
				}
				if (bIsBush)
				{
					if (DistM < BestBushDist)
					{
						BestBushDist = DistM;
						BestBushLoc = Loc;
					}
				}
				else if (DistM < BestTreeDist)
				{
					BestTreeDist = DistM;
					BestTreeLoc = Loc;
					BestTreeMesh = MeshName;
				}
			}
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[VEG_DIAG] vicino allo spawn (raggio 50m): alberi=%d cespugli=%d | "
				"albero piu' vicino=%s dist=%.1fm loc=(%.0f,%.0f,%.0f) | "
				"cespuglio piu' vicino dist=%.1fm loc=(%.0f,%.0f,%.0f)"),
			TreesNearSpawn, BushesNearSpawn,
			BestTreeDist < BIG_NUMBER ? *BestTreeMesh : TEXT("NESSUNO"),
			BestTreeDist < BIG_NUMBER ? BestTreeDist : -1.f,
			BestTreeLoc.X, BestTreeLoc.Y, BestTreeLoc.Z,
			BestBushDist < BIG_NUMBER ? BestBushDist : -1.f,
			BestBushLoc.X, BestBushLoc.Y, BestBushLoc.Z));
	}
	SeedTraffic(TrafficCandidates);
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[VEHICLE_DIAG] auto statiche reali: red=%d blue=%d utility=%d"),
			VehiclesRed != nullptr ? VehiclesRed->GetInstanceCount() : 0,
			VehiclesBlue != nullptr ? VehiclesBlue->GetInstanceCount() : 0,
			VehiclesUtility != nullptr ? VehiclesUtility->GetInstanceCount() : 0));

	// Il set dei chunk renderizzati viene mantenuto tra gli spostamenti;
	// l'eventuale riciclo completo e' indicato da bFullRebuild.

	UE_LOG(LogHuntix, Log,
		TEXT("Mondo Unreal %s (raggio %d chunk, centro %d,%d): %d strade, %d edifici, %d tetti, %d parchi, %d alberi, %d cespugli, %d sezioni terreno, %d OSM esclusi vicino landmark, %d esclusi nell'impronta villa."),
		bWasBuilt ? TEXT("aggiornato") : TEXT("costruito"),
		BuildRadiusChunks, CenterI, CenterJ,
		RoadSegments, BuildingCount, RoofCount, ParkCount, TreeCount, BushCount,
		TerrainSectionCount, LandmarkBuildingsSkipped, StarterBuildingsSkipped);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[WorldBuilder] %s radius=%d center=(%d,%d) roads=%d bld=%d parks=%d trees=%d bushes=%d terrainSections=%d geos=%d landmarkSkipped=%d houseSkipped=%d"),
		bWasBuilt ? TEXT("aggiornato") : TEXT("costruito"),
		BuildRadiusChunks, CenterI, CenterJ,
		RoadSegments, BuildingCount, ParkCount, TreeCount, BushCount, TerrainSectionCount,
		Tiles->GetLoadedGeos().Num(), LandmarkBuildingsSkipped,
		StarterBuildingsSkipped));

	// Segna come renderizzati anche i chunk vuoti dell'anello: verranno
	// riprocessati soltanto quando il set viene resettato dal nuovo batch tile.
	for (int32 I = CenterI - BuildRadiusChunks; I <= CenterI + BuildRadiusChunks; ++I)
	{
		for (int32 J = CenterJ - BuildRadiusChunks; J <= CenterJ + BuildRadiusChunks; ++J)
		{
			BuiltChunks.Add(FIntPoint(I, J));
		}
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[WorldBuilder] chunk-retained=%d full-rebuild=%d"),
		BuiltChunks.Num(), bFullRebuild ? 1 : 0));

	bBuilt = true;
	LastRebuildTime = GetWorld() != nullptr
		? GetWorld()->GetTimeSeconds() : 0.0;
}

bool AHuntixWorldBuilder::TryGetPlayerGeo(double& OutLat, double& OutLng) const
{
	UWorld* World = GetWorld();
	if (World == nullptr) return false;

	APlayerController* Controller = World->GetFirstPlayerController();
	APawn* Pawn = Controller != nullptr ? Controller->GetPawn() : nullptr;
	if (Pawn == nullptr) return false;

	UGameInstance* GameInstance = World->GetGameInstance();
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr) return false;

	const FVector LocalMeters = Pawn->GetActorLocation() / 100.0;
	HuntixGeo::ToGeo(LocalMeters, Tiles->GetRefLat(), Tiles->GetRefLng(),
		OutLat, OutLng);
	return true;
}

void AHuntixWorldBuilder::UpdateStreaming()
{
	UHuntixTileSubsystem* Tiles = nullptr;
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GameInstance = World->GetGameInstance())
		{
			Tiles = GameInstance->GetSubsystem<UHuntixTileSubsystem>();
		}

		if (Tiles == nullptr || !bBuilt || !bHasCenter) return;
		if (bStreamingSelfTest) return;

		const double Now = World->GetTimeSeconds();
		if (Now - LastStreamCheckTime < 0.4) return;
		LastStreamCheckTime = Now;

		double Lat = 0.0;
		double Lng = 0.0;
		if (!TryGetPlayerGeo(Lat, Lng)) return;

		if (!Tiles->IsTileLoaded(Lat, Lng))
		{
			// Il giocatore e' uscito dalle tile in memoria: ricarica l'area
			// attorno a lui (cache-first). OnTilesLoaded ricostruira' la fascia.
			if (Tiles->IsAreaReady() && Now - LastAreaRequestTime >= 5.0)
			{
				LastAreaRequestTime = Now;
				UE_LOG(LogHuntix, Log,
					TEXT("Streaming: tile del giocatore non caricata, carico l'area (%.5f, %.5f)."),
					Lat, Lng);
				Tiles->LoadArea(Lat, Lng, 1);
			}
			return;
		}

		int32 I = 0;
		int32 J = 0;
		HuntixGeo::ChunkIndex(Lat, Lng, I, J);
		if (I == CenterI && J == CenterJ) return;
		if (Now - LastRebuildTime < 1.0) return;

		UE_LOG(LogHuntix, Log,
			TEXT("Streaming: giocatore nel chunk (%d,%d), aggiorno la fascia attorno al mondo."),
			I, J);
		RebuildAround(I, J);
	}
}

void AHuntixWorldBuilder::StreamToChunk(int32 I, int32 J)
{
	if (bBuilt && I == CenterI && J == CenterJ) return;

	if (!bBuilt)
	{
		CenterI = I;
		CenterJ = J;
		bHasCenter = true;
		return;
	}

	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr || Tiles->GetLoadedTileCount() == 0) return;

	RebuildAround(I, J);
}

void AHuntixWorldBuilder::RunStreamingSelfTest()
{
	if (!bBuilt) return;

	UWorld* World = GetWorld();
	if (World == nullptr) return;
	World->GetTimerManager().ClearTimer(StreamTestTimer);

	const int32 TargetI = CenterI + 2;
	const int32 TargetJ = CenterJ + 2;
	UE_LOG(LogHuntix, Log,
		TEXT("Streaming test automatico: sposto il centro (%d,%d) -> (%d,%d)."),
		CenterI, CenterJ, TargetI, TargetJ);
	StreamToChunk(TargetI, TargetJ);
}

namespace
{
	void HuntixStreamToChunkCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (World == nullptr || Args.Num() < 2) return;
		const int32 I = FCString::Atoi(*Args[0]);
		const int32 J = FCString::Atoi(*Args[1]);
		for (TActorIterator<AHuntixWorldBuilder> It(World); It; ++It)
		{
			It->StreamToChunk(I, J);
			return;
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GHuntixStreamToChunk(
		TEXT("Huntix.StreamToChunk"),
		TEXT("Ricostruisce la fascia di mondo attorno al chunk I J."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(
			&HuntixStreamToChunkCommand));
}
