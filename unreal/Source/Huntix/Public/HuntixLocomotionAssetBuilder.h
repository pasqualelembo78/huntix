#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HuntixLocomotionAssetBuilder.generated.h"

class UAnimSequence;
class USkeletalMesh;
class UIKRetargeter;

/**
 * Costruttore editor-only degli asset di locomozione di Remy.
 *
 * Duplica il template ThirdPerson (AnimBP + BlendSpace1D) sullo scheletro
 * Remy e sostituisce i campioni con Idle/Walk/Run di Remy: cosi' la
 * camminata usa un vero BlendSpace 1D (blend continuo, niente pop
 * idle<->walk) e conserva lo Slot "DefaultSlot" per i montage di
 * salto/turn/interazione. Nessun codice editor entra nelle build Android.
 */
UCLASS()
class HUNTIX_API UHuntixLocomotionAssetBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category = "Huntix|Editor")
	static bool BuildRemyLocomotionAssets(FString& OutReport);

	/** Rende in-place (e opzionalmente chiude il loop) una AnimSequence: usato da unreal/Tools/import_anim.py. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Editor")
	static bool BakeRemyAnimationInPlace(UAnimSequence* Seq, bool bCloseLoop = false, bool bHorizontalOnly = false, int32 TailFrames = 4);

	/** Retargetizza una clip di rig esterno usando esclusivamente UE IK Retargeter (headless-safe). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Editor")
	static bool RetargetExternalAnimation(UAnimSequence* Source, USkeletalMesh* SourceMesh, UIKRetargeter* Retargeter,
		USkeletalMesh* TargetMesh, const FString& DestPath, bool bBakeInPlace = true);
#endif
};
