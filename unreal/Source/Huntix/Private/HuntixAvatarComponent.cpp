#include "HuntixAvatarComponent.h"

#include "HuntixAndroidBridge.h"

#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/SoftObjectPath.h"

namespace
{
	static const TCHAR* GSlotKeys[] = {
		TEXT("hair"), TEXT("beard"), TEXT("head_accessory"), TEXT("top"), TEXT("hoodie"), TEXT("jacket"),
		TEXT("pants"), TEXT("shoes"), TEXT("hat"), TEXT("glasses"), TEXT("accessory")
	};
	static const TCHAR* GSlotNames[] = {
		TEXT("Acconciatura"), TEXT("Barba"), TEXT("Accessorio testa"), TEXT("Maglietta"), TEXT("Felpa"), TEXT("Giacca"),
		TEXT("Pantaloni"), TEXT("Scarpe"), TEXT("Cappello"), TEXT("Occhiali"), TEXT("Accessorio")
	};
	static const TCHAR* GSlotFolders[] = {
		TEXT("Hair"), TEXT("Beard"), TEXT("HeadAccessory"), TEXT("Top"), TEXT("Hoodie"), TEXT("Jacket"),
		TEXT("Pants"), TEXT("Shoes"), TEXT("Hat"), TEXT("Glasses"), TEXT("Accessory")
	};

	static bool IsValidSlot(EHuntixAvatarSlot Slot)
	{
		return static_cast<uint8>(Slot) < static_cast<uint8>(EHuntixAvatarSlot::Count);
	}
}

UHuntixAvatarComponent::UHuntixAvatarComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UHuntixAvatarComponent::BeginPlay()
{
	Super::BeginPlay();
	// Se non inizializzato esplicitamente, prova a usare la mesh del Character.
	if (!LeaderMesh)
	{
		if (AActor* Owner = GetOwner())
		{
			if (USkeletalMeshComponent* Mesh = Owner->FindComponentByClass<USkeletalMeshComponent>())
			{
				Initialize(Mesh);
			}
		}
	}
	LoadOutfit();
}

void UHuntixAvatarComponent::Initialize(USkeletalMeshComponent* InLeaderMesh)
{
	LeaderMesh = InLeaderMesh;
	// Ricollega i componenti slot esistenti al leader (sicuro/idempotente).
	for (auto& Pair : SlotComponents)
	{
		USkeletalMeshComponent* Comp = Pair.Value;
		if (!Comp || !LeaderMesh) continue;
		Comp->SetLeaderPoseComponent(LeaderMesh);
		Comp->SetVisibility(Comp->GetSkeletalMeshAsset() != nullptr);
	}
}

void UHuntixAvatarComponent::EnsureSlotComponent(EHuntixAvatarSlot Slot)
{
	if (!IsValidSlot(Slot) || !GetOwner()) return;
	const uint8 Key = static_cast<uint8>(Slot);
	if (TObjectPtr<USkeletalMeshComponent>* Existing = SlotComponents.Find(Key))
	{
		if (*Existing) return;
	}

	const FName Name(*FString::Printf(TEXT("AvatarSlot_%s"), GSlotKeys[Key]));
	USkeletalMeshComponent* Comp = NewObject<USkeletalMeshComponent>(GetOwner(), Name);
	if (!Comp) return;
	Comp->SetupAttachment(LeaderMesh ? LeaderMesh.Get() : GetOwner()->GetRootComponent());
	Comp->SetRelativeTransform(FTransform::Identity);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetGenerateOverlapEvents(false);
	Comp->CastShadow = true;
	Comp->bCastDynamicShadow = true;
	Comp->bCastStaticShadow = false;
	// Prestazioni mobile: niente fisica su capi, solo skinning.
	Comp->SetEnableGravity(false);
	Comp->SetSimulatePhysics(false);
	Comp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Comp->RegisterComponent();
	if (LeaderMesh)
	{
		Comp->SetLeaderPoseComponent(LeaderMesh);
	}
	Comp->SetVisibility(false);
	SlotComponents.Add(Key, Comp);
}

USkeletalMeshComponent* UHuntixAvatarComponent::GetSlotComponent(EHuntixAvatarSlot Slot) const
{
	if (!IsValidSlot(Slot)) return nullptr;
	const uint8 Key = static_cast<uint8>(Slot);
	if (const TObjectPtr<USkeletalMeshComponent>* Found = SlotComponents.Find(Key))
	{
		return Found->Get();
	}
	return nullptr;
}

void UHuntixAvatarComponent::SetSlotMesh(EHuntixAvatarSlot Slot, const FString& MeshPath)
{
	if (!IsValidSlot(Slot)) return;
	EnsureSlotComponent(Slot);
	FHuntixAvatarSlotState& State = SlotStates.FindOrAdd(static_cast<uint8>(Slot));
	State.MeshPath = MeshPath;
	ApplySlotState(Slot);
}

void UHuntixAvatarComponent::ClearSlot(EHuntixAvatarSlot Slot)
{
	if (!IsValidSlot(Slot)) return;
	FHuntixAvatarSlotState& State = SlotStates.FindOrAdd(static_cast<uint8>(Slot));
	State.MeshPath.Reset();
	ApplySlotState(Slot);
}

void UHuntixAvatarComponent::SetSlotTint(EHuntixAvatarSlot Slot, FLinearColor Tint)
{
	if (!IsValidSlot(Slot)) return;
	FHuntixAvatarSlotState& State = SlotStates.FindOrAdd(static_cast<uint8>(Slot));
	State.Tint = Tint;
	State.bHasTint = true;
	ApplySlotState(Slot);
}

void UHuntixAvatarComponent::ClearSlotTint(EHuntixAvatarSlot Slot)
{
	if (!IsValidSlot(Slot)) return;
	FHuntixAvatarSlotState& State = SlotStates.FindOrAdd(static_cast<uint8>(Slot));
	State.bHasTint = false;
	State.Tint = FLinearColor::White;
	ApplySlotState(Slot);
}

FString UHuntixAvatarComponent::GetSlotMesh(EHuntixAvatarSlot Slot) const
{
	if (!IsValidSlot(Slot)) return FString();
	if (const FHuntixAvatarSlotState* State = SlotStates.Find(static_cast<uint8>(Slot)))
	{
		return State->MeshPath;
	}
	return FString();
}

bool UHuntixAvatarComponent::GetSlotTint(EHuntixAvatarSlot Slot, FLinearColor& OutTint) const
{
	if (!IsValidSlot(Slot)) return false;
	if (const FHuntixAvatarSlotState* State = SlotStates.Find(static_cast<uint8>(Slot)))
	{
		if (State->bHasTint) { OutTint = State->Tint; return true; }
	}
	return false;
}

void UHuntixAvatarComponent::ApplySlotState(EHuntixAvatarSlot Slot)
{
	if (!IsValidSlot(Slot)) return;
	USkeletalMeshComponent* Comp = GetSlotComponent(Slot);
	if (!Comp)
	{
		EnsureSlotComponent(Slot);
		Comp = GetSlotComponent(Slot);
	}
	if (!Comp) return;

	const FHuntixAvatarSlotState* State = SlotStates.Find(static_cast<uint8>(Slot));
	const FString Path = State ? State->MeshPath : FString();
	if (Path.IsEmpty())
	{
		Comp->SetSkeletalMesh(nullptr);
		Comp->SetLeaderPoseComponent(LeaderMesh.Get());
		Comp->SetVisibility(false);
		return;
	}

	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *Path);
	if (!Mesh)
	{
		// Prova anche come SoftObjectPath completo.
		Mesh = Cast<USkeletalMesh>(FSoftObjectPath(Path).TryLoad());
	}
	if (!Mesh)
	{
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[Avatar] slot=%s mesh NON trovata: %s"), GSlotKeys[static_cast<uint8>(Slot)], *Path));
		Comp->SetSkeletalMesh(nullptr);
		Comp->SetVisibility(false);
		return;
	}

	Comp->SetSkeletalMesh(Mesh);
	Comp->SetLeaderPoseComponent(LeaderMesh.Get());
	Comp->SetVisibility(true);
	ApplyTintToComponent(Comp, State ? *State : FHuntixAvatarSlotState());
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[Avatar] slot=%s mesh=%s tint=%d"), GSlotKeys[static_cast<uint8>(Slot)], *Path, (State && State->bHasTint) ? 1 : 0));
}

void UHuntixAvatarComponent::ApplyTintToComponent(USkeletalMeshComponent* Comp, const FHuntixAvatarSlotState& State)
{
	if (!Comp || !State.bHasTint) return;
	const int32 MatCount = Comp->GetNumMaterials();
	for (int32 i = 0; i < MatCount; ++i)
	{
		UMaterialInterface* Mat = Comp->GetMaterial(i);
		if (!Mat) continue;
		UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Mat);
		if (!MID)
		{
			MID = UMaterialInstanceDynamic::Create(Mat, this);
			if (MID) Comp->SetMaterial(i, MID);
		}
		if (!MID) continue;
		// Nomi parametro comuni; ignorati silenziosamente se assenti.
		MID->SetVectorParameterValue(TEXT("Tint"), State.Tint);
		MID->SetVectorParameterValue(TEXT("BaseColor"), State.Tint);
		MID->SetVectorParameterValue(TEXT("Color"), State.Tint);
	}
}

void UHuntixAvatarComponent::ApplyOutfit(const FHuntixAvatarOutfit& Outfit)
{
	// Pulisci slot non presenti.
	for (uint8 i = 0; i < static_cast<uint8>(EHuntixAvatarSlot::Count); ++i)
	{
		const FString Key = SlotKey(static_cast<EHuntixAvatarSlot>(i));
		if (!Outfit.Slots.Contains(Key))
		{
			ClearSlot(static_cast<EHuntixAvatarSlot>(i));
		}
	}
	for (const auto& Pair : Outfit.Slots)
	{
		EHuntixAvatarSlot Slot;
		if (!SlotFromKey(Pair.Key, Slot)) continue;
		SlotStates.FindOrAdd(static_cast<uint8>(Slot)) = Pair.Value;
		EnsureSlotComponent(Slot);
		ApplySlotState(Slot);
	}
}

FHuntixAvatarOutfit UHuntixAvatarComponent::GetCurrentOutfit() const
{
	FHuntixAvatarOutfit Outfit;
	for (const auto& Pair : SlotStates)
	{
		const uint8 SlotIdx = Pair.Key;
		if (SlotIdx >= static_cast<uint8>(EHuntixAvatarSlot::Count)) continue;
		Outfit.Slots.Add(SlotKey(static_cast<EHuntixAvatarSlot>(SlotIdx)), Pair.Value);
	}
	return Outfit;
}

FString UHuntixAvatarComponent::OutfitFilePath()
{
	return FPaths::ProjectSavedDir() / TEXT("Avatar") / TEXT("outfit.json");
}

bool UHuntixAvatarComponent::SaveOutfit() const
{
	const FHuntixAvatarOutfit Outfit = GetCurrentOutfit();
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("presetId"), Outfit.PresetId);
	TSharedRef<FJsonObject> SlotsObj = MakeShared<FJsonObject>();
	for (const auto& Pair : Outfit.Slots)
	{
		TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
		S->SetStringField(TEXT("meshPath"), Pair.Value.MeshPath);
		S->SetBoolField(TEXT("hasTint"), Pair.Value.bHasTint);
		TArray<TSharedPtr<FJsonValue>> C;
		C.Add(MakeShared<FJsonValueNumber>(Pair.Value.Tint.R));
		C.Add(MakeShared<FJsonValueNumber>(Pair.Value.Tint.G));
		C.Add(MakeShared<FJsonValueNumber>(Pair.Value.Tint.B));
		C.Add(MakeShared<FJsonValueNumber>(Pair.Value.Tint.A));
		S->SetArrayField(TEXT("tint"), C);
		SlotsObj->SetObjectField(Pair.Key, S);
	}
	Root->SetObjectField(TEXT("slots"), SlotsObj);

	FString Out;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, Writer);
	const FString Path = OutfitFilePath();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	const bool bOk = FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Avatar] SaveOutfit %s path=%s"), bOk ? TEXT("OK") : TEXT("FAIL"), *Path));
	return bOk;
}

bool UHuntixAvatarComponent::LoadOutfit()
{
	const FString Path = OutfitFilePath();
	FString In;
	if (!FFileHelper::LoadFileToString(In, *Path)) return false;
	TSharedPtr<FJsonObject> Root;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(In);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return false;

	FHuntixAvatarOutfit Outfit;
	Outfit.PresetId = Root->GetStringField(TEXT("presetId"));
	const TSharedPtr<FJsonObject>* SlotsObj = nullptr;
	if (Root->TryGetObjectField(TEXT("slots"), SlotsObj) && SlotsObj && (*SlotsObj).IsValid())
	{
		for (const auto& Pair : (*SlotsObj)->Values)
		{
			const TSharedPtr<FJsonObject>* S = nullptr;
			if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(S) || !S || !(*S).IsValid()) continue;
			FHuntixAvatarSlotState St;
			St.MeshPath = (*S)->GetStringField(TEXT("meshPath"));
			St.bHasTint = (*S)->GetBoolField(TEXT("hasTint"));
			const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
			if ((*S)->TryGetArrayField(TEXT("tint"), C) && C && C->Num() >= 3)
			{
				St.Tint.R = (*C)[0]->AsNumber();
				St.Tint.G = (*C)[1]->AsNumber();
				St.Tint.B = (*C)[2]->AsNumber();
				St.Tint.A = C->Num() > 3 ? (*C)[3]->AsNumber() : 1.f;
			}
			Outfit.Slots.Add(Pair.Key, St);
		}
	}
	ApplyOutfit(Outfit);
	FHuntixAndroidBridge::Diag(FString::Printf(TEXT("[Avatar] LoadOutfit OK path=%s slots=%d"), *Path, Outfit.Slots.Num()));
	return true;
}

TArray<FString> UHuntixAvatarComponent::ListAvailableMeshes(EHuntixAvatarSlot Slot) const
{
	TArray<FString> Out;
	if (!IsValidSlot(Slot)) return Out;
	// Scan cartella modular (se esiste nel packaging, i file pak non sono enumerabili
	// qui; questo è utile in editor/dev e come convenzione di naming).
	const FString Dir = FPaths::ProjectContentDir() / TEXT("Huntix/Characters/Remy/Modular") / GSlotFolders[static_cast<uint8>(Slot)];
	IFileManager::Get().FindFilesRecursive(Out, *Dir, TEXT("*.uasset"), true, false, false);
	// Normalizza in path /Game/...
	for (FString& P : Out)
	{
		FPaths::MakeStandardFilename(P);
		int32 Idx;
		if (P.FindLastChar('/', Idx)) { P = P.LeftChop(7); /* strip .uasset */ }
	}
	return Out;
}

FString UHuntixAvatarComponent::SlotKey(EHuntixAvatarSlot Slot)
{
	if (!IsValidSlot(Slot)) return TEXT("unknown");
	return GSlotKeys[static_cast<uint8>(Slot)];
}

bool UHuntixAvatarComponent::SlotFromKey(const FString& Key, EHuntixAvatarSlot& OutSlot)
{
	for (uint8 i = 0; i < static_cast<uint8>(EHuntixAvatarSlot::Count); ++i)
	{
		if (Key.Equals(GSlotKeys[i], ESearchCase::IgnoreCase))
		{
			OutSlot = static_cast<EHuntixAvatarSlot>(i);
			return true;
		}
	}
	return false;
}

FString UHuntixAvatarComponent::SlotDisplayName(EHuntixAvatarSlot Slot)
{
	if (!IsValidSlot(Slot)) return TEXT("?");
	return GSlotNames[static_cast<uint8>(Slot)];
}

FString UHuntixAvatarComponent::SlotFolder(EHuntixAvatarSlot Slot)
{
	if (!IsValidSlot(Slot)) return TEXT("Unknown");
	return GSlotFolders[static_cast<uint8>(Slot)];
}
