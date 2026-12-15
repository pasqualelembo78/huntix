#include "HuntixStarterHouse.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// ── Casa di partenza: kit Cozy Home (moduli 2 m, muri alti 2.7 m) ────────
	constexpr float CH_W = 1200.f;      // larghezza X (12 m)
	constexpr float CH_D = 800.f;       // profondita' Y (8 m)
	constexpr float CH_H = 270.f;       // altezza muro Cozy Home
	constexpr float CH_T = 20.f;        // spessore muro
	constexpr float CH_Module = 200.f;  // modulo 2 m
	constexpr float CH_DoorX = -100.f;  // centro porta d'ingresso (parete sud)

	// ── Case del vicinato (6 x 6 m) ──────────────────────────────────────────
	constexpr float NB_W = 600.f;
	constexpr float NB_D = 600.f;
	constexpr float NB_H = 300.f;
	constexpr float NB_Module = 200.f;

	const TCHAR* KitName(EHuntixHouseKit Kit)
	{
		switch (Kit)
		{
		case EHuntixHouseKit::CozyHome:   return TEXT("CozyHome");
		case EHuntixHouseKit::Quaternius: return TEXT("Quaternius");
		case EHuntixHouseKit::Kenney:     return TEXT("Kenney");
		case EHuntixHouseKit::Loafbrr:    return TEXT("Loafbrr");
		default:                          return TEXT("?");
		}
	}

	FString KitFolder(EHuntixHouseKit Kit)
	{
		switch (Kit)
		{
		case EHuntixHouseKit::CozyHome:   return TEXT("/Game/CozyHome/Meshes");
		case EHuntixHouseKit::Quaternius: return TEXT("/Game/HouseInteriors/Meshes");
		case EHuntixHouseKit::Kenney:     return TEXT("/Game/KenneyFurniture/Meshes");
		case EHuntixHouseKit::Loafbrr:    return TEXT("/Game/Loafbrr/Meshes");
		default:                          return FString();
		}
	}
}

AHuntixStarterHouse::AHuntixStarterHouse()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	SaveTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("SaveTrigger"));
	SaveTrigger->SetupAttachment(Root);
	SaveTrigger->SetBoxExtent(FVector(150.f, 150.f, 120.f));
	SaveTrigger->SetRelativeLocation(FVector(CH_DoorX, -320.f, 120.f));
	SaveTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SaveTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	SaveTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	SaveTrigger->SetGenerateOverlapEvents(true);
}

void AHuntixStarterHouse::SetHouseKit(EHuntixHouseKit InKit, const FString& InLabel)
{
	HouseKit = InKit;
	HouseLabel = InLabel;
}

void AHuntixStarterHouse::BeginPlay()
{
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] BeginPlay attore=%s kit=%s label=%s loc=(%.0f,%.0f,%.0f) hidden=%d"),
		*GetName(), KitName(HouseKit), *HouseLabel,
		GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z,
		IsHidden() ? 1 : 0));
	Super::BeginPlay();
	FHuntixAndroidBridge::Diag(TEXT("[StarterHouse] BeginPlay dopo Super: avvio Build()"));
	Build();
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] BeginPlay dopo Build: built=%d mesh=%d box=%d hidden=%d"),
		IsBuilt() ? 1 : 0, MeshComps.Num(), BoxComps.Num(), IsHidden() ? 1 : 0));

	if (bStarterHome)
	{
		SaveTrigger->OnComponentBeginOverlap.AddDynamic(this, &AHuntixStarterHouse::OnSaveTriggerOverlap);
	}
	else
	{
		SaveTrigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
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
	return GetActorLocation() + GetActorQuat().RotateVector(
		FVector(CH_DoorX, -CH_D * 0.5f + 180.f, 100.f));
}

FVector AHuntixStarterHouse::GetSavePoint() const
{
	return GetActorLocation() + GetActorQuat().RotateVector(FVector(CH_DoorX, -320.f, 40.f));
}

UStaticMesh* AHuntixStarterHouse::LoadMesh(const FString& Path) const
{
	return LoadObject<UStaticMesh>(nullptr, *Path);
}

UStaticMesh* AHuntixStarterHouse::LoadKitMesh(EHuntixHouseKit Kit, const FName& Name) const
{
	const FString Folder = KitFolder(Kit);
	if (Folder.IsEmpty()) return nullptr;
	const FString N = Name.ToString();
	const FString Path = FString::Printf(TEXT("%s/%s.%s"), *Folder, *N, *N);
	return LoadMesh(Path);
}

UStaticMeshComponent* AHuntixStarterHouse::AddMesh(UStaticMesh* Mesh, const FVector& RelLocation,
	const FRotator& RelRotation, const FVector& Scale, bool bCollision, const FName& Name)
{
	if (Mesh == nullptr) return nullptr;
	const FName UniqueName = MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(),
		Name.IsNone() ? FName(TEXT("HouseMesh")) : Name);
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, UniqueName);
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

UStaticMeshComponent* AHuntixStarterHouse::AddKitMesh(EHuntixHouseKit Kit, const FName& Name,
	const FVector& RelLocation, float Yaw, bool bCollision, const FVector& Scale)
{
	UStaticMesh* Mesh = LoadKitMesh(Kit, Name);
	if (Mesh == nullptr)
	{
		++MissingMeshes;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[StarterHouse] modulo MANCANTE: %s/%s"), KitName(Kit), *Name.ToString()));
		return nullptr;
	}
	return AddMesh(Mesh, RelLocation, FRotator(0.f, Yaw, 0.f), Scale, bCollision, Name);
}

void AHuntixStarterHouse::AddBox(const FVector& Center, const FVector& Extent, const FName& Name)
{
	const FName UniqueName = MakeUniqueObjectName(this, UBoxComponent::StaticClass(),
		Name.IsNone() ? FName(TEXT("HouseBox")) : Name);
	UBoxComponent* Box = NewObject<UBoxComponent>(this, UniqueName);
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

void AHuntixStarterHouse::AddFurniture(EHuntixHouseKit Kit, const FName& Name,
	const FVector& RelLocation, float Yaw, bool bSnapToFloor, bool bCollision)
{
	UStaticMesh* Mesh = LoadKitMesh(Kit, Name);
	if (Mesh == nullptr)
	{
		++MissingMeshes;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[StarterHouse] arredo MANCANTE: %s/%s"), KitName(Kit), *Name.ToString()));
		return;
	}
	FVector Loc = RelLocation;
	if (bSnapToFloor)
	{
		// Appoggia sul pavimento usando il bound (pivot a terra per i kit importati).
		const FBoxSphereBounds B = Mesh->GetBounds();
		const float MinZ = B.Origin.Z - B.BoxExtent.Z;
		Loc.Z += -MinZ;
	}
	AddMesh(Mesh, Loc, FRotator(0.f, Yaw, 0.f), FVector(1.f), bCollision, Name);
}

void AHuntixStarterHouse::AddRoomLight(const FVector& RelLocation, float Intensity, float Radius)
{
	const FName UniqueName = MakeUniqueObjectName(this, UPointLightComponent::StaticClass(),
		FName(TEXT("RoomLight")));
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this, UniqueName);
	Light->SetupAttachment(Root);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetRelativeLocation(RelLocation);
	// Mobile gira in LDR (r.MobileHDR=False) e senza auto-esposizione: i valori
	// "da editor" (migliaia) saturano il bianco. Queste luci restano d'ambiente
	// e vanno tenute basse; l'interruttore (interattivita') le accende/spegne.
	Light->SetIntensity(Intensity);
	Light->SetAttenuationRadius(Radius);
	Light->SetLightColor(FLinearColor(1.f, 0.90f, 0.78f));
	Light->SetCastShadows(false);
	Light->RegisterComponent();
	LightComps.Add(Light);
}

void AHuntixStarterHouse::AddLabel(const FString& Text, const FVector& RelLocation, float Yaw)
{
	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
	if (!Label) return;
	Label->SetupAttachment(Root);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(42.f);
	Label->SetTextRenderColor(FColor(255, 245, 220));
	Label->SetText(FText::FromString(Text));
	Label->SetRelativeLocation(RelLocation);
	Label->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label->RegisterComponent();
}

void AHuntixStarterHouse::Build()
{
	if (bBuilt) return;
	bBuilt = true;

	switch (HouseKit)
	{
	case EHuntixHouseKit::CozyHome:   BuildCozyHome(); break;
	case EHuntixHouseKit::Quaternius: BuildNeighborDowntown(HouseKit, HouseLabel); break;
	case EHuntixHouseKit::Kenney:     BuildNeighborKenney(); break;
	case EHuntixHouseKit::Loafbrr:    BuildNeighborLoafbrr(); break;
	default:                          BuildCozyHome(); break;
	}

	FVector BoundsOrigin = FVector::ZeroVector;
	FVector BoundsExtent = FVector::ZeroVector;
	GetActorBounds(false, BoundsOrigin, BoundsExtent);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] costruita kit=%s label=%s mesh=%d box=%d luci=%d "
			"arrediMancanti=%d boundsOrigin=(%.0f,%.0f,%.0f) boundsExtent=(%.0f,%.0f,%.0f)"),
		KitName(HouseKit), *HouseLabel, MeshComps.Num(), BoxComps.Num(), LightComps.Num(),
		MissingMeshes,
		BoundsOrigin.X, BoundsOrigin.Y, BoundsOrigin.Z,
		BoundsExtent.X, BoundsExtent.Y, BoundsExtent.Z));
}

// ─────────────────────────────────────────────────────────────────────────────
// Casa di partenza: kit "Cozy Home Interiors" (moduli 2 m, muri 2.7 m).
// Pianta 12 x 8 m, un piano: soggiorno/pranzo a ovest, cucina a est-sud,
// bagno a est-nord, camera a ovest-nord.
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildCozyHome()
{
	const float MinX = -CH_W * 0.5f;
	const float MaxX = CH_W * 0.5f;
	const float MinY = -CH_D * 0.5f;
	const float MaxY = CH_D * 0.5f;

	// Pavimenti: legno nelle zone giorno/notte, piastrella in cucina e bagno.
	for (float X = MinX + CH_Module * 0.5f; X < MaxX; X += CH_Module)
	{
		for (float Y = MinY + CH_Module * 0.5f; Y < MaxY; Y += CH_Module)
		{
			const bool bWet = (X > 0.f); // est = cucina/bagno
			AddKitMesh(EHuntixHouseKit::CozyHome,
				bWet ? FName(TEXT("Floor_Tile_2m")) : FName(TEXT("Floor_Wood_2m")),
				FVector(X, Y, 0.f));
		}
	}
	AddBox(FVector(0.f, 0.f, -10.f), FVector(CH_W * 0.5f, CH_D * 0.5f, 10.f), TEXT("FloorCol"));

	// Soffitto (moduli 2x2, 30 cm).
	for (float X = MinX + CH_Module * 0.5f; X < MaxX; X += CH_Module)
	{
		for (float Y = MinY + CH_Module * 0.5f; Y < MaxY; Y += CH_Module)
		{
			AddKitMesh(EHuntixHouseKit::CozyHome, TEXT("Ceiling_Deck_2m"),
				FVector(X, Y, CH_H));
		}
	}
	AddBox(FVector(0.f, 0.f, CH_H + 15.f), FVector(CH_W * 0.5f, CH_D * 0.5f, 15.f), TEXT("RoofCol"));

	// Pareti esterne. Sud: porta d'ingresso a X=-100.
	const TCHAR* Straight = TEXT("Wall_Straight_2m");
	const TCHAR* Window = TEXT("Wall_Window_2m");
	AddKitMesh(EHuntixHouseKit::CozyHome, TEXT("Wall_Front_Door_2m"), FVector(CH_DoorX, MinY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, TEXT("Wall_Window_2m"), FVector(-300.f, MinY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(-500.f, MinY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, TEXT("Wall_Window_2m"), FVector(100.f, MinY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(300.f, MinY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(500.f, MinY, 0.f));

	// Nord.
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(-500.f, MaxY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(-300.f, MaxY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Window, FVector(-100.f, MaxY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(100.f, MaxY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Window, FVector(300.f, MaxY, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(500.f, MaxY, 0.f));

	// Ovest / est (muri ruotati di 90 gradi).
	for (float Y = MinY + CH_Module * 0.5f; Y < MaxY; Y += CH_Module)
	{
		const bool bMiddle = FMath::IsNearlyEqual(Y, -100.f) || FMath::IsNearlyEqual(Y, 100.f);
		AddKitMesh(EHuntixHouseKit::CozyHome, bMiddle ? Window : Straight,
			FVector(MinX, Y, 0.f), -90.f);
		AddKitMesh(EHuntixHouseKit::CozyHome, bMiddle ? Window : Straight,
			FVector(MaxX, Y, 0.f), 90.f);
	}

	// Partizione verticale X=0: porta verso la cucina a Y=-300.
	AddKitMesh(EHuntixHouseKit::CozyHome, TEXT("Wall_Door_2m"), FVector(0.f, -300.f, 0.f), 90.f);
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(0.f, -100.f, 0.f), 90.f);
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(0.f, 100.f, 0.f), 90.f);
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(0.f, 300.f, 0.f), 90.f);

	// Partizione est (cucina/bagno) a Y=0, porta a X=300.
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(100.f, 0.f, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, TEXT("Wall_Door_2m"), FVector(300.f, 0.f, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(500.f, 0.f, 0.f));

	// Partizione ovest (soggiorno/camera) a Y=100, porta a X=-500.
	AddKitMesh(EHuntixHouseKit::CozyHome, TEXT("Wall_Door_2m"), FVector(-500.f, 100.f, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(-300.f, 100.f, 0.f));
	AddKitMesh(EHuntixHouseKit::CozyHome, Straight, FVector(-100.f, 100.f, 0.f));

	// Collisioni pareti (scatole: piu' economiche delle collisioni dei moduli).
	AddBox(FVector(0.f, MaxY + CH_T * 0.5f, CH_H * 0.5f),
		FVector(CH_W * 0.5f, CH_T * 0.5f, CH_H * 0.5f), TEXT("WallN"));
	AddBox(FVector(MaxX + CH_T * 0.5f, 0.f, CH_H * 0.5f),
		FVector(CH_T * 0.5f, CH_D * 0.5f, CH_H * 0.5f), TEXT("WallE"));
	AddBox(FVector(MinX - CH_T * 0.5f, 0.f, CH_H * 0.5f),
		FVector(CH_T * 0.5f, CH_D * 0.5f, CH_H * 0.5f), TEXT("WallW"));
	// Sud, con varco porta da -200 a 0.
	AddBox(FVector(-400.f, MinY - CH_T * 0.5f, CH_H * 0.5f),
		FVector(200.f, CH_T * 0.5f, CH_H * 0.5f), TEXT("WallSL"));
	AddBox(FVector(300.f, MinY - CH_T * 0.5f, CH_H * 0.5f),
		FVector(300.f, CH_T * 0.5f, CH_H * 0.5f), TEXT("WallSR"));
	// Partizione verticale X=0: varco porta a Y=-300.
	AddBox(FVector(0.f, 100.f, CH_H * 0.5f), FVector(CH_T * 0.5f, 300.f, CH_H * 0.5f), TEXT("PartV"));
	// Partizione est Y=0: varco a X=300.
	AddBox(FVector(100.f, 0.f, CH_H * 0.5f), FVector(100.f, CH_T * 0.5f, CH_H * 0.5f), TEXT("PartEL"));
	AddBox(FVector(500.f, 0.f, CH_H * 0.5f), FVector(100.f, CH_T * 0.5f, CH_H * 0.5f), TEXT("PartER"));
	// Partizione ovest Y=100: varco a X=-500.
	AddBox(FVector(-200.f, 100.f, CH_H * 0.5f), FVector(200.f, CH_T * 0.5f, CH_H * 0.5f), TEXT("PartW"));

	// ── Soggiorno (ovest-sud) ───────────────────────────────────────────────
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("TV_Unit"), FVector(-300.f, -370.f, 0.f));
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("TV"), FVector(-300.f, -358.f, 47.f), 0.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Living_Rug"), FVector(-280.f, -200.f, 0.f), 0.f, true, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Sofa_Three_Seat"), FVector(-280.f, -90.f, 0.f), 180.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Coffee_Table"), FVector(-280.f, -220.f, 0.f));
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Armchair"), FVector(-60.f, -230.f, 0.f), 270.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Bookcase"), FVector(-565.f, -300.f, 0.f), 90.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Floor_Lamp"), FVector(-40.f, -360.f, 0.f), 0.f, true, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Side_Table"), FVector(-540.f, -150.f, 0.f));
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Plant_Large"), FVector(-540.f, -30.f, 0.f));

	// Pranzo (angolo nord del soggiorno).
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Dining_Table"), FVector(-150.f, 30.f, 0.f));
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Dining_Chair"), FVector(-150.f, 110.f, 0.f), 180.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Dining_Chair"), FVector(-150.f, -50.f, 0.f), 0.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Dining_Chair"), FVector(-270.f, 30.f, 0.f), 270.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Dining_Chair"), FVector(-30.f, 30.f, 0.f), 90.f);

	// ── Camera (ovest-nord) ─────────────────────────────────────────────────
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Bedroom_Rug"), FVector(-300.f, 220.f, 0.f), 0.f, true, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Double_Bed"), FVector(-300.f, 280.f, 0.f), 180.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Bedside_Table"), FVector(-470.f, 360.f, 0.f));
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Bedside_Table"), FVector(-130.f, 360.f, 0.f));
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Table_Lamp"), FVector(-470.f, 360.f, 50.f), 0.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Table_Lamp"), FVector(-130.f, 360.f, 50.f), 0.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Wardrobe"), FVector(-555.f, 180.f, 0.f), 90.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Dresser"), FVector(-140.f, 370.f, 0.f), 180.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Reading_Nook_Chair"), FVector(-70.f, 180.f, 0.f), 90.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Curtains"), FVector(-100.f, 385.f, -10.f), 180.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Wall_Art_Frames"), FVector(-300.f, 105.f, 160.f), 180.f, false, false);

	// ── Cucina (est-sud) ────────────────────────────────────────────────────
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Fridge"), FVector(555.f, -350.f, 0.f), 90.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Sink_Unit"), FVector(555.f, -250.f, 0.f), 90.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Oven"), FVector(555.f, -150.f, 0.f), 90.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Base_Cabinet"), FVector(555.f, -50.f, 0.f), 90.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Hob"), FVector(555.f, -50.f, 90.f), 90.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Wall_Cabinet"), FVector(570.f, -250.f, 155.f), 90.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Wall_Cabinet"), FVector(570.f, -150.f, 155.f), 90.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Kitchen_Island"), FVector(280.f, -250.f, 0.f));
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Bar_Stool"), FVector(260.f, -160.f, 0.f), 180.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Bar_Stool"), FVector(360.f, -160.f, 0.f), 180.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Kettle"), FVector(230.f, -250.f, 97.f), 0.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Utensil_Pot"), FVector(330.f, -250.f, 97.f), 0.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Herb_Pots"), FVector(280.f, -250.f, 97.f), 0.f, false, false);

	// ── Bagno (est-nord) ────────────────────────────────────────────────────
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Bath_Mat"), FVector(250.f, 230.f, 0.f), 0.f, true, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Bath"), FVector(180.f, 330.f, 0.f));
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Shower_Cubicle"), FVector(510.f, 340.f, 0.f));
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Toilet"), FVector(60.f, 330.f, 0.f), 180.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Basin_Unit"), FVector(520.f, 120.f, 0.f), 90.f);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Towel_Rail"), FVector(515.f, 230.f, 120.f), 90.f, false, false);
	AddFurniture(EHuntixHouseKit::CozyHome, TEXT("Bath_Plant"), FVector(420.f, 160.f, 0.f), 0.f, true, false);

	// Luci (una per stanza, mobili per il renderer mobile). Intensita' bassa:
	// il mobile e' in LDR e senza auto-esposizione, valori alti bruciano il bianco.
	AddRoomLight(FVector(-300.f, -150.f, 235.f), 420.f, 650.f);
	AddRoomLight(FVector(-220.f, 60.f, 235.f), 260.f, 500.f);
	AddRoomLight(FVector(-300.f, 280.f, 235.f), 340.f, 600.f);
	AddRoomLight(FVector(300.f, -220.f, 235.f), 380.f, 650.f);
	AddRoomLight(FVector(300.f, 220.f, 235.f), 240.f, 500.f);

	// Zona salvataggio davanti alla porta.
	SaveTrigger->SetRelativeLocation(FVector(CH_DoorX, -320.f, 120.f));
	UStaticMesh* Cube = LoadMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Huntix/Materials/M_HuntixFlat.M_HuntixFlat"));
	if (!Mat) Mat = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UStaticMeshComponent* Marker = AddMesh(Cube, FVector(CH_DoorX, -320.f, 5.f),
		FRotator::ZeroRotator, FVector(2.f, 2.f, 0.1f), false, TEXT("SaveMarker"));
	if (Marker && Mat)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Mat, this);
		MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.1f, 0.8f, 0.35f, 1.f));
		Marker->SetMaterial(0, MID);
	}

	// Etichette (in italiano, come il resto della UI).
	AddLabel(HouseLabel, FVector(CH_DoorX, -470.f, 300.f));
	AddLabel(TEXT("Soggiorno"), FVector(-300.f, -180.f, 230.f));
	AddLabel(TEXT("Pranzo"), FVector(-150.f, 60.f, 230.f));
	AddLabel(TEXT("Cucina"), FVector(300.f, -200.f, 230.f));
	AddLabel(TEXT("Bagno"), FVector(250.f, 190.f, 230.f));
	AddLabel(TEXT("Camera"), FVector(-300.f, 250.f, 230.f));
	AddLabel(TEXT("SALVATAGGIO"), FVector(CH_DoorX, -320.f, 175.f));

	UE_LOG(LogHuntix, Log,
		TEXT("[StarterHouse] CozyHome costruita: %.0fx%.0f cm, mesh=%d box=%d"),
		CH_W, CH_D, MeshComps.Num(), BoxComps.Num());
}

// ─────────────────────────────────────────────────────────────────────────────
// Vicinato: guscio DowntownKit (6 x 6 m) + arredi del kit indicato.
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildNeighborDowntown(EHuntixHouseKit Kit, const FString& Label)
{
	constexpr float H = NB_H;
	const float MinX = -NB_W * 0.5f;
	const float MaxX = NB_W * 0.5f;
	const float MinY = -NB_D * 0.5f;
	const float MaxY = NB_D * 0.5f;

	// Guscio DowntownKit (stesso impianto della vecchia casa, ora solo per il vicinato).
	UStaticMesh* Brick = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Brick_Plain_3.Brick_Plain_3"));
	UStaticMesh* Floor = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Floor_2x2.Floor_2x2"));
	UStaticMesh* Roof = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Roof_2x2.Roof_2x2"));
	UStaticMesh* DoorFrame = LoadMesh(TEXT("/Game/DowntownKit/Meshes/DoorFrame_Wooden.DoorFrame_Wooden"));
	UStaticMesh* Door = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Door_1.Door_1"));
	if (!Brick || !Floor || !Roof)
	{
		++MissingMeshes;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[StarterHouse] guscio DowntownKit MANCANTE (kit=%s)"), KitName(Kit)));
	}

	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
		{
			AddMesh(Floor, FVector(X, Y, 0.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
			AddMesh(Roof, FVector(X, Y, H + 20.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
		}
	}
	AddBox(FVector(0.f, 0.f, -10.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 10.f), TEXT("NFloor"));

	// Pareti esterne, porta sud al centro.
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		AddMesh(Brick, FVector(X, MaxY, 0.f), FRotator(0.f, 180.f, 0.f), FVector(1.f), false, NAME_None);
		if (!FMath::IsNearlyZero(X))
		{
			AddMesh(Brick, FVector(X, MinY, 0.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
		}
	}
	for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
	{
		AddMesh(Brick, FVector(MaxX, Y, 0.f), FRotator(0.f, 90.f, 0.f), FVector(1.f), false, NAME_None);
		AddMesh(Brick, FVector(MinX, Y, 0.f), FRotator(0.f, -90.f, 0.f), FVector(1.f), false, NAME_None);
	}
	AddMesh(DoorFrame, FVector(0.f, MinY, 0.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
	AddMesh(Door, FVector(0.f, MinY, 0.f), FRotator(0.f, 35.f, 0.f), FVector(1.f), false, NAME_None);

	AddBox(FVector(0.f, MaxY + 10.f, H * 0.5f), FVector(NB_W * 0.5f, 10.f, H * 0.5f), TEXT("NWallN"));
	AddBox(FVector(MaxX + 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("NWallE"));
	AddBox(FVector(MinX - 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("NWallW"));
	AddBox(FVector(-185.f, MinY - 10.f, H * 0.5f), FVector(115.f, 10.f, H * 0.5f), TEXT("NWallSL"));
	AddBox(FVector(185.f, MinY - 10.f, H * 0.5f), FVector(115.f, 10.f, H * 0.5f), TEXT("NWallSR"));
	AddBox(FVector(0.f, 0.f, H + 15.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 15.f), TEXT("NroofCol"));

	if (Kit == EHuntixHouseKit::Quaternius)
	{
		// Arredi Quaternius (gi' importati per la casa storica).
		AddFurniture(Kit, TEXT("Couch_Medium1"), FVector(-100.f, -120.f, 0.f), 0.f);
		AddFurniture(Kit, TEXT("Table_RoundSmall"), FVector(-100.f, 0.f, 0.f));
		AddFurniture(Kit, TEXT("Chair_1"), FVector(90.f, -30.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("Shelf_2"), FVector(270.f, -230.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("Houseplant_1"), FVector(-260.f, -250.f, 0.f));
		AddFurniture(Kit, TEXT("Bed_Single"), FVector(-170.f, 190.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("NightStand_1"), FVector(-270.f, 260.f, 0.f));
		AddFurniture(Kit, TEXT("Kitchen_Fridge"), FVector(265.f, 100.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("Kitchen_Sink"), FVector(265.f, 200.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("Bathroom_Toilet"), FVector(230.f, 265.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("Bathroom_Sink"), FVector(100.f, 275.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("Light_Ceiling1"), FVector(0.f, 0.f, H - 40.f), 0.f, false, false);
	}
	else if (Kit == EHuntixHouseKit::Kenney)
	{
		// Arredi Kenney (guscio sempre DowntownKit in questo percorso).
		AddFurniture(Kit, TEXT("loungeSofa"), FVector(-100.f, -120.f, 0.f), 0.f);
		AddFurniture(Kit, TEXT("tableCoffee"), FVector(-100.f, 0.f, 0.f));
		AddFurniture(Kit, TEXT("chair"), FVector(80.f, -30.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("bookcaseOpen"), FVector(270.f, -230.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("pottedPlant"), FVector(-260.f, -250.f, 0.f));
		AddFurniture(Kit, TEXT("bedSingle"), FVector(-170.f, 190.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("sideTable"), FVector(-270.f, 260.f, 0.f));
		AddFurniture(Kit, TEXT("kitchenFridge"), FVector(265.f, 100.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("kitchenSink"), FVector(265.f, 200.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("toilet"), FVector(230.f, 265.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("bathroomSink"), FVector(100.f, 275.f, 0.f), 180.f);
	}

	AddRoomLight(FVector(0.f, 0.f, H - 60.f), 380.f, 550.f);
	AddLabel(Label, FVector(0.f, -NB_D * 0.5f - 70.f, H + 40.f));
}

// ─────────────────────────────────────────────────────────────────────────────
// Vicinato: kit Kenney completo (guscio + arredi), 6 x 6 m.
// Muri Kenney alti 2.58 m su griglia 2 m (i modelli sono a scala 0.5).
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildNeighborKenney()
{
	constexpr float H = 258.f;
	const float MinX = -NB_W * 0.5f;
	const float MaxX = NB_W * 0.5f;
	const float MinY = -NB_D * 0.5f;
	const float MaxY = NB_D * 0.5f;
	const EHuntixHouseKit Kit = EHuntixHouseKit::Kenney;

	// Pavimento e tetto (moduli floorFull 2x2).
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
		{
			AddKitMesh(Kit, TEXT("floorFull"), FVector(X, Y, 0.f));
		}
	}
	AddBox(FVector(0.f, 0.f, -10.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 10.f), TEXT("KFloor"));
	// Tetto: un solo modulo DowntownKit, invisibile dall'interno ma chiude la casa.
	UStaticMesh* Roof = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Roof_2x2.Roof_2x2"));
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
		{
			AddMesh(Roof, FVector(X, Y, H + 20.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
		}
	}
	AddBox(FVector(0.f, 0.f, H + 15.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 15.f), TEXT("KroofCol"));

	// Muri perimetrali con porta sud (wallDoorway al centro) e finestre.
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		AddKitMesh(Kit, TEXT("wall"), FVector(X, MaxY, 0.f), 180.f);
		if (FMath::IsNearlyZero(X))
		{
			AddKitMesh(Kit, TEXT("wallDoorway"), FVector(X, MinY, 0.f));
			AddKitMesh(Kit, TEXT("doorwayFront"), FVector(X, MinY, 0.f));
		}
		else
		{
			AddKitMesh(Kit, TEXT("wallWindow"), FVector(X, MinY, 0.f));
		}
	}
	for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
	{
		AddKitMesh(Kit, TEXT("wall"), FVector(MaxX, Y, 0.f), 90.f);
		AddKitMesh(Kit, TEXT("wall"), FVector(MinX, Y, 0.f), -90.f);
	}

	AddBox(FVector(0.f, MaxY + 10.f, H * 0.5f), FVector(NB_W * 0.5f, 10.f, H * 0.5f), TEXT("KWallN"));
	AddBox(FVector(MaxX + 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("KWallE"));
	AddBox(FVector(MinX - 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("KWallW"));
	AddBox(FVector(-175.f, MinY - 10.f, H * 0.5f), FVector(125.f, 10.f, H * 0.5f), TEXT("KWallSL"));
	AddBox(FVector(175.f, MinY - 10.f, H * 0.5f), FVector(125.f, 10.f, H * 0.5f), TEXT("KWallSR"));

	// Arredi Kenney.
	AddFurniture(Kit, TEXT("loungeSofa"), FVector(-120.f, -140.f, 0.f), 0.f);
	AddFurniture(Kit, TEXT("tableCoffee"), FVector(-120.f, -20.f, 0.f));
	AddFurniture(Kit, TEXT("rugRectangle"), FVector(-120.f, -60.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("chair"), FVector(60.f, -60.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("cabinetTelevision"), FVector(-120.f, 250.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("televisionModern"), FVector(-120.f, 250.f, 50.f), 180.f, false, false);
	AddFurniture(Kit, TEXT("bookcaseOpen"), FVector(270.f, -240.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("pottedPlant"), FVector(-260.f, -250.f, 0.f));
	AddFurniture(Kit, TEXT("bedDouble"), FVector(-170.f, 190.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("sideTable"), FVector(-280.f, 265.f, 0.f));
	AddFurniture(Kit, TEXT("lampRoundFloor"), FVector(-60.f, 270.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("kitchenFridge"), FVector(265.f, 90.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("kitchenSink"), FVector(265.f, 180.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("kitchenStove"), FVector(265.f, 250.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("toilet"), FVector(120.f, 275.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("bathroomSink"), FVector(30.f, 275.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("lampSquareCeiling"), FVector(0.f, 0.f, H - 20.f), 0.f, false, false);

	AddRoomLight(FVector(0.f, 0.f, H - 60.f), 380.f, 550.f);
	AddLabel(HouseLabel, FVector(0.f, -NB_D * 0.5f - 70.f, H + 60.f));
}

// ─────────────────────────────────────────────────────────────────────────────
// Vicinato: guscio modulare loafbrr "Interiors A" (muri 3 m, moduli 2x2)
// completato con arredi Cozy Home.
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildNeighborLoafbrr()
{
	constexpr float H = 280.f;
	const float MinX = -NB_W * 0.5f;
	const float MaxX = NB_W * 0.5f;
	const float MinY = -NB_D * 0.5f;
	const float MaxY = NB_D * 0.5f;
	const EHuntixHouseKit Kit = EHuntixHouseKit::Loafbrr;

	// Pavimento + soffitto in un solo modulo (FloorCeiling_2x2).
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
		{
			AddKitMesh(Kit, TEXT("FloorCeiling_2x2"), FVector(X, Y, 0.f));
		}
	}
	AddBox(FVector(0.f, 0.f, -10.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 10.f), TEXT("LFloor"));
	AddBox(FVector(0.f, 0.f, H + 10.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 10.f), TEXT("LCeil"));

	// Muri: sud con porta (Wall_2m_Door_A) e finestra, nord con finestra.
	AddKitMesh(Kit, TEXT("Wall_2m"), FVector(-200.f, MinY, 0.f));
	AddKitMesh(Kit, TEXT("Wall_2m_Door_A"), FVector(0.f, MinY, 0.f));
	AddKitMesh(Kit, TEXT("Wall_2m_Window_A"), FVector(200.f, MinY, 0.f));
	AddKitMesh(Kit, TEXT("Wall_2m_Window_A"), FVector(-200.f, MaxY, 0.f), 180.f);
	AddKitMesh(Kit, TEXT("Wall_2m"), FVector(0.f, MaxY, 0.f), 180.f);
	AddKitMesh(Kit, TEXT("Wall_2m"), FVector(200.f, MaxY, 0.f), 180.f);
	for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
	{
		AddKitMesh(Kit, TEXT("Wall_2m_Window_A"), FVector(MaxX, Y, 0.f), 90.f);
		AddKitMesh(Kit, TEXT("Wall_2m"), FVector(MinX, Y, 0.f), -90.f);
	}
	AddKitMesh(Kit, TEXT("Door_A_Frame"), FVector(0.f, MinY, 0.f));
	AddKitMesh(Kit, TEXT("Door_A_Door"), FVector(0.f, MinY, 0.f), 25.f);

	AddBox(FVector(0.f, MaxY + 10.f, H * 0.5f), FVector(NB_W * 0.5f, 10.f, H * 0.5f), TEXT("LWallN"));
	AddBox(FVector(MaxX + 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("LWallE"));
	AddBox(FVector(MinX - 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("LWallW"));
	AddBox(FVector(-185.f, MinY - 10.f, H * 0.5f), FVector(115.f, 10.f, H * 0.5f), TEXT("LWallSL"));
	AddBox(FVector(185.f, MinY - 10.f, H * 0.5f), FVector(115.f, 10.f, H * 0.5f), TEXT("LWallSR"));

	// Arredi Cozy Home (il kit loafbrr e' solo architettura).
	const EHuntixHouseKit F = EHuntixHouseKit::CozyHome;
	AddFurniture(F, TEXT("Sofa_Two_Seat"), FVector(-120.f, -130.f, 0.f), 0.f);
	AddFurniture(F, TEXT("Coffee_Table"), FVector(-120.f, -10.f, 0.f));
	AddFurniture(F, TEXT("Living_Rug"), FVector(-120.f, -40.f, 0.f), 0.f, true, false);
	AddFurniture(F, TEXT("Armchair"), FVector(80.f, -70.f, 0.f), 270.f);
	AddFurniture(F, TEXT("TV_Unit"), FVector(-120.f, 250.f, 0.f), 180.f);
	AddFurniture(F, TEXT("TV"), FVector(-120.f, 240.f, 47.f), 180.f, false, false);
	AddFurniture(F, TEXT("Bookcase"), FVector(275.f, -230.f, 0.f), 270.f);
	AddFurniture(F, TEXT("Plant_Large"), FVector(-260.f, -250.f, 0.f));
	AddFurniture(F, TEXT("Double_Bed"), FVector(-170.f, 190.f, 0.f), 180.f);
	AddFurniture(F, TEXT("Bedside_Table"), FVector(-280.f, 265.f, 0.f));
	AddFurniture(F, TEXT("Wardrobe"), FVector(275.f, 260.f, 0.f), 270.f);
	AddFurniture(F, TEXT("Fridge"), FVector(265.f, 60.f, 0.f), 270.f);
	AddFurniture(F, TEXT("Sink_Unit"), FVector(265.f, 150.f, 0.f), 270.f);
	AddFurniture(F, TEXT("Toilet"), FVector(120.f, 275.f, 0.f), 180.f);
	AddFurniture(F, TEXT("Basin_Unit"), FVector(30.f, 275.f, 0.f), 180.f);

	AddRoomLight(FVector(0.f, 0.f, H - 50.f), 380.f, 550.f);
	AddLabel(HouseLabel, FVector(0.f, -NB_D * 0.5f - 70.f, H + 70.f));
}
