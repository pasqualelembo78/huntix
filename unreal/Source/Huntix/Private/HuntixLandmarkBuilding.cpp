#include "HuntixLandmarkBuilding.h"

#include "Huntix.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float RoomHalf = 300.f;   // 6 m di lato (Unreal: cm)
	constexpr float WallHeight = 300.f; // 3 m
	constexpr float WallThick = 20.f;   // 20 cm
	constexpr float ModuleStep = 200.f; // modulo 2 m
}

AHuntixLandmarkBuilding::AHuntixLandmarkBuilding()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> WallFinder(
		TEXT("/Game/DowntownKit/Meshes/Brick_Plain_3.Brick_Plain_3"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FloorFinder(
		TEXT("/Game/DowntownKit/Meshes/Floor_2x2.Floor_2x2"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RoofFinder(
		TEXT("/Game/DowntownKit/Meshes/Roof_2x2.Roof_2x2"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DoorFrameFinder(
		TEXT("/Game/DowntownKit/Meshes/DoorFrame_Wooden.DoorFrame_Wooden"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DoorFinder(
		TEXT("/Game/DowntownKit/Meshes/Door_1.Door_1"));

	if (WallFinder.Succeeded()) WallMesh = WallFinder.Object;
	if (FloorFinder.Succeeded()) FloorMesh = FloorFinder.Object;
	if (RoofFinder.Succeeded()) RoofMesh = RoofFinder.Object;
	if (DoorFrameFinder.Succeeded()) DoorFrameMesh = DoorFrameFinder.Object;
	if (DoorFinder.Succeeded()) DoorMesh = DoorFinder.Object;
}

void AHuntixLandmarkBuilding::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

void AHuntixLandmarkBuilding::AddMesh(UStaticMesh* Mesh,
	const FVector& RelLocation, float YawDegrees, const TCHAR* DebugName)
{
	if (Mesh == nullptr) return;

	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetupAttachment(Root);
	Comp->SetStaticMesh(Mesh);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetRelativeLocation(RelLocation);
	Comp->SetRelativeRotation(FRotator(0.f, YawDegrees, 0.f));
	Comp->RegisterComponent();
	MeshComps.Add(Comp);

	UE_LOG(LogHuntix, Verbose, TEXT("Landmark mesh %s a (%.0f,%.0f,%.0f) yaw %.0f"),
		DebugName, RelLocation.X, RelLocation.Y, RelLocation.Z, YawDegrees);
}

void AHuntixLandmarkBuilding::AddBox(const FVector& Center,
	const FVector& Extent, const TCHAR* DebugName)
{
	UBoxComponent* Box = NewObject<UBoxComponent>(this);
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

	UE_LOG(LogHuntix, Verbose, TEXT("Landmark collision %s a (%.0f,%.0f,%.0f)"),
		DebugName, Center.X, Center.Y, Center.Z);
}

void AHuntixLandmarkBuilding::Build()
{
	UE_LOG(LogHuntix, Warning, TEXT("LANDMARK BUILD CALLED bBuilt=%d"), bBuilt ? 1 : 0);
	if (bBuilt) return;
	bBuilt = true;

	if (WallMesh == nullptr)
	{
		WallMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Game/DowntownKit/Meshes/Brick_Plain_3.Brick_Plain_3"));
	}
	if (FloorMesh == nullptr)
	{
		FloorMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Game/DowntownKit/Meshes/Floor_2x2.Floor_2x2"));
	}
	if (RoofMesh == nullptr)
	{
		RoofMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Game/DowntownKit/Meshes/Roof_2x2.Roof_2x2"));
	}
	if (DoorFrameMesh == nullptr)
	{
		DoorFrameMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Game/DowntownKit/Meshes/DoorFrame_Wooden.DoorFrame_Wooden"));
	}
	if (DoorMesh == nullptr)
	{
		DoorMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Game/DowntownKit/Meshes/Door_1.Door_1"));
	}

	// Pavimento: 3x3 moduli Floor_2x2, piano di calpestio a Z=0.
	for (int32 IX = -1; IX <= 1; ++IX)
	{
		for (int32 IY = -1; IY <= 1; ++IY)
		{
			AddMesh(FloorMesh,
				FVector(IX * ModuleStep, IY * ModuleStep, 0.f), 0.f, TEXT("Floor"));
		}
	}
	AddBox(FVector(0.f, 0.f, -10.f), FVector(RoomHalf, RoomHalf, 10.f),
		TEXT("FloorCollision"));

	// Pareti. Pezzo: 2 m largo, 3 m alto, spessore verso -Y locale.
	// Sud (y=-300), porta al centro: solo i due moduli laterali.
	AddMesh(WallMesh, FVector(-ModuleStep, -RoomHalf, 0.f), 0.f, TEXT("WallSouthL"));
	AddMesh(WallMesh, FVector(ModuleStep, -RoomHalf, 0.f), 0.f, TEXT("WallSouthR"));
	// Nord (y=+300): tre moduli, ruotati di 180.
	for (int32 IX = -1; IX <= 1; ++IX)
	{
		AddMesh(WallMesh, FVector(IX * ModuleStep, RoomHalf, 0.f), 180.f,
			TEXT("WallNorth"));
	}
	// Est (x=+300): ruotati di +90.
	for (int32 IY = -1; IY <= 1; ++IY)
	{
		AddMesh(WallMesh, FVector(RoomHalf, IY * ModuleStep, 0.f), 90.f,
			TEXT("WallEast"));
	}
	// Ovest (x=-300): ruotati di -90.
	for (int32 IY = -1; IY <= 1; ++IY)
	{
		AddMesh(WallMesh, FVector(-RoomHalf, IY * ModuleStep, 0.f), -90.f,
			TEXT("WallWest"));
	}

	// Collisioni pareti (spessore 20 cm verso l'esterno).
	AddBox(FVector(-ModuleStep, -RoomHalf - WallThick * 0.5f, WallHeight * 0.5f),
		FVector(100.f, WallThick * 0.5f, WallHeight * 0.5f), TEXT("SouthL"));
	AddBox(FVector(ModuleStep, -RoomHalf - WallThick * 0.5f, WallHeight * 0.5f),
		FVector(100.f, WallThick * 0.5f, WallHeight * 0.5f), TEXT("SouthR"));
	AddBox(FVector(0.f, RoomHalf + WallThick * 0.5f, WallHeight * 0.5f),
		FVector(RoomHalf, WallThick * 0.5f, WallHeight * 0.5f), TEXT("North"));
	AddBox(FVector(RoomHalf + WallThick * 0.5f, 0.f, WallHeight * 0.5f),
		FVector(WallThick * 0.5f, RoomHalf, WallHeight * 0.5f), TEXT("East"));
	AddBox(FVector(-RoomHalf - WallThick * 0.5f, 0.f, WallHeight * 0.5f),
		FVector(WallThick * 0.5f, RoomHalf, WallHeight * 0.5f), TEXT("West"));

	// Tetto: 3x3 moduli Roof_2x2 (piano locale a Z=-20 -> +320 = quota 300).
	for (int32 IX = -1; IX <= 1; ++IX)
	{
		for (int32 IY = -1; IY <= 1; ++IY)
		{
			AddMesh(RoofMesh,
				FVector(IX * ModuleStep, IY * ModuleStep, WallHeight + 20.f),
				0.f, TEXT("Roof"));
		}
	}
	AddBox(FVector(0.f, 0.f, WallHeight + 5.f),
		FVector(RoomHalf, RoomHalf, 5.f), TEXT("RoofCollision"));

	// Porta sul lato sud, centrata. Telaio + anta aperta verso l'interno.
	AddMesh(DoorFrameMesh, FVector(0.f, -RoomHalf, 0.f), 0.f, TEXT("DoorFrame"));
	AddMesh(DoorMesh, FVector(-100.f, -RoomHalf, 0.f), -90.f, TEXT("DoorLeaf"));

	UE_LOG(LogHuntix, Warning,
		TEXT("Edificio entrabile DowntownKit pronto: mesh=%d box=%d wall=%d floor=%d roof=%d frame=%d door=%d (stanza 6x6x3 m, porta a sud)."),
		MeshComps.Num(), BoxComps.Num(),
		WallMesh != nullptr ? 1 : 0, FloorMesh != nullptr ? 1 : 0,
		RoofMesh != nullptr ? 1 : 0, DoorFrameMesh != nullptr ? 1 : 0,
		DoorMesh != nullptr ? 1 : 0);
}
