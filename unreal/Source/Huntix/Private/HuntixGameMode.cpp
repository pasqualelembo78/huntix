#include "HuntixGameMode.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "HuntixCharacter.h"
#include "HuntixEggActor.h"
#include "HuntixEggSubsystem.h"
#include "HuntixGeo.h"
#include "HuntixInteractable.h"
#include "HuntixInteractableActor.h"
#include "HuntixLandmarkBuilding.h"
#include "HuntixPropActor.h"
#include "HuntixStarterHouse.h"
#include "HuntixPlaces.h"
#include "HuntixPlayerController.h"
#include "HuntixHUDWidget.h"
#include "HuntixSkyDome.h"
#include "HuntixTileSubsystem.h"
#include "HuntixWorldBuilder.h"
#include "HuntixVehiclePawn.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerStart.h"
#include "Widgets/SWidget.h"

AHuntixGameMode::AHuntixGameMode()
{
	DefaultPawnClass = AHuntixCharacter::StaticClass();
	// PlayerController con joystick virtuale strumentato (log tocco/assi).
	PlayerControllerClass = AHuntixPlayerController::StaticClass();
}

void AHuntixGameMode::InitGame(const FString& MapName, const FString& Options,
	FString& ErrorMessage)
{
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[GameMode] InitGame map=%s options=%s"), *MapName, *Options));
	Super::InitGame(MapName, Options, ErrorMessage);
}

void AHuntixGameMode::BeginPlay()
{
	FHuntixAndroidBridge::Diag(TEXT("[GameMode] BeginPlay entered (prima di Super)"));
	Super::BeginPlay();

	FHuntixAndroidBridge::Diag(TEXT("[GameMode] BeginPlay start"));

	// Sole e skylight: sul renderer mobile i componenti stationary/statici
	// non ricaptano l'ambiente e con il cielo nativo disattivato la scena
	// restava al buio. Li rendiamo mobili e luminosi a runtime.
	SetupSceneLighting();

	auto SetupPC = [this](APlayerController* PC, const TCHAR* Tag)
	{
		if (PC == nullptr) return;
		APawn* P = PC->GetPawn();
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
		// Crea (se non esiste) la touch interface standard e SOLO dopo la rende
		// visibile: SetVirtualJoystickVisibility e' un no-op se il joystick non e' valido.
		PC->CreateTouchInterface();
		PC->SetVirtualJoystickVisibility(true);

		const UInputSettings* InputSettings = GetDefault<UInputSettings>();
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[GameMode] %s PC ok pawn=%s class=%s touchAsset=%s"),
			Tag,
			P ? TEXT("yes") : TEXT("no"),
			P ? *P->GetClass()->GetName() : TEXT("none"),
			InputSettings ? *InputSettings->DefaultTouchInterface.ToString() : TEXT("none")));

		UHuntixHUDWidget* HUD = CreateWidget<UHuntixHUDWidget>(PC, UHuntixHUDWidget::StaticClass());
		if (HUD)
		{
			HUD->AddToViewport(10);

			// In UE5 AddToViewport avvolge il widget in un SConstraintCanvas a
			// schermo intero e hit-testabile. Quell'host sta sopra il joystick
			// virtuale (ZOrder 20 contro 0) e intercetta TUTTI i tocchi: il
			// joystick non riceve mai OnTouchStarted e gli assi restano a 0.
			// Rendiamo invisibile al tocco solo l'host, non i figli: i pulsanti
			// dell'HUD continuano a funzionare, l'area vuota passa al joystick.
			if (TSharedPtr<SWidget> Cached = HUD->GetCachedWidget())
			{
				if (TSharedPtr<SWidget> Host = Cached->GetParentWidget())
				{
					const EVisibility OldVisibility = Host->GetVisibility();
					Host->SetVisibility(EVisibility::SelfHitTestInvisible);
					FHuntixAndroidBridge::Diag(FString::Printf(
						TEXT("[HUD] host viewport=%s vis=%s -> %s (touch pass-through verso il joystick)"),
						*Host->GetTypeAsString(), *OldVisibility.ToString(),
						*Host->GetVisibility().ToString()));
				}
				else
				{
					FHuntixAndroidBridge::Diag(TEXT("[HUD] ERRORE host viewport assente: joystick a rischio"));
				}
			}
			else
			{
				FHuntixAndroidBridge::Diag(TEXT("[HUD] ERRORE widget HUD non creato: joystick a rischio"));
			}
			FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[GameMode] %s HUD Unreal creato"), Tag));
		}
	};

	// HUD Unreal: hamburger, azioni, toggle 1a/3a persona
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		SetupPC(PC, TEXT("initial"));
	}
	else
	{
		FHuntixAndroidBridge::Diag(TEXT("[GameMode] PlayerController assente, HUD deferred"));
		FTimerHandle HUDTimer;
		GetWorldTimerManager().SetTimer(HUDTimer, [this, SetupPC]()
		{
			if (UWorld* W = GetWorld())
			{
				if (APlayerController* PC2 = W->GetFirstPlayerController())
				{
					SetupPC(PC2, TEXT("deferred"));
				}
			}
		}, 0.5f, false);
	}

	// Cielo mobile: sfera che segue la camera (vedi HuntixSkyDome).
	// La mappa puo' contenere un SkyAtmosphere non compatibile col cielo mesh su mobile:
	// disattivalo per evitare il warning/visual nero "IsSky + SkyAtmosphere nodes".
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TArray<USkyAtmosphereComponent*> SkyAtmos;
			It->GetComponents<USkyAtmosphereComponent>(SkyAtmos);
			for (USkyAtmosphereComponent* Comp : SkyAtmos)
			{
					if (Comp != nullptr)
				{
					// Rimuovi dal pass mobile: solo SetVisibility non basta a evitare il warning.
					Comp->SetVisibility(false, true);
					Comp->SetHiddenInGame(true, true);
					Comp->SetActive(false);
					Comp->bHoldout = false;
					Comp->SetComponentTickEnabled(false);
					Comp->MarkRenderStateDirty();
				}
			}
		}
		FActorSpawnParameters SkyParams;
		SkyParams.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<AHuntixSkyDome>(
			AHuntixSkyDome::StaticClass(),
			FVector::ZeroVector, FRotator::ZeroRotator, SkyParams);
	}

	// Costruisce la geometria OSM dei chunk attorno allo stadio.
	if (UWorld* World = GetWorld())
	{
		World->SpawnActor<AHuntixWorldBuilder>(
			AHuntixWorldBuilder::StaticClass(),
			FVector::ZeroVector, FRotator::ZeroRotator);
	}

	UGameInstance* GameInstance = GetGameInstance();
	UHuntixEggSubsystem* Eggs = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixEggSubsystem>() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Eggs == nullptr && Tiles == nullptr)
	{
		FHuntixAndroidBridge::Diag(
			TEXT("[GameMode] nessun subsystem (Eggs/Tiles); esco da BeginPlay"));
		return;
	}

	// Default Foggia; gli eventi Android in coda (spawn reale, cache, mode)
	// hanno priorita' e vengono applicati prima del primo LoadArea.
	if (Eggs != nullptr) Eggs->SetGeoOrigin(OriginLat, OriginLng);
	if (Tiles != nullptr)
	{
		Tiles->SetGeoOrigin(OriginLat, OriginLng);
		Tiles->OnTilesLoaded.AddUObject(
			this, &AHuntixGameMode::HandleTilesReady);
	}

	const bool bAndroidLoadedArea = FHuntixAndroidBridge::FlushPending();
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[GameMode] FlushPending: bAndroidLoadedArea=%d refLat=%.6f refLng=%.6f starterHouse=%d"),
		bAndroidLoadedArea ? 1 : 0,
		Tiles != nullptr ? Tiles->GetRefLat() : 0.0,
		Tiles != nullptr ? Tiles->GetRefLng() : 0.0,
		bTeleportToStarterHouse ? 1 : 0));
	if (Eggs != nullptr) Eggs->RegisterStadiumEggs();

	// Una sola richiesta iniziale: FlushPending restituisce true anche quando
	// Android ha gia' avviato un LoadArea ma le tile non sono ancora arrivate.
	// Non lanciare un secondo batch che renderebbe obsolete le prime risposte.
	if (Tiles != nullptr && !bAndroidLoadedArea)
	{
		FHuntixAndroidBridge::Diag(
			TEXT("[GameMode] Nessun PlayerPosition/LoadArea da Android: carico area default (3x3)"));
		Tiles->LoadArea(Tiles->GetRefLat(), Tiles->GetRefLng(), 1);
	}
	else if (Tiles != nullptr)
	{
		FHuntixAndroidBridge::Diag(
			TEXT("[GameMode] Area iniziale gia' richiesta dagli eventi Android; nessun fallback duplicato."));
	}
}

void AHuntixGameMode::SetupSceneLighting()
{
	UWorld* World = GetWorld();
	if (World == nullptr) return;

	// Sole direzionale: mobile, caldo, senza atmosfera nativa (il renderer
	// mobile non la disegna e il flag spegneva il contributo del sole).
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		ADirectionalLight* Sun = *It;
		if (Sun == nullptr) continue;
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetActorRotation(FRotator(-48.f, 35.f, 0.f));
		if (UDirectionalLightComponent* Comp = Cast<UDirectionalLightComponent>(
			Sun->GetLightComponent()))
		{
			Comp->SetMobility(EComponentMobility::Movable);
			// LDR mobile senza auto-esposizione: oltre ~4 il terreno satura.
			// Mobile: una luce troppo intensa brucia albedo e fa sembrare muri,
			// strade e tetti come superfici piatte. Mantiene contrasto leggibile.
			Comp->SetIntensity(3.2f);
			Comp->SetLightColor(FLinearColor(1.0f, 0.96f, 0.88f));
			Comp->bAtmosphereSunLight = false;
			Comp->SetCastShadows(true);
			Comp->MarkRenderStateDirty();
		}
	}

	// Skylight: mobile e ricaptata, cosi' ambient/cielo illuminano davvero.
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		ASkyLight* Sky = *It;
		if (Sky == nullptr) continue;
		if (USkyLightComponent* Comp = Sky->GetLightComponent())
		{
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetIntensity(1.15f);
			Comp->bLowerHemisphereIsBlack = false;
			Comp->SetLightColor(FLinearColor(0.85f, 0.90f, 1.0f));
			Comp->SourceType = ESkyLightSourceType::SLS_CapturedScene;
			Comp->bRealTimeCapture = true;
			Comp->MarkRenderStateDirty();
			Comp->RecaptureSky();
		}
	}

	// Nebbia altimetrica leggera per profondita' e distanza visiva. Evita il
	// cielo nero/piatto su Android mantenendo un'alba coerente con il sole.
	bool bHasHeightFog = false;
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		bHasHeightFog = true;
		AExponentialHeightFog* Fog = *It;
		if (UExponentialHeightFogComponent* FogComponent = Fog ? Fog->GetComponent() : nullptr)
		{
			FogComponent->SetFogDensity(0.00035f);
			FogComponent->SetFogHeightFalloff(0.20f);
			FogComponent->SetStartDistance(4500.f);
			FogComponent->SetFogInscatteringColor(FLinearColor(0.48f, 0.64f, 0.82f));
			FogComponent->MarkRenderStateDirty();
		}
	}
	if (!bHasHeightFog)
	{
		AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(
			AExponentialHeightFog::StaticClass(),
			FVector::ZeroVector, FRotator::ZeroRotator);
		if (Fog != nullptr)
		{
			if (UExponentialHeightFogComponent* FogComponent = Fog->GetComponent())
			{
				FogComponent->SetFogDensity(0.00035f);
				FogComponent->SetFogHeightFalloff(0.20f);
				FogComponent->SetStartDistance(4500.f);
				FogComponent->SetFogInscatteringColor(FLinearColor(0.48f, 0.64f, 0.82f));
				FogComponent->MarkRenderStateDirty();
			}
		}
	}

	UE_LOG(LogHuntix, Log, TEXT("[GameMode] Luci scena configurate (sole + skylight mobili)."));
}

void AHuntixGameMode::HandleTilesReady()
{
	FHuntixAndroidBridge::Diag(TEXT("[GameMode] HandleTilesReady"));
	AlignPlayerToTerrain();
	SpawnStadiumEggs();
	SpawnStarterHouse();
	SpawnLandmarkBuilding();

	// Riepilogo: se la casa non e' stata spawnata, qui si vede subito il flag.
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[GameMode] post-spawn: bStarterHouseSpawned=%d bStadiumEggsSpawned=%d "
			"bLandmarkSpawned=%d bPendingStarterTeleport=%d"),
		bStarterHouseSpawned ? 1 : 0,
		bStadiumEggsSpawned ? 1 : 0,
		bLandmarkSpawned ? 1 : 0,
		bPendingStarterTeleport ? 1 : 0));

	// Il world builder puo' finire dopo: riallinea quando il terreno ha collisione.
	if (UWorld* World = GetWorld())
	{
		FTimerHandle Tmp;
		World->GetTimerManager().SetTimer(Tmp, [this]()
		{
			FHuntixAndroidBridge::Diag(TEXT("[GameMode] AlignPlayerToTerrain deferred"));
			AlignPlayerToTerrain();
		}, 1.5f, false);
	}
}

void AHuntixGameMode::AlignPlayerToTerrain()
{
	UWorld* World = GetWorld();
	if (World == nullptr) return;

	UGameInstance* GameInstance = GetGameInstance();
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr) return;

	// La casa di partenza gestisce lo spawn del player: non sovrascrivere.
	if (bTeleportToStarterHouse || bPendingStarterTeleport)
	{
		return;
	}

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
	if (Pawn == nullptr)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[GameMode] AlignPlayerToTerrain: pawn NULL originZ=%.0f ref=%.6f,%.6f"),
			OriginZ, Tiles->GetRefLat(), Tiles->GetRefLng()));
		return;
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[GameMode] AlignPlayerToTerrain: pawn ok originZ=%.0f pawnZ=%.0f ref=%.6f,%.6f"),
		OriginZ, Pawn->GetActorLocation().Z, Tiles->GetRefLat(), Tiles->GetRefLng()));

	FVector Location = Pawn->GetActorLocation();
	double Lat = Tiles->GetRefLat();
	double Lng = Tiles->GetRefLng();
	HuntixGeo::ToGeo(Location / 100.0,
		Tiles->GetRefLat(), Tiles->GetRefLng(), Lat, Lng);
	const double GroundZ = Tiles->GetElevationAt(Lat, Lng) * 100.0;
	// Centro capsula = terreno + half-height (88 cm) + piccolo clearance (2 cm).
	// Il vecchio +120 metteva il pedone ~30 cm piu' alto del necessario e con
	// la testa vicino alle architravi dei varchi.
	const double TargetZ = GroundZ + 90.0;
	if (FMath::Abs(Location.Z - TargetZ) > 50.0 || Location.Z < GroundZ + 80.0)
	{
		Location.Z = TargetZ;
		Pawn->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		UE_LOG(LogHuntix, Log, TEXT("[GameMode] Pawn allineato al terreno: Z=%.0f groundZ=%.0f"), Location.Z, GroundZ);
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
	UHuntixEggSubsystem* Eggs = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixEggSubsystem>() : nullptr;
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
		// Snapshot Android: le uova gia' raccolte non tornano in scena.
		if (Eggs != nullptr && Eggs->IsEggCollected(Visual.Id)) continue;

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

void AHuntixGameMode::SpawnStarterHouse()
{
	FHuntixAndroidBridge::Diag(TEXT("[HOUSE_DEM_DIAG_V1] SpawnStarterHouse entered"));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] SpawnStarterHouse entry bTeleportToStarterHouse=%d bStarterHouseSpawned=%d"),
		bTeleportToStarterHouse ? 1 : 0, bStarterHouseSpawned ? 1 : 0));
	if (!bTeleportToStarterHouse)
	{
		FHuntixAndroidBridge::Diag(TEXT("[StarterHouse] salto spawn: bTeleportToStarterHouse=0"));
		return;
	}
	if (bStarterHouseSpawned)
	{
		FHuntixAndroidBridge::Diag(TEXT("[StarterHouse] salto spawn: gia' spawnata"));
		return;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		FHuntixAndroidBridge::Diag(TEXT("[StarterHouse] salto spawn: World NULLO"));
		return;
	}
	UGameInstance* GameInstance = GetGameInstance();
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles == nullptr)
	{
		FHuntixAndroidBridge::Diag(
			TEXT("[StarterHouse] Tiles NULLO: uso OriginLat/OriginLng e quota 0"));
	}

	const double RefLat = Tiles != nullptr ? Tiles->GetRefLat() : OriginLat;
	const double RefLng = Tiles != nullptr ? Tiles->GetRefLng() : OriginLng;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[HOUSE_DEM_DIAG_V1] inputs tiles=%d loaded=%d geos=%d ref=(%.7f,%.7f)"),
		Tiles != nullptr ? 1 : 0,
		Tiles != nullptr ? Tiles->GetLoadedTileCount() : 0,
		Tiles != nullptr ? Tiles->GetLoadedGeos().Num() : 0,
		RefLat, RefLng));
	// Casa sempre vicino al punto di partenza attuale (origine/ref), non hardcoded.
	const double HouseLat = RefLat + 0.00018; // ~20m nord
	const double HouseLng = RefLng + 0.00018; // ~15-20m est
	// La villa e' 26 x 16 m: campiona a passi di 1 m il footprint e il portico.
	// I 9 campioni precedenti mancavano i massimi locali del DEM interpolato,
	// lasciando la superficie del terreno sopra pavimenti e gradini.
	double GroundZ = Tiles != nullptr
		? Tiles->GetElevationAt(HouseLat, HouseLng) * 100.0
		: 0.0;
	int32 GroundSamples = 0;
	int32 LoadedGroundSamples = 0;
	double MinGroundSampleZ = TNumericLimits<double>::Max();
	double MaxGroundSampleZ = -TNumericLimits<double>::Max();
	double MaxGroundSampleLat = HouseLat;
	double MaxGroundSampleLng = HouseLng;
	if (Tiles != nullptr)
	{
		const double HalfX = 13.0; // 26 m / 2
		const double HalfY = 8.0;  // 16 m / 2
		GroundZ = -1.0e9;
		for (double OffsetX = -HalfX; OffsetX <= HalfX + 0.01; OffsetX += 1.0)
		{
			for (double OffsetY = -HalfY - 2.0;
				OffsetY <= HalfY + 0.01; OffsetY += 1.0)
			{
				double Lat = HouseLat;
				double Lng = HouseLng;
				HuntixGeo::ToGeo(FVector(OffsetX, OffsetY, 0.0),
					HouseLat, HouseLng, Lat, Lng);
				const double SampleZ = Tiles->GetElevationAt(Lat, Lng) * 100.0;
				MinGroundSampleZ = FMath::Min(MinGroundSampleZ, SampleZ);
				if (SampleZ > MaxGroundSampleZ)
				{
					MaxGroundSampleZ = SampleZ;
					MaxGroundSampleLat = Lat;
					MaxGroundSampleLng = Lng;
				}
				if (Tiles->IsTileLoaded(Lat, Lng)) ++LoadedGroundSamples;
				GroundZ = FMath::Max(GroundZ, SampleZ);
				++GroundSamples;
			}
		}
		GroundZ += 20.0;
	}
	const FVector Location = HuntixGeo::ToLocalUE(
		HouseLat, HouseLng,
		RefLat, RefLng, GroundZ);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[HOUSE_DEM_DIAG_V1] samples=%d loadedSamples=%d minZ=%.1f maxZ=%.1f "
			"maxAt=(%.7f,%.7f) actorZ=%.1f ref=(%.7f,%.7f) house=(%.7f,%.7f) "
			"loc=(%.0f,%.0f,%.0f)"),
		GroundSamples, LoadedGroundSamples, MinGroundSampleZ, MaxGroundSampleZ,
		MaxGroundSampleLat, MaxGroundSampleLng, GroundZ, RefLat, RefLng,
		HouseLat, HouseLng, Location.X, Location.Y, Location.Z));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] calcolo ref=%.6f,%.6f casa=%.6f,%.6f groundZ=%.1f samples=%d "
			"loc=(%.0f,%.0f,%.0f)"),
		RefLat, RefLng, HouseLat, HouseLng, GroundZ, GroundSamples,
		Location.X, Location.Y, Location.Z));

	// Il kit va scelto PRIMA di FinishSpawning: BeginPlay (quindi Build) gira
	// dentro FinishSpawning, quando la casa e' gia' in scena.
	auto SpawnHouse = [World](const FVector& InLocation, EHuntixHouseKit Kit,
		const FString& InLabel, bool bStarter) -> AHuntixStarterHouse*
	{
		const FTransform XForm(FRotator(0.f, 0.f, 0.f), InLocation);
		AHuntixStarterHouse* Spawned = World->SpawnActorDeferred<AHuntixStarterHouse>(
			AHuntixStarterHouse::StaticClass(), XForm, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Spawned == nullptr)
		{
			return nullptr;
		}
		Spawned->SetHouseKit(Kit, InLabel);
		Spawned->SetStarterHome(bStarter);
		Spawned->FinishSpawning(XForm);
		return Spawned;
	};

	AHuntixStarterHouse* House = SpawnHouse(Location, EHuntixHouseKit::CozyHome,
		TEXT("CASA HUNTIX"), true);
	if (House == nullptr)
	{
		FHuntixAndroidBridge::Diag(
			TEXT("[StarterHouse] spawn FALLITO: SpawnActorDeferred ha restituito NULL"));
		UE_LOG(LogHuntix, Warning, TEXT("[StarterHouse] spawn fallito"));
		return;
	}

	// SpawnActor in gameplay esegue subito BeginPlay(): se i flag qui sotto
	// sono a 0 la casa esiste ma non e' stata costruita (asset mancanti).
	FVector BoundsOrigin = FVector::ZeroVector;
	FVector BoundsExtent = FVector::ZeroVector;
	House->GetActorBounds(false, BoundsOrigin, BoundsExtent);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] attore spawned hidden=%d built=%d collision=%d "
			"boundsOrigin=(%.0f,%.0f,%.0f) boundsExtent=(%.0f,%.0f,%.0f)"),
		House->IsHidden() ? 1 : 0,
		House->IsBuilt() ? 1 : 0,
		House->GetActorEnableCollision() ? 1 : 0,
		BoundsOrigin.X, BoundsOrigin.Y, BoundsOrigin.Z,
		BoundsExtent.X, BoundsExtent.Y, BoundsExtent.Z));

	auto LogHouseSurface = [World, Tiles, RefLat, RefLng](
		const TCHAR* Surface, const FVector& Point)
	{
		double Lat = RefLat;
		double Lng = RefLng;
		HuntixGeo::ToGeo(Point / 100.0, RefLat, RefLng, Lat, Lng);
		const double DemZ = Tiles != nullptr
			? Tiles->GetElevationAt(Lat, Lng) * 100.0 : -1.0;
		const FVector Start(Point.X, Point.Y, Point.Z + 500.f);
		const FVector End(Point.X, Point.Y, Point.Z - 1000.f);
		TArray<FHitResult> Hits;
		FCollisionQueryParams Params(FName(TEXT("HuntixHouseSurfaceDiag")), true);
		for (int32 Index = 0; Index < 5; ++Index)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(
				Hit, Start, End, ECC_WorldStatic, Params))
			{
				break;
			}
			Hits.Add(Hit);
			if (AActor* HitActor = Hit.GetActor())
			{
				Params.AddIgnoredActor(HitActor);
			}
			else
			{
				break;
			}
		}
		FString HitSummary;
		for (int32 Index = 0; Index < FMath::Min(Hits.Num(), 5); ++Index)
		{
			const FHitResult& Hit = Hits[Index];
			if (!HitSummary.IsEmpty()) HitSummary += TEXT("|");
			HitSummary += FString::Printf(TEXT("%s/%s@%.1f"),
				Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"),
				Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"),
				Hit.ImpactPoint.Z);
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[HOUSE_DEM_DIAG_V1] surface=%s point=(%.0f,%.0f,%.0f) "
				"demZ=%.1f hits=%d stack=%s"),
			Surface, Point.X, Point.Y, Point.Z, DemZ, Hits.Num(),
			HitSummary.IsEmpty() ? TEXT("none") : *HitSummary));
	};
	const FVector HouseOrigin = House->GetActorLocation();
	const FVector PlayerPoint = House->GetPlayerSpawnPoint();
	LogHouseSurface(TEXT("interior"), PlayerPoint);
	LogHouseSurface(TEXT("slab-center"), HouseOrigin);
	LogHouseSurface(TEXT("porch"), HouseOrigin + FVector(0.f, -950.f, 0.f));

	// ── Vicinato: una casa per kit (Quaternius, Kenney, Loafbrr) ────────────
	// A piedi dalla casa home, su lati diversi, ognuna con la propria etichetta.
	struct FNeighborSpec
	{
		EHuntixHouseKit Kit;
		const TCHAR* Label;
		FVector Offset; // cm: X = est, Y = nord, relativo alla casa home
	};
	const FNeighborSpec Neighbors[] = {
		{ EHuntixHouseKit::Quaternius, TEXT("VICINO QUATERNIUS"), FVector(2600.f, 0.f, 0.f) },
		{ EHuntixHouseKit::Kenney,     TEXT("VICINO KENNEY"),     FVector(-2600.f, 0.f, 0.f) },
		{ EHuntixHouseKit::Loafbrr,    TEXT("VICINO LOAFBRR"),    FVector(0.f, 1900.f, 0.f) },
	};
	for (const FNeighborSpec& Spec : Neighbors)
	{
		// Ogni vicino poggia sulla quota DEM del SUO punto (non su quella home).
		double NLat = HouseLat;
		double NLng = HouseLng;
		HuntixGeo::ToGeo(FVector(Spec.Offset.X / 100.0, Spec.Offset.Y / 100.0, 0.0),
			HouseLat, HouseLng, NLat, NLng);
		const double NGroundZ = Tiles != nullptr
			? Tiles->GetElevationAt(NLat, NLng) * 100.0 : GroundZ;
		const FVector NLocation = Location + FVector(Spec.Offset.X, Spec.Offset.Y,
			NGroundZ - GroundZ);
		AHuntixStarterHouse* Neighbor = SpawnHouse(NLocation, Spec.Kit, Spec.Label, false);
		if (Neighbor == nullptr)
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[StarterHouse] vicino %s NON spawnato"), Spec.Label));
			continue;
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[StarterHouse] vicino %s kit=%d loc=(%.0f,%.0f,%.0f) groundZ=%.1f "
				"mesh=%d mancanti=%d"),
			Spec.Label, static_cast<int32>(Spec.Kit),
			NLocation.X, NLocation.Y, NLocation.Z, NGroundZ,
			Neighbor->GetMeshCount(), Neighbor->GetMissingMeshCount()));
		UE_LOG(LogHuntix, Log, TEXT("[StarterHouse] vicino %s a (%.0f,%.0f,%.0f) mesh=%d"),
			Spec.Label, NLocation.X, NLocation.Y, NLocation.Z, Neighbor->GetMeshCount());
	}

	bStarterHouseSpawned = true;
	StarterHouseSpawnPoint = House->GetPlayerSpawnPoint();
	bPendingStarterTeleport = true;
	UE_LOG(LogHuntix, Log, TEXT("[StarterHouse] spawnata a (%.0f,%.0f,%.0f) spawnPlayer=(%.0f,%.0f,%.0f)"),
		Location.X, Location.Y, Location.Z,
		StarterHouseSpawnPoint.X, StarterHouseSpawnPoint.Y, StarterHouseSpawnPoint.Z);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] spawn ok loc=(%.0f,%.0f,%.0f) player=(%.0f,%.0f,%.0f)"),
		Location.X, Location.Y, Location.Z,
		StarterHouseSpawnPoint.X, StarterHouseSpawnPoint.Y, StarterHouseSpawnPoint.Z));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] bPendingStarterTeleport=%d bPendingLandmarkTeleport=%d"),
		bPendingStarterTeleport ? 1 : 0, bPendingLandmarkTeleport ? 1 : 0));

	SpawnHouseProps(Location, GroundZ);
	SpawnStarterVehicle();
	// I vecchi cubi-decorazione (SpawnHouseFixtures) sono stati rimossi: ora
	// gli arredi veri dei kit sono attori interattivi dentro la villa.
	TeleportPlayerToStarterHouse();
}

void AHuntixGameMode::SpawnStarterVehicle()
{
	if (StarterVehicle != nullptr) return;
	UWorld* World = GetWorld();
	if (World == nullptr) return;

	// Auto iniziale a pochi passi dal giocatore, appena fuori dall'uscita.
	// Quota DEM + piccolo offset, fuori dall'impronta villa (26x16 m).
	UGameInstance* GameInstance = GetGameInstance();
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	const double RefLat = Tiles != nullptr ? Tiles->GetRefLat() : OriginLat;
	const double RefLng = Tiles != nullptr ? Tiles->GetRefLng() : OriginLng;
	const FVector HouseCenter = HuntixGeo::ToLocalUE(
		RefLat + 0.00018, RefLng + 0.00018, RefLat, RefLng, 0.f);

	const TArray<FVector> Candidates = {
		StarterHouseSpawnPoint + FVector(0.f, -700.f, 0.f),
		StarterHouseSpawnPoint + FVector(250.f, -700.f, 0.f),
		StarterHouseSpawnPoint + FVector(-250.f, -700.f, 0.f),
		StarterHouseSpawnPoint + FVector(500.f, -300.f, 0.f),
		HouseCenter + FVector(0.f, -1200.f, 0.f),
		HouseCenter + FVector(1100.f, -1200.f, 0.f)
	};
	FVector VehicleLoc = StarterHouseSpawnPoint + FVector(0.f, -700.f, 0.f);
	FRotator VehicleRot = FRotator(0.f, 35.f, 0.f);
	for (const FVector& Cand : Candidates)
	{
		// Fuori impronta villa (26x16m = 1300x800cm half) + margine 50cm.
		if (FMath::Abs(Cand.X - HouseCenter.X) < 1350.f &&
			FMath::Abs(Cand.Y - HouseCenter.Y) < 850.f)
		{
			continue;
		}
		double Lat = 0.0;
		double Lng = 0.0;
		HuntixGeo::ToGeo(FVector(Cand.X, Cand.Y, 0.f), RefLat, RefLng, Lat, Lng);
		const float GroundZ = Tiles != nullptr
			? static_cast<float>(Tiles->GetElevationAt(Lat, Lng) * 100.0) + 12.f
			: StarterHouseSpawnPoint.Z;
		VehicleLoc = FVector(Cand.X, Cand.Y, GroundZ);
		VehicleRot = FRotator(0.f, 35.f, 0.f);
		break;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	StarterVehicle = World->SpawnActor<AHuntixVehiclePawn>(
		AHuntixVehiclePawn::StaticClass(), VehicleLoc, VehicleRot, Params);
	if (StarterVehicle == nullptr)
	{
		FHuntixAndroidBridge::Diag(TEXT("[Vehicle] spawn veicolo iniziale FALLITO"));
		return;
	}
	StarterVehicle->SetVehicleVariant(0);
		const float DistFromPlayerCm = FVector::Dist2D(VehicleLoc, StarterHouseSpawnPoint);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Vehicle] spawn iniziale variant=red loc=(%.0f,%.0f,%.0f) distPlayer=%.0fcm guidabile=1"),
		VehicleLoc.X, VehicleLoc.Y, VehicleLoc.Z, DistFromPlayerCm));
}

void AHuntixGameMode::SpawnHouseProps(const FVector& HouseLocation, double /*GroundZ*/)
{
	UWorld* World = GetWorld();
	if (!World) return;

	auto Load = [](const TCHAR* P) -> UStaticMesh* { return LoadObject<UStaticMesh>(nullptr, P); };
	UStaticMesh* Cube = Load(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Sphere = Load(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Cylinder = Load(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cone = Load(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (!Cube) Cube = Sphere;
	if (!Sphere) Sphere = Cube;
	if (!Cylinder) Cylinder = Cube;
	if (!Cone) Cone = Cube;
	if (!Cube) return;

	struct FDef {
		const TCHAR* Id; const TCHAR* Name; EHuntixPropKind Kind;
		UStaticMesh* Mesh; FVector Scale; FVector LocalPos; FLinearColor Color;
	};
	const float Z = 5.f; // sopra il pavimento (pavimento casa a Z locale 0)
	const FDef Defs[] = {
		{ TEXT("vase_atrio"),    TEXT("Vaso"),            EHuntixPropKind::Generic,      Cone,     FVector(0.25f,0.25f,0.45f), FVector(-200.f,-450.f,Z+22.f), FLinearColor(0.20f,0.35f,0.55f,1.f) },
		{ TEXT("book_atrio"),    TEXT("Libro"),           EHuntixPropKind::Generic,      Cube,     FVector(0.18f,0.24f,0.05f), FVector(-120.f,-420.f,Z+3.f),  FLinearColor(0.55f,0.15f,0.12f,1.f) },
		{ TEXT("mug_atrio"),     TEXT("Tazza"),           EHuntixPropKind::Generic,      Cylinder, FVector(0.10f,0.10f,0.12f), FVector(-80.f,-430.f,Z+6.f),  FLinearColor(0.85f,0.82f,0.75f,1.f) },
		{ TEXT("ball_atrio"),    TEXT("Palla"),           EHuntixPropKind::Generic,      Sphere,   FVector(0.22f,0.22f,0.22f), FVector(120.f,-380.f,Z+11.f), FLinearColor(0.80f,0.25f,0.15f,1.f) },
		{ TEXT("box_atrio"),     TEXT("Scatola"),         EHuntixPropKind::Generic,      Cube,     FVector(0.35f,0.25f,0.20f), FVector(220.f,-460.f,Z+10.f), FLinearColor(0.55f,0.38f,0.20f,1.f) },
		{ TEXT("bottle_atrio"),  TEXT("Bottiglia"),       EHuntixPropKind::Generic,      Cylinder, FVector(0.07f,0.07f,0.28f), FVector(-260.f,-360.f,Z+14.f), FLinearColor(0.15f,0.45f,0.20f,1.f) },
		{ TEXT("pan_atrio"),     TEXT("Pentola"),         EHuntixPropKind::Generic,      Cylinder, FVector(0.22f,0.22f,0.10f), FVector(-320.f,-520.f,Z+5.f),  FLinearColor(0.30f,0.30f,0.32f,1.f) },
		{ TEXT("lamp_atrio"),    TEXT("Lampada da tavolo"),EHuntixPropKind::Generic,     Cone,     FVector(0.18f,0.18f,0.35f), FVector(320.f,-520.f,Z+18.f), FLinearColor(0.85f,0.72f,0.35f,1.f) },
		{ TEXT("stool_atrio"),   TEXT("Sgabello"),        EHuntixPropKind::Generic,      Cylinder, FVector(0.28f,0.28f,0.25f), FVector(0.f,-300.f,Z+13.f),   FLinearColor(0.35f,0.22f,0.12f,1.f) },
		{ TEXT("crate_atrio"),   TEXT("Cassa"),           EHuntixPropKind::Generic,      Cube,     FVector(0.40f,0.40f,0.30f), FVector(260.f,-300.f,Z+15.f), FLinearColor(0.45f,0.30f,0.16f,1.f) },
		// Vetri rompibili/riparabili (Riflesso caccia alle uova: uova in casa -> anche cura della casa)
		{ TEXT("glass_window_l"),TEXT("Vetro finestra sx"),EHuntixPropKind::Glass,       Cube,     FVector(0.02f,0.60f,0.80f), FVector(-420.f,-200.f,Z+90.f),FLinearColor(0.60f,0.78f,0.90f,0.35f) },
		{ TEXT("glass_window_r"),TEXT("Vetro finestra dx"),EHuntixPropKind::Glass,       Cube,     FVector(0.02f,0.60f,0.80f), FVector(420.f,-200.f,Z+90.f), FLinearColor(0.60f,0.78f,0.90f,0.35f) },
		// Uovo nascosto in casa (Riflesso caccia alle uova)
		{ TEXT("egg_house_01"),  TEXT("Uovo nascosto"),   EHuntixPropKind::CollectibleEgg, Sphere, FVector(0.18f,0.18f,0.24f), FVector(-60.f,-250.f,Z+12.f), FLinearColor(0.95f,0.80f,0.20f,1.f) },
	};

	int32 Spawned = 0;
	for (const FDef& D : Defs)
	{
		const FVector Pos = HouseLocation + D.LocalPos;
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		AHuntixPropActor* Prop = World->SpawnActor<AHuntixPropActor>(AHuntixPropActor::StaticClass(), Pos, FRotator::ZeroRotator, P);
		if (!Prop) continue;
		Prop->PropId = D.Id;
		Prop->DisplayName = D.Name;
		Prop->Kind = D.Kind;
		Prop->SetupVisual(D.Mesh ? D.Mesh : Cube, D.Scale, D.Color);
		++Spawned;
	}

	FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[HouseProps] spawnati %d oggetti interattivi in casa"), Spawned));
	UE_LOG(LogHuntix, Log, TEXT("[HouseProps] spawnati %d oggetti interattivi"), Spawned);
}
void AHuntixGameMode::TeleportPlayerToStarterHouse()
{
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] TeleportPlayerToStarterHouse entry pending=%d attempts=%d "
			"spawnPoint=(%.0f,%.0f,%.0f)"),
		bPendingStarterTeleport ? 1 : 0, StarterTeleportAttempts,
		StarterHouseSpawnPoint.X, StarterHouseSpawnPoint.Y, StarterHouseSpawnPoint.Z));
	if (!bPendingStarterTeleport)
	{
		FHuntixAndroidBridge::Diag(
			TEXT("[StarterHouse] teleport saltato: nessun teleport in attesa"));
		return;
	}
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		FHuntixAndroidBridge::Diag(TEXT("[StarterHouse] teleport: World NULLO"));
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (Pawn == nullptr)
	{
		++StarterTeleportAttempts;
		// Loggo solo i primi tentativi: se il pawn non arriva mai non voglio
		// inondare il log ogni 0.25s.
		if (StarterTeleportAttempts <= 40)
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[StarterHouse] pawn NULLO, riprovo tra 0.25s (tentativo %d)"),
				StarterTeleportAttempts));
		}
		FTimerHandle Tmp;
		World->GetTimerManager().SetTimer(Tmp, [this]() { TeleportPlayerToStarterHouse(); }, 0.25f, false);
		return;
	}
	const bool bTeleported = Pawn->TeleportTo(
		StarterHouseSpawnPoint, FRotator(0.f, 90.f, 0.f), false, true);
	if (PC) PC->SetControlRotation(FRotator(0.f, 90.f, 0.f));
	bPendingStarterTeleport = false;
	bPendingLandmarkTeleport = false;
	World->GetTimerManager().ClearTimer(LandmarkTeleportTimer);
	bool bFlying = false;
	if (UCharacterMovementComponent* Move = Pawn->FindComponentByClass<UCharacterMovementComponent>())
	{
		Move->StopMovementImmediately();
		// Locomozione reale del pedone: MOVE_Flying + gravita'/aggancio DEM
		// gestiti da AHuntixCharacter (MOVE_Walking non funziona sul terreno
		// ProceduralMesh e rompe il nostro modello verticale).
		Move->SetMovementMode(MOVE_Flying);
		Move->Velocity = FVector::ZeroVector;
		bFlying = true;
	}
	const FVector FinalLoc = Pawn->GetActorLocation();
	// Diag floor subito dopo teleport: verifica che lo slab villa sia hit-testabile.
	{
		FHitResult Hit;
		FCollisionQueryParams P(FName(TEXT("HuntixSpawnFloorDiag")), false, Pawn);
		const FVector S = FinalLoc + FVector(0.f,0.f,120.f);
		const FVector E = FinalLoc - FVector(0.f,0.f,500.f);
		const bool bHit = World->LineTraceSingleByChannel(Hit, S, E, ECC_WorldStatic, P);
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[StarterHouse] spawnFloorDiag hit=%d z=%.0f actor=%s comp=%s start=%.0f,%.0f,%.0f end=%.0f,%.0f,%.0f"),
			bHit ? 1 : 0, bHit ? Hit.ImpactPoint.Z : -9999.f,
			bHit && Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"),
			bHit && Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"),
			S.X,S.Y,S.Z,E.X,E.Y,E.Z));
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] teleport eseguito ok=%d pawnLoc=(%.0f,%.0f,%.0f) movimento=%s "
			"attempts=%d"),
		bTeleported ? 1 : 0,
		FinalLoc.X, FinalLoc.Y, FinalLoc.Z,
		bFlying ? TEXT("Flying") : TEXT("nessuna componente movimento"),
		StarterTeleportAttempts));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] player teletrasportato (%.0f,%.0f,%.0f)"),
		StarterHouseSpawnPoint.X, StarterHouseSpawnPoint.Y, StarterHouseSpawnPoint.Z));
}

void AHuntixGameMode::SpawnLandmarkBuilding()
{
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Landmark] entry bSpawnLandmarkBuilding=%d bLandmarkSpawned=%d"),
		bSpawnLandmarkBuilding ? 1 : 0, bLandmarkSpawned ? 1 : 0));
	if (!bSpawnLandmarkBuilding)
	{
		FHuntixAndroidBridge::Diag(TEXT("[Landmark] salto: bSpawnLandmarkBuilding=0"));
		return;
	}
	if (bLandmarkSpawned)
	{
		FHuntixAndroidBridge::Diag(TEXT("[Landmark] salto: gia' spawnato"));
		return;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		FHuntixAndroidBridge::Diag(TEXT("[Landmark] salto: World NULLO"));
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;

	const double RefLat = Tiles != nullptr ? Tiles->GetRefLat() : LandmarkLat;
	const double RefLng = Tiles != nullptr ? Tiles->GetRefLng() : LandmarkLng;

	// Il landmark e' un contenuto demo di Foggia: spawn e teleport hanno senso
	// solo se il giocatore parte in zona. Per le altre citta' il mondo resta
	// quello scelto (senza edifici di Via Silvio Pellico a 800 km di distanza).
	if (Tiles != nullptr)
	{
		const double DLat = (RefLat - LandmarkLat) * 111320.0;
		const double DLng = (RefLng - LandmarkLng) *
			111320.0 * FMath::Cos(FMath::DegreesToRadians(RefLat));
		const double DistanceM = FMath::Sqrt(DLat * DLat + DLng * DLng);
		const bool bFirstGame = (Tiles != nullptr) ? Tiles->IsFirstGame() : true;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Landmark] distanza=%.0f m firstGame=%d bTeleportToLandmark=%d "
				"bTeleportToStarterHouse=%d bStarterHouseSpawned=%d"),
			DistanceM, bFirstGame ? 1 : 0, bTeleportToLandmark ? 1 : 0,
			bTeleportToStarterHouse ? 1 : 0, bStarterHouseSpawned ? 1 : 0));
		if (DistanceM > 3000.0)
		{
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Landmark] salto spawn: distanza %.0f m > 3000 m"), DistanceM));
			UE_LOG(LogHuntix, Log,
				TEXT("Landmark Foggia saltato: spawn a %.0f m dall'edificio (firstGame=%d)."),
				DistanceM, bFirstGame ? 1 : 0);
			// Avvio successivo: ripristina comunque l'ultima posizione salvata.
			if (!bFirstGame && bTeleportToLandmark)
			{
				bPendingLandmarkTeleport = true;
				TeleportPlayerToLandmark();
				if (bPendingLandmarkTeleport)
				{
					World->GetTimerManager().SetTimer(LandmarkTeleportTimer, this,
						&AHuntixGameMode::TeleportPlayerToLandmark, 0.5f, true);
				}
			}
			return;
		}
		if (DistanceM > 1200.0)
		{
			// Troppo lontano per il teleport davanti alla porta: l'edificio
			// resta visitabile camminando, ma non si sposta il pedone.
			bTeleportToLandmark = false;
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Landmark] distanza %.0f m > 1200 m: teleport al landmark disattivato"),
				DistanceM));
		}
	}
	const double GroundZ = Tiles != nullptr
		? Tiles->GetElevationAt(LandmarkLat, LandmarkLng) * 100.0
		: 0.0;

	const FVector Location = HuntixGeo::ToLocalUE(
		LandmarkLat, LandmarkLng, RefLat, RefLng, GroundZ);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHuntixLandmarkBuilding* Building = World->SpawnActor<AHuntixLandmarkBuilding>(
		AHuntixLandmarkBuilding::StaticClass(),
		Location, FRotator::ZeroRotator, Params);
	if (Building == nullptr)
	{
		FHuntixAndroidBridge::Diag(
			TEXT("[Landmark] spawn FALLITO: SpawnActor ha restituito NULL"));
		UE_LOG(LogHuntix, Warning,
			TEXT("Spawn edificio entrabile fallito a (%.5f, %.5f)."),
			LandmarkLat, LandmarkLng);
		return;
	}

	bLandmarkSpawned = true;
	UE_LOG(LogHuntix, Log,
		TEXT("Edificio entrabile in Via Silvio Pellico (Foggia): (%.5f, %.5f) -> (%.0f, %.0f, %.0f) cm."),
		LandmarkLat, LandmarkLng, Location.X, Location.Y, Location.Z);

	const bool bFirstGame = (Tiles != nullptr) ? Tiles->IsFirstGame() : true;
	// Punto interno "camera da letto" (centro stanza, leggermente verso nord)
	// usato al PRIMO AVVIO. Per gli avvii successivi si usa l'ultima posizione
	// salvata (RefLat/RefLng) e NON si forza il teleport al landmark.
	const FVector BedroomSpot = Location + FVector(0.f, 80.f, 120.f);
	// Punto libero davanti alla porta sud (fallback/debug).
	LandmarkDoorSpot = Location + FVector(
		0.f, -static_cast<float>(HuntixPlaces::LandmarkDoorOffsetCm), 150.f);

	int32 PlayerStartsMoved = 0;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		FVector StartLoc;
		if (bFirstGame)
		{
			StartLoc = BedroomSpot;
		}
		else
		{
			// Avvio successivo: posiziona il PlayerStart alla posizione salvata.
			const double SavedLat = Tiles != nullptr ? Tiles->GetRefLat() : OriginLat;
			const double SavedLng = Tiles != nullptr ? Tiles->GetRefLng() : OriginLng;
			const double RefZ = Tiles != nullptr
				? Tiles->GetElevationAt(SavedLat, SavedLng) * 100.0 + 120.0
				: Location.Z + 100.f;
			StartLoc = HuntixGeo::ToLocalUE(SavedLat, SavedLng, SavedLat, SavedLng, RefZ);
		}
		It->SetActorLocation(StartLoc, false, nullptr,
			ETeleportType::TeleportPhysics);
		++PlayerStartsMoved;
	}

	const double LogRefLat = Tiles != nullptr ? Tiles->GetRefLat() : OriginLat;
	const double LogRefLng = Tiles != nullptr ? Tiles->GetRefLng() : OriginLng;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Spawn] firstGame=%d edificio=(%.0f,%.0f,%.0f) bedroom=(%.0f,%.0f,%.0f) ref=%.6f,%.6f playerStarts=%d"),
		bFirstGame ? 1 : 0,
		Location.X, Location.Y, Location.Z,
		BedroomSpot.X, BedroomSpot.Y, BedroomSpot.Z,
		LogRefLat, LogRefLng, PlayerStartsMoved));

	// Primo avvio: dentro la camera da letto. Avvio successivo: ultima posizione salvata.
	// Se la casa starter e' attiva, gestisce lei lo spawn.
	bPendingLandmarkTeleport = bTeleportToLandmark && !bTeleportToStarterHouse && !bStarterHouseSpawned;
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Landmark] teleport soppresso=%d (bTeleportToLandmark=%d "
			"bTeleportToStarterHouse=%d bStarterHouseSpawned=%d) pending=%d"),
		(!bPendingLandmarkTeleport && bTeleportToLandmark) ? 1 : 0,
		bTeleportToLandmark ? 1 : 0, bTeleportToStarterHouse ? 1 : 0,
		bStarterHouseSpawned ? 1 : 0, bPendingLandmarkTeleport ? 1 : 0));
	if (bPendingLandmarkTeleport)
	{
		TeleportPlayerToLandmark();
		if (bPendingLandmarkTeleport)
		{
			World->GetTimerManager().SetTimer(LandmarkTeleportTimer, this,
				&AHuntixGameMode::TeleportPlayerToLandmark, 0.5f, true);
		}
	}
}

void AHuntixGameMode::TeleportPlayerToLandmark()
{
	if (!bPendingLandmarkTeleport) return;

	UWorld* World = GetWorld();
	APlayerController* Controller = World != nullptr
		? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = Controller != nullptr ? Controller->GetPawn() : nullptr;
	if (Pawn == nullptr) return;

	UGameInstance* GameInstance = GetGameInstance();
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	const bool bFirstGame = (Tiles != nullptr) ? Tiles->IsFirstGame() : true;

	FVector Target;
	FRotator TargetRot(0.f, 180.f, 0.f); // guarda verso la porta (sud) dentro la stanza
	const TCHAR* ModeLabel = TEXT("bedroom");

	if (bFirstGame)
	{
		// Primo avvio: dentro la camera da letto della casa iniziale.
		const double GroundZ = Tiles != nullptr
			? Tiles->GetElevationAt(LandmarkLat, LandmarkLng) * 100.0
			: 0.0;
		const FVector BuildingLoc = HuntixGeo::ToLocalUE(
			LandmarkLat, LandmarkLng,
			Tiles != nullptr ? Tiles->GetRefLat() : OriginLat,
			Tiles != nullptr ? Tiles->GetRefLng() : OriginLng,
			GroundZ);
		Target = BuildingLoc + FVector(0.f, 80.f, 120.f);
		TargetRot = FRotator(-5.f, 180.f, 0.f); // rivolto verso la porta/uscita
	}
	else
	{
		// Avvio successivo: ripristina ultima posizione salvata.
		const double RefLat = Tiles != nullptr ? Tiles->GetRefLat() : OriginLat;
		const double RefLng = Tiles != nullptr ? Tiles->GetRefLng() : OriginLng;
		const double GroundZ = Tiles != nullptr
			? Tiles->GetElevationAt(RefLat, RefLng) * 100.0
			: 0.0;
		Target = HuntixGeo::ToLocalUE(RefLat, RefLng, RefLat, RefLng, GroundZ + 120.0);
		TargetRot = FRotator(-5.f, 90.f, 0.f);
		ModeLabel = TEXT("lastPosition");
	}

	bPendingLandmarkTeleport = false;
	World->GetTimerManager().ClearTimer(LandmarkTeleportTimer);

	const bool bTeleported = Pawn->TeleportTo(Target, TargetRot, false, true);
	Controller->SetControlRotation(TargetRot);
	if (UCharacterMovementComponent* Move =
		Pawn->FindComponentByClass<UCharacterMovementComponent>())
	{
		Move->StopMovementImmediately();
		Move->SetMovementMode(MOVE_Flying);
	}
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Spawn] mode=%s target=(%.0f,%.0f,%.0f) ok=%d firstGame=%d"),
		ModeLabel, Target.X, Target.Y, Target.Z, bTeleported ? 1 : 0,
		bFirstGame ? 1 : 0));
}
