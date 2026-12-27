#include "HuntixLocomotionAssetBuilder.h"

#if WITH_EDITOR

#include "Animation/AnimBlueprint.h"
#include "Animation/AnimData/AnimDataModel.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "AnimGraphNode_AssetPlayerBase.h"
#include "AnimGraphNode_Base.h"
#include "AssetToolsModule.h"
#include "EdGraph/EdGraph.h"
#include "EditorAssetLibrary.h"
#include "Factories/BlendSpaceFactoryNew.h"
#include "Factories/AnimSequenceFactory.h"
#include "IAssetTools.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "UObject/UnrealType.h"
#include "AnimPose.h"
#include "Retargeter/IKRetargeter.h"
#include "Retargeter/IKRetargetProcessor.h"

namespace
{
	template<typename T>
	T* FindAsset(const TCHAR* Path)
	{
		return LoadObject<T>(nullptr, Path);
	}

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
			TEnumAsByte<EBlendSpaceAxis>* Axis = AxisProp->ContainerPtrToValuePtr<TEnumAsByte<EBlendSpaceAxis>>(BS);
			if (Axis) *Axis = BSA_X;
		}
		BS->bLoop = true;
	}

	void ConfigureBlendSpace2DParameter(UBlendSpace* BS)
	{
		if (FProperty* ParamProp = FindFProperty<FProperty>(UBlendSpace::StaticClass(), TEXT("BlendParameters")))
		{
			FBlendParameter* Params = ParamProp->ContainerPtrToValuePtr<FBlendParameter>(BS);
			if (Params)
			{
				Params[0].DisplayName = TEXT("Strafe");
				Params[0].Min = -520.f;
				Params[0].Max = 520.f;
				Params[0].GridNum = 5;
				Params[1].DisplayName = TEXT("Forward");
				Params[1].Min = -520.f;
				Params[1].Max = 520.f;
				Params[1].GridNum = 5;
				Params[2].DisplayName = TEXT("None");
				Params[2].Min = 0.f;
				Params[2].Max = 0.f;
				Params[2].GridNum = 1;
			}
		}
		if (FProperty* AxisProp = FindFProperty<FProperty>(UBlendSpace::StaticClass(), TEXT("AxisToScaleAnimation")))
		{
			TEnumAsByte<EBlendSpaceAxis>* Axis = AxisProp->ContainerPtrToValuePtr<TEnumAsByte<EBlendSpaceAxis>>(BS);
			if (Axis) *Axis = BSA_None;
		}
		BS->bLoop = true;
	}

	FTransform YawAroundPivot(const FTransform& In, const FQuat& YawRot, const FVector& Pivot)
	{
		FTransform Out = In;
		Out.SetLocation(Pivot + YawRot.RotateVector(In.GetLocation() - Pivot));
		Out.SetRotation(YawRot * In.GetRotation());
		return Out;
	}

	bool BakeInPlaceAndCloseLoop(UAnimSequence* Seq, float& OutNativeSpeed, bool bCloseLoop = true, bool bHorizontalOnly = false, int32 InTailFrames = 4)
	{
		if (!Seq)
		{
			return false;
		}

		IAnimationDataModel* Model = Seq->GetDataModel();
		if (!Model)
		{
			return false;
		}

		TArray<FName> Tracks;
		Model->GetBoneTrackNames(Tracks);
		TArray<FTransform> Hips;
		Model->GetBoneTrackTransforms(TEXT("Hips"), Hips);
		const int32 NumFrames = Hips.Num();
		if (NumFrames < 3 || Hips[0].GetScale3D().IsNearlyZero())
		{
			return false;
		}

		const FVector Origin = Hips[0].GetLocation();
		const FVector Drift = Hips[NumFrames - 1].GetLocation() - Origin;
		const float Length = Seq->GetPlayLength();
		OutNativeSpeed = Length > 0.f ? Drift.Size() / Length : 0.f;

		const int32 TailFrames = bCloseLoop ? FMath::Clamp(InTailFrames, 1, NumFrames / 4) : 0;
		const int32 TailStart = NumFrames - TailFrames;
		TScriptInterface<IAnimationDataController> Controller = Model->GetController();
		if (!Controller)
		{
			return false;
		}

		Controller->OpenBracket(FText::FromString(FString::Printf(TEXT("In-place + loop %s"), *Seq->GetName())), false);
		bool bAllOk = true;
		for (const FName& Track : Tracks)
		{
			TArray<FTransform> Keys;
			Model->GetBoneTrackTransforms(Track, Keys);
			if (Keys.Num() != NumFrames)
			{
				bAllOk = false;
				continue;
			}

			TArray<FVector3f> Pos;
			TArray<FQuat4f> Rot;
			TArray<FVector3f> Scale;
			Pos.Reserve(NumFrames);
			Rot.Reserve(NumFrames);
			Scale.Reserve(NumFrames);
			const FTransform& First = Keys[0];

			for (int32 i = 0; i < NumFrames; ++i)
			{
				FTransform T = Keys[i];
				if (Track == FName(TEXT("Hips")))
				{
					FVector Delta = Hips[i].GetLocation() - Origin;
					if (bHorizontalOnly)
					{
						Delta.Z = 0.f; // conserva l'arco verticale del salto
					}
					T.SetLocation(T.GetLocation() - Delta);
				}
				if (i >= TailStart && TailFrames > 0)
				{
					const float Raw = float(i - TailStart + 1) / float(TailFrames);
					const float Alpha = FMath::SmoothStep(0.f, 1.f, Raw);
					T.SetLocation(FMath::Lerp(T.GetLocation(), First.GetLocation(), Alpha));
					T.SetRotation(FQuat::Slerp(T.GetRotation(), First.GetRotation(), Alpha));
				}
				Pos.Add(FVector3f(T.GetLocation()));
				Rot.Add(FQuat4f(T.GetRotation()));
				Scale.Add(FVector3f(T.GetScale3D()));
			}

			if (!Controller->SetBoneTrackKeys(Track, Pos, Rot, Scale, false))
			{
				bAllOk = false;
			}
		}
		Controller->CloseBracket(false);
		if (bAllOk)
		{
			Seq->Modify();
			Seq->bEnableRootMotion = false;
			UEditorAssetLibrary::SaveLoadedAsset(Seq, false);
		}
		return bAllOk;
	}


	bool BuildDirectionalSequence(const TCHAR* DestPath, UAnimSequence* Src, float YawDeg)
	{
		UAnimSequence* Dest = Cast<UAnimSequence>(UEditorAssetLibrary::LoadAsset(DestPath));
		if (!Dest)
		{
			const FString SrcPath = Src->GetPathName();
			if (!UEditorAssetLibrary::DuplicateAsset(SrcPath, DestPath))
			{
				return false;
			}
			Dest = Cast<UAnimSequence>(UEditorAssetLibrary::LoadAsset(DestPath));
		}
		if (!Dest || Dest == Src)
		{
			return false;
		}

		IAnimationDataModel* SrcModel = Src->GetDataModel();
		IAnimationDataModel* DestModel = Dest->GetDataModel();
		if (!SrcModel || !DestModel)
		{
			return false;
		}

		TArray<FTransform> Hips, Spine, LeftUpLeg, RightUpLeg;
		SrcModel->GetBoneTrackTransforms(TEXT("Hips"), Hips);
		SrcModel->GetBoneTrackTransforms(TEXT("Spine"), Spine);
		SrcModel->GetBoneTrackTransforms(TEXT("LeftUpLeg"), LeftUpLeg);
		SrcModel->GetBoneTrackTransforms(TEXT("RightUpLeg"), RightUpLeg);
		const int32 NumFrames = Hips.Num();
		if (NumFrames < 2 || Spine.Num() != NumFrames || LeftUpLeg.Num() != NumFrames || RightUpLeg.Num() != NumFrames)
		{
			return false;
		}

		const FQuat FullRot(FVector::UpVector, FMath::DegreesToRadians(YawDeg));
		const FQuat PelvisRot(FVector::UpVector, FMath::DegreesToRadians(YawDeg * 0.35f));

		TArray<FVector3f> HipsPos, HipsScale, SpinePos, SpineScale, LUpPos, LUpScale, RUpPos, RUpScale;
		TArray<FQuat4f> HipsRot, SpineRot, LUpRot, RUpRot;
		HipsPos.Reserve(NumFrames); HipsRot.Reserve(NumFrames); HipsScale.Reserve(NumFrames);
		SpinePos.Reserve(NumFrames); SpineRot.Reserve(NumFrames); SpineScale.Reserve(NumFrames);
		LUpPos.Reserve(NumFrames); LUpRot.Reserve(NumFrames); LUpScale.Reserve(NumFrames);
		RUpPos.Reserve(NumFrames); RUpRot.Reserve(NumFrames); RUpScale.Reserve(NumFrames);

		for (int32 i = 0; i < NumFrames; ++i)
		{
			const FTransform& H = Hips[i];
			const FVector Pivot = H.GetLocation();
			const FTransform HNew = YawAroundPivot(H, PelvisRot, Pivot);
			const FTransform SNew = (Spine[i] * H) * HNew.Inverse();
			const FTransform LNew = YawAroundPivot(LeftUpLeg[i] * H, FullRot, Pivot) * HNew.Inverse();
			const FTransform RNew = YawAroundPivot(RightUpLeg[i] * H, FullRot, Pivot) * HNew.Inverse();

			HipsPos.Add(FVector3f(HNew.GetLocation())); HipsRot.Add(FQuat4f(HNew.GetRotation())); HipsScale.Add(FVector3f(HNew.GetScale3D()));
			SpinePos.Add(FVector3f(SNew.GetLocation())); SpineRot.Add(FQuat4f(SNew.GetRotation())); SpineScale.Add(FVector3f(SNew.GetScale3D()));
			LUpPos.Add(FVector3f(LNew.GetLocation())); LUpRot.Add(FQuat4f(LNew.GetRotation())); LUpScale.Add(FVector3f(LNew.GetScale3D()));
			RUpPos.Add(FVector3f(RNew.GetLocation())); RUpRot.Add(FQuat4f(RNew.GetRotation())); RUpScale.Add(FVector3f(RNew.GetScale3D()));
		}

		TScriptInterface<IAnimationDataController> Controller = DestModel->GetController();
		if (!Controller) return false;
		Controller->OpenBracket(FText::FromString(FString::Printf(TEXT("Directional locomotion %.0f deg"), YawDeg)), false);
		const bool bOkH = Controller->SetBoneTrackKeys(TEXT("Hips"), HipsPos, HipsRot, HipsScale, false);
		const bool bOkS = Controller->SetBoneTrackKeys(TEXT("Spine"), SpinePos, SpineRot, SpineScale, false);
		const bool bOkL = Controller->SetBoneTrackKeys(TEXT("LeftUpLeg"), LUpPos, LUpRot, LUpScale, false);
		const bool bOkR = Controller->SetBoneTrackKeys(TEXT("RightUpLeg"), RUpPos, RUpRot, RUpScale, false);
		Controller->CloseBracket(false);
		if (!bOkH || !bOkS || !bOkL || !bOkR)
		{
			return false;
		}
		Dest->Modify();
		UEditorAssetLibrary::SaveLoadedAsset(Dest, false);
		return true;
	}
}

bool UHuntixLocomotionAssetBuilder::BuildRemyLocomotionAssets(FString& OutReport)
{
	OutReport.Empty();
	const TCHAR* RemyDir = TEXT("/Game/Huntix/Characters/Remy/Animations");

	USkeleton* RemySkeleton = FindAsset<USkeleton>(TEXT("/Game/Huntix/Characters/Remy/Remy_Skeleton.Remy_Skeleton"));
	USkeletalMesh* RemyMesh = FindAsset<USkeletalMesh>(TEXT("/Game/Huntix/Characters/Remy/Remy.Remy"));
	UAnimSequence* Idle = FindAsset<UAnimSequence>(TEXT("/Game/Huntix/Characters/Remy/Animations/Idle_mixamo_com.Idle_mixamo_com"));
	UAnimSequence* Walk = FindAsset<UAnimSequence>(TEXT("/Game/Huntix/Characters/Remy/Animations/Walk_mixamo_com.Walk_mixamo_com"));
	UAnimSequence* Run = FindAsset<UAnimSequence>(TEXT("/Game/Huntix/Characters/Remy/Animations/Run_mixamo_com.Run_mixamo_com"));
	UAnimSequence* Jump = FindAsset<UAnimSequence>(TEXT("/Game/Huntix/Characters/Remy/Animations/Jump_mixamo_com.Jump_mixamo_com"));
	UAnimBlueprint* SrcBP = FindAsset<UAnimBlueprint>(TEXT("/Game/Mannequin/Animations/ThirdPerson_AnimBP.ThirdPerson_AnimBP"));
	UBlendSpace1D* SrcBS = FindAsset<UBlendSpace1D>(TEXT("/Game/Mannequin/Animations/ThirdPerson_WalkRun_1D.ThirdPerson_WalkRun_1D"));

	float WalkNativeSpeed = 0.f;
	float RunNativeSpeed = 0.f;
	float IdleNativeSpeed = 0.f;
	BakeInPlaceAndCloseLoop(Idle, IdleNativeSpeed);
	BakeInPlaceAndCloseLoop(Walk, WalkNativeSpeed);
	BakeInPlaceAndCloseLoop(Run, RunNativeSpeed);

	if (!RemySkeleton || !RemyMesh || !Idle || !Walk || !Run || !Jump || !SrcBP || !SrcBS)
	{
		OutReport = FString::Printf(
			TEXT("Asset mancanti: skel=%d mesh=%d idle=%d walk=%d run=%d jump=%d srcBP=%d srcBS=%d"),
			RemySkeleton != nullptr, RemyMesh != nullptr, Idle != nullptr, Walk != nullptr,
			Run != nullptr, Jump != nullptr, SrcBP != nullptr, SrcBS != nullptr);
		return false;
	}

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
	DestBS->AddSample(Idle, FVector(0.f, 0.f, 0.f));
	DestBS->AddSample(Walk, FVector(190.f, 0.f, 0.f));
	DestBS->AddSample(Run, FVector(520.f, 0.f, 0.f));
	DestBS->ValidateSampleData();
	DestBS->ResampleData();
	UEditorAssetLibrary::SaveLoadedAsset(DestBS, false);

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

	struct FDirSpec { const TCHAR* Tag; float YawDeg; };
	static const FDirSpec Dirs[] = {
		{ TEXT("F"), 0.f }, { TEXT("FR"), 45.f }, { TEXT("R"), 90.f }, { TEXT("BR"), 135.f },
		{ TEXT("B"), 180.f }, { TEXT("BL"), -135.f }, { TEXT("L"), -90.f }, { TEXT("FL"), -45.f }
	};
	int32 BuiltDirs = 0;
	for (const FDirSpec& D : Dirs)
	{
		if (FMath::IsNearlyZero(D.YawDeg)) continue;
		const FString WalkPath = FString::Printf(TEXT("%s/Remy_Walk_%s"), RemyDir, D.Tag);
		const FString RunPath = FString::Printf(TEXT("%s/Remy_Run_%s"), RemyDir, D.Tag);
		if (BuildDirectionalSequence(*WalkPath, Walk, D.YawDeg)
			&& BuildDirectionalSequence(*RunPath, Run, D.YawDeg))
		{
			++BuiltDirs;
		}
	}

	const FString BS2DDest = FString::Printf(TEXT("%s/Remy_Locomotion_2D"), RemyDir);
	UBlendSpace* BS2D = Cast<UBlendSpace>(UEditorAssetLibrary::LoadAsset(BS2DDest));
	if (!BS2D)
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UBlendSpaceFactoryNew* Factory = NewObject<UBlendSpaceFactoryNew>();
		Factory->TargetSkeleton = RemySkeleton;
		Factory->PreviewSkeletalMesh = RemyMesh;
		BS2D = Cast<UBlendSpace>(AssetTools.CreateAsset(
			TEXT("Remy_Locomotion_2D"), RemyDir, UBlendSpace::StaticClass(), Factory));
	}
	if (!BS2D)
	{
		OutReport = TEXT("Creazione BlendSpace2D fallita");
		return false;
	}

	BS2D->Modify();
	BS2D->SetSkeleton(RemySkeleton);
	ConfigureBlendSpace2DParameter(BS2D);
	while (BS2D->GetNumberOfBlendSamples() > 0)
	{
		BS2D->DeleteSample(0);
	}
	BS2D->AddSample(Idle, FVector(0.f, 0.f, 0.f));
	int32 Samples2D = 1;
	for (const FDirSpec& D : Dirs)
	{
		const float Rad = FMath::DegreesToRadians(D.YawDeg);
		const float Fwd = FMath::Cos(Rad);
		const float Right = FMath::Sin(Rad);
		UAnimSequence* WalkDir = FMath::IsNearlyZero(D.YawDeg)
			? Walk : FindAsset<UAnimSequence>(*FString::Printf(TEXT("%s/Remy_Walk_%s.Remy_Walk_%s"), RemyDir, D.Tag, D.Tag));
		UAnimSequence* RunDir = FMath::IsNearlyZero(D.YawDeg)
			? Run : FindAsset<UAnimSequence>(*FString::Printf(TEXT("%s/Remy_Run_%s.Remy_Run_%s"), RemyDir, D.Tag, D.Tag));
		if (WalkDir)
		{
			BS2D->AddSample(WalkDir, FVector(Right * 190.f, Fwd * 190.f, 0.f));
			++Samples2D;
		}
		if (RunDir)
		{
			BS2D->AddSample(RunDir, FVector(Right * 520.f, Fwd * 520.f, 0.f));
			++Samples2D;
		}
	}
	BS2D->ValidateSampleData();
	BS2D->ResampleData();
	UEditorAssetLibrary::SaveLoadedAsset(BS2D, false);

	// Le clip di traversal non vengono piu' retargetizzate a mano qui:
	// sono importate da unreal/Tools/import_anim.py tramite UE IK Retargeter
	// e descritte in anim_registry.json (ruoli traversal.*).

	OutReport = FString::Printf(
		TEXT("OK: BlendSpace1D=%s (3 sample), BlendSpace2D=%s (%d sample, %d direzioni generate), AnimBP=%s (target=Remy_Skeleton, node sostituiti=%d, traversal=registro IK)"),
		*BSDest, *BS2DDest, Samples2D, BuiltDirs, *BPDest, Replaced);
	UE_LOG(LogTemp, Display, TEXT("[HuntixLocomotion] native speed Walk=%.1f Run=%.1f Idle=%.1f"), WalkNativeSpeed, RunNativeSpeed, IdleNativeSpeed);
	return Replaced > 0 && BuiltDirs == 7 && Samples2D >= 17;
}

bool UHuntixLocomotionAssetBuilder::BakeRemyAnimationInPlace(UAnimSequence* Seq, bool bCloseLoop, bool bHorizontalOnly, int32 TailFrames)
{
	float NativeSpeed = 0.f;
	return BakeInPlaceAndCloseLoop(Seq, NativeSpeed, bCloseLoop, bHorizontalOnly, TailFrames);
}

bool UHuntixLocomotionAssetBuilder::RetargetExternalAnimation(UAnimSequence* Source, USkeletalMesh* SourceMesh,
	UObject* RetargeterObj, USkeletalMesh* TargetMesh, const FString& DestPath, bool bBakeInPlace)
{
	UIKRetargeter* Retargeter = Cast<UIKRetargeter>(RetargeterObj);
	if (!Source || !SourceMesh || !TargetMesh || !Retargeter || DestPath.IsEmpty())
	{
		return false;
	}

	// Nessun mapping manuale di ossa: si usa il cuore ufficiale dell'IK Retargeter UE.
	UIKRetargetProcessor* Processor = NewObject<UIKRetargetProcessor>(GetTransientPackage());
	Processor->Initialize(SourceMesh, TargetMesh, Retargeter);
	if (!Processor->IsInitialized())
	{
		UE_LOG(LogTemp, Warning, TEXT("[HuntixRetarget] IKRetargetProcessor init failed for %s"), *Source->GetName());
		return false;
	}

	const FRetargetSkeleton& SourceSkeleton = Processor->GetSkeleton(ERetargetSourceOrTarget::Source);
	const FRetargetSkeleton& TargetSkeleton = Processor->GetSkeleton(ERetargetSourceOrTarget::Target);
	const TArray<FName>& SourceBoneNames = SourceSkeleton.BoneNames;
	const TArray<FName>& TargetBoneNames = TargetSkeleton.BoneNames;
	const int32 NumSourceBones = SourceBoneNames.Num();
	const int32 NumTargetBones = TargetBoneNames.Num();
	IAnimationDataModel* SrcModel = Source->GetDataModel();
	const int32 NumFrames = SrcModel ? SrcModel->GetNumberOfFrames() : 0;
	if (NumSourceBones == 0 || NumTargetBones == 0 || NumFrames < 2)
	{
		return false;
	}

	USkeleton* DestSkeleton = TargetMesh->GetSkeleton();
	if (!DestSkeleton)
	{
		return false;
	}

	UAnimSequence* Dest = Cast<UAnimSequence>(UEditorAssetLibrary::LoadAsset(DestPath));
	if (!Dest)
	{
		int32 SlashIdx = INDEX_NONE;
		DestPath.FindLastChar(TEXT('/'), SlashIdx);
		if (SlashIdx == INDEX_NONE)
		{
			return false;
		}
		const FString AssetName = DestPath.RightChop(SlashIdx + 1);
		const FString Folder = DestPath.Left(SlashIdx);
		UAnimSequenceFactory* Factory = NewObject<UAnimSequenceFactory>();
		Factory->TargetSkeleton = DestSkeleton;
		Dest = Cast<UAnimSequence>(FAssetToolsModule::GetModule().Get().CreateAsset(
			AssetName, Folder, UAnimSequence::StaticClass(), Factory));
		if (Dest)
		{
			FAssetRegistryModule::AssetCreated(Dest);
			Dest->ClearFlags(RF_Transient);
		}
	}
	if (!Dest || Dest == Source)
	{
		return false;
	}

	IAnimationDataModel* DestModel = Dest->GetDataModel();
	TScriptInterface<IAnimationDataController> DestCtrl = DestModel ? DestModel->GetController() : nullptr;
	if (!SrcModel || !DestCtrl)
	{
		return false;
	}

	TArray<FName> SpeedCurveNames;
	Retargeter->GetSpeedCurveNames(SpeedCurveNames);
	FAnimPoseEvaluationOptions EvalOptions;
	EvalOptions.OptionalSkeletalMesh = SourceSkeleton.SkeletalMesh;
	EvalOptions.bExtractRootMotion = false;
	EvalOptions.bIncorporateRootMotionIntoPose = true;

	TArray<FTransform> SourceGlobalPose;
	SourceGlobalPose.SetNum(NumSourceBones);
	TArray<FRawAnimSequenceTrack> BoneTracks;
	BoneTracks.SetNumZeroed(NumTargetBones);
	for (FRawAnimSequenceTrack& Track : BoneTracks)
	{
		Track.PosKeys.SetNum(NumFrames);
		Track.RotKeys.SetNum(NumFrames);
		Track.ScaleKeys.SetNum(NumFrames);
	}

	Processor->ResetPlanting();
	for (int32 Frame = 0; Frame < NumFrames; ++Frame)
	{
		FAnimPose SourcePoseAtFrame;
		UAnimPoseExtensions::GetAnimPoseAtFrame(Source, Frame, EvalOptions, SourcePoseAtFrame);
		for (int32 B = 0; B < NumSourceBones; ++B)
		{
			SourceGlobalPose[B] = UAnimPoseExtensions::GetBonePose(SourcePoseAtFrame, SourceBoneNames[B], EAnimPoseSpaces::World);
		}
		Processor->ApplySettingsFromAsset();

		const float TimeAtCurrentFrame = Source->GetTimeAtFrame(Frame);
		float DeltaTime = TimeAtCurrentFrame;
		if (Frame > 0)
		{
			DeltaTime = TimeAtCurrentFrame - Source->GetTimeAtFrame(Frame - 1);
		}
		TMap<FName, float> SpeedCurveValues;
		for (const FName& CurveName : SpeedCurveNames)
		{
			SpeedCurveValues.Add(CurveName, Source->EvaluateCurveData(CurveName, TimeAtCurrentFrame));
		}

		const TArray<FTransform>& TargetGlobalPose = Processor->RunRetargeter(SourceGlobalPose, SpeedCurveValues, DeltaTime);
		TArray<FTransform> TargetLocalPose = TargetGlobalPose;
		TargetSkeleton.UpdateLocalTransformsBelowBone(0, TargetLocalPose, TargetGlobalPose);
		for (int32 B = 0; B < NumTargetBones; ++B)
		{
			const FTransform& Local = TargetLocalPose[B];
			BoneTracks[B].PosKeys[Frame] = FVector3f(Local.GetLocation());
			BoneTracks[B].RotKeys[Frame] = FQuat4f(Local.GetRotation().GetNormalized());
			BoneTracks[B].ScaleKeys[Frame] = FVector3f(Local.GetScale3D());
		}
	}

	Dest->Modify();
	Dest->SetSkeleton(DestSkeleton);
	constexpr bool bTransact = false;
	DestCtrl->OpenBracket(FText::FromString(FString::Printf(TEXT("IK retarget %s -> %s"), *Source->GetName(), *Dest->GetName())), bTransact);
	DestCtrl->SetFrameRate(SrcModel->GetFrameRate(), bTransact);
	DestCtrl->SetNumberOfFrames(FFrameNumber(NumFrames), bTransact);
	DestCtrl->RemoveAllBoneTracks(bTransact);
	bool bAllOk = true;
	for (int32 B = 0; B < NumTargetBones; ++B)
	{
		const FRawAnimSequenceTrack& Track = BoneTracks[B];
		DestCtrl->AddBoneCurve(TargetBoneNames[B], bTransact);
		if (!DestCtrl->SetBoneTrackKeys(TargetBoneNames[B], Track.PosKeys, Track.RotKeys, Track.ScaleKeys, bTransact))
		{
			bAllOk = false;
		}
	}
	DestCtrl->CloseBracket(bTransact);
	if (!bAllOk)
	{
		UE_LOG(LogTemp, Warning, TEXT("[HuntixRetarget] SetBoneTrackKeys failed for %s"), *DestPath);
		return false;
	}

	Dest->bEnableRootMotion = false;
	UEditorAssetLibrary::SaveLoadedAsset(Dest, false);
	if (bBakeInPlace)
	{
		float NativeSpeed = 0.f;
		if (!BakeInPlaceAndCloseLoop(Dest, NativeSpeed, false, false, 4))
		{
			return false;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[HuntixRetarget] IK retarget OK: %s -> %s (%d frames, %d bones)"),
		*Source->GetName(), *Dest->GetName(), NumFrames, NumTargetBones);
	return true;
}

#endif // WITH_EDITOR
