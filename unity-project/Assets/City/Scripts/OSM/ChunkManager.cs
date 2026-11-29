using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Text;
using UnityEngine;
using City.Vehicle.Traffic;
using City.Diagnostics;

namespace City.OSM
{
    /// <summary>
    /// Streaming del mondo a chunk 1x1 km: carica i chunk nel raggio di carico,
    /// scarica oltre il raggio di scarico, gestisce il rebase del floating
    /// origin e i tre livelli di LOD. Le tile (10 km) sono condivise tra i 100
    /// chunk che le compongono con refcount.
    /// </summary>
    public class ChunkManager : MonoBehaviour
    {
        // Raggio 3 (7x7 = 49 chunk) come nel ramo `unity`, che girava bene.
        // Era stato ridotto a 2 (25 chunk) per compensare la mesh del terreno a
        // 10 m: 20402 tri/chunk × 25 chunk = 510k triangoli in PhysX (con
        // raggio 3 sarebbero stati ~1 M). Oggi la mesh e' a 45 m (1058 tri/chunk)
        // e il collider del terreno e' attivo solo nei 3x3 chunk del giocatore
        // (ChunkData.TerrainColliderLod = 0): ~9.500 triangoli, non 26k ne' 52k.
        // Accorciare il raggio servirebbe solo a far uscire il player dal mondo
        // caricato piu' in fretta, con il vuoto davanti.
        public const int LoadRadius = 3;    // chunk in ogni direzione (7x7)
        public const int UnloadRadius = 4;  // isteresi: un anello oltre il carico
        private const float TickIntervalS = 0.25f;
        /// <summary>Log 23/11: 2 build concorrenti da 24 ms consumavano fino a
        /// 48 ms/frame di solo main-thread, con frame totali da 100 a 400 ms.
        /// Si dimezza sia il numero di build in volo sia il budget di ciascuna
        /// (12 ms): il mondo si carica piu' piano ma il frame resta sotto il
        /// budget. LoadRadius resta 3 (regola del Mandato: mai accorciarlo).</summary>
        private const long BuildBudgetMs = 12;

        /// <summary>Chunk totali dentro il raggio di carico (7x7) a fine load.</summary>
        public const int ExpectedChunkCount = (2 * LoadRadius + 1) * (2 * LoadRadius + 1);

        /// <summary>Build coroutine attive: una sola per volta. Il log 23/11
        /// (8-11 fps, 56 BUILD START in 50 s di corsa) mostra che due build in
        /// parallelo non bastavano a tenere il frame sotto budget: la coda
        /// viene drenata piu' lentamente, ma ogni frame ha un solo build.</summary>
        private int _activeBuilds;
        // VALORE STORICO (una build alla volta). Il limite effettivo e' letto da
        // ChunkStreamingConfig: Android puo' alzarlo al massimo a 2, mai oltre.
        private const int MaxConcurrentBuilds = 1;
        private int MaxBuildsNow
        {
            get { return Mathf.Clamp(ChunkStreamingConfig.MaxConcurrentBuilds,
                    1, ChunkStreamingConfig.MaxAllowedConcurrentBuilds); }
        }

        /// <summary>Intervallo dei report di avanzamento "CityProgress" allo
        /// splash Android (Mappa 0-40%, Costruzione 40-95%, Pronto 100%).</summary>
        private const float ProgressIntervalS = 0.5f;
        private const float TilePhaseFallbackS = 60f; // se una tile manca davvero, non bloccarsi <40%

        /// <summary> accesso per il ponte Android (setChunkStreaming/status). </summary>
        public static ChunkManager Instance { get; private set; }

        public Transform target;

        // false = tick e pompa di build sospesi: l'health-check crea il
        // manager mentre aspettiamo il fix GPS (origine ancora = default
        // Roma) e senza questo gate streamava 49 chunk verso Roma, buttati
        // al purge dell'origine definitiva (memoria sprecata, rischio
        // LOW_MEMORY su device limitati)
        public bool StreamingEnabled = true;

        /// <summary>True finche' lo splash deve ricevere gli aggiornamenti di
        /// progresso; CityChunkedWorld lo spegne appena manda CityReady.</summary>
        public bool ProgressReporting = true;
        private float _progressStart;
        private float _nextProgressAt;

        public Transform ChunkRootParent => _rootParent;

        private Transform _rootParent;
        private readonly Dictionary<Vector2Int, ChunkData> _chunks =
            new Dictionary<Vector2Int, ChunkData>();
        private readonly HashSet<Vector2Int> _inFlight = new HashSet<Vector2Int>();
        private readonly List<Vector2Int> _pending = new List<Vector2Int>();
        // Indice della coda: evita che un chunk finisca due volte in _pending
        // quando il tick e l'Update girano nello stesso frame (build duplicate).
        private readonly HashSet<Vector2Int> _pendingSet = new HashSet<Vector2Int>();

        /// <summary>Direzione di marcia (chunk) comunicata dal World Streaming:
        /// il prefetch carica prima i chunk davanti al player. Se nessun hint e'
        /// presente il comportamento resta EXATTAMENTE "piu' vicino prima".</summary>
        private Vector2Int _streamHint;

        private class TileBundle { public TileGraphDoc graph; public TileGeoDoc geo; public int refs; }
        private readonly Dictionary<string, TileBundle> _tiles =
            new Dictionary<string, TileBundle>();
        private readonly HashSet<string> _loading = new HashSet<string>();

        // ── retry chunk con tile/geo non disponibili ──
        // Senza questo meccanismo un chunk con tile fallita (rete giu', server
        // ancora in generazione) restava in _chunks col solo terreno e NON
        // veniva piu' ri-accodato: la citta' restava piatta/grigia per tutta
        // la sessione. Ora viene riprovato con backoff 5s..120s.
        private const float RetryBaseDelayS = 5f;
        private const float RetryMaxDelayS = 120f;
        private readonly Dictionary<Vector2Int, float> _retryAt =
            new Dictionary<Vector2Int, float>();
        private readonly Dictionary<Vector2Int, int> _retryCount =
            new Dictionary<Vector2Int, int>();

        // tile nota-mancante: cooldown per non martellare il server con fetch
        // a catena (prima ogni chunk della stessa tile ripeteva l'intero
        // scaricamento, fino a ~100 download seriali per una tile morta)
        private const float TileCooldownS = 60f;
        private readonly Dictionary<string, float> _tileCooldownAt =
            new Dictionary<string, float>();

        // ── riallineamento strade al nuovo DEM ──
        // Quando arriva una tile DEM nuova (TileElevation.Register), le strade
        // dei chunk gia' costruiti che ricadono nella zona campionano le
        // altezze appena diventate disponibili: erano state costruite con
        // quei punti a MISSA (y=0) e restavano sepolte sotto un terreno
        // rialzato. Qui teniamo la coda dei chunk da ricostruire e la
        // svuotiamo nei tick (budget per frame, deduplicata per chunk).
        private readonly HashSet<Vector2Int> _roadsRebuild =
            new HashSet<Vector2Int>();

        private Material _roadMat;
        private Material _sidewalkMat;
        private Huntix.Core.CityKitAssetRegistry _registry;

        public Material SharedRoadMaterial
        {
            get { if (_roadMat == null) _roadMat = TerrainChunk.RoadMaterial(); return _roadMat; }
        }

        private Material _wornRoadMat;

        public Material SharedWornRoadMaterial
        {
            get { if (_wornRoadMat == null) _wornRoadMat = TerrainChunk.WornRoadMaterial(); return _wornRoadMat; }
        }

        /// <summary>
        /// Due soli materiali condivisi: un quarto delle strade usa l'asfalto
        /// usurato, il resto quello standard. Nessun materiale per chunk.
        /// </summary>
        public Material RoadMaterialFor(Vector2Int index)
        {
            return (((index.x * 7 + index.y * 13) & 3) == 0)
                ? SharedWornRoadMaterial : SharedRoadMaterial;
        }

        public Material SharedSidewalkMaterial
        {
            get { if (_sidewalkMat == null) _sidewalkMat = TerrainChunk.SidewalkMaterial(); return _sidewalkMat; }
        }

        public Huntix.Core.CityKitAssetRegistry Registry
        {
            get
            {
                if (_registry == null && Huntix.Core.GameManager.Instance != null)
                    _registry = Huntix.Core.GameManager.Instance.cityKitRegistry;
                return _registry;
            }
        }

        private Coroutine _tickLoop;

        // Ultima posizione del target riconosciuta finita: se PhysX o un altro
        // sistema scrive un NaN nel transform del player, il tick ripristina
        // qui invece di propagare il NaN a origine/chunk/mesh.
        private Vector3 _lastGoodTargetPos;
        private bool _hasLastGoodTarget;
        private float _lastInvalidTargetAt = -100f;
        private int _invalidTargetCount;

        // Compattazione periodica della memoria nativa (mesh dei chunk scaricati)
        // e limitazione del prefetch su RAM bassa. Non tocca i dati di gioco.
        private int _builtSinceCompact;
        private bool _compacting;
        private float _nextCompactAt;

        private void Start()
        {
            Instance = this;
            // autoSyncTransforms RESTA OFF (come in ProjectSettings/DynamicsManager.asset):
            // con centinaia di transform in movimento (NPC/auto) l'engine risincronizza
            // PhysX a OGNI modifica, per frame, su tutta la scena. La registrazione
            // dei collider generati a runtime e' garantita dai sync esplicite gia'
            // presenti: ChunkBuilder (fine build), CityChunkedWorld (spawn bridge),
            // GroundSnapper.SyncOnce (una per frame prima delle sonde) e qui sotto
            // in OnRebased. Non riattivare l'auto-sync: era una stampella dei tempi
            // in cui quei sync espliciti non c'erano.
            Physics.autoSyncTransforms = false;
            // persistente: sopravvive ai reload della scena City (il double-load
            // di GameManager distruggeva questo oggetto prima del primo tick)
            DontDestroyOnLoad(gameObject);
            _progressStart = Time.unscaledTime;
            var rootGo = new GameObject("Chunks");
            rootGo.transform.SetParent(transform, false);
            _rootParent = rootGo.transform;
            if (!WorldOrigin.Initialized) WorldOrigin.Init(41.9028, 12.4964);
            WorldOrigin.OnRebased += OnRebased;
            OsmDiag.Log("[DiagShader] Lit=" +
                (Shader.Find("Universal Render Pipeline/Lit") != null) +
                " Unlit=" + (Shader.Find("Universal Render Pipeline/Unlit") != null) +
                " Standard=" + (Shader.Find("Standard") != null) +
                " SpritesDefault=" + (Shader.Find("Sprites/Default") != null) +
                " LegacyDiffuse=" + (Shader.Find("Legacy Shaders/Diffuse") != null) +
                " UnlitColor=" + (Shader.Find("Unlit/Color") != null));
            OsmDiag.Log("[ChunkManager] avvio tick (timeScale=" +
                Time.timeScale + ")");

            // lo streaming gira in una coroutine dedicata (TickLoop) cosi' che
            // UnloadAll() (teletrasporto) puo' fermare le build in volo senza
            // uccidere definitivamente il loop (il blu-screen dopo CENTRA GPS).
            EnsureStreamingLoop();

            // World Streaming additivo: il manager dei settori si aggancia a
            // QUESTO GameObject, senza modificare la scena ne' la logica di
            // caricamento dei chunk qui sotto (LoadRadius/UnloadRadius intatti).
            WorldStreamingManager.Ensure(this);
            // Profilo adattivo: modifica SOLO il budget per frame (8-12 ms),
            // mai LoadRadius/UnloadRadius o la concorrenza di build.
            AdaptivePerformanceProfile.Ensure();
        }

        private long CurrentBuildBudgetMs
        {
            get
            {
                long profileMs = AdaptivePerformanceProfile.Instance != null
                    ? AdaptivePerformanceProfile.Instance.ChunkBuildBudgetMs
                    : BuildBudgetMs;
                int configured = ChunkStreamingConfig.BuildBudgetMs;
                // 0 = nessun override Android: resta il budget del profilo.
                return configured > 0 ? (long)Mathf.Min(profileMs, configured) : profileMs;
            }
        }

        /// <summary>Avvia il tick loop se non gia' attivo. Chiamato da Start e
        /// riavviato da UnloadAll() dopo che StopAllCoroutines lo ha spento.</summary>
        private void EnsureStreamingLoop()
        {
            if (_tickLoop != null || !gameObject.activeInHierarchy) return;
            _tickLoop = StartCoroutine(TickLoop());
        }

        private IEnumerator TickLoop()
        {
            try
            {
                // NB: WaitForSecondsRealtime, non scalata: se il gioco blocca
                // Time.timeScale lo streaming deve continuare comunque
                var wait = new WaitForSecondsRealtime(TickIntervalS);
                float heartbeat = 0f;
                while (true)
                {
                    try { Tick(); }
                    catch (Exception e)
                    {
                        UnityEngine.Debug.LogError("[ChunkManager] errore tick: " + e);
                    }
                heartbeat += TickIntervalS;
                if (heartbeat >= 4f)
                {
                    heartbeat = 0f;
                    // Riepilogo aggregato delle mesh strade: le righe
                    // [Builder] dei chunk centrali cadono nel troncamento del
                    // log, qui invece lo stato e' sempre visibile.
                    int stradeChunks = 0, stradeVertsSum = 0;
                    foreach (var kv in _chunks)
                    {
                        var cd = kv.Value;
                        var mf = cd != null && cd.roadsGo != null
                            ? cd.roadsGo.GetComponent<MeshFilter>() : null;
                        var m = mf != null ? mf.sharedMesh : null;
                        if (m != null)
                        {
                            stradeChunks++;
                            stradeVertsSum += m.vertexCount;
                        }
                    }
                    OsmDiag.Log("[ChunkManager] stato: chunk=" + _chunks.Count +
                        " pending=" + _pending.Count + " tiles=" + _tiles.Count +
                        " target=" + (target != null) +
                        " Lit=" + (Shader.Find("Universal Render Pipeline/Lit") != null) +
                        " stradeMesh=" + stradeChunks + "/" + _chunks.Count +
                        " vSum=" + stradeVertsSum);
                    // Specchio Android (pref dedicati): statistiche del caricamento
                    // e impostazioni effettive, senza toccare profilo/uova.
                    ChunkStreamingBridge.NotifyStats(GetStreamingStatusJson());
                    if (target != null && _chunks.Count == 0 &&
                        Time.realtimeSinceStartup >= _nextEmptyWorldToast)
                    {
                        _nextEmptyWorldToast = Time.realtimeSinceStartup + 25f;
                        Toast("Sto costruendo il mondo intorno a te: ancora qualche istante...");
                    }
                }
                yield return wait;
                }
            }
            finally
            {
                _tickLoop = null;
            }
        }

        private void OnDestroy()
        {
            WorldOrigin.OnRebased -= OnRebased;
            if (Instance == this) Instance = null;
        }

        private static void Toast(string msg)
        {
            var g = City.Game.Instance;
            if (g != null && g.ui != null) g.ui.ShowToast(msg);
        }

        // ── tick principale ─────────────────────────────────────

        private bool _warnedNoTarget;
        private bool _loggedFirstTick;
        private static bool _geoWaitToasted;
        private float _nextEmptyWorldToast;

        private void Tick()
        {
            // CITTA' GIOCO: il flag e' persistito e arriva da Android prima
            // dell'ingresso in citta'. Nessun tile/geo/DEM viene richiesto in
            // questa modalita'; il manager resta vivo e si riattiva al ritorno
            // alla modalita' Reale (nessun sistema rimosso).
            if (City.Fictional.FictionalCityWorld.Enabled) return;
            if (!StreamingEnabled) return;
            if (target == null && !ResolveTarget())
            {
                if (!_warnedNoTarget)
                {
                    _warnedNoTarget = true;
                    UnityEngine.Debug.LogWarning("[ChunkManager] nessun target: Game.Instance=" +
                        (City.Game.Instance != null) + " player=" +
                        (City.Game.Instance != null && City.Game.Instance.player != null) +
                        " Camera.main=" + (Camera.main != null));
                }
                return;
            }

            // Guard anti-NAN: una posizione non finita arrivava fin qui,
            // diventava chunk (0,0) e poi rebase NaN su tutto il mondo.
            if (!WorldOrigin.IsFinite(target.position))
            {
                RescueInvalidTarget();
                return;
            }
            _lastGoodTargetPos = target.position;
            _hasLastGoodTarget = true;

            GeoCoord g = WorldOrigin.ToGeo(target.position);
            Vector2Int cur = CityGrid.ChunkIndexOf(g.lat, g.lng);
            if (!_loggedFirstTick)
            {
                _loggedFirstTick = true;
                OsmDiag.Log("[ChunkManager] primo tick: chunk " +
                    cur.x + "," + cur.y + " (timeScale=" + Time.timeScale + ")");
            }

            EnqueueMissing(cur);
            UnloadFar(cur);
            RetryMissingTiles();
            RebuildRoadsForNewDem();
            UpdateLods(cur);
            MaybeCompactMemory();
            RefreshAdaptiveDetails();
            WorldOrigin.TryRebase(target.position);
            MaybeReportCityProgress();
        }

        private int _lastAdaptiveTier = -1;

        /// <summary>Il cambio tier e' raro (isteresi 3/6 secondi), quindi il
        /// giro dei 49 chunk costa meno di un frame e non tocca la fisica.</summary>
        private void RefreshAdaptiveDetails()
        {
            var profile = AdaptivePerformanceProfile.Instance;
            int tier = profile != null ? (int)profile.Current : -1;
            if (tier == _lastAdaptiveTier) return;
            _lastAdaptiveTier = tier;
            foreach (var kv in _chunks)
                if (kv.Value != null) kv.Value.RefreshAdaptiveDetails();
        }

        /// <summary>Riporta in coda di build i chunk con tile fallita, dopo il
        /// backoff crescente. Il vecchio percorso non lo faceva MAI: il chunk
        /// restava in _chunks e EnqueueMissing lo saltava per sempre.</summary>
        private void RetryMissingTiles()
        {
            float now = Time.realtimeSinceStartup;

            // pulizia cooldown tile scaduti: altrimenti crescono per tutta la
            // sessione con tile fallite in zone diverse
            if (_tileCooldownAt.Count > 0)
            {
                List<string> expired = null;
                foreach (var kv in _tileCooldownAt)
                    if (now >= kv.Value)
                    {
                        if (expired == null) expired = new List<string>();
                        expired.Add(kv.Key);
                    }
                if (expired != null)
                    foreach (var k in expired) _tileCooldownAt.Remove(k);
            }

            if (_retryAt.Count == 0) return;
            List<Vector2Int> ready = null;
            foreach (var kv in _retryAt)
            {
                if (now < kv.Value) continue;
                if (_inFlight.Contains(kv.Key)) continue;    // gia' in costruzione
                if (!_chunks.ContainsKey(kv.Key)) continue;  // scaricato nel mentre
                if (ready == null) ready = new List<Vector2Int>();
                ready.Add(kv.Key);
            }
            if (ready == null) return;
            foreach (var c in ready)
            {
                if (_activeBuilds >= MaxBuildsNow) break;
                _retryAt.Remove(c);
                _inFlight.Add(c);
                _activeBuilds++;
                OsmDiag.Log("[ChunkManager] retry build chunk " + c.x + "," + c.y);
                StartCoroutine(BuildChunkCoroutine(c));
            }
        }

        private bool ResolveTarget()
        {
            var game = City.Game.Instance;
            if (game != null && game.player != null) target = game.player.transform;
            else if (Camera.main != null) target = Camera.main.transform;
            return target != null;
        }

        /// <summary>
        /// Ripristino di emergenza del target: la fisica (tipicamente il
        /// CharacterController appoggiato su un Rigidbody cinematico) puo'
        /// scrivere un NaN nel transform. Senza questo ramo il NaN entrava in
        /// ToGeo -> CityGrid -> TryRebase e si propagava a TUTTI i chunk.
        /// La posizione di recupero e' l'ultima valida vista dal tick, oppure
        /// l'origine corrente a 1.2 m (SpawnBridge) se non ne esiste ancora una.
        /// </summary>
        private void RescueInvalidTarget()
        {
            if (target == null) return;
            _invalidTargetCount++;
            if (Time.unscaledTime - _lastInvalidTargetAt > 2f)
            {
                _lastInvalidTargetAt = Time.unscaledTime;
                OsmDiag.Log("[ChunkManager] SALVATAGGIO target non finito #" +
                    _invalidTargetCount + " pos=" + target.position.ToString("F2") +
                    " -> ripristino " +
                    (_hasLastGoodTarget ? "ultima posizione valida" : "origine+1.2m"));
            }

            Vector3 safe = _hasLastGoodTarget && WorldOrigin.IsFinite(_lastGoodTargetPos)
                ? _lastGoodTargetPos
                : new Vector3(0f, 1.2f, 0f);
            var cc = target.GetComponent<CharacterController>();
            bool ccWasEnabled = cc != null && cc.enabled;
            if (cc != null) cc.enabled = false;
            target.position = safe;
            if (cc != null && ccWasEnabled) cc.enabled = true;
            Physics.SyncTransforms();
        }

        private void EnqueueMissing(Vector2Int cur)
        {
            _lastQueueCenter = cur;
            for (int dx = -LoadRadius; dx <= LoadRadius; dx++)
            {
                for (int dz = -LoadRadius; dz <= LoadRadius; dz++)
                {
                    var c = new Vector2Int(cur.x + dx, cur.y + dz);
                    if (_chunks.ContainsKey(c) || _inFlight.Contains(c) ||
                        _pendingSet.Contains(c)) continue;
                    _pending.Add(c);
                    _pendingSet.Add(c);
                    _inFlight.Add(c);
                }
            }
            if (_pending.Count > 1)
                SortPending(cur);
        }

        private static int Dist2(Vector2Int a, Vector2Int b)
        {
            int dx = a.x - b.x, dz = a.y - b.y;
            return dx * dx + dz * dz;
        }

        /// <summary>Priorita' di build: distanza dal player con un piccolo
        /// bonus per i chunk nella direzione di marcia. L'hint e' limitato a
        /// [-1,1] e il bonus e' 3 celle: non puo' far caricare un chunk piu'
        /// lontano di 2 celle davanti a uno piu' vicino, quindi il mondo
        /// resta compatto anche durante uno spostamento rapido.</summary>
        private int ChunkPriority(Vector2Int c, Vector2Int cur)
        {
            int dx = c.x - cur.x, dz = c.y - cur.y;
            int ahead = dx * _streamHint.x + dz * _streamHint.y;
            return dx * dx + dz * dz - 3 * ahead;
        }

        private void SortPending(Vector2Int cur)
        {
            _pending.Sort((a, b) => ChunkPriority(a, cur).CompareTo(ChunkPriority(b, cur)));
        }

        /// <summary>Aggiornato dal World Streaming (posizione + direzione).</summary>
        public void SetDirectionalHint(Vector2Int dir)
        {
            _streamHint = new Vector2Int(Mathf.Clamp(dir.x, -1, 1),
                                         Mathf.Clamp(dir.y, -1, 1));
        }

        /// <summary>Pompa di costruzione con budget per frame (chiamata da Update).
        /// Una sola build in volo per impostazione predefinita; la coda viene
        /// riordinata ogni frame e si costruiscono SOLO i chunk dell'anello
        /// consentito: i vicini al player hanno sempre la priorita'.</summary>
        private void Update()
        {
            using (City.Diagnostics.PerfProbe.Measure("chunk"))
            {
            if (City.Fictional.FictionalCityWorld.Enabled) return;
            if (!StreamingEnabled || _pending.Count == 0) return;

            // Riordina la coda per distanza dal target a ogni frame: la camera
            // si muove mentre i chunk vengono costruiti, quindi l'ordine
            // "piu' vicino prima" di EnqueueMissing e' gia' vecchio dopo pochi
            // secondi. Il sort e' mero reordinamento di indici (49 voci) e
            // risulta trascurabile rispetto a un build di chunk.
            if (ResolveTarget() && target != null)
            {
                if (!WorldOrigin.IsFinite(target.position))
                {
                    RescueInvalidTarget();
                    return;
                }
                GeoCoord g = WorldOrigin.ToGeo(target.position);
                Vector2Int cur = CityGrid.ChunkIndexOf(g.lat, g.lng);
                _lastQueueCenter = cur;
                SortPending(cur);
            }

            if (_activeBuilds >= MaxBuildsNow) return;
            int maxRing = ChunkStreamingConfig.BuildRingForMemory();
            var clock = Stopwatch.StartNew();
            while (_activeBuilds < MaxBuildsNow && _pending.Count > 0 &&
                clock.ElapsedMilliseconds < CurrentBuildBudgetMs)
            {
                // I chunk dell'anello esterno restano in coda: le tile sono
                // gia' in cache e verranno costruiti quando il player si avvicina
                // (o quando la memoria non e' piu' sotto pressione).
                int pick = -1;
                for (int i = 0; i < _pending.Count; i++)
                {
                    if (RingDistance(_pending[i], _lastQueueCenter) <= maxRing)
                    { pick = i; break; }
                }
                if (pick < 0) break;
                var c = _pending[pick];
                _pending.RemoveAt(pick);
                _pendingSet.Remove(c);
                _activeBuilds++;
                OsmDiag.Log("[ChunkManager] === BUILD START === chunk " + c.x + "," + c.y +
                    " pending=" + _pending.Count + " ring=" +
                    RingDistance(c, _lastQueueCenter) + "/" + maxRing);
                StartCoroutine(BuildChunkCoroutine(c));
            }
            }
        }

        private Vector2Int _lastQueueCenter;

        /// <summary>Distanza a anelli (Chebyshev) fra due chunk.</summary>
        private static int RingDistance(Vector2Int a, Vector2Int b)
        {
            return Mathf.Max(Mathf.Abs(a.x - b.x), Mathf.Abs(a.y - b.y));
        }

        private IEnumerator BuildChunkCoroutine(Vector2Int c)
        {
            string tileKey = CityGrid.TileKeyOfChunk(c);
            // l'epoca identifica l'origine con cui questo chunk e' nato: se
            // cambia mentre aspettiamo la tile o a build sospesa (es. fix GPS
            // tardivo che sposta WorldOrigin su un'altra citta'), il chunk e'
            // orfano e va buttato invece di costruirlo a chilometri dal player
            int epoch = WorldOrigin.Epoch;
            yield return EnsureTile(tileKey);

            if (epoch != WorldOrigin.Epoch)
            {
                OsmDiag.Log("[ChunkManager] chunk " + c.x + "," + c.y +
                    " scartato: origine cambiata durante il download");
                ReleaseTile(tileKey);
                _inFlight.Remove(c);
                _activeBuilds--;
                yield break;
            }

            // riusa il chunk se gia' presente (retry dopo una tile fallita):
            // pulisce la root residua e ricostruisce da zero
            ChunkData chunk;
            if (!_chunks.TryGetValue(c, out chunk))
            {
                // Il chunk non esiste ancora: registro appena ne arriva il
                // turno. Precedentemente il ramo "else" interrompeva qui, ma
                // nessun altro creava piu' il chunk: _chunks restava vuoto e
                // ogni chunk veniva rimesso in coda all'infinito (la mappa
                // "spariva" con stradeMesh=0/0 e pending mai in calo).
                chunk = new ChunkData
                {
                    index = c,
                    key = ChunkData.KeyOf(c),
                    center = CityGrid.ChunkCenter(c),
                };
                _chunks[c] = chunk;
            }
            else
            {
                // retry dopo tile fallita: il chunk esiste gia' (magari con la
                // geo mai assegnata). Verifichiamo che non sia stato
                // scaricato (UnloadFar) durante il fetch della tile: in tal
                // caso non va ricreato come ghost vuoto.
                if (!_chunks.ContainsKey(c))
                {
                    _inFlight.Remove(c);
                    _activeBuilds--;
                    yield break;
                }
                if (chunk.root != null)
                {
                    chunk.Destroy();
                    chunk.root = null;
                }
            }

            TileBundle bundle;
            if (!_tiles.TryGetValue(tileKey, out bundle) || bundle.geo == null)
            {
                // tile non disponibile (offline e non in cache, o server ancora
                // in generazione): il chunk resta vuoto e viene RITENTATO con
                // backoff crescente invece di essere abbandonato per la sessione
                int attempts;
                _retryCount.TryGetValue(c, out attempts);
                float delay = Mathf.Min(
                    RetryBaseDelayS * Mathf.Pow(2f, attempts), RetryMaxDelayS);
                _retryCount[c] = attempts + 1;
                _retryAt[c] = Time.realtimeSinceStartup + delay;
                UnityEngine.Debug.LogWarning("[ChunkManager] tile " + tileKey +
                    " non disponibile: prossimo tentativo per " +
                    chunk.key + " tra " + (int)delay + "s (n." +
                    (attempts + 1) + ")");
                // B3: niente vuoto sotto il player mentre la tile genera sul
                // server: costruiamo un TERRENO PIANO temporaneo (con collider)
                // che impedisce la caduta. Al retry riuscito il ramo sotto
                // Distrugge questa root e ricostruisce col vero DEM.
                if (chunk.root == null)
                    BuildFlatTerrainFallback(chunk, tileKey);
            }
            else
            {
                // retry riuscito (o primo tentativo): nessuna attesa residua
                _retryAt.Remove(c);
                _retryCount.Remove(c);
                if (chunk.root != null)
                {
                    chunk.Destroy();
                    chunk.root = null;
                }
                // CRITICO per LocationHud/MinimapHud: BuiltChunks() filtra su
                // geo != null, senza questo assegnamento gli HUD restano muti
                chunk.geo = bundle.geo;
                var clock = Stopwatch.StartNew();
                // C# vieta yield dentro try/catch: pompiamo la coroutine
                // esterna a mano per intercettare le eccezioni di build
                IEnumerator build = ChunkBuilder.Build(this, chunk, bundle.geo, clock, CurrentBuildBudgetMs);
                bool completed = false;
                while (true)
                {
                    bool more;
                    try { more = build.MoveNext(); }
                    catch (Exception e)
                    {
                        UnityEngine.Debug.LogError("[ChunkManager] errore build chunk " +
                            c.x + "," + c.y + ": " + e);
                        break;
                    }
                    if (!more) { completed = true; break; }

                    // Guardie DOPO il primo MoveNext: l'iteratore e' lazy e
                    // chunk.root viene assegnato proprio dentro la prima
                    // MoveNext, controllarlo prima abortirebbe ogni chunk
                    // all'istante. Qui la build e' sospesa su uno yield:
                    // l'epoca puo' essere cambiata (fix GPS tardivo) oppure
                    // UnloadFar puo' aver gia' scaricato il chunk.
                    if (epoch != WorldOrigin.Epoch)
                    {
                        OsmDiag.Log("[ChunkManager] chunk " + c.x + "," + c.y +
                            " scartato: origine cambiata durante la build");
                        if (chunk.root != null)
                        {
                            // nessun altro l'ha ancora tolto: pulizia completa
                            _chunks.Remove(c);
                            ReleaseTile(tileKey);
                            chunk.Destroy();
                        }
                        // else: UnloadFar/UnloadAll hanno gia' rimosso il chunk
                        // da _chunks e liberato la tile, non toccare nulla
                        break;
                    }
                    if (chunk.root == null)
                    {
                        OsmDiag.Log("[ChunkManager] chunk " + c.x + "," + c.y +
                            " build interrotta (chunk scaricato)");
                        break;
                    }
                    yield return build.Current;
                }
                if (completed)
                {
                    OsmDiag.Log("[ChunkManager] chunk " + c.x + "," + c.y + " costruito");
                    _builtSinceCompact++;
                    // Riflesso uova: il primo chunk snellito lascia un uovo con
                    // coordinate reali, registrato ad Android dal canale canonico.
                    if (chunk.root != null)
                        ChunkStreamingBridge.GrantOptimizedEgg(chunk.root.transform.position);
                }
            }

            _inFlight.Remove(c);
            _activeBuilds--;
        }

        /// <summary>Costruisce un chunk vuoto ma SOLIDO quando la tile geo non
        /// e' ancora disponibile: un quadrilatero piano (TerrainChunk flat +
        /// MeshCollider) alla quota del DEM gia' registrato nelle vicinanze, o
        /// a 0 s.l.m. senza. Cosi' il player non precipita nel vuoto mentre il
        /// server genera la zona; il retry di BuildChunkCoroutine Distruggerà'
        /// questo scaffolding e ricostruirà il chunk vero.</summary>
        private void BuildFlatTerrainFallback(ChunkData chunk, string tileKey)
        {
            try
            {
                var root = new GameObject(chunk.key + " [vuoto]");
                chunk.root = root;
                if (ChunkRootParent != null)
                    root.transform.SetParent(ChunkRootParent, false);

                if (!WorldOrigin.Initialized)
                    WorldOrigin.Init(41.9028, 12.4964);

                Vector3 originWorld = WorldOrigin.ToWorld(chunk.center);
                // rialzo il piano alla quota locale: evita da un lato la buca a
                // y=0 se intorno c'e' gia' del DEM registrato, e resta -0.05 m
                // sotto il calpestabile come ogni terreno TerrainChunk.
                float support = TileElevation.HeightAt(chunk.center.lat, chunk.center.lng);
                root.transform.position = new Vector3(originWorld.x, support, originWorld.z);

                System.Func<GeoLL, Vector3> toLocal = ll =>
                {
                    var w = WorldOrigin.ToWorld(ll.a, ll.o);
                    return new Vector3(w.x - originWorld.x, 0f, w.z - originWorld.z);
                };
                GeoCoord sw = CityGrid.ChunkCorner(chunk.index);
                GeoCoord ne = CityGrid.ChunkCorner(
                    new Vector2Int(chunk.index.x + 1, chunk.index.y + 1));
                Vector3 cSW = toLocal(new GeoLL { a = sw.lat, o = sw.lng });
                Vector3 cNE = toLocal(new GeoLL { a = ne.lat, o = ne.lng });
                Rect bounds = new Rect(cSW.x, cSW.z, cNE.x - cSW.x, cNE.z - cSW.z);

                // heights null -> BuildFlatMesh: piano unico con MeshCollider.
                // politico: niente LOD sul fallback (lod resta -1, SetLod esce
                // per via di !built), gli HUD filtrano per geo!=null.
                chunk.terrainGo = TerrainChunk.Create(root.transform, "Terreno",
                    bounds, null);
                OsmDiag.Log("[ChunkManager] " + chunk.key +
                    " fallback PIANO temporaneo (geo assente, tile " + tileKey +
                    ", quota supporto " + support.ToString("F1") + " m)");
            }
            catch (System.Exception e)
            {
                if (chunk.root != null)
                {
                    UnityEngine.Object.Destroy(chunk.root);
                    chunk.root = null;
                }
                UnityEngine.Debug.LogError("[ChunkManager] fallback terreno piano per " +
                    chunk.key + " fallito: " + e);
            }
        }

        private IEnumerator EnsureTile(string tileKey)
        {
            // un solo download per tile anche se piu' chunk la richiedono insieme
            while (_loading.Contains(tileKey))
                yield return null;

            if (_tiles.ContainsKey(tileKey))
            {
                _tiles[tileKey].refs++;
                yield break;
            }

            // tile nota-mancante di poco fa: non rifare subito l'intero fetch
            // (evita la catena di download seriali a vuoto sugli stessi chunk)
            float cd;
            if (_tileCooldownAt.TryGetValue(tileKey, out cd) &&
                Time.realtimeSinceStartup < cd)
                yield break;

            var bundle = new TileBundle { refs = 1 };
            _loading.Add(tileKey);
            _tiles[tileKey] = bundle;

            TileGraphDoc graph = null;
            TileGeoDoc geo = null;
            yield return TileClient.FetchGraph(tileKey, r => graph = r);

            // la prima generazione lato server di una zona mai visitata puo'
            // richiedere minuti: avvisiamo l'utente e ritentiamo la geo,
            // altrimenti la tile resta mezza vuota e il player cade nel vuoto
            bool needsNet = !System.IO.File.Exists(TileClient.TileGraphCachePath(tileKey)) ||
                            !System.IO.File.Exists(TileClient.TileGeoCachePath(tileKey));
            if (needsNet && !_geoWaitToasted)
            {
                _geoWaitToasted = true;
                Toast("Preparo la mappa di questa zona: la prima volta puo' richiedere 1-2 minuti...");
            }
            var retryWait = new WaitForSecondsRealtime(5f);
            for (int attempt = 0; attempt < 3 && geo == null; attempt++)
            {
                if (attempt > 0)
                {
                    OsmDiag.Log("[ChunkManager] geo " + tileKey +
                        " assente, ritento (" + (attempt + 1) + "/3)");
                    yield return retryWait;
                }
                yield return TileClient.FetchGeo(tileKey, r => geo = r);
            }
            _loading.Remove(tileKey);

            if (geo == null)
            {
                // senza geo i chunk non si costruiscono: scartiamo la tile e
                // mettiamo un cooldown per non riscaricarla a vuoto; il retry
                // dei chunk che la usano e' gestito da _retryAt/_retryCount
                OsmDiag.Log("[ChunkManager] tile " + tileKey + " NON disponibile (graph=" +
                    (graph != null) + ")");
                _tiles.Remove(tileKey);   // libera il posto, retry al prossimo giro
                _tileCooldownAt[tileKey] = Time.realtimeSinceStartup + TileCooldownS;
                yield break;
            }
            _tileCooldownAt.Remove(tileKey);
            bundle.graph = graph;
            bundle.geo = geo;
            if (graph != null)
                TileRoadNetwork.Ensure().AddTile(tileKey, graph);
            // una tile DEM nuova puo' rialzare strade gia' costruite che la
            // build aveva campionato a y=0 (punti fuori dal registro di allora).
            // In modalita' PIATTA il rebuild strade e' pura spesa: il terreno
            // resta a quota 0 per scelta di prodotto (CityConfig.WorldHeights)
            // e lo Schedule lo rifarebbe ogni volta senza alcun effetto visivo.
            if (geo != null && TileElevation.Register(geo)
                && CityConfig.WorldHeights != WorldHeightMode.Flat)
                ScheduleRoadsRebuildsForTile(geo);
            OsmDiag.Log("[ChunkManager] tile " + tileKey + " caricata (graph=" +
                (graph != null) + ", geo=" + (geo != null) + ")");
        }

        private void UnloadFar(Vector2Int cur)
        {
            // Isteresi storica (4) su RAM normale; su RAM bassa l'anello attivo
            // si restringe a 2 e il mondo scarica prima invece di accumolarsi.
            // Il 3x3 centrale non viene mai toccato: sotto i piedi c'e' sempre
            // terreno con collider, anche durante la guida veloce.
            int radius = ChunkStreamingConfig.EffectiveUnloadRadius();
            List<Vector2Int> toRemove = null;
            foreach (var kv in _chunks)
            {
                int ring = RingDistance(kv.Key, cur);
                if (ring <= radius || ring <= 1) continue;
                if (toRemove == null) toRemove = new List<Vector2Int>();
                toRemove.Add(kv.Key);
            }
            if (toRemove == null) return;
            if (ChunkStreamingConfig.Diagnostics)
                OsmDiag.Log("[ChunkManager] scarico anticipato: " + toRemove.Count +
                    " chunk oltre anello " + radius + " (UnloadRadius=" + UnloadRadius + ")");
            foreach (var key in toRemove)
            {
                var chunk = _chunks[key];
                _chunks.Remove(key);
                _retryAt.Remove(key);
                _retryCount.Remove(key);
                ReleaseTile(CityGrid.TileKeyOfChunk(key));
                chunk.Destroy();
            }
        }

        private void ReleaseTile(string tileKey)
        {
            TileBundle bundle;
            if (!_tiles.TryGetValue(tileKey, out bundle)) return;
            bundle.refs--;
            if (bundle.refs <= 0)
            {
                _tiles.Remove(tileKey);
                TileElevation.Unregister(tileKey);
                if (TileRoadNetwork.Instance != null)
                    TileRoadNetwork.Instance.RemoveTile(tileKey);
            }
        }

        /// <summary>
        /// Mete in coda di ricalcolo le strade dei chunk gia' costruiti i cui
        /// bounds (con margine strade) cadono nel bbox della tile DEM appena
        /// registrata: alla build originale quei punti erano MISS (nessuna tile
        /// copriva) e le strade sono finite a y=0 sotto il terreno rialzato.
        /// Ora che il DEM c'e', vanno riallineate (solo layer strade).
        /// </summary>
        private void ScheduleRoadsRebuildsForTile(TileGeoDoc geo)
        {
            if (geo == null || geo.bbox == null || geo.bbox.Length < 4)
                return;
            double latMin = geo.bbox[0], lonMin = geo.bbox[1];
            double latMax = geo.bbox[2], lonMax = geo.bbox[3];

            // Le strade estendono il nastro fino a ~60 m oltre i bounds del
            // chunk (RoadRenderer margin): sopradimensioniamo i margini per
            // essere sicuri di ricostruire anche i soli vertici di bordo.
            const double marginLat = 0.0020;   // ~220 m
            const double marginLon = 0.0027;   // ~220 m

            int scheduled = 0;
            foreach (var kv in _chunks)
            {
                ChunkData cd = kv.Value;
                if (cd == null || !cd.built || cd.root == null) continue;
                GeoCoord sw = CityGrid.ChunkCorner(cd.index);
                GeoCoord ne = CityGrid.ChunkCorner(
                    new Vector2Int(cd.index.x + 1, cd.index.y + 1));
                // nessuna intersezione col bbox (espanso)? salta
                if (ne.lat < latMin - marginLat || sw.lat > latMax + marginLat) continue;
                if (ne.lng < lonMin - marginLon || sw.lng > lonMax + marginLon) continue;
                if (_roadsRebuild.Add(kv.Key)) scheduled++;
            }
            if (scheduled > 0)
                OsmDiag.Log("[DEM] tile " + geo.tile +
                    " registrata: strade di " + scheduled +
                    " chunk da riallineare all'altimetria");
        }

        /// <summary>Pompa del riallineamento strade: svuota _roadsRebuild con un
        /// massimo di pezzi per tick (il meshing e' CPU-only, ma resta dentro i
        /// guard). La deduplicazione per chunk e' data dall'HashSet.</summary>
        private void RebuildRoadsForNewDem()
        {
            if (_roadsRebuild.Count == 0) return;
            const int maxPerTick = 4;
            int done = 0;
            var ready = new List<Vector2Int>(_roadsRebuild);
            foreach (var c in ready)
            {
                if (done >= maxPerTick) break;
                _roadsRebuild.Remove(c);
                if (!_chunks.ContainsKey(c) || _inFlight.Contains(c)) continue;
                done++;
                StartCoroutine(RebuildRoadsCoroutine(c));
            }
        }

        private IEnumerator RebuildRoadsCoroutine(Vector2Int c)
        {
            int epoch = WorldOrigin.Epoch;
            ChunkData chunk;
            if (!_chunks.TryGetValue(c, out chunk) || chunk == null) yield break;
            if (!chunk.built || chunk.root == null || chunk.geo == null) yield break;
            if (epoch != WorldOrigin.Epoch) yield break;
            try
            {
                ChunkBuilder.BuildRoadsOnly(this, chunk);
            }
            catch (Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkManager] roads-only " +
                    c.x + "," + c.y + ": " + e);
            }
        }

        /// <summary>True se il chunk e' stato costruito (terreno e contenuti
        /// pronti). Usato dal gate di spawn del primo chunk in CityChunkedWorld.</summary>
        public bool IsChunkBuilt(Vector2Int idx)
        {
            ChunkData cd;
            return _chunks.TryGetValue(idx, out cd) && cd != null && cd.built;
        }

        /// <summary>
        /// Diagnostica del terreno sotto un punto mondo: stato del chunk, del GO
        /// terreno e del SUO MeshCollider (attivo? mesh valida e con bounds
        /// finiti?), poi un raycast dall'alto che elenca i collider realmente
        /// registrati nella fisica nella colonna. Serve a capire i "nessun
        /// terreno sotto il player": se i chunk sono 'built' ma la fisica non
        /// vede i collider, la frase raccolta qui dice esattamente cosa manca.
        /// </summary>
        public bool DiagnoseTerrain(Vector3 worldPos)
        {
            try
            {
                if (!WorldOrigin.Initialized)
                {
                    OsmDiag.Log("[ChunkManager] DiagnoseTerrain: WorldOrigin non inizializzato");
                    return false;
                }
                GeoCoord g = WorldOrigin.ToGeo(worldPos);
                Vector2Int c = CityGrid.ChunkIndexOf(g.lat, g.lng);
                ChunkData chunk;
                bool present = _chunks.TryGetValue(c, out chunk) && chunk != null;
                OsmDiag.Log("[ChunkManager] DiagnoseTerrain terreno sotto (" +
                    worldPos.x.ToString("F1", System.Globalization.CultureInfo.InvariantCulture) + "," +
                    worldPos.z.ToString("F1", System.Globalization.CultureInfo.InvariantCulture) +
                    ",y=" + worldPos.y.ToString("F1", System.Globalization.CultureInfo.InvariantCulture) +
                    ") -> chunk " + c.x + "," + c.y +
                    " presente=" + present +
                    (present ? " built=" + chunk.built + " lod=" + chunk.lod : ""));

                if (!present || chunk.terrainGo == null)
                {
                    OsmDiag.Log("[ChunkManager] DiagnoseTerrain: terrainGo NULL per il chunk " +
                        c.x + "," + c.y);
                }
                else
                {
                    var go = chunk.terrainGo;
                    var col = go.GetComponent<MeshCollider>();
                    var mf = go.GetComponent<MeshFilter>();
                    if (mf == null)
                        OsmDiag.Log("[ChunkManager] DiagnoseTerrain: NESSUN MeshFilter sul GO terreno");
                    var sb = new StringBuilder();
                    sb.Append("[ChunkManager] DiagnoseTerrain terrainGo=" + go.name +
                        " active=" + go.activeInHierarchy + " layer=" + go.layer);
                    if (col == null)
                    {
                        sb.Append(" NO-MeshCollider");
                    }
                    else
                    {
                        var mesh = col.sharedMesh;
                        sb.Append(" collider.enabled=" + col.enabled +
                            " convex=" + col.convex);
                        if (mesh == null)
                        {
                            sb.Append(" sharedMesh=NULL");
                        }
                        else
                        {
                            Vector3 bmin = mesh.bounds.min;
                            Vector3 bmax = mesh.bounds.max;
                            bool finito = !float.IsNaN(bmax.y) && !float.IsInfinity(bmax.y);
                            sb.Append(" sharedMeshVerts=" + mesh.vertexCount +
                                " tris=" + (mesh.triangles.Length / 3) +
                                " boundsValide=" + finito +
                                " worldBoundsMin=" + bmin +
                                " worldBoundsMax=" + bmax + " posY=" +
                                go.transform.position.y.ToString("F2",
                                    System.Globalization.CultureInfo.InvariantCulture));
                        }
                    }
                    OsmDiag.Log(sb.ToString());
                }

                // quali collider ESISTONO davvero nella colonna sopra il punto?
                // Se il terreno e' SOTTO il player i raycast verso il basso dal
                // player lo vedono; se manca anche dall'alto, la fisica non lo
                // contiene e il problema e' il collider, non la quota
                var seen = new System.Collections.Generic.HashSet<string>();
                // Origine ancorata alla superficie DEM (zone di montagna): il
                // terreno assoluto sta anche a 1200+ m, oltre i 600 fissi.
                Vector3 probeFrom = worldPos + Vector3.up * 600f;
                float probeDem = TileElevation.HeightAtWorld(worldPos);
                if (probeDem + 700f > probeFrom.y) probeFrom.y = probeDem + 700f;
                RaycastHit[] above = Physics.RaycastAll(
                    probeFrom, Vector3.down, 1400f);
                for (int i = 0; i < above.Length &&
                    i < ChunkManager.DiagnosticsMaxHits; i++)
                    seen.Add(above[i].collider.name + "@y" +
                        above[i].point.y.ToString("F1",
                            System.Globalization.CultureInfo.InvariantCulture));
                var hitList = new StringBuilder();
                hitList.Append("[ChunkManager] DiagnoseTerrain colonna (ancorata DEM) 1400m: " +
                    above.Length + " hit [");
                int n = 0;
                foreach (var s in seen)
                {
                    if (n++ > 0) hitList.Append(", ");
                    hitList.Append(s);
                }
                hitList.Append("]");
                OsmDiag.Log(hitList.ToString());
                return above.Length > 0;
            }
            catch (System.Exception e)
            {
                OsmDiag.Log("[ChunkManager] DiagnoseTerrain errore: " + e.Message);
                return false;
            }
        }

        
        /// <summary>Restituisce true se il terreno di questo chunk e' pronto
        /// per la fisica: collider attivo, mesh valida con bounds finiti.
        /// Il chiamante (CityChunkedWorld) puo' usarlo prima di aprire lo spawn:
        /// se false, il ponte di sicurezza va mantenuto e il player non deve
        /// cadere nel vuoto.</summary>


        /// <summary>Restituisce true se il terreno di questo chunk e' pronto
        /// per la fisica: collider attivo, mesh valida con bounds finiti.
        /// Il chiamante (CityChunkedWorld) puo' usarlo prima di aprire lo spawn:
        /// se false, il ponte di sicurezza va mantenuto e il player non deve
        /// cadere nel vuoto.</summary>
        public bool VerifyTerrainReady(Vector3 worldPos)
        {
            try
            {
                if (!WorldOrigin.Initialized) return false;
                GeoCoord g = WorldOrigin.ToGeo(worldPos);
                Vector2Int c = CityGrid.ChunkIndexOf(g.lat, g.lng);
                ChunkData chunk;
                if (!_chunks.TryGetValue(c, out chunk) || chunk == null || !chunk.built)
                    return false;
                if (chunk.terrainGo == null) return false;
                var go = chunk.terrainGo;
                if (!go.activeInHierarchy) return false;
                var col = go.GetComponent<MeshCollider>();
                if (col == null) return false;
                if (!col.enabled) return false;
                var mesh = col.sharedMesh;
                if (mesh == null) return false;
                if (mesh.vertexCount == 0) return false;
                Vector3 b = mesh.bounds.size;
                return !float.IsNaN(b.y) && !float.IsInfinity(b.y) && b.x > 0f && b.z > 0f;
            }
            catch (System.Exception e)
            {
                OsmDiag.Log("[ChunkManager] VerifyTerrainReady errore: " + e.Message);
                return false;
            }
        }

private const int DiagnosticsMaxHits = 8;

        /// <summary>Ferma i report di avanzamento (dopo CityReady lo splash
        /// non ha piu' bisogno di essere aggiornato).</summary>
        public void StopProgressReporting()
        {
            ProgressReporting = false;
        }

        /// <summary>Compatta le risorse native orfane dei chunk scaricati senza
        /// fermare lo streaming: mesh/GameObject distrutti restano in memoria
        /// finche' Unity non fa un passaggio di UnloadUnusedAssets. Su RAM bassa
        /// il trigger scatta subito, altrimenti ogni 4 chunk costruiti.</summary>
        private void MaybeCompactMemory()
        {
            if (_compacting || Time.unscaledTime < _nextCompactAt) return;
            var profile = AdaptivePerformanceProfile.Instance;
            bool low = profile != null &&
                profile.Current == AdaptivePerformanceProfile.Tier.Low;
            if (!low && _builtSinceCompact < ChunkStreamingConfig.CompactAfterBuilds) return;

            _builtSinceCompact = 0;
            _nextCompactAt = Time.unscaledTime + ChunkStreamingConfig.CompactCooldownS;
            _compacting = true;
            StartCoroutine(CompactChunkResources());
        }

        private IEnumerator CompactChunkResources()
        {
            // Un solo cooldown: nessuna compattazione sovrapposta fra tick.
            yield return Resources.UnloadUnusedAssets();
            var profile = AdaptivePerformanceProfile.Instance;
            if (profile != null)
                TileClient.TrimPrefetch(profile.PrefetchKeep);
            _compacting = false;
            if (ChunkStreamingConfig.Diagnostics)
                OsmDiag.Log("[ChunkManager] risorse chunk compattate (chunk=" +
                    _chunks.Count + ", pending=" + _pending.Count + ")");
        }

        // ── progresso caricamento città (splash Miacitta) ─────────────
        // Invia a Bridge ("CityProgress") un JSON con fase, percentuale e
        // byte letti. Fasi: Mappa (tile graph+geo) 0-40%, Costruzione
        // (chunk buildati) 40-95%; CityChunkedWorld chiude con il CityReady.
        private void MaybeReportCityProgress()
        {
            if (!ProgressReporting) return;
            if (Time.unscaledTime < _nextProgressAt) return;
            _nextProgressAt = Time.unscaledTime + ProgressIntervalS;

            try
            {
                GeoCoord g = WorldOrigin.ToGeo(target.position);
                Vector2Int cur = CityGrid.ChunkIndexOf(g.lat, g.lng);

                // tile attese: chiavi uniche dei chunk nel raggio di carico (5x5)
                var seen = new HashSet<string>();
                for (int dx = -LoadRadius; dx <= LoadRadius; dx++)
                    for (int dz = -LoadRadius; dz <= LoadRadius; dz++)
                        seen.Add(CityGrid.TileKeyOfChunk(
                            new Vector2Int(cur.x + dx, cur.y + dz)));
                int expectedTiles = Mathf.Max(1, seen.Count);

                // avanzamento tile: ogni tile pesa 1.5 (graph 0.5 + geo 1.0)
                double tileP = 0.0;
                foreach (var kv in _tiles)
                {
                    var b = kv.Value;
                    if (b.graph != null) tileP += 0.5;
                    if (b.geo != null) tileP += 1.0;
                }
                tileP = Math.Min(1.0, tileP / (expectedTiles * 1.5));
                // se una tile manca davvero (offline/server giu') il progresso
                // non deve restare bloccato per sempre sotto il 40%
                if (tileP < 1.0 && Time.unscaledTime - _progressStart > TilePhaseFallbackS)
                    tileP = 0.99;

                double buildP = Math.Min(1.0, (double)BuiltCount / ExpectedChunkCount);
                double raw = tileP < 1.0
                    ? tileP * 40.0
                    : 40.0 + buildP * 55.0;
                int percent = Mathf.Clamp((int)Math.Round(raw, MidpointRounding.AwayFromZero), 0, 95);

                string phase = tileP < 1.0 ? "Mappa"
                    : buildP < 1.0 ? "Costruzione"
                    : "Quasi pronto";
                string section = ChunkBuilder.CurrentBuildSection;
                long bytes = TileClient.TotalBytes;

                string json = "{\"phase\":\"" + phase + "\",\"percent\":" + percent +
                    ",\"bytes\":" + bytes + ",\"section\":\"" + section + "\"}";
                try
                {
                    Huntix.Bridge.UnityBridge.SendMessageToAndroid("CityProgress", json);
                }
                catch (Exception e)
                {
                    UnityEngine.Debug.LogWarning("[ChunkManager] CityProgress: " + e.Message);
                }
            }
            catch (Exception e)
            {
                UnityEngine.Debug.LogWarning("[ChunkManager] report progresso: " + e.Message);
            }
        }

        // ── LOD ─────────────────────────────────────────────────

        private void UpdateLods(Vector2Int cur)
        {
            foreach (var kv in _chunks)
            {
                int d = Mathf.Max(Mathf.Abs(kv.Key.x - cur.x), Mathf.Abs(kv.Key.y - cur.y));
                int lod = d <= 1 ? 0 : d <= LoadRadius ? 1 : 2;
                kv.Value.SetLod(lod);
                kv.Value.lastTouch = Time.time;
            }
        }

        // ── rebase ──────────────────────────────────────────────

        private void OnRebased(Vector3 delta)
        {
            // Un delta non finito non deve mai raggiungere i root: il vecchio
            // codice li spostava di NaN e lanciava l'Uncaught error visibile
            // nel log 2026-11-25. Il guard in WorldOrigin.TryRebase rende questo
            // caso impossibile, qui resta come difesa secondaria.
            if (!WorldOrigin.IsFinite(delta))
            {
                OsmDiag.Log("[ChunkManager] REBASE IGNORATO: delta non finito " +
                    delta.ToString("F2"));
                return;
            }
            foreach (var kv in _chunks)
            {
                if (kv.Value.root != null)
                    kv.Value.root.transform.position -= delta;
            }
            if (target != null)
            {
                // Muovere direttamente un CharacterController abilitato senza
                // ri-registrarlo desincronizza la sweep interna dal transform
                // (il player puo' passare attraverso i collider appena
                // ri-ribasato). Spegni-trasloca-riaccendi + sync esplicito.
                var cc = target.GetComponent<CharacterController>();
                bool ccWasEnabled = cc != null && cc.enabled;
                if (cc != null) cc.enabled = false;
                try
                {
                    target.position -= delta;
                    var rb = target.GetComponentInParent<Rigidbody>();
                    if (rb == null) rb = target.GetComponentInChildren<Rigidbody>();
                    if (rb != null) rb.position -= delta;
                    Physics.SyncTransforms();
                }
                finally
                {
                    // Anche se un collider/rigidbody lancia, il player non resta
                    // con il CharacterController spento.
                    if (cc != null && ccWasEnabled) cc.enabled = true;
                }
            }
        }

        // ── API pubbliche ───────────────────────────────────────

        /// <summary>Ferma lo streaming in vista della chiusura dell'Activity Unity
        /// (uscita alla Home). Disattiva lo streaming, ferma il tick loop e le
        /// coroutine di build in volo PRIMA che il teardown dell'engine distrugga
        /// il runtime: in gara con lo smontaggio un TileClient/thread di build che
        /// richiama Unity puo' provocare un crash nativo (SIGSEGV) del processo,
        /// che pero' resta vivo per mostrare la Home nativa.</summary>
        public void StopStreaming()
        {
            StreamingEnabled = false;
            try
            {
                StopAllCoroutines();
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogWarning("[ChunkManager] StopStreaming coroutine: " + e.Message);
            }
            _tickLoop = null;
            _pendingSet.Clear();
            OsmDiag.Log("[ChunkManager] streaming fermato (uscita Activity Unity)");
        }

        public void UnloadAll()
        {
            // StopAllCoroutines ferma le build in volo E il tick loop dedicato.
            // Il tick loop viene subito riavviato (EnsureStreamingLoop) per la
            // nuova origine: senza questo il teletrasporto (CENTRA GPS) lasciava
            // il mondo blu e vuoto all'infinito (chunks=0 costruiti=0).
            StopAllCoroutines();
            _tickLoop = null;
            _activeBuilds = 0;
            _pending.Clear();
            _pendingSet.Clear();
            _inFlight.Clear();
            _retryAt.Clear();
            _retryCount.Clear();
            _tileCooldownAt.Clear();
            _roadsRebuild.Clear();
            _loading.Clear();
            foreach (var kv in _chunks) kv.Value.Destroy();
            _chunks.Clear();
            _tiles.Clear();
            TileElevation.Reset();
            EnsureStreamingLoop();
        }

        /// <summary>Scarica l'INTERO mondo di gioco (chunk, veicoli, NPC,
        /// edifici, materiali) SENZA riavviare lo streaming: serve UNA SOLA volta
        /// prima di chiudere l'Activity Unity da Android. Il teardown dell'engine
        /// (mUnityPlayer.destroy) con una scena ancora gigante (15 chunk, 1200+
        /// veicoli, 5800 edifici/chunk) ci mette ~10s e durante lo smontaggio un
        /// sistema in distruzione crashe in SIGSEGV (log: Exit -> ~10s -> SIGNALED
        /// signal=11, trace nullo). Svuotando la scena qui l'engine smonta quasi
        /// nulla e il processo resta vivo pulito sulla Home nativa. NON chiama
        /// EnsureStreamingLoop (il tick loop non deve ripartire in uscita).</summary>
        public void UnloadWorldForExit()
        {
            try
            {
                StopAllCoroutines();
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogWarning("[ChunkManager] UnloadWorldForExit coroutine: " + e.Message);
            }
            _tickLoop = null;
            _pending.Clear();
            _pendingSet.Clear();
            _inFlight.Clear();
            _retryAt.Clear();
            _retryCount.Clear();
            _tileCooldownAt.Clear();
            _roadsRebuild.Clear();
            _loading.Clear();
            foreach (var kv in _chunks) kv.Value.Destroy();
            _chunks.Clear();
            _tiles.Clear();
            TileElevation.Reset();
            OsmDiag.Log("[ChunkManager] mondo scaricato prima del teardown (uscita Activity Unity)");
        }

        /// <summary>Android -> Unity: applica i limiti di streaming a caldo.
        /// Se il raggio di scarico si restringe, il prossimo tick libera subito
        /// i chunk fuori dall'anello attivo senza riavviare lo streaming.</summary>
        public void ApplyStreamingSettings(string json)
        {
            ChunkStreamingConfig.ApplyFromAndroid(json);
            if (target != null && WorldOrigin.IsFinite(target.position))
            {
                GeoCoord g = WorldOrigin.ToGeo(target.position);
                UnloadFar(CityGrid.ChunkIndexOf(g.lat, g.lng));
            }
        }

        /// <summary>Stato letto da Android (ChunkStreamingStats + getChunkStreamingStatus).</summary>
        public string GetStreamingStatusJson()
        {
            return "{\"loaded\":" + _chunks.Count +
                ",\"built\":" + BuiltCount +
                ",\"pending\":" + _pending.Count +
                ",\"activeBuilds\":" + _activeBuilds +
                ",\"tiles\":" + _tiles.Count +
                ChunkStreamingConfig.StatusJson().Substring(1) + "}";
        }

        public int LoadedCount => _chunks.Count;

        /// <summary>Chunk effettivamente costruiti (terreno e collider pronti).</summary>
        public int BuiltCount
        {
            get
            {
                int n = 0;
                foreach (var kv in _chunks)
                    if (kv.Value != null && kv.Value.built) n++;
                return n;
            }
        }

        /// <summary>Chunk costruiti (con documento tile) per HUD/minimap.</summary>
        public List<ChunkData> BuiltChunks()
        {
            var list = new List<ChunkData>(_chunks.Count);
            foreach (var kv in _chunks)
                if (kv.Value != null && kv.Value.built && kv.Value.geo != null)
                    list.Add(kv.Value);
            return list;
        }
    }
}
