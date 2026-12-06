#include "HuntixStarterHouse.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "GameFramework/Pawn.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Dimensioni casa (cm). Pianta rettangolare con 3 zone:
	// soggiorno/pranzo davanti, camera dietro-sinistra, cucina/bagno dietro-destra.
	constexpr float W = 700.f;      // larghezza X (7m)
	constexpr float D = 900.f;      // profondita Y (9m)
	constexpr float H = 300.f;      // altezza muro
	constexpr float T = 20.f;       // spessore muro
	constexpr float Module = 200.f; // modulo DowntownKit
}

AHuntixStarterHouse::AHuntixStarterHouse()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	SaveTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("SaveTrigger"));
	SaveTrigger->SetupAttachment(Root);
	SaveTrigger->SetBoxExtent(FVector(120.f, 120.f, 120.f));
	SaveTrigger->SetRelativeLocation(FVector(0.f, 100.f, 120.f));
	SaveTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SaveTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	SaveTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	SaveTrigger->SetGenerateOverlapEvents(true);
}

void AHuntixStarterHouse::BeginPlay()
{
	Super::BeginPlay();
	Build();

	SaveTrigger->OnComponentBeginOverlap.AddDynamic(this, &AHuntixStarterHouse::OnSaveTriggerOverlap);
}

void AHuntixStarterHouse::OnSaveTriggerOverlap(UPrimitiveComponent*, AActor* OtherActor,
	UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (Pawn && Pawn->IsPlayerControlled())
	{
		FHuntixAndroidBridge::SendToAndroid(TEXT("StarterHouseSave"), TEXT("{\"source\":\"starter_house\"}"));
		UE_LOG(LogHuntix, Log, TEXT("[StarterHouse] Player in save zone -> StarterHouseSave inviato"));
	}
}

FVector AHuntixStarterHouse::GetPlayerSpawnPoint() const
{
	// Dentro casa, davanti alla porta sud, rivolto verso l'interno (+Y locale).
	return GetActorLocation() + GetActorQuat().RotateVector(FVector(0.f, -D * 0.5f + 180.f, 100.f));
}

UStaticMesh* AHuntixStarterHouse::LoadMesh(const TCHAR* Path) const
{
	return LoadObject<UStaticMesh>(nullptr, Path);
}

UStaticMeshComponent* AHuntixStarterHouse::AddMesh(UStaticMesh* Mesh, const FVector& RelLocation,
	const FRotator& RelRotation, const FVector& Scale, bool bCollision, const FName& Name)
{
	if (Mesh == nullptr) return nullptr;
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetupAttachment(Root);
	Comp->SetStaticMesh(Mesh);
	Comp->SetRelativeLocation(RelLocation);
	Comp->SetRelativeRotation(RelRotation);
	Comp->SetRelativeScale3D(Scale);
	Comp->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bCollision)
	{
		Comp->SetCollisionProfileName(TEXT("BlockAll"));
		Comp->SetCollisionResponseToAllChannels(ECR_Block);
	}
	Comp->SetGenerateOverlapEvents(false);
	Comp->RegisterComponent();
	MeshComps.Add(Comp);
	return Comp;
}

void AHuntixStarterHouse::AddBox(const FVector& Center, const FVector& Extent, const FName& Name)
{
	UBoxComponent* Box = NewObject<UBoxComponent>(this, Name);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetupAttachment(Root);
	Box->SetBoxExtent(Extent);
	Box->SetRelativeLocation(Center);
	Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->SetCollisionObjectType(ECC_WorldStatic);
	Box->SetGenerateOverlapEvents(false);
	Box->RegisterComponent();
	BoxComps.Add(Box);
}

void AHuntixStarterHouse::AddFurniture(const TCHAR* Name, const FVector& RelLocation, float Yaw,
	const FVector& Scale, bool bCollision)
{
	// Cerca prima nel pack interni importato, poi fallback eventuale.
	FString Base = FString::Printf(TEXT("/Game/HouseInteriors/Meshes/%s.%s"), Name, Name);
	UStaticMesh* Mesh = LoadMesh(*Base);
	if (Mesh == nullptr)
	{
		UE_LOG(LogHuntix, Verbose, TEXT("[StarterHouse] arredo mancante: %s"), Name);
		return;
	}
	FVector Loc = RelLocation;
	// Appoggia sul pavimento usando il bound.
	const FBoxSphereBounds B = Mesh->GetBounds();
	const float MinZ = B.Origin.Z - B.BoxExtent.Z;
	Loc.Z += -MinZ * Scale.Z;
	AddMesh(Mesh, Loc, FRotator(0.f, Yaw, 0.f), Scale, bCollision, FName(Name));
}

void AHuntixStarterHouse::AddLabel(const FString& Text, const FVector& RelLocation)
{
	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
	if (!Label) return;
	Label->SetupAttachment(Root);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(42.f);
	Label->SetTextRenderColor(FColor(255, 245, 220));
	Label->SetText(FText::FromString(Text));
	Label->SetRelativeLocation(RelLocation);
	Label->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label->RegisterComponent();
}

void AHuntixStarterHouse::Build()
{
	if (bBuilt) return;
	bBuilt = true;

	UStaticMesh* Wall = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Brick_Plain_3.Brick_Plain_3"));
	UStaticMesh* WallShort = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Brick_Plain_1.Brick_Plain_1"));
	UStaticMesh* Floor = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Floor_2x2.Floor_2x2"));
	UStaticMesh* Roof = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Roof_2x2.Roof_2x2"));
	UStaticMesh* DoorFrame = LoadMesh(TEXT("/Game/DowntownKit/Meshes/DoorFrame_Wooden.DoorFrame_Wooden"));
	UStaticMesh* Door = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Door_1.Door_1"));
	UStaticMesh* Cube = LoadMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// Materiale interno semplice (fallback visivo).
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Huntix/Materials/M_HuntixFlat.M_HuntixFlat"));
	if (!Mat) Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	const float MinX = -W * 0.5f;
	const float MaxX = W * 0.5f;
	const float MinY = -D * 0.5f;
	const float MaxY = D * 0.5f;

	// Pavimento
	for (float X = MinX + Module * 0.5f; X < MaxX; X += Module)
	{
		for (float Y = MinY + Module * 0.5f; Y < MaxY; Y += Module)
		{
			AddMesh(Floor, FVector(X, Y, 0.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
		}
	}
	AddBox(FVector(0.f, 0.f, -10.f), FVector(W * 0.5f, D * 0.5f, 10.f), TEXT("FloorCol"));

	// Tetto
	for (float X = MinX + Module * 0.5f; X < MaxX; X += Module)
	{
		for (float Y = MinY + Module * 0.5f; Y < MaxY; Y += Module)
		{
			AddMesh(Roof, FVector(X, Y, H + 20.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
		}
	}
	AddBox(FVector(0.f, 0.f, H + 5.f), FVector(W * 0.5f, D * 0.5f, 5.f), TEXT("RoofCol"));

	// Pareti esterne (moduli 2m). Sud con apertura porta centrale.
	for (float X = MinX + Module * 0.5f; X < MaxX; X += Module)
	{
		// parete nord
		AddMesh(Wall, FVector(X, MaxY, 0.f), FRotator(0.f, 180.f, 0.f), FVector(1.f), false, NAME_None);
		// parete sud: lascia apertura centrale 2m
		if (FMath::Abs(X) > 120.f)
		{
			AddMesh(Wall, FVector(X, MinY, 0.f), FRotator(0.f, 0.f, 0.f), FVector(1.f), false, NAME_None);
		}
	}
	// est/ovest
	for (float Y = MinY + Module * 0.5f; Y < MaxY; Y += Module)
	{
		AddMesh(Wall, FVector(MaxX, Y, 0.f), FRotator(0.f, 90.f, 0.f), FVector(1.f), false, NAME_None);
		AddMesh(Wall, FVector(MinX, Y, 0.f), FRotator(0.f, -90.f, 0.f), FVector(1.f), false, NAME_None);
	}

	// Cornice porta + porta (aperta verso interno).
	AddMesh(DoorFrame, FVector(0.f, MinY, 0.f), FRotator(0.f, 0.f, 0.f), FVector(1.f), false, NAME_None);
	AddMesh(Door, FVector(0.f, MinY, 0.f), FRotator(0.f, 35.f, 0.f), FVector(1.f), false, NAME_None);

	// Collisioni esterne (con varco porta sud al centro).
	AddBox(FVector(0.f, MaxY + T * 0.5f, H * 0.5f), FVector(W * 0.5f, T * 0.5f, H * 0.5f), TEXT("WallN")); // nord
	AddBox(FVector(MaxX + T * 0.5f, 0.f, H * 0.5f), FVector(T * 0.5f, D * 0.5f, H * 0.5f), TEXT("WallE"));
	AddBox(FVector(MinX - T * 0.5f, 0.f, H * 0.5f), FVector(T * 0.5f, D * 0.5f, H * 0.5f), TEXT("WallW"));
	// sud: due segmenti lasciando porta larga 140cm
	AddBox(FVector(-W * 0.25f - 35.f, MinY - T * 0.5f, H * 0.5f), FVector(W * 0.25f - 35.f, T * 0.5f, H * 0.5f), TEXT("WallSL"));
	AddBox(FVector(W * 0.25f + 35.f, MinY - T * 0.5f, H * 0.5f), FVector(W * 0.25f - 35.f, T * 0.5f, H * 0.5f), TEXT("WallSR"));

	// Partizioni interne: separa camera (dietro-sinistra) e bagno (dietro-destra) da soggiorno.
	const float MidY = 50.f; // separazione fronte/retro
	const float MidX = 0.f;  // separazione sinistra/destra retro
	// muro orizzontale retro (con passaggi)
	for (float X = MinX + Module * 0.5f; X < MaxX; X += Module)
	{
		// lascia passaggio verso camera (sinistra) e verso cucina (destra)
		if (X < -180.f || X > 180.f)
		{
			AddMesh(Wall, FVector(X, MidY, 0.f), FRotator(0.f, 0.f, 0.f), FVector(1.f), false, NAME_None);
		}
	}
	// collisioni muro orizzontale con aperture
	AddBox(FVector(-W * 0.5f + (W * 0.25f - 90.f) * 0.5f + 0.f, MidY, H * 0.5f), FVector((W * 0.25f - 90.f) * 0.5f, T * 0.5f, H * 0.5f), TEXT("PartHL"));
	AddBox(FVector(W * 0.5f - (W * 0.25f - 90.f) * 0.5f, MidY, H * 0.5f), FVector((W * 0.25f - 90.f) * 0.5f, T * 0.5f, H * 0.5f), TEXT("PartHR"));
	// muro verticale tra camera e bagno (apertura verso bagno)
	for (float Y = MidY + Module * 0.5f; Y < MaxY; Y += Module)
	{
		if (Y > MidY + 260.f) // lascia passaggio vicino al muro divisorio
		{
			AddMesh(Wall, FVector(MidX, Y, 0.f), FRotator(0.f, 90.f, 0.f), FVector(1.f), false, NAME_None);
		}
	}
	AddBox(FVector(MidX, MaxY - (D * 0.25f - 130.f) * 0.5f, H * 0.5f), FVector(T * 0.5f, (D * 0.25f - 130.f) * 0.5f, H * 0.5f), TEXT("PartV"));

	// Arredi: soggiorno/pranzo (zona frontale)
	AddFurniture(TEXT("Couch_L"), FVector(-180.f, -220.f, 0.f), 0.f);
	AddFurniture(TEXT("Table_RoundLarge"), FVector(-40.f, -180.f, 0.f), 0.f);
	AddFurniture(TEXT("Chair_1"), FVector(-120.f, -120.f, 0.f), 180.f);
	AddFurniture(TEXT("Chair_1"), FVector(40.f, -120.f, 0.f), 180.f);
	AddFurniture(TEXT("Shelf_2"), FVector(-300.f, -350.f, 0.f), 90.f);
	AddFurniture(TEXT("Shelf_1"), FVector(260.f, -350.f, 0.f), -90.f);
	AddFurniture(TEXT("Houseplant_1"), FVector(280.f, -100.f, 0.f), 0.f);
	AddFurniture(TEXT("Light_Ceiling1"), FVector(0.f, -200.f, H - 5.f), 0.f, FVector(1.f), false);

	// Camera da letto (retro sinistra)
	AddFurniture(TEXT("Bed_King"), FVector(-200.f, 300.f, 0.f), 180.f);
	AddFurniture(TEXT("NightStand_1"), FVector(-320.f, 210.f, 0.f), 0.f);
	AddFurniture(TEXT("NightStand_1"), FVector(-80.f, 210.f, 0.f), 0.f);
	AddFurniture(TEXT("Light_Table"), FVector(-320.f, 210.f, 70.f), 0.f, FVector(1.f), false);
	AddFurniture(TEXT("Drawer_1"), FVector(-320.f, 400.f, 0.f), 90.f);
	AddFurniture(TEXT("Houseplant_2"), FVector(-60.f, 400.f, 0.f), 0.f);

	// Cucina/bagno (retro destra)
	AddFurniture(TEXT("Kitchen_Fridge"), FVector(290.f, 150.f, 0.f), -90.f);
	AddFurniture(TEXT("Kitchen_Oven"), FVector(200.f, 150.f, 0.f), -90.f);
	AddFurniture(TEXT("Kitchen_Sink"), FVector(110.f, 150.f, 0.f), -90.f);
	AddFurniture(TEXT("Kitchen_Cabinet1"), FVector(200.f, 120.f, 0.f), -90.f);
	AddFurniture(TEXT("Table_RoundSmall"), FVector(200.f, 320.f, 0.f), 0.f);
	AddFurniture(TEXT("Chair_2"), FVector(140.f, 320.f, 0.f), 90.f);
	AddFurniture(TEXT("Bathroom_Toilet"), FVector(300.f, 400.f, 0.f), -90.f);
	AddFurniture(TEXT("Bathroom_Sink"), FVector(220.f, 420.f, 0.f), 180.f);
	AddFurniture(TEXT("Bathroom_Mirror1"), FVector(220.f, 440.f, 120.f), 180.f, FVector(1.f), false);
	AddFurniture(TEXT("Bathroom_Bathtub"), FVector(110.f, 400.f, 0.f), 0.f);

	// Etichette stanze / punto salvataggio
	AddLabel(TEXT("CASA HUNTIX"), FVector(0.f, -50.f, 220.f));
	AddLabel(TEXT("Soggiorno"), FVector(-80.f, -260.f, 180.f));
	AddLabel(TEXT("Camera"), FVector(-200.f, 300.f, 180.f));
	AddLabel(TEXT("Cucina / Bagno"), FVector(200.f, 300.f, 180.f));
	AddLabel(TEXT("SALVATAGGIO"), FVector(0.f, 100.f, 170.f));

	// Marcatore visivo salvataggio
	UStaticMeshComponent* Marker = AddMesh(Cube, FVector(0.f, 100.f, 5.f), FRotator::ZeroRotator, FVector(1.6f, 1.6f, 0.1f), false, TEXT("SaveMarker"));
	if (Marker && Mat)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Mat, this);
		MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.1f, 0.8f, 0.35f, 1.f));
		Marker->SetMaterial(0, MID);
	}

	UE_LOG(LogHuntix, Log, TEXT("[StarterHouse] costruita: %.0fx%.0f cm, mesh=%d box=%d"), W, D, MeshComps.Num(), BoxComps.Num());
	FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[StarterHouse] costruita mesh=%d box=%d"), MeshComps.Num(), BoxComps.Num()));
}
