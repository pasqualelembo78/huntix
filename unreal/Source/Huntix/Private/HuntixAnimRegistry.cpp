#include "HuntixAnimRegistry.h"

#include "Animation/AnimSequence.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	struct FRoleEntry
	{
		FString AssetPath;
		FString Rig;
		FString DerivedFrom;
		int32 StartFrame = INDEX_NONE;
		int32 EndFrame = INDEX_NONE;
		float PlayRate = 1.f;
	};

	struct FRegistryState
	{
		TMap<FName, FRoleEntry> Roles;
		TMap<FName, FName> Aliases;
		bool bLoaded = false;
	};

	FRegistryState GState;

	FString RegistryFilePath()
	{
		// In editor e' dentro Content; nei cook e' staged come NonUFS sotto Content
		// (vedi +DirectoriesToAlwaysStageAsNonUFS in Config/DefaultGame.ini).
		return FPaths::ProjectContentDir() / TEXT("Huntix/Characters/Remy/Animations/anim_registry.json");
	}

	FString NormalizeAssetPath(const FString& In)
	{
		int32 DotIdx = INDEX_NONE;
		if (In.FindChar(TEXT('.'), DotIdx))
		{
			return In.Left(DotIdx);
		}
		return In;
	}

	FString FullObjectPath(const FString& PackagePath)
	{
		const FString Normalized = NormalizeAssetPath(PackagePath);
		const FString Name = FPaths::GetBaseFilename(Normalized);
		return Normalized.IsEmpty() || Name.IsEmpty() ? Normalized : (Normalized + TEXT(".") + Name);
	}
}

void UHuntixAnimRegistry::EnsureLoaded()
{
	if (!GState.bLoaded)
	{
		Reload();
	}
}

bool UHuntixAnimRegistry::Reload()
{
	GState.Roles.Reset();
	GState.Aliases.Reset();
	GState.bLoaded = true;

	const FString Path = RegistryFilePath();
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path) || Json.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[HuntixAnimRegistry] impossibile leggere %s"), *Path);
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[HuntixAnimRegistry] JSON non valido: %s"), *Path);
		return false;
	}

	const TSharedPtr<FJsonObject>* RolesObj = nullptr;
	if (Root->TryGetObjectField(TEXT("roles"), RolesObj) && RolesObj && RolesObj->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*RolesObj)->Values)
		{
			const TSharedPtr<FJsonObject>* RoleObj = nullptr;
			if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(RoleObj) || !RoleObj || !RoleObj->IsValid())
			{
				continue;
			}
			FRoleEntry Entry;
			(*RoleObj)->TryGetStringField(TEXT("asset"), Entry.AssetPath);
			(*RoleObj)->TryGetStringField(TEXT("rig"), Entry.Rig);
			(*RoleObj)->TryGetStringField(TEXT("derived_from"), Entry.DerivedFrom);
			double Rate = 1.0;
			if ((*RoleObj)->TryGetNumberField(TEXT("play_rate"), Rate) && Rate > 0.0)
			{
				Entry.PlayRate = static_cast<float>(Rate);
			}
			const TArray<TSharedPtr<FJsonValue>>* Range = nullptr;
			if ((*RoleObj)->TryGetArrayField(TEXT("frame_range"), Range) && Range && Range->Num() == 2)
			{
				Entry.StartFrame = static_cast<int32>((*Range)[0]->AsNumber());
				Entry.EndFrame = static_cast<int32>((*Range)[1]->AsNumber());
			}
			if (!Entry.AssetPath.IsEmpty())
			{
				GState.Roles.Add(FName(*Pair.Key), Entry);
			}
		}
	}

	const TSharedPtr<FJsonObject>* AliasesObj = nullptr;
	if (Root->TryGetObjectField(TEXT("runtime_roles"), AliasesObj) && AliasesObj && AliasesObj->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*AliasesObj)->Values)
		{
			FString Target;
			if (Pair.Value.IsValid() && Pair.Value->TryGetString(Target) && !Target.IsEmpty())
			{
				GState.Aliases.Add(FName(*Pair.Key), FName(*Target));
			}
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[HuntixAnimRegistry] caricati %d ruoli, %d alias da %s"),
		GState.Roles.Num(), GState.Aliases.Num(), *Path);
	return GState.Roles.Num() > 0;
}

FName UHuntixAnimRegistry::ResolveRole(FName LogicalRole)
{
	EnsureLoaded();
	if (LogicalRole.IsNone())
	{
		return NAME_None;
	}
	if (GState.Roles.Contains(LogicalRole))
	{
		return LogicalRole;
	}
	const FName* Alias = GState.Aliases.Find(LogicalRole);
	if (Alias && GState.Roles.Contains(*Alias))
	{
		return *Alias;
	}
	return NAME_None;
}

FString UHuntixAnimRegistry::GetRoleAssetPath(FName LogicalRole)
{
	const FName Resolved = ResolveRole(LogicalRole);
	if (Resolved.IsNone())
	{
		return FString();
	}
	const FRoleEntry* Entry = GState.Roles.Find(Resolved);
	return Entry ? Entry->AssetPath : FString();
}

UAnimSequence* UHuntixAnimRegistry::GetRoleSequence(FName LogicalRole)
{
	const FString Path = GetRoleAssetPath(LogicalRole);
	if (Path.IsEmpty())
	{
		return nullptr;
	}
	UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *FullObjectPath(Path));
	if (!Seq)
	{
		Seq = LoadObject<UAnimSequence>(nullptr, *Path);
	}
	if (!Seq)
	{
		UE_LOG(LogTemp, Warning, TEXT("[HuntixAnimRegistry] asset mancante per %s: %s"),
			*LogicalRole.ToString(), *Path);
	}
	return Seq;
}

bool UHuntixAnimRegistry::GetRoleFrameRange(FName LogicalRole, int32& OutStartFrame, int32& OutEndFrame)
{
	OutStartFrame = INDEX_NONE;
	OutEndFrame = INDEX_NONE;
	const FName Resolved = ResolveRole(LogicalRole);
	if (Resolved.IsNone())
	{
		return false;
	}
	const FRoleEntry* Entry = GState.Roles.Find(Resolved);
	if (!Entry || Entry->StartFrame == INDEX_NONE || Entry->EndFrame == INDEX_NONE)
	{
		return false;
	}
	OutStartFrame = Entry->StartFrame;
	OutEndFrame = Entry->EndFrame;
	return true;
}

float UHuntixAnimRegistry::GetRolePlayRate(FName LogicalRole)
{
	const FName Resolved = ResolveRole(LogicalRole);
	if (Resolved.IsNone())
	{
		return 1.f;
	}
	const FRoleEntry* Entry = GState.Roles.Find(Resolved);
	return Entry ? Entry->PlayRate : 1.f;
}

TArray<FName> UHuntixAnimRegistry::GetKnownRoles()
{
	EnsureLoaded();
	TArray<FName> Out;
	GState.Roles.GetKeys(Out);
	return Out;
}
