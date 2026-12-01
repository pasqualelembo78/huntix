# browser.md — Universo Huntix su browser, con un solo codebase

**Stato:** piano in esecuzione, aggiornato il 30/11/2026.
**Decisione già presa:** sì, fattibile. Un solo progetto/progetto logico, più build target.

**Avanzamento al 30/11/2026:** Fase 0 completata (modulo WebGL installato e
verificato per Unity 2022.3.52f1); Fase 1 implementata (`build_all.sh`,
`build_webgl.sh`, metodo `HuntixBuild.BuildWebGL`, artefatti in `build/*`
gitignorati). Restano da fare lo smoke build completo e la Fase 2 (bridge
universale). Valgono senza eccezioni il Mandato §14 (mai pulire cache/Gradle
se rallenta i build futuri) e il §7 (conservazione: solo aggiunte).

---

## 1. Obiettivo

- L’**intero universo Huntix** deve essere fruibile da browser.
- Una modifica al codice (es. al menu) deve comparire **nello stesso momento** in:
  - APK Android;
  - browser (WebGL);
  - futuro iOS;
  - futuro eseguibile Windows;
  - futuro eseguibile Linux.
- **Non due progetti separati**: una sola base di codice da cui derivano tutti i target.
- Tutti i build finali devono essere prodotti **dentro la cartella di Huntix** (`/root/giochi/huntix/`), per esempio in `build/android/`, `build/webgl/`, `build/ios/`, `build/windows/`, `build/linux/`. Le cartelle generate restano escluse da git.

---

## 2. Regole non negoziabili

1. **Universo unico** (Mandato §2): Android, Unity, browser e dati reali sono lo stesso gioco, non giochi paralleli.
2. **Bridge bidirezionale obbligatorio** (Mandato §3): ogni evento latoUnity deve arrivare al profilo e viceversa, su ogni target.
3. **Niente sistemi isolati o duplicati**: il browser non deve avere un inventario, una rarità o un profilo “proprio”.
4. **Conservazione** (Mandato §7): nessun sistema, script, prefab, Activity o flusso esistente viene eliminato/disattivato senza conferma esplicita del proprietario. L’approccio è **additivo**.
5. **Riflesso della caccia alle uova** (Mandato §4): ogni nuova area/funzione deve ospitare uova con posizione registrata.
6. **Commit per concetto logico** (Mandato §10): questo piano, la diagnostica AppLog/`[HOUSE_DIAG]` e la migrazione browser saranno commit separati.

---

## 3. Stato attuale verificato

| Voce | Realtà nel repo oggi |
|---|---|
| Unity | 2022.3.52f1, URP 14.0.11, Addressables, Input System, AR Foundation/ARCore. |
| Moduli editor installati | `AndroidPlayer`, `LinuxStandaloneSupport` e, dal 30/11/2026, `WebGLSupport` (2,7 GB, installato senza toccare gli altri moduli). |
| Build | `build_release.sh` genera l'**AAR Unity** per Gradle; `build_all.sh` (nuovo) produce APK in `build/android/` e WebGL in `build/webgl/` dallo stesso sorgente. iOS/Windows/Linux restano da fare. |
| Cartella `web/` | Contiene solo pagine legali (privacy, deletion, loot box odds). Non è un client di gioco. |
| App Android | 107 Activity, 281 file Kotlin. UI nativa: menu/profilo/inventario non esistono in un browser. |
| Bridge | `Assets/Scripts/Bridge/UnityBridge.cs`: centinaia di chiamate `AndroidJavaClass` sotto `#if UNITY_ANDROID`. In WebGL compilano vuote (`SaveData` no-op, `LoadData` → `{}`). Il flusso inverso usa `UnitySendMessage` da `StoreUnityBridge.kt`. |
| Dati locali | ~364 usi di `PlayerPrefs`; cache tile con `System.IO.File.Exists` e `Task.Run` (`TileClient.cs`, `ChunkManager.cs`). |
| Asset | ~1,1 GB in `Assets/` (Art 390 MB, ThirdParty 355 MB, Resources 184 MB, ALP 100 MB). |
| Server | `backend/traffic/tile_server.py` espone già `/api/tiles`; backend preprocessing separato. |

**Conseguenza:** spuntare “WebGL” in Build Settings non basta. Il lavoro vero è portare UI e servizi dietro un contratto comune. In particolare alcune chiamate JNI (`CityChunkedWorld`, `CityOSMWorld`, `TileClient`, `IndoorManager`, `RewardedAdHelper`) non sono protette da `#if UNITY_ANDROID`: compilano per WebGL ma a runtime sono no-op o logged error. Vanno coperte dall'adapter della Fase 2 senza cancellare `UnityBridge.cs`.

---

## 4. Architettura target (un solo codebase)

```
/root/giochi/huntix/
├── unity-project/Assets/          ← UI, gameplay, dominio: UNICA copia del codice
│   ├── UI/                        ← menu/profilo/inventario/diario in Unity UI Toolkit
│   ├── Domain/                    ← profilo, uova, rarità, eventi (logica pura C#)
│   └── Platform/
│       ├── IHuntixPlatform.cs     ← contratto JSON unico (eventi + snapshot)
│       ├── HuntixPlatform.cs      ← selettore compile-time (Android/WebGL/futuri)
│       ├── AndroidHuntixPlatform.cs ← avvolge il bridge JNI esistente (non rimosso)
│       ├── WebHuntixPlatform.cs   ← .jslib → localStorage + coda eventi → JS/backend
│       ├── IosAdapter.cs          ← futuro
│       └── DesktopAdapter.cs      ← futuro (Win/Linux)
│   ├── Plugins/WebGL/
│   │   └── HuntixWebBridge.jslib ← ponte C# ↔ JS (stesso canale di UnitySendMessage)
├── web/huntix-bridge.js           ← glue pagina: toast, profilo, geolocazione, istanza
├── app/                           ← shell Android sempre più sottile (permessi, servizi)
├── backend/                       ← profilo autorevole, uova, tile, sync
├── build_release.sh               ← rimane per Android; esteso, non sostituito
├── build_webgl.sh                 ← NUOVO: build WebGL con lo stesso Assets/
├── build_all.sh                   ← NUOVO: un comando, tutti i target disponibili
├── build/android/                 ← artefatto APK/AAB (generato, gitignorato)
├── build/webgl/                   ← artefatto browser (generato, gitignorato)
├── build/ios/ build/windows/ build/linux/   ← futuri (generati, gitignorati)
└── browser.md                     ← questo documento
```

Principio: **Unity è lo strato di presentazione condiviso**. Le Activity Android esistenti restano finché non migrate; man mano che una schermata diventa Unity UI, la stessa schermata appare in tutti i target senza riscriverla.

---

## 5. Piano di lavoro per fasi

### Fase 0 — Baseline e sicurezza
- [x] Confermare questo documento come piano approvato (richiesta dell'utente del 30/11/2026).
- [x] Backup dei file toccati (`browser.md`, `.gitignore`, `HuntixBuild.cs`) in `/tmp/opencode/huntix-browser-backup-20261130/`.
- [x] Tenere separato il lavoro su AppLog/`[HOUSE_DIAG]`: già committato in `4c69c9ad`, non mischiato con la migrazione.
- [x] Installare il modulo WebGL per Unity 2022.3.52f1 (download 538 MB, MD5 verificato, estratto in `PlaybackEngines/WebGLSupport`).

### Fase 1 — Build unico, stessa cartella
- [x] Aggiungere `build_all.sh` che invoca i build target e scrive in `build/<target>/`.
- [x] Mantenere `build_release.sh` e il flusso AAR Android intatti (chiamato, non modificato).
- [x] Aggiungere `build/` a `.gitignore` (artefatti non committati).
- [x] Aggiungere `HuntixBuild.BuildWebGL()` e `build_webgl.sh`: stesse scene, output `build/webgl/`.
- [x] Smoke build: APK firmato (4m34, incrementale) e WebGL (Success, 513 MB data) dallo stesso sorgente; HTTP 200 su index/loader/wasm/data. Ultimo passo: committare entrambi gli script nello stesso commit.

**Bug del lock (trovato e corretto il 30/11):** `build_all.sh` teneva il file descriptor del lock `flock` aperto; il backend `uvicorn` avviato da `build_release.sh` lo ereditava e impediva ogni build successiva (`Un'altra build Huntix è già in corso` anche senza build attive). Ora il fd viene chiuso nei subshell (`run_isolated`) e il lock usa `/tmp/huntix-build.lock.v2`. Nessun processo è stato ucciso a scopo di pulizia: solo il backend Huntix è stato riavviato (ping 200) per liberare il vecchio fd.

### Fase 2 — Bridge universale (additivo)
- [x] Definire `IHuntixPlatform` con contratto JSON: eventi, snapshot profilo, storage, toast, navigazione, posizione, log, profilo/XP/uova.
- [x] `AndroidHuntixPlatform` delega alle chiamate JNI già esistenti (`UnityBridge` non rimosso).
- [x] `WebHuntixPlatform` + `HuntixWebBridge.jslib` + `web/huntix-bridge.js`: localStorage, coda eventi, geolocazione, `SendMessage` inverso. `fetch` verso `/api/unity/events` **solo se** la pagina configura `window.HUNTIX_API` (endpoint backend non ancora creato: Fase 4).
- [x] Migrate i call site di `UnityBridge.cs`: 37 guardie `#if UNITY_WEBGL` aggiunte, **155 righe inserite e 0 rimosse** — i percorsi Android restano byte-identici.
- [x] `build_webgl.sh` copia il glue in `build/webgl/` e inietta in `index.html` il tag script e `window.huntixUnityInstance` (idempotente).
- [x] **Fix iniezione glue (dopo il primo accesso al sito):** il tag `<script src="huntix-bridge.js">` era stato inserito dentro lo `<script>` inline del template Unity; il `</script>` chiudeva anticipatamente il blocco e il codice appariva come testo nella pagina. Ora il glue va nella `<head>`, la rimozione delle vecchie iniezioni è a riga intera (idempotente) e la verifica controlla `glue in head` / `glue fuori inline`.
- [x] **Link del `.jslib`:** `--js-library` era nella riga emcc ma le funzioni venivano eliminate: IL2CPP generava `il2cpp_codegen_resolve_pinvoke` e su WebGL `__dlsym_js` ritorna sempre `0`. `HuntixBuild.BuildWebGL()` aggiunge ora `--additional-defines=FORCE_PINVOKE___Internal___INTERNAL` (chiamata diretta ai simboli JS) e lo rimuove a build finita, così Android resta identico. Verifica: `gzip -dc build/webgl/Build/webgl.framework.js.unityweb | grep HuntixWebInit`.
- [x] **Riflesso uova:** `SendEggToHuntix` invia `EggCapturedInCity` anche da WebGL (guard `#if (UNITY_ANDROID || UNITY_WEBGL)`); il `.jslib` salva `eggId`, rarità, `lat/lng`, luogo in `huntix_eggs` e aggiorna `eggCount`/gems/xp/power nel profilo, con idempotenza per `eggId`.
- [x] **Fix helper `.jslib` (dopo il primo smoke):** Emscripten incorpora solo le funzioni dichiarate dentro `mergeInto`; le helper definite fuori (`HuntixWebBridgeEmit`, `HuntixWebApplyMutation`, `HuntixWebRecordEgg`) venivano eliminate e l'evento uovo lanciava `ReferenceError`. Ora sono funzioni locali dentro `HuntixWebSendEvent`: il framework generato contiene `huntix_eggs` e le tre helper.
- [ ] Verificare parità evento → profilo → ripristino su Android e browser (prova nel browser con profilo/uovo dopo la build).

### Deploy WebGL su `huntix.it` (30/11/2026)
- [x] Backup del vecchio sito (12 file, 92 KB) in `/tmp/opencode/huntix.it-old-site-backup-20261130` **prima** dello svuotamento autorizzato di `/var/www/huntix.it`.
- [x] Causa del reindirizzamento a `camslive.it`: i vhost `huntix.it.conf` e `huntix.it-le-ssl.conf` esistevano in `sites-available` ma non erano abilitati; il vhost di default 80/443 era `camslive.it`. Ora sono abilitati e Apache è stato ricaricato (`configtest: Syntax OK`).
- [x] DNS `huntix.it` e `www.huntix.it` → `82.165.218.56`; whois: dominio `ok`, scadenza **2027-04-13**, registrar `REGISTER-REG`, `Signed: no`.
- [x] Certificato Let's Encrypt `CN=huntix.it` valido dal 13/10/2026 all'**11/01/2027**: programmare il rinnovo prima di quella data.
- [x] Verifica raggiungibilità: `http://huntix.it/` → `301 https://huntix.it/`; `https://huntix.it/` → `200`, `ssl_verify_result=0`.
- [x] Copia degli artefatti WebGL e verifica degli asset chiave dopo il passaggio di `verify_webgl_bridge.py` (16/16 funzioni, marker `huntix_eggs` presente).
- [x] Ripristino delle pagine legali (`privacy.html`, `data-removal.html`, `account-deletion.html`, `support.html`, `style.css`) dal backup, così gli URL già pubblicizzati restano validi.
- [x] Verifica finale: titolo servito `Unity WebGL Player | Huntix`, `loader/framework/wasm/data/glue` rispondono `206`, pagine legali `200`.
- [x] **Peso del client e decompressione:** il browser scarica ~503 MB (`webgl.data.unityweb` 489,5 MB, `webgl.wasm.unityweb` 12,5 MB, framework 85 KB, loader 44 KB, glue 4 KB; ~623 MB una volta decompressi). I vhost inviano `Content-Encoding: gzip` e `Content-Type: application/octet-stream` per `*.unityweb`: il browser decomprime nativamente invece di usare il `Decompression Fallback` JavaScript, che rallentava la barra di caricamento. Resta aperta la Fase 6 (Addressables/CDN) per ridurre il payload iniziale.

### Fase 3 — UI condivisa
- [ ] Portare il **menu** in Unity UI Toolkit (prima schermata di prova: una modifica → APK + browser).
- [ ] Portare profilo, inventario uova, diario “dove l’ho trovata”, impostazioni.
- [ ] Poi migrare a gruppi le 107 schermate Android, mantenendo i vecchi flussi finché la nuova UI non è verificata.
- [ ] Ogni schermata migrata: controllo visivo su Android e browser.

### Fase 4 — Dati e servizi
- [ ] Profilo autorevole lato backend (sostituisce l’uso di `SharedPreferences` come fonte di verità; le preferenze locali restano come cache).
- [ ] Astrazione storage per i ~364 usi di `PlayerPrefs`.
- [ ] Astrazione cache tile: `File`/`Task.Run` → provider browser/Android; CORS sul tile server.
- [ ] Feature flag delle capacità (AR, GPS, notifiche, acquisti) per target.

### Fase 5 — Altri target
- [ ] iOS: stesso `Assets/`, adapter iOS, build in `build/ios/`.
- [ ] Windows/Linux: build standalone from Unity, build in `build/windows/`, `build/linux/`.
- [ ] CI matrix: un commit → tutti i build, con cscheck e Gradle come oggi.

### Fase 6 — Payload e prestazioni
- [x] Separare il primo download: i modelli dello stadio di calcio escono da
  `Assets/Resources` **solo durante la build WebGL** (`HuntixWebGLPayload`),
  vengono pubblicati in un gruppo Addressables remoto (`Huntix WebGL Remoto`,
  LZ4) servito da `/remote/WebGL/` e ripristinati in `finally`. Android non
  cambia percorso.
- [x] Caricamento additivo in `HuntixVenuePack`: preload su WebGL, cache di
  sessione, fallback al `Resources.Load` storico e poi allo stadio procedurale.
  `VenueDirector` attende al massimo 20 s il bundle prima di costruire il venue.
- [x] Misure: nuovo scope `PerfProbe` `remote-pack` e marker `SessionTelemetry`
  `PACK remoto …`. Nessun predefinito di qualità, traffico o chunk toccato.
- [x] Diario uova nel primo blocco: glue nella `<head>`, `huntix_eggs` attivo e
  `GrantEggs` dello stadio (ingresso, tribuna, centro campo con posizione e
  coordinate) invariato: il bundle remoto non sposta il registro uova.
- [x] Peso misurato dopo la build: `webgl.data.unityweb` **224 MB** (era
  489,5 MB, −54%), bundle remoto venue **304 MB**, catalogo locale 593 KB.
  Primo blocco = loader + framework + wasm (13 MB) + data (224 MB): il diario
  uova e il bridge restano dentro questo blocco.
- [x] Deploy su `huntix.it`: `/remote/WebGL/<bundle>.bundle` risponde 200 con
  `Content-Type: application/octet-stream` e `Cache-Control: public, max-age=86400`.
- [x] Barra di avanzamento in `web/huntix-progress.js` (iniettata nella `<head>`
  dal template): prima mostra il download iniziale dal callback del loader Unity,
  poi il pacco remoto tramite l'evento `huntix-progress` emesso dalla nuova
  funzione `.jslib` `HuntixWebProgress` (polling di `PercentComplete` in
  `HuntixVenuePack`). Chiusura su `ready()`/`done()`, errore del loader segnalato
  nella barra. Il testo ricorda che il diario uova è nel primo blocco.
  La barra indica anche i **MB scaricati**: `build_webgl.sh` scrive nel template
  le dimensioni reali dei file (`Build/*`, glue e bundle remoto) e la barra le
  moltiplica per il progresso, mostrando `~X / Y MB` durante il download e i
  MB totali a fine caricamento.
- [x] Resume dei download: il vhost espone `/raw/` (stessi file, senza
  `Content-Encoding`) e `web/huntix-resume.js` avvolge `fetch` solo per
  `.unityweb`/`.bundle`, salvando i chunk in IndexedDB con il loro ETag. Se la
  pagina viene chiusa a metà, riparte con `Range: bytes=N-` e `If-Range`;
  se l'ETag cambia riparte da zero. `config.cacheControl` del loader e' messo a
  `no-store` per non duplicare gli stessi byte nella UnityCache. La barra
  mostra i byte esatti del resume e l'etichetta `già in cache`.
  La configurazione Apache richiesta e' versionata in
  `web/huntix-webgl-apache.conf`. Il path `/raw/` copre anche gli URL relativi
  del template (`Build/...`): la versione 1 del DB, che salvava byte già
  decompressi, viene scartata (`huntix-resume-v2`).
- [x] Velocità di download nella barra: il resume calcola la velocità istantanea
  sugli ultimi 2 secondi e la media della sessione e le manda nell'evento
  `huntix-progress`; `mbps()` le formatta in MB (MiB) con virgola italiana
  (`20,0 MB/s`). Senza resume la velocità è stimata dal progresso del loader
  Unity. `ready()`/`done()` mostrano `· X,Y MB/s medio`. Le etichette
  `diario uova` e `uova stadio registrate` restano: la velocità non sposta il
  registro uova.
- [ ] Verifica runtime in browser del caricamento del venue remoto e delle
  uova con posizione (richiede sessione giocatore).
- [ ] Rivedere costi noti: ~400 auto, ~29 MB texture Quaternius, ~15.700 edifici a Roma.
- [ ] Misurare con `PerfProbe`/`SessionTelemetry` prima di cambiare predefiniti.

---

## 6. Matrice delle capacità per target

| Capacità | Android (oggi) | Browser (WebGL) | Futuro iOS/Desktop |
|---|---|---|---|
| UI/menu | Activity native → da portare in Unity | Unity UI condivisa | Unity UI condivisa |
| Profilo/uova | `SharedPreferences` + JNI | backend + IndexedDB | backend + storage locale |
| GPS | nativo | Geolocation API (con permesso) | nativo / browser API |
| AR | ARCore/AR Foundation | WebXR (funzioni ridotte) o modalità simulata | ARKit / simulazione |
| Notifiche | push native | Web Push | push native |
| Acquisti/ads | Billing + Ads SDK | equivalente web o disabilitato | store equivalente |
| Filesystem | reale | virtuale/IndexedDB | reale |
| Camera | CameraX | getUserMedia | nativo |

**Limite dichiarato:** l’AR del browser non sarà equivalente ad ARCore. È un vincolo della piattaforma, non del modello architetturale.

---

## 7. Riflesso della caccia alle uova

Il gioco è una caccia alle uova: il menu condiviso deve essere il **punto unico** dove si vedono contatore, inventario e diario delle uova su tutti i target.

Proposta da confermare esplicitamente:

- [ ] Un solo ID uovo, una sola scala di rarità `COMMON → UNCOMMON → RARE → EPIC → LEGENDARY` in tutti i target.
- [ ] Ogni uovo registrato con `id`, `rarity`, `tipo`, posizione testuale (es. `casa→cucina→cassetto2`), coordinate quando disponibili e `timestamp`.
- [ ] Un uovo trovato nel browser appare nel profilo Android (e viceversa) senza duplicare premi.
- [ ] Ogni nuova area migrata (menu, profilo, inventario, case) ospita almeno un uovo con posizione registrata.

---

## 8. Criteri di accettazione

1. Una modifica a un file UI in `unity-project/Assets/` è visibile in APK e browser dopo **un solo giro di build**.
2. Non esistono due copie del menu o dell’inventario: il browser non ha un profilo separato dall’APK.
3. Un uovo raccolto in un target è visibile negli altri con la stessa posizione e rarità.
4. Tutti gli artefatti sono prodotti dentro `/root/giochi/huntix/build/` e non sono committati.
5. Nessun sistema esistente è stato rimosso o disattivato senza conferma.
6. Prima di ogni commit: `cscheck`, compilazione Kotlin e controlli previsti dal Mandato §10.

---

## 9. Rischi e decisioni aperte

- **Dimensione build WebGL**: 1,1 GB di asset → serve Addressables/CDN prima di un rilascio pubblico.
- **Prestazioni**: il mondo è già costoso su Android; WebGL2 ha margine inferiore. Misurare, non stimare.
- **107 Activity**: la migrazione UI è il vero costo del progetto; procedere a grouppi, non in un colpo solo.
- **Parità AR/pagamenti**: non garantita in browser;serve una policy esplicita (modalità simulata/disabilitata) approvata dal proprietario.
- **Stato git attuale**: diagnostica AppLog (`4c69c9ad`) e fix stadio (`81afc9fb`) già committati e pushati; la migrazione browser parte da `origin/main` pulito per quanto riguarda il codice. Restano riserializzazioni Unity non committate (`PlayerLocomotion.controller`, `PlayerHero.prefab`, `link.xml.meta`) e log non tracciati: da saldare a parte.
- **Cache di build**: la ricostruzione IL2CPP del 30/11 è stata causata da `rm -rf unity-export.gradle` nello script di build, non da pulizie manuali. Il Mandato §14 vieta di ripeterla; il prossimo intervento allinea anche `build_release.sh`/`HuntixBuild.cs` a percorsi incrementali.

---

## 10. Prossimo passo

1. Verificare la compilazione dei nuovi script (`cscheck` + `CompileCheck` in Unity) e lanciare il primo smoke build WebGL con `./build_all.sh webgl`.
2. Se il compilatore WebGL segnala API non supportate, aggiungere guardie `#if UNITY_WEBGL` **in aggiunta** al codice esistente: nessun sistema rimosso.
3. Eseguire `./build_all.sh` completo (APK + WebGL dallo stesso commit) e chiudere la Fase 1.
4. Fase 2: contratto `IHuntixPlatform` + adapter Android/WebGL, con parità evento → profilo → ripristino e uova con posizione registrata su entrambi i target.
