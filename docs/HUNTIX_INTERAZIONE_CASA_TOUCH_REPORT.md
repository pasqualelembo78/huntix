# Report — Interazione al tocco nella casa (10/12/2026)

## 1. Problema

I tocchi Android arrivavano a Slate (log `[Joy] TOUCH_START ... joystick=0`),
ma nessuna interazione scattava: nessun log `[Interact]`, nessun menu.

Causa individuata nel codice:

1. `AHuntixCharacter::OnTouchPressed/OnTouchReleased` erano bindati solo a
   `EKeys::LeftMouseButton`; con `bUseMouseForTouch=False` (DefaultInput.ini)
   Android non genera quel tasto, quindi le callback non partivano mai.
2. Le stesse funzioni ricavavano la posizione con `PlayerController::GetMousePosition`,
   che su mobile non restituisce la posizione del dito.

## 2. Correzione

- `AHuntixPlayerController` ora overridea
  `InputTouch(Handle, Type, TouchLocation, Force, Timestamp, TouchpadIndex)`:
  la catena engine `FSceneViewport::OnTouchStarted` →
  `UGameViewportClient::InputTouch` → `APlayerController::InputTouch` porta la
  posizione schermo reale. L'override lascia girare `Super::InputTouch` (input
  standard/UI) e inoltra il primo dito al character.
- `AHuntixCharacter` espone `TouchBeginAt`, `TouchMoveAt`, `TouchEndAt` con la
  posizione ricevuta; `OnTouchPressed/OnTouchReleased` restano come fallback
  desktop/editor. Il rilevamento long-press usa l'ultima posizione del dito
  (`TouchCurrentScreenPos`), non più il mouse.
- Rete di sicurezza per il tocco impreciso su mobile: se il tap non colpisce un
  arredo (o colpisce il guscio della casa) viene scelto l'arredo interattivo
  più vicino entro 400 cm e si apre il suo menu.
- Diagnostica aggiunta: `[Touch] begin/end screen=...`,
  `[Touch] begin ... prop=... interactable=...`,
  `[Interact] tap nearest=<arredo> dist=<cm>`.

## 3. Interazione di test scelta

Toccare il **Quadro del salone** (`h_quadro_salone`) o il **Quadro del salotto**
(`h_quadro_salotto`) e scegliere **"Fai oscillare"** (`paint_swing`, già
implementato con `SwingRemaining`/`SwingAmplitude` in
`HuntixInteractableActor`). L'oscillazione è visibile e il menu mostra
anche `Esamina`, `Sposta` e `Ruota di 45 gradi`.

## 4. Camera terza persona e seduta (10/12/2026)

Segnalazione: in terza persona la camminata va bene, ma **al rilascio del
mouse/tocco la camera torna alla posizione iniziale**; da controllare anche la
camera **da seduti**.

### 4.1 Cosa e' stato verificato nel codice

- La camera e' un `USpringArmComponent` attaccato alla capsula, con
  `bUsePawnControlRotation=true`: la rotazione finale arriva dal control
  rotation (mouse/touch), non dalla capsula.
- **Trappola engine** (`SpringArmComponent.cpp`, `GetTargetRotation()`): con
  `bUsePawnControlRotation=true` il target e' `Pawn->GetViewRotation()` (=
  control rotation), ma se `bInheritPitch`/`bInheritYaw` sono `false` i due
  valori vengono **sovrascritti con la rotazione relativa del boom** (≈0):
  la camera resterebbe inchiodata a yaw/pitch 0. Il tentativo precedente di
  metterli a `false` era quindi sbagliato ed e' stato annullato: ora sono
  `bInheritPitch=true`, `bInheritYaw=true`, `bInheritRoll=false`.
- Nessun altro punto del gioco scrive il control rotation: solo `Turn`/
  `LookUp` (`AddControllerYawInput`/`AddControllerPitchInput`) e i teleport
  espliciti in `HuntixGameMode` (spawn/landmark).
- In terza persona `bOrientRotationToMovement=true`: la capsula ruota verso il
  movimento (anche in `MOVE_Flying`, `PhysicsRotation`); con i flag sopra la
  camera non la eredita.

### 4.2 Modifiche applicate

- `ApplyCameraMode()` azzera la rotazione **relativa** del boom (nessun residuo
  fra prima/terza persona) e **disattiva il lag** di posizione/rotazione
  (`bEnableCameraLag=false`): su mobile il ritardo di posizione si vede come
  uno scatto quando si smette di guardare/muoversi.
- Seduta (prima e terza persona): `ApplyCameraMode()` viene richiamata in
  `SitOn`/`LieOn`/`StandUp`; in terza persona braccio `170` cm e pivot
  `(0,0,25)` (inquadratura seduta, collisione attiva per non attraversare i
  muri), in prima persona occhi a `z=28`; da seduti
  `bOrientRotationToMovement=false` (il corpo non ruota verso il movimento).
- Diagnostica camera (nuova), pensata per catturare lo scatto su device:
  - `[Camera] apply/init/touch-end mode=... seated=... ctrl=pitch,yaw boom=...
    cam=... arm=... capsuleYaw=...` (stato completo);
  - `[Camera] CTRL-CAMBIO senza sguardo dyaw=... dpitch=... touch=...`: il
    control rotation e' cambiato **senza** input di sguardo (e' lo scatto);
  - `[Camera] LOOK-SALTO dyaw=... dpitch=...`: delta enorme in un frame
    (tipico di un asse/cursore riportato al centro al rilascio);
  - `[Camera] CAMERA-DISALLINEATO dyaw=... dpitch=... cam=... ctrl=...`:
    la rotazione della **vista della camera** (figlia del socket del boom)
    diverge dal control rotation di più di 5° (yaw; pitch con wrap
    [-180,180]). NB: la rotazione del componente boom e' solo quella di
    appartenenza alla capsule (il boom e' agnostato alla capsula); confrontarla
    col control rotation genera falsi disallineamenti (dyaw costante ~33° in
    terza persona mentre la capsula ruota per il movimento).

### 4.3 Test da fare su device (APK Development)

1. Entrare in casa, premere **3P**, trascinare per guardare e **rilasciare**:
   il log deve mostrare `[Touch] end`/`[Camera] touch-end` e **nessun**
   `CTRL-CAMBIO senza sguardo`/`LOOK-SALTO`/`CAMERA-DISALLINEATO`; la vista deve
   restare dove la si e' lasciata.
2. Camminare in terza persona e guardare intorno: la camera non deve tornare
   dietro al personaggio da sola.
3. Sedersi su sedia/divano: la camera deve passare a
   `[Camera] apply mode=third seated=1 arm=170`, inquadrare il personaggio
   senza attraversare lo schienale; alzandosi deve tornare `seated=0 arm=320`.
4. Ripetere in prima persona (`mode=first`): da seduti `cam` a `z=28`.

### 4.4 Analisi del log di test (city3d_debug.log, 10/12/2026)

Log fornito dall'utente (dispositivo, modalita' terza persona attiva,
`mode=third seated=0`). Sintesi:

- **Camminata in terza persona**: tocco su una zona vuota →
  `[Joy] TOUCH_START finger=0 screen=183,483 joystick=1`,
  `[Joy] TOUCH_MOVE`, `[Input] RICEVUTO MoveForward=0.12 ...`,
  `[Input] APPLY AddMovementInput MoveForward=0.12 dir=-0.95,0.30,0.00`,
  posizione del personaggio che cambia (1183,2545 → 1119,2605) e
  `[Joy] TOUCH_END finger=0 joystick=1 (assi a zero)`. La camminata va bene.
- **Rilascio (tap su vuoto)**: `[Touch] begin screen=710,373` →
  `[Touch] end screen=708,370 type=5` →
  `[Camera] touch-end mode=third seated=0 ctrl=328.5,162.4 boom=-0.0,-164.1 cam=-31.5,162.4 arm=320 capsuleYaw=-164.1`.
  Poi `[Interact] tap nearest=... dist=... actions=1` (fallback arredo più
  vicino).
- **Confronto vista vs control rotation al rilascio**:
  `ctrl=328.5,162.4` (pitch 328.5 ≡ -31.5, yaw 162.4) e
  `cam=-31.5,162.4` (yaw 162.4, pitch -31.5 ≡ 328.5 mod 360).
  Quindi **la vista della camera segue il control rotation**: yaw 162.4 =
  ctrl yaw 162.4, pitch -31.5 = ctrl pitch (mod 360). La vista non torna alla
  posizione iniziale al rilascio del mouse/tocco: lo scatto e' risolto.
- **Nessuna riga `CTRL-CAMBIO senza sguardo` né `LOOK-SALTO`**: il control
  rotation non cambia senza input di sguardo.
- Le righe `BOOM-DISALLINEATO dyaw=33.5 dpitch=328.5 boom=-0.0,-164.1
  ctrl=328.5,162.4 capsuleYaw=-164.1` (tag vecchio) erano **falsi
  positivi**: il boom e' agnostato alla capsula (capsuleYaw=-164.1 ≈ boom
  yaw -164.1) e la sua rotazione non deve coincidere col control rotation
  (yaw 162.4). Il check corretto (CAMERA-DISALLINEATO) confronta la rotazione
  della **camera** (`cam=`) col control rotation; nel log di test la vista
  camera era allineata (dyaw≈0, dpitch≈0 modulo 360).
- **Camera da seduti**: non verificabile da questo log (nessun ADB
  collegato in questo ambiente); la verifica statica indica che
  `SitOn`/`LieOn`/`StandUp` richiamano `ApplyCameraMode()`: in terza
  persona seduta braccio `arm=170`, pivot `(0,0,25)`; in prima persona da
  seduti `cam` a `z=28`.

## 5. Cosa manca / da verificare

- Verifica su device reale con l'APK **Development** (log su file); il test con
  l'APK **Shipping** serve solo per l'uso normale.
- Conferma che il tocco raggiunga il quadro anche quando è coperto
  parzialmente dal guscio HISM della parete (in quel caso interviene il
  fallback "arredo più vicino").
- Copertura interazione degli altri arredi e persistenza dopo spostamento:
  il sistema è pronto, ma va provato oggetto per oggetto sul device.
- Nessuna simulazione: nessun test automatico su device in questo ambiente
  (ADB non collegato).

## 6. Deliverable

Versione `1.20` (code `30`), entrambi in `app/build/outputs/apk/release/`
(build del 11/12/2026 ~17:58, con la correzione della rotazione della
camera durante il joystick e l'enforcement dell'invariante vista==control
rotation):

| APK | Config Unreal | Dimensione | SHA-256 |
| --- | --- | --- | --- |
| `Huntix-app-release.apk` | Shipping | 332 MB | `8d66aa23bb8d05d7f1b46ee59e1a877ef0ba6b64bef2bf0cb471325dcdf9b903` |
| `Huntix-app-development.apk` | Development | 565 MB | `ebf26e08e18f67e28037635307ddaef3484b8d7686bc7f1179b454c3838c1683` |

Nella cartella ci sono **solo** questi due file.

## 7. Camera terza persona: correzione definitiva (11/12/2026)

Analisi del log mostrato dall'utente (sessione 14:47, APK installata alle
14:37:50, cioè il build precedente) e codice di
`unreal/Source/Huntix/Private/HuntixCharacter.cpp`:

- Durante la camminata con joystick virtuale in terza persona,
  `[Camera] CAMERA-DISALLINEATO dyaw=18.5 dpitch=0.0 cam=0.0,71.5 ctrl=0.0,90.0`
  (dyaw 18.5° > soglia 5°): la vista della camera (yaw 71.5°) divergeva
  dal control rotation (yaw 90°). Al rilascio del tocco,
  `[Camera] touch-end mode=third ... ctrl=0.0,90.0 ... cam=0.0,90.0`:
  la vista era tornata allineata al control rotation (scatto al rilascio).
- Causa: `Move->bOrientRotationToMovement = true` in terza persona (anche
  in piedi) ruota la capsula durante il joystick; il CameraBoom e' agnostato
  alla capsula, quindi la sua rotazione (e quella della vista, figlia del
  boom) veniva trascinata dalla rotazione della capsula invece di seguire
  il control rotation.

Correzioni (tutte in `HuntixCharacter.cpp`):

1. `ApplyCameraMode()` (terza persona): `Move->bOrientRotationToMovement = false;`
   (non ruotare il corpo verso il movimento, nemmeno in piedi).
2. Sorveglianza camera nel `Tick()`: se in terza persona la vista della
   camera diverge dal control rotation di più di 5° (yaw) / 5° (pitch),
   la correggiamo subito riportando boom e camera alla rotazione di
   controllo (`SetWorldRotation(Ctrl)`). L'invariante "la vista segue
   il control rotation" e' quindi mantenuto; il tag
   `CAMERA-DISALLINEATO` resta come diagnostica (throttled a 1 Hz).

Build: `./build-unreal.sh --app --both --skip-install` (senza device,
`--skip-install`): BUILD SUCCESSFUL per entrambi i deliverable.

## 8. Seduta ("SEDUTI"): correzione della clip SitDownChair (11/12/2026)

Segnalazione: al comando SEDUTI il personaggio assume una postura innaturale
(braccia in V, busto non abbassato) invece della seduta professionale.

### 8.1 Causa

La spec "sit" nel catalogo animazioni
(`HuntixAnimCatalog::ForAction`, caso `EHuntixInteractableKind::Seat`) era:

```cpp
MakeSpec("/Game/Animations/Retargeted/Sitting/SitDownChair", 0.f, 2.35f, 1.1f,
    false, false, false, true)
```

`PlayRange` calcola la durata dell'intervallo ritagliato:
`Duration = (RangeEnd - RangeStart) / PlayRate = 2.35 / 1.1 ≈ 2.14 s`, e a
fine intervallo `Finish()` chiude l'interazione e la idle seduta prende il
sopravvento. Ma la clip `SitDownChair` (len 5.967 s) contiene l'intero
passaggio di seduta: i dati di traccia (Hips) mostrano che l'abbassamento
del bacino (z ≈ 98.5 → ≈ 58.3) e il rilassamento completano solo
~2.4 s; a 2.35 s la pose e' ancora intermedia (braccia in V, busto non
abbassato). Il taglio a 2.35 s quindi lasciava il personaggio in una
posa di transizione, visibile come postura innaturale.

La stessa spec e' usata per la stand-up
(`StandUp`, riproduzione inversa di `SwitchPreservingHips` con
`InReverse=true`), quindi la stand-up resta la simmetrica inversa della
stessa clip.

### 8.2 Correzioni

1. `unreal/Source/Huntix/Private/HuntixInteractionAnimComponent.cpp`
   (spec "sit", caso `EHuntixInteractableKind::Seat`):

```cpp
if (A == TEXT("sit")) return MakeSpec(TEXT("/Game/Animations/Retargeted/Sitting/SitDownChair"), 0.f, -1.f, 1.0f,
    false, true, false, true);
```

   Con `EndTime < 0` `PlayRange` usa la fine della clip
   (`RangeEnd = ClipLength - 0.001`), quindi la clip completa (5.967 s)
   gioca: discesa bacino/braccia fino a ~2.4 s, poi la coda statica che
   tiene la posa seduta (braccia rilassate). `bHoldAtEnd=true` mantiene
   l'ultima posa.
2. `unreal/Source/Huntix/Private/HuntixCharacter.cpp`
   (`SitOnInternal`): la chiamata a `PlayRange` ora passa
   `Spec.bHoldAtEnd` (coerente col flusso del letargo, che gia' passava
   `true` per `LieDownOnBed`).

Il backup della modifica e' in `backup-sitta-20261211/HuntixInteractionAnimComponent.cpp`.

Comportamento risultante: la discesa (abbassamento bacino, flessione
progressiva delle gambe, braccia che si rilassano) e' completa; a ~2.4 s
il bacino si stabilizza sulla posa seduta e resta lì (coda statica della
clip) fino allo switch alla idle seduta (`SitIdleUpright`, loop).
