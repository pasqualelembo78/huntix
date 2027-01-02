#include "HuntixWorldBuilder.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "HuntixGeo.h"
#include "HuntixPlaces.h"
#include "HuntixTileSubsystem.h"
#include "HuntixTileTypes.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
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
#include "HAL/PlatformTime.h"

namespace
{
	constexpr float RoadZ = 10.f;
	constexpr float RoadThickness = 0.2f;
	constexpr float MaxRoadPieceLengthCm = 1000.f;

	/**
	 * SAT (separating axis theorem) fra due rettangoli: A e' assi-allineato
	 * (centro CA, semiassi HA), B e' ruotato di YawRad (centro CB, semiassi
	 * HBx/HBy). Tutte le misure in METRI.
	 *
	 * Serve per lo sgombero della villa: il test sul solo centro lasciava
	 * passare i blocchi OSM grandi, il cui cubo di collisione entrava in casa.
	 */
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

	bool PointInPolygon(const FVector2D& Point, const TArray<FVector2D>& Polygon)
	{
		bool bInside = false;
		for (int32 I = 0, J = Polygon.Num() - 1; I < Polygon.Num(); J = I++)
		{
			const FVector2D& A = Polygon[I];
			const FVector2D& B = Polygon[J];
			if ((A.Y > Point.Y) != (B.Y > Point.Y))
			{
				const float EdgeX = (B.X - A.X) * (Point.Y - A.Y) /
					(B.Y - A.Y) + A.X;
				if (Point.X < EdgeX) bInside = !bInside;
			}
		}
		return bInside;
	}
}

AHuntixWorldBuilder::AHuntixWorldBuilder()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	auto MakeProbeMarker = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Marker =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Marker->SetupAttachment(Root);
		Marker->SetMobility(EComponentMobility::Movable);
		Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Marker->SetGenerateOverlapEvents(false);
		Marker->SetCanEverAffectNavigation(false);
		Marker->SetCastShadow(false);
		Marker->SetHiddenInGame(true);
		Marker->SetVisibility(false);
		return Marker;
	};
	RoadProbeRoadMarker = MakeProbeMarker(TEXT("RoadProbeRoadMarker"));
	RoadProbeStaticRoadControl = MakeProbeMarker(TEXT("RoadProbeStaticRoadControl"));
	RoadProbeDebugMaterialControl = MakeProbeMarker(TEXT("RoadProbeDebugMaterialControl"));
	RoadProbeRoadMaterialCubeControl = MakeProbeMarker(TEXT("RoadProbeRoadMaterialCubeControl"));
	RoadProbeStaticCubeControl = MakeProbeMarker(TEXT("RoadProbeStaticCubeControl"));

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
	// La mesh DEM e' grande: cuocere la collisione sincronicamente blocca il
	// Game Thread durante caricamento e streaming. Il character mantiene l'appoggio
	// dal DEM finche' la collisione asincrona non e' pronta.
	Terrain->bUseAsyncCooking = true;
	Terrain->SetCastShadow(false);

	Roads = MakeISM(TEXT("Roads"));
	RoadProbeHismCubeControl = MakeISM(TEXT("RoadProbeHismCubeControl"));
	Sidewalks = MakeISM(TEXT("Sidewalks"));
	RoadLines = MakeISM(TEXT("RoadLines"));
	RoadCrossroads = MakeISM(TEXT("RoadCrossroads"));
	RoadIntersections = MakeISM(TEXT("RoadIntersections"));
	RoadEnds = MakeISM(TEXT("RoadEnds"));
	// Il pawn usa MOVE_Flying con aggancio verticale custom: queste superfici
	// devono rispondere ai ground trace, ma non bloccare il movimento laterale.
	for (UHierarchicalInstancedStaticMeshComponent* Surface :
		{Roads.Get(), Sidewalks.Get(), RoadCrossroads.Get(),
			RoadIntersections.Get(), RoadEnds.Get()})
	{
		Surface->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Surface->SetCollisionObjectType(ECC_WorldStatic);
		Surface->SetCollisionResponseToAllChannels(ECR_Block);
		Surface->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Surface->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		Surface->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
	BuildingsSmall = MakeISM(TEXT("BuildingsSmall"));
	BuildingsMedium = MakeISM(TEXT("BuildingsMedium"));
	BuildingsLarge = MakeISM(TEXT("BuildingsLarge"));
	Roofs = MakeISM(TEXT("Roofs"));
	Parks = MakeISM(TEXT("Parks"));
	Trees = MakeISM(TEXT("Trees"));
	Bushes = MakeISM(TEXT("Bushes"));
	Grass = MakeISM(TEXT("Grass"));
	Vehicles = MakeISM(TEXT("Vehicles"));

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
	RoadProbeHismCubeControl->SetCullDistances(0, 0);
	Sidewalks->SetCullDistances(15000, 50000);
	RoadLines->SetCullDistances(15000, 50000);
	RoadCrossroads->SetCullDistances(20000, 80000);
	RoadIntersections->SetCullDistances(20000, 80000);
	RoadEnds->SetCullDistances(20000, 80000);
	BuildingsSmall->SetCullDistances(30000, 100000);
	BuildingsMedium->SetCullDistances(30000, 100000);
	BuildingsLarge->SetCullDistances(30000, 120000);
	Roofs->SetCullDistances(30000, 100000);
	Parks->SetCullDistances(15000, 50000);
	Trees->SetCullDistances(10000, 40000);
	Bushes->SetCullDistances(8000, 30000);
	Grass->SetCullDistances(6000, 25000);
	Vehicles->SetCullDistances(5000, 20000);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RoadMeshAsset(
		TEXT("/Game/KenneyRoads/road-straight.road-straight"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RoadCrossroadAsset(
		TEXT("/Game/KenneyRoads/road-crossroad.road-crossroad"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RoadIntersectionAsset(
		TEXT("/Game/KenneyRoads/road-intersection.road-intersection"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RoadEndAsset(
		TEXT("/Game/KenneyRoads/road-end.road-end"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RoadMeshFallback(
		TEXT("/Game/DowntownKit/Meshes/Street_Asphalt_6x6.Street_Asphalt_6x6"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SidewalkMeshAsset(
		TEXT("/Game/DowntownKit/Meshes/Sidewalk_Straight_3m.Sidewalk_Straight_3m"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SedanMeshAsset(
		TEXT("/Game/KenneyVehicles/sedan.sedan"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SuvMeshAsset(
		TEXT("/Game/KenneyVehicles/suv.suv"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> TreeMeshAsset(
		TEXT("/Game/KenneyNature/tree_default.tree_default"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BushMeshAsset(
		TEXT("/Game/KenneyNature/plant_bush.plant_bush"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GrassMeshAsset(
		TEXT("/Game/Huntix/Vegetation/Meshes/Natura/Grass_Clump_Small.Grass_Clump_Small"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SmallBld(
		TEXT("/Game/DowntownKit/Meshes/Building_Small_1.Building_Small_1"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> MediumBld(
		TEXT("/Game/DowntownKit/Meshes/Building_Medium_2_001.Building_Medium_2_001"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LargeBld(
		TEXT("/Game/DowntownKit/Meshes/Building_Large_2.Building_Large_2"));
	if (CubeMesh.Succeeded())
	{
		Roads->SetStaticMesh(CubeMesh.Object);
		RoadLines->SetStaticMesh(CubeMesh.Object);
		Roofs->SetStaticMesh(CubeMesh.Object);
		Parks->SetStaticMesh(CubeMesh.Object);
		BuildingColliders->SetStaticMesh(CubeMesh.Object);
		RoadProbeRoadMarker->SetStaticMesh(CubeMesh.Object);
		RoadProbeStaticRoadControl->SetStaticMesh(CubeMesh.Object);
		RoadProbeRoadMaterialCubeControl->SetStaticMesh(CubeMesh.Object);
		RoadProbeStaticCubeControl->SetStaticMesh(CubeMesh.Object);
		RoadProbeHismCubeControl->SetStaticMesh(CubeMesh.Object);
	}
	if (SidewalkMeshAsset.Succeeded())
	{
		Sidewalks->SetStaticMesh(SidewalkMeshAsset.Object);
	}
	else if (CubeMesh.Succeeded())
	{
		Sidewalks->SetStaticMesh(CubeMesh.Object);
	}
	if (RoadMeshAsset.Succeeded())
	{
		Roads->SetStaticMesh(RoadMeshAsset.Object);
		UE_LOG(LogHuntix, Log, TEXT("[Strade] mesh Kenney OK: %s"), *RoadMeshAsset.Object->GetPathName());
	}
	else if (RoadMeshFallback.Succeeded())
	{
		Roads->SetStaticMesh(RoadMeshFallback.Object);
		UE_LOG(LogHuntix, Error, TEXT("[Strade] ERRORE mesh Kenney /Game/KenneyRoads/road-straight NON caricata; fallback: %s"), *RoadMeshFallback.Object->GetPathName());
	}
	else
	{
		UE_LOG(LogHuntix, Error, TEXT("[Strade] mesh Kenney e fallback non disponibili; viene mantenuto il mesh provvisorio"));
	}
	if (RoadCrossroadAsset.Succeeded()) RoadCrossroads->SetStaticMesh(RoadCrossroadAsset.Object);
	if (RoadIntersectionAsset.Succeeded()) RoadIntersections->SetStaticMesh(RoadIntersectionAsset.Object);
	else if (RoadCrossroadAsset.Succeeded()) RoadIntersections->SetStaticMesh(RoadCrossroadAsset.Object);
	if (RoadEndAsset.Succeeded()) RoadEnds->SetStaticMesh(RoadEndAsset.Object);
	if (SedanMeshAsset.Succeeded()) Vehicles->SetStaticMesh(SedanMeshAsset.Object);
	else if (SuvMeshAsset.Succeeded()) Vehicles->SetStaticMesh(SuvMeshAsset.Object);
	else
	{
		UE_LOG(LogHuntix, Warning, TEXT("[Traffico] nessuna mesh veicolo Kenney disponibile; veicoli decorativi omessi"));
	}
	if (UStaticMesh* VehicleMesh = Vehicles->GetStaticMesh())
	{
		const FBoxSphereBounds Bounds = VehicleMesh->GetBounds();
		const FVector Size = Bounds.BoxExtent * 2.f;
		VehicleInstanceScale = FVector(
			450.f / FMath::Max(Size.X, 1.f),
			180.f / FMath::Max(Size.Y, 1.f),
			150.f / FMath::Max(Size.Z, 1.f));
		VehicleMeshCenterOffsetZ = 75.f - Bounds.Origin.Z * VehicleInstanceScale.Z;
	}
	if (TreeMeshAsset.Succeeded())
	{
		Trees->SetStaticMesh(TreeMeshAsset.Object);
	}
	else
	{
		UE_LOG(LogHuntix, Warning,
			TEXT("[Vegetazione] mesh reale /Game/KenneyNature/tree_default non caricata; alberi OSM omessi"));
	}
	if (BushMeshAsset.Succeeded())
	{
		Bushes->SetStaticMesh(BushMeshAsset.Object);
	}
	if (GrassMeshAsset.Succeeded())
	{
		Grass->SetStaticMesh(GrassMeshAsset.Object);
	}
	// Edifici reali (porting DowntownKit): nessun cubo sostitutivo definitivo.
	// Se un mesh non è disponibile, la classe viene lasciata vuota anziché
	// degradare la città in geometria di debug visibile.
	UStaticMesh* BSmall = SmallBld.Succeeded() ? SmallBld.Object.Get() : nullptr;
	UStaticMesh* BMedium = MediumBld.Succeeded() ? MediumBld.Object.Get() : nullptr;
	UStaticMesh* BLarge = LargeBld.Succeeded() ? LargeBld.Object.Get() : nullptr;
	if (BSmall) BuildingsSmall->SetStaticMesh(BSmall);
	if (BMedium) BuildingsMedium->SetStaticMesh(BMedium);
	if (BLarge) BuildingsLarge->SetStaticMesh(BLarge);
}

void AHuntixWorldBuilder::BeginPlay()
{
	Super::BeginPlay();
	FHuntixAndroidBridge::Diag(TEXT("[WorldBuilder] BeginPlay"));
	SetupMaterials();
	const UStaticMesh* RoadMeshForDiag = Roads->GetStaticMesh();
	const FVector RoadMeshSize = RoadMeshForDiag != nullptr
		? RoadMeshForDiag->GetBounds().BoxExtent * 2.f : FVector::ZeroVector;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Strade] begin: mesh=%s size=%.0fx%.0fx%.0f grass=%s bush=%s materiale=%s collisione=%d"),
		Roads->GetStaticMesh() ? *Roads->GetStaticMesh()->GetPathName() : TEXT("NULL"),
		RoadMeshSize.X, RoadMeshSize.Y, RoadMeshSize.Z,
		Grass->GetStaticMesh() ? *Grass->GetStaticMesh()->GetPathName() : TEXT("NULL"),
		Bushes->GetStaticMesh() ? *Bushes->GetStaticMesh()->GetPathName() : TEXT("NULL"),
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
	//  - colore piatto per alberi, tronchi, veicoli e linee di mezzeria.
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
	UMaterialInterface* TerrainBase = LoadMat(
		TEXT("/Game/Huntix/Materials/M_HuntixTerrain.M_HuntixTerrain"));
	UMaterialInterface* SidewalkBase = LoadMat(
		TEXT("/Game/Huntix/Materials/M_HuntixSidewalk.M_HuntixSidewalk"));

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
	if (TerrainBase == nullptr) TerrainBase = GrassBase;
	if (SidewalkBase == nullptr) SidewalkBase = FlatBase;

	UE_LOG(LogHuntix, Log,
		TEXT("[WorldBuilder] SetupMaterials flat=%s road=%s grass=%s terrain=%s side=%s"),
		FlatBase != nullptr ? *FlatBase->GetPathName() : TEXT("NULL"),
		RoadBase != nullptr ? *RoadBase->GetPathName() : TEXT("NULL"),
		GrassBase != nullptr ? *GrassBase->GetPathName() : TEXT("NULL"),
		TerrainBase != nullptr ? *TerrainBase->GetPathName() : TEXT("NULL"),
		SidewalkBase != nullptr ? *SidewalkBase->GetPathName() : TEXT("NULL"));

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
			Out->SetVectorParameterValue(TEXT("Color"), Color);
			Out->SetVectorParameterValue(TEXT("BaseColor"), Color);
			Out->SetVectorParameterValue(TEXT("Tint"), Color);
		}
	};

	MakeColor(RoadMaterial, RoadBase, FLinearColor(0.28f, 0.29f, 0.30f));
	MakeColor(TerrainMaterial, TerrainBase, FLinearColor(0.30f, 0.42f, 0.22f));
	MakeColor(ParkMaterial, GrassBase, FLinearColor(0.25f, 0.48f, 0.18f));
	MakeColor(SidewalkMaterial, SidewalkBase, FLinearColor(0.68f, 0.67f, 0.62f));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Strade] materiali: roadBase=%s roadMID=%d sidewalkMID=%d lineeMID=%d"),
		RoadBase != nullptr ? *RoadBase->GetPathName() : TEXT("NULL"),
		RoadMaterial != nullptr ? 1 : 0,
		SidewalkMaterial != nullptr ? 1 : 0,
		LineMaterial != nullptr ? 1 : 0));
	UMaterialInterface* ProbeBase = LoadMat(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (ProbeBase == nullptr) ProbeBase = FlatBase;
	auto SetProbeColor = [this, ProbeBase](UStaticMeshComponent* Marker,
		const FLinearColor& Color)
	{
		if (Marker == nullptr || ProbeBase == nullptr) return;
		UMaterialInstanceDynamic* ProbeMaterial =
			UMaterialInstanceDynamic::Create(ProbeBase, this);
		if (ProbeMaterial == nullptr) return;
		ProbeMaterial->SetVectorParameterValue(TEXT("Color"), Color);
		ProbeMaterial->SetVectorParameterValue(TEXT("BaseColor"), Color);
		ProbeMaterial->SetVectorParameterValue(TEXT("Tint"), Color);
		ProbeMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
		Marker->SetMaterial(0, ProbeMaterial);
	};
	SetProbeColor(RoadProbeRoadMarker, FLinearColor(1.f, 0.f, 1.f));
	SetProbeColor(RoadProbeStaticCubeControl, FLinearColor(0.f, 1.f, 0.f));
	SetProbeColor(RoadProbeHismCubeControl, FLinearColor(1.f, 1.f, 0.f));
	SetProbeColor(RoadProbeDebugMaterialControl, FLinearColor(0.f, 0.35f, 1.f));
	if (RoadProbeRoadMaterialCubeControl != nullptr && RoadMaterial != nullptr)
	{
		RoadProbeRoadMaterialCubeControl->SetMaterial(0, RoadMaterial);
	}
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
	MakeColor(BuildingMaterial, FlatBase, FLinearColor(0.78f, 0.74f, 0.68f));
	MakeColor(RoofMaterial, FlatBase, FLinearColor(0.24f, 0.19f, 0.16f));
	MakeColor(TreeMaterial, FlatBase, FLinearColor(0.10f, 0.42f, 0.12f));
	MakeColor(LineMaterial, FlatBase, FLinearColor(0.90f, 0.78f, 0.18f));
	MakeColor(VehicleMaterial, FlatBase, FLinearColor(0.65f, 0.18f, 0.12f));
	TObjectPtr<UMaterialInstanceDynamic> BuildingGlassMaterial;
	MakeColor(BuildingGlassMaterial, FlatBase, FLinearColor(0.24f, 0.38f, 0.46f));

	if (RoadMaterial != nullptr) Roads->SetMaterial(0, RoadMaterial);
	if (RoadMaterial != nullptr)
	{
		RoadCrossroads->SetMaterial(0, RoadMaterial);
		RoadIntersections->SetMaterial(0, RoadMaterial);
		RoadEnds->SetMaterial(0, RoadMaterial);
	}
	if (SidewalkMaterial != nullptr) Sidewalks->SetMaterial(0, SidewalkMaterial);
	if (LineMaterial != nullptr) RoadLines->SetMaterial(0, LineMaterial);
	// Sostituisce tutti gli slot non supportati dei mesh importati, mantenendo
	// vetri e finiture distinguibili invece di lasciare slot scuri sul mobile.
	auto ApplyBuildingPalette = [&BuildingGlassMaterial](
		UHierarchicalInstancedStaticMeshComponent* Component,
		UMaterialInterface* Wall, UMaterialInterface* Accent)
	{
		UStaticMesh* Mesh = Component != nullptr ? Component->GetStaticMesh() : nullptr;
		if (Mesh == nullptr) return;
		const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			const FString SlotName = Slots[Index].MaterialSlotName.ToString();
			UMaterialInterface* Material = Wall;
			if (SlotName.Contains(TEXT("glass"), ESearchCase::IgnoreCase)
				|| SlotName.Contains(TEXT("window"), ESearchCase::IgnoreCase))
			{
				Material = BuildingGlassMaterial;
			}
			else if (SlotName.Contains(TEXT("trim"), ESearchCase::IgnoreCase)
				|| SlotName.Contains(TEXT("metal"), ESearchCase::IgnoreCase)
				|| SlotName.Contains(TEXT("roof"), ESearchCase::IgnoreCase))
			{
				Material = Accent;
			}
			if (Material != nullptr) Component->SetMaterial(Index, Material);
		}
	};
	UMaterialInterface* WallA = BuildingMaterials.IsValidIndex(0)
		? BuildingMaterials[0].Get() : BuildingMaterial.Get();
	UMaterialInterface* WallB = BuildingMaterials.IsValidIndex(2)
		? BuildingMaterials[2].Get() : WallA;
	UMaterialInterface* WallC = BuildingMaterials.IsValidIndex(4)
		? BuildingMaterials[4].Get() : WallA;
	UMaterialInterface* AccentA = BuildingAccentMaterials.IsValidIndex(0)
		? BuildingAccentMaterials[0].Get() : RoofMaterial.Get();
	UMaterialInterface* AccentB = BuildingAccentMaterials.IsValidIndex(1)
		? BuildingAccentMaterials[1].Get() : AccentA;
	ApplyBuildingPalette(BuildingsSmall, WallA, AccentA);
	ApplyBuildingPalette(BuildingsMedium, WallB, AccentB);
	ApplyBuildingPalette(BuildingsLarge, WallC, AccentA);
	if (RoofMaterial != nullptr) Roofs->SetMaterial(0, RoofMaterial);
	if (ParkMaterial != nullptr) Parks->SetMaterial(0, ParkMaterial);
	if (TreeMaterial != nullptr) Trees->SetMaterial(0, TreeMaterial);
	if (ParkMaterial != nullptr) Bushes->SetMaterial(0, ParkMaterial);
	if (ParkMaterial != nullptr) Grass->SetMaterial(0, ParkMaterial);
	if (VehicleMaterial != nullptr) Vehicles->SetMaterial(0, VehicleMaterial);
}

void AHuntixWorldBuilder::ClearInstances()
{
	// Il terreno non dipende dallo streaming dei chunk: viene ricostruito solo
	// quando cambiano le tile (vedi bTerrainDirty in RebuildAround).
	if (bRoadBuildInProgress)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Strade] queue reset generation=%u batch=%d/%d inner=%d added=%d total=%d"),
			RoadBuildGeneration, PendingRoadBatchIndex, PendingRoadBatches.Num(),
			PendingRoadInnerIndex, RoadBuildAddedInstances, RoadBuildTotalInstances));
	}
	TrafficLanes.Reset();
	TrafficVehicles.Reset();
	PendingRoadBatches.Empty();
	PendingRoadBatchIndex = 0;
	PendingRoadInnerIndex = 0;
	RoadBuildAddedInstances = 0;
	RoadBuildTotalInstances = 0;
	bRoadBuildInProgress = false;
	++RoadBuildGeneration;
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
		  RoadCrossroads.Get(), RoadIntersections.Get(), RoadEnds.Get(),
		  BuildingsSmall.Get(), BuildingsMedium.Get(), BuildingsLarge.Get(),
		  Roofs.Get(), Parks.Get(), Trees.Get(), Bushes.Get(), Grass.Get(), Vehicles.Get(),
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
	const FIntPoint Chunk(I, J);
	return FMath::Abs(I - CenterI) <= BuildRadiusChunks &&
		FMath::Abs(J - CenterJ) <= BuildRadiusChunks &&
		!BuiltChunks.Contains(Chunk);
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

	// Densita' tarata per Mali-G68: 450 veicoli x 20 Hz erano un grosso costo
	// CPU. 120 veicoli bastano a popolare le strade vicine.
	constexpr int32 MaxVehicles = 120;
	constexpr float MinLaneLength = 3000.f;

	for (const TArray<FVector>& LanePoints : Lanes)
	{
		if (TrafficVehicles.Num() >= MaxVehicles) break;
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

		const int32 LaneIndex = TrafficLanes.Add(MoveTemp(Lane));
		const FTrafficLane& Stored = TrafficLanes[LaneIndex];

		int32 VehiclesPerLane = 1;
		if (Stored.Length > 20000.f) VehiclesPerLane = 2;
		if (Stored.Length > 50000.f) VehiclesPerLane = 3;

		for (int32 Slot = 0; Slot < VehiclesPerLane; ++Slot)
		{
			if (TrafficVehicles.Num() >= MaxVehicles) break;

			FTrafficVehicle Vehicle;
			Vehicle.LaneIndex = LaneIndex;
			Vehicle.Distance = Random.FRandRange(0.f, Stored.Length);
			Vehicle.Speed = Random.FRandRange(700.f, 1600.f);
			Vehicle.Direction = Random.RandRange(0, 1) == 0 ? 1 : -1;
			Vehicle.InstanceIndex =
				Vehicles->AddInstance(TrafficTransform(Vehicle));
			TrafficVehicles.Add(Vehicle);
		}
	}

	UE_LOG(LogHuntix, Log,
		TEXT("Traffico Unreal: %d veicoli su %d percorsi."),
		TrafficVehicles.Num(), TrafficLanes.Num());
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
	Point.Z += VehicleMeshCenterOffsetZ;

	return FTransform(FRotator(0.f, Yaw, 0.f), Point,
		VehicleInstanceScale);
}

void AHuntixWorldBuilder::UpdateTraffic(float DeltaSeconds)
{
	if (TrafficVehicles.Num() == 0 || Vehicles == nullptr) return;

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

		Vehicles->UpdateInstanceTransform(Vehicle.InstanceIndex,
			Transform, true, false, true);
	}
}

void AHuntixWorldBuilder::TickIncrementalRoadBuild(double BudgetSeconds)
{
	if (!bRoadBuildInProgress) return;
	const uint32 GenerationAtStart = RoadBuildGeneration;
	const double Start = FPlatformTime::Seconds();
	const int32 BudgetInstancesPerTick = 3000;
	int32 AddedThisTick = 0;
	int32 ProbeInstanceIndex = INDEX_NONE;
	while (PendingRoadBatchIndex < PendingRoadBatches.Num())
	{
		FPendingRoadBatch& B = PendingRoadBatches[PendingRoadBatchIndex];
		if (B.Generation != GenerationAtStart ||
			B.Generation != RoadBuildGeneration)
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Strade] queue invalidated batch=%d/%d generation=%u expected=%u added=%d total=%d"),
				PendingRoadBatchIndex + 1, PendingRoadBatches.Num(),
				B.Generation, RoadBuildGeneration,
				RoadBuildAddedInstances, RoadBuildTotalInstances));
			PendingRoadBatches.Empty();
			PendingRoadBatchIndex = 0;
			PendingRoadInnerIndex = 0;
			RoadBuildAddedInstances = 0;
			bRoadBuildInProgress = false;
			return;
		}
		UHierarchicalInstancedStaticMeshComponent* Comp = B.Comp.Get();
		if (Comp == nullptr)
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Strade] batch skipped: component null batch=%d/%d transforms=%d"),
				PendingRoadBatchIndex + 1, PendingRoadBatches.Num(), B.Transforms.Num()));
			++PendingRoadBatchIndex;
			PendingRoadInnerIndex = 0;
			continue;
		}
		const int32 Remaining = B.Transforms.Num() - PendingRoadInnerIndex;
		if (Remaining <= 0)
		{
			++PendingRoadBatchIndex;
			PendingRoadInnerIndex = 0;
			continue;
		}
		const int32 Take = FMath::Min(Remaining, 1024);
		TArray<FTransform> Slice;
		Slice.Append(B.Transforms.GetData() + PendingRoadInnerIndex, Take);
		const int32 FirstInstanceIndex = Comp->GetInstanceCount();
		const int32 SliceStart = PendingRoadInnerIndex;
		Comp->AddInstances(Slice, false);
		if (B.ProbeTransformIndex >= SliceStart &&
			B.ProbeTransformIndex < SliceStart + Take)
		{
			ProbeInstanceIndex = FirstInstanceIndex + B.ProbeTransformIndex - SliceStart;
		}
		PendingRoadInnerIndex += Take;
		RoadBuildAddedInstances += Take;
		AddedThisTick += Take;
		if (PendingRoadInnerIndex >= B.Transforms.Num())
		{
			++PendingRoadBatchIndex;
			PendingRoadInnerIndex = 0;
		}
		if (AddedThisTick >= BudgetInstancesPerTick) break;
		if ((FPlatformTime::Seconds() - Start) >= BudgetSeconds) break;
	}
	const double Now = FPlatformTime::Seconds();
	if (bRoadBuildInProgress && Now - LastRoadProgressLogSeconds >= 2.0)
	{
		LastRoadProgressLogSeconds = Now;
		const FPendingRoadBatch* CurrentBatch =
			PendingRoadBatches.IsValidIndex(PendingRoadBatchIndex)
				? &PendingRoadBatches[PendingRoadBatchIndex] : nullptr;
		const UHierarchicalInstancedStaticMeshComponent* CurrentComp =
			CurrentBatch != nullptr ? CurrentBatch->Comp.Get() : nullptr;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Strade] progress generation=%u added=%d/%d remaining=%d batch=%d/%d inner=%d/%d frameAdded=%d frameMs=%.2f component=%s instances=%d roads=%d sidewalks=%d lines=%d grass=%d bushes=%d"),
			RoadBuildGeneration, RoadBuildAddedInstances, RoadBuildTotalInstances,
			FMath::Max(0, RoadBuildTotalInstances - RoadBuildAddedInstances),
			PendingRoadBatchIndex + 1, PendingRoadBatches.Num(),
			PendingRoadInnerIndex,
			CurrentBatch != nullptr ? CurrentBatch->Transforms.Num() : 0,
			AddedThisTick, (Now - Start) * 1000.0,
			CurrentComp != nullptr ? *CurrentComp->GetName() : TEXT("none"),
			CurrentComp != nullptr ? CurrentComp->GetInstanceCount() : 0,
			Roads ? Roads->GetInstanceCount() : 0,
			Sidewalks ? Sidewalks->GetInstanceCount() : 0,
			RoadLines ? RoadLines->GetInstanceCount() : 0,
			Grass ? Grass->GetInstanceCount() : 0,
			Bushes ? Bushes->GetInstanceCount() : 0));
	}
	if (ProbeInstanceIndex != INDEX_NONE && Roads != nullptr)
	{
		FTransform ActualTransform;
		if (Roads->GetInstanceTransform(ProbeInstanceIndex, ActualTransform, true))
		{
			const FVector WorldPosition = ActualTransform.GetLocation();
			FVector PlayerPosition = WorldPosition;
			if (UWorld* World = GetWorld())
			{
				if (APlayerController* Controller = World->GetFirstPlayerController())
				{
					if (APawn* Pawn = Controller->GetPawn())
					{
						PlayerPosition = Pawn->GetActorLocation();
					}
				}
			}
			double DemDelta = 0.0;
			bool bHasDemDelta = false;
			if (UGameInstance* GameInstance = GetWorld() != nullptr
					? GetWorld()->GetGameInstance() : nullptr)
			{
				if (UHuntixTileSubsystem* Tiles =
					GameInstance->GetSubsystem<UHuntixTileSubsystem>())
				{
					double Lat = Tiles->GetRefLat();
					double Lng = Tiles->GetRefLng();
					HuntixGeo::ToGeo(WorldPosition / 100.0,
						Tiles->GetRefLat(), Tiles->GetRefLng(), Lat, Lng);
					if (Tiles->HasElevationAt(Lat, Lng))
					{
						DemDelta = WorldPosition.Z - Tiles->GetElevationAt(Lat, Lng) * 100.0;
						bHasDemDelta = true;
					}
				}
			}
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Strade] probe rendered index=%d world=(%.1f,%.1f,%.1f) distPlayer=%.1f hasDem=%d demDelta=%.1f"),
				ProbeInstanceIndex, WorldPosition.X, WorldPosition.Y, WorldPosition.Z,
				FVector::Dist2D(WorldPosition, PlayerPosition), bHasDemDelta ? 1 : 0, DemDelta));
		}
		else
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Strade] probe transform query failed index=%d roads=%d"),
				ProbeInstanceIndex, Roads->GetInstanceCount()));
		}
	}
	if (PendingRoadBatchIndex >= PendingRoadBatches.Num())
	{
		bRoadBuildInProgress = false;
		const double Ms = (FPlatformTime::Seconds() - RoadBuildStartSeconds) * 1000.0;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Strade] build complete: instances=%d/%d batches=%d totalMs=%.1f roads=%d sidewalks=%d lines=%d grass=%d bushes=%d mesh=%s"),
			RoadBuildAddedInstances, RoadBuildTotalInstances, PendingRoadBatches.Num(), Ms,
			Roads ? Roads->GetInstanceCount() : 0,
			Sidewalks ? Sidewalks->GetInstanceCount() : 0,
			RoadLines ? RoadLines->GetInstanceCount() : 0,
			Grass ? Grass->GetInstanceCount() : 0,
			Bushes ? Bushes->GetInstanceCount() : 0,
			(Roads && Roads->GetStaticMesh()) ? *Roads->GetStaticMesh()->GetPathName() : TEXT("NULL")));
		PendingRoadBatches.Empty();
		PendingRoadBatchIndex = 0;
		PendingRoadInnerIndex = 0;
	}
}

void AHuntixWorldBuilder::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickIncrementalRoadBuild(0.002);
	UpdateTraffic(DeltaSeconds);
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
	const int64 Key = (static_cast<int64>(FMath::RoundToInt(Lat * 100000.0)) << 32)
		^ (static_cast<int64>(FMath::RoundToInt(Lng * 100000.0)) & 0xffffffffLL);
	if (const float* Cached = ElevationCache.Find(Key))
	{
		return *Cached;
	}
	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	const UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	const float Z = Tiles != nullptr && Tiles->HasElevationAt(Lat, Lng)
		? static_cast<float>(Tiles->GetElevationAt(Lat, Lng)) : 0.f;
	ElevationCache.Add(Key, Z);
	return Z;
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
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[WorldBuilder] terreno SKIP key=%s ele=%d rows=%d cols=%d values=%d"),
			*Geo.Key, Geo.bHasElevation ? 1 : 0,
			Geo.EleRows, Geo.EleCols, Geo.Elevation.Num()));
		return false;
	}

	const int32 VertexCount = Rows * Cols;
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	Vertices.SetNumUninitialized(VertexCount);
	Normals.SetNumUninitialized(VertexCount);
	UVs.SetNumUninitialized(VertexCount);

	// Il DEM rappresenta terreno naturale, non il volume interno della villa:
	// senza una cutout, la mesh puo' restare sopra slab e gradini e diventare
	// il pavimento restituito dai ground trace. Abbassiamo il terreno sotto
	// l'impronta e lo raccordiamo ai bordi per evitare una parete verticale.
	double HouseLat = 0.0;
	double HouseLng = 0.0;
	double CutoutElevationMeters = TNumericLimits<double>::Lowest();
	bool bHasHouseCutout = false;
	if (UGameInstance* GameInstance = GetWorld() != nullptr
			? GetWorld()->GetGameInstance() : nullptr)
	{
		if (UHuntixTileSubsystem* Tiles =
			GameInstance->GetSubsystem<UHuntixTileSubsystem>())
		{
			HouseLat = Tiles->GetRefLat() + 0.00018;
			HouseLng = Tiles->GetRefLng() + 0.00018;
			double MaxHouseDem = TNumericLimits<double>::Lowest();
			for (double X = -15.5; X <= 15.5 + 0.01; X += 1.0)
			{
				for (double Y = -10.5; Y <= 10.5 + 0.01; Y += 1.0)
				{
					double Lat = HouseLat;
					double Lng = HouseLng;
					HuntixGeo::ToGeo(FVector(X, Y, 0.f),
						HouseLat, HouseLng, Lat, Lng);
					MaxHouseDem = FMath::Max(MaxHouseDem, ElevationAt(Lat, Lng));
				}
			}
			if (MaxHouseDem > TNumericLimits<double>::Lowest())
			{
				CutoutElevationMeters = MaxHouseDem - 1.0;
				bHasHouseCutout = true;
			}
		}
	}
	const FVector HouseLocal = bHasHouseCutout
		? ToLocal(HouseLat, HouseLng, 0.f) : FVector::ZeroVector;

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
			double FinalElevation = Elevation;
			if (bHasHouseCutout)
			{
				const FVector VertexLocal = ToLocal(Lat, Lng, 0.f);
				const float DX = FMath::Abs(VertexLocal.X - HouseLocal.X) / 100.f;
				const float DY = FMath::Abs(VertexLocal.Y - HouseLocal.Y) / 100.f;
				if (DX <= 15.5f && DY <= 10.5f)
				{
					const float PadDistance = FMath::Max(
						FMath::Max(DX - 13.0f, 0.f) / 2.5f,
						FMath::Max(DY - 8.0f, 0.f) / 2.5f);
					const float Blend0 = FMath::Clamp(PadDistance, 0.f, 1.f);
					const float Blend = Blend0 * Blend0 * (3.f - 2.f * Blend0);
					FinalElevation = FMath::Lerp(
						CutoutElevationMeters, Elevation, Blend);
				}
			}
			const int32 Index = Row * Cols + Col;
			Vertices[Index] = ToLocal(Lat, Lng,
				static_cast<float>(FinalElevation * 100.0));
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
	int32 RoadPiecesOutsideRing = 0;
	int32 BuildingCount = 0;
	int32 RoofCount = 0;
	int32 ParkCount = 0;
	int32 ParkGrassCount = 0;
	int32 ParkBushCount = 0;
	int32 TreeCount = 0;
	int32 RoadsideGrassCount = 0;
	int32 RoadsideBushCount = 0;
	int32 LandmarkBuildingsSkipped = 0;
	int32 StarterBuildingsSkipped = 0;
	TArray<TArray<FVector>> TrafficCandidates;
	TArray<FTransform> RoadBatch;
	RoadBatch.Reserve(16384);
	TArray<FTransform> SidewalkBatch;
	SidewalkBatch.Reserve(4096);
	TArray<FTransform> LineBatch;
	LineBatch.Reserve(2048);
	TArray<FTransform> BushBatch;
	BushBatch.Reserve(2048);
	TArray<FTransform> GrassBatch;
	GrassBatch.Reserve(4096);
	const bool bHasGrassMesh = Grass && Grass->GetStaticMesh() != nullptr;
	const bool bHasBushMesh = Bushes && Bushes->GetStaticMesh() != nullptr;
	const double PrepStart = FPlatformTime::Seconds();
	const double StarterHouseLat = Tiles->GetRefLat() + 0.00018;
	const double StarterHouseLng = Tiles->GetRefLng() + 0.00018;
	auto HasElevationAt = [&](double Lat, double Lng)
	{
		return Tiles != nullptr && Tiles->HasElevationAt(Lat, Lng);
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

	for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
	{
		for (const FHuntixRoadRec& Road : Geo.RoadShapes)
		{
			const float Width = RoadWidth(Road.Highway);
			const bool bDrivable = IsDrivableRoad(Road.Highway);
			auto SegmentCrossesStarterFootprint = [&](const FHuntixGeoPoint& P0,
				const FHuntixGeoPoint& P1)
			{
				const FVector Start = HuntixGeo::ToLocal(
					P0.Lat, P0.Lng, StarterHouseLat, StarterHouseLng);
				const FVector End = HuntixGeo::ToLocal(
					P1.Lat, P1.Lng, StarterHouseLat, StarterHouseLng);
				const float SegmentLength = FVector::Dist2D(Start, End);
				const int32 Samples = FMath::Max(1,
					FMath::CeilToInt(SegmentLength / 2.0f));
				const double RoadHalfWidth = Width * 0.5;
				int32 NeighborCount = 0;
				const HuntixPlaces::FStarterNeighborFootprint* Neighbors =
					HuntixPlaces::StarterNeighborFootprints(NeighborCount);
				for (int32 SampleIndex = 0; SampleIndex <= Samples; ++SampleIndex)
				{
					const FVector Point = FMath::Lerp(Start, End,
						static_cast<float>(SampleIndex) / Samples);
					if (FMath::Abs(Point.X) <= HuntixPlaces::StarterHouseHalfWidthM
						+ 2.5f + RoadHalfWidth
						&& FMath::Abs(Point.Y) <= HuntixPlaces::StarterHouseHalfDepthM
						+ 2.5f + RoadHalfWidth)
					{
						return true;
					}
					for (int32 NeighborIndex = 0; NeighborIndex < NeighborCount;
						++NeighborIndex)
					{
						const HuntixPlaces::FStarterNeighborFootprint& Neighbor =
							Neighbors[NeighborIndex];
						if (FMath::Abs(Point.X - Neighbor.OffsetXM)
							<= Neighbor.HalfWidthM + 2.5 + RoadHalfWidth
							&& FMath::Abs(Point.Y - Neighbor.OffsetYM)
							<= Neighbor.HalfDepthM + 2.5 + RoadHalfWidth)
						{
							return true;
						}
					}
				}
				return false;
			};
			constexpr float GrassSpacing = 1800.f;
			constexpr float BushSpacing = 6500.f;
			float GrassDistanceToNext = GrassSpacing;
			float BushDistanceToNext = BushSpacing;
			TArray<FVector> Lane;
			// Per il nome strada: teniamo il segmento piu' lungo nel raggio.
			float BestLabelLen = 0.f;
			FVector BestLabelMid = FVector::ZeroVector;
			float BestLabelYaw = 0.f;
			for (int32 Index = 1; Index < Road.Points.Num(); ++Index)
			{
				const FHuntixGeoPoint& P0 = Road.Points[Index - 1];
				const FHuntixGeoPoint& P1 = Road.Points[Index];
				if (!HasElevationAt(P0.Lat, P0.Lng) ||
					!HasElevationAt(P1.Lat, P1.Lng))
				{
					++RoadPiecesOutsideRing;
					continue;
				}
				int32 I0 = 0;
				int32 J0 = 0;
				int32 I1 = 0;
				int32 J1 = 0;
				HuntixGeo::ChunkIndex(P0.Lat, P0.Lng, I0, J0);
				HuntixGeo::ChunkIndex(P1.Lat, P1.Lng, I1, J1);
				const bool bOutsideBuildBounds =
					FMath::Max(I0, I1) < CenterI - BuildRadiusChunks
					|| FMath::Min(I0, I1) > CenterI + BuildRadiusChunks
					|| FMath::Max(J0, J1) < CenterJ - BuildRadiusChunks
					|| FMath::Min(J0, J1) > CenterJ + BuildRadiusChunks;
				if (bOutsideBuildBounds)
				{
					++RoadPiecesOutsideRing;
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
				if (Length < 100.f)
				{
					++RoadTooShort;
					continue;
				}

				FVector Mid = (A + B) * 0.5f;
				Mid.Z = (A.Z + B.Z) * 0.5f;
				const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
				const FRotator SegmentRot(0.f, Yaw, 0.f);
				UStaticMesh* RoadMesh = Roads->GetStaticMesh();
				float PieceLenCm=1000.f, PieceWidthCm=1000.f, PieceHeightCm=20.f;
				if (RoadMesh){ const FVector Ext=RoadMesh->GetBounds().BoxExtent*2.f; if(Ext.X>1.f)PieceLenCm=Ext.X; if(Ext.Y>1.f)PieceWidthCm=Ext.Y; if(Ext.Z>1.f)PieceHeightCm=Ext.Z; }
				const float ScaleY = PieceWidthCm>1.f ? ((Width*100.f)/PieceWidthCm) : 1.f;
				const float ScaleZ = PieceHeightCm>1.f ? FMath::Clamp((RoadThickness*100.f)/PieceHeightCm,0.2f,2.0f) : 1.f;
				const int32 PieceCount = FMath::Max(1,
					FMath::CeilToInt(Length /
						FMath::Max(PieceLenCm, MaxRoadPieceLengthCm)));
				auto GetJoinExtension = [&](int32 VertexIndex)
				{
					const float HalfRoadWidth = Width * 50.f;
					if (VertexIndex <= 0 || VertexIndex >= Road.Points.Num() - 1)
					{
						return HalfRoadWidth;
					}

					const FHuntixGeoPoint& Previous = Road.Points[VertexIndex - 1];
					const FHuntixGeoPoint& Vertex = Road.Points[VertexIndex];
					const FHuntixGeoPoint& Next = Road.Points[VertexIndex + 1];
					const FVector PrevLocal = ToLocal(Previous.Lat, Previous.Lng, 0.f);
					const FVector VertexLocal = ToLocal(Vertex.Lat, Vertex.Lng, 0.f);
					const FVector NextLocal = ToLocal(Next.Lat, Next.Lng, 0.f);
					const FVector Incoming = (VertexLocal - PrevLocal).GetSafeNormal2D();
					const FVector Outgoing = (NextLocal - VertexLocal).GetSafeNormal2D();
					if (Incoming.IsNearlyZero() || Outgoing.IsNearlyZero())
					{
						return HalfRoadWidth;
					}

					const float TurnCos = FMath::Clamp(
						FVector::DotProduct(Incoming, Outgoing), -0.99f, 1.f);
					const float Miter = HalfRoadWidth
						* FMath::Tan(FMath::Acos(TurnCos) * 0.5f);
					return FMath::Clamp(Miter, 2.f, HalfRoadWidth * 4.f);
				};
				const float RoadStartJoinExtension = GetJoinExtension(Index - 1);
				const float RoadEndJoinExtension = GetJoinExtension(Index);
				const float HalfRoadWidth = Width * 50.f;
				const float SidewalkStartJoinExtension = HalfRoadWidth > KINDA_SMALL_NUMBER
					? RoadStartJoinExtension * (125.f / HalfRoadWidth) : 125.f;
				const float SidewalkEndJoinExtension = HalfRoadWidth > KINDA_SMALL_NUMBER
					? RoadEndJoinExtension * (125.f / HalfRoadWidth) : 125.f;
				auto SampleRoadPoint = [&](float Alpha)
				{
					const double SampleLat = FMath::Lerp(P0.Lat, P1.Lat,
						static_cast<double>(Alpha));
					const double SampleLng = FMath::Lerp(P0.Lng, P1.Lng,
						static_cast<double>(Alpha));
					return ToLocal(SampleLat, SampleLng,
						ElevationAt(SampleLat, SampleLng) * 100.f + RoadZ);
				};
				const bool bBuildSidewalks = bDrivable && Width >= 5.f && Length >= 500.f;
				const bool bBuildCenterLine = bDrivable && Width >= 6.f && Length >= 600.f;
				bool bHasPieceInBuildRing = false;
				for (int32 PieceIndex = 0; PieceIndex < PieceCount; ++PieceIndex)
				{
					const float Alpha0 = static_cast<float>(PieceIndex) / PieceCount;
					const float Alpha1 = static_cast<float>(PieceIndex + 1) / PieceCount;
					const FHuntixGeoPoint PieceGeoA{
						FMath::Lerp(P0.Lat, P1.Lat, static_cast<double>(Alpha0)),
						FMath::Lerp(P0.Lng, P1.Lng, static_cast<double>(Alpha0))};
					const FHuntixGeoPoint PieceGeoB{
						FMath::Lerp(P0.Lat, P1.Lat, static_cast<double>(Alpha1)),
						FMath::Lerp(P0.Lng, P1.Lng, static_cast<double>(Alpha1))};
					if (SegmentCrossesStarterFootprint(PieceGeoA, PieceGeoB))
					{
						++RoadPiecesOutsideRing;
						if (bDrivable && Lane.Num() >= 2)
						{
							TrafficCandidates.Add(MoveTemp(Lane));
						}
						Lane.Reset();
						continue;
					}
					const FVector PieceA = PieceIndex == 0 ? A : SampleRoadPoint(Alpha0);
					const FVector PieceB = PieceIndex == PieceCount - 1
						? B : SampleRoadPoint(Alpha1);
					const FVector PieceDelta = PieceB - PieceA;
					const float PieceLength = PieceDelta.Size2D();
					if (PieceLength < 1.f) continue;

					const float PieceYaw = FMath::RadiansToDegrees(
						FMath::Atan2(PieceDelta.Y, PieceDelta.X));
					const float PiecePitch = FMath::RadiansToDegrees(
						FMath::Atan2(PieceDelta.Z, PieceLength));
					const FRotator PieceRotation(PiecePitch, PieceYaw, 0.f);
					const FVector PieceDir = PieceDelta.GetSafeNormal2D();
					FVector PieceMid = (PieceA + PieceB) * 0.5f;
					PieceMid.Z = (PieceA.Z + PieceB.Z) * 0.5f;
					const float PieceAlpha = (Alpha0 + Alpha1) * 0.5f;
					const double PieceLat = FMath::Lerp(P0.Lat, P1.Lat,
						static_cast<double>(PieceAlpha));
					const double PieceLng = FMath::Lerp(P0.Lng, P1.Lng,
						static_cast<double>(PieceAlpha));
					int32 PieceI = 0;
					int32 PieceJ = 0;
					HuntixGeo::ChunkIndex(PieceLat, PieceLng, PieceI, PieceJ);
					if (!InBuildRing(PieceI, PieceJ))
					{
						++RoadPiecesOutsideRing;
						if (bDrivable && Lane.Num() >= 2)
						{
							TrafficCandidates.Add(MoveTemp(Lane));
						}
						Lane.Reset();
						continue;
					}
					bHasPieceInBuildRing = true;

					// Usa la lunghezza nominale della mesh come passo: ogni tratto
					// segue il DEM invece di stirare una sola mesh su lunghi segmenti.
					const float RoadStartExtension = PieceIndex == 0
						? RoadStartJoinExtension : 2.f;
					const float RoadEndExtension = PieceIndex == PieceCount - 1
						? RoadEndJoinExtension : 2.f;
					const float RoadPieceLength = PieceLength
						+ RoadStartExtension + RoadEndExtension;
					const FVector RoadCenter = PieceMid + PieceDir
						* ((RoadEndExtension - RoadStartExtension) * 0.5f);
					const float ScaleX = PieceLenCm > 1.f
						? RoadPieceLength / PieceLenCm : 1.f;
					RoadBatch.Add(FTransform(PieceRotation, RoadCenter,
						FVector(ScaleX, ScaleY, ScaleZ)));
					++RoadSegments;

					if (RoadSegments == 1)
					{
						FHuntixAndroidBridge::Diag(FString::Printf(
							TEXT("[Strade] modular hw=%s mid=(%.0f,%.0f,%.0f) len=%.0f piece=%.0f w=%.1f grade=%.1f%% pitch=%.2f mesh=%s"),
							*Road.Highway, PieceMid.X, PieceMid.Y, PieceMid.Z,
							Length, PieceLength, Width,
							PieceLength > KINDA_SMALL_NUMBER
								? PieceDelta.Z / PieceLength * 100.f : 0.f,
							PiecePitch,
							(Roads && Roads->GetStaticMesh())
								? *Roads->GetStaticMesh()->GetPathName() : TEXT("NULL")));
					}

					if (bBuildSidewalks)
					{
						const float SideOffsetM = Width * 0.5f + 1.25f;
						const FVector SideAcross(0.f, SideOffsetM * 100.f, 0.f);
						const FVector SideShift = PieceRotation.RotateVector(SideAcross);
						const float SideStartExtension = PieceIndex == 0
							? SidewalkStartJoinExtension : 2.f;
						const float SideEndExtension = PieceIndex == PieceCount - 1
							? SidewalkEndJoinExtension : 2.f;
						const float SidePieceLength = PieceLength
							+ SideStartExtension + SideEndExtension;
						const FVector SideCenter = PieceMid + PieceDir
							* ((SideEndExtension - SideStartExtension) * 0.5f);
						FVector SideScale(SidePieceLength * 0.01f, 2.5f, 0.16f);
						if (UStaticMesh* SidewalkMesh = Sidewalks->GetStaticMesh())
						{
							const FVector SideExt = SidewalkMesh->GetBounds().BoxExtent * 2.f;
							SideScale.X = SideExt.X > 1.f ? SidePieceLength / SideExt.X : SideScale.X;
							SideScale.Y = SideExt.Y > 1.f ? 250.f / SideExt.Y : SideScale.Y;
							SideScale.Z = SideExt.Z > 1.f ? 20.f / SideExt.Z : SideScale.Z;
						}
						const float SideGroundZ = SideCenter.Z + 3.f;
						const FVector SidePosition = SideCenter
							+ FVector(0.f, 0.f, SideGroundZ - SideCenter.Z);
						SidewalkBatch.Add(FTransform(PieceRotation,
							SidePosition + SideShift, SideScale));
						SidewalkBatch.Add(FTransform(PieceRotation,
							SidePosition - SideShift, SideScale));
					}

					if (bBuildCenterLine)
					{
						const float LineLength = PieceLength + 2.f;
						LineBatch.Add(FTransform(PieceRotation,
							PieceMid + PieceRotation.RotateVector(FVector(0.f, 0.f, 11.5f)),
							FVector(LineLength * 0.01f, 0.18f, 0.03f)));
					}

					if (bDrivable)
					{
						if (Lane.Num() == 0 || !Lane.Last().Equals(PieceA, 2.f))
						{
							Lane.Add(PieceA);
						}
						Lane.Add(PieceB);
					}
				}
				if (!bHasPieceInBuildRing) continue;

				// Sample road verges by travelled distance rather than random
				// per-segment hashes, which could yield no instances at all.
				if (bDrivable)
				{
					if (bHasGrassMesh)
					{
						const FBoxSphereBounds Bounds = Grass->GetStaticMesh()->GetBounds();
						const float MeshHeight = Bounds.BoxExtent.Z * 2.f;
						const float Scale = MeshHeight > 1.f
							? FMath::Clamp(65.f / MeshHeight, 0.5f, 1.5f) : 1.f;
						const float MeshMinZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
						const float EdgeOffset = Width * 50.f + 340.f;
						const FVector Across(
							-FMath::Sin(FMath::DegreesToRadians(Yaw)) * EdgeOffset,
							FMath::Cos(FMath::DegreesToRadians(Yaw)) * EdgeOffset, 0.f);
						for (float Distance = GrassDistanceToNext;
							Distance < Length; Distance += GrassSpacing)
						{
							const float Alpha = Distance / Length;
							const double SampleLat = FMath::Lerp(P0.Lat, P1.Lat,
								static_cast<double>(Alpha));
							const double SampleLng = FMath::Lerp(P0.Lng, P1.Lng,
								static_cast<double>(Alpha));
							int32 SampleI = 0;
							int32 SampleJ = 0;
							HuntixGeo::ChunkIndex(SampleLat, SampleLng, SampleI, SampleJ);
							if (!InBuildRing(SampleI, SampleJ)) continue;
							const FVector Sample = ToLocal(SampleLat, SampleLng,
								ElevationAt(SampleLat, SampleLng) * 100.f);
							const FVector Base = Sample - FVector(0.f, 0.f, MeshMinZ * Scale);
							GrassBatch.Add(FTransform(SegmentRot, Base + Across, FVector(Scale)));
							GrassBatch.Add(FTransform(SegmentRot, Base - Across, FVector(Scale)));
							RoadsideGrassCount += 2;
						}
						float NextGrassDistance = GrassDistanceToNext;
						while (NextGrassDistance < Length) NextGrassDistance += GrassSpacing;
						GrassDistanceToNext = NextGrassDistance - Length;
					}
					if (bHasBushMesh)
					{
						const FBoxSphereBounds Bounds = Bushes->GetStaticMesh()->GetBounds();
						const float BushHeight = Bounds.BoxExtent.Z * 2.f;
						const float Scale = BushHeight > 1.f
							? FMath::Clamp(200.f / BushHeight, 0.5f, 2.5f) : 1.f;
						const float MeshMinZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
						const float EdgeOffset = Width * 50.f + 480.f;
						const FVector Across(
							-FMath::Sin(FMath::DegreesToRadians(Yaw)) * EdgeOffset,
							FMath::Cos(FMath::DegreesToRadians(Yaw)) * EdgeOffset, 0.f);
						for (float Distance = BushDistanceToNext;
							Distance < Length; Distance += BushSpacing)
						{
							const float Alpha = Distance / Length;
							const double SampleLat = FMath::Lerp(P0.Lat, P1.Lat,
								static_cast<double>(Alpha));
							const double SampleLng = FMath::Lerp(P0.Lng, P1.Lng,
								static_cast<double>(Alpha));
							int32 SampleI = 0;
							int32 SampleJ = 0;
							HuntixGeo::ChunkIndex(SampleLat, SampleLng, SampleI, SampleJ);
							if (!InBuildRing(SampleI, SampleJ)) continue;
							const FVector Sample = ToLocal(SampleLat, SampleLng,
								ElevationAt(SampleLat, SampleLng) * 100.f);
							const FVector Base = Sample - FVector(0.f, 0.f, MeshMinZ * Scale);
							BushBatch.Add(FTransform(SegmentRot, Base + Across, FVector(Scale)));
							BushBatch.Add(FTransform(SegmentRot, Base - Across, FVector(Scale)));
							RoadsideBushCount += 2;
						}
						float NextBushDistance = BushDistanceToNext;
						while (NextBushDistance < Length) NextBushDistance += BushSpacing;
						BushDistanceToNext = NextBushDistance - Length;
					}
				}

				if (Length > BestLabelLen)
				{
					BestLabelLen = Length;
					BestLabelMid = Mid;
					BestLabelYaw = Yaw;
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

		// Ricostruisce le giunzioni una sola volta, dopo aver visitato tutte le
		// tile; componenti posseduti dall'attore evitano puntatori statici obsoleti.
		if (Tiles->GetLoadedGeos().Num() > 0 &&
			Geo.Key == Tiles->GetLoadedGeos().Last().Key)
		{
			UHierarchicalInstancedStaticMeshComponent* CrossComp = RoadCrossroads;
			UHierarchicalInstancedStaticMeshComponent* InterComp = RoadIntersections;
			UHierarchicalInstancedStaticMeshComponent* EndComp = RoadEnds;
			CrossComp->ClearInstances();
			InterComp->ClearInstances();
			EndComp->ClearInstances();
			struct FNodeInfo
			{
				FVector Pos = FVector::ZeroVector;
				FVector Dir = FVector::ZeroVector;
				float SlopeXX = 0.f;
				float SlopeXY = 0.f;
				float SlopeYY = 0.f;
				float SlopeXZ = 0.f;
				float SlopeYZ = 0.f;
				FIntPoint Chunk = FIntPoint(0, 0);
				int32 Degree = 0;
				float Width = 6.f;
				bool bUsed = false;
			};
			TMap<int64,FNodeInfo> Nodes;
			auto Key=[&](const FHuntixGeoPoint& P){ return ((int64)FMath::RoundToInt(P.Lat*100000.0)*1000000LL + (int64)FMath::RoundToInt(P.Lng*100000.0)); };
			auto AddNode=[&](const FHuntixGeoPoint& P, const FHuntixGeoPoint& Other, float WidthM){
				FNodeInfo& N = Nodes.FindOrAdd(Key(P));
				N.Degree++; N.Width = FMath::Max(N.Width, WidthM);
				HuntixGeo::ChunkIndex(P.Lat, P.Lng, N.Chunk.X, N.Chunk.Y);
				N.Pos = ToLocal(P.Lat,P.Lng, ElevationAt(P.Lat,P.Lng)*100.f + RoadZ);
				const FVector D = ToLocal(Other.Lat,Other.Lng,
					ElevationAt(Other.Lat,Other.Lng)*100.f + RoadZ) - N.Pos;
				if (!FVector2D(D.X, D.Y).IsNearlyZero())
				{
					N.Dir += D.GetSafeNormal2D();
					N.SlopeXX += D.X * D.X;
					N.SlopeXY += D.X * D.Y;
					N.SlopeYY += D.Y * D.Y;
					N.SlopeXZ += D.X * D.Z;
					N.SlopeYZ += D.Y * D.Z;
				}
			};
			auto NodeRotation = [](const FNodeInfo& N, bool bReverse)
			{
				const float Regularization = FMath::Max(1.f,
					(N.SlopeXX + N.SlopeYY) * 1.e-4f);
				const float XX = N.SlopeXX + Regularization;
				const float YY = N.SlopeYY + Regularization;
				const float Det = XX * YY - N.SlopeXY * N.SlopeXY;
				float GradeX = 0.f;
				float GradeY = 0.f;
				if (Det > KINDA_SMALL_NUMBER)
				{
					GradeX = (N.SlopeXZ * YY - N.SlopeYZ * N.SlopeXY) / Det;
					GradeY = (N.SlopeYZ * XX - N.SlopeXZ * N.SlopeXY) / Det;
				}
				const FVector Normal = FVector(-GradeX, -GradeY, 1.f).GetSafeNormal();
				FVector Forward = N.Dir.IsNearlyZero()
					? FVector::ForwardVector : N.Dir.GetSafeNormal2D();
				if (bReverse) Forward *= -1.f;
				return FRotationMatrix::MakeFromXZ(Forward, Normal).Rotator();
			};
			for (const FHuntixTileGeo& JunctionGeo : Tiles->GetLoadedGeos())
			{
				for (const FHuntixRoadRec& R : JunctionGeo.RoadShapes)
				{
					if (R.Points.Num() < 2 || !IsDrivableRoad(R.Highway)) continue;
					if (!HasElevationAt(R.Points[0].Lat, R.Points[0].Lng) ||
						!HasElevationAt(R.Points.Last().Lat, R.Points.Last().Lng))
					{
						continue;
					}
					AddNode(R.Points[0], R.Points[1], RoadWidth(R.Highway));
					AddNode(R.Points.Last(), R.Points[R.Points.Num()-2], RoadWidth(R.Highway));
				}
			}
			TArray<FTransform> CrossBatch; TArray<FTransform> InterBatch; TArray<FTransform> EndBatch;
			for (auto& It : Nodes) {
				FNodeInfo& N = It.Value; if (N.bUsed || N.Degree < 3) continue;
				if (FMath::Abs(N.Chunk.X - CenterI) > BuildRadiusChunks ||
					FMath::Abs(N.Chunk.Y - CenterJ) > BuildRadiusChunks) continue;
				UHierarchicalInstancedStaticMeshComponent* C = (N.Degree >= 4 ? CrossComp : InterComp);
				UStaticMesh* M = C ? C->GetStaticMesh() : nullptr; if (!C || !M) continue;
				const FVector Ext = M->GetBounds().BoxExtent * 2.f;
				const float Sxy = Ext.X>1.f ? (N.Width*100.f/Ext.X) : 1.f;
				const float Sz = Ext.Z>1.f ? FMath::Clamp((RoadThickness*100.f)/Ext.Z,0.2f,2.f) : 1.f;
				(N.Degree >= 4 ? CrossBatch : InterBatch).Add(
					FTransform(NodeRotation(N, false), N.Pos, FVector(Sxy,Sxy,Sz)));
				++RoadSegments; N.bUsed=true;
			}
			for (auto& It : Nodes) {
				FNodeInfo& N = It.Value; if (N.bUsed || N.Degree != 1 || !EndComp || !EndComp->GetStaticMesh()) continue;
				if (FMath::Abs(N.Chunk.X - CenterI) > BuildRadiusChunks ||
					FMath::Abs(N.Chunk.Y - CenterJ) > BuildRadiusChunks) continue;
				// Le mesh di "road end" Kenney sono cap terminali 3D, ma quando
				// un nodo OSM termina in una zona densa vengono generate a
				// migliaia e possono apparire come pareti/blocchi fuori scala.
				// Il modulo rectilineo ha gia' la propria estensione al nodo:
				// non creare geometria terminale aggiuntiva.
				continue;
			}
			if (CrossComp && CrossBatch.Num() > 0) CrossComp->AddInstances(CrossBatch, false);
			if (InterComp && InterBatch.Num() > 0) InterComp->AddInstances(InterBatch, false);
			if (EndComp && EndBatch.Num() > 0) EndComp->AddInstances(EndBatch, false);
			FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Strade] junctions: cross=%d inter=%d end=%d meshCross=%s meshInter=%s meshEnd=%s"),
				CrossBatch.Num(), InterBatch.Num(), EndBatch.Num(),
				(CrossComp && CrossComp->GetStaticMesh()) ? *CrossComp->GetStaticMesh()->GetPathName() : TEXT("NULL"),
				(InterComp && InterComp->GetStaticMesh()) ? *InterComp->GetStaticMesh()->GetPathName() : TEXT("NULL"),
				(EndComp && EndComp->GetStaticMesh()) ? *EndComp->GetStaticMesh()->GetPathName() : TEXT("NULL")));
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
			if (!HasElevationAt(Lat, Lng))
			{
				continue;
			}
			int32 I = 0;
			int32 J = 0;
			HuntixGeo::ChunkIndex(Lat, Lng, I, J);
			if (!InBuildRing(I, J)) continue;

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
			if (!HasElevationAt(Lat, Lng))
			{
				continue;
			}
			int32 I = 0;
			int32 J = 0;
			HuntixGeo::ChunkIndex(Lat, Lng, I, J);
			if (!InBuildRing(I, J)) continue;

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

			TArray<FVector2D> ParkLocalPolygon;
			ParkLocalPolygon.Reserve(Park.Polygon.Num());
			for (const FHuntixGeoPoint& Point : Park.Polygon)
			{
				const FVector LocalPoint = HuntixGeo::ToLocal(
					Point.Lat, Point.Lng, Lat, Lng);
				ParkLocalPolygon.Add(FVector2D(LocalPoint.X, LocalPoint.Y));
			}

			if (Grass && Grass->GetStaticMesh())
			{
				const float StepM = FMath::Clamp(
					FMath::Max(Width, Depth) * 0.25f, 2.f, 12.f);
				const FBoxSphereBounds Bounds = Grass->GetStaticMesh()->GetBounds();
				const float MeshHeight = Bounds.BoxExtent.Z * 2.f;
				const float Scale = MeshHeight > 1.f
					? FMath::Clamp(65.f / MeshHeight, 0.5f, 1.5f) : 1.f;
				const float MeshMinZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
				for (float Oy = -Depth * 0.5f + StepM * 0.5f;
					Oy < Depth * 0.5f; Oy += StepM)
				{
					for (float Ox = -Width * 0.5f + StepM * 0.5f;
						Ox < Width * 0.5f; Ox += StepM)
					{
						const float Jitter = FMath::Sin((Ox + Oy + 2.f) * 3.7f)
							* StepM * 0.15f;
						const FVector2D Candidate(Ox + Jitter, Oy - Jitter);
						if (!PointInPolygon(Candidate, ParkLocalPolygon)) continue;

						double SampleLat = Lat;
						double SampleLng = Lng;
						HuntixGeo::ToGeo(FVector(Candidate.X, Candidate.Y, 0.f),
							Lat, Lng, SampleLat, SampleLng);
						if (!HasElevationAt(SampleLat, SampleLng)) continue;
						const float SampleGroundZ = ElevationAt(SampleLat, SampleLng) * 100.f;
						const float Yaw = FMath::Fmod(
							FMath::Abs(Ox * 17.f + Oy * 31.f), 360.f);
						Grass->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f),
							ToLocal(SampleLat, SampleLng,
								SampleGroundZ - MeshMinZ * Scale),
							FVector(Scale)));
						++ParkGrassCount;
					}
				}
			}
			if (Bushes && Bushes->GetStaticMesh() && Width >= 12.f && Depth >= 12.f)
			{
				const FBoxSphereBounds Bounds = Bushes->GetStaticMesh()->GetBounds();
				const float Height = Bounds.BoxExtent.Z * 2.f;
				const float Scale = Height > 1.f ? FMath::Clamp(220.f / Height, 0.5f, 2.5f) : 1.f;
				const float MinZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
				for (int32 P = 0; P < 4; ++P)
				{
					const float Ox = (P & 1) ? 0.38f : -0.38f;
					const float Oy = (P & 2) ? 0.38f : -0.38f;
					const FVector2D Candidate(Ox * Width, Oy * Depth);
					if (!PointInPolygon(Candidate, ParkLocalPolygon)) continue;
					double SampleLat = Lat;
					double SampleLng = Lng;
					HuntixGeo::ToGeo(FVector(Candidate.X, Candidate.Y, 0.f),
						Lat, Lng, SampleLat, SampleLng);
					const float SampleGroundZ = ElevationAt(SampleLat, SampleLng) * 100.f;
					Bushes->AddInstance(FTransform(FRotator::ZeroRotator,
						ToLocal(SampleLat, SampleLng, SampleGroundZ - MinZ * Scale),
						FVector(Scale)));
					++ParkBushCount;
				}
			}
			++ParkCount;
		}

		UStaticMesh* TreeMesh = Trees->GetStaticMesh();
		if (TreeMesh != nullptr)
		{
			const FBoxSphereBounds TreeBounds = TreeMesh->GetBounds();
			const float TreeHeight = TreeBounds.BoxExtent.Z * 2.f;
			if (TreeHeight > KINDA_SMALL_NUMBER)
			{
				const float Scale = 450.f / TreeHeight;
				const float MeshMinZ = TreeBounds.Origin.Z - TreeBounds.BoxExtent.Z;
				for (const FHuntixGeoPoint& Tree : Geo.Trees)
				{
					if (!HasElevationAt(Tree.Lat, Tree.Lng)) continue;
					int32 I = 0;
					int32 J = 0;
					HuntixGeo::ChunkIndex(Tree.Lat, Tree.Lng, I, J);
					if (!InBuildRing(I, J)) continue;

					const float GroundZ = ElevationAt(Tree.Lat, Tree.Lng) * 100.f;
					const FTransform Transform(FRotator::ZeroRotator,
						ToLocal(Tree.Lat, Tree.Lng, GroundZ - MeshMinZ * Scale),
						FVector(Scale));
					Trees->AddInstance(Transform);
					++TreeCount;
				}
			}
		}
	}

	const int32 NewRoadCount = RoadBatch.Num();
	const int32 NewSidewalkCount = SidewalkBatch.Num();
	const int32 NewLineCount = LineBatch.Num();
	const int32 NewGrassCount = GrassBatch.Num();
	const int32 NewBushCount = BushBatch.Num();
	const int32 NewTotal = NewRoadCount + NewSidewalkCount + NewLineCount
		+ NewBushCount + NewGrassCount;
	int32 RoadProbeTransformIndex = INDEX_NONE;
	if (Roads != nullptr && RoadBatch.Num() > 0)
	{
		if (UWorld* World = GetWorld())
		{
			if (APlayerController* Controller = World->GetFirstPlayerController())
			{
				if (APawn* Pawn = Controller->GetPawn())
				{
					const FVector PlayerPosition = Pawn->GetActorLocation();
					const FTransform ComponentTransform = Roads->GetComponentTransform();
					double BestDistanceSquared = TNumericLimits<double>::Max();
					for (int32 Index = 0; Index < RoadBatch.Num(); ++Index)
					{
						const FVector WorldPosition = ComponentTransform.TransformPosition(
							RoadBatch[Index].GetLocation());
						const double DistanceSquared =
							FVector::DistSquared2D(WorldPosition, PlayerPosition);
						if (DistanceSquared < BestDistanceSquared)
						{
							BestDistanceSquared = DistanceSquared;
							RoadProbeTransformIndex = Index;
						}
					}
					if (RoadProbeTransformIndex != INDEX_NONE)
					{
						const FVector ProbeWorld = ComponentTransform.TransformPosition(
							RoadBatch[RoadProbeTransformIndex].GetLocation());
						const FVector RoadMarkerWorld =
							ProbeWorld + FVector(0.f, 0.f, 200.f);
						if (RoadProbeRoadMarker != nullptr)
						{
							RoadProbeRoadMarker->SetWorldLocation(RoadMarkerWorld);
							RoadProbeRoadMarker->SetWorldScale3D(FVector(2.f));
							RoadProbeRoadMarker->SetHiddenInGame(false);
							RoadProbeRoadMarker->SetVisibility(true, true);
						}
						if (RoadProbeStaticRoadControl != nullptr)
						{
							RoadProbeStaticRoadControl->SetStaticMesh(Roads->GetStaticMesh());
							RoadProbeStaticRoadControl->SetMaterial(0, RoadMaterial);
							RoadProbeStaticRoadControl->SetWorldLocation(
								ProbeWorld + FVector(0.f, 0.f, 50.f));
							RoadProbeStaticRoadControl->SetWorldRotation(
								ComponentTransform.GetRotation()
									* RoadBatch[RoadProbeTransformIndex].GetRotation());
							RoadProbeStaticRoadControl->SetWorldScale3D(
								ComponentTransform.GetScale3D()
									* RoadBatch[RoadProbeTransformIndex].GetScale3D());
							RoadProbeStaticRoadControl->SetHiddenInGame(false);
							RoadProbeStaticRoadControl->SetVisibility(true, true);
						}
						const FVector DebugRoadWorld =
							ProbeWorld + FVector(0.f, 1200.f, 50.f);
						if (RoadProbeDebugMaterialControl != nullptr)
						{
							RoadProbeDebugMaterialControl->SetStaticMesh(
								Roads->GetStaticMesh());
							RoadProbeDebugMaterialControl->SetWorldLocation(DebugRoadWorld);
							RoadProbeDebugMaterialControl->SetWorldRotation(
								ComponentTransform.GetRotation()
									* RoadBatch[RoadProbeTransformIndex].GetRotation());
							RoadProbeDebugMaterialControl->SetWorldScale3D(
								ComponentTransform.GetScale3D()
									* RoadBatch[RoadProbeTransformIndex].GetScale3D());
							RoadProbeDebugMaterialControl->SetHiddenInGame(false);
							RoadProbeDebugMaterialControl->SetVisibility(true, true);
						}
						const FVector RoadMaterialCubeWorld =
							ProbeWorld + FVector(0.f, -1200.f, 75.f);
						if (RoadProbeRoadMaterialCubeControl != nullptr)
						{
							RoadProbeRoadMaterialCubeControl->SetWorldLocation(
								RoadMaterialCubeWorld);
							RoadProbeRoadMaterialCubeControl->SetWorldScale3D(
								FVector(4.f, 4.f, 0.25f));
							RoadProbeRoadMaterialCubeControl->SetHiddenInGame(false);
							RoadProbeRoadMaterialCubeControl->SetVisibility(true, true);
						}
						const FVector StaticCubeWorld =
							ProbeWorld + FVector(-600.f, 0.f, 75.f);
						if (RoadProbeStaticCubeControl != nullptr)
						{
							RoadProbeStaticCubeControl->SetWorldLocation(StaticCubeWorld);
							RoadProbeStaticCubeControl->SetWorldScale3D(
								FVector(4.f, 4.f, 0.25f));
							RoadProbeStaticCubeControl->SetHiddenInGame(false);
							RoadProbeStaticCubeControl->SetVisibility(true, true);
						}
						const FVector HismCubeWorld =
							ProbeWorld + FVector(600.f, 0.f, 75.f);
						if (RoadProbeHismCubeControl != nullptr)
						{
							RoadProbeHismCubeControl->ClearInstances();
							RoadProbeHismCubeControl->AddInstance(FTransform(
								FRotator::ZeroRotator,
								RoadProbeHismCubeControl->GetComponentTransform()
									.InverseTransformPosition(HismCubeWorld),
								FVector(4.f, 4.f, 0.25f)));
							RoadProbeHismCubeControl->SetHiddenInGame(false);
							RoadProbeHismCubeControl->SetVisibility(true, true);
						}
						FHuntixAndroidBridge::Diag(FString::Printf(
							TEXT("[Strade] render markers: road=(%.1f,%.1f,%.1f) staticRoadControl=%d debugRoad=(%.1f,%.1f,%.1f) roadMaterialCube=(%.1f,%.1f,%.1f) staticCube=(%.1f,%.1f,%.1f) hismCube=(%.1f,%.1f,%.1f) hismInstances=%d"),
							RoadMarkerWorld.X,
							RoadMarkerWorld.Y, RoadMarkerWorld.Z,
							RoadProbeStaticRoadControl != nullptr
								&& RoadProbeStaticRoadControl->GetStaticMesh() != nullptr ? 1 : 0,
							DebugRoadWorld.X, DebugRoadWorld.Y, DebugRoadWorld.Z,
							RoadMaterialCubeWorld.X, RoadMaterialCubeWorld.Y,
							RoadMaterialCubeWorld.Z,
							StaticCubeWorld.X, StaticCubeWorld.Y, StaticCubeWorld.Z,
							HismCubeWorld.X, HismCubeWorld.Y, HismCubeWorld.Z,
							RoadProbeHismCubeControl != nullptr
								? RoadProbeHismCubeControl->GetInstanceCount() : -1));
						FHuntixAndroidBridge::Diag(FString::Printf(
							TEXT("[Strade] probe prepared index=%d world=(%.1f,%.1f,%.1f) distPlayer=%.1f"),
							RoadProbeTransformIndex, ProbeWorld.X, ProbeWorld.Y, ProbeWorld.Z,
							FMath::Sqrt(BestDistanceSquared)));
					}
				}
			}
		}
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Strade] prep: segmenti=%d road=%d sidewalk=%d lines=%d grass=%d bush=%d total=%d mesh=%s mat=%s"),
		RoadSegments, RoadBatch.Num(), SidewalkBatch.Num(), LineBatch.Num(),
		GrassBatch.Num(), BushBatch.Num(), NewTotal,
		(Roads && Roads->GetStaticMesh()) ? *Roads->GetStaticMesh()->GetPathName() : TEXT("NULL"),
		RoadMaterial ? TEXT("ok") : TEXT("NULL")));
	if (!bRoadBuildInProgress)
	{
		PendingRoadBatches.Empty();
		PendingRoadBatchIndex = 0;
		PendingRoadInnerIndex = 0;
		RoadBuildAddedInstances = 0;
		RoadBuildTotalInstances = 0;
		RoadBuildStartSeconds = FPlatformTime::Seconds();
		LastRoadProgressLogSeconds = RoadBuildStartSeconds;
		++RoadBuildGeneration;
	}
	RoadBuildTotalInstances += NewTotal;
	if (Roads && RoadBatch.Num() > 0)
	{
		PendingRoadBatches.Add(
			{Roads, MoveTemp(RoadBatch), RoadBuildGeneration, RoadProbeTransformIndex});
	}
	if (Sidewalks && SidewalkBatch.Num() > 0) PendingRoadBatches.Add({Sidewalks, MoveTemp(SidewalkBatch), RoadBuildGeneration, INDEX_NONE});
	if (RoadLines && LineBatch.Num() > 0) PendingRoadBatches.Add({RoadLines, MoveTemp(LineBatch), RoadBuildGeneration, INDEX_NONE});
	if (Bushes && BushBatch.Num() > 0) PendingRoadBatches.Add({Bushes, MoveTemp(BushBatch), RoadBuildGeneration, INDEX_NONE});
	if (Grass && GrassBatch.Num() > 0) PendingRoadBatches.Add({Grass, MoveTemp(GrassBatch), RoadBuildGeneration, INDEX_NONE});
	bRoadBuildInProgress = PendingRoadBatches.Num() > PendingRoadBatchIndex;
	FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Strade] queued: newRoad=%d newSidewalk=%d newLines=%d newGrass=%d newBush=%d newTotal=%d added=%d totalExpected=%d batches=%d roadsInstances=%d sidewalksInstances=%d linesInstances=%d vegetationRoad=(grass:%d bush:%d) meshReady=(grass:%d bush:%d) scartatiCorti=%d fuoriAnello=%d mesh=%s prepMs=%.1f progressive=%d"),
		NewRoadCount, NewSidewalkCount, NewLineCount, NewGrassCount,
		NewBushCount, NewTotal,
		RoadBuildAddedInstances, RoadBuildTotalInstances, PendingRoadBatches.Num(),
		Roads ? Roads->GetInstanceCount() : 0,
		Sidewalks ? Sidewalks->GetInstanceCount() : 0,
		RoadLines ? RoadLines->GetInstanceCount() : 0,
		RoadsideGrassCount, RoadsideBushCount,
		bHasGrassMesh ? 1 : 0, bHasBushMesh ? 1 : 0,
		RoadTooShort, RoadPiecesOutsideRing,
		(Roads && Roads->GetStaticMesh()) ? *Roads->GetStaticMesh()->GetPathName() : TEXT("NULL"),
		(FPlatformTime::Seconds() - PrepStart) * 1000.0,
		bRoadBuildInProgress ? 1 : 0));
	TickIncrementalRoadBuild(0.003);

	SeedTraffic(TrafficCandidates);

	// Il set dei chunk renderizzati viene mantenuto tra gli spostamenti;
	// l'eventuale riciclo completo e' indicato da bFullRebuild.

	UE_LOG(LogHuntix, Log,
		TEXT("Mondo Unreal %s (raggio %d chunk, centro %d,%d): %d strade, %d edifici, %d tetti, %d parchi, %d alberi, %d sezioni terreno, %d OSM esclusi vicino landmark, %d esclusi nell'impronta villa."),
		bWasBuilt ? TEXT("aggiornato") : TEXT("costruito"),
		BuildRadiusChunks, CenterI, CenterJ,
		RoadSegments, BuildingCount, RoofCount, ParkCount, TreeCount,
		TerrainSectionCount, LandmarkBuildingsSkipped, StarterBuildingsSkipped);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[WorldBuilder] %s radius=%d center=(%d,%d) roads=%d bld=%d parks=%d parkVeg=(grass:%d bush:%d) trees=%d terrainSections=%d geos=%d landmarkSkipped=%d houseSkipped=%d"),
		bWasBuilt ? TEXT("aggiornato") : TEXT("costruito"),
		BuildRadiusChunks, CenterI, CenterJ,
		RoadSegments, BuildingCount, ParkCount, ParkGrassCount, ParkBushCount,
		TreeCount, TerrainSectionCount,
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
