#include "HuntixWorldBuilder.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "HuntixGeo.h"
#include "HuntixTileSubsystem.h"
#include "HuntixTileTypes.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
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
	constexpr float RoadZ = 5.f;
	constexpr float RoadThickness = 0.2f;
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
	// Il cook della collisione avviene in background: niente hitch al rebuild.
	Terrain->bUseAsyncCooking = true;
	Terrain->SetCastShadow(false);

	Roads = MakeISM(TEXT("Roads"));
	BuildingsSmall = MakeISM(TEXT("BuildingsSmall"));
	BuildingsMedium = MakeISM(TEXT("BuildingsMedium"));
	BuildingsLarge = MakeISM(TEXT("BuildingsLarge"));
	Roofs = MakeISM(TEXT("Roofs"));
	Parks = MakeISM(TEXT("Parks"));
	Trees = MakeISM(TEXT("Trees"));
	Vehicles = MakeISM(TEXT("Vehicles"));

	// Culling per-istanza (HISM): le distanze sono in cm e vengono applicate
	// dal renderer mobile, evitando di disegnare tutta la citta' ogni frame.
	Roads->SetCullDistances(20000, 80000);
	BuildingsSmall->SetCullDistances(30000, 100000);
	BuildingsMedium->SetCullDistances(30000, 100000);
	BuildingsLarge->SetCullDistances(30000, 120000);
	Roofs->SetCullDistances(30000, 100000);
	Parks->SetCullDistances(15000, 50000);
	Trees->SetCullDistances(10000, 40000);
	Vehicles->SetCullDistances(5000, 20000);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(
		TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SmallBld(
		TEXT("/Game/DowntownKit/Meshes/Building_Small_1.Building_Small_1"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> MediumBld(
		TEXT("/Game/DowntownKit/Meshes/Building_Medium_2_001.Building_Medium_2_001"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LargeBld(
		TEXT("/Game/DowntownKit/Meshes/Building_Large_2.Building_Large_2"));
	if (CubeMesh.Succeeded())
	{
		Roads->SetStaticMesh(CubeMesh.Object);
		Roofs->SetStaticMesh(CubeMesh.Object);
		Parks->SetStaticMesh(CubeMesh.Object);
		Vehicles->SetStaticMesh(CubeMesh.Object);
	}
	if (ConeMesh.Succeeded()) Trees->SetStaticMesh(ConeMesh.Object);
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
	SetupMaterials();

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
	if (TryGetPlayerGeo(Lat, Lng))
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
	BuildFromTiles();
}

void AHuntixWorldBuilder::BuildIfReady()
{
	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles != nullptr && Tiles->IsAreaReady())
	{
		BuildFromTiles();
	}
}

void AHuntixWorldBuilder::SetupMaterials()
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (Base == nullptr) Base = UMaterial::GetDefaultMaterial(MD_Surface);
	if (Base == nullptr) return;

	auto MakeColor = [this, Base](TObjectPtr<UMaterialInstanceDynamic>& Out,
		const FLinearColor& Color)
	{
		Out = UMaterialInstanceDynamic::Create(Base, this);
		if (Out != nullptr)
		{
			Out->SetVectorParameterValue(TEXT("Color"), Color);
		}
	};

	MakeColor(RoadMaterial, FLinearColor(0.04f, 0.04f, 0.05f));
	MakeColor(BuildingMaterial, FLinearColor(0.55f, 0.55f, 0.60f));
	MakeColor(RoofMaterial, FLinearColor(0.24f, 0.19f, 0.16f));
	MakeColor(ParkMaterial, FLinearColor(0.10f, 0.42f, 0.12f));
	MakeColor(TreeMaterial, FLinearColor(0.05f, 0.28f, 0.06f));
	MakeColor(TerrainMaterial, FLinearColor(0.16f, 0.20f, 0.13f));
	MakeColor(VehicleMaterial, FLinearColor(0.65f, 0.18f, 0.12f));

	if (RoadMaterial != nullptr) Roads->SetMaterial(0, RoadMaterial);
	// Edifici reali: mantieni i materiali propri dei mesh DowntownKit.
	// if (BuildingMaterial != nullptr) Buildings->SetMaterial(0, BuildingMaterial);
	if (RoofMaterial != nullptr) Roofs->SetMaterial(0, RoofMaterial);
	if (ParkMaterial != nullptr) Parks->SetMaterial(0, ParkMaterial);
	if (TreeMaterial != nullptr) Trees->SetMaterial(0, TreeMaterial);
	if (VehicleMaterial != nullptr) Vehicles->SetMaterial(0, VehicleMaterial);
}

void AHuntixWorldBuilder::ClearInstances()
{
	// Il terreno non dipende dallo streaming dei chunk: viene ricostruito solo
	// quando cambiano le tile (vedi bTerrainDirty in RebuildAround).
	TrafficLanes.Reset();
	TrafficVehicles.Reset();

	UHierarchicalInstancedStaticMeshComponent* Components[] =
		{ Roads.Get(), BuildingsSmall.Get(), BuildingsMedium.Get(), BuildingsLarge.Get(),
		  Roofs.Get(), Parks.Get(), Trees.Get(), Vehicles.Get() };
	for (UHierarchicalInstancedStaticMeshComponent* ISM : Components)
	{
		if (ISM != nullptr) ISM->ClearInstances();
	}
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
	Point.Z += 75.f; // centro del veicolo sopra la superficie stradale

	return FTransform(FRotator(0.f, Yaw, 0.f), Point,
		FVector(4.5f, 1.8f, 1.5f));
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

void AHuntixWorldBuilder::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateTraffic(DeltaSeconds);
}

void AHuntixWorldBuilder::BuildFromTiles()
{
	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr || Tiles->GetLoadedTileCount() == 0) return;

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
	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	const UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	return Tiles != nullptr
		? static_cast<float>(Tiles->GetElevationAt(Lat, Lng)) : 0.f;
}

bool AHuntixWorldBuilder::BuildTerrainSection(const FHuntixTileGeo& Geo,
	int32 SectionIndex)
{
	if (Geo.LatMax <= Geo.LatMin || Geo.LngMax <= Geo.LngMin) return false;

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

	TArray<FLinearColor> Colors;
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
	if (bBuilt && !bTerrainDirty && InI == CenterI && InJ == CenterJ) return;

	const int32 OldI = CenterI;
	const int32 OldJ = CenterJ;
	const bool bWasBuilt = bBuilt;
	CenterI = InI;
	CenterJ = InJ;
	bHasCenter = true;

	ClearInstances();

	// Il terreno dipende solo dalle tile caricate, non dal centro streaming:
	// ricucinarlo ad ogni cambio chunk era il costo piu' grosso del rebuild.
	if (bTerrainDirty)
	{
		Terrain->ClearAllMeshSections();
		TerrainSectionCount = 0;
		for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
		{
			if (BuildTerrainSection(Geo, TerrainSectionCount)) ++TerrainSectionCount;
		}
		bTerrainDirty = false;
	}

	const double RefLat = Tiles->GetRefLat();
	const double RefLng = Tiles->GetRefLng();

	int32 RoadSegments = 0;
	int32 BuildingCount = 0;
	int32 RoofCount = 0;
	int32 ParkCount = 0;
	int32 TreeCount = 0;
	TArray<TArray<FVector>> TrafficCandidates;

	for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
	{
		for (const FHuntixRoadRec& Road : Geo.RoadShapes)
		{
			const float Width = RoadWidth(Road.Highway);
			const bool bDrivable = IsDrivableRoad(Road.Highway);
			TArray<FVector> Lane;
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
				if (Length < 100.f) continue;

				const FVector Mid = (A + B) * 0.5f;
				const float Yaw = FMath::RadiansToDegrees(
					FMath::Atan2(Delta.Y, Delta.X));
				const FTransform Transform(FRotator(0.f, Yaw, 0.f), Mid,
					FVector((Length + 2.f) * 0.01f, Width, RoadThickness));
				Roads->AddInstance(Transform);
				++RoadSegments;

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
			const float Height = BuildingHeight(Building.Type, Building.Id, Building.Levels, Building.HeightMeters);
			const float GroundZ = ElevationAt(Lat, Lng) * 100.f;

			// Porting vero: scegli mesh DowntownKit per dimensione
			const float Footprint = Width * Depth;
			UHierarchicalInstancedStaticMeshComponent* Target = BuildingsMedium;
			if (Footprint < 180.f) Target = BuildingsSmall;
			else if (Footprint > 900.f) Target = BuildingsLarge;
			if (Target == nullptr) Target = BuildingsMedium;

			FVector Scale(Width, Depth, Height);
			float ZOffset = Height * 50.f; // default cubo centrato
			if (UStaticMesh* Mesh = Target->GetStaticMesh())
			{
				const FBoxSphereBounds B = Mesh->GetBounds();
				const FVector Ext = B.BoxExtent * 2.f;
				const float SX = Ext.X > 1.f ? (Width * 100.f) / Ext.X : Width;
				const float SY = Ext.Y > 1.f ? (Depth * 100.f) / Ext.Y : Depth;
				const float SZ = Ext.Z > 1.f ? (Height * 100.f) / Ext.Z : Height;
				Scale = FVector(SX, SY, SZ);
				// Posiziona la base del mesh a GroundZ
				const float MeshMinZ = B.Origin.Z - B.BoxExtent.Z;
				ZOffset = -MeshMinZ * SZ;
			}

			const FTransform Transform(FRotator(0.f, Yaw, 0.f),
				ToLocal(Lat, Lng, GroundZ + ZOffset),
				Scale);
			Target->AddInstance(Transform);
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
		}

		for (const FHuntixGeoPoint& Tree : Geo.Trees)
		{
			int32 I = 0;
			int32 J = 0;
			HuntixGeo::ChunkIndex(Tree.Lat, Tree.Lng, I, J);
			if (!InBuildRing(I, J)) continue;

			const float GroundZ = ElevationAt(Tree.Lat, Tree.Lng) * 100.f;
			const FTransform Transform(FRotator::ZeroRotator,
				ToLocal(Tree.Lat, Tree.Lng, GroundZ + 200.f),
				FVector(3.f, 3.f, 4.f));
			Trees->AddInstance(Transform);
			++TreeCount;
		}
	}

	SeedTraffic(TrafficCandidates);

	if (bWasBuilt && (OldI != InI || OldJ != InJ))
	{
		const int32 RingSize = BuildRadiusChunks * 2 + 1;
		const int32 DI = FMath::Abs(InI - OldI);
		const int32 DJ = FMath::Abs(InJ - OldJ);
		const int32 OverlapX = DI <= BuildRadiusChunks * 2
			? RingSize - DI : 0;
		const int32 OverlapY = DJ <= BuildRadiusChunks * 2
			? RingSize - DJ : 0;
		const int32 Unloaded = RingSize * RingSize - OverlapX * OverlapY;
		UE_LOG(LogHuntix, Log,
			TEXT("Streaming chunk: centro (%d,%d) -> (%d,%d), %d chunk scaricati e %d caricati."),
			OldI, OldJ, InI, InJ, Unloaded, Unloaded);
	}

	UE_LOG(LogHuntix, Log,
		TEXT("Mondo Unreal %s (raggio %d chunk, centro %d,%d): %d strade, %d edifici, %d tetti, %d parchi, %d alberi, %d sezioni terreno."),
		bWasBuilt ? TEXT("aggiornato") : TEXT("costruito"),
		BuildRadiusChunks, CenterI, CenterJ,
		RoadSegments, BuildingCount, RoofCount, ParkCount, TreeCount,
		TerrainSectionCount);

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
