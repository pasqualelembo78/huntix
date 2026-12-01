#include "HuntixEggActor.h"

#include "HuntixEggSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "UObject/ConstructorHelpers.h"

AHuntixEggActor::AHuntixEggActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EggMesh"));
	RootComponent = Mesh;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Sphere.Succeeded()) Mesh->SetStaticMesh(Sphere.Object);
	Mesh->SetWorldScale3D(FVector(0.35f, 0.35f, 0.5f));
	Mesh->SetGenerateOverlapEvents(true);
	Mesh->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	OnActorBeginOverlap.AddDynamic(this, &AHuntixEggActor::OnOverlap);
}

void AHuntixEggActor::Configure(const FString& InId, const FString& InLabel,
	const FString& InPlace, EHuntixRarity InRarity)
{
	EggId = InId;
	Label = InLabel;
	Place = InPlace;
	Rarity = InRarity;
#if WITH_EDITOR
	SetActorLabel(Label);
#endif
}

bool AHuntixEggActor::Collect()
{
	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World != nullptr ? World->GetGameInstance() : nullptr;
	UHuntixEggSubsystem* Eggs = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixEggSubsystem>() : nullptr;
	if (Eggs == nullptr || !Eggs->CollectEgg(EggId)) return false;

	Destroy();
	return true;
}

void AHuntixEggActor::OnOverlap(AActor* Self, AActor* Other)
{
	if (Other == nullptr || Other == Self) return;
	if (Cast<APawn>(Other) == nullptr) return;
	Collect();
}
