#include "HuntixVehiclePawn.h"

#include "HuntixAndroidBridge.h"
#include "HuntixCharacter.h"
#include "HuntixGeo.h"
#include "HuntixTileSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/CollisionProfile.h"

AHuntixVehiclePawn::AHuntixVehiclePawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.02f;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VehicleBody"));
	RootComponent = Body;
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_Vehicle);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetGenerateOverlapEvents(false);
	Body->SetSimulatePhysics(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> RedMesh(TEXT("/Game/Huntix/Vehicles/Meshes/Huntix_Car_Red.Huntix_Car_Red"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BlueMesh(TEXT("/Game/Huntix/Vehicles/Meshes/Huntix_Car_Blue.Huntix_Car_Blue"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> UtilityMesh(TEXT("/Game/Huntix/Vehicles/Meshes/Huntix_Utility_White.Huntix_Utility_White"));
	if (RedMesh.Succeeded()) Body->SetStaticMesh(RedMesh.Object);
	Body->SetRelativeRotation(FRotator::ZeroRotator);

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 700.f;
	CameraBoom->SetRelativeRotation(FRotator(-12.f, 0.f, 0.f));
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 8.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	bUseControllerRotationYaw = false;
}

void AHuntixVehiclePawn::SetVehicleVariant(int32 Variant)
{
	VehicleVariant = FMath::Clamp(Variant, 0, 2);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RedMesh(TEXT("/Game/Huntix/Vehicles/Meshes/Huntix_Car_Red.Huntix_Car_Red"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BlueMesh(TEXT("/Game/Huntix/Vehicles/Meshes/Huntix_Car_Blue.Huntix_Car_Blue"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> UtilityMesh(TEXT("/Game/Huntix/Vehicles/Meshes/Huntix_Utility_White.Huntix_Utility_White"));
	UStaticMesh* Mesh = VehicleVariant == 0 ? (RedMesh.Succeeded() ? RedMesh.Object : nullptr)
		: (VehicleVariant == 1 ? (BlueMesh.Succeeded() ? BlueMesh.Object : nullptr)
			: (UtilityMesh.Succeeded() ? UtilityMesh.Object : nullptr));
	if (Mesh != nullptr) Body->SetStaticMesh(Mesh);
}

void AHuntixVehiclePawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	PlayerInputComponent->BindAxis(TEXT("MoveForward"), this, &AHuntixVehiclePawn::MoveForward);
	PlayerInputComponent->BindAxis(TEXT("MoveRight"), this, &AHuntixVehiclePawn::MoveRight);
	PlayerInputComponent->BindAxis(TEXT("VehicleBrake"), this, &AHuntixVehiclePawn::BrakePressed);
	PlayerInputComponent->BindKey(EKeys::E, IE_Pressed, this, &AHuntixVehiclePawn::ExitVehicle);
}

void AHuntixVehiclePawn::MoveForward(float Value)
{
	SetThrottle(Value);
}

void AHuntixVehiclePawn::MoveRight(float Value)
{
	SetSteer(Value);
}

void AHuntixVehiclePawn::BrakePressed(float Value)
{
	SetBrake(Value);
}

void AHuntixVehiclePawn::SetThrottle(float Value)
{
	ThrottleInput = FMath::Clamp(Value, -1.f, 1.f);
}

void AHuntixVehiclePawn::SetSteer(float Value)
{
	SteerInput = FMath::Clamp(Value, -1.f, 1.f);
}

void AHuntixVehiclePawn::SetBrake(float Value)
{
	BrakeInput = FMath::Clamp(Value, 0.f, 1.f);
}

void AHuntixVehiclePawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bMounted) return;

	const float AccelerationCmS2 = 900.f;
	const float MaxForwardCmS = 2200.f;
	const float BrakeDecelCmS2 = 2400.f;
	const float RollingDecelCmS2 = 220.f;

	if (BrakeInput > 0.05f)
	{
		const float DeltaSpeed = BrakeDecelCmS2 * BrakeInput * DeltaSeconds;
		if (FMath::Abs(CurrentSpeedCmS) <= DeltaSpeed) CurrentSpeedCmS = 0.f;
		else CurrentSpeedCmS -= FMath::Sign(CurrentSpeedCmS) * DeltaSpeed;
	}
	else
	{
		CurrentSpeedCmS += ThrottleInput * AccelerationCmS2 * DeltaSeconds;
		if (FMath::IsNearlyZero(ThrottleInput, 0.05f) && !FMath::IsNearlyZero(CurrentSpeedCmS, 1.f))
		{
			const float Roll = RollingDecelCmS2 * DeltaSeconds;
			if (FMath::Abs(CurrentSpeedCmS) <= Roll) CurrentSpeedCmS = 0.f;
			else CurrentSpeedCmS -= FMath::Sign(CurrentSpeedCmS) * Roll;
		}
	}
	CurrentSpeedCmS = FMath::Clamp(CurrentSpeedCmS, -900.f, MaxForwardCmS);

	const float SpeedFactor = FMath::Clamp(FMath::Abs(CurrentSpeedCmS) / 700.f, 0.f, 1.f);
	CurrentYaw += SteerInput * SpeedFactor * 42.f * FMath::Sign(CurrentSpeedCmS == 0.f ? 1.f : CurrentSpeedCmS) * DeltaSeconds;
	SetActorRotation(FRotator(0.f, CurrentYaw, 0.f));

	const FVector Direction = GetActorRotation().RotateVector(FVector::ForwardVector);
	FVector Next = GetActorLocation() + Direction * CurrentSpeedCmS * DeltaSeconds;

	FHitResult Hit;
	const FVector TraceStart = Next + FVector(0.f, 0.f, 350.f);
	const FVector TraceEnd = Next - FVector(0.f, 0.f, 500.f);
	if (GetWorld()->SweepSingleByChannel(Hit, TraceStart, TraceEnd,
		FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(80.f)))
	{
		Next.Z = Hit.Location.Z + 2.f;
	}
	SetActorLocation(Next, true);

	StateSendAccumulator += DeltaSeconds;
	if (StateSendAccumulator >= 1.0f)
	{
		StateSendAccumulator = 0.f;
		FHuntixAndroidBridge::Diag(FString::Printf(
				TEXT("[Vehicle] guidato variant=%d speed=%.1fkmh steer=%.2f loc=(%.0f,%.0f,%.0f)"),
				VehicleVariant, FMath::Abs(CurrentSpeedCmS) * 0.036f,
				SteerInput, GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z));
	}
}

bool AHuntixVehiclePawn::EnterFromPlayer()
{
	if (bMounted) return true;
	APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	AHuntixCharacter* Character = Cast<AHuntixCharacter>(Controller ? Controller->GetPawn() : nullptr);
	if (Controller == nullptr || Character == nullptr)
	{
		FHuntixAndroidBridge::Diag(TEXT("[Vehicle] ingresso fallito: pawn pedone non trovato"));
		return false;
	}
	StoredPlayerLocation = Character->GetActorLocation();
	Character->SetActorHiddenInGame(true);
	Character->SetActorEnableCollision(false);
	Controller->Possess(this);
	bMounted = true;
	CurrentYaw = GetActorRotation().Yaw;

	double Lat = 0.0, Lng = 0.0;
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GI ? GI->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles != nullptr)
	{
		HuntixGeo::ToGeo(GetActorLocation() / 100.0,
			Tiles->GetRefLat(), Tiles->GetRefLng(), Lat, Lng);
	}
	FHuntixAndroidBridge::SendToAndroid(TEXT("VehicleMounted"), FString::Printf(
		TEXT("{\"type\":\"vehicle\",\"variant\":%d,\"mounted\":true,\"lat\":%.6f,\"lng\":%.6f}"),
		VehicleVariant, Lat, Lng));
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Vehicle] montato variant=%d loc=(%.0f,%.0f,%.0f) lat=%.6f lng=%.6f"),
		VehicleVariant, GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z, Lat, Lng));
	return true;
}

void AHuntixVehiclePawn::ExitVehicle()
{
	ExitToPlayer();
}

void AHuntixVehiclePawn::ExitToPlayer()
{
	if (!bMounted) return;
	APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	AHuntixCharacter* Character = StoredPlayerLocation.IsNearlyZero() ? nullptr
		: Cast<AHuntixCharacter>(Controller ? Controller->GetPawn() : nullptr);
	bMounted = false;
	ThrottleInput = SteerInput = BrakeInput = CurrentSpeedCmS = 0.f;

	if (Controller != nullptr)
	{
		APawn* Pawn = Controller->GetPawn();
		if (Pawn != this)
		{
			Character = Cast<AHuntixCharacter>(Pawn);
		}
		if (Character == nullptr)
		{
			for (TObjectIterator<AHuntixCharacter> It; It; ++It)
			{
				if (It->GetWorld() == GetWorld())
				{
					Character = *It;
					break;
				}
				}
			}
		if (Character != nullptr)
		{
			Character->SetActorLocation(GetActorLocation() + FVector(150.f, 150.f, 100.f), false);
			Character->SetActorHiddenInGame(false);
			Character->SetActorEnableCollision(true);
			Controller->Possess(Character);
		}
	}

	double Lat = 0.0, Lng = 0.0;
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UHuntixTileSubsystem* Tiles = GI ? GI->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	if (Tiles != nullptr)
	{
		HuntixGeo::ToGeo(GetActorLocation() / 100.0,
			Tiles->GetRefLat(), Tiles->GetRefLng(), Lat, Lng);
	}
	FHuntixAndroidBridge::SendToAndroid(TEXT("VehicleExited"), FString::Printf(
		TEXT("{\"type\":\"vehicle\",\"variant\":%d,\"mounted\":false,\"lat\":%.6f,\"lng\":%.6f}"),
		VehicleVariant, Lat, Lng));
	FHuntixAndroidBridge::SendToAndroid(TEXT("FeatureEggHidden"), FString::Printf(
		TEXT("{\"feature\":\"vehicle_exit\",\"label\":\"Uovo del guidatore\",\"place\":\"veicolo\",\"lat\":%.6f,\"lng\":%.6f,\"tsMt\":%llu}"),
		Lat, Lng, static_cast<uint64>(FPlatformTime::Seconds() * 1000.0)));


}
