# HUNTIX — progetto Unreal Engine 5

**Unreal Engine 5 è l'unico motore grafico di HUNTIX** (`HUNTIX_MANDATO.md`
§15, revisione del 02/12/2026): Unity non fa più parte del prodotto né del
mandato. Tutto il resto dell'universo resta invariato: profilo Android, backend
OSM/DEM, tile, uova posizionali e bridge bidirezionale.

> `unity-project/` **non è più nel working tree**: è stato rimosso nel commit
> `12117846` (18.703 file) ed è recuperabile integralmente dal branch `unity`
> e dalla storia Git (`git checkout origin/unity -- unity-project`). Secondo il
> §7/§15 del Mandato il materiale Unity è **archivio storico non operativo**:
> non va esteso né usato come riferimento di design; la cancellazione fisica
> dei residui richiede una richiesta esplicita del proprietario.

## Stato attuale

Fondazione del progetto: modulo C++ `Huntix`, registro uova, bridge JNI,
shim Android, **client tile/POI OSM** con cache v6 e **indice chunk IIS 1 km**,
con uova posizionali nei POI e nei quartieri. Il progetto **compila e si avvia**
con Unreal Engine 5.4.4 (CL 35576357): la mappa
`/Game/Huntix/Maps/HuntixStadium` è creata e il `AHuntixWorldBuilder` genera
strade, edifici, parchi e alberi OSM sui chunk attorno allo stadio (raggio
configurabile, default 5x5 km). Il terreno è una mesh DEM 51x51 per tile:
strade, edifici, parchi e alberi poggiano sulla quota reale, gli edifici usano
il rettangolo minimo OSM (`d`/`r`) e ricevono un tetto. Lo streaming segue il
chunk del giocatore: quando cambia chunk la fascia viene ricostruita, i chunk
fuori raggio vengono scaricati e, se serve, vengono ricaricate le tile OSM
dell'area (cache-first). Uova, `PlayerStart` e pawn vengono allineati alla
quota DEM quando l'area è pronta. Il traffico è deterministico per centro di
streaming: fino a 450 veicoli istanziati sulle corsie percorribili, con
movimento ping-pong a 20 Hz, ricostruito insieme alla fascia.

## Struttura

| Percorso | Contenuto |
|---|---|
| `Huntix.uproject` | Progetto UE 5.4 (versione da allineare a quella installata) |
| `Config/` | GameMode di default, input, impostazioni Android |
| `Source/Huntix/Public/HuntixEggTypes.h` | rarità unica a 5 livelli + record uovo |
| `Source/Huntix/Private/HuntixEggSubsystem.cpp` | registro uova, snapshot, eventi bridge |
| `Source/Huntix/Private/HuntixAndroidBridge.cpp` | JNI Unreal↔Android |
| `Source/Huntix/Private/HuntixEggActor.cpp` | uovo 3D raccoglibile per overlapping |
| `Source/Huntix/Private/HuntixGameMode.cpp` | scena iniziale con le 3 uova dello stadio |
| `Source/Huntix/Public/HuntixGeo.h` | griglia IT, conversioni e cache v6 (uguali al preloader Android) |
| `Source/Huntix/Private/HuntixTileSubsystem.cpp` | client tile/POI: HTTP, cache, progresso, uova POI |
| `Source/Huntix/Private/HuntixChunkSubsystem.cpp` | indice chunk 1 km, statistiche e uova di quartiere |
| `Source/Huntix/Private/HuntixWorldBuilder.cpp` | terreno DEM e streaming OSM: strade, edifici, tetti, parchi, alberi |
| `Source/Huntix/Android/java/.../UnrealBridge.java` | shim Android verso `Bridge.kt` |

## Comandi di debug del mondo

- `Huntix.StreamToChunk <I> <J>` (console): ricostruisce la fascia attorno al
  chunk indicato, utile per provare lo streaming senza spostare il pawn.
- `-HuntixStreamingTest` (riga di comando): dopo il primo build sposta il
  centro di due chunk e verifica nei log caricamento/scaricamento.

## Build Android (APK)

L'APK autonomo si costruisce da Linux con la toolchain Android installata in
`/root/Android/Sdk` (platform 33, build-tools 33.0.1+, NDK 25.1.8937393,
CMake 3.22.1) e Java 17:

```bash
export ANDROID_HOME=/root/Android/Sdk
export NDKROOT=/root/Android/Sdk/ndk/25.1.8937393
export JAVA_HOME=/usr/lib/jvm/java-17-openjdk-amd64
runuser -u unreal --preserve-environment -- env HOME=/home/unreal \
  /opt/unreal-engine/estrazione/Engine/Build/BatchFiles/RunUAT.sh BuildCookRun \
  -project=/root/giochi/huntix/unreal/Huntix.uproject \
  -platform=Android -clientconfig=Development \
  -build -cook -stage -package -archive \
  -archivedirectory=/root/huntix-builds/android-dev \
  -nop4 -utf8output -nocompileeditor -unattended
```

Dalla radice del repo `./build-unreal.sh` (adattamento di `build_release.sh`)
fa tutto: toolchain, cook, package, firma release, backend tile server e
installazione `adb`. Opzioni: `--install`, `--package` (solo stage/package con
contenuti già cotti), `--no-build` (cook incrementale), `--shipping`,
`--debug-sign`, `--skip-backend`, `--app`. Il primo cook compila tutte le
shader map OpenGL ES 3.1 ed è lento; i successivi riusano la Derived Data Cache.

Con `--app` lo script estrae `libUnreal.so`, `libhwcpipe.so`,
`libpsoservice.so`, `main.obb.png` e `UECommandLine.txt` dall'APK standalone
appena firmato, li copia in `app/src/main/jniLibs/arm64-v8a` e
`app/src/main/assets`, poi lancia `./gradlew app:assembleRelease`. Un solo
comando produce così:
- `unreal/Binaries/Android/Huntix-arm64-signed.apk` — APK Unreal autonomo
  (`com.YourCompany.Huntix`) per testare il motore senza l'app;
- `app/build/outputs/apk/release/app-release-signed.apk` — app Huntix completa
  (`com.intelligame.huntix`) con Unreal dentro.

I binari generati (`libUnreal.so`, `main.obb.png`, `_fab_assets/`) sono
ignorati da Git: si ricreano con lo script, il repo resta leggero.

`bPackageDataInsideApk=True` incorpora i contenuti cotti nell'APK, quindi il
file è installabile da solo (nessun OBB). Il package è `com.YourCompany.Huntix`
per non sovrascrivere l'app HUNTIX `com.intelligame.huntix`. Il client tile usa
`http://82.165.218.56:5100` e il manifest abilita il traffico HTTP in chiaro
(`android:usesCleartextTraffic="true"` via `ExtraApplicationNodeTags`).
L'APK non firmato di UAT è `Binaries/Android/Huntix-arm64.apk`; lo script lo
firma in `Huntix-arm64-signed.apk` (entrambi ignorati da Git) e copia la
versione firmata nella cartella di archivio.

## Contratto del bridge

| Direzione | Evento | Payload |
|---|---|---|
| Unreal → Android | `FeatureEggHidden` | `feature`, `label`, `lat`, `lng`, `place`, `tsMt` |
| Unreal → Android | `EggCapturedInCity` | `eggId`, `kind`, `rarityId`, `fantasyName`, `power`, `xpReward`, `gems`, `tsMt`, `lat`, `lng`, `place` |
| Unreal → Android | `CityProgress` | `phase`, `percent`, `bytes`, `section` (stesso payload atteso dal profilo Android) |
| Unreal → Android | `CityReady` | `{}`, una volta per area caricata |
| Unreal → Android | `PlayerPosition` | `lat`, `lng` come stringhe con 6 decimali; inviato ogni 3 s o dopo 15 m di cammino |
| Android → Unreal | `GeoOrigin` | `lat`, `lng` |
| Android → Unreal | `setMode` | `mode` (`outdoor`/`reallife`/`indoor`/`miacitta`), `spawnLat`/`spawnLng`, `tileCacheDir`, `cityQuality` (`low`/`medium`/`high`/`ultra`): applica origine, cache e qualità grafica UE |
| Android → Unreal | `TileCacheDir` / `TileCacheDirectory` | `path` o `dir`: cartella cache condivisa col preloader |
| Android → Unreal | `PlayerPosition` | `lat`, `lng` (numeri o stringhe): carica 3×3 tile attorno |
| Android → Unreal | `CityStateSnapshot` | `collected`: id delle uova già raccolte (con o senza prefisso `unreal_`), `cityState`: snapshot città di `CityStateSync` |
| Android → Unreal | `PlayerProfileSnapshot` | `name`, `xp`, `power`, `gems`, `energy`, `eggsFound`, `cityCharacterId`, `petCharacterId` |

Lato Android gli eventi arrivano a `Bridge.onUnityMessage(event, json)`, lo
stesso dispatcher di prima: nessuna modifica richiesta al profilo esistente.
`UnrealBridge.onEventFromUnreal` inoltra tutto lì (il nome `onUnityMessage`
è storico, vedi Mandato §15); `StoreUnityBridge` (nome di compatibilità) aggancia
`CityReady`/`CityProgress` a `GameActivity` tramite `CityLoadingOverlay`, così
l'overlay di caricamento della città funziona col motore Unreal. All'apertura
`GameActivity` invia gli eventi **in quest'ordine**:
`GeoOrigin`, `TileCacheDir` (la cartella reale del preloader,
`filesDir/huntix_tiles`; se l'extra manca si usa lo stesso fallback),
`setMode` (con `spawnLat`/`spawnLng`/`tileCacheDir` come ulteriore fallback),
`PlayerPosition` (che fa partire `LoadArea`), poi `CityStateSnapshot` (uova
già raccolte dall'inventario Android) e `PlayerProfileSnapshot`. L'ordine
conta: se `PlayerPosition` arrivasse prima, le tile finirebbero nella cache di
default di Unreal e il preload di `CityTilePreloader` non verrebbe riusato.
L'edificio demo di Via Silvio Pellico (Foggia) viene creato solo se lo spawn è
entro 3 km e il pedone ci viene teletrasportato solo entro 1,2 km: scegliendo
un'altra città il mondo resta quello scelto.

## Riflesso della caccia alle uova

Lo stadio di calcio ospita tre uova con posizione registrata e luogo testuale:

- `stadio-ingresso` — ingresso Sud-Est (44, 62), `stadio→ingresso`
- `stadio-tribuna` — tribuna Ovest (−36,6, 0), `stadio→tribuna ovest`
- `stadio-centro-campo` — centro campo (0, 0), `stadio→centro campo`

All'avvio vengono emessi tre `FeatureEggHidden`; la raccolta emette
`EggCapturedInCity` con id stabile (`unreal_<id>`), quindi l'inventario Android
resta idempotente.

Il client tile/POI estende il riflesso alle tile OSM caricate: per ogni tile
vengono selezionati fino a 6 POI veicolo (`dealer`, `repair`, `garage`,
`hospital`, `school`, `bar`, `bank`, `rampa`) con uova id stabile
`tile_<chiave>_<idPOI>`, lat/lng reali del POI e luogo `tile→tipo (nome)`.
Anche queste passano dai canali canonici `FeatureEggHidden` /
`EggCapturedInCity`: nessun canale parallelo.

## Prossimi passi della migrazione

1. ~~Installare UE 5.4+~~ **Fatto**: UE 5.4.4 (CL 35576357) installato e build
   `HuntixEditor` verificata.
2. ~~Creare `/Game/Huntix/Maps/HuntixStadium`~~ **Fatto**: mappa creata,
   avviata in headless e collegata al `AHuntixGameMode`.
3. ~~Geometria dei chunk~~ **Fatto (prima versione)**: strade, edifici, parchi
   e alberi OSM generati da `AHuntixWorldBuilder` nel raggio configurato.
   ~~Streaming~~ **Fatto**: il centro segue il chunk del giocatore, la fascia
   viene ricostruita, i chunk lontani vengono scaricati e le tile mancanti
   ricaricate su richiesta. ~~DEM, tetti e impronte~~ **Fatto**: mesh del
   terreno DEM per tile, geometria alla quota reale, rettangolo minimo OSM
   ruotato e tetto per edificio. ~~Traffico~~ **Fatto**: veicoli deterministici
   sulle corsie percorribili, aggiornati a 20 Hz e ricostruiti con lo streaming.
   **Da fare**: interni → eventi sportivi → AR indoor. Ogni portazione
   mantiene il bridge e il riflesso uova.
3. ~~Altezze reali degli edifici~~ **Fatto**: il backend emette `l`
   (`building:levels`) e `h` (`height`), `GEO_FORMAT_BASE=3` e cache client
   `v6`; `AHuntixWorldBuilder::BuildingHeight` usa i metri reali, poi i piani
   e solo come ultima risorsa l'euristica per tipo.
4. ~~APK Unreal autonomo~~ **Fatto (build di sviluppo)**: `BuildCookRun`
   produce un APK arm64 con contenuti cotti e traffico HTTP in chiaro verso il
   tile server. ~~Integrazione nell'app~~ **Fatto**: `GameActivity` è lanciata
   da `Bridge.openUnityActivity`, `EggHuntApplication` carica `libUnreal.so`
   nel processo app, `--app` di `build-unreal.sh` unifica le due build.
5. **Da fare sul device**: `adb devices` era vuoto, quindi l'APK integrato
   (540 MB, con `libhwcpipe.so`/`libpsoservice.so` aggiunte dopo il fix
   `dlopen failed`) non è ancora stato riprovato su hardware reale. Primo test
   da fare appena un device è collegato: apertura MiCittà, `CityReady`,
   overlay, uova già raccolte assenti, `PlayerPosition` che aggiorna worldPos.
6. **Residui Unity**: il Mandato §15 li classifica **archivio/compatibilità**
   (`BridgeActivity`, `UnityBridgeService`, stub `com.unity3d.player.*`,
   processo `:unity` nel manifest, nomi `Unity*`). Non vanno estesi né usati
   come riferimento; la rimozione fisica è possibile solo su richiesta esplicita
   del proprietario (§7), perché tocca il contratto AIDL del profilo Android.
