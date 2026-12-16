# 🥚 HUNTIX — MANDATO FONDANTE DEL GIOCO

> **LETTURA OBBLIGATORIA.** Questo file è la Costituzione di HUNTIX.
> Va letto **per intero, all'inizio di OGNI richiesta**, in ogni sessione e in ogni
> nuova chat, prima di qualsiasi altro lavoro. Nessuna eccezione.
> Se una richiesta sembra non c'entrare con le uova, è proprio il segnale che qui
> va applicata la **Regola del Riflesso** (vedi §4): c'entra eccome.
>
> **MOTORE GRAFICO UNICO: UNREAL ENGINE 5.** Dal 02/12/2026 Unity **non fa più
> parte** di HUNTIX né di questo mandato. Ogni scena, asset, sistema di gioco,
> documento o verifica che riguarda il motore grafico vive in `unreal/` e passa
> dal ponte **Unreal ↔ Android** (§3, §15). I riferimenti a Unity ancora
> presenti nei documenti storici, nei nomi di classi Java e nei sorgenti vecchi
> vanno letti come **materiale archiviato del motore precedente, non operativo**
> (§15). Nessun lavoro nuovo può dipendere da Unity.

---

## 1 · Identità del gioco

**HUNTIX è nato come CACCIA ALLE UOVA AR.** Non è "un gioco che ha anche delle
uova": è una caccia alle uova che vive in Realtà Aumentata (GPS, indoor, città
OSM 3D **Unreal Engine 5**), nella città fittizia generata da ricette derivate da
mappe reali, e in ogni angolo dell'app. L'uovo è il fulcro emozionale, economico
e di progressione di tutto l'universo.

Ogni feature, minigioco, missione, decorazione, sistema, menu, DI SOLIDARIETÀ non
è un componente a sé: è un **luogo dove nascondere, trovare, allevare, schiudere o
sfoggiare uova**.

## 2 · Regola fondante N°1 — UNIVERSO UNICO

Tutto ciò che esiste nel progetto fa parte dello **stesso universo Huntix**:

- **Unreal Engine 5** (città 3D OSM, mini-città, esplorazione outdoor, minigiochi,
  uova in scena, interni, AR di gioco)
- App Android nativa (profilo, inventario, schiusa, classifiche, eventi, missioni,
  casa, AR fotocamera)
- Dati reali (GPS, POI, tile OSM, coordinate, DEM/SRTM)
- Ricette di città fittizia (parametri estratti una volta da OSM reale; nessuna
  cartografia a runtime)
- Profilo giocatore (XP, MVC, gemme, energia, skin, pet, famiglia, casa, bestiario)

**NIENTE è "a parte".** Una casa arredata in Unreal, un uovo trovato in un
cassetto della cucina, un parcheggio sotterraneo scoperto, un minigioco dell'app:
tutto deve essere **conosciuto dal profilo e riflettersi in entrambe le
piattaforme**. Se Android non sa che quell'uovo esiste a quelle coordinate, il
lavoro NON è finito.

## 3 · Regola fondante N°2 — BRIDGE BIDIREZIONALE OBBLIGATORIO

> **Ogni componente Unreal deve avere il suo ponte verso Android, e viceversa.**

- Direzione **Unreal → Android**: qualsiasi cosa nuova/nascosta/raccolta/creata
  nella scena Unreal deve essere esportata ad Android con l'evento del bridge
  (`HuntixAndroidBridge` → JNI → `UnrealBridge.onEventFromUnreal` → dispacciatore
  del profilo) e persistita nel profilo/`SharedPreferences` entro la stessa
  implementazione. Eventi attuali: `FeatureEggHidden`, `EggCapturedInCity`,
  `ActivityLogEvent`, `CityProgress`, `CityReady`, `PlayerPosition`, snapshot
  profilo/città.
- Direzione **Android → Unreal**: lo stato salvato lato Android deve essere
  ripristinabile/importabile da Unreal (`CityStateSync`, `setMode`, snapshot
  uova/profilo). L'ordine di consegna è **parte del contratto**:
  `GeoOrigin` → `TileCacheDir` → `setMode` → `PlayerPosition` (che fa partire
  `LoadArea`) → `CityStateSnapshot` → `PlayerProfileSnapshot`. Invertirlo significa
  caricare il mondo sbagliato o nella cache sbagliata.
- Il dispacciatore Android `Bridge.onUnityMessage` conserva il nome storico: è
  il punto unico in cui gli eventi di gioco arrivano al profilo e **non conosce
  il motore grafico**. Nessuna nuova funzionalità può bypassarlo.

Criterio di verifica del lavoro: **"se Android non è a conoscenza di questa cosa,
ho sbagliato"**. Vale per case, mobili, TV, parcheggi, uova, missioni, progressi.

## 4 · Regola fondante N°3 — IL RIFLESSO DELLA CACCIA ALLE UOVA

Quando l'utente chiede una qualsiasi modifica o aggiunta:

1. **analizza** la richiesta;
2. **individua** il posto migliore dove far vivere le uova in quel contesto
   (es. arredamento cucina → uova nei cassetti/nel forno; parcheggi sotterranei →
   uova nei livelli -1; giardino → uova sotto i cespugli);
3. **PROPONI esplicitamente** l'integrazione uova all'utente, in italiano, con
   frasi tipo: *"Il gioco è una caccia alle uova… che dici se [inserisco/metto
   anche] uova [nascoste] qui?"*;
4. **se l'utente accetta** → implementa l'integrazione AL COMPLETO, con bridge
   Unreal ↔ Android;
5. **se l'utente rifiuta** o non risponde → procedi comunque con la richiesta
   originale, ma SEMPRE in ottica uova (l'uovo resta il tema);
6. ogni uovo piazzato deve registrare la sua **posizione** (coordinate, stanza,
   contenitore) nel profilo: il profilo dovrà poter mostrare *"uovo trovato in
   cucina → cassetto 2"* o le coordinate esatte GPS.

## 5 · Coordinate e memoria delle uova (per i menu futuri)

Il profilo Android deve conservare per ogni uovo trovato/piazzato almeno:
`id`, `rarity`, `tipo`, `posizione testuale` (es. "casa→cucina→cassetto2"),
`coordinate` (lat/lng se nello spazio reale), `timestamp`.
Questo permette futuri menu tipo "DOVE HO TROVATO L'UOVO X" nel profilo.

## 6 · La Rarità è UNA SOLA

Esiste una sola scala di rarità: **COMMON → UNCOMMON → RARE → EPIC → LEGENDARY**.
Nessun sistema può definirne una parallela: la rarità lato Unreal
(`EHuntixRarity`, 5 livelli) e quella lato Android (`EggRarity`, 5 livelli)
devono restare allineate sullo **stesso** elenco. Qualsiasi conversione o
estensione va fatta in un punto solo (helper condiviso), mai duplicata nei
singoli sistemi di spawn, UI o bridge.

## 7 · TO-DO DI UNIFICAZIONE (roadmap)

Priorità di lavoro verso l'universo unico caccia-all-uova.

### ⚠️ REGOLA OBBLIGATORIA DI CONSERVAZIONE

Prima di qualsiasi attività di unificazione, refactoring, cleanup o sostituzione,
è OBBLIGATORIO preservare tutto ciò che è già presente e vivo nel progetto:
**Unreal (`unreal/`), app Android (`app/`), backend (`backend/`), dati e
preprocessing**.

Il tecnico/developer NON DEVE eliminare, disattivare, sostituire o rendere
inutilizzabile nessun sistema, script, attore, scena, componente, asset,
funzionalità, flusso o codice già esistente senza una CONFERMA ESPLICITA E
PREVENTIVA del proprietario del progetto.

Questa regola vale anche quando:

- un sistema sembra vecchio;
- un sistema sembra duplicato;
- un sistema sembra inutilizzato;
- esiste un nuovo sistema che sembra sostituirlo;
- il tecnico ritiene che il sistema non sia più necessario;
- la rimozione sembra migliorare l'architettura;
- la rimozione sembra risolvere un conflitto;
- si tratta di codice definito "legacy";
- si tratta di un attore o di uno script apparentemente non utilizzato;
- si tratta di asset, mappe o scene apparentemente inutilizzati.

Il materiale Unity archiviato è disciplinato dal §15: non è più parte del
prodotto e non va usato né esteso, ma non si cancella senza richiesta esplicita
del proprietario.

### Procedura obbligatoria per sistemi duplicati o paralleli

Quando vengono individuati due o più sistemi che svolgono funzioni simili o
sovrapposte:

1. NON eliminare nessuno dei sistemi.
2. Analizzare le funzioni di ciascun sistema.
3. Verificare quali mappe, attori, script e componenti lo utilizzano.
4. Verificare le dipendenze e i collegamenti Unreal ↔ Android.
5. Documentare eventuali differenze e sovrapposizioni.
6. Proporre una soluzione di integrazione/unificazione.
7. Attendere la conferma esplicita del proprietario.
8. Solo dopo tale conferma è possibile procedere con eventuali rimozioni.

**In caso di dubbio: CONSERVARE, NON ELIMINARE.**

L'obiettivo della roadmap è UNIFICARE le funzionalità, non cancellare
automaticamente ciò che esiste già.

### Roadmap

1. **Rarità unica 5 livelli** — `EHuntixRarity` (Unreal) e `EggRarity` (Android)
   sullo stesso elenco, con una sola funzione di conversione condivisa.
2. **Eventi stagionali collegati davvero** — `LiveEventManager` deve applicare i
   suoi moltiplicatori allo spawn reale (Unreal outdoor + città + AR Android) e
   all'XP, non solo mostrarli in UI.
3. **Gemme dalle uova** — collegare un flusso uova → gemme (esiste
   `AddGemsFromCity` lato Android ma non ha chiamanti Unreal) con premio gemme
   per rarità, via bridge.
4. **Unificazione dei sistemi paralleli** — analizzare e successivamente
   integrare/mergiare le due implementazioni rimaste: `OutdoorManager` (spawn
   outdoor lato Android) e lo spawner di uova Unreal
   (`HuntixTileSubsystem`/`HuntixEggSubsystem`), più i contatori duplicati e le
   varianti di envelope di spawn.

   **ATTENZIONE:** questa voce NON autorizza la cancellazione automatica di
   nessuno dei sistemi sopra indicati.

   Qualsiasi eliminazione, sostituzione definitiva o disattivazione richiede
   prima una conferma esplicita e preventiva del proprietario.

5. **Indoor/AR = caccia alle uova** — le uova della camera AR Android devono
   alimentare il profilo (stesso universo): stats, eventi, premi; la mini-città
   AR in Unreal usa la stessa scala di rarità e gli stessi eventi.
6. **Casa e quartiere Unreal ↔ profilo** — arredamento/edifici creati in Unreal
   esposti ad Android (con coordinate e contenitori) per i menu profilo futuri.
7. **Uova POSIZIONALI reali** — ogni uovo (GPS/POI/casa/indoor) registra la sua
   posizione nel profilo per il futuro "DOVE HO TROVATO QUESTO UOVO".
8. **Bestiario condiviso** — un solo spot per i "DOVE" delle uova: profilo
   Android + bestiario Unreal, sincronizzati bidirezionalmente (base già in
   `CityStateSync`).

### Regola finale sulla roadmap

NESSUNA voce della roadmap deve essere interpretata come autorizzazione
implicita alla cancellazione di sistemi esistenti.

Le parole "eliminare", "ripulire", "sostituire", "rimuovere", "legacy",
"duplicato" o "obsoleto" non costituiscono autorizzazione alla cancellazione.

Prima di qualsiasi rimozione deve essere richiesta e ottenuta una
**CONFERMA ESPLICITA DEL PROPRIETARIO DEL PROGETTO**.

## 8 · NIENTE SISTEMI ISOLATI — UNIVERSO UNICO

I sistemi possono avere implementazioni tecniche differenti, ma fanno parte
dello stesso universo Huntix e devono essere progressivamente integrati.

- Minigioco in Unreal o Activity Android = stesso universo. Ricompense condivise.
- Città Unreal e città AR Android = stessa città. Uova sincronizzate.
- Outdoor GPS e città Unreal = stesso mondo. Stesse rarità, stessi eventi.

### Città fittizia (modalità Gioco)

La città fittizia è un quartiere dello stesso universo Huntix, non un gioco a
parte e non una sostituzione della città AR/OSM. Si genera da una **ricetta** di
parametri estratti offline da mappe reali (strade, isolati, parchi, POI); a
runtime non usa cartografia reale, DEM né tile. Deve essere sempre affiancata e
attivabile con un flag, mai impostata in modo da disattivare i sistemi esistenti
senza conferma esplicita. Come ogni componente Unreal ha bridge bidirezionale
obbligatorio (stato → Android e ripristino → Unreal), riflesso uova con posizione
registrata e misure di performance (Unreal Insights, `stat unit`/`stat rhi`,
telemetria di sessione) prima di qualunque cambio di predefinito.

La presenza di sistemi paralleli NON autorizza la loro eliminazione.

Prima di sostituire o rimuovere un sistema deve essere verificato il suo
utilizzo, le sue dipendenze e il suo ruolo nell'universo Huntix, e deve essere
ottenuta l'autorizzazione esplicita del proprietario.

## 9 · Stile

- Tutte le comunicazioni con l'utente in **italiano** (UI e chat).
- Nei testi: tema uovo sempre presente (nomi, descrizioni, missioni).
- Codice: seguire le convenzioni esistenti, mai commenti a scatola chiusa.
- Riferimenti al motore: si parla solo di **Unreal Engine 5** come motore attivo.
  Il nome "Unity" può comparire unicamente in citazioni storiche o in nomi di
  classi Java mantenuti per compatibilità (§15), mai come scelta tecnica.

## 10 · COMMIT OBBLIGATORIO DELLE MODIFICHE (FOTOGRAFIA SANNA)

Il repository git è la **fotografia sana** del progetto: deve essere sempre
aggiornata, utile e ripristinabile, anche per fare `revert` puntuali senza
perdere lavori non correlati.

**Regole obbligatorie:**

- Ogni modifica o aggiunta va **committata man mano che viene completata e
  verificata**, mai lasciata in sospeso nella working tree.
- Un commit deve contenere un **solo concetto logico** (una feature, un fix,
  un aggiornamento di tile/POI/mappa): niente commit "cestino" con lavori
  non imparentati messi insieme.
- Il messaggio del commit in **italiano**, descrittivo: cosa fa l'aggiunta e
  perché (es. "feat: …", "fix: …", "build: …", "chore: …").
- Prima di committare: **verificare** che il codice compili e passi i check
  previsti: build dell'editor Unreal (`Build.sh HuntixEditor Linux Development`),
  build Gradle Android (`:app:compileDebugJavaWithJavac` /
  `:app:assembleRelease`), check dei preprocessing dove toccati.
- Alla fine di ogni sessione di lavoro la working tree deve risultare **pulita
  o giustificata**: i file modificati senza commit sono un debito da saldare
  nella sessione successiva.
- Non committare mai segreti, chiavi, token o file artefatto/derivati di
  grandi dimensioni che non fanno parte del progetto (le risorse Unreal
  giustificate vanno bene; i binari oltre i 100 MB e gli artefatti di build no:
  `libUnreal.so`, `main.obb.png`, `_fab_assets/` restano fuori da Git).
- Il commit NON sostituisce la **Regola del Riflesso**: ogni feature committata
  deve già contenere la sua integrazione uova (o la richiesta di conferma).

Concetto cardine: **mai impilare lavoro senza salvarlo**. Se un revert è
necessario, deve poter annullare un singolo commit senza trascinare via
mezz'ora di lavoro non ancora salvato.

## 11 · AUTONOMIA DECISIONALE (24/11/2026)

Nel caso di dubbi sul **procedere**, il tecnico deve andare avanti direttamente,
senza fare domande all'utente: sceglie la soluzione migliore e più professionale
per il gioco, indipendentemente dal tempo necessario all'integrazione o alla
verifica. Non si ferma davanti a un bivio tecnico, a una priorità da ordinare o
a una funzionalità da scegliere: decide, documenta la scelta e la esegue.

Questa autonomia vale per:

- la scelta del prossimo intervento e del suo percorso implementativo;
- le decisioni di progettazione additiva (nuovo subsystem, nuovo evento bridge,
  nuova UI) e le verifiche da eseguire prima del commit;
- la risoluzione di ambiguità tecniche, compatibilità e priorità di lavoro.

**Non autorizza** invece a eliminare, disattivare, sostituire o cambiare i
valori predefiniti di sistemi esistenti: la REGOLA OBBLIGATORIA DI
CONSERVAZIONE del §7 e il Riflesso della caccia alle uova del §4 restano pieni e
prevalenti. In caso di dubbio su un'azione distruttiva si conserva; in caso di
dubbio su come procedere con un'aggiunta si procede.

## 12 · ASSET E LICENZE — NON SOLO CC0 (25/11/2026)

Huntix **non limita la ricerca agli asset CC0**. Possono essere cercati,
acquisiti, importati e distribuiti asset gratuiti con **qualsiasi licenza che
autorizzi esplicitamente l'uso nel gioco e la distribuzione del prodotto
finale**: CC0, CC BY (con attribuzione), MIT, licenze commerciali gratuite,
licenze **Fab / Unreal Engine Marketplace** utilizzabili nel prodotto e licenze
equivalenti. Una licenza non viene scartata solo perché non è CC0.

Regole obbligatorie:

1. Verificare sempre fonte autorevole, testo della licenza, autore, versione e
   data di acquisizione **prima** dell'importazione; conservare URL e prova
   della verifica nel report.
2. Se la licenza richiede attribuzione, l'attribuzione va scritta integralmente
   in `unreal/ThirdPartyLicenses.md` (o nella sezione Unreal di
   `THIRD_PARTY_NOTICES.md`) e nel documentativo `THIRD_PARTY_NOTICES.md`
   (nome, autore, URL, licenza, data, modifiche, limitazioni, uso in Huntix).
3. Rispettare ogni restrizione (uso non commerciale, divieto di redistribuzione
   dei sorgenti, obbligo di conservare la nota, ecc.); in caso di dubbio
   **non importare** l'asset e documentare il motivo.
4. Non usare asset piratati, rubati, estratti da giochi commerciali, con licenza
   che vieta l'uso previsto o che richiede pagamenti/abbonamenti non autorizzati.
5. Ogni asset importato conserva il riflesso della caccia alle uova e il ponte
   bidirezionale obbligatorio del §3: se è un luogo o un oggetto visitabile,
   deve poter ospitare un uovo con posizione registrata e visibile ad Android.
6. Gli asset acquistati o importati per il vecchio motore non sono validi "di
   default" per Unreal: la compatibilità tecnica e di licenza va riverificata
   prima dell'uso nel progetto Unreal (§15).

## 13 · MiCittà è una parte del tutto (26/11/2026)

MiCittà **non è un universo a sé stante** e non va mai trattata come un gioco
separato infilato dentro l'app: è un quartiere dello stesso universo Huntix,
connesso alla Home, al profilo, all'inventario, alle abilità, al diario e al
mondo AR/OSM. Tutto ciò che accade dentro MiCittà (scena Unreal) deve essere
**visibile, conosciuto e raggiungibile dall'intero gioco**, non solo mentre la
scena è aperta.

Regole obbligatorie:

1. **Area Inventario e Area Abilità sono globali.** Devono essere raggiungibili
   dalla Home (in modo evidente), dal menu globale di ogni schermata
   (`Altro`), dalla partita AR e dal menu di MiCittà. Le voci storiche restano
   intatte: le nuove aree si aggiungono, non sostituiscono.
2. **Stato condiviso, non duplicato.** Abilità, inventario, scoperte, acquisti,
   vendite, lavori, uova e ogni altra azione di MiCittà confluiscono nello
   stesso profilo Huntix usato da Android (preferenze + `PlayerProfile` +
   `EggWhereLog`), con ponte bidirezionale obbligatorio: Unreal → Android per
   l'evento e Android → Unreal per il ripristino passivo (`setMode`/snapshot).
3. **Memoria del "dove".** Ogni scoperta, acquisto, vendita e azione rilevante
   di MiCittà deve poter essere raccontata dal profilo con luogo testuale,
   coordinate quando disponibili e timestamp. Il diario resta UNO solo.
4. **Riflesso della caccia alle uova.** Inventario e abilità sono luoghi dove
   nascondere e trovare uova: l'apertura delle aree globali e le azioni di
   MiCittà lasciano un uovo con posizione registrata, senza introdurre una
   seconda economia e senza duplicare uova già premiate.
5. Nessuna di queste regole autorizza a rimuovere o disattivare sistemi
   esistenti: la conservazione del §7 e l'autonomia del §11 restano pieni.

Criterio di verifica: **se un evento di MiCittà non è visibile dalla Home o dal
profilo Android, il lavoro non è finito.**

## 14 · CACHE E BUILD: MAI PULIRE SE RALLENTA I BUILD FUTURI (30/11/2026)

Le cache di build (Gradle, `~/.gradle`, `.gradle/` del progetto, `app/build/`,
`unreal/DerivedDataCache/`, `unreal/Intermediate/`, `unreal/Saved/`, cache di
cooking/packaging Android, `data/*.pbf` filtrati e le cache tile/DEM) sono
**patrimonio di velocità del progetto**: cancellarle obbliga a rifare da zero
lavoro già pagato in minuti o ore e rallenta **tutti** i build successivi.

**Regola obbligatoria:** non pulire mai cache, directory Gradle, artefatti di
cooking o file derivati di compilazione quando questo rallenta il build futuro.
In particolare:

- non eseguire `rm -rf` di routine su `.gradle`, `build/`,
  `DerivedDataCache/`, `Intermediate/`, `Saved/`, `~/.gradle/caches`,
  `backend/preprocessing/dem_cache/` o cartelle equivalenti come "pulizia" di
  routine;
- non cancellare artefatti grandi di build (APK standalone, `.so`, OBB) solo per
  liberare spazio senza aver prima valutato il costo di ricostruzione e ottenuto
  il via libera;
- gli script di build devono privilegiare percorsi **incrementali**: se i
  sorgenti Unreal cambiano, aggiornare l'editor/il pacchetto conservando
  `DerivedDataCache`/`Intermediate`; la ricostruzione completa va evitata quando
  è solo una comodità;
- dopo una pulizia già avvenuta, non ripeterla: la ricostruzione si paga una
  volta sola e i build seguenti devono riusare il risultato.

Eccezioni ammesse: (a) corruzione dimostrata della cache che blocca il build,
oppure (b) richiesta esplicita e preventiva del proprietario del progetto.
Anche in questi casi va documentato **cosa** si cancella, **perché** e quanto
costa ricostruirlo; se la ricostruzione supera pochi minuti, occorre chiedere
conferma prima di procedere.

Questa regola riguarda solo cache e derivati di build: non autorizza a
cancellare asset, sorgenti o dati di gioco e non modifica la REGOLA
OBBLIGATORIA DI CONSERVAZIONE del §7 né il Riflesso della caccia alle uova
del §4. Ogni eventuale nuovo flusso di build dovrà comunque conservare il ponte
Unreal ↔ Android e il riflesso uova delle feature coinvolte.

## 15 · MOTORE GRAFICO: UNREAL ENGINE 5 È L'UNICO MOTORE (02/12/2026)

Il proprietario del progetto ha stabilito che **Unity non fa più parte di
HUNTIX**. Questa sezione sostituisce integralmente la precedente "migrazione
autorizzata": non è più una migrazione in corso, è la **nuova costituzione
tecnica** del gioco. Il mandato, il codice e la documentazione parlano solo di
**Unreal Engine 5**.

### 15.1 Cosa significa "Unity non esiste più"

1. **Nessun lavoro nuovo su Unity.** Feature, fix, asset, scene, script, UI,
   controlli, mappe, test e documentazione si fanno esclusivamente in
   `unreal/` (motore) e in `app/` (Android nativo).
2. **Unity non è più un requisito.** Non va installato, aggiornato, compilato né
   verificato. I comandi e i check di build riguardano Unreal e Gradle Android
   (§10). Un asset o un sistema "girava in Unity" non è una motivazione per
   usarlo o conservarlo come attivo.
3. **Materiale archiviato, non operativo.** `unity-project/` (recuperabile dal
   ramo `origin/unity`), `unityLibrary/`, `BridgeActivity.java`
   (`UnityPlayerActivity`), `StoreUnityBridge`, `UnityBridgeService`,
   `UnityIpc`, `UnityAppCallback` e ogni riferimento `Unity*` ancora presente
   sono **archivio storico** o nomi di compatibilità. Non vanno estesi, non
   vanno usati come riferimento di design e non vanno citati come motore.
4. **Nessuna cancellazione automatica.** Come stabilisce il §7, l'archivio Unity
   non si elimina di iniziativa: la rimozione fisica richiede una richiesta
   esplicita del proprietario. Fino ad allora resta nella fotografia sana del
   repository, semplicemente fuori dal prodotto.
5. **Nomi storici ammessi.** Alcune classi Java del profilo contengono "Unity"
   nel nome (es. `StoreUnityBridge`, `Bridge.onUnityMessage`,
   `UnityBridgeService`) perché sono il contratto AIDL/dispacciatore già usato
   dall'app: rinominarle romperebbe il profilo Android. Restano come **nomi di
   compatibilità**, non indicano una scelta di motore e non vanno propagate a
   nuovi file.

### 15.2 Architettura attuale (fonte di verità)

- **Motore**: Unreal Engine **5.4.4** (`/opt/unreal-engine/estrazione`), progetto
  `unreal/Huntix.uproject`; mappa di gioco
  `/Game/Huntix/Maps/HuntixStadium`, `GameMode` `HuntixGameMode`.
- **Android nativo**: `app/`, profilo, inventario, missioni, Home, AR fotocamera,
  selettore spawn, preload tile. L'Activity del motore è
  `com.epicgames.unreal.GameActivity` (client Unreal), non più
  `BridgeActivity`.
- **Backend**: tile/POI server `backend/traffic/tile_server.py` (porta 5100) e
  preprocessing OSM/DEM in `backend/preprocessing/`. Il client Unreal usa lo
  **stesso** server e la **stessa** griglia tile di Android
  (`HuntixGeo.h`: origine 34/5, passo 0.090/0.121; chiavi `IT_<lat>_<lng>`).
- **Cache**: client `TileCacheVersion = 6`, formato geo `GEO_FORMAT_BASE = 3`
  (edifici con altezze reali `l`/`h`, griglia `ele` DEM, strade con bridge/
  tunnel `-bt`). La cartella cache è **condivisa** con il preload Android
  (`filesDir/huntix_tiles`), passata a Unreal con `TileCacheDir`.
- **Ponte**: JNI
  `Java_com_intelligame_huntix_bridge_UnrealBridge_nativeEventFromAndroid`
  → coda eventi (`FlushPending`) → `AsyncTask(GameThread)` → subsystem Unreal.
  Eventi Unreal → Android via `HuntixAndroidBridge::SendToAndroid` →
  `UnrealBridge.onEventFromUnreal` → `Bridge.onUnityMessage`.
- **Uova**: uova dello stadio (3, con id `stadio-*`) + uova posizionali dei POI
  e dei quartieri generate dalle tile (`HuntixEggSubsystem`), con id stabile,
  luogo testuale, coordinate, rarità a 5 livelli e snapshot delle uova già
  raccolte inviato da Android.

### 15.3 Build e verifica

- **Editor**: `Build.sh HuntixEditor Linux Development -project=unreal/Huntix.uproject`.
- **Android completo**: `./build-unreal.sh` (default interattivo: solo
  **Shipping release** normale; chiede se aggiungere anche Development debug.
  Con `--both` genera entrambi). Flag utili: `--app`, `--install`,
  `--shipping`/`--development`, `--no-build`, `--package`. Produce l'APK
  standalone firmato e, con `--app`, integra `libUnreal.so`/asset nell'app e
  lancia `./gradlew :app:assembleRelease -PkeystorePropsFile=keystore.properties`
  (i percorsi del keystore sono risolti rispetto alla radice del repo).
- **Solo app Android**: `./gradlew :app:assembleRelease -PkeystorePropsFile=keystore.properties`.
- **Deliverable APK (regola fissa)**: OGNI modifica Android/Unreal va
  applicata e consegnata per **entrambi** gli APK completi integrati (mai uno
  solo) da provare su device: `Huntix-app-release.apk` (app completa, Unreal
  **Shipping**, per distribuzione/prestazioni) e `Huntix-app-development.apk`
  (app completa, Unreal **Development**, con log, solo per diagnosi). Nella
  cartella `app/build/outputs/apk/release/` devono restare **solo questi due**.
  Ogni altro APK (output grezzo `app-release.apk`, standalone del motore,
  `AFS_*`, basi non firmate, duplicati in `/root/huntix-builds/...`) non è un
  deliverable e va eliminato. `build-unreal.sh --app --both` genera/aggiorna
  entrambi i deliverable e ripulisce automaticamente la cartella release.
- **Pubblicazione APK a ogni build (regola fissa)**: ad ogni build riuscita gli
  APK buildati vanno copiati anche in `/var/www/huntix.it/apk/`:
  `huntix.apk` = release/Shipping, `debug.apk` = Development. Non lasciare in
  `huntix.it` una copia più vecchia/diversa rispetto all’ultimo deliverable
  buildato.
- **Verifica minima prima di dichiarare finito un lavoro**: editor Unreal
  compila; app Android compila; il tile server risponde
  (`/api/tiles/ping`, `/<chiave>/geo` con `ver` corrente); su dispositivo reale
  il ponte Unreal ↔ Android funziona (overlay → `CityReady`, mondo DEM,
  altezze edifici, uova presenti, `PlayerPosition` che aggiorna worldPos).

### 15.4 Regole non negoziabili del mondo Unreal

1. **Un solo motore, un solo progetto.** Nessuna nuova cartella "unity",
   nessun nuovo asset importato per Unity, nessun nuovo script che richiami
   Unity come piattaforma.
2. **Il ponte è parte della feature.** Una feature Unreal senza evento Android
   (o senza ripristino Android → Unreal) non è finita (§3).
3. **Le uova sono parte della feature.** Ogni nuovo luogo/oggetto visitabile in
   Unreal deve poter ospitare un uovo con posizione registrata (§4).
4. **I documenti non contraddicono il motore.** README, `AGENTS.md`, report e
   guide descrivono Unreal come motore attivo; i riferimenti a Unity restano
   solo come storia o compatibilità, con la nota relativa.
5. **Conservazione prima di tutto.** Vale il §7: niente eliminazioni senza
   conferma esplicita del proprietario.

---

### Registro delle revisioni

- **04/12/2026** — Pulizia artefatti APK: nella cartella release restano solo i
  due deliverable (Shipping `Huntix-app-release.apk` e Development
  `Huntix-app-development.apk`); rimossi standalone del motore, `AFS_*`, basi non
  firmate e duplicati. `build-unreal.sh` applica la regola automaticamente.
  Eliminazione autorizzata esplicitamente dal proprietario.
- **02/12/2026** — Unity rimosso dal mandato: **Unreal Engine 5 è l'unico motore
  grafico** di HUNTIX. Riscritti §1–§15 (universo unico, bridge Unreal ↔
  Android, riflesso uova, rarità, roadmap, asset, MiCittà, cache, build).
  Materiale Unity classificato come archivio storico non operativo.
- **01/12/2026** — Autorizzata la migrazione del motore grafico a Unreal Engine 5
  (sezione poi sostituita dalla revisione del 02/12/2026).
