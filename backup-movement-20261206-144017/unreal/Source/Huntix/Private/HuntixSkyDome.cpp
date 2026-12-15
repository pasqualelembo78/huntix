#include "HuntixSkyDome.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Logging/LogMacros.h"

#include "HuntixAndroidBridge.h"

DEFINE_LOG_CATEGORY_STATIC(LogHuntixSky, Log, All);

AHuntixSkyDome::AHuntixSkyDome()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SkyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SkyMesh"));
	RootComponent = SkyMesh;
	SkyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkyMesh->SetGenerateOverlapEvents(false);
	SkyMesh->SetCastShadow(false);
	SkyMesh->bReceivesDecals = false;
	SkyMesh->SetMobility(EComponentMobility::Movable);
	// Scala molto ampia: 1000 (500m) era troppo piccolo e faceva sembrare il mondo nero oltre la bolla.
	SkyMesh->SetRelativeScale3D(FVector(50000.f));

	// La sfera deve essere visibile dall'interno: il materiale e' two-sided.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SkyMeshAsset(
		TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"));
	if (SkyMeshAsset.Succeeded())
	{
		SkyMesh->SetStaticMesh(SkyMeshAsset.Object);
		FHuntixAndroidBridge::Diag(TEXT("[SkyDome] mesh=SM_SkySphere"));
	}
	else
	{
		// Fallback robusto: una normale sfera engine (materiale two-sided).
		static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(
			TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		if (SphereAsset.Succeeded())
		{
			SkyMesh->SetStaticMesh(SphereAsset.Object);
			FHuntixAndroidBridge::Diag(TEXT("[SkyDome] mesh=fallback Sphere"));
		}
		else
		{
			FHuntixAndroidBridge::Diag(TEXT("[SkyDome] ERRORE: nessuna mesh sky trovata"));
		}
		UE_LOG(LogHuntixSky, Warning, TEXT("SM_SkySphere non trovata: uso Sphere."));
	}

	// Materiale dedicato HUNTIX: gradiente unlit, nessuna texture rotta.
	// I vecchi materiali dell'EngineSky dipendono da T_Sky_Blue (senza mip)
	// e in cooked su Android rendevano il cielo nero.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> HuntixSkyMat(
		TEXT("/Game/Huntix/Materials/M_HuntixSky.M_HuntixSky"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SimpleSkyMat(
		TEXT("/Engine/EngineSky/M_SimpleSkyDome.M_SimpleSkyDome"));
	UMaterialInterface* Chosen = nullptr;
	if (HuntixSkyMat.Succeeded())
	{
		Chosen = HuntixSkyMat.Object;
	}
	else if (SimpleSkyMat.Succeeded())
	{
		Chosen = SimpleSkyMat.Object;
		UE_LOG(LogHuntixSky, Warning,
			TEXT("M_HuntixSky assente: fallback M_SimpleSkyDome."));
	}
	if (Chosen != nullptr)
	{
		SkyMesh->SetMaterial(0, Chosen);
		if (UMaterial* Mat = Cast<UMaterial>(Chosen))
		{
			Mat->bIsSky = true;
		}
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[SkyDome] materiale=%s scale=50000"),
			HuntixSkyMat.Succeeded() ? TEXT("M_HuntixSky") : TEXT("M_SimpleSkyDome")));
	}
	else
	{
		FHuntixAndroidBridge::Diag(TEXT("[SkyDome] ERRORE: nessun materiale sky trovato"));
		UE_LOG(LogHuntixSky, Warning, TEXT("Materiale sky non trovato."));
	}

	// Il cielo non deve essere cullato ne' proiettare ombre.
	SkyMesh->SetCanEverAffectNavigation(false);
	SkyMesh->bReceivesDecals = false;
	SkyMesh->SetBoundsScale(1.f);
}

void AHuntixSkyDome::BeginPlay()
{
	Super::BeginPlay();
	FollowView();
}

void AHuntixSkyDome::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FollowView();
}

void AHuntixSkyDome::FollowView()
{
	UWorld* World = GetWorld();
	if (World == nullptr) return;

	APlayerController* Controller = World->GetFirstPlayerController();
	if (Controller == nullptr) return;

	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	SetActorLocation(ViewLocation);
}