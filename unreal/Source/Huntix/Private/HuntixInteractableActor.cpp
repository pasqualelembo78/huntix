#include "HuntixInteractableActor.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "HuntixCharacter.h"
#include "HuntixInteractionAnimComponent.h"
#include "HuntixInteractionSubsystem.h"
#include "Animation/AnimSequence.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	UMaterialInterface* LoadFlatMaterial()
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Huntix/Materials/M_HuntixFlat.M_HuntixFlat"));
		if (Base == nullptr)
		{
			Base = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		}
		return Base;
	}

	FString InteractableEscapeJson(const FString& In)
	{
		FString Out = In;
		Out.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Out.ReplaceInline(TEXT("\""), TEXT("\\\""));
		Out.ReplaceInline(TEXT("\n"), TEXT("\\n"));
		Out.ReplaceInline(TEXT("\r"), TEXT(""));
		return Out;
	}
}

AHuntixInteractableActor::AHuntixInteractableActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(Root);
	BodyMesh->SetMobility(EComponentMobility::Movable);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BodyMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodyMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	BodyMesh->SetGenerateOverlapEvents(false);
	BodyMesh->SetCanEverAffectNavigation(false);

	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(Root);

	MovingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MovingMesh"));
	MovingMesh->SetupAttachment(Hinge);
	MovingMesh->SetMobility(EComponentMobility::Movable);
	MovingMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	MovingMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	MovingMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	MovingMesh->SetGenerateOverlapEvents(false);
	MovingMesh->SetCanEverAffectNavigation(false);

	WindowCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("WindowCollision"));
	WindowCollision->SetupAttachment(Root);
	WindowCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WindowCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	WindowCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	WindowCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	WindowCollision->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	WindowCollision->SetGenerateOverlapEvents(false);
	WindowCollision->SetCanEverAffectNavigation(false);

	LampLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("LampLight"));
	LampLight->SetupAttachment(Root);
	LampLight->SetIntensity(0.f);
	LampLight->SetAttenuationRadius(650.f);
	LampLight->SetLightColor(FLinearColor(1.f, 0.92f, 0.78f));
	LampLight->SetCastShadows(false);
}

FString AHuntixInteractableActor::GetActionAnimationPath(const FString& ActionId) const
{
	if (const FString* Found = ActionAnimations.Find(ActionId))
	{
		return *Found;
	}
	return FString();
}

void AHuntixInteractableActor::ApplyAnimationDefaults()
{
	if (bAnimDefaultsApplied) return;
	bAnimDefaultsApplied = true;

	// Clip: prima gli override dell'arredo, poi il catalogo per categoria.
	const TMap<FString, FString> Defaults = HuntixAnimCatalog::DefaultActionAnimations(Kind);
	for (const TPair<FString, FString>& Pair : Defaults)
	{
		if (!ActionAnimations.Contains(Pair.Key))
		{
			ActionAnimations.Add(Pair.Key, Pair.Value);
		}
	}
	if (IdleAnimationPath.IsEmpty())
	{
		IdleAnimationPath = HuntixAnimCatalog::DefaultIdleAnimation(Kind);
	}
	// Migra il vecchio default della sedia: era SitIdleUpright, che su Remy
	// apre eccessivamente le braccia. Non sovrascrivere override personalizzati.
	if (Kind == EHuntixInteractableKind::Seat &&
		IdleAnimationPath == TEXT("/Game/Animations/Retargeted/Sitting/SitIdleUpright"))
	{
		IdleAnimationPath = TEXT("/Game/Animations/Retargeted/Sitting/SitIdleSlouched");
	}
	// Migra anche l'eventuale vecchio override "sit" serializzato nell'arredo.
	if (Kind == EHuntixInteractableKind::Seat)
	{
		if (FString* SitPath = ActionAnimations.Find(TEXT("sit")))
		{
			if (*SitPath == TEXT("/Game/Animations/Retargeted/Sitting/SitDownChair"))
			{
				*SitPath = TEXT("/Game/Animations/Retargeted/Sitting/SitIdleSlouched");
			}
		}
	}

	// Distanze di avvicinamento: il player si ferma abbastanza lontano da non
	// compenetrare l'arredo, ma abbastanza vicino da raggiungerlo con la mano.
	if (FMath::IsNearlyEqual(InteractionDistance, 80.f))
	{
		switch (Kind)
		{
		case EHuntixInteractableKind::Door:     InteractionDistance = 95.f; break;
		case EHuntixInteractableKind::Window:   InteractionDistance = 90.f; break;
		case EHuntixInteractableKind::Drawer:   InteractionDistance = 70.f; break;
		case EHuntixInteractableKind::Wardrobe: InteractionDistance = 72.f; break;
		case EHuntixInteractableKind::Safe:     InteractionDistance = 68.f; break;
		case EHuntixInteractableKind::Fridge:   InteractionDistance = 85.f; break;
		case EHuntixInteractableKind::TV:       InteractionDistance = 100.f; break;
		case EHuntixInteractableKind::Computer: InteractionDistance = 84.f; break;
		case EHuntixInteractableKind::Phone:    InteractionDistance = 60.f; break;
		case EHuntixInteractableKind::Sink:     InteractionDistance = 68.f; break;
		case EHuntixInteractableKind::Shower:   InteractionDistance = 70.f; break;
		case EHuntixInteractableKind::Toilet:   InteractionDistance = 60.f; break;
		case EHuntixInteractableKind::Mirror:   InteractionDistance = 68.f; break;
		case EHuntixInteractableKind::Pickup:   InteractionDistance = 64.f; break;
		case EHuntixInteractableKind::Document: InteractionDistance = 68.f; break;
		case EHuntixInteractableKind::Egg:      InteractionDistance = 64.f; break;
		default: break;
		}
	}

	// Le sedute hanno bisogno del punto di appoggio del bacino, non della
	// distanza di stacco: il divano e' piu' profondo di una sedia.
	if (FMath::IsNearlyEqual(SeatEntryDistance, 58.f))
	{
		if (Kind == EHuntixInteractableKind::Seat)
		{
			SeatEntryDistance = 56.f;
		}
	}
}

void AHuntixInteractableActor::SyncOpenSpeedToAction(const FString& ActionId)
{
	if (OpenSpeed > 0.f) return;

	FHuntixAnimSpec Spec = HuntixAnimCatalog::ForAction(Kind, ActionId, GetActorLocation().Z);
	const FString Override = GetActionAnimationPath(ActionId);
	if (!Override.IsEmpty())
	{
		Spec.Path = Override;
	}
	if (!Spec.IsValid()) return;

	UAnimSequence* Seq = HuntixAnimCatalog::LoadSequence(Spec.Path);
	if (!Seq) return;

	const float Length = Seq->GetPlayLength();
	if (Length <= 0.f) return;
	const float Start = FMath::Clamp(Spec.StartTime, 0.f, Length - 0.001f);
	const float End = Spec.EndTime < 0.f
		? Length - 0.001f : FMath::Clamp(Spec.EndTime, 0.f, Length - 0.001f);
	const float Scaled = FMath::Max(0.05f,
		(End - Start) / FMath::Max(0.1f, FMath::Abs(Spec.PlayRate)));

	// L'anta si muove nella prima parte del gesto (quando la mano la
	// raggiunge), non per tutta la durata della clip.
	OpenSpeed = FMath::Clamp(1.f / FMath::Max(0.05f, Scaled * 0.55f), 0.25f, 4.f);
}

bool AHuntixInteractableActor::ShouldAnimateAction(const FString& ActionId) const
{
	// Solo azioni coperte dal catalogo: evita blocchi su azioni di sola UI.
	static const TSet<FString> Animated = {
		TEXT("open"), TEXT("close"), TEXT("knock"), TEXT("open_inward"), TEXT("open_outward"),
		TEXT("take_drink"), TEXT("consume"),
		TEXT("wash"), TEXT("brush_teeth"), TEXT("shower"),
		TEXT("mirror_look"), TEXT("comb_hair"), TEXT("tie_shoes"),
		TEXT("phone_call"), TEXT("phone_messages"), TEXT("phone_photo"),
		TEXT("pc_use"), TEXT("tv_watch"),
		TEXT("light_on"), TEXT("light_off"), TEXT("light_dim"),
		TEXT("tv_on"), TEXT("tv_off"), TEXT("tv_channel"), TEXT("tv_volume"),
		TEXT("radio_on"), TEXT("radio_off"), TEXT("radio_station"), TEXT("radio_volume"),
		TEXT("appliance_use"), TEXT("toggle"),
		TEXT("change_clothes"),
		TEXT("pickup"), TEXT("put"), TEXT("document_take"), TEXT("egg_collect")
	};
	return Animated.Contains(ActionId);
}

void AHuntixInteractableActor::BeginPlay()
{
	Super::BeginPlay();
	ApplyAnimationDefaults();
	ApplyOpenAnimation();
	ApplyLight();
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UHuntixInteractionSubsystem* Inter = GI->GetSubsystem<UHuntixInteractionSubsystem>())
		{
			Inter->RegisterActor(this, InteractableId);
		}
	}
}

void AHuntixInteractableActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UHuntixInteractionSubsystem* Inter = GI->GetSubsystem<UHuntixInteractionSubsystem>())
		{
			Inter->UnregisterActor(InteractableId, this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AHuntixInteractableActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	bool bKeepTicking = false;

	if (!FMath::IsNearlyEqual(OpenAlpha, TargetAlpha, 0.002f))
	{
		const float Speed = OpenSpeed > 0.f ? OpenSpeed : 4.5f;
		OpenAlpha = FMath::FInterpConstantTo(OpenAlpha, TargetAlpha, DeltaSeconds, Speed);
		ApplyOpenAnimation();
		bKeepTicking = true;
	}

	if (SwingRemaining > 0.f)
	{
		SwingRemaining = FMath::Max(0.f, SwingRemaining - DeltaSeconds);
		ApplySwing();
		bKeepTicking = true;
	}

	if (bRunning && WasherRemaining > 0.f)
	{
		WasherRemaining = FMath::Max(0.f, WasherRemaining - DeltaSeconds);
		if (WasherRemaining <= 0.f)
		{
			bRunning = false;
			NotifyChanged();
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Green,
					TEXT("Lavatrice: lavaggio completato"));
			}
		}
		else
		{
			bKeepTicking = true;
		}
	}

	if (!bKeepTicking)
	{
		SetActorTickEnabled(false);
	}
}

void AHuntixInteractableActor::ConfigureVisual(UStaticMesh* InBodyMesh, const FVector& BodyScale,
	const FLinearColor& BodyColor, UStaticMesh* InMovingMesh, const FVector& MovingScale,
	const FLinearColor& MovingColor, bool bCreateLight)
{
	BodyBase = BodyColor;
	MovingBase = MovingColor;
	BodyHomeRotation = BodyMesh ? BodyMesh->GetRelativeRotation() : FRotator::ZeroRotator;

	if (InBodyMesh)
	{
		BodyMesh->SetStaticMesh(InBodyMesh);
		BodyMesh->SetWorldScale3D(BodyScale);
		BodyMesh->SetVisibility(true);
		// Collisione query esplicita: i kit importati spesso non hanno simple
		// collision; usiamo il complesso come semplice così il tap colpisce
		// davvero ogni arredo. QueryOnly = non blocca il movimento del player.
		BodyMesh->SetCollisionProfileName(TEXT("Custom"));
		BodyMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		BodyMesh->SetCollisionObjectType(ECC_WorldDynamic);
		BodyMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		BodyMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		BodyMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
		BodyMesh->SetGenerateOverlapEvents(false);
		BodyMesh->bReturnMaterialOnMove = false;
		if (UMaterialInstanceDynamic* MID = MakeTint(this, BodyMesh, BodyColor))
		{
			BodyMID = MID;
		}
		if (Kind == EHuntixInteractableKind::Window && WindowCollision)
		{
			const FBox Bounds = InBodyMesh->GetBoundingBox();
			const FVector MeshScale = BodyMesh->GetRelativeScale3D();
			const FVector AbsScale(
				FMath::Abs(MeshScale.X), FMath::Abs(MeshScale.Y), FMath::Abs(MeshScale.Z));
			WindowCollision->SetRelativeLocation(Bounds.GetCenter() * MeshScale);
			WindowCollision->SetBoxExtent(Bounds.GetExtent() * AbsScale);
			WindowCollision->SetCollisionObjectType(ECC_WorldDynamic);
			WindowCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			WindowCollision->SetCollisionResponseToChannel(
				ECC_Pawn, bOpen ? ECR_Ignore : ECR_Block);
		}
	}
	else
	{
		BodyMesh->SetVisibility(false);
		BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (InMovingMesh)
	{
		MovingMesh->SetStaticMesh(InMovingMesh);
		MovingMesh->SetWorldScale3D(MovingScale);
		MovingMesh->SetVisibility(true);
		if (UMaterialInstanceDynamic* MID = MakeTint(this, MovingMesh, MovingColor))
		{
			MovingMID = MID;
		}

		if (SlideDistance > 0.f)
		{
			// Scorrimento: la cerniera resta al centro, il pezzo si sposta.
			Hinge->SetRelativeLocation(FVector::ZeroVector);
			MovingMesh->SetRelativeLocation(MovingOffset);
		}
		else
		{
			// Rotazione attorno al bordo: la cerniera e' sul lato sinistro.
			const float HalfW = FMath::Max(2.f, MovingScale.X * 50.f);
			Hinge->SetRelativeLocation(FVector(-HalfW, 0.f, 0.f));
			MovingMesh->SetRelativeLocation(FVector(HalfW, 0.f, 0.f) + MovingOffset);
		}
	}
	else
	{
		MovingMesh->SetVisibility(false);
		MovingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (bBlockPawnWhenClosed)
	{
		const ECollisionResponse Response = bOpen ? ECR_Ignore : ECR_Block;
		if (BodyMesh) BodyMesh->SetCollisionResponseToChannel(ECC_Pawn, Response);
		if (MovingMesh) MovingMesh->SetCollisionResponseToChannel(ECC_Pawn, Response);
		if (WindowCollision) WindowCollision->SetCollisionResponseToChannel(ECC_Pawn, Response);
	}

	if (bCreateLight)
	{
		LampLight->SetVisibility(true);
	}
	else
	{
		LampLight->SetVisibility(false);
	}

	ApplyOpenAnimation();
	ApplyLight();
}

UMaterialInstanceDynamic* AHuntixInteractableActor::MakeTint(UObject* Outer, UStaticMeshComponent* Target,
	const FLinearColor& Color)
{
	if (!Target) return nullptr;
	UMaterialInterface* Base = SurfaceMaterial ? SurfaceMaterial.Get() : LoadFlatMaterial();
	if (!Base) return nullptr;
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Outer);
	if (!MID) return nullptr;
	MID->SetVectorParameterValue(TEXT("Color"), Color);
	// Il materiale superfici tiene anche i parametri di finitura: li settiamo
	// per i MID generici, cosi' il vetro/il metallo non restano opachi.
	MID->SetScalarParameterValue(TEXT("Roughness"), 0.55f);
	if (const UStaticMesh* Mesh = Target->GetStaticMesh())
	{
		const int32 Slots = FMath::Max(1, Mesh->GetStaticMaterials().Num());
		for (int32 i = 0; i < Slots; ++i)
		{
			Target->SetMaterial(i, MID);
		}
	}
	else
	{
		Target->SetMaterial(0, MID);
	}
	return MID;
}

void AHuntixInteractableActor::ApplyOpenAnimation()
{
	if (Kind == EHuntixInteractableKind::Window)
	{
		// The generated window mesh contains the whole wall section, not a
		// separate sash. Hide that section once open; WindowCollision supplies
		// the closed-state blocker and remains traceable for interaction.
		if (BodyMesh)
		{
			BodyMesh->SetVisibility(OpenAlpha < 0.5f);
		}
		return;
	}

	if (SlideDistance > 0.f)
	{
		Hinge->SetRelativeLocation(SlideAxis.GetSafeNormal() * SlideDistance * OpenAlpha);
	}
	else
	{
		Hinge->SetRelativeRotation(FRotator(0.f, OpenAngle * OpenAlpha, 0.f));
	}
}

void AHuntixInteractableActor::ApplyLight()
{
	if (!LampLight) return;
	if (Kind == EHuntixInteractableKind::Light || Kind == EHuntixInteractableKind::TV
		|| Kind == EHuntixInteractableKind::Radio || Kind == EHuntixInteractableKind::Computer)
	{
		const float Intensity = bOn
			? FMath::Max(LampIntensity, Value > 0.f ? Value : 220.f)
			: 0.f;
		LampLight->SetIntensity(Intensity);
	}
}

void AHuntixInteractableActor::ApplySwing()
{
	if (!MovingMesh && !BodyMesh) return;
	// Il quadro oscilla attorno al chiodo: piccola rotazione di roll che si
	// smorza nel tempo (effetto "tocco la cornice").
	const float Elapsed = 2.2f - SwingRemaining;
	const float Damping = FMath::Clamp(SwingRemaining / 2.2f, 0.f, 1.f);
	const float Angle = FMath::Sin(Elapsed * 9.0f) * SwingAmplitude * Damping;
	if (BodyMesh)
	{
		BodyMesh->SetRelativeRotation(BodyHomeRotation + FRotator(0.f, 0.f, Angle));
	}
	SetActorTickEnabled(true);
}

void AHuntixInteractableActor::SetOpen(bool bNewOpen)
{
	bOpen = bNewOpen;
	TargetAlpha = bOpen ? 1.f : 0.f;
	SetActorTickEnabled(true);
	if (bBlockPawnWhenClosed)
	{
		const ECollisionResponse Response = bOpen ? ECR_Ignore : ECR_Block;
		if (BodyMesh) BodyMesh->SetCollisionResponseToChannel(ECC_Pawn, Response);
		if (MovingMesh) MovingMesh->SetCollisionResponseToChannel(ECC_Pawn, Response);
		if (WindowCollision) WindowCollision->SetCollisionResponseToChannel(ECC_Pawn, Response);
	}
}

FVector AHuntixInteractableActor::GetSurfaceSpot() const
{
	return GetActorLocation() + FVector(0.f, 0.f, SurfaceHeight);
}

FRotator AHuntixInteractableActor::GetSurfaceRotation() const
{
	return FRotator(0.f, GetActorRotation().Yaw, 0.f);
}

void AHuntixInteractableActor::SetCameraCollisionIgnoredForView(bool bIgnore)
{
	if (bCameraCollisionIgnoredForView == bIgnore)
	{
		return;
	}

	if (bIgnore)
	{
		// Conserva le risposte originali: al termine della seduta vengono
		// ripristinate senza alterare la collisione di selezione (Visibility).
		if (BodyMesh)
		{
			SavedBodyCameraResponse = BodyMesh->GetCollisionResponseToChannel(ECC_Camera);
			BodyMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
		if (MovingMesh)
		{
			SavedMovingCameraResponse = MovingMesh->GetCollisionResponseToChannel(ECC_Camera);
			MovingMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
		bCameraCollisionIgnoredForView = true;
		return;
	}

	if (BodyMesh)
	{
		BodyMesh->SetCollisionResponseToChannel(ECC_Camera, SavedBodyCameraResponse);
	}
	if (MovingMesh)
	{
		MovingMesh->SetCollisionResponseToChannel(ECC_Camera, SavedMovingCameraResponse);
	}
	bCameraCollisionIgnoredForView = false;
}

void AHuntixInteractableActor::AddAction(TArray<FInteractAction>& Out, const TCHAR* Id,
	const TCHAR* Label, const TCHAR* Icon, bool bPrimary, bool bEnabled) const
{
	FInteractAction A;
	A.Id = Id;
	A.Label = Label;
	A.Icon = Icon;
	A.bPrimary = bPrimary;
	A.bEnabled = bEnabled;
	Out.Add(A);
}

FString AHuntixInteractableActor::Panel(const FString& Title, const FString& Body) const
{
	return FString::Printf(TEXT("@panel:%s|%s"), *Title, *Body);
}

TArray<FInteractAction> AHuntixInteractableActor::GetInteractActions(AHuntixCharacter* User) const
{
	TArray<FInteractAction> Out;
	switch (Kind)
	{
	case EHuntixInteractableKind::Door:
		AddAction(Out, bOpen ? TEXT("close") : TEXT("open"), bOpen ? TEXT("Chiudi") : TEXT("Apri"), TEXT(""), true);
		AddAction(Out, TEXT("knock"), TEXT("Bussa"), TEXT(""));
		if (bLocked) AddAction(Out, TEXT("unlock"), TEXT("Sblocca"), TEXT("🔑"));
		else AddAction(Out, TEXT("lock"), TEXT("Chiudi a chiave"), TEXT(""));
		break;

	case EHuntixInteractableKind::Window:
		AddAction(Out, bOpen ? TEXT("close") : TEXT("open"), bOpen ? TEXT("Chiudi") : TEXT("Apri"), TEXT(""), true);
		AddAction(Out, TEXT("window_look"), TEXT("Affacciati"), TEXT(""));
		break;

	case EHuntixInteractableKind::Light:
		AddAction(Out, bOn ? TEXT("light_off") : TEXT("light_on"), bOn ? TEXT("Spegni") : TEXT("Accendi"), TEXT(""), true);
		AddAction(Out, TEXT("light_dim"), TEXT("Regola intensità"), TEXT("🔆"));
		break;

	case EHuntixInteractableKind::Drawer:
		AddAction(Out, bOpen ? TEXT("close") : TEXT("open"), bOpen ? TEXT("Chiudi") : TEXT("Apri"), TEXT("🗄️"), true);
		if (bOpen) AddAction(Out, TEXT("search"), TEXT("Cerca"), TEXT(""));
		AddAction(Out, TEXT("store"), TEXT("Riponi oggetto"), TEXT(""));
		break;

	case EHuntixInteractableKind::Wardrobe:
		AddAction(Out, bOpen ? TEXT("close") : TEXT("open"), bOpen ? TEXT("Chiudi") : TEXT("Apri"), TEXT(""), true);
		AddAction(Out, TEXT("change_clothes"), TEXT("Cambia vestiti"), TEXT(""));
		break;

	case EHuntixInteractableKind::Fridge:
		AddAction(Out, bOpen ? TEXT("close") : TEXT("open"), bOpen ? TEXT("Chiudi") : TEXT("Apri"), TEXT("🧊"), true);
		if (bOpen)
		{
			AddAction(Out, TEXT("take_drink"), TEXT("Prendi bevanda"), TEXT(""));
			AddAction(Out, TEXT("take_food"), TEXT("Prendi cibo"), TEXT("🥪"));
		}
		AddAction(Out, TEXT("consume"), TEXT("Consuma"), TEXT(""));
		break;

	case EHuntixInteractableKind::Seat:
		AddAction(Out, TEXT("sit"), TEXT("Siediti"), TEXT(""), true);
		break;

	case EHuntixInteractableKind::Bed:
		AddAction(Out, TEXT("sleep"), TEXT("Dormi"), TEXT(""), true);
		AddAction(Out, TEXT("rest"), TEXT("Riposa"), TEXT(""));
		break;

	case EHuntixInteractableKind::TV:
		AddAction(Out, bOn ? TEXT("tv_off") : TEXT("tv_on"), bOn ? TEXT("Spegni") : TEXT("Accendi"), TEXT(""), true);
		if (bOn)
		{
			AddAction(Out, TEXT("tv_channel"), TEXT("Cambia canale"), TEXT("🔁"));
			AddAction(Out, TEXT("tv_volume"), TEXT("Volume +/-"), TEXT("🔊"));
		}
		AddAction(Out, TEXT("tv_watch"), TEXT("Guarda"), TEXT(""));
		break;

	case EHuntixInteractableKind::Radio:
		AddAction(Out, bOn ? TEXT("radio_off") : TEXT("radio_on"), bOn ? TEXT("Spegni") : TEXT("Accendi"), TEXT(""), true);
		if (bOn)
		{
			AddAction(Out, TEXT("radio_station"), TEXT("Cambia stazione"), TEXT("🔁"));
			AddAction(Out, TEXT("radio_volume"), TEXT("Volume +/-"), TEXT("🔊"));
		}
		break;

	case EHuntixInteractableKind::Computer:
		AddAction(Out, bOn ? TEXT("pc_off") : TEXT("pc_on"), bOn ? TEXT("Spegni") : TEXT("Accendi"), TEXT(""), true);
		AddAction(Out, TEXT("pc_use"), TEXT("Usa"), TEXT("🖥️"));
		break;

	case EHuntixInteractableKind::Phone:
		AddAction(Out, TEXT("phone_call"), TEXT("Chiama"), TEXT(""), true);
		AddAction(Out, TEXT("phone_messages"), TEXT("Messaggi"), TEXT("✉️"));
		AddAction(Out, TEXT("phone_photo"), TEXT("Scatta foto"), TEXT("📷"));
		break;

	case EHuntixInteractableKind::Sink:
		AddAction(Out, bOn ? TEXT("sink_off") : TEXT("sink_on"), bOn ? TEXT("Chiudi acqua") : TEXT("Apri acqua"), TEXT("🚰"), true);
		AddAction(Out, TEXT("wash"), TEXT("Lavati"), TEXT("🧼"));
		AddAction(Out, TEXT("brush_teeth"), TEXT("Lavati i denti"), TEXT(""));
		break;

	case EHuntixInteractableKind::Shower:
		AddAction(Out, TEXT("shower"), TEXT("Fai la doccia"), TEXT(""), true);
		break;

	case EHuntixInteractableKind::Toilet:
		AddAction(Out, TEXT("toilet"), TEXT("Usa"), TEXT(""), true);
		break;

	case EHuntixInteractableKind::Mirror:
		AddAction(Out, TEXT("mirror_look"), TEXT("Guardati"), TEXT(""), true);
		AddAction(Out, TEXT("comb_hair"), TEXT("Pettinati"), TEXT(""));
		AddAction(Out, TEXT("tie_shoes"), TEXT("Allaccia scarpe"), TEXT(""));
		AddAction(Out, TEXT("mirror_change"), TEXT("Cambia aspetto"), TEXT(""));
		break;

	case EHuntixInteractableKind::Safe:
		AddAction(Out, TEXT("safe_open"), bOpen ? TEXT("Chiudi cassaforte") : TEXT("Apri cassaforte"), TEXT(""), true);
		if (bOpen)
		{
			AddAction(Out, TEXT("safe_deposit"), TEXT("Deposita 100"), TEXT(""));
			AddAction(Out, TEXT("safe_withdraw"), TEXT("Preleva 100"), TEXT(""));
		}
		break;

	case EHuntixInteractableKind::Painting:
		AddAction(Out, TEXT("paint_look"), TEXT("Osserva"), TEXT(""), true);
		AddAction(Out, TEXT("paint_straighten"), TEXT("Radrizza"), TEXT(""));
		break;

	case EHuntixInteractableKind::Calendar:
		AddAction(Out, TEXT("calendar_read"), TEXT("Consulta"), TEXT(""), true);
		break;

	case EHuntixInteractableKind::Document:
		AddAction(Out, TEXT("document_read"), TEXT("Leggi"), TEXT(""), true);
		AddAction(Out, TEXT("document_take"), TEXT("Raccogli"), TEXT(""));
		break;

	case EHuntixInteractableKind::Washer:
		AddAction(Out, TEXT("washer_start"), TEXT("Avvia lavaggio"), TEXT(""), true);
		AddAction(Out, TEXT("washer_status"), TEXT("Stato"), TEXT(""));
		break;

	case EHuntixInteractableKind::Thermostat:
		AddAction(Out, TEXT("thermostat_up"), TEXT("Aumenta"), TEXT(""), true);
		AddAction(Out, TEXT("thermostat_down"), TEXT("Diminuisci"), TEXT(""));
		AddAction(Out, TEXT("thermostat_show"), TEXT("Mostra"), TEXT(""));
		break;

	case EHuntixInteractableKind::Vending:
		AddAction(Out, TEXT("vending_buy"), TEXT("Compra bevanda"), TEXT(""), true);
		break;

	case EHuntixInteractableKind::Counter:
		AddAction(Out, TEXT("counter_order"), TEXT("Ordina"), TEXT(""), true);
		AddAction(Out, TEXT("counter_pay"), TEXT("Paga"), TEXT(""));
		break;

	case EHuntixInteractableKind::Pickup:
		AddAction(Out, bCollected ? TEXT("put") : TEXT("pickup"), bCollected ? TEXT("Riponi") : TEXT("Prendi"), TEXT(""), true);
		break;

	case EHuntixInteractableKind::Glass:
		AddAction(Out, bBroken ? TEXT("glass_repair") : TEXT("glass_break"), bBroken ? TEXT("Ripara") : TEXT("Rompi"), TEXT(""), true);
		break;

	case EHuntixInteractableKind::Egg:
		AddAction(Out, TEXT("egg_collect"), TEXT("Raccogli uovo"), TEXT(""), true);
		break;

	case EHuntixInteractableKind::Plant:
		AddAction(Out, TEXT("plant_water"), TEXT("Annaffia"), TEXT(""), true);
		AddAction(Out, TEXT("plant_prune"), TEXT("Pota"), TEXT(""));
		AddAction(Out, TEXT("inspect"), TEXT("Esamina"), TEXT(""));
		break;

	case EHuntixInteractableKind::Instrument:
		AddAction(Out, TEXT("instrument_play"), TEXT("Suona"), TEXT(""), true);
		AddAction(Out, TEXT("inspect"), TEXT("Esamina"), TEXT(""));
		break;

	case EHuntixInteractableKind::Appliance:
		AddAction(Out, TEXT("appliance_use"), TEXT("Usa"), TEXT(""), true);
		AddAction(Out, TEXT("inspect"), TEXT("Esamina"), TEXT(""));
		break;

	default:
		AddAction(Out, TEXT("inspect"), TEXT("Esamina"), TEXT(""), true);
		break;
	}

	// Quadro: si puo' far oscillare (tocco la cornice) oltre a osservarlo.
	if (Kind == EHuntixInteractableKind::Painting)
	{
		AddAction(Out, TEXT("paint_swing"), TEXT("Fai oscillare"), TEXT(""));
	}

	// Ogni arredo e' anche spostabile/ruotabile: la casa e' modificabile.
	if (bAdjustable && Kind != EHuntixInteractableKind::Pickup)
	{
		AddAction(Out, TEXT("move"), TEXT("Sposta"), TEXT(""));
		AddAction(Out, TEXT("rotate"), TEXT("Ruota di 45 gradi"), TEXT(""));
	}
	return Out;
}

FString AHuntixInteractableActor::ExecuteInteractAction(const FString& ActionId, AHuntixCharacter* User)
{
	FString Msg;

	if (ActionId == TEXT("open") || ActionId == TEXT("close"))
	{
		// L'anta deve muoversi mentre la mano la raggiunge: la velocita' si
		// ricava dalla durata della clip retargettata di questa categoria.
		SyncOpenSpeedToAction(ActionId);
	}

	if (ActionId == TEXT("open")) { SetOpen(true); NotifyChanged(); Msg = TEXT("Aperto"); }
	else if (ActionId == TEXT("close")) { SetOpen(false); NotifyChanged(); Msg = TEXT("Chiuso"); }
	else if (ActionId == TEXT("knock")) { Msg = Panel(TEXT("Porta"), TEXT("Toc toc. Nessuna risposta.")); }
	else if (ActionId == TEXT("lock")) { bLocked = true; NotifyChanged(); Msg = TEXT("Chiuso a chiave"); }
	else if (ActionId == TEXT("unlock")) { bLocked = false; NotifyChanged(); Msg = TEXT("Sbloccato"); }
	else if (ActionId == TEXT("window_look")) { Msg = Panel(TEXT("Finestra"), TEXT("Guardi fuori: la città continua a vivere.")); }
	else if (ActionId == TEXT("light_on")) { bOn = true; ApplyLight(); NotifyChanged(); Msg = TEXT("Luce accesa"); }
	else if (ActionId == TEXT("light_off")) { bOn = false; ApplyLight(); NotifyChanged(); Msg = TEXT("Luce spenta"); }
	else if (ActionId == TEXT("light_dim"))
	{
		Value = Value > 0.f ? 0.f : 1400.f;
		ApplyLight();
		NotifyChanged();
		Msg = Value > 0.f ? TEXT("Luce attenuata") : TEXT("Luce al massimo");
	}
	else if (ActionId == TEXT("search"))
	{
		Msg = Panel(TEXT("Cassetto"), TEXT("Trovi: 12 € e una vecchia foto."));
		if (User) User->AddInventory(TEXT("denaro"), 12);
	}
	else if (ActionId == TEXT("store")) { Msg = TEXT("Oggetto riposto"); }
	else if (ActionId == TEXT("change_clothes"))
	{
		// Apri guardaroba 3D in-game (Unreal). Manteniamo anche il bridge Android.
		FHuntixAndroidBridge::SendToAndroid(TEXT("OpenAvatarWardrobe"), TEXT("{}"));
		if (User) { User->QueueToast(TEXT("@wardrobe:open")); }
		Msg = TEXT("Guardaroba Remy aperto");
	}
	else if (ActionId == TEXT("take_drink"))
	{
		if (Amount > 0) { Amount--; if (User) User->AddInventory(TEXT("bevanda"), 1); NotifyChanged(); Msg = TEXT("Bevanda presa"); }
		else Msg = TEXT("Frigo vuoto");
	}
	else if (ActionId == TEXT("take_food"))
	{
		if (Amount > 0) { Amount--; if (User) User->AddInventory(TEXT("cibo"), 1); NotifyChanged(); Msg = TEXT("Cibo preso"); }
		else Msg = TEXT("Frigo vuoto");
	}
	else if (ActionId == TEXT("consume"))
	{
		if (User && User->ConsumeInventory(TEXT("cibo"), 1)) { User->ModifyNeed(TEXT("hunger"), -35.f); Msg = TEXT("Hai mangiato"); }
		else if (User && User->ConsumeInventory(TEXT("bevanda"), 1)) { User->ModifyNeed(TEXT("thirst"), -40.f); Msg = TEXT("Hai bevuto"); }
		else Msg = TEXT("Non hai nulla da consumare");
	}
	else if (ActionId == TEXT("sit"))
	{
		if (User) { User->SitOn(this); Msg = TEXT("Seduto"); }
	}
	else if (ActionId == TEXT("sleep"))
	{
		if (User) { User->LieOn(this); Msg = TEXT("Dormi..."); }
	}
	else if (ActionId == TEXT("rest"))
	{
		if (User) { User->ModifyNeed(TEXT("energy"), 15.f); Msg = TEXT("Ti sei riposato"); }
	}
	else if (ActionId == TEXT("tv_on")) { bOn = true; ApplyLight(); NotifyChanged(); Msg = TEXT("TV accesa"); }
	else if (ActionId == TEXT("tv_off")) { bOn = false; ApplyLight(); NotifyChanged(); Msg = TEXT("TV spenta"); }
	else if (ActionId == TEXT("tv_channel")) { Value = FMath::Fmod(Value + 1.f, 5.f); NotifyChanged(); Msg = FString::Printf(TEXT("Canale %d"), (int32)Value + 1); }
	else if (ActionId == TEXT("tv_volume")) { Value2 = Value2 > 0.f ? 0.f : 50.f; NotifyChanged(); Msg = Value2 > 0.f ? TEXT("Volume al 50%") : TEXT("Muto"); }
	else if (ActionId == TEXT("tv_watch")) { bOn = true; ApplyLight(); NotifyChanged(); Msg = Panel(TEXT("Televisione"), TEXT("Huntix News: \"Ancora uova misteriose in città.\"")); }
	else if (ActionId == TEXT("radio_on")) { bOn = true; ApplyLight(); NotifyChanged(); Msg = TEXT("Radio accesa"); }
	else if (ActionId == TEXT("radio_off")) { bOn = false; ApplyLight(); NotifyChanged(); Msg = TEXT("Radio spenta"); }
	else if (ActionId == TEXT("radio_station")) { Value = FMath::Fmod(Value + 1.f, 3.f); NotifyChanged(); Msg = FString::Printf(TEXT("Stazione %d"), (int32)Value + 1); }
	else if (ActionId == TEXT("radio_volume")) { Value2 = Value2 > 0.f ? 0.f : 50.f; NotifyChanged(); Msg = Value2 > 0.f ? TEXT("Volume al 50%") : TEXT("Muto"); }
	else if (ActionId == TEXT("pc_on")) { bOn = true; ApplyLight(); NotifyChanged(); Msg = TEXT("Computer acceso"); }
	else if (ActionId == TEXT("pc_off")) { bOn = false; ApplyLight(); NotifyChanged(); Msg = TEXT("Computer spento"); }
	else if (ActionId == TEXT("pc_use")) { bOn = true; ApplyLight(); NotifyChanged(); Msg = Panel(TEXT("Computer"), TEXT("Email: \"Riunione alle 18:00.\"\nServizi: banca, annunci, uova.\nAmazonia: 3 articoli nel carrello.")); }
	else if (ActionId == TEXT("phone_call")) { Msg = Panel(TEXT("Telefono"), TEXT("Chiami: Mamma.\"Tutto bene? Passa a trovarci!\"")); }
	else if (ActionId == TEXT("phone_messages")) { Msg = Panel(TEXT("Messaggi"), TEXT("Nuovo messaggio: \"Uovo avvistato al parco.\"\n2 messaggi non letti.")); }
	else if (ActionId == TEXT("phone_photo")) { Msg = Panel(TEXT("Fotocamera"), TEXT("Scatti una foto alla casa. La luce è perfetta.")); }
	else if (ActionId == TEXT("sink_on")) { bOn = true; NotifyChanged(); Msg = TEXT("Acqua aperta"); }
	else if (ActionId == TEXT("sink_off")) { bOn = false; NotifyChanged(); Msg = TEXT("Acqua chiusa"); }
	else if (ActionId == TEXT("wash")) { if (User) User->ModifyNeed(TEXT("hygiene"), 35.f); Msg = TEXT("Ti sei lavato"); }
	else if (ActionId == TEXT("brush_teeth")) { if (User) User->ModifyNeed(TEXT("hygiene"), 25.f); Msg = TEXT("Denti lavati"); }
	else if (ActionId == TEXT("shower")) { if (User) User->ModifyNeed(TEXT("hygiene"), 75.f); NotifyChanged(); Msg = TEXT("Doccia fatta"); }
	else if (ActionId == TEXT("toilet")) { if (User) User->ModifyNeed(TEXT("hygiene"), 10.f); Msg = TEXT("Bisogni soddisfatti"); }
	else if (ActionId == TEXT("mirror_look")) { Msg = Panel(TEXT("Specchio"), TEXT("Sei in forma. Forse un po' stanco.")); }
	else if (ActionId == TEXT("comb_hair")) { if (User) User->ModifyNeed(TEXT("hygiene"), 15.f); Msg = TEXT("Capelli in ordine"); }
	else if (ActionId == TEXT("tie_shoes")) { Msg = TEXT("Stringhe allacciate"); }
	else if (ActionId == TEXT("mirror_change")) { FHuntixAndroidBridge::SendToAndroid(TEXT("OpenAvatarWardrobe"), TEXT("{}")); Msg = TEXT("Guardaroba Remy aperto"); }
	else if (ActionId == TEXT("safe_open"))
	{
		if (bOpen) { SetOpen(false); NotifyChanged(); Msg = TEXT("Cassaforte chiusa"); }
		else if (bLocked) { Msg = TEXT("Serve il codice (1234)"); }
		else { SetOpen(true); NotifyChanged(); Msg = TEXT("Cassaforte aperta"); }
	}
	else if (ActionId == TEXT("safe_deposit")) { Amount += 100; NotifyChanged(); FHuntixAndroidBridge::SendToAndroid(TEXT("HouseEconomy"), TEXT("{\"delta\":-100,\"reason\":\"safe_deposit\"}")); Msg = TEXT("Depositati 100"); }
	else if (ActionId == TEXT("safe_withdraw")) { if (Amount >= 100) { Amount -= 100; NotifyChanged(); FHuntixAndroidBridge::SendToAndroid(TEXT("HouseEconomy"), TEXT("{\"delta\":100,\"reason\":\"safe_withdraw\"}")); Msg = TEXT("Prelevati 100"); } else Msg = TEXT("Cassaforte vuota"); }
	else if (ActionId == TEXT("paint_look")) { Msg = Panel(TEXT("Quadro"), TEXT("Un paesaggio di campagna con un uovo dorato sullo sfondo.")); }
	else if (ActionId == TEXT("paint_straighten")) { SetActorRotation(FRotator(0.f, 0.f, GetActorRotation().Yaw)); NotifyChanged(); Msg = TEXT("Quadro raddrizzato"); }
	else if (ActionId == TEXT("calendar_read")) { Msg = Panel(TEXT("Calendario"), TEXT("Oggi: caccia alle uova.\n18:00 riunione.\n20:30 cena.")); }
	else if (ActionId == TEXT("document_read")) { Msg = Panel(TEXT("Documento"), TEXT("Contratto di locazione.\nFirma: H. Huntix.")); }
	else if (ActionId == TEXT("document_take")) { bCollected = true; SetActorHiddenInGame(true); SetActorEnableCollision(false); NotifyChanged(); Msg = TEXT("Documento raccolto"); }
	else if (ActionId == TEXT("washer_start"))
	{
		if (bRunning) Msg = TEXT("Lavaggio già in corso");
		else { bRunning = true; WasherRemaining = 45.f; SetActorTickEnabled(true); NotifyChanged(); Msg = TEXT("Lavaggio avviato (45s)"); }
	}
	else if (ActionId == TEXT("washer_status"))
	{
		Msg = bRunning
			? Panel(TEXT("Lavatrice"), FString::Printf(TEXT("In corso: %.0f secondi rimanenti."), WasherRemaining))
			: Panel(TEXT("Lavatrice"), TEXT("Pronta. Nessun lavaggio in corso."));
	}
	else if (ActionId == TEXT("thermostat_up")) { Value2 = FMath::Min(30.f, Value2 + 1.f); NotifyChanged(); Msg = FString::Printf(TEXT("Temperatura %.0f°C"), Value2); }
	else if (ActionId == TEXT("thermostat_down")) { Value2 = FMath::Max(12.f, Value2 - 1.f); NotifyChanged(); Msg = FString::Printf(TEXT("Temperatura %.0f°C"), Value2); }
	else if (ActionId == TEXT("thermostat_show")) { Msg = Panel(TEXT("Termostato"), FString::Printf(TEXT("Impostata a %.0f°C."), Value2)); }
	else if (ActionId == TEXT("vending_buy")) { if (User) User->AddInventory(TEXT("bevanda"), 1); FHuntixAndroidBridge::SendToAndroid(TEXT("HouseEconomy"), TEXT("{\"delta\":-2,\"reason\":\"vending\"}")); Msg = TEXT("Bevanda acquistata (2 €)"); }
	else if (ActionId == TEXT("counter_order")) { if (User) User->AddInventory(TEXT("cibo"), 1); Msg = TEXT("Ordine effettuato"); }
	else if (ActionId == TEXT("counter_pay")) { FHuntixAndroidBridge::SendToAndroid(TEXT("HouseEconomy"), TEXT("{\"delta\":-12,\"reason\":\"counter\"}")); Msg = TEXT("Pagato 12 €"); }
	else if (ActionId == TEXT("pickup")) { bCollected = true; SetActorHiddenInGame(true); SetActorEnableCollision(false); NotifyChanged(); Msg = TEXT("Preso"); }
	else if (ActionId == TEXT("put")) { bCollected = false; SetActorHiddenInGame(false); SetActorEnableCollision(true); NotifyChanged(); Msg = TEXT("Riposto"); }
	else if (ActionId == TEXT("glass_break")) { bBroken = true; NotifyChanged(); Msg = TEXT("Vetro rotto"); }
	else if (ActionId == TEXT("glass_repair")) { bBroken = false; NotifyChanged(); Msg = TEXT("Vetro riparato"); }
	else if (ActionId == TEXT("egg_collect"))
	{
		bCollected = true;
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		const FVector L = GetActorLocation();
		const FString Json = FString::Printf(
			TEXT("{\"eggId\":\"fixture_%s\",\"kind\":\"house\",\"rarityId\":\"rare\",\"fantasyName\":\"Uovo di Casa\",\"power\":3,\"xpReward\":30,\"gems\":5,\"tsMt\":%lld,\"lat\":\"41.45636000\",\"lng\":\"15.53784000\",\"place\":\"casa_starter\"}"),
			*InteractableId,
			(long long)FDateTime::UtcNow().ToUnixTimestamp() * 1000LL);
		FHuntixAndroidBridge::SendToAndroid(TEXT("EggCapturedInCity"), Json);
		NotifyChanged();
		Msg = TEXT("Uovo raccolto!");
	}
	else if (ActionId == TEXT("plant_water"))
	{
		bOn = true;
		SetActorTickEnabled(true);
		SwingRemaining = 1.4f;
		SwingAmplitude = 3.f;
		NotifyChanged();
		Msg = TEXT("Pianta annaffiata");
	}
	else if (ActionId == TEXT("plant_prune"))
	{
		Msg = Panel(DisplayName, TEXT("Foglie secche rimosse. La pianta respira."));
		NotifyChanged();
	}
	else if (ActionId == TEXT("instrument_play"))
	{
		SwingRemaining = 2.2f;
		SwingAmplitude = 2.5f;
		Msg = Panel(DisplayName, TEXT("Suoni qualche nota. La casa risuona."));
		NotifyChanged();
	}
	else if (ActionId == TEXT("appliance_use"))
	{
		bOn = !bOn;
		Value = bOn ? 40.f : 0.f;
		NotifyChanged();
		Msg = bOn ? TEXT("Elettrodomestico acceso") : TEXT("Elettrodomestico spento");
	}
	else if (ActionId == TEXT("paint_swing"))
	{
		SwingRemaining = 2.2f;
		SwingAmplitude = 7.f;
		SetActorTickEnabled(true);
		Msg = TEXT("Il quadro oscilla");
	}
	else if (ActionId == TEXT("move"))
	{
		if (User)
		{
			User->BeginMoveInteractable(this);
			Msg = TEXT("Sposta: tocca il pavimento per posare");
		}
	}
	else if (ActionId == TEXT("rotate"))
	{
		FRotator R = GetActorRotation();
		R.Yaw += 45.f;
		SetActorRotation(R);
		NotifyChanged();
		Msg = TEXT("Arredo ruotato");
	}
	else if (ActionId == TEXT("inspect")) { Msg = Panel(DisplayName, TEXT("Niente di particolare.")); }

	if (User && ShouldAnimateAction(ActionId))
	{
		// Il layer del personaggio sceglie clip, allineamento e stato seduto;
		// l'oggetto ha gia' aggiornato il proprio stato qui sopra.
		User->TriggerInteractionAnimation(this, ActionId);
	}

	if (User && !Msg.IsEmpty())
	{
		// Le azioni che cambiano i bisogni sono gia' applicate; qui solo log.
		UE_LOG(LogHuntix, Log, TEXT("[Interact] %s -> %s"), *InteractableId, *Msg);
	}
	return Msg;
}

FInteractableState AHuntixInteractableActor::CaptureInteractableState() const
{
	FInteractableState S;
	S.Id = InteractableId;
	S.Kind = static_cast<int32>(Kind);
	S.Location = GetActorLocation();
	S.Rotation = GetActorRotation();
	S.bOpen = bOpen;
	S.bOn = bOn;
	S.bLocked = bLocked;
	S.bBroken = bBroken;
	S.bCollected = bCollected;
	S.bRunning = bRunning;
	S.Amount = Amount;
	S.Value = Value;
	S.Value2 = Value2;
	S.Extra = Extra;
	return S;
}

void AHuntixInteractableActor::ApplyInteractableState(const FInteractableState& S)
{
	bOpen = S.bOpen;
	bOn = S.bOn;
	bLocked = S.bLocked;
	bBroken = S.bBroken;
	bCollected = S.bCollected;
	bRunning = S.bRunning;
	Amount = S.Amount;
	Value = S.Value;
	Value2 = S.Value2;
	Extra = S.Extra;

	if (!S.Location.IsNearlyZero())
	{
		SetActorLocation(S.Location);
		SetActorRotation(S.Rotation);
	}

	OpenAlpha = bOpen ? 1.f : 0.f;
	TargetAlpha = OpenAlpha;
	ApplyOpenAnimation();
	ApplyLight();

	SetActorHiddenInGame(bCollected);
	SetActorEnableCollision(!bCollected);
	if (bBlockPawnWhenClosed)
	{
		const ECollisionResponse Response = bOpen ? ECR_Ignore : ECR_Block;
		if (BodyMesh) BodyMesh->SetCollisionResponseToChannel(ECC_Pawn, Response);
		if (MovingMesh) MovingMesh->SetCollisionResponseToChannel(ECC_Pawn, Response);
	}

	if (bRunning && WasherRemaining <= 0.f)
	{
		WasherRemaining = 45.f;
		SetActorTickEnabled(true);
	}
}

void AHuntixInteractableActor::NotifyChanged()
{
	FInteractableState S = CaptureInteractableState();
	const FString Json = FString::Printf(
		TEXT("{\"id\":\"%s\",\"name\":\"%s\",\"kind\":%d,\"open\":%s,\"on\":%s,\"locked\":%s,"
			"\"broken\":%s,\"collected\":%s,\"running\":%s,\"amount\":%d,\"value\":%.2f,"
			"\"value2\":%.2f,\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"yaw\":%.1f,\"extra\":\"%s\"}"),
		*InteractableEscapeJson(InteractableId), *InteractableEscapeJson(DisplayName), S.Kind,
		S.bOpen ? TEXT("true") : TEXT("false"),
		S.bOn ? TEXT("true") : TEXT("false"),
		S.bLocked ? TEXT("true") : TEXT("false"),
		S.bBroken ? TEXT("true") : TEXT("false"),
		S.bCollected ? TEXT("true") : TEXT("false"),
		S.bRunning ? TEXT("true") : TEXT("false"),
		S.Amount, S.Value, S.Value2,
		S.Location.X, S.Location.Y, S.Location.Z, S.Rotation.Yaw,
		*InteractableEscapeJson(S.Extra));
	FHuntixAndroidBridge::SendToAndroid(TEXT("HouseInteractableChanged"), Json);
}
