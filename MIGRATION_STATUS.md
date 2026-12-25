# HUNTIX — STATO MIGRAZIONE A UNREAL ENGINE

> Riepilogo del lavoro svolto e prossimi passi. Aggiornato: **25/12/2026**.
> Branch corrente: `unreal`, pubblicato anche su `origin/main`.
> Documento canonico del motore: **`unreal/README.md`**.
> Regola sovraordinata: `HUNTIX_MANDATO.md` (Costituzione del gioco). Ogni nuova
> feature va proposta con il suo **Riflesso della caccia alle uova** e con il
> **bridge bidirezionale obbligatorio** da/per Android.

## OBIETTIVO
Universo unico di caccia alle uova AR: **Android nativo** (UI, menu, mini-giochi,
profilo, inventario, ARCore) + **Unreal Engine 5.4.4** come motore 3D/AR per
MiCittà/RealLife. **Unreal Engine 5 è l'unico motore del gioco**
(`HUNTIX_MANDATO.md` §15, 02/12/2026): Unity non fa più parte del prodotto, i
suoi sorgenti restano archivio storico recuperabile da `origin/unity` e dalla
storia Git.

## SEZIONI E DOVE VANNO
| Sezione | Dove |
|---|---|
| MiCittà / RealLife (città OSM 3D, uova posizionali, streaming) | **Unreal Engine 5.4.4** |
| AR outdoor e minigioco AR (ArCityActivity) | **Android nativo + ARCore** |
| Mini-giochi 2D, termoculla, squadre, profilo, impostazioni, menu, login | **Android nativo** |
| Backend tile/POI/DEM | **Python** (`backend/preprocessing`, `backend/traffic`) |

---


## AGGIORNAMENTO (25/12/2026)

### Joystick virtuali duali (Unreal)
- **Left stick** = movimento (`Gamepad_LeftX/Y` → `MoveForward`/`MoveRight`),
  **Right stick** = camera (`Gamepad_RightX/Y` → `TurnRate`/`LookUpRate`),
  configurati in `AHuntixPlayerController::ActivateTouchInterface` e
  `ConfigureDualJoysticks` (`eede8f7a`).
- Dead zone software (`MoveStickDeadZone=0.25`, `LookStickDeadZone=0.15`),
  sensibilità e inversione verticale regolabili via CVar
  (`huntix.LookSensitivity`, `huntix.InvertLookY`); movimento sempre relativo
  alla visuale corrente, nessun drag-camera manuale che interferisca con la
  levetta destra e zone joystick escluse da tap/interazione.
- `DefaultInput.ini` ripulito (solo assi gamepad/mouse) e sincronizzato nella
  cartella Android. Deliverable: entrambi gli APK integrati (Shipping + Development)
  copiati in `app/build/outputs/apk/release/` e in `/var/www/huntix.it/apk/`.
- **Rifinitura (25/12 pomeriggio)**: `AHuntixCharacter::FaceRotation` non tocca
  più `SetControlRotation` durante il movimento, quindi la levetta sinistra
  ruota solo il corpo e la camera resta ferma (il movimento resta relativo
  all'orientamento della visuale impostato dalla levetta destra/mouse).
  Velocità della levetta destra ridotta a ~140°/s yaw e ~110°/s pitch reali,
  normalizzando gli scale legacy `InputYawScale`/`InputPitchScale` senza
  alterare la direzione dello sguardo. APK ricostruiti e ripubblicati.

## AGGIORNAMENTO (14–17/12/2026)

### Movimento / camera / animazioni (Unreal)
- **Camera snap-back**: rimossa la correzione forzata camera/boom verso `ControlRotation` che causava \"torna indietro\" (`e08d9492`); fix disallineamento camera durante look input (`2ac0fbc3`).
- **Movimento**: stop immediato al rilascio joystick (niente scatto indietro, `0c3dfd09`); niente accumulo velocità quando il movimento è bloccato (`752a1f6d`); diag per-frame posizione/capsula (`039d5bb8`).
- **Seduta/turn**: importate clip Mixamo (senza skin) su scheletro Remy e cablate (`1998c17a`) — `SitIdle_Mixamo` per seduta/TV watch, `TurnLeft90/TurnRight90` per turn-in-place idle; fix flapping trottola (`5688c559`).

### Avatar / Home / Guardaroba (Android + Unreal)
- Selettore avatar in Home (Remy + 4 Kenney) e profilo completato non richiesto al login (`caca693e`).
- Guardaroba 3D modulare Remy (LeaderPose, `a489978d`) con asset modulari body/hair/top/pants/shoes (`1541c609`).
- UI guardaroba stile Sims, idle Remy nel guardaroba e rotazione touch 360° (`82c3c25f`).
- Inquadratura camera più larga per Remy (home/guardaroba/terza persona) (`6bb61758`, `7c19606a`).

### Note operative
- Build: `HUNTIX_MANDATO.md` impone copia APK su `huntix.it` ad ogni build (`6dc70504`).
- Sul server resta untracked `fix/` (backup/patch locali, non committato).
## STATO ATTUALE (02/12/2026)

### Motore Unreal — funzionante
- Progetto `unreal/Huntix.uproject`, modulo C++ `Huntix`, mappa
  `/Game/Huntix/Maps/HuntixStadium`, GameMode con `AHuntixCharacter` in terza
  persona, cielo dinamico (`AHuntixSkyDome`) e landmark DowntownKit in Via
  Silvio Pellico (Foggia).
- Streaming dei chunk attorno al giocatore con `AHuntixWorldBuilder`: strade,
  edifici (impronta OSM + tetti), parchi, alberi, terreno DEM, traffico
  deterministico.
- **Altezze reali degli edifici**: il backend emette `l` (`building:levels`) e
  `h` (`height` in metri); `GEO_FORMAT_BASE=3` e cache client `v6` forzano la
  rigenerazione delle geo esistenti. `AHuntixWorldBuilder::BuildingHeight` usa
  prima i metri, poi i piani, solo alla fine l'euristica per tipo.
- **Uova posizionali** in stadio, POI e quartieri: `FeatureEggHidden` /
  `EggCapturedInCity` con id stabile, rarità, premi, luogo e coordinate. Le
  uova già raccolte secondo Android non rinascono.

### Bridge Android ↔ Unreal — bidirezionale, chiuso
- **Unreal → Android**: `HuntixAndroidBridge` → JNI →
  `UnrealBridge.onEventFromUnreal` → `Bridge.onUnityMessage` (nome storico del
  dispacciatore del profilo Android). Eventi: `FeatureEggHidden`, `EggCapturedInCity`, `CityProgress`,
  `CityReady`, `PlayerPosition`.
- **Android → Unreal**: `GameActivity` invia all'apertura, in quest'ordine,
  `GeoOrigin`, `TileCacheDir` (cache reale del preloader, `filesDir/huntix_tiles`),
  `setMode` (con `spawnLat`/`spawnLng`/`tileCacheDir` di fallback),
  `PlayerPosition` (avvia `LoadArea`), `CityStateSnapshot` (uova già
  raccolte dall'inventario + snapshot `CityStateSync`) e
  `PlayerProfileSnapshot` (nome, XP, gemme, energia, personaggio, pet).
- Coda eventi nel bridge C++ prima che i subsystem esistano (`FlushPending` al
  primo `BeginPlay`).
- **Posizione continua**: `AHuntixCharacter` invia `PlayerPosition` al massimo
  ogni 3 s o dopo 15 m, così worldPos/diario Android seguono il pedone.
- **`setMode` con effetto reale**: modalità, origine di spawn, cache dir e
  qualità grafica (`cityQuality` → `Scalability` UE).
- **Overlay di caricamento**: `CityLoadingOverlay` agganciato a `GameActivity`
  via `StoreUnityBridge`; `CityProgress` aggiorna barra/fase/byte, `CityReady`
  chiude, timeout 120 s e "Salta attesa".

### Build — due APK, un comando
- `./build-unreal.sh` → APK Unreal autonomo (`com.YourCompany.Huntix`).
- `./build-unreal.sh --app` → estrae gli artefatti dall'APK standalone, li copia
  in `app/src/main/jniLibs/arm64-v8a` e `app/src/main/assets`, poi lancia
  `./gradlew app:assembleRelease`: app completa `com.intelligame.huntix`.
- Binari enormi esclusi da Git (`libUnreal.so`, `main.obb.png`, `_fab_assets/`):
  si ricreano con lo script.
- Build verificate il 02/12: standalone 196 MB, app integrata 540 MB con
  `libUnreal.so` (361 MB), `libhwcpipe.so` e `libpsoservice.so`.

---

## STATO FASI
| Fase | Descrizione | Stato |
|---|---|---|
| 1 | Setup Unreal 5.4.4 + modulo C++ | ✅ Completata |
| 2 | Mondo OSM: streaming, DEM, edifici, traffico | ✅ Completata (prima versione) |
| 3 | Uova posizionali + riflesso Mandato | ✅ Completata |
| 4 | Bridge Android ↔ Unreal | ✅ Completata (snapshot, overlay, posizione) |
| 5 | Integrazione nell'app Android | ✅ APK integrato costruito |
| 6 | Test su device reale | ⏳ Bloccata: nessun device connesso |
| 7 | Residui Unity | 📦 Archivio/compatibilità (§15): nessuna rimozione senza richiesta esplicita |
| 8 | Living World / NPC intelligenti | 📝 Registrata (futura; NON implementare ora). Prerequisito: sistema case completo e verificato. Spec: docs/HUNTIX_LIVING_WORLD_NPC_ROADMAP.md |

---

## LAVORO DEL 01–02/12/2026
- `10e34982` … `76ce0358` (01/12): fondazione Unreal, streaming chunk, DEM,
  tetti/impronte, traffico deterministico, APK standalone firmato.
- `2ef978bb` (02/12): milestone "Unreal in-app + landmark DowntownKit + altezze
  OSM" — GameActivity al posto di Unity, bridge JNI, landmark, DowntownKit CC0,
  Tools di import/verifica, esclusione binari generati da Git.
- Dopo la milestone: bump `GEO_FORMAT_BASE=3`/cache `v6`, `CityStateSnapshot`
  con uova raccolte, `PlayerProfileSnapshot`, `setMode` effettivo, posizione
  periodica, `CityLoadingOverlay`, `build-unreal.sh --app`, documentazione.

## RIFLESSO DELLA CACCIA ALLE UOVA (Mandato §4)
- Stadio: `stadio-ingresso`, `stadio-tribuna`, `stadio-centro-campo`.
- Tile/POI: fino a 6 per tile tra `dealer`, `repair`, `garage`, `hospital`,
  `school`, `bar`, `bank`, `rampa`, id `tile_<chiave>_<idPOI>`.
- La cattura passa da `EggCapturedInCity` → inventario Android + profilo + XP/
  gemme + `EggWhereLog` (dove ho trovato l'uovo) + restore allo avvio successivo.
- Nessun canale parallelo: stessi eventi del motore precedente.

## CORREZIONI AUDIT TECNICO (12/12/2026)

- **Origine geografica stabile**: `LoadArea` non riscrive più `RefLat/RefLng` quando il giocatore cambia zona; l'origine viene ricevuta da `GeoOrigin` e resta invariata durante lo streaming della sessione. Il fallback legacy di `setMode` agisce solo se l'origine non è già stata inizializzata.
- **Completamento tile uniforme**: successo, errore HTTP e caricamento parziale passano da `FinalizeAreaLoad`; il GameMode riceve sempre `OnTilesLoaded` e Android riceve `CityReady` una sola volta per batch.
- **Limite POI**: il massimo di sei uova per tile considera anche gli ID già registrati, evitando di aggiungerne altre a ogni ricaricamento.
- **Snapshot Android**: `CityStateSnapshot`, profilo e stato case vengono inviati prima di `PlayerPosition`, che avvia il caricamento e può processare immediatamente la cache.
- **Catture idempotenti**: inventario e registro persistente degli ID catturati sono salvati insieme in SharedPreferences; un evento Unreal ritrasmesso non riaccredita inventario, XP, MVC o gemme.
- **Animazioni**: la compensazione del bacino sposta la sola mesh, non l'Actor/capsula; il transform base viene ripristinato alla fine delle animazioni non trattenute.
- **Gravità**: senza DEM il personaggio cerca prima un pavimento fisico; se non esiste, resta in caduta con gravità manuale invece di essere marcato grounded nel vuoto.
- **Streaming**: gli spostamenti di chunk aggiungono soltanto i chunk nuovi all'anello e conservano le istanze HISM già create. Il set è limitato a due anelli e viene riciclato con un rebuild completo; un nuovo batch tile forza il rebuild del terreno e della geometria. Le statistiche riportano chunk nell'anello e chunk conservati.
- **Texture pool**: budget runtime legato alla qualità (256/384/512/640 MB per low/medium/high/ultra), con default prudente a 256 MB invece di 800 MB.

**Verifica ancora necessaria**: il repository non espone workflow CI per questo commit e non risulta una validazione su dispositivo Android. Lo streaming è ora incrementale in aggiunta e con riciclo limitato, ma non implementa ancora la rimozione immediata delle singole istanze per chunk lontano: per quella serve un sistema di bucket/ownership delle istanze HISM. Non dichiarare conclusa la verifica prestazionale finché non sono misurati frame-time e RAM su device.

---

## LIMITI / BLOCCHI CONOSCIUTI
- **Nessun dispositivo Android connesso** (`adb devices` vuoto): l'APK
  integrato non è ancora stato riprovato su hardware reale. L'ultimo test
  falliva per `libhwcpipe.so not found`; la libreria è stata aggiunta e la
  build rifatta, ma il test è ancora da fare.
- **GitHub**: i binari >100 MB non sono versionabili; `libUnreal.so` (568 MB),
  `_fab_assets/` (468 MB) e `main.obb.png` (61 MB) sono in `.gitignore`.
- **Residui Unity archiviati** per il Mandato §7/§15: `BridgeActivity`,
  `UnityBridgeService`, `UnityIpc`, stub `com.unity3d.player.*`, processo
  `:unity` nel manifest. Non vanno estesi né rimossi senza richiesta esplicita.
- **DEM su device**: la resa altimetrica reale non è ancora stata validata su
  hardware; i vincoli sono in `AGENTS.md` ("Vincoli del mondo OSM lato client").
- Nessun test automatico Unreal: solo script in `unreal/Tools/`.

## PROSSIMI PASSI
1. Collegare un device e provare l'APK integrato: apertura MiCittà, overlay →
   `CityReady`, uova già raccolte assenti, `PlayerPosition` che aggiorna
   worldPos, qualità grafica applicata.
2. Rigenerare le geo con le altezze (`./aggiorna_italia.sh`, oppure prima
   `./aggiorna_citta.sh foggia` per una verifica rapida) e svuotare la cache
   tile del server (`POST /api/tiles/cache/clear`).
3. Se il proprietario lo richiede, rimuovere i residui Unity e il processo
   `:unity` (oggi archivio/compatibilità, Mandato §15).
4. Interni enterabili, eventi sportivi e AR indoor in Unreal, mantenendo bridge
   e riflesso uova.
5. **(FUTURA, registrata — NON implementare ora)** Living World / NPC intelligenti:
   avviare solo dopo completamento e verifica del sistema case (ingresso, interni,
   interazioni, animazioni). Specifica: docs/HUNTIX_LIVING_WORLD_NPC_ROADMAP.md.

## FILE CHIAVE
```
HUNTIX_MANDATO.md                                             # Costituzione del gioco
AGENTS.md                                                     # comandi + vincoli OSM/DEM
MIGRATION_STATUS.md                                           # questo file
unreal/README.md                                              # stato canonico del motore
unreal/Source/Huntix/                                         # modulo C++ (mondo, uova, bridge)
unreal/Tools/                                                 # import/verifica asset DowntownKit
app/src/main/java/com/epicgames/unreal/GameActivity.java      # Activity che ospita Unreal
app/src/main/java/com/intelligame/huntix/bridge/UnrealBridge.java
app/src/main/java/com/intelligame/huntix/bridge/CityLoadingOverlay.kt
app/src/main/java/com/intelligame/huntix/bridge/StoreUnityBridge.kt
app/src/main/java/com/intelligame/huntix/bridge/CityStateSync.kt
app/src/main/java/com/intelligame/huntix/bridge/Bridge.kt     # dispatcher eventi
backend/preprocessing/osm_italy_processor.py                  # l/h, GEO_FORMAT_BASE, FILTERS
build-unreal.sh                                               # APK autonomo + app integrata
```

## COMANDI UTILI
```bash
cat /root/giochi/huntix/MIGRATION_STATUS.md                   # riprendere da qui
cat /root/giochi/huntix/unreal/README.md                      # dettagli motore/bridge
./build-unreal.sh --app                                       # Unreal + app integrata
./build-unreal.sh                                             # solo APK Unreal autonomo
cd backend/preprocessing && ./aggiorna_italia.sh              # geo con altezze (lunghissimo)
cd backend/preprocessing && ./aggiorna_citta.sh foggia        # verifica rapida su Foggia
cd /root/giochi/huntix && ./gradlew app:assembleDebug         # check app Android
```
