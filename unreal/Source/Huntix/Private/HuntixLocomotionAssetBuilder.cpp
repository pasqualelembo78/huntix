#include "HuntixLocomotionAssetBuilder.h"

#if WITH_EDITOR

#include "Animation/AnimBlueprint.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "EditorAssetLibrary.h"
#include "AnimGraphNode_AssetPlayerBase.h"
#include "AnimGraphNode_Base.h"
#include "EdGraph/EdGraph.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "UObject/UnrealType.h"

namespace
{
	template<typename T>
	T* FindAsset(const TCHAR* Path)
	{
		return LoadObject<T>(nullptr, Path);
	}

	/** Accesso via reflection a campi protected di UBlendSpace (BlendParameters, AxisToScaleAnimation). */
	void ConfigureBlendSpaceParameter(UBlendSpace* BS)
	{
		if (FProperty* ParamProp = FindFProperty<FProperty>(UBlendSpace::StaticClass(), TEXT("BlendParameters")))
		{
			FBlendParameter* Params = ParamProp->ContainerPtrToValuePtr<FBlendParameter>(BS);
			if (Params)
			{
				Params[0].DisplayName = TEXT("Speed");
				Params[0].Min = 0.f;
				Params[0].Max = 520.f;
				Params[0].GridNum = 3;
				Params[1].DisplayName = TEXT("None");
				Params[1].Min = 0.f;
				Params[1].Max = 0.f;
				Params[1].GridNum = 1;
			}
		}
		if (FProperty* AxisProp = FindFProperty<FProperty>(UBlendSpace::StaticClass(), TEXT("AxisToScaleAnimation")))
		{
			// BSA_X: la velocita' di riproduzione si scala con la speed campionata
			// (riduce lo scivolamento dei piedi alle velocita' intermedie).
			TEnumAsByte<EBlendSpaceAxis>* Axis = AxisProp->ContainerPtrToValuePtr<TEnumAsByte<EBlendSpaceAxis>>(BS);
			if (Axis) *Axis = BSA_X;
		}
		BS->bLoop = true;
	}
}

bool UHuntixLocomotionAssetBuilder::BuildRemyLocomotionAssets(FString& OutReport)
{
	OutReport.Empty();
	const TCHAR* RemyDir = TEXT("/Game/Huntix/Characters/Remy/Animations");
	const TCHAR* SrcAnimDir = TEXT("/Game/Huntix/Characters/Remy/Animations");
	const TCHAR* MannequinDir = TEXT("/Game/Mannequin/Animations");

	USkeleton* RemySkeleton = FindAsset<USkeleton>(TEXT("/Game/Huntix/Characters/Remy/Remy_Skeleton.Remy_Skeleton"));
	USkeletalMesh* RemyMesh = FindAsset<USkeletalMesh>(TEXT("/Game/Huntix/Characters/Remy/Remy.Remy"));
	UAnimSequence* Idle = FindAsset<UAnimSequence>(TEXT("/Game/Huntix/Characters/Remy/Animations/Idle_mixamo_com.Idle_mixamo_com"));
	UAnimSequence* Walk = FindAsset<UAnimSequence>(TEXT("/Game/Huntix/Characters/Remy/Animations/Walk_mixamo_com.Walk_mixamo_com"));
	UAnimSequence* Run = FindAsset<UAnimSequence>(TEXT("/Game/Huntix/Characters/Remy/Animations/Run_mixamo_com.Run_mixamo_com"));
	UAnimSequence* Jump = FindAsset<UAnimSequence>(TEXT("/Game/Huntix/Characters/Remy/Animations/Jump_mixamo_com.Jump_mixamo_com"));
	UAnimBlueprint* SrcBP = FindAsset<UAnimBlueprint>(TEXT("/Game/Mannequin/Animations/ThirdPerson_AnimBP.ThirdPerson_AnimBP"));
	UBlendSpace1D* SrcBS = FindAsset<UBlendSpace1D>(TEXT("/Game/Mannequin/Animations/ThirdPerson_WalkRun_1D.ThirdPerson_WalkRun_1D"));

	if (!RemySkeleton || !RemyMesh || !Idle || !Walk || !Run || !Jump || !SrcBP || !SrcBS)
	{
		OutReport = FString::Printf(
			TEXT("Asset mancanti: skel=%d mesh=%d idle=%d walk=%d run=%d jump=%d srcBP=%d srcBS=%d"),
			RemySkeleton != nullptr, RemyMesh != nullptr, Idle != nullptr, Walk != nullptr,
			Run != nullptr, Jump != nullptr, SrcBP != nullptr, SrcBS != nullptr);
		return false;
	}

	// ── 1. BlendSpace1D su scheletro Remy ──────────────────────────────────
	const FString BSDest = FString::Printf(TEXT("%s/Remy_Locomotion_1D"), RemyDir);
	UBlendSpace1D* DestBS = Cast<UBlendSpace1D>(UEditorAssetLibrary::LoadAsset(BSDest));
	if (!DestBS)
	{
		if (!UEditorAssetLibrary::DuplicateAsset(
			TEXT("/Game/Mannequin/Animations/ThirdPerson_WalkRun_1D"), BSDest))
		{
			OutReport = TEXT("Duplicazione BlendSpace fallita");
			return false;
		}
		DestBS = Cast<UBlendSpace1D>(UEditorAssetLibrary::LoadAsset(BSDest));
	}
	if (!DestBS)
	{
		OutReport = TEXT("Caricamento BlendSpace duplicato fallito");
		return false;
	}

	DestBS->Modify();
	DestBS->SetSkeleton(RemySkeleton);
	ConfigureBlendSpaceParameter(DestBS);
	while (DestBS->GetNumberOfBlendSamples() > 0)
	{
		DestBS->DeleteSample(0);
	}
	// Speed in cm/s, coerente con MaxWalkSpeed (190) e Sprint (520).
	DestBS->AddSample(Idle, FVector(0.f, 0.f, 0.f));
	DestBS->AddSample(Walk, FVector(190.f, 0.f, 0.f));
	DestBS->AddSample(Run, FVector(520.f, 0.f, 0.f));
	DestBS->ValidateSampleData();
	DestBS->ResampleData();
	UEditorAssetLibrary::SaveLoadedAsset(DestBS, false);

	// ── 2. AnimBP duplicato e rilinkato su Remy ────────────────────────────
	const FString BPDest = FString::Printf(TEXT("%s/Remy_Locomotion_AnimBP"), RemyDir);
	UAnimBlueprint* DestBP = Cast<UAnimBlueprint>(UEditorAssetLibrary::LoadAsset(BPDest));
	if (!DestBP)
	{
		if (!UEditorAssetLibrary::DuplicateAsset(
			TEXT("/Game/Mannequin/Animations/ThirdPerson_AnimBP"), BPDest))
		{
			OutReport = TEXT("Duplicazione AnimBP fallita");
			return false;
		}
		DestBP = Cast<UAnimBlueprint>(UEditorAssetLibrary::LoadAsset(BPDest));
	}
	if (!DestBP)
	{
		OutReport = TEXT("Caricamento AnimBP duplicato fallito");
		return false;
	}

	DestBP->Modify();
	DestBP->TargetSkeleton = RemySkeleton;

	// Mappa asset sorgente (Mannequin) -> asset Remy.
	TMap<UAnimationAsset*, UAnimationAsset*> Replacements;
	Replacements.Add(SrcBS, DestBS);
	Replacements.Add(FindAsset<UAnimationAsset>(TEXT("/Game/Mannequin/Animations/ThirdPersonIdle.ThirdPersonIdle")), Idle);
	Replacements.Add(FindAsset<UAnimationAsset>(TEXT("/Game/Mannequin/Animations/ThirdPersonWalk.ThirdPersonWalk")), Walk);
	Replacements.Add(FindAsset<UAnimationAsset>(TEXT("/Game/Mannequin/Animations/ThirdPersonRun.ThirdPersonRun")), Run);
	Replacements.Add(FindAsset<UAnimationAsset>(TEXT("/Game/Mannequin/Animations/ThirdPersonJump_Start.ThirdPersonJump_Start")), Jump);
	Replacements.Add(FindAsset<UAnimationAsset>(TEXT("/Game/Mannequin/Animations/ThirdPersonJump_Loop.ThirdPersonJump_Loop")), Jump);
	Replacements.Add(FindAsset<UAnimationAsset>(TEXT("/Game/Mannequin/Animations/ThirdPersonJump_End.ThirdPersonJump_End")), Jump);

	int32 Replaced = 0;
	TArray<UEdGraph*> Graphs;
	DestBP->GetAllGraphs(Graphs);
	for (UEdGraph* Graph : Graphs)
	{
		if (!Graph) continue;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			UAnimGraphNode_AssetPlayerBase* Player = Cast<UAnimGraphNode_AssetPlayerBase>(Node);
			if (!Player) continue;
			UAnimationAsset* Current = Player->GetAnimationAsset();
			if (UAnimationAsset** NewAsset = Replacements.Find(Current))
			{
				if (*NewAsset)
				{
					Player->SetAnimationAsset(*NewAsset);
					++Replaced;
				}
			}
		}
	}

	FKismetEditorUtilities::CompileBlueprint(DestBP);
	UEditorAssetLibrary::SaveLoadedAsset(DestBP, false);

	OutReport = FString::Printf(TEXT("OK: BlendSpace=%s (3 sample 0/190/520), AnimBP=%s (target=Remy_Skeleton, node sostituiti=%d)"),
		*BSDest, *BPDest, Replaced);
	return Replaced > 0;
}

#endif // WITH_EDITOR
