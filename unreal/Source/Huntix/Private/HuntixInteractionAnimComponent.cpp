#include "HuntixInteractionAnimComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UObject/StrongObjectPtr.h"
#include "Animation/AnimSingleNodeInstance.h"

namespace
{
	FHuntixAnimSpec MakeSpec(const TCHAR* Path, float Start, float End, float Rate,
		bool bLoop = false, bool bHold = false, bool bReverse = false, bool bSeated = false,
		bool bAllowRootMotion = false)
	{
		FHuntixAnimSpec S;
		S.Path = Path;
		S.StartTime = Start;
		S.EndTime = End;
		S.PlayRate = Rate;
		S.bLoop = bLoop;
		S.bHoldAtEnd = bHold;
		S.bReverse = bReverse;
		S.bSeatedPose = bSeated;
		S.bAllowRootMotion = bAllowRootMotion;
		return S;
	}

	FString ObjectPathFor(const FString& PackagePath)
	{
		if (PackagePath.IsEmpty() || PackagePath.Contains(TEXT(".")))
		{
			return PackagePath;
		}
		FString Name = PackagePath;
		int32 Slash = INDEX_NONE;
		if (PackagePath.FindLastChar(TEXT('/'), Slash))
		{
			Name = PackagePath.RightChop(Slash + 1);
		}
		return PackagePath + TEXT(".") + Name;
	}

	UAnimSequence* LoadCachedSequence(const FString& Path)
	{
		static TMap<FString, TWeakObjectPtr<UAnimSequence>> Cache;
		if (Path.IsEmpty()) return nullptr;
		if (const TWeakObjectPtr<UAnimSequence>* Found = Cache.Find(Path))
		{
			if (Found->IsValid()) return Found->Get();
		}
		UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *ObjectPathFor(Path));
		Cache.Add(Path, Seq);
		return Seq;
	}
}

// ─────────────────────────────────────────────────────────────────────────────
// Catalogo unico delle animazioni domestiche.
// ─────────────────────────────────────────────────────────────────────────────
namespace HuntixAnimCatalog
{
	FHuntixAnimSpec ForAction(EHuntixInteractableKind Kind, const FString& ActionId, float TargetZ)
	{
		const FString A = ActionId;

		switch (Kind)
		{
		case EHuntixInteractableKind::Door:
			// Le clip Mixamo OpenDoorInwards/Outwards contengono l'intero passaggio
			// attraverso la porta (root motion): per un'apertura da fermo usiamo la
			// clip "OpenDoor" in-place, gia' convertita sullo scheletro di Remy.
			if (A == TEXT("open"))  return MakeSpec(TEXT("/Game/Animations/Retargeted/Doors/OpenDoor"), 0.4f, 4.7f, 1.2f);
			if (A == TEXT("open_inward")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Doors/OpenDoor"), 0.4f, 4.7f, 1.2f);
			if (A == TEXT("open_outward")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Doors/OpenDoor"), 0.4f, 4.7f, 1.2f);
			if (A == TEXT("close")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Doors/OpenDoor"), 0.4f, 4.7f, 1.2f, false, false, true);
			if (A == TEXT("knock")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Doors/KnockOnDoor"), 0.f, 2.5f, 1.25f);
			break;

		case EHuntixInteractableKind::Window:
			if (A == TEXT("open"))  return MakeSpec(TEXT("/Game/Animations/Retargeted/Doors/OpenDoor"), 0.4f, 4.7f, 1.2f);
			if (A == TEXT("close")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Doors/OpenDoor"), 0.4f, 4.7f, 1.2f, false, false, true);
			break;

		case EHuntixInteractableKind::Drawer:
			if (A == TEXT("open"))  return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/PullOpenDrawer"), 0.f, 4.6f, 1.5f);
			if (A == TEXT("close")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/PullOpenDrawer"), 0.f, 4.6f, 1.5f, false, false, true);
			break;

		case EHuntixInteractableKind::Wardrobe:
			if (A == TEXT("open"))  return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/OpenRefrigerator"), 0.f, 5.6f, 1.35f);
			if (A == TEXT("close")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/OpenRefrigerator"), 0.f, 5.6f, 1.35f, false, false, true);
			if (A == TEXT("change_clothes")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Household/PutOnJacket"), 0.f, 4.5f, 1.0f);
			break;

		case EHuntixInteractableKind::Safe:
			if (A == TEXT("open"))  return MakeSpec(TEXT("/Game/Animations/Retargeted/Household/ButtonPushing"), 0.f, 3.1f, 1.2f);
			if (A == TEXT("close")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Household/ButtonPushing"), 0.f, 3.1f, 1.2f, false, false, true);
			break;

		case EHuntixInteractableKind::Fridge:
			if (A == TEXT("open"))  return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/OpenRefrigerator"), 0.f, 5.6f, 1.35f);
			if (A == TEXT("close")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/OpenRefrigerator"), 0.f, 5.6f, 1.35f, false, false, true);
			if (A == TEXT("take_drink")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/DrinkFromCup"), 0.f, 5.9f, 1.2f);
			if (A == TEXT("consume"))
			{
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/EatWithFork"), 0.f, 8.7f, 1.1f,
					true, false, false, true);
			}
			break;

		case EHuntixInteractableKind::Seat:
			// Posa seduta Mixamo (senza skin) importata sullo scheletro Remy.
			// Riprodotta e tenuta in hold: evita la vecchia clip retargettata deformata.
			if (A == TEXT("sit")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Sitting/SitIdle_Mixamo"), 0.f, -1.f, 1.0f,
				false, true, false, true);
			break;

		case EHuntixInteractableKind::Bed:
			if (A == TEXT("sleep") || A == TEXT("rest"))
			{
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Bed/LieDownOnBed"), 0.f, 5.9f, 1.0f,
					false, true, false, false);
			}
			break;

		case EHuntixInteractableKind::Computer:
			if (A == TEXT("pc_use"))
			{
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Computer/TypeOnKeyboard"), 0.f, -1.f, 1.0f,
					true, false, false, true);
			}
			break;

		case EHuntixInteractableKind::Phone:
			if (A == TEXT("phone_call") || A == TEXT("phone_messages"))
			{
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Phone/CheckPhoneStanding"), 0.6f, 7.0f, 1.2f);
			}
			if (A == TEXT("phone_photo"))
			{
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Phone/TakePhotoWithPhone"), 1.3f, 4.5f, 1.2f);
			}
			break;

		case EHuntixInteractableKind::Sink:
			if (A == TEXT("wash") || A == TEXT("wash_hands"))
			{
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/WashHands"), 0.4f, 8.1f, 1.5f);
			}
			if (A == TEXT("brush_teeth"))
			{
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Hygiene/BrushTeeth"), 0.f, 9.6f, 1.5f);
			}
			break;

		case EHuntixInteractableKind::Shower:
			if (A == TEXT("shower"))
			{
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Kitchen/WashHands"), 0.4f, 8.1f, 1.5f);
			}
			break;

		case EHuntixInteractableKind::Mirror:
			if (A == TEXT("comb_hair")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Hygiene/CombHair"), 0.6f, 9.5f, 1.5f);
			if (A == TEXT("tie_shoes")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Hygiene/TieShoelaces"), 1.9f, 8.1f, 1.5f);
			break;

		case EHuntixInteractableKind::Light:
		case EHuntixInteractableKind::Appliance:
			if (A == TEXT("light_on") || A == TEXT("light_off") || A == TEXT("light_dim") || A == TEXT("appliance_use") || A == TEXT("toggle"))
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Household/ButtonPushing"), 0.f, 3.1f, 1.2f);
			break;

		case EHuntixInteractableKind::TV:
			if (A == TEXT("tv_watch"))
			{
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Sitting/SitIdleSlouched"), 0.f, -1.f, 1.0f,
					true, false, false, true);
			}
			if (A == TEXT("tv_on") || A == TEXT("tv_off") || A == TEXT("tv_channel") || A == TEXT("tv_volume"))
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Household/ButtonPushing"), 0.f, 3.1f, 1.2f);
			break;

		case EHuntixInteractableKind::Radio:
			if (A == TEXT("radio_on") || A == TEXT("radio_off") || A == TEXT("radio_station") || A == TEXT("radio_volume"))
				return MakeSpec(TEXT("/Game/Animations/Retargeted/Household/ButtonPushing"), 0.f, 3.1f, 1.2f);
			break;

		case EHuntixInteractableKind::Pickup:
		case EHuntixInteractableKind::Document:
		case EHuntixInteractableKind::Egg:
			if (A == TEXT("pickup") || A == TEXT("document_take") || A == TEXT("egg_collect"))
			{
				return TargetZ < 80.f
					? MakeSpec(TEXT("/Game/Animations/Retargeted/Objects/PickUpObjectFloor"), 0.4f, 4.4f, 1.3f)
					: MakeSpec(TEXT("/Game/Animations/Retargeted/Objects/PickUpObjectTable"), 1.6f, 4.85f, 1.5f);
			}
			if (A == TEXT("put")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Objects/PutDownObjectTable"), 0.f, 1.2f, 1.0f);
			break;

		default:
			break;
		}

		return FHuntixAnimSpec();
	}

	FHuntixAnimSpec ForEmote(const FString& EmoteId)
	{
		if (EmoteId == TEXT("wave"))       return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/WaveHello"), 0.f, 5.9f, 1.1f);
		if (EmoteId == TEXT("stretch"))    return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/StretchMorning"), 0.f, 5.6f, 1.1f);
		if (EmoteId == TEXT("yawn"))       return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/YawnAndStretch"), 0.f, 4.5f, 1.1f);
		if (EmoteId == TEXT("sweep"))      return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/SweepFloor"), 0.4f, 9.3f, 1.3f);
		if (EmoteId == TEXT("getup_floor"))return MakeSpec(TEXT("/Game/Animations/Retargeted/Bed/GetUpFromFloor"), 0.f, 5.2f, 1.2f);
		if (EmoteId == TEXT("carry_box"))  return MakeSpec(TEXT("/Game/Animations/Retargeted/Objects/CarryBoxTwoHands"), 0.f, -1.f, 1.f, true);
		if (EmoteId == TEXT("carry_bags")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Objects/CarryGroceryBags"), 0.f, -1.f, 1.f, true);
		if (EmoteId == TEXT("nod_yes"))    return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/NodYes"), 0.f, -1.f, 1.0f);
		if (EmoteId == TEXT("nod_no"))     return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/ShakeHeadNo"), 0.f, -1.f, 1.0f);
		if (EmoteId == TEXT("bow"))        return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/BowGreeting"), 0.f, -1.f, 1.0f);
		if (EmoteId == TEXT("hug"))        return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/HugGreeting"), 0.f, -1.f, 1.0f);
		if (EmoteId == TEXT("handshake"))  return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/ShakeHands"), 0.f, -1.f, 1.0f);
		if (EmoteId == TEXT("present"))    return MakeSpec(TEXT("/Game/Animations/Retargeted/Emotes/PresentToAudience"), 0.f, -1.f, 1.0f);
		if (EmoteId == TEXT("jacket"))     return MakeSpec(TEXT("/Game/Animations/Retargeted/Household/PutOnJacket"), 0.0f, 4.5f, 1.0f);
		if (EmoteId == TEXT("whiteboard")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Computer/WriteOnWhiteboard"), 0.f, -1.f, 1.0f);
		if (EmoteId == TEXT("push_cart"))  return MakeSpec(TEXT("/Game/Animations/Retargeted/Objects/PushShoppingCart"), 0.f, -1.f, 1.0f, true);
		return FHuntixAnimSpec();
	}

	TMap<FString, FString> DefaultActionAnimations(EHuntixInteractableKind Kind)
	{
		TMap<FString, FString> Out;
		TArray<FString> Actions;
		switch (Kind)
		{
		case EHuntixInteractableKind::Door:     Actions = { TEXT("open"), TEXT("close"), TEXT("knock") }; break;
		case EHuntixInteractableKind::Window:   Actions = { TEXT("open"), TEXT("close") }; break;
		case EHuntixInteractableKind::Drawer:   Actions = { TEXT("open"), TEXT("close") }; break;
		case EHuntixInteractableKind::Wardrobe: Actions = { TEXT("open"), TEXT("close") }; break;
		case EHuntixInteractableKind::Safe:     Actions = { TEXT("open"), TEXT("close") }; break;
		case EHuntixInteractableKind::Fridge:   Actions = { TEXT("open"), TEXT("close"), TEXT("take_drink"), TEXT("consume") }; break;
		case EHuntixInteractableKind::Seat:     Actions = { TEXT("sit") }; break;
		case EHuntixInteractableKind::Bed:      Actions = { TEXT("sleep"), TEXT("rest") }; break;
		case EHuntixInteractableKind::TV:       Actions = { TEXT("tv_watch") }; break;
		case EHuntixInteractableKind::Computer: Actions = { TEXT("pc_use") }; break;
		case EHuntixInteractableKind::Phone:    Actions = { TEXT("phone_call"), TEXT("phone_messages"), TEXT("phone_photo") }; break;
		case EHuntixInteractableKind::Sink:     Actions = { TEXT("wash"), TEXT("wash_hands"), TEXT("brush_teeth") }; break;
		case EHuntixInteractableKind::Shower:   Actions = { TEXT("shower") }; break;
		case EHuntixInteractableKind::Mirror:   Actions = { TEXT("mirror_look"), TEXT("comb_hair"), TEXT("tie_shoes") }; break;
		case EHuntixInteractableKind::Pickup:   Actions = { TEXT("pickup"), TEXT("put") }; break;
		case EHuntixInteractableKind::Document: Actions = { TEXT("document_take") }; break;
		case EHuntixInteractableKind::Egg:      Actions = { TEXT("egg_collect") }; break;
		default: break;
		}

		for (const FString& Action : Actions)
		{
			const FHuntixAnimSpec Spec = ForAction(Kind, Action, 100.f);
			if (Spec.IsValid()) Out.Add(Action, Spec.Path);
		}
		return Out;
	}

	FString DefaultIdleAnimation(EHuntixInteractableKind Kind)
	{
		// Sedie/divani: posa rilassata con braccia vicine al corpo.
		// SitIdleUpright ha mostrato una posa a braccia divaricate su Remy.
		if (Kind == EHuntixInteractableKind::Seat || Kind == EHuntixInteractableKind::TV)
		{
			return TEXT("/Game/Animations/Retargeted/Sitting/SitIdleSlouched");
		}
		if (Kind == EHuntixInteractableKind::Computer)
		{
			return TEXT("/Game/Animations/Retargeted/Sitting/SitIdleUpright");
		}
		return FString();
	}

	UAnimSequence* LoadSequence(const FString& Path)
	{
		return LoadCachedSequence(Path);
	}
}

// ─────────────────────────────────────────────────────────────────────────────
// Componente
// ─────────────────────────────────────────────────────────────────────────────
UHuntixInteractionAnimComponent::UHuntixInteractionAnimComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UHuntixInteractionAnimComponent::SetSkeletalMesh(USkeletalMeshComponent* InMesh)
{
	Mesh = InMesh;
	if (Mesh != nullptr)
	{
		BaseMeshRelativeTransform = Mesh->GetRelativeTransform();
		bHasBaseMeshTransform = true;
	}
}

void UHuntixInteractionAnimComponent::ApplyPose(float Position)
{
	if (Mesh)
	{
		Mesh->SetPosition(Position);
		Mesh->RefreshBoneTransforms();
	}
}

bool UHuntixInteractionAnimComponent::PlayRange(UAnimSequence* Sequence, float StartTime,
	float EndTime, float InPlayRate, bool InLoop, bool InHoldAtEnd, bool InReverse, bool bAllowRootMotion)
{
	if (!Mesh || !Sequence) return false;

	const float ClipLength = Sequence->GetPlayLength();
	if (ClipLength <= 0.f) return false;

	CurrentSequence = Sequence;
	bLooping = InLoop;
	bHoldAtEnd = InHoldAtEnd;
	bReverse = InReverse;
	PlayRate = FMath::Max(0.05f, FMath::Abs(InPlayRate));
	Elapsed = 0.f;

	// Le clip Motifect hanno code statiche: si usano solo gli intervalli utili.
	RangeStart = FMath::Clamp(StartTime, 0.f, ClipLength - 0.001f);
	RangeEnd = EndTime < 0.f ? ClipLength - 0.001f : FMath::Clamp(EndTime, 0.f, ClipLength - 0.001f);
	if (RangeEnd <= RangeStart + 0.01f)
	{
		RangeStart = 0.f;
		RangeEnd = ClipLength - 0.001f;
	}

	// Ripristina transform base: una clip avviata "da zero" non deve ereditare
	// offset hips lasciati da uno switch precedente.
	if (bHasBaseMeshTransform)
	{
		Mesh->SetRelativeTransform(BaseMeshRelativeTransform);
	}

	Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	// I loop ritagliati devono ignorare le code statiche delle clip.
	Mesh->PlayAnimation(Sequence, false);
	Mesh->SetPlayRate(bReverse ? -PlayRate : PlayRate);
	Mesh->SetPosition(bReverse ? RangeEnd : RangeStart);
	Duration = (RangeEnd - RangeStart) / PlayRate;

	// Politica root motion esplicita per categoria.
	// Default interazioni: IgnoreRootMotion (movimento gestito da codice/capsula).
	// Solo clip esplicitamente marcate AllowRootMotion possono estrarre root motion.
	if (UAnimSingleNodeInstance* Single = Mesh->GetSingleNodeInstance())
	{
		Single->SetRootMotionMode(bAllowRootMotion
			? ERootMotionMode::RootMotionFromEverything
			: ERootMotionMode::IgnoreRootMotion);
	}

	bActive = true;
	bHolding = false;
	SetComponentTickEnabled(true);
	return true;
}

bool UHuntixInteractionAnimComponent::SwitchPreservingHips(UAnimSequence* Sequence,
	float StartTime, float EndTime, float InPlayRate, bool InLoop, bool InHoldAtEnd, bool InReverse, bool bAllowRootMotion)
{
	if (!Mesh || !Sequence) return false;

	// Cattura la posizione mondo delle anche PRIMA del reset: è la posa visiva
	// corrente da preservare (può includere un offset già applicato).
	Mesh->RefreshBoneTransforms();
	const FVector HipsBefore = Mesh->GetBoneLocation(HipsBoneName, EBoneSpaces::WorldSpace);

	// Ripristina il transform base della mesh prima di applicare un nuovo offset.
	// Questo evita accumulo progressivo di delta su switch consecutivi (idempotenza).
	if (bHasBaseMeshTransform)
	{
		Mesh->SetRelativeTransform(BaseMeshRelativeTransform);
		Mesh->RefreshBoneTransforms();
	}

	if (!PlayRange(Sequence, StartTime, EndTime, InPlayRate, InLoop, InHoldAtEnd, InReverse, bAllowRootMotion))
	{
		return false;
	}

	// La posa e' gia' quella di partenza della nuova clip: misuriamo dove
	// finirebbe il bacino e compensiamo il solo transform relativo della mesh.
	// Il risultato preserva la continuita' senza traslare la capsula.
	Mesh->RefreshBoneTransforms();
	const FVector HipsAfter = Mesh->GetBoneLocation(HipsBoneName, EBoneSpaces::WorldSpace);
	const FVector Delta = HipsBefore - HipsAfter;
	if (AActor* Owner = GetOwner())
	{
		if (!Delta.IsNearlyZero())
		{
			// Correggi il root offset sulla sola mesh: spostare l'Actor
			// trascinava anche capsula, collisioni e punto d'interazione.
			const FVector LocalDelta =
				Owner->GetActorTransform().InverseTransformVectorNoScale(Delta);
			const FVector BaseLoc = bHasBaseMeshTransform
				? BaseMeshRelativeTransform.GetLocation()
				: Mesh->GetRelativeLocation();
			Mesh->SetRelativeLocation(BaseLoc + LocalDelta);
			Mesh->RefreshBoneTransforms();
		}
	}
	return true;
}

void UHuntixInteractionAnimComponent::StopPlayback()
{
	bActive = false;
	bHolding = false;
	bLooping = false;
	Elapsed = 0.f;
	if (Mesh)
	{
		Mesh->SetPlayRate(0.f);
		if (bHasBaseMeshTransform)
		{
			Mesh->SetRelativeTransform(BaseMeshRelativeTransform);
			Mesh->RefreshBoneTransforms();
		}
	}
}

void UHuntixInteractionAnimComponent::ReleaseHold()
{
	if (bHolding && Mesh)
	{
		Mesh->SetPlayRate(0.f);
	}
	bHolding = false;
}

float UHuntixInteractionAnimComponent::GetClipPosition() const
{
	return Mesh ? Mesh->GetPosition() : 0.f;
}

float UHuntixInteractionAnimComponent::GetRemainingTime() const
{
	if (!bActive || bLooping) return 0.f;
	return FMath::Max(0.f, Duration - Elapsed);
}

void UHuntixInteractionAnimComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bActive || !Mesh || !CurrentSequence) return;

	Elapsed += DeltaTime * PlayRate;
	if (bLooping)
	{
		if (Elapsed < Duration) return;
		Elapsed = FMath::Fmod(Elapsed, Duration);
		const float Position = bReverse
			? RangeEnd - Elapsed * PlayRate
			: RangeStart + Elapsed * PlayRate;
		Mesh->PlayAnimation(CurrentSequence, false);
		Mesh->SetPlayRate(bReverse ? -PlayRate : PlayRate);
		ApplyPose(Position);
		return;
	}

	if (Elapsed >= Duration)
	{
		Finish();
	}
}

void UHuntixInteractionAnimComponent::Finish()
{
	bActive = false;
	if (Mesh)
	{
		Mesh->SetPlayRate(0.f);
		ApplyPose(bReverse ? RangeStart : RangeEnd);
		// Le animazioni transitorie tornano al transform base della mesh.
		// Le pose trattenute (seduta/sonno) conservano invece il root offset
		// fino alla successiva transizione di uscita.
		if (!bHoldAtEnd && bHasBaseMeshTransform)
		{
			Mesh->SetRelativeTransform(BaseMeshRelativeTransform);
			Mesh->RefreshBoneTransforms();
		}
	}
	bHolding = bHoldAtEnd;
	OnFinished.Broadcast();
}
