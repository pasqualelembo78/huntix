#include "HuntixGameMode.h"

#include "Huntix.h"
#include "HuntixEggActor.h"
#include "HuntixEggSubsystem.h"
#include "HuntixGeo.h"
#include "HuntixTileSubsystem.h"
#include "HuntixWorldBuilder.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/SpectatorPawn.h"

AHuntixGameMode::AHuntixGameMode()
{
	DefaultPawnClass = ASpectatorPawn::StaticClass();
}

void AHuntixGameMode::BeginPlay()
{
	Super::BeginPlay();

	// Costruisce la geometria OSM dei chunk attorno allo stadio.
	if (UWorld* World = GetWorld())
	{
		World->SpawnActor<AHuntixWorldBuilder>(
			AHuntixWorldBuilder::StaticClass(),
			FVector::ZeroVector, FRotator::ZeroRotator);
	}

	UHuntixEggSubsystem* Eggs = GetGameInstance() != nullptr
		? GetGameInstance()->GetSubsystem<UHuntixEggSubsystem>() : nullptr;
	if (Eggs == nullptr) return;

	Eggs->SetGeoOrigin(OriginLat, OriginLng);
	Eggs->RegisterStadiumEggs();

	// Prima area OSM: 3x3 tile cache-first, con uova POI posizionali.
	UGameInstance* GameInstance = GetGameInstance();
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles != nullptr)
	{
		Tiles->OnTilesLoaded.AddUObject(
			this, &AHuntixGameMode::HandleTilesReady);
		Tiles->LoadArea(OriginLat, OriginLng, 1);
	}
}

void AHuntixGameMode::HandleTilesReady()
{
	AlignPlayerToTerrain();
	SpawnStadiumEggs();
}

void AHuntixGameMode::AlignPlayerToTerrain()
{
	UWorld* World = GetWorld();
	if (World == nullptr) return;

	UGameInstance* GameInstance = GetGameInstance();
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr) return;

	const double OriginZ = Tiles->GetElevationAt(
		Tiles->GetRefLat(), Tiles->GetRefLng()) * 100.0 + 100.0;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		FVector Location = It->GetActorLocation();
		Location.Z = OriginZ;
		It->SetActorLocation(Location);
	}

	APlayerController* Controller = World->GetFirstPlayerController();
	APawn* Pawn = Controller != nullptr ? Controller->GetPawn() : nullptr;
	if (Pawn == nullptr) return;

	FVector Location = Pawn->GetActorLocation();
	double Lat = Tiles->GetRefLat();
	double Lng = Tiles->GetRefLng();
	HuntixGeo::ToGeo(Location / 100.0,
		Tiles->GetRefLat(), Tiles->GetRefLng(), Lat, Lng);
	const double GroundZ = Tiles->GetElevationAt(Lat, Lng) * 100.0;
	if (Location.Z < GroundZ + 50.0)
	{
		Location.Z = GroundZ + 100.0;
		Pawn->SetActorLocation(Location);
	}
}

void AHuntixGameMode::SpawnStadiumEggs()
{
	if (bStadiumEggsSpawned) return;

	UWorld* World = GetWorld();
	if (World == nullptr) return;

	UGameInstance* GameInstance = GetGameInstance();
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	const double GroundZ = Tiles != nullptr
		? Tiles->GetElevationAt(OriginLat, OriginLng) * 100.0 + 100.0
		: 100.0;

	// Riflesso visivo delle tre uova posizionali nello stadio di calcio.
	struct FVisualEgg
	{
		const TCHAR* Id;
		const TCHAR* Label;
		const TCHAR* Place;
		float X;
		float Y;
		EHuntixRarity Rarity;
	};
	const FVisualEgg Visuals[] = {
		{ TEXT("stadio-ingresso"), TEXT("Uovo all'ingresso dello stadio"),
		  TEXT("stadio→ingresso"), 44.f, 62.f, EHuntixRarity::Uncommon },
		{ TEXT("stadio-tribuna"), TEXT("Uovo in tribuna ovest"),
		  TEXT("stadio→tribuna ovest"), -36.6f, 0.f, EHuntixRarity::Rare },
		{ TEXT("stadio-centro-campo"), TEXT("Uovo del centro campo"),
		  TEXT("stadio→centro campo"), 0.f, 0.f, EHuntixRarity::Epic }
	};

	for (const FVisualEgg& Visual : Visuals)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AHuntixEggActor* Actor = World->SpawnActor<AHuntixEggActor>(
			AHuntixEggActor::StaticClass(),
			FVector(Visual.X * 100.f, Visual.Y * 100.f, GroundZ),
			FRotator::ZeroRotator, Params);
		if (Actor != nullptr)
		{
			Actor->Configure(Visual.Id, Visual.Label, Visual.Place, Visual.Rarity);
		}
	}

	bStadiumEggsSpawned = true;
	UE_LOG(LogHuntix, Log,
		TEXT("Stadio Unreal pronto: 3 uova sulla quota DEM (%.1f m) e bridge Android."),
		GroundZ / 100.0);
}
