# Report — Case visitabili collegate a edifici OSM reali (25/11/2026)

Obiettivo: almeno **una casa realmente visitabile** in Huntix, associata a un
edificio OSM reale, con ingresso/uscita, interni arredati con asset gratuiti
verificati, collisioni, navigazione e uova nascoste, più un sistema riutilizzabile.

Branch `integrazione-open-source`; Unity **2022.3.52f1**, URP **14.0.11**.
Nessun aggiornamento di Unity, nessuna modifica al wire geo/graph,
`TileClient.CacheVersion` resta **5**.

---

## 1. Asset trovati

Sono state verificate le quattro fonti richieste e alcune alternative:

| # | Asset | Fonte | Esito |
|---|---|---|---|
| A | DOLLHOUSE - FREE - Modular Low Poly Interiors | Unity Asset Store (FForgeWorks) | trovato, **non scaricato** |
| B | House Interior - Free | Unity Asset Store (nappin) | trovato, **non scaricato** |
| C | Cozy Interiors + Builder: 339 Models (URP) | SENDU, itch.io | **FBX+PNG importati**; kit Unity escluso |
| D | Cozy Home Interiors | 3dassets.dev | **scaricato e usato** |
| D1 | Bedroom and Living Room Furniture | 3dassets.dev | scaricato, non usato |
| D2 | Fitted Kitchen and Bathroom Builder | 3dassets.dev | scaricato, non usato |
| E | Kenney Furniture Kit 2.0 | kenney.nl | scaricato, non usato |
| — | Quaternius Ultimate House Interior, KayKit Furniture Bits, Poly Pizza, OpenGameArt | varie | scartati (vedi punto 3) |

Dettagli con URL, licenze e date in `/tmp/opencode/research/interiors/RISULTATI.md`
(ricerca isolata in `/tmp`, prima di qualsiasi modifica al repository).

## 2. Asset scaricati e importati

- Pack **D — Cozy Home Interiors**: 129 GLB, 3.616.296 byte, scaricato via API
  `https://3dassets.dev/api/v1/packs/cozy-home-interiors`.
- **43 modelli** selezionati e convertiti in FBX in
  `unity-project/Assets/Resources/HouseInteriors/CozyHome/` (pareti, porte,
  finestre, pavimenti, soffitti, scale, divano, poltrona, tavoli, letto,
  armadio, frigo, forno, lavello, vasca, doccia, WC, lampade, tende, piante).
- Ogni FBX ha il proprio `.meta`; **nessuna texture PNG** è stata importata:
  i GLB contengono solo colori PBR di base, ricreati con materiali URP/Lit.
- Conversione ripetibile con `scripts/house_assets_import.py`: i GLB usano
  `KHR_mesh_quantization`, che assimp interpreta male (vertici/bounds enormi);
  lo script dequantizza i vertici (SHORT normalizzato /32767), applica le
  matrici dei nodi glTF, scrive OBJ+MTL e poi converte con assimp 5.2.

### Contestazione sull'APK e import del kit completo (25/11/2026)

L'utente ha contestato — correttamente — che l'APK fosse cresciuto di soli
**327.720 byte** (201.473.302 → 201.801.022 byte) dopo il primo import: i 43 FBX
CC0 pesano 3,50 MiB ma **non importano texture**, quindi una volta compressi da
Unity e condivisi a runtime l'impatto sul pacchetto è minore del previsto. Il
sospetto era fondato: i progetti completi con materiali, atlas e prefab non
erano entrati.

Dopo la scelta esplicita dell'utente (**"Importa kit SENDU FBX+PNG"**) il kit
**C** è stato importato davvero:

- ZIP sorgente `cozy_interiors_models_fbx_glb.zip` (8.850.757 byte), scaricato
  legalmente senza account né pagamento da https://sendudev.itch.io/cozy-interiors.
- **339 FBX** engine-agnostic in
  `unity-project/Assets/Resources/HouseInteriors/Sendu/FBX/<Stanza>/` (10 stanze:
  Shell, Bedroom, Kitchen, Living, Bakery, Cafe, Office, Bathroom, Kids, Decor).
- **20 PNG** (4 palette `CI_Theme_*.png` + 16 pattern `CI_Pattern_*.png`) in
  `.../Palettes/` e `.../Patterns/`; la cartella completa pesa **~13 MiB**.
- `README_models.txt` originale conservato accanto agli asset come prova della
  licenza. Ogni file ha il proprio `.meta`.
- Import ripetibile con `scripts/sendu_assets_import.py` (riusa il template
  `ModelImporter` di `house_assets_import.py`; per le palette imposta filtro
  Point, niente mipmap, `alphaIsTransparency: 0` perché l'alpha è smoothness).
- Il kit non è solo "sul disco": **32 modelli reali** sono istanziati a runtime
  nella casa (verificato che i 32 file esistano, non solo che il codice compili).
- **Esclusi** solo shader, script, prefab, layout e scene del kit Unity:
  richiedono Unity 6000.6+ / URP 17.6+, incompatibili con 2022.3 / URP 14.0.11.
  I materiali sono ricreati con URP/Lit e la palette 8x8 celle da 32 px.

## 3. Asset scartati (e perché)

- **A DOLLHOUSE** e **B House Interior**: download solo tramite account Unity
  Asset Store, nessun URL anonimo. **Non scaricati**, nessun tentativo di bypass.
  A dichiara Unity 6000.4.2 (> 2022.3); B dichiara 2021.3.45 ma non è verificabile
  senza il file.
- **Solo il kit Unity di C SENDU**: i suoi shader custom (`CozyInteriors/Soft`,
  `/Emissive`, `/Glass`, `/Grid`), script, prefab, layout e scene richiedono
  **Unity 6000.6+ / URP 17.6+**, incompatibili con la 2022.3, quindi **non
  importati**. I FBX engine-agnostic e le PNG, invece, **sono importati** (punto 2).
  La licenza è gratuita commerciale **personalizzata, non CC0**: consente il
  shipping nel gioco finito ma vieta la rivendita/condivisione dei sorgenti.
- **Quaternius Ultimate House Interior**: download fallito per quota Google
  Drive esaurita. **KayKit Furniture Bits**: checkout con email e indirizzo di
  fatturazione obbligatori. **Poly Pizza / OpenGameArt**: licenze non
  verificabili in modo autorevole (404 / 403). Nessun download, nessun account,
  nessun pagamento, nessun asset piratato.

## 4. Licenze

- **CC0 1.0 Universal** per i 43 modelli D:
  https://creativecommons.org/publicdomain/zero/1.0/. Attribution non richiesta.
  Originale dichiarato: 3D Assets / 3dassets.dev, generato con Claude Fable 5.1.
- **Licenza commerciale gratuita non CC0** per il kit C SENDU: permette
  esplicitamente il shipping dentro un gioco/app finito, **non richiede
  attribuzione** e vieta solo la rivendita/condivisione dei sorgenti e l'uso
  come training data ML. Testo integrale in
  `unity-project/Assets/Resources/HouseInteriors/Sendu/README_models.txt`.
  In Huntix gli asset viaggiano solo dentro l'APK, mai come file separati.
- Assimp 5.2 usato solo come strumento locale di conversione, nessun suo codice
  copiato. Documentazione aggiornata in:

- `unity-project/Assets/ThirdPartyLicenses.md` (nuova sezione "Case visitabili");
- `THIRD_PARTY_NOTICES.md` (nuova sezione "Case visitabili OSM");
- questo report.

## 5. File creati

**Script Unity** in `unity-project/Assets/City/Scripts/Interior/Visit/`:

- `VisitInteriorRegistry.cs` — catalogo configurabile (id OSM → casa), con
  tipologie riusate da `UniversalInteriorRegistry.Kinds`;
- `HouseInteriorState.cs` — visite/uova persistenti, evento bridge ed export;
- `HouseSlot.cs` / `HouseSlot` — slot serializzati normalizzati sull'impronta;
- `HouseEggSpot.cs` — nascondiglio uovo con luogo testuale;
- `VisitInteriorDecorator.cs` — arredamento CC0, paratie, luci, collider, innesto SENDU;
- `SenduInteriorDecorator.cs` — 32 arredi SENDU con palette, LOD1 disattivato,
  zero collider e quarto nascondiglio;
- `VisitInteriorManager.cs` — hook ingresso/uscita, indizio italiano, dedup uova.

**Editor**: `unity-project/Assets/Editor/HousePrefabSetup.cs` (genera
`Resources/HouseInteriors/CasaVisitabileCC0.prefab`).

**Altro**: `scripts/house_assets_import.py`, `scripts/sendu_assets_import.py`,
`backend/test_unity_visit_houses.py`, tutti i `.meta` dei nuovi file, 43 FBX CC0,
339 FBX e 20 PNG SENDU.

## 6. File modificati (innesti additivi)

- `InteriorGenerator.cs`: chiamata a `VisitInteriorDecorator.Decorate(...)` a
  **fine** `BuildInterior`, dopo i tre builder esistenti; `SetOsmId`.
- `BuildingEntrance.cs`: campo `osmId`.
- `BuildingPlacer.cs`: id OSM sull'ingresso, nome casa, bypass budget 8 ingressi.
- `ChunkBuilder.cs`: priorità della casa configurata prima del taglio a 320
  edifici e della rimozione vicino ai POI.
- `InteriorManager.cs`: hook `OnEntered` / `OnExited` (due punti di uscita).
- `Game.cs`: prompt `ENTRA IN CASA`; le altre porte restano `NEGOZIO`/`APRI`.
- `ContainerEgg.cs`: uova esplicite sui tre `HouseEggSpot`, dedup all raccolta.
- `CityWorldSync.cs`: campo `houseVisitState` in export/import.
- `app/.../UnityIpc.kt`, `Bridge.kt`, `CityStateSync.kt`: evento e mirror Android.
- `unity-project/Assets/Editor/HuntixBuild.cs`: genera il prefab in build.

**Conservati**: `InteriorGenerator`, `ShopInteriorBuilder`,
`ShopPrefabInstaller`, `UniversalInteriorBuilder`, `UniversalInteriorState`,
prefab `NegozioProntoCC0`, budget 8 ingressi per chunk, `CacheVersion = 5`.
Nessun sistema funzionante sostituito o disattivato.

## 7. La casa

Prefab `CasaVisitabileCC0` con **4 stanze**: soggiorno (divano, poltrona,
tavolino, TV, libreria, tappeto, lampada, pianta), cucina (piano cottura, forno,
frigo, lavello, cassetti, tavolo da pranzo, isola), camera (letto matrimoniale,
comodini, armadio, cassettiera, tappeto), bagno (vasca, doccia, WC, lavandino,
portasciugamani). Pareti, porte, finestre, tende, pavimenti legno/piastrelle,
soffitti e illuminazione (lampade e stringhe luminose) sono modelli CC0 reali.

Sopra questo livello si AGGIUNGONO **32 arredi SENDU reali** texturizzati con la
palette `CI_Theme_Honey` (soggiorno, cucina, camera, bagno): sideboard, pouf,
tappeto rotondo, lampade, piante, cassetti da cucina, bollitore, specchio,
comodini, cesto, asciugamani e altri oggetti dei kit FBX. I FBX conservano i
figli `_LOD0`/`_LOD1`: il secondo è disattivato a runtime per non disegnare due
volte la stessa mesh. I materiali URP/Lit sono condivisi e creati a runtime.

Le paratie interne hanno **due varchi da ~2,2 m** (`gap = 1.1f` per lato) e i
mobili **non hanno collider**: la navigazione in terza persona usa solo guscio,
pavimento e paratie (layer 8 `BuildingLayer`, escluso da `GroundSnapper`, per
non interferire con lo snap del player). Luci e materiali URP/Lit condivisi.

## 8. Edificio OSM associato

- **id OSM**: `204023010` (`building=yes`), dichiarato solo in
  `VisitInteriorRegistry`; tutti gli altri edifici conservano il comportamento
  precedente.
- **centro**: `[41.90601, 12.49579]`; **impronta**: `[21.3, 13.5]` m;
  **rotazione**: 318°.
- **chunk** `(878, 619)`, **tile** `IT_087_061`, circa **360 m** dallo spawn Roma.
- Nessuna modifica a geo/graph o al formato tile: la casa è un livello sopra
  l'interno universale già generato dal sistema esistente.

## 9. Ingresso e uscita

Flusso invariato: trigger porta → tap su `ENTRA IN CASA` →
`BuildingEntrance.Interact()` → fade → `BuildInteriorNow()` →
`InteriorTeleport.Move(...)` (unico teletrasporto consentito, con guardie NaN)
→ `InteriorManager.MarkInside` → hook `VisitInteriorManager.OnEntered`.
Uscita: `ESCI` → `InteriorManager.ExitInterior()` → `ExitPrefabRoutine` →
`PrefabExitLocal`, ripristino fuori soglia senza sovrapposizioni. Il singolo id
configurato non consuma il budget di 8 porte per chunk e non viene tagliato dal
limite 320 edifici, senza togliere porte agli altri edifici.

## 10. Riflesso della caccia alle uova (Mandato)

**Quattro** nascondigli reali, con posizione testuale stabile: tre sui
contenitori CC0 e il quarto sul cassetto SENDU della cucina:

| feature id | luogo |
|---|---|
| `casa-cucina-cassetto2` | `casa→cucina→cassetto2` |
| `casa-camera-armadio` | `casa→camera→armadio` |
| `casa-bagno-lavandino` | `casa→bagno→lavandino` |
| `casa-cucina-cassetto-sendu` | `casa→cucina→cassetto-sendu` |

Le uova sono create da `ContainerEgg` sui `HouseEggSpot`, tipo `EggType.Edificio`,
rivelate per prossimità e raccolte con il normale mini-gioco `EggController`
(ricompensa, Bestiario e profilo). `EggCapturedInCity` porta lat/lng e
`containerEggKey` stabile. `HouseInteriorState` traccia solo le uova **raccolte**
(mai quelle nascoste), così un rebuild o un restore non impedisce la raccolta.

## 11. Ponte Android ↔ Unity

- Nuovo evento whitelistato `HouseVisitChanged` in `UnityIpc.APP_EVENTS`;
  payload `{key, osmId, kind, label, visits, lastTs}`.
- Router `Bridge.kt` → `CityStateSync.onHouseVisit()`; mirror Salvato in
  `SharedPreferences` chiave `city_house_visits_v1`.
- Snapshot `CityWorldSync.houseVisitState` con `{houses:[...],eggs:[...]}`,
  unito in Android con merge **non distruttivo** (conteggio/timestamp più
  recenti vincono; le uova raccolte non rinascono).
- Report Android: `houseVisits`, `houseEggs`, `houseVisitSnapshot`.
- Stesso snapshot bidirezionale già usato dai sistemi esistenti: nessun canale
  di salvataggio parallelo.

## 12. Sistema riutilizzabile ed estensibile

Aggiungere una casa, un bar, un ristorante, un ufficio, un hotel, una palestra o
una concessionaria richiede **una sola `Spec`** in `VisitInteriorRegistry`,
senza toccare geo/graph, player o builder. Le categorie riusano
`UniversalInteriorRegistry.Kinds`. Il decorator carica il prefab da `Resources`,
quindi non serve rete a runtime.

## 13. Backup e sicurezza

Prima di ogni modifica è stato creato il tag **`pre-visible-houses`** su HEAD
`9874d15b`. Nessun push. Le 6 cancellazioni preesistenti di `docs/huntix_log_*`
e i 2 log untracked sono stati lasciati intatti e **non** inclusi nel commit.

## 14. Errori riscontrati e corretti

- **Quantizzazione GLB**: assimp produceva bounds errati; risolto con
  dequantizzazione esplicita nello script di importazione.
- **Incompatibilità kit Unity SENDU**: shader/script/prefab esclusi per
  Unity/URP troppo nuovi, senza forzare l'import. I FBX/PNG engine-agnostic
  invece sono stati importati e usati con materiali URP/Lit ricreati in codice.
- **APK cresciuto troppo poco dopo il primo import**: non era un errore di
  build ma una scelta incompleta di asset (43 FBX senza texture); corretta
  importando il kit SENDU completo e documentando i numeri reali nel punto 2.
- **Conteggio slot SENDU**: il test ne attendeva 31, il decorator ne ha 32;
  verificato che tutti i 32 FBX esistono su disco e allineato test e docs.
- **Due asserzioni di test troppo rigide** (metodi su due righe): corrette per
  verificare la presenza del comportamento, non la formattazione del sorgente.
- Nessun errore di compilazione C# riportato da `cscheck`.

## 15. Test eseguiti e superati

- `python3 -m unittest discover -s backend -p 'test_unity_*.py'` →
  **Ran 222 tests — OK** (4 nuovi test SENDU + 4 test di accesso deterministico
  in `test_unity_visit_houses.py`).
- `cd backend/preprocessing/cscheck && ./check.sh` → **CSCHECK OK**, solo
  warning preesistenti (196-198 a seconda della passata), nessun errore nuovo.
- `./gradlew :app:compileReleaseKotlin --offline` → **exit 0** (pulsante
  `CASA 🏡` e ponte `navigateToHouse` compilano).
- Build release completa avviata con `SKIP_MAP_UPDATE=1 SKIP_INSTALL=1
  FORCE_UNITY_AAR=1 ./build_release.sh --auto`; esito in appendice.

I test statici verificano: 43 FBX CC0 con `.meta` e nessuna texture, **339 FBX e
20 PNG SENDU con `.meta`**, palette senza mipmap, 32 slot SENDU con i relativi
FBX realmente presenti su disco, licenza non CC0 documentata, id OSM e
etichetta, 4 stanze, **4 nascondigli**, decorator additivo e collider solo sulle
paratie, innesto dopo i builder esistenti, prompt e hook ingresso/uscita, dedup
uova, evento e snapshot bridge, prefab generato in build, conservazione dei
sistemi esistenti e `CacheVersion = 5`.

## 16. Test NON eseguibili in questo ambiente

- **Nessun device o emulatore Android locale**: non sono stati eseguiti test
  visivi, percezione audio, FPS/RAM reali né restore su device.
- **Nessuna sessione Unity Editor interattiva**: il posizionamento dei 43 slot
  CC0 e dei 32 slot SENDU è verificato staticamente (test e prefab), non a occhio
  in scena.
- Nessun test di build su dispositivo fisico o di prestazioni di rendering.
  Questi verdict non sono dichiarati come superati.

## 17. Android e performance

- 43 mesh FBX CC0 senza texture; in più 339 FBX e 20 PNG SENDU in `Resources`
  (di cui 32 modelli e una palette 256x256 usati nella casa), materiali URP/Lit
  condivisi e texture con mipmap disattivate. Per semplicità lampade/fuoco e
  vetro usano lo stesso materiale opaco della palette: non sono stati creati
  materiali emissivi/trasparenti dedicati.
- Nessun collider sui mobili: il costo fisico resta quello del guscio esistente.
- I `_LOD1` duplicati dei FBX SENDU vengono disattivati a runtime. Nessun test
  FPS/RAM su device è stato eseguito: il costo reale non è dichiarato.
- Arredamento costruito solo per l'edificio configurato, non per tutti; il
  decorator è un no-op sugli altri id OSM.
- Nessuna rete a runtime (`Resources.Load`), nessun Json.NET, nessun Guid.
- Lo stato viaggia nello snapshot esistente: nessun payload aggiuntivo per
  frame, solo un campo in più nel salvataggio.

## 18. Istruzioni di test (in italiano)

1. Avviare l'app e aspettare la generazione della città di Roma.
2. Aprire Menu → Mappa → **CASA (1)** → **Casa di Roma** → **TELEPORTA** (o
   **FRECCETTA**), oppure raggiungere l'edificio OSM `204023010` a ~360 m dallo
   spawn: comparirà il prompt **ENTRA IN CASA** invece di **APRI**. Vedi §21.
3. Toccare **ENTRA IN CASA** e attendere il fade: si entra in soggiorno.
4. Camminare nei due varchi: cucina, camera e bagno sono navigabili; i mobili
   non bloccano il passaggio.
5. Avvicinarsi a cassetto della cucina, cassetto SENDU della cucina, armadio
   della camera e lavandino del bagno: appare un uovo; raccoglierlo con il
   normale mini-gioco.
6. Toccare **ESCI**: si torna fuori dalla porta, senza sovrapposizioni.
7. Riavviare l'app: visite e uova raccolte devono essere conservate nello
   snapshot Android; i nascondigli già svuotati non devono rinascere.
8. Verificare nel report bridge i campi `houseVisits`, `houseEggs` e
   `houseVisitSnapshot`.

## 19. Prossimi passi

- Verifica visiva su device Android reale (layout, luci, navigazione, audio).
- Misurazione FPS/RAM con `PerfProbe` confrontando casa dentro/fuori.
- Aggiungere una seconda `Spec` (per esempio un bar o una concessionaria) per
  validare l'extendibilità del registro senza nuove modifiche ai builder.
- Valutare LOD/occlusion culling per le case future se il numero di `Spec`
  dovesse crescere.
- Test di restore su device con cache fredda e chunk rigenerati.

## 20. Stato del repository

Tag `pre-visible-houses` preservato; modifiche divise in commit logici in
italiano: `907b548d`, `bbfda017`, `8d0296d0`, `14c1dfdd`, `743cde3c`,
`c0e26eb0`, `75dc889f` (asset/licenze, sistema casa, bridge Android, kit
SENDU, arredi e uova, test/report). Nessun push. Le cancellazioni preesistenti
dei log e i file untracked estranei non sono stati toccati. Vedi l'appendice
per l'esito finale della build.

---

## 21. Indicazioni precise di accesso (senza girare a vuoto)

### 21.1 Casa visitabile — Roma, Via Flavia 3

- **Indirizzo reale (reverse geocoding OSM/Nominatim dell'edificio):**
  `50 Kalo di Ciro Salvo, 3, Via Flavia, Sallustiano, Municipio Roma I,
  Roma Capitale, Lazio, 00817, Italy` (nodo OSM `10117169999`).
- **Centro edificio OSM `204023010`:** `41.90601, 12.49579`.
- **Porta (punto da raggiungere):** `41.906056, 12.495734` — lato **nord-ovest**
  dell'impronta (rotazione `318°`, ~6,9 m dal centro). Dalla porta le strade più
  vicine sono Via Flavia / Via Mario Pagano / Via Antonio Salandra (~39 m),
  Via Aureliana (~41 m) e Via Venti Settembre / Via Pastrengo (~53 m);
  Via Giosuè Carducci / Via Silvio Spaventa sono ~86 m a nord-ovest.
- Dallo spawn predefinito di Roma (`41.9028, 12.4964`) la casa è a **~360 m**,
 bearing ~**352°** (quasi a nord).

**Procedura in gioco (deterministica):**

1. Menu **hamburger** → **Mappa** (oppure tap sulla minimappa).
2. In alto nella lista categorie scegli **CASA (1)** → **Casa di Roma**.
3. Scegli **TELEPORTA** per arrivare direttamente sulla soglia, oppure
   **FRECCETTA** per farsi guidare dalla bussola e dal marker rosso in minimappa.
   Sulla minimappa la casa ha anche il toggle arancio **A**.
4. Una volta sulla porta compare il prompt **`ENTRA IN CASA`**: toccalo per
   entrare in soggiorno. Le uova sono in cucina (2), camera e bagno.
5. **ESCI** riporta fuori dalla stessa porta.

**Dal lato Android:** nella mappa cittadina (`CityMapActivity`) c'è il pulsante
**CASA 🏡**: legge le coordinate della porta dallo snapshot
`houseTargets` (`city_house_visits_v1`/snapshot city) e le invia a Unity con
l'evento `navigateToHouse`, che imposta la stessa freccetta della bussola.

**Correzione del ponte (dopo controllo su emulatore).** `CityWorldSync.cs`
serializza `houseTargets` e `venueTargets` come campi `string` (JsonUtility non
supporta array annidati): nello snapshot salvato il valore è quindi una stringa
che contiene un `JSONArray`, non un array. Il vecchio lettore Android usava
`soptJSONArray` e otteneva un array vuoto, perciò il pulsante `CASA 🏡` (e anche
`STADIO 🏟️` / `IPPODROMO 🏇`) rispondeva «Apri prima MiCittà per sincronizzare la
casa» anche con snapshot già presente. `CityStateSync.snapshotArray(context,
key)` ora accetta **entrambe** le forme (array nativo e stringa JSON) per
`houseTargets` e `venueTargets`, e usa lo stesso helper per i flag del report.
Nessuna modifica a Unity, alle geo, agli snapshot esistenti o alla cache tile.

**Seconda correzione dello stesso ponte (coordinate venue a 0).** Con lo
snapshot reale, `JSONArray(venueTargets)` continuava a fallire: Unity
(`VenueRegistry.TargetsJson`, riga 237) chiude la riga con `"\"}"` anche quando
l'ultimo campo è il numero `lng`, quindi il testo è `..."lng":16.84"}` invece
di `..."lng":16.84}`. L'array veniva rifiutato tutto e `STADIO 🏟️` /
`IPPODROMO 🏇` cadevano sul fallback di categoria con **`lng:0`** (navigazione
verso Greenwich). Lo stesso `snapshotArray` ora rimuove la virgolette in eccesso
solo dopo i numeri dei campi noti (`lat`, `lng`, `centerLat`, `centerLng`) prima
di parsare; le stringhe con virgolette legittime (es. il campo `name`) restano
intatte. Anche questa correzione è solo lato Android.

### 21.2 Rampe del parcheggio sotterraneo — Roma

Le rampe sono POI sintetici deterministici generati nella tile `IT_087_061`
(`_synth_ramps` in `osm_italy_processor.py`), non ingressi reali verificati sul
terreno: i nomi delle strade sotto riportati sono il **reverse geocoding del
punto POI**, usato solo come riferimento stradale.

| POI (nome in gioco) | Coordinate | Riferimento reale | Distanza dallo spawn |
|---|---|---|---:|
| `Entrata Parcheggio Ovest` | `41.900784, 12.487759` | Traforo Umberto Primo, Trevi — la più vicina | ~750 m, bearing ~253° |
| `Entrata Parcheggio Est` | `41.886944, 12.440404` | Via Leone Tredicesimo 75, Municipio Roma XII | ~5,0 km, bearing ~249° |
| `Entrata Parcheggio Nord` | `41.860054, 12.470354` | Ponte Guglielmo Marconi / Viale Guglielmo Marconi, San Paolo | ~5,2 km, bearing ~204° |
| `Entrata Parcheggio Sud` | `41.834878, 12.456074` | Via del Mare, EUR | ~8,3 km, bearing ~204° |

**Procedura in gioco:** Menu → **Mappa** → **SOTTERRANEO (4)** → scegli la rampa
→ **TELEPORTA** o **FRECCETTA**. In minimappa il filtro è **R**; il cartello sul
POI dice `SOTTERRANEO` e il prompt HUD `SOTTERRANEO - <nome rampa>`. Toccando
si apre `PARCHEGGIO SOTTERRANEO` con **ENTRA** (3 livelli a 0 / −4 / −8 m).
Questo sistema era già presente: non è stato modificato in questo filone.

### 21.3 Copia della casa a Foggia + metro vicina (richiesta "più facile per me")

Scelta: **copia, non spostamento**. Roma resta la seconda `Spec` del registro,
byte per byte intatta; Foggia è la prima e diventa la destinazione predefinita.

| Dato | Valore |
|---|---|
| Indirizzo | **53, Via Silvio Pellico, Foggia, Puglia, 71122, Italia** |
| Edificio OSM | `405228771` (`building=yes`, 6 livelli) |
| Centro edificio | `41.4530382, 15.5346125` |
| Porta usata come destinazione | `41.4530015, 15.5344424` (lato ovest, verso Via Silvio Pellico) |
| Tile | `IT_082_087` (già presente sul server, **nessuna rigenerazione**) |

Il pulsante Android **CASA 🏡** e il fallback Unity `navigateToHouse` puntano
ora a Foggia (`DefaultOsmId = 405228771L`). **Roma resta selezionabile**
dall'elenco `houseTargets` passando `osmId = 204023010L` a `goToHouse(...)`:
nessuna funzione o destinazione è stata rimossa.

**Riconoscibilità della casa — faro tipo uovo.** `HouseBeacon` aggiunge alle
sole case configurate (Foggia e Roma) un alone sferico + un fascio + una luce
puntuale che **pulsa come le uova** (`Mathf.Sin(Time.unscaledTime…)`), senza
collider e senza toccare i materiali condivisi. È agganciato al **chunk root non
scalato**: il transform dell'edificio ha scala non uniforme e avrebbe deformato
l'alone. Nessun cambio di prefab o di asset.

**Rampe "metropolitana" vicino a casa** (POI di gioco deterministici in
`MetroRampRegistry.cs`, non ingressi metro reali verificati). Stanno nel codice,
non nelle geo: **nessun `poi_overrides.json`, nessun bump di
`TileClient.CacheVersion`, nessun ri-download della cache tile**. Le tre rampe
già presenti a km di distanza nella tile restano intatte.

| POI (nome in gioco) | Coordinate | Distanza dalla porta casa |
|---|---|---:|
| `Metro Foggia · Via Silvio Pellico` | `41.4530955, 15.5341185` | ~30 m |
| `Metro Foggia · Via Fratelli Biondi` | `41.4533700, 15.5346000` | ~40 m |
| `Metro Foggia · Piazza Filippo Turati` | `41.4526000, 15.5357000` | ~114 m |

In gioco: cartello e prompt dicono `METROPOLITANA - <nome>`, l'UI dice
`METROPOLITANA` / "Vuoi entrare in metropolitana?"; il vecchio parcheggio
sotterraneo resta `SOTTERRANEO` e invariato.

**Riflesso della caccia alle uova (Mandato).**

- Ogni casa ha le **proprie** uova: `VisitInteriorRegistry.EggId(osmId, baseId)`
  prefissa l'id con l'OSM per Foggia e le case future. Roma conserva gli id
  storici (`legacyEggIds = true`), quindi i salvataggi esistenti non vedono le
  uova rimontare. Nessun premio duplicato tra le due case.
- **Uovo della metropolitana**: alla prima entrata in ogni rampa Metro viene
  piazzato un uovo-indizio (`GrantAuditEgg("metro-foggia-<id>", …)`); guardia
  `PlayerPrefs` per rampa e profilo, quindi **una sola volta**. Il luogo
  testuale è `Foggia→metropolitana→<nome> (<lat>,<lng>)` e le coordinate GPS
  viaggiano nel solito canale `FeatureEggHidden` + `EggJournal`, senza nuovi
  formati.

Verifiche di questo filone: `cscheck` (**HUNTIX_FULL**) OK e
`python3 -m unittest discover -s backend -p 'test_*.py'` **295 test OK**.
Build release finale con le correzioni del ponte
(`SKIP_MAP_UPDATE=1 SKIP_UNITY_AAR=1 ./build_release.sh --auto`, AAR Unity
preesistente riutilizzato perché le fonti Unity non sono cambiate): **riuscita**
(`BUILD SUCCESSFUL in 6m 24s`, firma verificata). APK firmato in
`app/build/outputs/apk/release/app-release-signed.apk`
(**204.796.529 byte**, SHA-256
`a344a90108a99cac049e954f07251062fcf4de0c72ac35e839e37748a2fe73af`).

**Controllo su emulatore (Android 15 headless, `emulator-5556`).** APK installato
con `install -r`, snapshot di prova `city_sync_prefs.xml` ripristinato, MiCittà
avviata online fino a `CityReady`, poi mappa Android e pulsanti:

- **CASA 🏡** → `navigateToHouse` con
  `{"lat":41.4530015,"lng":15.5344424,"label":"Casa di Foggia"}`, log Unity
  `[GameManager] navigazione casa da Android: Casa di Foggia (41.4530015,15.5344424)`.
- **STADIO 🏟️** → `navigateToVenue` con
  `{"id":"stadio-osm-28693751","kind":"stadio","label":"Stadio San Nicola","lat":41.08473205566406,"lng":16.840084075927734}`
  (prima della correzione il payload aveva `lng:0`).
- **IPPODROMO 🏇** → `navigateToVenue` con
  `{"id":"ippodromo-osm-1238289735","kind":"ippodromo","label":"Triggiano","lat":41.077823638916016,"lng":16.895492553710938}`.

Nessuna cache tile toccata, nessuna geo rigenerata, nessun bump di
`TileClient.CacheVersion`, Roma intatta.

---

## Appendice — esito build

Build release completa eseguita con
`LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 SKIP_MAP_UPDATE=1 SKIP_INSTALL=1
FORCE_UNITY_AAR=1 ./build_release.sh --auto`:

- **`BUILD SUCCESSFUL in 4m 46s`** (export Unity) e **`BUILD SUCCESSFUL in 5m 7s`**
  (assembleRelease) — build finale dopo il waypoint casa/rampe. La prima
  tentata era fallita per `CS0165` in `GameManager.cs`, corretto in `6b522012`.
- AAR Unity: `unity-export.gradle/unityLibrary/build/outputs/aar/unityLibrary-release.aar`
  (105.476.653 byte, 15:19) — **+5.304 byte** per il codice del waypoint.
- APK firmato e verificato: `app/build/outputs/apk/release/app-release-signed.apk`
  (**204.579.182 byte**, 15:24), allineato con zipalign e firmato con apksigner.
- **Crescita APK totale della casa visitabile**: da 201.473.302 byte (baseline
  12:11, prima di qualsiasi asset) a **204.579.182 byte**, cioè **+3.105.880 byte
  (~2,96 MiB)**: +327.720 byte per i 43 FBX CC0, **+2.769.968 byte (~2,64 MiB)**
  per il kit SENDU completo e +8.192 byte per il waypoint.
- I sorgenti SENDU occupano 11.567.828 byte su disco (zippati 6.907.274 byte),
  ma in APK entrano compressi nel blob Unity `assets/bin/Data`: mesh FBX
  low-poly e una palette PNG 256x256, senza gli shader/texture PBR del kit
  Unity escluso per incompatibilità. **Non è una crescita di 60-70 MB**: per
  ottenerla sarebbero serviti i prefab completi e le texture del kit Unity,
  che richiedono Unity 6000.6/URP 17.6 e non sono stati importati.
- Debug symbols Sentry gestiti dalla build (upload task eseguito/da cache).
- Prefab `unity-project/Assets/Resources/HouseInteriors/CasaVisitabileCC0.prefab`
  (7.750 byte) generato in fase di export Unity da `HousePrefabSetup.EnsurePrefab()`.
- Backend riavviato su http://localhost:5100 (tile server OK).
- Artefatti collaterali riscritti da Unity (`link.xml.meta`, `PlayerHero.prefab`,
  `PlayerLocomotion.controller`) ripristinati a `HEAD` dopo la build.

La build non ha introdotto errori di compilazione C# nuovi. La verifica su
device resta non eseguita (punto 16).

---

## Aggiornamento 29/11/2026 — risolto il punto A

Questo report e' storico: la riga A ("non scaricato") non e' piu' attuale.
DOLLHOUSE FREE (id Store 411314) e' stato acquistato e importato il 29/11/2026
dall'account Unity dell'utente, insieme a City Traffic Lights Pack (154053),
Wooden Park Bench (348356) e Cartoon City FREE (328170), sotto Standard Unity
Asset Store EULA. I sorgenti
non sono committati; i prefab wrapper in `Assets/Resources/CityLiving/` e i
fallback procedurali restano additivi. Dettagli in `THIRD_PARTY_NOTICES.md` e
`unity-project/Assets/ThirdPartyLicenses.md`.

---

## Aggiornamento 29/11/2026 (sera) — stadio reale e locali visitabili

- **Stadio**: il vecchio impianto CC0 con dieci figure che giravano in
  circolo è stato sostituito da **KCISA Olympic Park Handball Stadium**
  (id Store `288707`). `KcisaStadiumBuilder.cs` istanzia i **42 prefab reali**
  con i transform esatti della scena `Demo_SKS`, caricati da
  `Assets/Resources/EventVenues/KcisaStadium/`. I materiali Built-in vengono
  convertiti a URP/Lit una tantum da `VenueMaterials.Apply`. Nessun giocatore
  animato nello stadio; le uova posizionali sono
  `stadio-ingresso-kcisa` e `stadio-tribuna-kcisa`.
- **Bar/ristoranti/farmacia**: importati i kit FREE Retro Diner (`391942`),
  Fast Food Restaurant Kit (`239419`) e Stylized Cozy Tavern (`394336`),
  30 wrapper prefab reali in `Assets/Resources/CityLiving/Shops/`.
  `StoreAssetDecorator.cs` arreda il solo `Floor_0` in modo additivo; per la
  farmacia (nessun asset completo gratis trovato) si usano i moduli
  DOLLHOUSE FREE già presenti. `PropSpawner.cs` aggiunge un piccolo prop
  reale accanto all'insegna, spostato di lato e senza collider: la porta
  resta percorribile. Le uova `diner-store`, `fastfood-store`,
  `tavern-store`, `farmacia-store` viaggiano sul solito canale
  `FeatureEggHidden` → `EggCapturedInCity`.
- **Verifiche**: `cscheck` OK (217 warning storiche, 0 errori), 430 test
  statici Unity superati, `TileClient.CacheVersion` ancora **5**,
  `manifest.json`/`link.xml` invariati.
- **Build finale**: AAR Unity **435 MB** (era 179 MB) e APK firmato
  **556.203.979 byte (531 MiB)**, zipalign + apksigner, certificato
  `CN=Huntix`. L'APK contiene 2.684 voci in `assets/bin/Data`.
- Artefatti riscritti da Unity (`link.xml.meta`, `PlayerHero.prefab`,
  `PlayerLocomotion.controller`) ripristinati a `HEAD`. Nessun commit eseguito.

---

## Aggiornamento 30/11/2026 — visita guidata allo stadio reale

Il pulsante **STADIO 🏟️** della mappa Android non si limita più a puntare la
bussola: `GameManager.HandleNavigateToVenue` chiama
`VenueDirector.RequestVisit(id, lat, lng)`, che apre per 5 minuti solo
l'impianto selezionato dal registro OSM (Zaccheria: `stadio-osm-69969260`),
anche con `huntix_venue_events_enabled = 0`. Il pref globale resta invariato:
la visita è temporanea e non sostituisce la voce "Eventi sportivi" del menu.
Se il giocatore è già vicino all'impianto con gli eventi spenti, compare un
suggerimento una tantum per attivare la scena dal menu.

I 42 prefab KCISA restano i pezzi reali del campo; mancavano porte, torri
faro e tabellone: `CompleteStadium` li aggiunge con i prefab CC0 **già
inclusi nella build** per il fallback, senza nuovi MB di texture. Terzo
uovo posizionale: `stadio-gol-kcisa` ("Uovo del gol a Zaccheria") al centro
campo, sul solito ponte `FeatureEggHidden` → `EggCapturedInCity`.

Verifiche: 35 test sportivi + 11 test asset + 17 test streaming OK,
`cscheck` OK, `:app:compileDebugKotlin` OK. Nessun asset rimosso.

---

## Aggiornamento 30/11/2026 (sera) — stadio di calcio al posto del palazzetto

Il palazzetto **KCISA Olympic Park Handball Stadium** (`288707`) è stato
rimosso del tutto: non era uno stadio da calcio (era un impianto coperto da
pallamano). Sono stati eliminati `Assets/HandballStadium/` (638 MB di
sorgenti, 2.635 file), i 42 prefab in
`Assets/Resources/EventVenues/KcisaStadium/` e `KcisaStadiumBuilder.cs`.

Al suo posto `FootballStadiumBuilder.cs` compone un vero stadio a quattro lati
con il pack **CC0 1.0** "Football Soccer Stadium and Club Grounds" già in
progetto (`Assets/Resources/EventVenues/stadium/`, 34 modelli):

- campo marcato 105×68 m sull'asse Z, porte a `z = ±52.5`, bandierine;
- tribune complete su Ovest/Est (`x = ±36.6` terrazza, `±39.0` sedute) e
  Nord/Sud (`z = ±56.1` / `±58.5`): terrazza a tre livelli, sedute a tre file
  e copertura a sbalzo per ogni campata da 4 m;
- ringhiera perimetrale, quattro torri faro, tabellone sopra la copertura
  Nord, panchine, ingresso Sud-Est con biglietteria, tornelli e transenne;
- nessun giocatore animato in circolo: la partita resta uno stato di
  `VenueSimulation`.

Riflesso uova aggiornato: `stadio-ingresso` (44, 0.6, 62),
`stadio-tribuna` (-36.6, 1.5, 0) e `stadio-centro-campo` (0, 0.6, 0), sullo
stesso canale `FeatureEggHidden` → `EggCapturedInCity`.

I due campi `Pitch.fbx` e `105By68MMarkedSoccerPitch.fbx` erano corrotti
(vertici quantizzati `KHR_mesh_quantization` letti come NaN, mesh vuota):
sono stati dequantizzati dal GLB sorgente e riesportati con Assimp mantenendo
path e GUID. `HuntixVenuePack` e `HuntixWebGLPayload` ora usano la label
`venue_stadium` e la cartella `EventVenues/stadium`, così la Fase 6 (pacco
remoto WebGL) resta valida senza modifiche al flusso Android.
