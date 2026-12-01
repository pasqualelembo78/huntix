#include "HuntixWorldBuilder.h"

#include "Huntix.h"
#include "HuntixGeo.h"
#include "HuntixTileSubsystem.h"
#include "HuntixTileTypes.h"

#include "Components/InstancedStaticMeshComponent.h"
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
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	auto MakeISM = [this](const TCHAR* Name) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* ISM =
			CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		ISM->SetupAttachment(Root);
		ISM->SetMobility(EComponentMobility::Movable);
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->SetCastShadow(false);
		return ISM;
	};

	Terrain = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Terrain"));
	Terrain->SetupAttachment(Root);
	Terrain->SetMobility(EComponentMobility::Movable);
	Terrain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Terrain->SetCastShadow(false);

	Roads = MakeISM(TEXT("Roads"));
	Buildings = MakeISM(TEXT("Buildings"));
	Roofs = MakeISM(TEXT("Roofs"));
	Parks = MakeISM(TEXT("Parks"));
	Trees = MakeISM(TEXT("Trees"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(
		TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (CubeMesh.Succeeded())
	{
		Roads->SetStaticMesh(CubeMesh.Object);
		Buildings->SetStaticMesh(CubeMesh.Object);
		Roofs->SetStaticMesh(CubeMesh.Object);
		Parks->SetStaticMesh(CubeMesh.Object);
	}
	if (ConeMesh.Succeeded()) Trees->SetStaticMesh(ConeMesh.Object);
}

void AHuntixWorldBuilder::BeginPlay()
{
	Super::BeginPlay();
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

	if (RoadMaterial != nullptr) Roads->SetMaterial(0, RoadMaterial);
	if (BuildingMaterial != nullptr) Buildings->SetMaterial(0, BuildingMaterial);
	if (RoofMaterial != nullptr) Roofs->SetMaterial(0, RoofMaterial);
	if (ParkMaterial != nullptr) Parks->SetMaterial(0, ParkMaterial);
	if (TreeMaterial != nullptr) Trees->SetMaterial(0, TreeMaterial);
}

void AHuntixWorldBuilder::ClearInstances()
{
	if (Terrain != nullptr) Terrain->ClearAllMeshSections();

	UInstancedStaticMeshComponent* Components[] =
		{ Roads.Get(), Buildings.Get(), Roofs.Get(), Parks.Get(), Trees.Get() };
	for (UInstancedStaticMeshComponent* ISM : Components)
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

float AHuntixWorldBuilder::BuildingHeight(const FString& Type, int64 Id) const
{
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
		Normals, UVs, Colors, Tangents, false);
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

	const int32 OldI = CenterI;
	const int32 OldJ = CenterJ;
	const bool bWasBuilt = bBuilt;
	CenterI = InI;
	CenterJ = InJ;
	bHasCenter = true;

	ClearInstances();

	int32 TerrainSections = 0;
	for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
	{
		if (BuildTerrainSection(Geo, TerrainSections)) ++TerrainSections;
	}

	const double RefLat = Tiles->GetRefLat();
	const double RefLng = Tiles->GetRefLng();

	int32 RoadSegments = 0;
	int32 BuildingCount = 0;
	int32 RoofCount = 0;
	int32 ParkCount = 0;
	int32 TreeCount = 0;

	for (const FHuntixTileGeo& Geo : Tiles->GetLoadedGeos())
	{
		for (const FHuntixRoadRec& Road : Geo.RoadShapes)
		{
			const float Width = RoadWidth(Road.Highway);
			for (int32 Index = 1; Index < Road.Points.Num(); ++Index)
			{
				const FHuntixGeoPoint& P0 = Road.Points[Index - 1];
				const FHuntixGeoPoint& P1 = Road.Points[Index];
				int32 I = 0;
				int32 J = 0;
				HuntixGeo::ChunkIndex((P0.Lat + P1.Lat) * 0.5,
					(P0.Lng + P1.Lng) * 0.5, I, J);
				if (!InBuildRing(I, J)) continue;

				const FVector A = ToLocal(P0.Lat, P0.Lng, 0.f);
				const FVector B = ToLocal(P1.Lat, P1.Lng, 0.f);
				const FVector Delta = B - A;
				const float Length = Delta.Size2D();
				if (Length < 100.f) continue;

				FVector Mid = (A + B) * 0.5f;
				const double MidLat = (P0.Lat + P1.Lat) * 0.5;
				const double MidLng = (P0.Lng + P1.Lng) * 0.5;
				Mid.Z = ElevationAt(MidLat, MidLng) * 100.f + RoadZ;
				const float Yaw = FMath::RadiansToDegrees(
					FMath::Atan2(Delta.Y, Delta.X));
				const FTransform Transform(FRotator(0.f, Yaw, 0.f), Mid,
					FVector((Length + 2.f) * 0.01f, Width, RoadThickness));
				Roads->AddInstance(Transform);
				++RoadSegments;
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
			const float Height = BuildingHeight(Building.Type, Building.Id);
			const float GroundZ = ElevationAt(Lat, Lng) * 100.f;

			const FTransform Transform(FRotator(0.f, Yaw, 0.f),
				ToLocal(Lat, Lng, GroundZ + Height * 50.f),
				FVector(Width, Depth, Height));
			Buildings->AddInstance(Transform);
			++BuildingCount;

			const FTransform RoofTransform(FRotator(0.f, Yaw, 0.f),
				ToLocal(Lat, Lng, GroundZ + Height * 100.f + 15.f),
				FVector(Width + 0.8f, Depth + 0.8f, 0.3f));
			Roofs->AddInstance(RoofTransform);
			++RoofCount;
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
		TerrainSections);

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
