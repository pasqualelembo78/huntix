#include "HuntixGameMode.h"

#include "Huntix.h"
#include "HuntixEggActor.h"
#include "HuntixEggSubsystem.h"
#include "HuntixTileSubsystem.h"
#include "HuntixWorldBuilder.h"
#include "Engine/World.h"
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
	if (Tiles != nullptr) Tiles->LoadArea(OriginLat, OriginLng, 1);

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
		AHuntixEggActor* Actor = GetWorld()->SpawnActor<AHuntixEggActor>(
			AHuntixEggActor::StaticClass(),
			FVector(Visual.X * 100.f, Visual.Y * 100.f, 100.f), FRotator::ZeroRotator, Params);
		if (Actor != nullptr)
		{
			Actor->Configure(Visual.Id, Visual.Label, Visual.Place, Visual.Rarity);
		}
	}

	UE_LOG(LogHuntix, Log,
		TEXT("Stadio Unreal pronto: 3 uova con posizione registrata e bridge Android."));
}
