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

	bool BakeInPlaceAndCloseLoop(UAnimSequence* Seq, float& OutNativeSpeed)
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

		const int32 TailFrames = FMath::Min(4, NumFrames / 4);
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
					T.SetLocation(T.GetLocation() - (Hips[i].GetLocation() - Origin));
				}
				if (i >= TailStart)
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
			UEditorAssetLibrary::SaveLoadedAsset(Seq, false);
		}
		return bAllOk;
	}


	struct FBonePair { const TCHAR* Src; const TCHAR* Dst; };
	static const FBonePair CosindraBones[] = {
		{ TEXT("pelvis"), TEXT("Hips") },
		{ TEXT("spine_01"), TEXT("Spine") }, { TEXT("spine_02"), TEXT("Spine1") }, { TEXT("spine_03"), TEXT("Spine2") },
		{ TEXT("neck_01"), TEXT("Neck") }, { TEXT("head"), TEXT("Head") },
		{ TEXT("clavicle_l"), TEXT("LeftShoulder") }, { TEXT("upperarm_l"), TEXT("LeftArm") },
		{ TEXT("lowerarm_l"), TEXT("LeftForeArm") }, { TEXT("hand_l"), TEXT("LeftHand") },
		{ TEXT("thumb_01_l"), TEXT("LeftHandThumb1") }, { TEXT("thumb_02_l"), TEXT("LeftHandThumb2") }, { TEXT("thumb_03_l"), TEXT("LeftHandThumb3") },
		{ TEXT("index_01_l"), TEXT("LeftHandIndex1") }, { TEXT("index_02_l"), TEXT("LeftHandIndex2") }, { TEXT("index_03_l"), TEXT("LeftHandIndex3") },
		{ TEXT("middle_01_l"), TEXT("LeftHandMiddle1") }, { TEXT("middle_02_l"), TEXT("LeftHandMiddle2") }, { TEXT("middle_03_l"), TEXT("LeftHandMiddle3") },
		{ TEXT("ring_01_l"), TEXT("LeftHandRing1") }, { TEXT("ring_02_l"), TEXT("LeftHandRing2") }, { TEXT("ring_03_l"), TEXT("LeftHandRing3") },
		{ TEXT("pinky_01_l"), TEXT("LeftHandPinky1") }, { TEXT("pinky_02_l"), TEXT("LeftHandPinky2") }, { TEXT("pinky_03_l"), TEXT("LeftHandPinky3") },
		{ TEXT("clavicle_r"), TEXT("RightShoulder") }, { TEXT("upperarm_r"), TEXT("RightArm") },
		{ TEXT("lowerarm_r"), TEXT("RightForeArm") }, { TEXT("hand_r"), TEXT("RightHand") },
		{ TEXT("thumb_01_r"), TEXT("RightHandThumb1") }, { TEXT("thumb_02_r"), TEXT("RightHandThumb2") }, { TEXT("thumb_03_r"), TEXT("RightHandThumb3") },
		{ TEXT("index_01_r"), TEXT("RightHandIndex1") }, { TEXT("index_02_r"), TEXT("RightHandIndex2") }, { TEXT("index_03_r"), TEXT("RightHandIndex3") },
		{ TEXT("middle_01_r"), TEXT("RightHandMiddle1") }, { TEXT("middle_02_r"), TEXT("RightHandMiddle2") }, { TEXT("middle_03_r"), TEXT("RightHandMiddle3") },
		{ TEXT("ring_01_r"), TEXT("RightHandRing1") }, { TEXT("ring_02_r"), TEXT("RightHandRing2") }, { TEXT("ring_03_r"), TEXT("RightHandRing3") },
		{ TEXT("pinky_01_r"), TEXT("RightHandPinky1") }, { TEXT("pinky_02_r"), TEXT("RightHandPinky2") }, { TEXT("pinky_03_r"), TEXT("RightHandPinky3") },
		{ TEXT("thigh_l"), TEXT("LeftUpLeg") }, { TEXT("calf_l"), TEXT("LeftLeg") },
		{ TEXT("foot_l"), TEXT("LeftFoot") }, { TEXT("ball_l"), TEXT("LeftToeBase") },
		{ TEXT("thigh_r"), TEXT("RightUpLeg") }, { TEXT("calf_r"), TEXT("RightLeg") },
		{ TEXT("foot_r"), TEXT("RightFoot") }, { TEXT("ball_r"), TEXT("RightToeBase") }
	};

	bool RetargetCosindraToRemy(const TCHAR* DestPath, UAnimSequence* Src, USkeleton* SrcSkeleton, USkeleton* DstSkeleton, UObject* Outer)
	{
		if (!Src || !SrcSkeleton || !DstSkeleton) return false;
		IAnimationDataModel* SrcModel = Src->GetDataModel();
		if (!SrcModel) return false;
		const int32 NumFrames = SrcModel->GetNumberOfFrames();
		if (NumFrames < 2) return false;

		UAnimSequence* Dest = Cast<UAnimSequence>(UEditorAssetLibrary::LoadAsset(DestPath));
		if (!Dest)
		{
			const FString PackagePath = FString(DestPath);
			int32 SlashIdx = INDEX_NONE;
			PackagePath.FindLastChar(TEXT('/'), SlashIdx);
			const FString AssetName = PackagePath.RightChop(SlashIdx + 1);
			const FString Folder = PackagePath.Left(SlashIdx);
			UAnimSequenceFactory* Factory = NewObject<UAnimSequenceFactory>();
			Factory->TargetSkeleton = DstSkeleton;
			Dest = Cast<UAnimSequence>(FAssetToolsModule::GetModule().Get().CreateAsset(
				AssetName, Folder, UAnimSequence::StaticClass(), Factory));
			if (Dest)
			{
				FAssetRegistryModule::AssetCreated(Dest);
				Dest->ClearFlags(RF_Transient);
			}
		}
		if (!Dest || Dest == Src) return false;

		Dest->Modify();
		Dest->SetSkeleton(DstSkeleton);
		IAnimationDataModel* DestModel = Dest->GetDataModel();
		TScriptInterface<IAnimationDataController> DestCtrl = DestModel->GetController();
		if (!DestCtrl) return false;

		const FReferenceSkeleton& SrcRef = SrcSkeleton->GetReferenceSkeleton();
		const FReferenceSkeleton& DstRef = DstSkeleton->GetReferenceSkeleton();
		const int32 SrcPelvisIdx = SrcRef.FindBoneIndex(TEXT("pelvis"));
		const int32 DstHipsIdx = DstRef.FindBoneIndex(TEXT("Hips"));
		if (SrcPelvisIdx == INDEX_NONE || DstHipsIdx == INDEX_NONE) return false;
		const FVector SrcPelvisRest = SrcRef.GetRefBonePose()[SrcPelvisIdx].GetLocation();
		const FVector DstHipsRest = DstRef.GetRefBonePose()[DstHipsIdx].GetLocation();
		const float Scale = FMath::Max(0.01f, DstHipsRest.Z / FMath::Max(1.f, SrcPelvisRest.Z));
		const FQuat AlignYaw(FVector::UpVector, FMath::DegreesToRadians(-90.f));

		auto MapTransform = [&](const FTransform& W) -> FTransform
		{
			FTransform Out;
			Out.SetLocation(AlignYaw.RotateVector(W.GetLocation() - SrcPelvisRest) * Scale + DstHipsRest);
			Out.SetRotation(AlignYaw * W.GetRotation());
			Out.SetScale3D(W.GetScale3D());
			return Out;
		};

		TArray<FTransform> SrcRefWorld;
		SrcRefWorld.SetNum(SrcRef.GetNum());
		for (int32 B = 0; B < SrcRef.GetNum(); ++B)
		{
			const int32 Parent = SrcRef.GetParentIndex(B);
			SrcRefWorld[B] = (Parent == INDEX_NONE) ? SrcRef.GetRefBonePose()[B] : (SrcRef.GetRefBonePose()[B] * SrcRefWorld[Parent]);
		}
		TArray<FTransform> DstRefWorld;
		DstRefWorld.SetNum(DstRef.GetNum());
		for (int32 B = 0; B < DstRef.GetNum(); ++B)
		{
			const int32 Parent = DstRef.GetParentIndex(B);
			DstRefWorld[B] = (Parent == INDEX_NONE) ? DstRef.GetRefBonePose()[B] : (DstRef.GetRefBonePose()[B] * DstRefWorld[Parent]);
		}
		TMap<FName, FTransform> Corrections;
		for (const FBonePair& Pair : CosindraBones)
		{
			const int32 SrcIdx = SrcRef.FindBoneIndex(Pair.Src);
			const int32 DstIdx = DstRef.FindBoneIndex(Pair.Dst);
			if (SrcIdx == INDEX_NONE || DstIdx == INDEX_NONE) continue;
			Corrections.Add(Pair.Dst, DstRefWorld[DstIdx] * MapTransform(SrcRefWorld[SrcIdx]).Inverse());
		}
		if (!Corrections.Contains(TEXT("Hips"))) return false;

		TArray<FName> SrcTrackNames;
		SrcModel->GetBoneTrackNames(SrcTrackNames);
		const int32 SrcNumBones = SrcRef.GetNum();
		TArray<FName> SrcNames;
		for (int32 i = 0; i < SrcNumBones; ++i) SrcNames.Add(SrcRef.GetBoneName(i));

		DestCtrl->OpenBracket(FText::FromString(FString::Printf(TEXT("Retarget %s"), *Src->GetName())), false);
		DestCtrl->SetFrameRate(SrcModel->GetFrameRate(), false);
		DestCtrl->SetNumberOfFrames(FFrameNumber(NumFrames), false);

		TMap<FName, TArray<FVector3f>> DstPos;
		TMap<FName, TArray<FQuat4f>> DstRot;
		TMap<FName, TArray<FVector3f>> DstScale;
		FVector BaseHips = FVector::ZeroVector;
		for (int32 F = 0; F < NumFrames; ++F)
		{
			TMap<FName, FTransform> Local;
			for (const FName& Name : SrcTrackNames)
			{
				Local.Add(Name, SrcModel->GetBoneTrackTransform(Name, FFrameNumber(F)));
			}
			TArray<FTransform> World;
			World.SetNum(SrcNumBones);
			for (int32 B = 0; B < SrcNumBones; ++B)
			{
				const FName BName = SrcNames[B];
				const FTransform* Found = Local.Find(BName);
				const FTransform Loc = Found ? *Found : SrcRef.GetRefBonePose()[B];
				const int32 Parent = SrcRef.GetParentIndex(B);
				World[B] = (Parent == INDEX_NONE) ? Loc : (Loc * World[Parent]);
			}

			TMap<FName, FTransform> MappedWorld;
			for (const FBonePair& Pair : CosindraBones)
			{
				const int32 SrcIdx = SrcRef.FindBoneIndex(Pair.Src);
				if (SrcIdx == INDEX_NONE) continue;
				const FTransform* Corr = Corrections.Find(Pair.Dst);
				if (!Corr) continue;
				MappedWorld.Add(Pair.Dst, *Corr * MapTransform(World[SrcIdx]));
			}
			const FTransform* HipsWorld = MappedWorld.Find(TEXT("Hips"));
			if (!HipsWorld) { DestCtrl->CloseBracket(false); return false; }
			if (F == 0) BaseHips = HipsWorld->GetLocation();
			FVector Drift = HipsWorld->GetLocation() - BaseHips;
			Drift.Z = 0.f;

			for (const FBonePair& Pair : CosindraBones)
			{
				const int32 DstIdx = DstRef.FindBoneIndex(Pair.Dst);
				if (DstIdx == INDEX_NONE) continue;
				const FTransform* W = MappedWorld.Find(Pair.Dst);
				if (!W) continue;
				FTransform Comp = *W;
				Comp.SetLocation(Comp.GetLocation() - Drift);
				const int32 Parent = DstRef.GetParentIndex(DstIdx);
				FTransform LocalOut = Comp;
				if (Parent != INDEX_NONE)
				{
					const FName ParentName = DstRef.GetBoneName(Parent);
					if (const FTransform* ParentWorld = MappedWorld.Find(ParentName))
					{
						FTransform ParentNoDrift = *ParentWorld;
						ParentNoDrift.SetLocation(ParentNoDrift.GetLocation() - Drift);
						LocalOut = Comp * ParentNoDrift.Inverse();
					}
					else
					{
						LocalOut = Comp * DstRefWorld[Parent].Inverse();
					}
				}
				DstPos.FindOrAdd(Pair.Dst).Add(FVector3f(LocalOut.GetLocation()));
				DstRot.FindOrAdd(Pair.Dst).Add(FQuat4f(LocalOut.GetRotation()));
				DstScale.FindOrAdd(Pair.Dst).Add(FVector3f(LocalOut.GetScale3D()));
			}
		}

		bool bOk = true;
		for (const FBonePair& Pair : CosindraBones)
		{
			if (const TArray<FVector3f>* P = DstPos.Find(Pair.Dst))
			{
				DestCtrl->AddBoneCurve(Pair.Dst, false);
				if (!DestCtrl->SetBoneTrackKeys(Pair.Dst, *P, DstRot[Pair.Dst], DstScale[Pair.Dst], false)) { bOk = false; UE_LOG(LogTemp, Warning, TEXT("[HuntixRetarget] SetBoneTrackKeys failed")); }
			}
		}
		DestCtrl->CloseBracket(false);
		if (bOk)
		{
			Dest->MarkPackageDirty();
			UPackage* Pkg = Dest->GetOutermost();
			Pkg->MarkPackageDirty();
			const FString Filename = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			SaveArgs.SaveFlags = SAVE_NoError;
			bOk = UPackage::SavePackage(Pkg, Dest, *Filename, SaveArgs);
			UE_LOG(LogTemp, Display, TEXT("[HuntixRetarget] saved=%d"), bOk ? 1 : 0);
		}
		return bOk;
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

	int32 BuiltTraversal = 0;
	USkeleton* MannySkeleton = FindAsset<USkeleton>(TEXT("/Game/Mannequin/Character/Mesh/UE4_Mannequin_Skeleton.UE4_Mannequin_Skeleton"));
	const TCHAR* TraversalDir = TEXT("/Game/Huntix/Characters/Remy/Animations/Traversal");
	static const TCHAR* TraversalClips[] = {
		TEXT("vault"), TEXT("jump_forward"), TEXT("long_jump"), TEXT("run_slide"),
		TEXT("run_uphill"), TEXT("clear_a_trailing_foot")
	};
	for (const TCHAR* Clip : TraversalClips)
	{
		const FString SrcPath = FString::Printf(TEXT("%s/%s_Src.%s_Src"), TraversalDir, Clip, Clip);
		const FString DestPath = FString::Printf(TEXT("%s/Cosindra_%s"), TraversalDir, Clip);
		UAnimSequence* SrcClip = FindAsset<UAnimSequence>(*SrcPath);
		if (RetargetCosindraToRemy(*DestPath, SrcClip, MannySkeleton, RemySkeleton, nullptr))
		{
			++BuiltTraversal;
		}
	}

	OutReport = FString::Printf(
		TEXT("OK: BlendSpace1D=%s (3 sample), BlendSpace2D=%s (%d sample, %d direzioni generate), AnimBP=%s (target=Remy_Skeleton, node sostituiti=%d, traversal=%d)"),
		*BSDest, *BS2DDest, Samples2D, BuiltDirs, *BPDest, Replaced, BuiltTraversal);
	UE_LOG(LogTemp, Display, TEXT("[HuntixLocomotion] native speed Walk=%.1f Run=%.1f Idle=%.1f"), WalkNativeSpeed, RunNativeSpeed, IdleNativeSpeed);
	return Replaced > 0 && BuiltDirs == 7 && Samples2D >= 17;
}

#endif // WITH_EDITOR
