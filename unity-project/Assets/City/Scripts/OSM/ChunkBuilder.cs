using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using UnityEngine;

namespace City.OSM
{
    /// <summary>
    /// Costruisce il contenuto di un chunk a partire dalle tile (graph + geo)
    /// gia' caricate. Lavora a step con budget di millisecondi per frame per
    /// non scatenare lag durante lo streaming.
    ///
    /// Ogni sezione (terreno, strade, edifici, natura, veicoli) e' isolata:
    /// un'eccezione in una sezione NON abortisce piu' la costruzione del chunk
    /// (prima il chunk restava senza built=true -> niente LOD/collider) ma
    /// viene loggata con il nome della sezione e la costruzione prosegue.
    /// Negli edifici la protezione e' per-record: un solo edificio "velenoso"
    /// viene saltato invece di buttare via tutto il chunk.
    /// </summary>
    public static class ChunkBuilder
    {
        // Controllo piu' frequente del budget per-frame: con 40 edifici per step
        // un singolo step poteva superare i 24 ms e il frame schizzava a 400 ms
        // (log Roma). Il yield avviene comunque solo oltre BuildBudgetMs, quindi
        // abbassare il passo non aumenta i frame persi, limita l'overshoot.
        private const int BuildingsPerStep = 12;
        private const int TreesPerStep = 120;
        /// <summary>Step effettivo configurabile da Android (4..32); il default
        /// resta 12 come nel ramo storico, nessun cambiamento di gameplay.</summary>
        private static int BuildingsPerStepNow
        {
            get { return Mathf.Clamp(ChunkStreamingConfig.YieldEveryBuildings, 4, 32); }
        }

        /// <summary>Cap edifici esterni per chunk (1 km²). 320 = valore
        /// storico del ramo `unity` (default, prestazioni verificate: ~15.700
        /// edifici in 49 chunk, frame fluidi). I log del 23/11 con 13.614
        /// edifici in un solo chunk avevano build da secondi e frame 100-400
        /// ms: per questo esiste un tetto. I dati restano TUTTI nei tile
        /// (uova, POI e spawn non cambiano): si istanziano solo i più vicini
        /// al centro del chunk.
        /// CITTÀ VIVA: configurabile via CityConfig.PlacedBuildingsPerChunk;
        /// tetto 640 (una casa ogni ~1562 m²) oltre il quale Renderer e
        /// collider costano più del beneficio visivo.</summary>
        public const int DefaultMaxPlacedBuildingsPerChunk = 320;
        // SPINTA 1: tetto alzato 640 -> 1200. Il valore ATTIVO resta
        // CityConfig.PlacedBuildingsPerChunk = 640; il tetto serve solo a
        // consentire le prossime spinte (800/1000/1200) senza toccare qui.
        public const int HardMaxPlacedBuildingsPerChunk = 1200;
        private static int _maxPlacedBuildingsPerChunk = DefaultMaxPlacedBuildingsPerChunk;

        /// <summary>Dimensiona il numero massimo di edifici esterni per chunk.
        /// Valori &lt; 1 vengono ignorati (resta il default storico 320).</summary>
        public static void ConfigurePlacedBuildings(int desired)
        {
            if (desired < 1) return;
            _maxPlacedBuildingsPerChunk = Mathf.Clamp(desired, 1,
                HardMaxPlacedBuildingsPerChunk);
            OsmDiag.Log("[Builder] cap edifici/chunk=" +
                _maxPlacedBuildingsPerChunk + " (richiesto=" + desired +
                ", tetto=" + HardMaxPlacedBuildingsPerChunk + ")");
        }

        private struct BuildingCandidate
        {
            public TileBuildingRec rec;
            public Vector3 pos;
            public float dist2;
            /// <summary> Casa visitabile configurata: va sistemata PRIMA del
            /// taglio a 320 edifici e non viene scartata vicino ai POI. </summary>
            public bool priority;
        }

        /// <summary>Sezione (italiano) attualmente in costruzione nell'ultimo
        /// chunk processato: alimenta lo splash "Sto caricando: X". Letto da
        /// ChunkManager per il report CityProgress; vuota se nessuna build.</summary>
        public static string CurrentBuildSection = "";

        // Audit 23/11: un chunk e' finito in 21204 ms, ma il profiler diceva
        // `chunk:0,21ms` perche' misurava solo la pompa di ChunkManager, non
        // la coroutine di build. Ogni cambio di sezione chiude il cronometro
        // della precedente: se supera 100 ms scriviamo DOVE e' andato il
        // tempo. Il cronometro e' statico perche' MaxConcurrentBuilds = 1.
        private static readonly Stopwatch _sectionClock = new Stopwatch();
        private static string _sectionName = "";

        private static void Section(string name)
        {
            if (_sectionClock.IsRunning)
            {
                long ms = _sectionClock.ElapsedMilliseconds;
                // Include gli yield: e' il tempo PERCEPITO dal player, ed e'
                // quello che dobbiamo spiegare quando il frame salta.
                if (ms >= 100)
                    OsmDiag.Log("[Builder][Section] " + _sectionName +
                        " ms=" + ms + " (include attese fra yield)");
            }
            CurrentBuildSection = name;
            _sectionName = name;
            _sectionClock.Reset();
            _sectionClock.Start();
        }

        /// <summary>Il chunk puo' essere scaricato/rebasato DA UN ALTRO COROUTINE
        /// mentre questa build e' sospesa su uno yield (guida veloce, fix GPS).
        /// `Object.Destroy` e' differito a fine frame, quindi non basta fidarsi
        /// del vecchio riferimento: dopo OGNI sospensione riverifichiamo che la
        /// root sia ancora viva prima di toccare i suoi Transform/GameObject.
        /// </summary>
        private static bool ChunkAlive(ChunkData chunk)
        {
            return chunk != null && chunk.root != null &&
                chunk.root.transform != null;
        }

        /// <summary>Chiave stabile di un edificio per il dedupe: l'id OSM quando
        /// c'e', altrimenti le coordinate arrotondate a ~0,1 m (i record senza
        /// id sono rari ma esistono nei geo generati con merge).</summary>
        private static long CandidateKey(TileBuildingRec b)
        {
            if (b == null) return 0;
            if (b.id != 0) return b.id;
            if (b.c == null || b.c.Length < 2) return b.GetHashCode();
            long lat = (long)System.Math.Round(b.c[0] * 1000000.0);
            long lon = (long)System.Math.Round(b.c[1] * 1000000.0);
            return lat * 100000000L + lon;
        }

        /// <summary>Inserisce in una lista GIA' ordinata per distanza tenendo
        /// al massimo `cap` elementi: niente Sort di migliaia di candidati e
        /// nessuna allocazione extra per frame. I prioritari usano cap cresciuto
        /// a ogni inserimento per non essere mai scartati da un vicino piu' vicino.
        /// </summary>
        private static void InsertByDistance(List<BuildingCandidate> list,
            BuildingCandidate item, int cap)
        {
            if (cap <= 0) return;
            int i = 0;
            while (i < list.Count && list[i].dist2 <= item.dist2) i++;
            if (i >= cap) return;
            list.Insert(i, item);
            if (list.Count > cap) list.RemoveAt(list.Count - 1);
        }

        public static IEnumerator Build(ChunkManager mgr, ChunkData chunk,
            TileGeoDoc geo, Stopwatch clock, long budgetMs)
        {
            // ── guardie difensive: se arriva qualcosa di nullo logghiamo
            // esattamente cosa manca invece di fare NRE silenzioso nel prologo
            if (mgr == null) { UnityEngine.Debug.LogError("[ChunkBuilder] mgr == null"); yield break; }
            if (chunk == null) { UnityEngine.Debug.LogError("[ChunkBuilder] chunk == null"); yield break; }
            if (chunk.key == null) { UnityEngine.Debug.LogError("[ChunkBuilder] chunk.key == null index=" + (chunk.index != null ? chunk.index.ToString() : "null")); yield break; }
            if (geo == null) { UnityEngine.Debug.LogError("[ChunkBuilder] geo == null chunk=" + chunk.key); yield break; }
            if (clock == null) { UnityEngine.Debug.LogError("[ChunkBuilder] clock == null"); yield break; }

            var totalClock = Stopwatch.StartNew();
            OsmDiag.Log("[Builder] === BUILD START === " + chunk.key + " roads=" + (geo.roads != null ? geo.roads.Length : 0) + " buildings=" + (geo.buildings != null ? geo.buildings.Length : 0));
            chunk.root = new GameObject(chunk.key);
            if (mgr.ChunkRootParent == null)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " mgr.ChunkRootParent == null (ChunkManager not fully started?)");
                yield break;
            }
            chunk.root.transform.SetParent(mgr.ChunkRootParent, false);

            // WorldOrigin potrebbe non essere inizializzato se Start() non ha ancora
            // girato (race con primo tick). ToWorld usa statici _lat/_lng che
            // valgono 0 prima di Init -> posiziona chunk a 0,0,0 invece che nel
            // punto giusto, ma NON fa NRE. Proteggiamo comunque.
            if (!WorldOrigin.Initialized)
            {
                UnityEngine.Debug.LogWarning("[ChunkBuilder] " + chunk.key +
                    " WorldOrigin non inizializzato, chiamo Init default");
                WorldOrigin.Init(41.9028, 12.4964);
            }
            chunk.root.transform.position = WorldOrigin.ToWorld(chunk.center);

            Vector3 originWorld = chunk.root.transform.position;

            System.Func<GeoLL, Vector3> ToLocal = ll =>
            {
                var w = WorldOrigin.ToWorld(ll.a, ll.o);
                return new Vector3(w.x - originWorld.x, w.y, w.z - originWorld.z);
            };

            // ── area REALE del chunk ──
            // Il passo della griglia e' in gradi (CityGrid): proiettato in metri
            // una colonna chunk a Foggia e' larga ~1010 m, una riga profonda
            // ~995 m. Usare un rettangolo fisso 1000x1000 lasciava ~10 m di
            // vuoto senza collider fra le colonne (la "striscia" dove si cade).
            // Proiettando gli angoli geografici i bordi condivisi combaciano:
            // entrambi i chunk passano dallo stesso ToWorld in double.
            // Guardiamo chunk.index valido (non default 0,0 se non ha senso)
            if (chunk.index == default(Vector2Int) && chunk.key != "C_0000_0000")
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " chunk.index == default (0,0) ma key non coincide -> corruzione dati");
            }
            GeoCoord cornerSW_geo;
            try { cornerSW_geo = CityGrid.ChunkCorner(chunk.index); }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " CityGrid.ChunkCorner(chunk.index) fallito: " + e);
                yield break;
            }
            Vector3 cornerSW = ToLocal(new GeoLL {
                a = cornerSW_geo.lat,
                o = cornerSW_geo.lng });
            var idxNE = new Vector2Int(chunk.index.x + 1, chunk.index.y + 1);
            GeoCoord cornerNE_geo;
            try { cornerNE_geo = CityGrid.ChunkCorner(idxNE); }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " CityGrid.ChunkCorner(idxNE) fallito: " + e);
                yield break;
            }
            Vector3 cornerNE = ToLocal(new GeoLL {
                a = cornerNE_geo.lat,
                o = cornerNE_geo.lng });
            Rect bounds = new Rect(
                cornerSW.x, cornerSW.z,
                cornerNE.x - cornerSW.x, cornerNE.z - cornerSW.z);

            // ── terreno ──
            Section("Terreno");
            TerrainHeightField heights = null;
            try
            {
                // NB: demLattice=true solo se le altezze vengono dalla griglia
                // DEM regolare. La bilineare fa combaciare il terreno con le
                // strade (stessa griglia ele) anche sui pendii. Senza DEM la
                // raccolta torna vuota: terreno piatto, mai "proxy edifici"
                // (vedi CollectTerrainHeights).
                bool dem = geo != null && geo.ele != null && geo.ele.Length > 0 &&
                    geo.ele_nrow > 1 && geo.ele_ncol > 1 &&
                    geo.bbox != null && geo.bbox.Length >= 4;
                var raw = CollectTerrainHeights(geo, ToLocal, bounds, originWorld);
                // Indicizzo una volta sola: gli edifici useranno questo
                // (lookup O(1)) invece di riscansionare il dizionario.
                heights = TerrainHeightField.Build(raw, bounds);
                chunk.terrainGo = TerrainChunk.Create(chunk.root.transform, "Terreno",
                    bounds, raw, dem);
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione TERRENO: " + e);
            }

            // Il terreno puo' non essere stato creato (catch qui sopra) o
            // essere stato distrutto dal rebase: mai deref senza guardia.
            var terrFilter = chunk.terrainGo != null
                ? chunk.terrainGo.GetComponent<MeshFilter>() : null;
            var terrRenderer = chunk.terrainGo != null
                ? chunk.terrainGo.GetComponent<MeshRenderer>() : null;
            Mesh terrMesh = terrFilter != null ? terrFilter.sharedMesh : null;
            Material terrMat = terrRenderer != null ? terrRenderer.sharedMaterial : null;
            OsmDiag.Log("[Builder] " + chunk.key +
                " terrenoVerts=" + (terrMesh != null ? terrMesh.vertexCount : -1) +
                " matTerreno=" + (terrMat != null && terrMat.shader != null
                    ? terrMat.shader.name : "NULL"));

            // ── strade (una mesh sola) + targhette col nome delle vie ──
            Section("Strade");
            bool stradeOk = false;
            if (geo.roads != null && geo.roads.Length > 0)
            {
                try
                {
                    Mesh sidewalkMesh;
                    Mesh deckColMesh;
                    Mesh roadMesh;
                    using (City.Diagnostics.PerfProbe.Measure("roads"))
                    {
                        roadMesh = RoadRenderer.Build(
                            geo.roads, ToLocal, bounds, chunk.root.transform,
                            out sidewalkMesh, out deckColMesh,
                            new RoadRenderer.RoadGeoBounds(cornerSW_geo.lat,
                                cornerNE_geo.lat, cornerSW_geo.lng, cornerNE_geo.lng));
                    }
                    if (roadMesh != null)
                    {
                        chunk.roadsGo = new GameObject("Strade",
                            typeof(MeshFilter), typeof(MeshRenderer),
                            typeof(MeshCollider));
                        chunk.roadsGo.transform.SetParent(chunk.root.transform, false);
                        chunk.roadsGo.GetComponent<MeshFilter>().sharedMesh = roadMesh;
                        chunk.roadsGo.GetComponent<MeshRenderer>().sharedMaterial =
                            mgr.RoadMaterialFor(chunk.index);
                        // Collider fisico = asfalto VISIBILE (quota roadMesh):
                        // il player/NPC camminano sulla strada vera, niente
                        // sospensione tra terreno (-0.05) e asfalto (0.03).
                        chunk.roadsGo.GetComponent<MeshCollider>().sharedMesh =
                            roadMesh;
                    }
                    // Marciapiedi rialzati: mesh separata (materiale chiaro) con
                    // MeshCollider che fa da cordolo alle auto. Il collider si
                    // accende/spegne col LOD0 in ChunkData.SetLod.
                    if (sidewalkMesh != null)
                    {
                        chunk.sidewalksGo = new GameObject("Marciapiedi",
                            typeof(MeshFilter), typeof(MeshRenderer),
                            typeof(MeshCollider));
                        chunk.sidewalksGo.transform.SetParent(chunk.root.transform, false);
                        chunk.sidewalksGo.GetComponent<MeshFilter>().sharedMesh = sidewalkMesh;
                        chunk.sidewalksGo.GetComponent<MeshRenderer>().sharedMaterial =
                            mgr.SharedSidewalkMaterial;
                        chunk.sidewalksGo.GetComponent<MeshCollider>().sharedMesh = sidewalkMesh;
                    }
                    // Viadotti/gallerie: l'impalcato sospeso non ha marciapiede
                    // (l'unica mesh stradale dotata di collider), quindi restava
                    // una superficie puramente VISIVA e il player/le auto
                    // passavano ATTRAVERSO il ponte. Un collider dedicato,
                    // invisibile (niente renderer), rende percorribile il deck.
                    if (deckColMesh != null)
                    {
                        var deckColGo = new GameObject("DeckColliders",
                            typeof(MeshCollider));
                        deckColGo.transform.SetParent(chunk.root.transform, false);
                        deckColGo.GetComponent<MeshCollider>().sharedMesh = deckColMesh;
                    }
                    stradeOk = true;
                    OsmDiag.Log("[Builder] " + chunk.key +
                        " stradeIn=" + geo.roads.Length +
                        " stradeVerts=" + (roadMesh != null ? roadMesh.vertexCount : -1) +
                        " marciapiediVerts=" + (sidewalkMesh != null ? sidewalkMesh.vertexCount : -1) +
                        " deckColVerts=" + (deckColMesh != null ? deckColMesh.vertexCount : -1) +
                        " matStrada=" + (mgr.SharedRoadMaterial != null &&
                            mgr.SharedRoadMaterial.shader != null
                            ? mgr.SharedRoadMaterial.shader.name : "NULL"));
                    // stradeVerts=-1 NON e' un errore: RoadRenderer.Build ritorna
                    // una mesh nulla quando nessuna way OSM del tile cade dentro
                    // i bounds del chunk (cella di campagna/mare/agricolo senza
                    // strade). Distinguiamo esplicitamente il caso benigno da un
                    // eventuale errore di geometria (che viene loggato qui sopra
                    // come LogError dal catch).
                    if (roadMesh == null)
                        OsmDiag.Log("[Builder] " + chunk.key +
                            " stradeIn=" + geo.roads.Length +
                            " ma 0 geometria nei bounds: cella SENZA strade (OK, edifici si)");
                }
                catch (System.Exception e)
                {
                    UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                        " ERRORE sezione STRADE: " + e);
                }
                if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            }
            else
            {
                OsmDiag.Log("[Builder] " + chunk.key + " stradeIn=0");
            }

            // Fra due yield il chunk puo' essere scaricato o rebasato (guida ad
            // alta velocita'). Interrompere pulito invece di lanciare NRE.
            if (!ChunkAlive(chunk)) yield break;

            // ── edifici (placement record -> prefab Kenney) ──
            Section("Edifici");
            chunk.buildingsGo = new GameObject("Edifici");
            chunk.buildingsGo.transform.SetParent(chunk.root.transform, false);
            BuildingPlacer.ResetChunkBudget();

            // Fase 3.5: fonde gli edifici adiacenti (muri condivisi) in blocchi
            // unici, così il prefab Kenney viene piazzato una volta sola per
            // l'intero isolato anziché uno per ogni record OSM separato.
            // Merge disabilitato (troppo lento su device reali: 26s per
            // 1121 edifici, O(n^2) in confronti spigoli). Piazziamo i record
            // OSM tal quali; il prefab Kenney gestisce ogni edificio singolo.
            TileBuildingRec[] mergedBuildings = geo.buildings;
            OsmDiag.Log("[Builder] " + chunk.key +
                " edifici OSM: " + (geo.buildings != null ? geo.buildings.Length : 0) +
                " (merge disabilitato)");
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk) || chunk.buildingsGo == null) yield break;

            // i lotti delle concessionarie/officine/garage sono nostri:
            // gli edifici generici OSM che caderci sopra vengono saltati
            List<Vector3> poiSpots = null;
            try { poiSpots = Vehicle.VehiclePoiPlacer.CollectLocalPositions(geo, ToLocal); }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE raccolta POI veicoli: " + e);
                poiSpots = null;
            }

            // MODALITÀ IBRIDA (opzione, default OFF): genera i lotti grandi
            // lungo le strade reali prima di piazzare gli edifici OSM, così
            // possiamo sopprimere SOLO i gusci piccoli che cadono dentro un
            // lotto. Strade, civici, POI, DEM e le case configurate restano.
            List<HybridRoadEdgeLots.Lot> hybridLots = null;
            int ibridoSoppressi = 0;
            if (HybridRoadEdgeLots.Enabled && ChunkAlive(chunk))
            {
                try
                {
                    var protectedSpots = new List<Vector3>();
                    if (mergedBuildings != null)
                        foreach (var cb in mergedBuildings)
                        {
                            if (cb == null || cb.c == null || cb.c.Length < 2) continue;
                            if (!City.Interior.Visit.VisitInteriorRegistry.IsConfigured(cb.id))
                                continue;
                            protectedSpots.Add(ToLocal(new GeoLL { a = cb.c[0], o = cb.c[1] }));
                        }
                    hybridLots = HybridRoadEdgeLots.Build(geo, ToLocal,
                        chunk.root.transform.position, bounds, poiSpots,
                        protectedSpots, chunk.key, heights);
                }
                catch (System.Exception e)
                {
                    UnityEngine.Debug.LogWarning("[ChunkBuilder] " + chunk.key +
                        " lotti ibridi non generati: " + e.Message);
                    hybridLots = null;
                }
            }

            // yield before heavy building placement
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk) || chunk.buildingsGo == null) yield break;

            if (mergedBuildings != null)
            {
                int placed = 0, scanned = 0, skipped = 0, skipDegenerate = 0;
                int duplicates = 0;
                // Prima passata: validazione e selezione LIMITATA. La citta' non
                // perde edifici: i record restano tutti nella tile, ma non
                // allocavamo piu' una lista di 9k struct per poi ordinarla intera
                // (picco RAM/CPU inutilmente alto su Foggia/Roma).
                int cap = Mathf.Min(_maxPlacedBuildingsPerChunk,
                    HardMaxPlacedBuildingsPerChunk);
                var priorityList = new List<BuildingCandidate>(Mathf.Min(cap, 16));
                var nearest = new List<BuildingCandidate>(Mathf.Min(cap, 128));
                var seen = new HashSet<long>();
                foreach (var b in mergedBuildings)
                {
                    scanned++;
                    if (b == null || b.c == null || b.c.Length < 2)
                    { skipDegenerate++; continue; }

                    // protezione per-record: un dato anomalo non deve costare
                    // il chunk intero (su Roma: 32k edifici per tile)
                    try
                    {
                        var ll = new GeoLL { a = b.c[0], o = b.c[1] };
                        var p = ToLocal(ll);
                        if (!bounds.Contains(new Vector2(p.x, p.z))) continue;
                        // Tipi `building` non abitabili (roof/ruins/etc.): saltali
                        // PRIMA del placement cosi' niente porta/interno/prefab.
                        if (BuildingPlacer.IsSkippableBuildingType(b.t)) { skipDegenerate++; continue; }
                        // La casa configurata resta candidata anche se cade in
                        // una zona POI: è un edificio reale scelto a mano.
                        bool priority =
                            City.Interior.Visit.VisitInteriorRegistry.IsConfigured(b.id);
                        // In modalità ibrida il guscio OSM che cade dentro un
                        // lotto grande viene solo SOSPESO (il record resta nel
                        // tile e torna spegnendo l'opzione). Le case configurate
                        // e i POI speciali non vengono mai toccati.
                        if (!priority && hybridLots != null &&
                            HybridRoadEdgeLots.CoversPoint(hybridLots, p))
                        { ibridoSoppressi++; continue; }
                        if (!priority && poiSpots != null && poiSpots.Count > 0 &&
                            IsNearPoi(poiSpots, p)) continue;
                        // Uno stesso edificio puo' comparire piu' volte nel geo:
                        // istanziarlo due volte costa memoria e sovrappone i prefab.
                        long key = CandidateKey(b);
                        if (!seen.Add(key)) { duplicates++; continue; }
                        var cand = new BuildingCandidate
                        {
                            rec = b, pos = p, dist2 = p.sqrMagnitude,
                            priority = priority
                        };
                        if (priority)
                            InsertByDistance(priorityList, cand, priorityList.Count + 1);
                        else
                            InsertByDistance(nearest, cand, cap);
                    }
                    catch (System.Exception e)
                    {
                        skipped++;
                        if (skipped <= 3)
                            UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                                " edificio saltato id=" +
                                (b != null ? b.id.ToString() : "null") +
                                " t=" + (b != null ? b.t : "null") + ": " + e);
                    }
                }

                // Case visitabili PRIMA, poi i piu' vicini al centro del chunk:
                // identico ordine del vecchio Sort completo (`if (a.priority != b.priority) return a.priority ? -1 : 1;`),
                // ma con memorie e tempo di inserimento limitati a `cap` record.
                var ordered = new List<BuildingCandidate>(Mathf.Min(cap,
                    priorityList.Count + nearest.Count));
                var used = new HashSet<long>();
                for (int i = 0; i < priorityList.Count && ordered.Count < cap; i++)
                {
                    if (used.Add(CandidateKey(priorityList[i].rec))) ordered.Add(priorityList[i]);
                }
                for (int i = 0; i < nearest.Count && ordered.Count < cap; i++)
                {
                    if (used.Add(CandidateKey(nearest[i].rec))) ordered.Add(nearest[i]);
                }
                int accepted = priorityList.Count + nearest.Count;
                int limit = ordered.Count;
                for (int i = 0; i < limit; i++)
                {
                    var cand = ordered[i];
                    if (cand.rec == null || !ChunkAlive(chunk)) yield break;
                    try
                    {
                        if (BuildingPlacer.Place(mgr.Registry, chunk.buildingsGo.transform,
                                cand.rec, cand.pos, heights))
                            placed++;
                    }
                    catch (System.Exception e)
                    {
                        skipped++;
                        if (skipped <= 3)
                            UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                                " edificio saltato id=" + cand.rec.id +
                                " t=" + (cand.rec.t ?? "null") + ": " + e);
                    }

                    // Un yield per step, non solo quando il budget e' superato:
                    // la creazione dei prefab e' distribuita su piu' frame e il
                    // picco di GameObject/Light per frame resta prevedibile.
                    if ((i + 1) % BuildingsPerStepNow == 0)
                    { clock.Reset(); clock.Start(); yield return null; }
                    if (!ChunkAlive(chunk) || chunk.buildingsGo == null) yield break;
                }
                OsmDiag.Log("[Builder] " + chunk.key +
                    " edificiTotali=" + scanned +
                    " candidati=" + ordered.Count +
                    " posizionati=" + placed +
                    " msTotali=" + totalClock.ElapsedMilliseconds +
                    " cap=" + cap +
                    " limitati=" + Mathf.Max(0, accepted - limit) +
                    " duplicati=" + duplicates +
                    " falliti=" + skipped +
                    " degeneri=" + skipDegenerate +
                    " ibridoSoppressi=" + ibridoSoppressi +
                    " erroriPerRecord=" + skipped);
                if (skipped > 3)
                    UnityEngine.Debug.LogWarning("[ChunkBuilder] " + chunk.key +
                        " edifici saltati totali: " + skipped);
            }

            // ── lotti ibridi: case grandi sopra le strade reali (opzione) ──
            // Blocco separato: non entra nel cap degli edifici OSM e non
            // sottrae slot alle case configurate. Nessun yield qui: al massimo
            // 40 prefab, come il normale placement; le guardie ChunkAlive
            // restano quelle della sezione edifici qui sopra.
            if (hybridLots != null && hybridLots.Count > 0 &&
                ChunkAlive(chunk) && chunk.buildingsGo != null)
            {
                using (City.Diagnostics.PerfProbe.Measure("hybrid"))
                {
                    var rootIbrido = new GameObject("LottiIbridi");
                    rootIbrido.transform.SetParent(chunk.buildingsGo.transform, false);
                    int placedIbrido = 0, fallitiIbrido = 0;
                    for (int i = 0; i < hybridLots.Count; i++)
                    {
                        var lot = hybridLots[i];
                        if (lot == null || lot.rec == null) continue;
                        try
                        {
                            if (BuildingPlacer.Place(mgr.Registry, rootIbrido.transform,
                                    lot.rec, lot.pos, heights,
                                    i < HybridRoadEdgeLots.MaxEnterablePerChunk))
                                placedIbrido++;
                            else fallitiIbrido++;
                        }
                        catch (System.Exception e)
                        {
                            fallitiIbrido++;
                            if (fallitiIbrido <= 2)
                                UnityEngine.Debug.LogWarning("[ChunkBuilder] " + chunk.key +
                                    " lotto ibrido saltato id=" + lot.rec.id + ": " + e.Message);
                        }
                    }
                    if (placedIbrido > 0)
                        HybridRoadEdgeLots.GrantLotEgg(hybridLots[0],
                            chunk.root.transform.position);
                    OsmDiag.Log("[Builder] " + chunk.key +
                        " lottiIbridi=" + hybridLots.Count +
                        " posizionati=" + placedIbrido +
                        " visitabili=" + Mathf.Min(placedIbrido,
                            HybridRoadEdgeLots.MaxEnterablePerChunk) +
                        " falliti=" + fallitiIbrido);
                }
            }

            // ── aeroporti: piste + velivoli (dati OSM aeroway=aerodrome) ──
            Section("Aeroporti");
            try
            {
                int airCount = AirportRenderer.Build(chunk, geo, ToLocal, bounds);
                if (airCount > 0)
                    OsmDiag.Log("[Builder] " + chunk.key + " aeroporti=" + airCount);
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione AEROPORTI: " + e);
            }
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk)) yield break;

            // ── natura e arredo ──
            Section("Alberi e verde");
            chunk.natureGo = new GameObject("Natura");
            chunk.natureGo.transform.SetParent(chunk.root.transform, false);
            try
            {
                VegetationPlacer.Build(chunk.natureGo.transform, geo, ToLocal, bounds);
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione NATURA: " + e);
            }
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk)) yield break;

            // ── dettagli naturali additivi (tutto il mondo, LOD + GPU instancing) ──
            // Non tocca la sezione Natura esistente: aggiunge prati, fiori,
            // aiuole, cespugli, rocce, alberi di parco e luci calde con lotti
            // di istanze GPU. Nessun collider, distanza di sicurezza porte.
            Section("Dettagli naturali");
            try
            {
                if (ChunkAlive(chunk))
                    City.Environment.NatureDetailPlacer.Build(
                        chunk, heights, ToLocal, bounds);
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione DETTAGLI NATURALI: " + e);
            }
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk)) yield break;

            // yield after heavy sections to keep frame budget
            yield return null;
            if (!ChunkAlive(chunk)) yield break;

            // ── veicoli: parcheggi deterministici + traffico AI ──
            Section("Veicoli");
            try
            {
                Vehicle.ChunkVehiclePopulator.Populate(chunk, ToLocal, bounds);
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione VEICOLI: " + e);
            }
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk)) yield break;

            // ── pedoni sui marciapiedi (deterministici, animati, parlanti) ──
            // Pompa manuale della coroutine: un MoveNext per frame. Se si
            // facesse `yield return routine` Unity la eseguirebbe come nested
            // coroutine e i guard di BuildChunkCoroutine (epoch/chunk scaricato)
            // tornerebbero solo a popolazione finita.
            Section("Pedoni");
            var npcRoutine = NPC.NPCPopulator.PopulateRoutine(
                chunk, ToLocal, bounds);
            bool npcDone = false;
            while (!npcDone)
            {
                try
                {
                    npcDone = !npcRoutine.MoveNext();
                }
                catch (System.Exception e)
                {
                    UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                        " ERRORE sezione NPC: " + e);
                    break;
                }
                // yield FUORI dal try: C# vieta `yield return` in un try
                // che ha una clausola catch.
                if (!npcDone) yield return null;
                // La pompa NPC puo' durare piu' frame: il chunk puo' cadere
                // fra due MoveNext, cosi' come fra due yield della build.
                if (!npcDone && !ChunkAlive(chunk)) yield break;
            }
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk)) yield break;

            // ── uova raccoglibili (missioni CollectEggs) ──
            Section("Uova");
            try
            {
                // L'uovo e' il fulcro del gioco: se il chunk e' stato scaricato
                // NON spawniamo uova orfane legate a una root distrutta, e non
                // producevamo un NRE dentro MoveNext (log 25/11).
                var eggMgr = City.Economy.EggSpawnManager.Instance;
                if (eggMgr != null && ChunkAlive(chunk))
                    eggMgr.SpawnEggsInChunk(chunk.root.transform, geo, ToLocal, bounds,
                        unchecked(chunk.index.x * 73856093 ^ chunk.index.y * 19349663));
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione UOVA: " + e);
            }
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk)) yield break;

            // ── POI veicoli: concessionarie / officine / garage da OSM ──
            Section("Concessionarie");
            try
            {
                int poiCount = Vehicle.VehiclePoiPlacer.Populate(chunk, ToLocal, bounds);
                if (poiCount > 0)
                    OsmDiag.Log("[Builder] " + chunk.key + " poiVeicoli=" + poiCount);
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione POI VEICOLI: " + e);
            }
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk)) yield break;

            // ── segnali stradali con distanze POI ──
            Section("Segnali");
            try
            {
                Vehicle.RoadSignSpawner.Populate(chunk, ToLocal, bounds);
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE segnali stradali: " + e);
            }
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk)) yield break;

            // ── arredo urbano interattivo + POI dagli edifici OSM ──
            Section("Arredo urbano");
            try
            {
                City.Environment.PropSpawner.Populate(chunk, ToLocal, bounds);
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione PROPS: " + e);
            }
            if (clock.ElapsedMilliseconds > budgetMs) { clock.Reset(); clock.Start(); yield return null; }
            if (!ChunkAlive(chunk)) yield break;

            // ── impianti sportivi ed eventi ambientali (carico lazy) ──
            // Solo un'ancora leggera per chunk: la geometria viene istanziata
            // dal VenueDirector quando il player si avvicina, in coroutine.
            Section("Eventi sportivi");
            try
            {
                City.Events.VenueDirector.Ensure().OnChunkBuilt(chunk);
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione EVENTI: " + e);
            }

            // Chiusura: un chunk scaricato non va mai marcato come costruito
            // (altrimenti LOD/fisica verrebbero applicati a una root morta).
            if (!ChunkAlive(chunk)) yield break;

            chunk.built = true;
            chunk.lod = -1;
            chunk.SetLod(0);
            // I collider creati a runtime in questo chunk (terreno, strade,
            // edifici) non sono ancora registrati in PhysX: con
            // Physics.autoSyncTransforms off, il CharacterController puo'
            // attraversarli per qualche frame e il player precipita sotto il
            // terreno (mesh one-sided: da sotto non collide piu'). Un sync
            // esplicito rende i collider subito visibili alla fisica.
            Physics.SyncTransforms();
            Section("");
            OsmDiag.Log("[Builder] === BUILD DONE === " + chunk.key + " totalMs=" + totalClock.ElapsedMilliseconds + "ms");

            // telemetria: utile per capire tempi/contenuti dei chunk grandi
            if (!stradeOk && geo.roads != null && geo.roads.Length > 0)
                UnityEngine.Debug.LogWarning("[ChunkBuilder] " + chunk.key +
                    " completato SENZA strade (sezione in errore)");
        }

        /// <summary>
        /// Racoglie le altezze degli edifici dal geo-document del chunk e le
        /// restituisce come dizionario {Vector2 (posizione locale XZ) -> altezza
        /// in metri}. Usato per generare il terreno con altezza realistica invece
        /// di y=0 piatto. NB: va chiamato DURANTE l'elaborazione del geo, PRIMA
        /// che gli edifici vengano istanziati (gli istanziati vengono dopo il
        /// terreno).
        /// </summary>
        private static Dictionary<Vector2, float> CollectTerrainHeights(
            TileGeoDoc geo, System.Func<GeoLL, Vector3> toLocal,
            Rect bounds, Vector3 originWorld)
        {
            // MODALITA' PIATTA (default): nessuna altimetria, nemmeno il
            // proxy edifici. Terreno, strade ed edifici tornano tutti a
            // quota 0 come nel ramo unity (piedi per terra).
            if (CityConfig.WorldHeights == WorldHeightMode.Flat)
                return new Dictionary<Vector2, float>();

            // Elevazione REALE (DEM/SRTM) se il server l'ha iniettata nella geo:
            // griglia 'ele' row-major sul bbox della tile. Usa la bilineare.
            if (geo != null && geo.ele != null && geo.ele.Length > 0 &&
                geo.ele_nrow > 1 && geo.ele_ncol > 1 &&
                geo.bbox != null && geo.bbox.Length >= 4)
            {
                return CollectDemHeights(geo, bounds, originWorld);
            }

            // NESSUN DEM nella geo: storicamente si usava un "proxy
            // altimetrico" ricavato dalle ALTEZZE DEGLI EDIFICI (la griglia
            // 'heights' diventava il terreno). Era un disastro: il collider
            // del terreno risultava una scala di altezze di palazzi (10-30 m),
            // quindi il player camminava sui tetti, e inoltre ogni edificio
            // veniva poi sollevato di `nearestHeight` (un'altezza di edificio)
            // finendo sospeso a 20-30 m. Una tile senza DEM e' semplicemente
            // una tile PIATTA: si cammina e basta.
            //
            // Perche' capita: DEM assente finche' il backfill dem_warm non
            // e' passato, o la tile e' in mare/vuoto (fuori coverage SRTM).
            return new Dictionary<Vector2, float>();
        }

        /// <summary>Risolve l'elevazione reale (s.l.m.) su una griglia fine dentro
        /// il chunk, bilineando la griglia DEM fornita dal server. Ritorna un
        /// dizionario {(x,z) locali -> quote metri} consumabile da TerrainChunk.</summary>
        private static Dictionary<Vector2, float> CollectDemHeights(
            TileGeoDoc geo, Rect bounds, Vector3 originWorld)
        {
            // Griglia di campionamento: passo condiviso con TerrainChunk, cosi'
            // la mesh che ne deriva combacia con le strade (stessa griglia DEM).
            // Circa 68x68 voci per chunk da ~1 km.
            const float step = TerrainChunk.DemSampleStep;
            int nx = Mathf.Max(2, Mathf.CeilToInt(bounds.width / step));
            int nz = Mathf.Max(2, Mathf.CeilToInt(bounds.height / step));

            var heights = new Dictionary<Vector2, float>((nx + 1) * (nz + 1));
            int nrow = geo.ele_nrow;
            int ncol = geo.ele_ncol;
            double latMin = geo.bbox[0], lonMin = geo.bbox[1];
            double latMax = geo.bbox[2], lonMax = geo.bbox[3];
            float[] ele = geo.ele;

            for (int i = 0; i <= nx; i++)
            {
                float x = bounds.xMin + bounds.width * i / nx;
                for (int j = 0; j <= nz; j++)
                {
                    float z = bounds.yMin + bounds.height * j / nz;
                    // locali -> mondo -> lat/lon (world y=0 non influisce)
                    var w = new Vector3(originWorld.x + x, 0f, originWorld.z + z);
                    var g = WorldOrigin.ToGeo(w);
                    float h = CityConfig.ApplyMode(SampleBilinear(ele, nrow,
                        ncol, latMin, lonMin, latMax, lonMax, g.lat, g.lng));
                    heights[new Vector2(x, z)] = h;
                }
            }
            return heights;
        }

        /// <summary>Interpolazione bilineare dell'elevazione sul bbox della tile.
        /// Coordinate griglia: riga 0 = latMin (sud, come scritto da dem.py),
        /// colonna 0 = lonMin (ovest). Fuori dal bbox clampa al bordo piu' vicino.</summary>
        private static float SampleBilinear(float[] ele, int nrow, int ncol,
            double latMin, double lonMin, double latMax, double lonMax,
            double lat, double lon)
        {
            if (ele == null || nrow <= 1 || ncol <= 1) return 0f;
            double fy = (lat - latMin) / (latMax - latMin) * (nrow - 1);
            double fx = (lon - lonMin) / (lonMax - lonMin) * (ncol - 1);
            fy = Clamp(fy, 0, nrow - 1);
            fx = Clamp(fx, 0, ncol - 1);
            int y0 = (int)fy, x0 = (int)fx;
            int y1 = Mathf.Min(y0 + 1, nrow - 1);
            int x1 = Mathf.Min(x0 + 1, ncol - 1);
            float dy = (float)(fy - y0);
            float dx = (float)(fx - x0);

            float v00 = ele[y0 * ncol + x0];
            float v10 = ele[y1 * ncol + x0];
            float v01 = ele[y0 * ncol + x1];
            float v11 = ele[y1 * ncol + x1];
            return Mathf.Lerp(Mathf.Lerp(v00, v01, dx),
                             Mathf.Lerp(v10, v11, dx), dy);
        }

        private static double Clamp(double v, double lo, double hi)
        {
            return v < lo ? lo : (v > hi ? hi : v);
        }

        /// <summary>Distrugge la mesh di un collider stradale generata a runtime
        /// prima di sostituirla: senza questo passaggio la vecchia mesh resta
        /// in memoria nativa finche' non scatta UnloadUnusedAssets (oggi solo
        /// dopo un teleport). Chiamata nel rebuild DEM; nello scarico ci pensa
        /// ChunkData.Destroy a liberare tutte le mesh marcate.</summary>
        internal static void DestroyDeckMesh(GameObject go)
        {
            if (go == null) return;
            var collider = go.GetComponent<MeshCollider>();
            if (collider == null) return;
            Mesh old = collider.sharedMesh;
            if (old == null || !ChunkData.IsRuntimeMesh(old)) return;
            collider.sharedMesh = null;
            Object.Destroy(old);
        }

        /// <summary>
        /// Ricostruisce SOLO il layer strade (asfalto + marciapiedi + targhette
        /// "Via") di un chunk gia' costruito. Serve quando arriva una tile DEM
        /// nuova: alla build originale quei punti cadevano fuori dal registro
        /// TileElevation (MISS -> y=0) e le strade restavano sepolte sotto un
        /// terreno rialzato. Il riallineamento non tocca terreno/edifici/natura.
        /// </summary>
        public static void BuildRoadsOnly(ChunkManager mgr, ChunkData chunk)
        {
            if (mgr == null || chunk == null || chunk.root == null ||
                chunk.geo == null || !chunk.built)
                return;
            TileGeoDoc geo = chunk.geo;
            if (geo.roads == null || geo.roads.Length == 0)
            {
                OsmDiag.Log("[Builder] " + chunk.key +
                    " roads-only: geo senza strade, niente da riallineare");
                return;
            }

            Vector3 originWorld = chunk.root.transform.position;
            System.Func<GeoLL, Vector3> ToLocal = ll =>
            {
                var w = WorldOrigin.ToWorld(ll.a, ll.o);
                return new Vector3(w.x - originWorld.x, w.y, w.z - originWorld.z);
            };
            GeoCoord sw = CityGrid.ChunkCorner(chunk.index);
            Vector3 swLocal = ToLocal(new GeoLL { a = sw.lat, o = sw.lng });
            var idxNE = new Vector2Int(chunk.index.x + 1, chunk.index.y + 1);
            GeoCoord ne = CityGrid.ChunkCorner(idxNE);
            Vector3 neLocal = ToLocal(new GeoLL { a = ne.lat, o = ne.lng });
            Rect bounds = new Rect(swLocal.x, swLocal.z,
                neLocal.x - swLocal.x, neLocal.z - swLocal.z);

            // le targhette "Via ..." sono figli della root: quelle della build
            // precedente vanno rimosse prima di rigenerarne di nuove, altrimenti
            // a ogni riallineamento si duplicano.
            Transform rootT = chunk.root.transform;
            for (int i = rootT.childCount - 1; i >= 0; i--)
            {
                var child = rootT.GetChild(i);
                if (child != null && child.name.StartsWith("Via "))
                    Object.Destroy(child.gameObject);
            }

            try
            {
                Mesh sidewalkMesh;
                Mesh deckColMesh;
                Mesh roadMesh = RoadRenderer.Build(geo.roads, ToLocal, bounds,
                    rootT, out sidewalkMesh, out deckColMesh,
                    new RoadRenderer.RoadGeoBounds(sw.lat, ne.lat, sw.lng, ne.lng));
                if (roadMesh != null)
                {
                    if (chunk.roadsGo == null)
                    {
                        chunk.roadsGo = new GameObject("Strade",
                            typeof(MeshFilter), typeof(MeshRenderer),
                            typeof(MeshCollider));
                        chunk.roadsGo.transform.SetParent(rootT, false);
                        chunk.roadsGo.GetComponent<MeshRenderer>().sharedMaterial =
                            mgr.RoadMaterialFor(chunk.index);
                    }
                    SwapSharedMesh(chunk.roadsGo, roadMesh);
                    var roadCol = chunk.roadsGo.GetComponent<MeshCollider>();
                    if (roadCol != null) roadCol.sharedMesh = roadMesh;
                }
                if (sidewalkMesh != null)
                {
                    if (chunk.sidewalksGo == null)
                    {
                        chunk.sidewalksGo = new GameObject("Marciapiedi",
                            typeof(MeshFilter), typeof(MeshRenderer),
                            typeof(MeshCollider));
                        chunk.sidewalksGo.transform.SetParent(rootT, false);
                        chunk.sidewalksGo.GetComponent<MeshRenderer>().sharedMaterial =
                            mgr.SharedSidewalkMaterial;
                    }
                    SwapSharedMesh(chunk.sidewalksGo, sidewalkMesh);
                    var col = chunk.sidewalksGo.GetComponent<MeshCollider>();
                    if (col != null) col.sharedMesh = sidewalkMesh;
                }
                if (deckColMesh != null)
                {
                    Transform deckColT = null;
                    for (int i = 0; i < rootT.childCount; i++)
                        if (rootT.GetChild(i).name == "DeckColliders")
                        { deckColT = rootT.GetChild(i); break; }
                    if (deckColT == null)
                    {
                        var go = new GameObject("DeckColliders",
                            typeof(MeshCollider));
                        go.transform.SetParent(rootT, false);
                        deckColT = go.transform;
                    }
                    else
                        DestroyDeckMesh(deckColT.gameObject);
                    var mcol = deckColT.GetComponent<MeshCollider>();
                    if (mcol != null) mcol.sharedMesh = deckColMesh;
                }
                OsmDiag.Log("[Builder] " + chunk.key +
                    " roads-only riallineate (DEM aggiornato)");
            }
            catch (System.Exception e)
            {
                UnityEngine.Debug.LogError("[ChunkBuilder] " + chunk.key +
                    " ERRORE sezione roads-only: " + e);
            }
        }

        /// <summary>Scambia la sharedMesh del GO e butta quella vecchia (una
        /// mesh per build, mai accumularle in memoria).</summary>
        private static void SwapSharedMesh(GameObject go, Mesh fresh)
        {
            var mf = go.GetComponent<MeshFilter>();
            if (mf == null) mf = go.AddComponent<MeshFilter>();
            Mesh old = mf.sharedMesh;
            mf.sharedMesh = fresh;
            if (old != null && old != fresh) Object.Destroy(old);
        }

        /// <summary>Vero se la posizione cade nel lotto libero di un POI
        /// veicolo (dove ChunkBuilder non deve mettere edifici generici).</summary>
        private static bool IsNearPoi(List<Vector3> poiSpots, Vector3 p)
        {
            float r2 = Vehicle.VehiclePoiPlacer.BuildingClearRadius *
                Vehicle.VehiclePoiPlacer.BuildingClearRadius;
            for (int i = 0; i < poiSpots.Count; i++)
            {
                if ((poiSpots[i] - p).sqrMagnitude <= r2) return true;
            }
            return false;
        }
    }
}
