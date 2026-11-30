using System.Collections;
using System.Collections.Generic;
using UnityEngine;
using City.OSM;
using City.UI;

namespace City.Events
{
    /// <summary>
    /// Direttore degli impianti sportivi. Aggiunto ai chunk dal ChunkBuilder:
    /// registra solo un'ancora leggera per chunk; la geometria viene costruita
    /// in coroutine SOLO quando il player si avvicina, con un solo impianto
    /// attivo alla volta. Le ancore vengono dal registro OSM reale
    /// (VenueRegistry): niente piu' stadi a caso per hash di chunk. Nessun
    /// campo nuovo nel wire geo/graph, nessun cambio di CacheVersion/scena.
    /// </summary>
    public class VenueDirector : MonoBehaviour
    {
        private class Site
        {
            public ChunkData Chunk;
            public VenueRegistry.Spec Spec;
            public string Id;
            public VenueKind Kind;
            public double Lat;
            public double Lng;
            // Offset geografico rispetto al centro del chunk: resta valido
            // dopo il rebase perche' chunk root e coordinate world si
            // spostano insieme.
            public Vector3 LocalOffset;
            public Vector3 Center;
            public bool Built;
            public bool Building;
            public bool EggsGranted;
            public GameObject Root;
            public VenueSimulation Sim;
        }

        private const float BUILD_RADIUS = 115f;
        private const float SIM_RADIUS = 220f;
        private const float PROMPT_RADIUS = 17f;
        private const int MAX_ACTIVE = 1;

        public static VenueDirector Instance { get; private set; }

        /// <summary>Nuova funzionalità: default OFF per non cambiare il
        /// comportamento e i costi del mondo esistente. Il menu la attiva.</summary>
        public static bool EventsEnabled
        {
            get { return PlayerPrefs.GetInt("huntix_venue_events_enabled", 0) == 1; }
            set { PlayerPrefs.SetInt("huntix_venue_events_enabled", value ? 1 : 0); PlayerPrefs.Save(); }
        }

        private readonly List<Site> _sites = new List<Site>();
        private float _tick;
        private bool _promptShown;
        private Site _near;
        // Visita guidata richiesta da Android: mostra SOLO l'impianto scelto
        // per qualche minuto, senza toccare il pref globale "Eventi sportivi".
        private string _visitId = "";
        private float _visitUntil;
        private bool _hintShown;

        public static VenueDirector Ensure()
        {
            if (Instance != null) return Instance;
            var go = new GameObject("VenueDirector");
            Instance = go.AddComponent<VenueDirector>();
            return Instance;
        }

        private void Awake()
        {
            Instance = this;
            // Fase 6: sul browser il pacco venue parte subito, in parallelo con
            // il caricamento dei chunk. Su Android e' un no-op.
            HuntixVenuePack.BeginPreload();
        }

        /// <summary>Android -> Unity: apre per una visita temporanea l'impianto
        /// georeferenziato scelto nella mappa, anche se gli eventi sportivi
        /// sono spenti. NON cambia il valore di default: e' solo la visita
        /// associata alla freccetta della bussola, scade dopo 5 minuti.</summary>
        public static void RequestVisit(string id, double lat, double lng)
        {
            VenueDirector d = Ensure();
            string resolved = id;
            if (string.IsNullOrEmpty(resolved) || VenueRegistry.Find(resolved) == null)
            {
                VenueRegistry.Spec best = null;
                double bestDist = double.MaxValue;
                VenueRegistry.Spec[] all = VenueRegistry.All;
                double cosLat = System.Math.Cos(lat * System.Math.PI / 180.0);
                for (int i = 0; i < all.Length; i++)
                {
                    double dx = (all[i].lng - lng) * 111000.0 * cosLat;
                    double dy = (all[i].lat - lat) * 111000.0;
                    double dist = dx * dx + dy * dy;
                    if (dist < bestDist) { bestDist = dist; best = all[i]; }
                }
                // 2 km: non si apre uno stadio a caso se le coordinate non
                // corrispondono a nessun impianto del registro.
                resolved = best != null && bestDist < 2000.0 * 2000.0 ? best.id : "";
            }
            if (string.IsNullOrEmpty(resolved)) return;
            d._visitId = resolved;
            d._visitUntil = Time.realtimeSinceStartup + 300f;
            d._tick = 0f;
        }

        private bool HasActiveVisit()
        {
            if (string.IsNullOrEmpty(_visitId)) return false;
            if (Time.realtimeSinceStartup < _visitUntil) return true;
            _visitId = "";
            return false;
        }

        /// <summary>Chiamato dal ChunkBuilder a chunk costruito: registra gli
        /// impianti il cui baricentro OSM cade DENTRO questo chunk. La citta'
        /// ha un solo stadio/ippodromo principale perche' cosi' e' generato
        /// il registro; qui non si inventa piu' nulla per hash del chunk.</summary>
        public void OnChunkBuilt(ChunkData chunk)
        {
            if (chunk == null || chunk.root == null || chunk.geo == null) return;
            List<VenueRegistry.Spec> specs = VenueRegistry.InChunk(chunk.index);
            if (specs == null || specs.Count == 0) return;

            // Niente filtro "hasLand": l'impronta OSM e' gia' la prova che
            // li' c'e' un impianto, anche se il wire filtrato non trasporta
            // il tag leisure=stadium (che infatti non e' in FILTERS).
            for (int i = 0; i < specs.Count; i++)
            {
                VenueRegistry.Spec spec = specs[i];
                VenueKind kind = KindOf(spec.kind);
                if (kind == VenueKind.Stadio && spec.kind != VenueRegistry.KindStadio)
                    continue;
                if (kind == VenueKind.Ippodromo && spec.kind != VenueRegistry.KindIppodromo)
                    continue;

                lock (_sites)
                {
                    bool exists = false;
                    for (int j = 0; j < _sites.Count; j++)
                        if (_sites[j].Id == spec.id) { exists = true; break; }
                    if (exists) continue;
                }

                Vector3 world = WorldOrigin.ToWorld(spec.lat, spec.lng);
                Vector3 local = world - chunk.root.transform.position;
                local.y = 0f;
                if (!WorldOrigin.IsFinite(local)) continue;
                world.y = TileElevation.HeightAtWorld(world);
                _sites.Add(new Site
                {
                    Chunk = chunk,
                    Spec = spec,
                    Id = spec.id,
                    Kind = kind,
                    Lat = spec.lat,
                    Lng = spec.lng,
                    LocalOffset = local,
                    Center = world
                });
            }
        }

        private static VenueKind KindOf(string kind)
        {
            return kind == VenueRegistry.KindIppodromo
                ? VenueKind.Ippodromo : VenueKind.Stadio;
        }

        private void Update()
        {
            _tick -= Time.deltaTime;
            if (_tick > 0f) return;
            _tick = 0.5f;

            var game = Game.Instance;
            if (game == null || game.player == null) return;
            bool guided = HasActiveVisit();
            if (!EventsEnabled && !guided)
            {
                // I sistemi esistenti restano intatti: nessun motivo di
                // aggiornare o mantenere attivi gli impianti se disattivati.
                for (int i = 0; i < _sites.Count; i++)
                    if (_sites[i].Root != null) _sites[i].Root.SetActive(false);
                if (_promptShown && UIManager.Instance != null) UIManager.Instance.HideInteract();
                _promptShown = false;
                // Suggerimento una volta sola: il giocatore e' arrivato
                // all'impianto ma non sa che la scena e' opt-in dal menu.
                if (!_hintShown && UIManager.Instance != null)
                {
                    Vector3 hintPos = game.player.transform.position;
                    for (int i = 0; i < _sites.Count; i++)
                    {
                        Vector3 w = WorldOrigin.ToWorld(_sites[i].Lat, _sites[i].Lng);
                        if (Vector3.Distance(hintPos, w) > 90f) continue;
                        string nome = _sites[i].Spec != null
                            ? _sites[i].Spec.name : "impianto sportivo";
                        UIManager.Instance.ShowToast(nome +
                            " rilevato — attiva \"Eventi sportivi\" dal menu per vederlo");
                        _hintShown = true;
                        break;
                    }
                }
                return;
            }
            Vector3 player = game.player.transform.position;

            // Rimuove le ancore dei chunk scaricati (chunk.root distrutto).
            for (int i = _sites.Count - 1; i >= 0; i--)
            {
                if (_sites[i].Chunk == null || _sites[i].Chunk.root == null)
                    _sites.RemoveAt(i);
            }

            Site nearest = null;
            float best = float.MaxValue;
            int active = 0;
            for (int i = 0; i < _sites.Count; i++)
            {
                Site s = _sites[i];
                // Durante una visita guidata si costruisce e si tiene acceso
                // soltanto l'impianto selezionato da Android, a qualunque
                // distanza dal baricentro (la freccetta puo' fermarsi al
                // cancello, non necessariamente al centro del campo).
                bool target = guided && s.Id == _visitId;
                if (guided && !target)
                {
                    if (s.Root != null) s.Root.SetActive(false);
                    continue;
                }
                // Ricalcola dal georeferimento: dopo un rebase l'origine si
                // sposta e il vecchio Center world non sarebbe piu' valido.
                Vector3 world = WorldOrigin.ToWorld(s.Lat, s.Lng);
                world.y = TileElevation.HeightAtWorld(world);
                s.Center = world;
                float d = Vector3.Distance(player, s.Center);
                // Conta solo gli impianti realmente in gioco vicino al
                // player: contare tutti quelli mai costruiti in qualsiasi
                // citta' bloccherebbe per sempre la costruzione del primo
                // impianto visitato (MAX_ACTIVE = 1).
                if (s.Built && d < SIM_RADIUS) active++;
                if (s.Root != null) s.Root.SetActive(d < SIM_RADIUS);
                if (target && s.Root != null) s.Root.SetActive(true);
                if (d < best) { best = d; nearest = s; }
                if (!s.Built && !s.Building &&
                    (target || (d < BUILD_RADIUS && active < MAX_ACTIVE)))
                {
                    s.Building = true;
                    active++;
                    StartCoroutine(BuildRoutine(s));
                }
            }

            _near = nearest != null && best < PROMPT_RADIUS ? nearest : null;
            UpdatePrompt(game);
        }

        private void UpdatePrompt(Game game)
        {
            if (_near == null || _near.Sim == null)
            {
                if (_promptShown && UIManager.Instance != null) UIManager.Instance.HideInteract();
                _promptShown = false;
                return;
            }
            // Non sovrascrive mai un prompt più importante (porta, veicolo, POI).
            if (game.CurrentDoor != null || game.CurrentVehicleFocus != null ||
                game.CurrentMissionNPC != null || game.CurrentPoiZone != null ||
                game.CurrentEntrance != null)
            {
                if (_promptShown && UIManager.Instance != null) UIManager.Instance.HideInteract();
                _promptShown = false;
                return;
            }
            string label = _near.Sim.Phase == VenuePhase.InCorso
                ? "Ferma " + (_near.Kind == VenueKind.Stadio ? "la partita" : "la corsa")
                : "Avvia " + (_near.Kind == VenueKind.Stadio ? "la partita" : "la corsa");
            if (UIManager.Instance != null) UIManager.Instance.ShowInteract(label);
            _promptShown = true;
        }

        /// <summary>Punto d'ingresso del pulsante contestuale, aggiunto a
        /// Game.OnInteractPressed con priorità più bassa.</summary>
        public static bool TryInteractNearby()
        {
            var d = Instance;
            if (d == null || d._near == null || d._near.Sim == null) return false;
            var sim = d._near.Sim;
            bool stop = sim.Phase == VenuePhase.InCorso || sim.Phase == VenuePhase.Intervallo;
            sim.Toggle();
            if (UIManager.Instance != null)
                UIManager.Instance.ShowToast(stop ? "Evento sospeso" : "Evento avviato");
            return true;
        }

        private IEnumerator BuildRoutine(Site s)
        {
            // Un yield per groups: il build non blocca mai un frame intero.
            yield return null;
            if (s.Chunk == null || s.Chunk.root == null) { s.Building = false; yield break; }

            var root = new GameObject("Venue_" + s.Id);
            root.transform.SetParent(s.Chunk.root.transform, false);
            float baseY = s.Center.y - s.Chunk.root.transform.position.y;
            // Il modello va sul baricentro OSM, non al centro del chunk:
            // e' la differenza fra "uno stadio da qualche parte" e lo
            // stadio reale all'incrocio Via Gioberti/Viale Ofanto.
            root.transform.localPosition = new Vector3(
                s.LocalOffset.x, baseY, s.LocalOffset.z);
            s.Root = root;

            var sim = root.AddComponent<VenueSimulation>();
            sim.Configure(s.Kind, s.Center, s.Id);
            s.Sim = sim;

            // Un solo Audio per impianto, non uno per spettatore/cavallo.
            var audioGo = new GameObject("Audio");
            audioGo.transform.SetParent(root.transform, false);
            var audio = audioGo.AddComponent<VenueAudio>();
            audio.Setup(audioGo.transform);
            sim.Audio = audio;

            if (s.Kind == VenueKind.Stadio)
            {
                // Il bundle remoto puo' ancora essere in volo: si attende al
                // massimo 20 s, poi si usa comunque il fallback esistente.
                // Nessun blocco su Android (HuntixVenuePack e' gia' pronto).
                float deadline = Time.realtimeSinceStartup + 20f;
                while (!HuntixVenuePack.Settled && Time.realtimeSinceStartup < deadline)
                    yield return null;
                BuildStadium(root, sim);
            }
            else BuildRacecourse(root, sim);

            s.Built = true;
            s.Building = false;
            sim.Begin();
            GrantEggs(s);
            if (s.Spec != null && UIManager.Instance != null)
                UIManager.Instance.ShowToast(s.Spec.name + " — " + s.Spec.city +
                    (s.Kind == VenueKind.Stadio ? " · stadio KCISA" : ""));
        }

        private static GameObject Place(GameObject root, string folder, string name,
            Vector3 local, float yaw, float scale)
        {
            string path = "EventVenues/" + folder + "/" + name;
            var prefab = Resources.Load<GameObject>(path);
            if (prefab == null)
            {
                OsmDiag.Log("[VenueDirector] modello mancante: " + path);
                return null;
            }
            var go = Instantiate(prefab, root.transform);
            go.name = name;
            go.transform.localPosition = local;
            go.transform.localRotation = Quaternion.Euler(0f, yaw, 0f);
            go.transform.localScale = Vector3.one * scale;
            VenueMaterials.Apply(go);
            return go;
        }

        /// <summary>Le sei clip del cavallo CC BY vengono caricate come
        /// under-asset dell'FBX e suonate con il componente legacy Animation:
        /// nessun AnimatorController generato a runtime, nessuna fisica.</summary>
        private static void AttachHorseClips(GameObject go)
        {
            if (go == null) return;
            var clips = Resources.LoadAll<AnimationClip>("EventVenues/horses");
            if (clips == null || clips.Length == 0) return;
            var anim = go.GetComponent<Animation>();
            if (anim == null) anim = go.AddComponent<Animation>();
            anim.playAutomatically = false;
            anim.wrapMode = WrapMode.Loop;
            for (int i = 0; i < clips.Length; i++)
            {
                if (clips[i] == null) continue;
                // Copia: non si modifica l'asset importato condiviso.
                var clip = Instantiate(clips[i]);
                clip.name = clips[i].name;
                clip.legacy = true;
                clip.wrapMode = WrapMode.Loop;
                anim.AddClip(clip, clip.name);
            }
            anim.Play("Idle");
        }

        private void BuildStadium(GameObject root, VenueSimulation sim)
        {
            // Stadio REALE: prefab e transform della scena Demo_SKS inclusa
            // nell'asset KCISA 288707. Niente giocatori animati in circolo e
            // nessuna palla che rimbalza fra due figurine: la partita resta
            // uno stato/evento (VenueSimulation), non una corsa di manichini.
            int real = KcisaStadiumBuilder.Build(root.transform);
            if (real > 0)
            {
                OsmDiag.Log("[VenueDirector] stadio KCISA attivo: " + real + " pezzi reali");
                // I 42 pezzi KCISA sono campo, gradinate e ingressi: mancano
                // pero' porte, torri faro e tabellone. Li aggiungiamo con i
                // prefab CC0 GIA' nella build (nessun MB nuovo, nessuna
                // texture extra): e' lo stadio completo che ci si aspetta
                // arrivando a Pino Zaccheria.
                CompleteStadium(root);
                return;
            }

            // Fallback CC0 solo se l'asset Store non e' stato importato.
            // Anche qui nessun giocatore in circolo: il comportamento del
            // vecchio stadio non torna ne' con l'asset ne' senza.
            Place(root, "stadium", "Pitch", new Vector3(0, 0.02f, 0), 0f, 1f);
            Place(root, "stadium", "FullSizeOpenNetSoccerGoal", new Vector3(52.5f, 0, 0), 90f, 1f);
            Place(root, "stadium", "FullSizeOpenNetSoccerGoal", new Vector3(-52.5f, 0, 0), -90f, 1f);
            for (int i = -3; i <= 3; i++)
            {
                float x = i * 16f;
                Place(root, "stadium", "ThreeRowSeatedStandBay", new Vector3(x, 0, 40f), 180f, 1f);
                Place(root, "stadium", "CantileverStandRoofBay", new Vector3(x, 6.4f, 40f), 180f, 1f);
                Place(root, "stadium", "ThreeRowSeatedStandBay", new Vector3(x, 0, -40f), 0f, 1f);
                Place(root, "stadium", "CantileverStandRoofBay", new Vector3(x, 6.4f, -40f), 0f, 1f);
            }
            for (int i = 0; i < 4; i++)
            {
                float a = i * Mathf.PI * 0.5f + Mathf.PI * 0.25f;
                Place(root, "stadium", "FourLampFloodlightMast",
                    new Vector3(Mathf.Cos(a) * 82f, 0, Mathf.Sin(a) * 58f), 0f, 1f);
            }
            Place(root, "stadium", "ClubNeutralElevatedScoreboard", new Vector3(0, 0, 52f), 180f, 1f);
            Place(root, "stadium", "SixSeatTeamDugout", new Vector3(0, 0, 36f), 180f, 1f);
            Place(root, "stadium", "GroundEntranceTicketBooth", new Vector3(-92f, 0, 0), 90f, 1f);
            Place(root, "stadium", "TripodEntranceTurnstile", new Vector3(-86f, 0, 0), 90f, 1f);
        }

        /// <summary>Completa il campo KCISA con gli elementi mancanti usando
        /// solo prefab CC0 gia' inclusi per il fallback: porte, fari, tabellone,
        /// panchina e tornelli. Nessun nuovo asset, nessun costo APK.</summary>
        private static void CompleteStadium(GameObject root)
        {
            Place(root, "stadium", "FullSizeOpenNetSoccerGoal",
                new Vector3(52.5f, 0, 0), 90f, 1f);
            Place(root, "stadium", "FullSizeOpenNetSoccerGoal",
                new Vector3(-52.5f, 0, 0), -90f, 1f);
            for (int i = 0; i < 4; i++)
            {
                float a = i * Mathf.PI * 0.5f + Mathf.PI * 0.25f;
                Place(root, "stadium", "FourLampFloodlightMast",
                    new Vector3(Mathf.Cos(a) * 82f, 0, Mathf.Sin(a) * 58f), 0f, 1f);
            }
            Place(root, "stadium", "ClubNeutralElevatedScoreboard",
                new Vector3(0, 0, 52f), 180f, 1f);
            Place(root, "stadium", "SixSeatTeamDugout",
                new Vector3(0, 0, 36f), 180f, 1f);
            Place(root, "stadium", "GroundEntranceTicketBooth",
                new Vector3(-92f, 0, 0), 90f, 1f);
            Place(root, "stadium", "TripodEntranceTurnstile",
                new Vector3(-86f, 0, 0), 90f, 1f);
        }

        private void BuildRacecourse(GameObject root, VenueSimulation sim)
        {
            for (int i = 0; i < 6; i++)
            {
                Place(root, "racecourse", "TurfTrackStraight", new Vector3(i * 12f - 30f, 0, 0), 0f, 1f);
                Place(root, "racecourse", "RunningRailRun", new Vector3(i * 12f - 30f, 0, 9f), 0f, 1f);
            }
            Place(root, "racecourse", "StartingStallsSixBay", new Vector3(-160f, 0, 0), 0f, 1f);
            Place(root, "racecourse", "TapeStartBarrier", new Vector3(-150f, 0, 0), 0f, 1f);
            Place(root, "racecourse", "WinningPost", new Vector3(95f, 0, 0), 0f, 1f);
            Place(root, "racecourse", "ResultsBoard", new Vector3(0, 0, 70f), 180f, 1f);
            Place(root, "racecourse", "BigScreenFrame", new Vector3(30f, 0, 82f), 180f, 1f);
            Place(root, "racecourse", "GrandstandTierLow", new Vector3(0, 0, 58f), 180f, 1f);
            Place(root, "racecourse", "GrandstandTierHigh", new Vector3(0, 3.2f, 68f), 180f, 1f);
            Place(root, "racecourse", "GrandstandRoofCanopy", new Vector3(0, 9f, 64f), 180f, 1f);
            // Parade ring / box / sellerie: luoghi delle uova posizionali.
            Place(root, "racecourse", "ParadeRingRail", new Vector3(-60f, 0, -65f), 0f, 1f);
            Place(root, "racecourse", "ParadeRingLawn", new Vector3(-60f, 0, -65f), 0f, 1f);
            Place(root, "racecourse", "SaddlingBoxRun", new Vector3(-25f, 0, -72f), 0f, 1f);
            Place(root, "racecourse", "WeighingRoomFront", new Vector3(10f, 0, -78f), 0f, 1f);
            Place(root, "racecourse", "JockeysBench", new Vector3(14f, 0, -76f), 0f, 1f);
            Place(root, "stable", "StallBayWithDoor", new Vector3(45f, 0, -82f), 0f, 1f);
            Place(root, "stable", "SaddleOnRack", new Vector3(49f, 0, -82f), 0f, 1f);
            for (int i = 0; i < 4; i++)
            {
                Place(root, "racecourse", "Hurdle", new Vector3(i * 34f - 30f, 0, -28f), 0f, 1f);
                Place(root, "people", "StandFigure",
                    new Vector3(-12f + i * 8f, 2f, 59f), 180f, 1f);
            }

            int horses = 4;
            for (int i = 0; i < horses; i++)
            {
                var go = Place(root, "horses", "RaceHorseAnimated",
                    new Vector3(-150f + i * 4f, 0, i * 3f - 4f), 90f, 1f);
                AttachHorseClips(go);
                sim.AddActor(go, true, i, horses);
            }
            Place(root, "stable", "RidingHorseStanding", new Vector3(-58f, 0, -64f), 0f, 1f);
            Place(root, "stable", "RidingHorseGrazing", new Vector3(-62f, 0, -68f), 0f, 1f);
        }

        private static void GrantEggs(Site s)
        {
            if (s.EggsGranted || Game.Instance == null) return;
            s.EggsGranted = true;
            string prefs = "huntix_venue_eggs_" + s.Id;
            if (PlayerPrefs.GetInt(prefs, 0) == 1) return;
            PlayerPrefs.SetInt(prefs, 1);
            PlayerPrefs.Save();

            Game g = Game.Instance;
            if (s.Kind == VenueKind.Stadio)
            {
                // Riflesso uova dello stadio KCISA: ingresso e gradinata,
                // posizioni reali del modello importato. Stesso canale
                // FeatureEggHidden → EggCapturedInCity del bridge Android.
                g.GrantCompanionEgg("stadio-ingresso-kcisa", "Uovo all'ingresso dello stadio",
                    s.Center + new Vector3(53f, 0.6f, -6f), "stadio→ingresso KCISA");
                g.GrantCompanionEgg("stadio-tribuna-kcisa", "Uovo in tribuna",
                    s.Center + new Vector3(-22.8f, 0.6f, 22.2f), "stadio→tribuna KCISA");
                // Riflesso uova della visita guidata da Android: il gol e'
                // nel centro del campo reale, posizione registrata.
                g.GrantCompanionEgg("stadio-gol-kcisa", "Uovo del gol a Zaccheria",
                    s.Center + new Vector3(0f, 0.6f, 0f), "stadio→centro campo KCISA");
            }
            else
            {
                g.GrantCompanionEgg("ippodromo-box3", "Uovo nel box 3",
                    s.Center + new Vector3(45f, 0.6f, -82f), "ippodromo→box 3");
                g.GrantCompanionEgg("ippodromo-parade", "Uovo nel parade ring",
                    s.Center + new Vector3(-60f, 0.6f, -65f), "ippodromo→parade ring");
            }
        }
    }
}
