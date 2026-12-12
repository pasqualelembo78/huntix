#include "HuntixPropActor.h"

#include "Huntix.h"
#include "HuntixInteractionSubsystem.h"
#include "HuntixAndroidBridge.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AHuntixPropActor::AHuntixPropActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetSimulatePhysics(false);
	Mesh->SetEnableGravity(true);
	Mesh->SetNotifyRigidBodyCollision(true);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
}

void AHuntixPropActor::BeginPlay()
{
	Super::BeginPlay();
	HomeLocation = GetActorLocation();
	HomeRotation = GetActorRotation();
	Mesh->OnComponentHit.AddDynamic(this, &AHuntixPropActor::OnHit);

	// Ripristino dello stato salvato: se lo snapshot Android e' gia' arrivato
	// (o arriva dopo, il subsystem applica gli stati in sospeso alla
	// registrazione) questo prop torna rotto/raccolto/dove era stato lasciato.
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UHuntixInteractionSubsystem* Inter = GI->GetSubsystem<UHuntixInteractionSubsystem>())
		{
			Inter->RegisterActor(this, PropId);
		}
	}
}

void AHuntixPropActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UHuntixInteractionSubsystem* Inter = GI->GetSubsystem<UHuntixInteractionSubsystem>())
		{
			Inter->UnregisterActor(PropId, this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AHuntixPropActor::SetupVisual(UStaticMesh* InMesh, const FVector& Scale, const FLinearColor& Color)
{
	BaseColor = Color;
	if (InMesh)
	{
		Mesh->SetStaticMesh(InMesh);
	}
	Mesh->SetWorldScale3D(Scale);
	HomeLocation = GetActorLocation();
	HomeRotation = GetActorRotation();

	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Huntix/Materials/M_HuntixFlat.M_HuntixFlat"));
	if (!Base)
	{
		Base = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (Base)
	{
		MID = UMaterialInstanceDynamic::Create(Base, this);
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
			Mesh->SetMaterial(0, MID);
		}
	}
	ApplyBrokenVisual();
}

void AHuntixPropActor::BeginCarry()
{
	Mesh->SetSimulatePhysics(false);
	Mesh->SetEnableGravity(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetNotifyRigidBodyCollision(false);
}

void AHuntixPropActor::EndCarry(bool bEnablePhysics)
{
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetEnableGravity(true);
	Mesh->SetSimulatePhysics(bEnablePhysics);
	Mesh->SetNotifyRigidBodyCollision(true);
	if (bEnablePhysics)
	{
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		Mesh->WakeAllRigidBodies();
	}
}

void AHuntixPropActor::Throw(const FVector& Direction, float Strength)
{
	EndCarry(true);
	const FVector Dir = Direction.GetSafeNormal();
	if (!Dir.IsNearlyZero())
	{
		Mesh->AddImpulse(Dir * Strength, NAME_None, true);
	}
}

bool AHuntixPropActor::BreakGlass()
{
	if (Kind != EHuntixPropKind::Glass || bBroken) return false;
	bBroken = true;
	ApplyBrokenVisual();
	// Fisica spenta: il "vetro rotto" resta come pezzo inerte.
	Mesh->SetSimulatePhysics(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	FHuntixAndroidBridge::SendToAndroid(TEXT("HousePropBroken"),
		FString::Printf(TEXT("{\"propId\":\"%s\",\"kind\":\"glass\"}"), *PropId));
	return true;
}

bool AHuntixPropActor::RepairGlass()
{
	if (Kind != EHuntixPropKind::Glass || !bBroken) return false;
	bBroken = false;
	ApplyBrokenVisual();
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetSimulatePhysics(false);
	Mesh->SetEnableGravity(true);
	Mesh->SetNotifyRigidBodyCollision(true);
	FHuntixAndroidBridge::SendToAndroid(TEXT("HousePropRepaired"),
		FString::Printf(TEXT("{\"propId\":\"%s\",\"kind\":\"glass\"}"), *PropId));
	return true;
}

bool AHuntixPropActor::IsCarryable() const
{
	if (bCollected) return false;
	if (Kind == EHuntixPropKind::Glass && bBroken) return false;
	return true;
}

FString AHuntixPropActor::PromptVerb() const
{
	if (Kind == EHuntixPropKind::CollectibleEgg) return TEXT("Raccogli");
	if (Kind == EHuntixPropKind::Glass && bBroken) return TEXT("Ripara");
	return TEXT("Prendi");
}

FHuntixPropState AHuntixPropActor::CaptureState() const
{
	FHuntixPropState S;
	S.PropId = PropId;
	S.Location = GetActorLocation();
	S.Rotation = GetActorRotation();
	S.bBroken = bBroken;
	S.bCollected = bCollected;
	return S;
}

void AHuntixPropActor::ApplyState(const FHuntixPropState& State)
{
	bBroken = State.bBroken;
	bCollected = State.bCollected;
	if (!State.Location.IsNearlyZero() || bBroken || bCollected)
	{
		SetActorLocation(State.Location);
		SetActorRotation(State.Rotation);
	}
	if (bCollected)
	{
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
	}
	ApplyBrokenVisual();
}

void AHuntixPropActor::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (Kind != EHuntixPropKind::Glass || bBroken) return;
	// Rottura su impatto abbastanza forte (lancio contro muro/pavimento).
	const float Force = NormalImpulse.Size();
	if (Force > 1800.f)
	{
		BreakGlass();
	}
}

void AHuntixPropActor::ApplyBrokenVisual()
{
	if (!MID) return;
	if (Kind == EHuntixPropKind::Glass)
	{
		if (bBroken)
		{
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.25f, 0.28f, 0.30f, 0.35f));
			Mesh->SetVisibility(true);
		}
		else
		{
			MID->SetVectorParameterValue(TEXT("Color"), BaseColor);
			Mesh->SetVisibility(true);
		}
	}
}
