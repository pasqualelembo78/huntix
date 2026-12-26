# Correzione animazione di camminata (root motion / loop / playrate)

## Sintomo
Camminata con scatti/slittamento dei piedi e loop non chiuso; `IgnoreRootMotion` sullo `UAnimSingleNodeInstance` non bastava.

## Causa
`Walk_mixamo_com` e `Run_mixamo_com` hanno `bEnableRootMotion=False` e il movimento del personaggio è scritto direttamente nell'osso `Hips`:
- Walk: 29 frame @30fps, `Hips0=(0.191016, -1.455737, 204.626038)`, `HipsLast=(-0.006442, 308.879578, 203.213577)`, delta Y `310.335314` cm (~330.5 cm/s), max diff rotazione `11.75°` (`LeftForeArm`).
- Run: 19 frame @30fps, `Hips delta=(1.287996, 503.695228, 0.916565)` (~840.4 cm/s), max diff rotazione `17.83°` (`LeftUpLeg`).
- Il decompression engine resetta il root solo se `(ExtractionContext.bExtractRootMotion && RootMotionReset.bEnableRootMotion) || bForceRootLock`; con `bEnableRootMotion=False` il drift di `Hips` resta nei key locali. Usando le clip in-place con `IgnoreRootMotion` a velocità fisica 190 cm/s, il personaggio avanzava a scatti e la fine del loop non raggiungeva l'inizio.

## Correzione applicata
1. `unreal/Source/Huntix/Private/HuntixLocomotionAssetBuilder.cpp`
   - `BakeInPlaceAndCloseLoop(Seq, OutNativeSpeed)`: misura la velocità nativa di `Hips` (cm/s), poi azzera il drift orizzontale di `Hips` frame per frame e fonde gli ultimi 4 frame con il frame 0 (`FMath::SmoothStep`) per chiudere il loop.
   - Chiamata su `Idle`, `Walk`, `Run` prima di costruire i blend space e le clip direzionali; log `[HuntixLocomotion] native speed Walk=330.5 Run=840.4 Idle=0.0`.
2. `unreal/Source/Huntix/Private/HuntixCharacter.cpp` (`UpdateThirdPersonAnim`)
   - `WalkNativeSpeed = 330.5f`, `RunNativeSpeed = 840.4f`.
   - `MoveAlpha = FMath::Clamp((Speed2D - 190.f) / (520.f - 190.f), 0.f, 1.f)`, `NativeSpeed = FMath::Lerp(WalkNativeSpeed, RunNativeSpeed, MoveAlpha)`.
   - `PlayRate = Speed2D > 10.f ? FMath::Clamp(Speed2D / NativeSpeed, 0.55f, 1.15f) : 1.f`.
   - Log `[Anim] DIRECTION ... rate=%.2f` per verificare il playrate a runtime.

## Verifica
`/tmp/opencode/check_walk.py` dopo il rebake:
- `Idle`, `Walk_mixamo_com`, `Run_mixamo_com`: `Hips delta = 0`.
- max diff rotazione: Idle `0.17°`, Walk `1.84°` (`LeftForeArm`), Run `2.79°` (`LeftUpLeg`), `BIG_DIFFS=[]`.
- `/tmp/opencode/check_dir.py`: altezze dei piedi preservate (`LeftFoot.z ≈ 49.613187`).

## Storico commit
- `fb090521` locomozione direzionale stile Fortnite (`BuildDirectionalSequence` con ordine `child * parent`).
- `a1cd9080` rimozione root motion e calibrazione playrate; APK integrata pubblicata in `/var/www/huntix.it/apk/huntix.apk`.

## Nota sul nuovo retarget Cosindra
Le clip `Cosindra_*` in `/Game/Huntix/Characters/Remy/Animations/Traversal` sono generate da `RetargetCosindraToRemy` in `HuntixLocomotionAssetBuilder.cpp` con mapping Manny→Remy, correzione rest-pose per bone (`DstRefWorld * MapTransform(SrcRefWorld)^-1`), rimozione del drift orizzontale di `Hips` e `bEnableRootMotion=False`: vanno su `Remy_Skeleton` e il movimento fisico è guidato da `AHuntixCharacter::UpdateTraversal`.
