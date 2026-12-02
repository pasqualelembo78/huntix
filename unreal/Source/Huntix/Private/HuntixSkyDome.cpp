#include "HuntixSkyDome.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Logging/LogMacros.h"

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
	SkyMesh->SetRelativeScale3D(FVector(1000.f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SkyMeshAsset(
		TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"));
	if (SkyMeshAsset.Succeeded())
	{
		SkyMesh->SetStaticMesh(SkyMeshAsset.Object);
	}
	else
	{
		UE_LOG(LogHuntixSky, Warning, TEXT("SM_SkySphere non trovata."));
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SkyMaterialAsset(
		TEXT("/Engine/EngineSky/SkyAtmosphere/SkyAtmosphere_MaterialSkyDome.SkyAtmosphere_MaterialSkyDome"));
	if (SkyMaterialAsset.Succeeded())
	{
		SkyMesh->SetMaterial(0, SkyMaterialAsset.Object);
		if (UMaterial* Mat = Cast<UMaterial>(SkyMaterialAsset.Object))
		{
			Mat->bIsSky = true;
		}
	}
	else
	{
		// Fallback: materiale semplice IsSky gia' cotto.
		static ConstructorHelpers::FObjectFinder<UMaterialInterface> FallbackMat(
			TEXT("/Engine/EngineSky/M_SimpleSkyDome.M_SimpleSkyDome"));
		if (FallbackMat.Succeeded())
		{
			SkyMesh->SetMaterial(0, FallbackMat.Object);
			if (UMaterial* Mat = Cast<UMaterial>(FallbackMat.Object))
			{
				Mat->bIsSky = true;
			}
		}
		else
		{
			UE_LOG(LogHuntixSky, Warning, TEXT("Materiale sky non trovato."));
		}
	}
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