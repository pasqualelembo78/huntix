# Ricetta: aggiungere una nuova animazione (Remy)

Pipeline data-driven: **nessuna modifica C++** per aggiungere un'animazione. Il runtime legge solo ruoli logici da `anim_registry.json`.

## Regole (non negoziabili)

- **Scheletro canonico**: `Remy_Skeleton` (`/Game/Huntix/Characters/Remy/Remy_Skeleton`, 67 ossa Mixamo). Riferimento: `_anim_sources/remy_bones.json`.
- **Mixamo (stesso rig 67 ossa)**: import diretto FBX sullo scheletro Remy. **Mai** retarget manuale, **mai** duplicare scheletro/mesh.
- **Rig esterno (es. Manny/UE4)**: solo **UE IK Retargeter** tramite `unreal/Tools/import_anim.py` (helper C++ `UIKRetargetProcessor`, headless-safe). Niente mapping manuale di ossa.
- **Niente root motion**: `enable_root_motion=false`.
- **In-place**: la deriva del root bone (`Hips`) viene rimossa (bake). Per locomotion/jump/traversal la fisica/C++ guida il movimento, quindi il bake è **XYZ completo** (`horizontal_only=false`, default del registro).
- **Una alla volta**: importa, verifica, poi commit+push.

## File chiave

- Registro (sorgente di verità): `unreal/Content/Huntix/Characters/Remy/Animations/anim_registry.json`
- Import/bake (editor headless): `unreal/Tools/import_anim.py`
- Verifica automatica: `unreal/Tools/verify_anim.py`
- Runtime C++ (sola lettura ruoli): `unreal/Source/Huntix/Public/HuntixAnimRegistry.h` / `Private/HuntixAnimRegistry.cpp`
- Builder C++ (bake/retarget): `UHuntixLocomotionAssetBuilder::{BakeRemyAnimationInPlace,RetargetExternalAnimation}`

## Aggiungere una clip Mixamo (caso standard)

1. Copia l'FBX sorgente in `_anim_sources/mixamo/<pack>/` (non committare asset enormi inutili; il .uasset è l'artefatto runtime).
2. Aggiungi un ruolo in `anim_registry.json`:

```json
"locomotion.my_anim": {
  "asset": "/Game/Huntix/Characters/Remy/Animations/MyAnim_mixamo_com",
  "source": "_anim_sources/mixamo/Locomotion_Pack/my_anim.fbx",
  "rig": "Mixamo67",
  "in_place": true,
  "close_loop": false
}
```

3. Importa + bake (solo quel ruolo):

```bash
su - unreal -c 'cd /opt/unreal-engine/estrazione && \
  HUNTIX_ANIM_ONLY=locomotion.my_anim \
  ./Engine/Binaries/Linux/UnrealEditor-Cmd /root/giochi/huntix/unreal/Huntix.uproject \
  -run=pythonscript -script=/root/giochi/huntix/unreal/Tools/import_anim.py -unattended -nop4 -nosplash -nullrhi'
```

4. Verifica:

```bash
su - unreal -c 'cd /opt/unreal-engine/estrazione && \
  ./Engine/Binaries/Linux/UnrealEditor-Cmd /root/giochi/huntix/unreal/Huntix.uproject \
  -run=pythonscript -script=/root/giochi/huntix/unreal/Tools/verify_anim.py -unattended -nop4 -nosplash -nullrhi'
```

Report: `/tmp/huntix_anim_import_report.json` e `/tmp/huntix_anim_verify_report.json`.

## Aggiungere una clip da rig esterno (Manny/UE4)

1. Importa/posiziona la sorgente come `*_Src` (scheletro sorgente, es. UE4 Mannequin).
2. Aggiungi ruolo con `rig: "Manny/Cosindra"` e `source` = path asset sorgente UE (non FBX):

```json
"traversal.my_move": {
  "asset": "/Game/Huntix/Characters/Remy/Animations/Traversal/Cosindra_my_move",
  "source": "/Game/Huntix/Characters/Remy/Animations/Traversal/my_move_Src",
  "rig": "Manny/Cosindra",
  "in_place": true,
  "close_loop": false
}
```

3. Esegui `import_anim.py` con `HUNTIX_ANIM_ONLY=traversal.my_move`. Il retarget usa l'IK Retargeter configurato nel registro (`rigs.Manny/Cosindra.retargeter`), **mai** codice di mapping manuale.

## Usare il ruolo a runtime

- Il codice C++ risolve i ruoli con `UHuntixAnimRegistry::GetRoleSequence("...")` / alias `runtime_roles`.
- Per far usare una nuova clip a una feature esistente, mappa l'alias/runtime role nel registro (es. `traversal_vault` -> `traversal.vault`) oppure aggiungi il nuovo ruolo logico dove serve. Evita path hardcoded nel gameplay.
- Per una clip "derivata" (stesso asset, finestra frame), usa `derived_from` + `frame_range` (vedi `jump.start/apex/land`).

## Comandi utili

- Check (nessuna scrittura): `HUNTIX_ANIM_CHECK=1 ... import_anim.py`
- Forza rebake in-place: `HUNTIX_ANIM_FORCE_BAKE=1 HUNTIX_ANIM_ONLY=jump.full ... import_anim.py`
- Reimport sorgente: `HUNTIX_ANIM_REIMPORT=1 ... import_anim.py`

## Nota packaging

`Config/DefaultGame.ini` stagea `Huntix/Characters/Remy/Animations` come NonUFS (`+DirectoriesToAlwaysStageAsNonUFS`) così `anim_registry.json` è leggibile a runtime nei build cooked.
