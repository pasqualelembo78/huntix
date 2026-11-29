# browser.md — Universo Huntix su browser, con un solo codebase

**Stato:** documento di lavoro (bozza), 28/11/2026.
**Decisione già presa:** sì, fattibile. Un solo progetto/progetto logico, più build target. Nessun file di codice è stato modificato per creare questo documento.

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
| Moduli editor installati | Solo `AndroidPlayer` e `LinuxStandaloneSupport`. **Il modulo WebGL non è installato.** |
| Build | `build_release.sh` genera un **AAR Unity** (`app/libs/unityLibrary-release.aar`) per Gradle. Nessuna pipeline WebGL/iOS/Windows. |
| Cartella `web/` | Contiene solo pagine legali (privacy, deletion, loot box odds). Non è un client di gioco. |
| App Android | 107 Activity, 281 file Kotlin. UI nativa: menu/profilo/inventario non esistono in un browser. |
| Bridge | `Assets/Scripts/Bridge/UnityBridge.cs`: centinaia di chiamate `AndroidJavaClass` sotto `#if UNITY_ANDROID`. In WebGL compilano vuote (`SaveData` no-op, `LoadData` → `{}`). Il flusso inverso usa `UnitySendMessage` da `StoreUnityBridge.kt`. |
| Dati locali | ~364 usi di `PlayerPrefs`; cache tile con `System.IO.File.Exists` e `Task.Run` (`TileClient.cs`, `ChunkManager.cs`). |
| Asset | ~1,1 GB in `Assets/` (Art 390 MB, ThirdParty 355 MB, Resources 184 MB, ALP 100 MB). |
| Server | `backend/traffic/tile_server.py` espone già `/api/tiles`; backend preprocessing separato. |

**Conseguenza:** spuntare “WebGL” in Build Settings non basta. Il lavoro vero è portare UI e servizi dietro un contratto comune.

---

## 4. Architettura target (un solo codebase)

```
/root/giochi/huntix/
├── unity-project/Assets/          ← UI, gameplay, dominio: UNICA copia del codice
│   ├── UI/                        ← menu/profilo/inventario/diario in Unity UI Toolkit
│   ├── Domain/                    ← profilo, uova, rarità, eventi (logica pura C#)
│   └── Platform/
│       ├── IHuntixPlatform.cs     ← contratto JSON unico (eventi + snapshot)
│       ├── AndroidAdapter.cs      ← avvolge il bridge JNI esistente (non rimosso)
│       ├── WebAdapter.cs          ← .jslib → JS → API backend + IndexedDB/localStorage
│       ├── IosAdapter.cs          ← futuro
│       └── DesktopAdapter.cs      ← futuro (Win/Linux)
├── app/                           ← shell Android sempre più sottile (permessi, servizi)
├── backend/                       ← profilo autorevole, uova, tile, sync
├── build_release.sh               ← rimane per Android; esteso, non sostituito
├── build_all.sh                   ← NUOVO: un comando, tutti i target
├── build/android/                 ← artefatto APK/AAB (generato, gitignorato)
├── build/webgl/                   ← artefatto browser (generato, gitignorato)
├── build/ios/ build/windows/ build/linux/   ← futuri (generati, gitignorati)
└── browser.md                     ← questo documento
```

Principio: **Unity è lo strato di presentazione condiviso**. Le Activity Android esistenti restano finché non migrate; man mano che una schermata diventa Unity UI, la stessa schermata appare in tutti i target senza riscriverla.

---

## 5. Piano di lavoro per fasi

### Fase 0 — Baseline e sicurezza
- [ ] Confermare questo documento come piano approvato.
- [ ] Backup completo prima di toccare il codice (come già fatto per la diagnostica).
- [ ] Tenere separato il lavoro non committato su AppLog/`[HOUSE_DIAG]` (non mischiarlo con la migrazione).
- [ ] Installare il modulo WebGL per Unity 2022.3.52f1.

### Fase 1 — Build unico, stessa cartella
- [ ] Aggiungere `build_all.sh` che invoca i build target e scrive in `build/<target>/`.
- [ ] Mantenere `build_release.sh` e il flusso AAR Android intatti.
- [ ] Aggiungere le cartelle `build/*` a `.gitignore` (artefatti non committati).
- [ ] Primo smoke build: APK + WebGL dallo stesso commit.

### Fase 2 — Bridge universale (additivo)
- [ ] Definire `IHuntixPlatform` con contratto JSON: eventi, snapshot profilo, storage, toast, navigazione, posizione, log.
- [ ] `AndroidAdapter` delega alle chiamate JNI già esistenti.
- [ ] `WebAdapter`: `.jslib` + JS glue + `fetch` verso backend; cache in IndexedDB.
- [ ] Migrate i call site gradualmente da `UnityBridge` all’interfaccia, senza cancellare `UnityBridge.cs`.
- [ ] Verificare parità evento → profilo → ripristino su Android e browser.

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
- [ ] Addressables/CDN per non scaricare 1,1 GB in un colpo solo.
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
- **Stato git attuale**: diagnostica AppLog/`[HOUSE_DIAG]` non ancora committata; va saldata separatamente prima di iniziare la Fase 0.

---

## 10. Prossimo passo

In attesa di conferma del proprietario: Fase 0 (backup + modulo WebGL + baseline) e Fase 1 (`build_all.sh` con output in `build/`). Nessun file di codice viene toccato finché non dai il via.
