#include "HuntixSkyDome.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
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
	// Scala molto ampia. X negativo per invertire il winding: la sfera resta
	// visibile dall'interno anche se il materiale non e' two-sided.
	SkyMesh->SetRelativeScale3D(FVector(-50000.f, 50000.f, 50000.f));

	SunMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SunMesh"));
	SunMesh->SetupAttachment(SkyMesh);
	SunMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SunMesh->SetGenerateOverlapEvents(false);
	SunMesh->SetCastShadow(false);
	SunMesh->bReceivesDecals = false;
	SunMesh->SetMobility(EComponentMobility::Movable);
	// Sole visivo semplice: sfera luminosa alta nel cielo (scala relativa al dome).
	SunMesh->SetRelativeLocation(FVector(0.0f, 0.25f, 0.72f));
	SunMesh->SetRelativeScale3D(FVector(0.004f, 0.004f, 0.004f));

	// La sfera deve essere visibile dall'interno.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SkyMeshAsset(
		TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"));
	if (SkyMeshAsset.Succeeded())
	{
		SkyMesh->SetStaticMesh(SkyMeshAsset.Object);
		FHuntixAndroidBridge::Diag(TEXT("[SkyDome] mesh=SM_SkySphere"));
	}
	else
	{
		// Fallback robusto: una normale sfera engine.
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

	// Materiale cielo: usare un materiale unlit NON marcato bIsSky.
	// I materiali con bIsSky su mobile vengono instradati nel pass sky-atmosphere
	// e senza nodi atmosfera risultano neri (regressione "cielo nero").
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EmissiveMat(
		TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> UnlitMat(
		TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> HuntixSkyMat(
		TEXT("/Game/Huntix/Materials/M_HuntixSky.M_HuntixSky"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> HuntixFlatMat(
		TEXT("/Game/Huntix/Materials/M_HuntixFlat.M_HuntixFlat"));

	UMaterialInterface* Base = nullptr;
	const TCHAR* BaseName = TEXT("none");
#if PLATFORM_ANDROID
	// Su mobile: preferisci un materiale che risponda sicuramente ai parametri
	// colore (Emissive/Unlit engine). M_HuntixFlat e' fallback packaged.
	if (EmissiveMat.Succeeded())
	{
		Base = EmissiveMat.Object;
		BaseName = TEXT("EmissiveMeshMaterial");
	}
	else if (UnlitMat.Succeeded())
	{
		Base = UnlitMat.Object;
		BaseName = TEXT("M_SimpleUnlitTranslucent");
	}
	else if (HuntixFlatMat.Succeeded())
	{
		Base = HuntixFlatMat.Object;
		BaseName = TEXT("M_HuntixFlat");
	}
	else if (HuntixSkyMat.Succeeded())
	{
		Base = HuntixSkyMat.Object;
		BaseName = TEXT("M_HuntixSky");
	}
#else
	if (EmissiveMat.Succeeded())
	{
		Base = EmissiveMat.Object;
		BaseName = TEXT("EmissiveMeshMaterial");
	}
	else if (UnlitMat.Succeeded())
	{
		Base = UnlitMat.Object;
		BaseName = TEXT("M_SimpleUnlitTranslucent");
	}
	else if (HuntixSkyMat.Succeeded())
	{
		Base = HuntixSkyMat.Object;
		BaseName = TEXT("M_HuntixSky");
	}
#endif

	if (Base != nullptr)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, this);
		if (MID != nullptr)
		{
			// Colore cielo diurno (azzurro). Parametri comuni dei materiali debug.
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.32f, 0.58f, 0.96f, 1.0f));
			const FLinearColor SkyColor(0.36f, 0.62f, 0.98f, 1.0f);
			static const FName ColorNames[] = {
				TEXT(Color), TEXT(BaseColor), TEXT(Tint), TEXT(EmissiveColor), TEXT(Emissive)
			};
			for (const FName& N : ColorNames)
			{
				MID->SetVectorParameterValue(N, SkyColor);
			}
			MID->SetScalarParameterValue(TEXT("Opacity"), 1.0f);
			SkyMesh->SetMaterial(0, MID);
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[SkyDome] materiale=%s(MID) scale=-50000"), BaseName));
		}
		else
		{
			SkyMesh->SetMaterial(0, Base);
			FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[SkyDome] materiale=%s scale=-50000"), BaseName));
		}
	}
	else
	{
		FHuntixAndroidBridge::Diag(TEXT("[SkyDome] ERRORE: nessun materiale sky trovato"));
		UE_LOG(LogHuntixSky, Warning, TEXT("Materiale sky non trovato."));
	}

	// Sole semplice (mobile-friendly): mesh sfera emissiva, niente dipendenze.
	if (SunMesh != nullptr)
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> SunSphere(
			TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		if (SunSphere.Succeeded())
		{
			SunMesh->SetStaticMesh(SunSphere.Object);
		}
		UMaterialInterface* SunBase = nullptr;
		if (EmissiveMat.Succeeded()) SunBase = EmissiveMat.Object;
		else if (UnlitMat.Succeeded()) SunBase = UnlitMat.Object;
		else if (Base != nullptr) SunBase = Base;
		if (SunBase != nullptr)
		{
			UMaterialInstanceDynamic* SunMID = UMaterialInstanceDynamic::Create(SunBase, this);
			if (SunMID != nullptr)
			{
				const FLinearColor SunColor(1.0f, 0.95f, 0.72f, 1.0f);
				static const FName SunNames[] = { TEXT("Color"), TEXT("BaseColor"), TEXT("Tint"), TEXT("EmissiveColor"), TEXT("Emissive") };
				for (const FName& N : SunNames) SunMID->SetVectorParameterValue(N, SunColor);
				SunMID->SetScalarParameterValue(TEXT("Opacity"), 1.0f);
				SunMID->SetScalarParameterValue(TEXT("Emissive"), 3.0f);
				SunMesh->SetMaterial(0, SunMID);
			}
			else
			{
				SunMesh->SetMaterial(0, SunBase);
			}
		}
		SunMesh->SetCanEverAffectNavigation(false);
	}

	// Il cielo non deve essere cullato ne' proiettare ombre.
	SkyMesh->SetCanEverAffectNavigation(false);
	SkyMesh->bReceivesDecals = false;
	SkyMesh->SetBoundsScale(10.f);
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
