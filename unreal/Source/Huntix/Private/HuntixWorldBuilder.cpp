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
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MaterialDomain.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float RoadZ = 5.f;
	constexpr float RoadThickness = 0.2f;
	constexpr double GroundOverlap = 1.02;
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

	Ground = MakeISM(TEXT("Ground"));
	Roads = MakeISM(TEXT("Roads"));
	Buildings = MakeISM(TEXT("Buildings"));
	Parks = MakeISM(TEXT("Parks"));
	Trees = MakeISM(TEXT("Trees"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(
		TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(
		TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (PlaneMesh.Succeeded()) Ground->SetStaticMesh(PlaneMesh.Object);
	if (CubeMesh.Succeeded())
	{
		Roads->SetStaticMesh(CubeMesh.Object);
		Buildings->SetStaticMesh(CubeMesh.Object);
		Parks->SetStaticMesh(CubeMesh.Object);
	}
	if (ConeMesh.Succeeded()) Trees->SetStaticMesh(ConeMesh.Object);
}

void AHuntixWorldBuilder::BeginPlay()
{
	Super::BeginPlay();
	SetupMaterials();

	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr) return;

	Tiles->OnTilesLoaded.AddUObject(this, &AHuntixWorldBuilder::HandleTilesReady);
	BuildIfReady();
}

void AHuntixWorldBuilder::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles != nullptr)
	{
		Tiles->OnTilesLoaded.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AHuntixWorldBuilder::HandleTilesReady()
{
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
	MakeColor(ParkMaterial, FLinearColor(0.10f, 0.42f, 0.12f));
	MakeColor(TreeMaterial, FLinearColor(0.05f, 0.28f, 0.06f));
	MakeColor(GroundMaterial, FLinearColor(0.16f, 0.20f, 0.13f));

	if (RoadMaterial != nullptr) Roads->SetMaterial(0, RoadMaterial);
	if (BuildingMaterial != nullptr) Buildings->SetMaterial(0, BuildingMaterial);
	if (ParkMaterial != nullptr) Parks->SetMaterial(0, ParkMaterial);
	if (TreeMaterial != nullptr) Trees->SetMaterial(0, TreeMaterial);
	if (GroundMaterial != nullptr) Ground->SetMaterial(0, GroundMaterial);
}

void AHuntixWorldBuilder::ClearInstances()
{
	UInstancedStaticMeshComponent* Components[] =
		{ Ground.Get(), Roads.Get(), Buildings.Get(), Parks.Get(), Trees.Get() };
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
	FVector Local = HuntixGeo::ToLocal(Lat, Lng, RefLat, RefLng);
	Local.Z = Z;
	return Local;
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
	if (bBuilt) return;

	UGameInstance* GameInstance = GetWorld() != nullptr
		? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr || Tiles->GetLoadedTileCount() == 0) return;

	bBuilt = true;
	ClearInstances();

	const double RefLat = Tiles->GetRefLat();
	const double RefLng = Tiles->GetRefLng();
	HuntixGeo::ChunkIndex(RefLat, RefLng, CenterI, CenterJ);

	const double ChunkSizeX = HuntixGeo::ChunkLngStep *
		HuntixGeo::MetersPerDegLonBase *
		FMath::Cos(FMath::DegreesToRadians(RefLat)) * GroundOverlap;
	const double ChunkSizeY = HuntixGeo::ChunkLatStep *
		HuntixGeo::MetersPerDegLat * GroundOverlap;

	for (int32 DI = -BuildRadiusChunks; DI <= BuildRadiusChunks; ++DI)
	{
		for (int32 DJ = -BuildRadiusChunks; DJ <= BuildRadiusChunks; ++DJ)
		{
			double Lat = 0.0;
			double Lng = 0.0;
			HuntixGeo::ChunkCenter(CenterI + DI, CenterJ + DJ, Lat, Lng);
			const FTransform Transform(FRotator::ZeroRotator,
				ToLocal(Lat, Lng, 0.f),
				FVector(ChunkSizeX, ChunkSizeY, 1.f));
			Ground->AddInstance(Transform);
		}
	}

	int32 RoadSegments = 0;
	int32 BuildingCount = 0;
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

				const FVector A = ToLocal(P0.Lat, P0.Lng, RoadZ);
				const FVector B = ToLocal(P1.Lat, P1.Lng, RoadZ);
				const FVector Delta = B - A;
				const float Length = Delta.Size2D();
				if (Length < 20.f) continue;

				const FVector Mid = (A + B) * 0.5f;
				const float Yaw = FMath::RadiansToDegrees(
					FMath::Atan2(Delta.Y, Delta.X));
				const FTransform Transform(FRotator(0.f, Yaw, 0.f), Mid,
					FVector(Length + 2.f, Width, RoadThickness));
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

			const double Lat = (LatMin + LatMax) * 0.5;
			const double Lng = (LngMin + LngMax) * 0.5;
			int32 I = 0;
			int32 J = 0;
			HuntixGeo::ChunkIndex(Lat, Lng, I, J);
			if (!InBuildRing(I, J)) continue;

			const double CosLat = FMath::Cos(FMath::DegreesToRadians(Lat));
			const float Width = FMath::Clamp(
				static_cast<float>((LngMax - LngMin) *
					HuntixGeo::MetersPerDegLonBase * CosLat), 4.f, 80.f);
			const float Depth = FMath::Clamp(
				static_cast<float>((LatMax - LatMin) *
					HuntixGeo::MetersPerDegLat), 4.f, 80.f);
			const float Height = BuildingHeight(Building.Type, Building.Id);

			const FTransform Transform(FRotator::ZeroRotator,
				ToLocal(Lat, Lng, Height * 0.5f),
				FVector(Width, Depth, Height));
			Buildings->AddInstance(Transform);
			++BuildingCount;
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

			const FTransform Transform(FRotator::ZeroRotator,
				ToLocal(Lat, Lng, 2.f), FVector(Width, Depth, 0.04f));
			Parks->AddInstance(Transform);
			++ParkCount;
		}

		for (const FHuntixGeoPoint& Tree : Geo.Trees)
		{
			int32 I = 0;
			int32 J = 0;
			HuntixGeo::ChunkIndex(Tree.Lat, Tree.Lng, I, J);
			if (!InBuildRing(I, J)) continue;

			const FTransform Transform(FRotator::ZeroRotator,
				ToLocal(Tree.Lat, Tree.Lng, 200.f),
				FVector(3.f, 3.f, 4.f));
			Trees->AddInstance(Transform);
			++TreeCount;
		}
	}

	UE_LOG(LogHuntix, Log,
		TEXT("Mondo Unreal costruito (raggio %d chunk): %d strade, %d edifici, %d parchi, %d alberi."),
		BuildRadiusChunks, RoadSegments, BuildingCount, ParkCount, TreeCount);
}
