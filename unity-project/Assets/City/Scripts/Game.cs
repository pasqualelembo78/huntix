using System.Collections;
using UnityEngine;
using City.Player;
using City.UI;
using City.World;
using City.Vehicle;
using City.Economy;
using City.Interior;
using City.OSM;
using City.Environment;
using Huntix.Diagnostics;

namespace City
{
    public class Game : MonoBehaviour
    {
        public static Game Instance;

        public PlayerController player;
        public CameraRig rig;
        public UIManager ui;
        public ScreenFader fader;

        /// <summary>Client multiplayer della citta' (Fase 2): gli altri
        /// giocatori raccolti via HTTP dal server city_realtime.</summary>
        public City.Multiplayer.MultiplayerManager multiplayer;

        private InteractDoor currentDoor;
        private VehicleInteract currentVehicleFocus;
        private NPCMission currentMissionNPC;
        private VehiclePoiZone currentPoiZone;

        /// <summary>Zona POI veicoli sotto i piedi (concessionaria/officina/garage).</summary>
        public VehiclePoiZone CurrentPoiZone { get { return currentPoiZone; } }

        /// <summary>Espone i focus correnti per le azioni contestuali
        /// (pulsante centro-basso): porta, veicolo, NPC missione.</summary>
        public InteractDoor CurrentDoor { get { return currentDoor; } }
        public VehicleInteract CurrentVehicleFocus { get { return currentVehicleFocus; } }
        public NPCMission CurrentMissionNPC { get { return currentMissionNPC; } }

        /// <summary>Ingresso edificio focalizzato (la soglia sotto i piedi):
        /// serve alle azioni casa/garage (compra, vendi, parcheggia).</summary>
        public City.Interior.BuildingEntrance CurrentEntrance
        {
            get { return currentEntrance; }
        }

        // ── Modalita' veicolo ─────────────────────────────────────
        public bool IsDriving { get; private set; }
        public VehicleController CurrentVehicle { get; private set; }

        /// <summary>Transizione entrata/uscita (fade) in corso: blocca i doppi tap.</summary>
        private bool transitionBusy;

        // ── Modalita' interno ──────────────────────────────────────
        public bool IsInInterior { get { return InteriorManager.Instance != null && InteriorManager.Instance.IsInside; } }
        private BuildingEntrance currentEntrance;

        private void Awake()
        {
            AppDiag.Log("GameLifecycle", "AWAKE scene=" +
                UnityEngine.SceneManagement.SceneManager.GetActiveScene().name +
                " instance=" + (Instance != null) + " time=" + Time.realtimeSinceStartup.ToString("F2"));
            if (Instance != null && Instance != this)
            {
                AppDiag.Log("GameLifecycle", "AWAKE duplicato distrutto");
                Destroy(gameObject);
                return;
            }
            Instance = this;
            // Persistente (3.2): il cambio scena Single verso un regno distrugge
            // la City; Game radice contiene UIManager (figlio) e deve sopravvivere
            // insieme a Player/PlayerCamera (già root). Al ritorno in City la
            // scena ricrea i GameObjects del file .unity ma il guard in Awake li
            // distrugge subito, mantenendo questa istanza.
            DontDestroyOnLoad(gameObject);
        }

        private void Start()
        {
            if (player == null) player = FindObjectOfType<PlayerController>();
            if (multiplayer == null) multiplayer = gameObject.AddComponent<City.Multiplayer.MultiplayerManager>();
            if (rig == null) rig = FindObjectOfType<CameraRig>();
            if (ui == null) ui = GetComponentInChildren<UIManager>();
            if (fader == null && ui != null) fader = ui.fader;

            if (TouchInputHandler.Instance == null)
            {
                var go = new GameObject("TouchInputHandler");
                go.AddComponent<TouchInputHandler>();
            }

            // Il gestore degli interni non e' in scena: si auto-costruisce qui.
            // Non DontDestroyOnLoad: riferisce player/rig di QUESTA scena.
            City.Vehicle.PassengerService.Ensure();
            City.Vehicle.BusMissionService.Ensure();
            City.Vehicle.TaxiService.Ensure();
            // FASE 6: wallet server-side (sync HTTP, autoritative)
            City.World.WalletManager.Ensure();
            // Sync bidirezionale Unity↔Android: snapshot dello stato città
            // (soldi/energia/famiglia/relazioni/ecc.) verso il profilo Huntix.
            City.Sync.CityWorldSync.Ensure();
            if (InteriorManager.Instance == null)
            {
                var imGo = new GameObject("InteriorManager");
                imGo.AddComponent<InteriorManager>();
            }

            // Sistemi economy "scritti ma mai istanziati": solo letture di
            // Instance (UIManager/Game/NPCMission) senza AddComponent, quindi
            // missioni, uova e rewarded ad erano codice morto. Persistenti come
            // gli altri servizi: un reload della scena City non deve perdere le
            // missioni attive.
            if (MissionManager.Instance == null)
            {
                var mmGo = new GameObject("MissionManager");
                DontDestroyOnLoad(mmGo);
                mmGo.AddComponent<MissionManager>();
            }
            if (EggSpawnManager.Instance == null)
            {
                var esGo = new GameObject("EggSpawnManager");
                DontDestroyOnLoad(esGo);
                esGo.AddComponent<EggSpawnManager>();
            }
            if (RewardedAdHelper.Instance == null)
            {
                var raGo = new GameObject("RewardedAdHelper");
                DontDestroyOnLoad(raGo);
                raGo.AddComponent<RewardedAdHelper>();
            }

            try { City.Environment.DayNightManager.Ensure(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] DayNightManager.Ensure FALLITO: " + e.Message); }
            try { City.Environment.SimulationManager.Ensure(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] SimulationManager.Ensure FALLITO: " + e.Message); }
            // Eventi sportivi/ambientali: direttore additivo, non sostituisce
            // i due LiveEventManager esistenti e non carica nulla finche' il
            // player non si avvicina a un impianto.
            try { City.Events.VenueDirector.Ensure(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] VenueDirector.Ensure FALLITO: " + e.Message); }
            try { City.Environment.FurnitureInteract.Ensure(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] FurnitureInteract.Ensure FALLITO: " + e.Message); }
            EnergySystem.EnsureHud();
            try { City.Environment.SleepSystem.EnsureHud(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] SleepSystem.EnsureHud FALLITO: " + e.Message); }
            // Radar di caccia uova (direzione/distanza preda piu' vicina).
            try { City.Economy.EggRadar.EnsureHud(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] EggRadar.EnsureHud FALLITO: " + e.Message); }

            // Telemetria di sessione verso AppLog Android (analisi pregi/difetti)
            try { City.Diagnostics.SessionTelemetry.Ensure(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] SessionTelemetry.Ensure FALLITO: " + e.Message); }
            // rob1997/Controller (MIT): iscrizione one-shot al primo indizio
            // uovo della sessione. SubscribeOnce si auto-disiscrive, quindi il
            // diario riceve una sola voce e non lascia handler appesi.
            try
            {
                City.Environment.EventBus.SubscribeOnce<City.Environment.EggHintObservedEvent>(
                    evt => SendFirstEggHintDiary(evt));
            }
            catch (System.Exception e) { OsmDiag.Log("[Game] SubscribeOnce FALLITO: " + e.Message); }
            // Profili grafici Low/Medium/High: tetto qualitativo scelto dal
            // giocatore, il governor continua ad adattare i raggi in automatico.
            try { City.Diagnostics.QualityProfileSelector.Ensure(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] QualityProfileSelector.Ensure FALLITO: " + e.Message); }
            // Ultimo mezzo salvato da Android: ripristino passivo, senza uova.
            try { VehicleMountProfile.Initialize(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] VehicleMountProfile.Initialize FALLITO: " + e.Message); }
            // Audit open source: inizializzazione passiva (nessun uovo all'avvio)
            // e comandi QA per le opzioni addittive, tutti opt-in.
            try { City.Economy.EggCullGrace.Initialize(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] EggCullGrace.Initialize FALLITO: " + e.Message); }
            try { City.World.InteractDoor.Initialize(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] InteractDoor.Initialize FALLITO: " + e.Message); }
            try { City.Economy.EggJournal.Initialize(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] EggJournal.Initialize FALLITO: " + e.Message); }
            try { City.Player.EggCompassAssist.Initialize(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] EggCompassAssist.Initialize FALLITO: " + e.Message); }
            try { City.Player.CameraCollisionRadius.Initialize(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] CameraCollisionRadius.Initialize FALLITO: " + e.Message); }
            try { City.NPC.CityNpcPersonaDefinition.Initialize(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] CityNpcPersonaDefinition.Initialize FALLITO: " + e.Message); }
            try { City.Economy.NpcMissionDefinition.Initialize(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] NpcMissionDefinition.Initialize FALLITO: " + e.Message); }
            try { City.Diagnostics.OpenSourceFeatureCommands.Register(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] OpenSourceFeatureCommands FALLITO: " + e.Message); }
            try { City.Cinematic.CinematicGraphics.Register(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] CinematicGraphics FALLITO: " + e.Message); }

            // Realtà aumentata: pulsante PASSA A AR (camera + ARCore + piano).
            try { City.AR.ArCityController.Ensure(); }
            catch (System.Exception e) { OsmDiag.Log("[Game] ArCityController.Ensure FALLITO: " + e.Message); }

            // Unico player: mostra in Miacitta l'identita' (nome + livello)
            // del profilo Huntix condiviso, così si vede lo stesso player
            // degli altri moduli. Su editor resta "Giocatore" (no bridge).
            try
            {
                if (ui != null)
                    ui.UpdatePlayerProfile(
                        Huntix.Bridge.UnityBridge.GetPlayerName(),
                        Huntix.Bridge.UnityBridge.GetPlayerLevel());
            }
            catch (System.Exception e) { OsmDiag.Log("[Game] UpdatePlayerProfile FALLITO: " + e.Message); }
            AppDiag.Log("GameLifecycle", "START completato scene=" +
                UnityEngine.SceneManagement.SceneManager.GetActiveScene().name +
                " player=" + (player != null) + " rig=" + (rig != null) +
                " ui=" + (ui != null) + " fader=" + (fader != null) +
                " interiorMgr=" + (InteriorManager.Instance != null));
        }

        private void OnDestroy()
        {
            AppDiag.Log("GameLifecycle", "ON_DESTROY (scene=" +
                UnityEngine.SceneManagement.SceneManager.GetActiveScene().name + ")");
        }

        private void OnApplicationPause(bool paused)
        {
            AppDiag.Log("GameLifecycle", "ON_APPLICATION_PAUSE=" + paused +
                " t=" + Time.realtimeSinceStartup.ToString("F2"));
        }

        private void OnApplicationQuit()
        {
            AppDiag.Log("GameLifecycle", "ON_APPLICATION_QUIT t=" +
                Time.realtimeSinceStartup.ToString("F2"));
        }

        private void Update()
        {
            // barra sonno: cala in movimento, recupera da fermi
            try { City.Environment.SleepSystem.Tick(Time.deltaTime); }
            catch (System.Exception e) { OsmDiag.LogThrottled("Game", "[Game] SleepSystem.Tick FALLITO: " + e.Message); }
            try { City.Environment.AgeSystem.Tick(Time.deltaTime); }
            catch (System.Exception e) { OsmDiag.LogThrottled("Game", "[Game] AgeSystem.Tick FALLITO: " + e.Message); }
            // Guida con gli stessi controlli della camminata: joystick
            // sinistro (su/giu = gas/retro, dx/sx = sterzo); la camera si
            // ruota trascinando la meta' destra dello schermo
            if (IsDriving && CurrentVehicle != null && ui != null &&
                ui.joystick != null)
            {
                Vector2 v = ui.joystick.Value;
                CurrentVehicle.SetInput(v.y, v.x, false);
            }
        }

        // ── Freno a mano + riflesso uova ──────────────────────────

        private bool handbrakeEggGranted;
        private bool qualityEggGranted;
        private bool adaptivePerfEggGranted;
        private bool touchEggGranted;
        private bool fictionalCityEggGranted;
        private bool mountInsideEggGranted;
        private bool mountStraddledEggGranted;
        private bool menuAnimEggGranted;
        private bool qaConsoleEggGranted;

        /// <summary>Pulsante touch "FRENO A MANO" della HUD guida. Delega al
        /// veicolo e, la prima volta che si derapa in movimento, nasconde un
        /// uovo-premio accanto all'auto: deve essere raccolto a piedi, cosi'
        /// la scoperta della meccanica diventa una caccia alle uova.</summary>
        public void SetHandbrake(bool on)
        {
            if (CurrentVehicle == null) return;
            CurrentVehicle.SetHandbrake(on);
            if (!on || handbrakeEggGranted) return;
            if (CurrentVehicle.GetCurrentSpeedKmh() < 18f) return;
            handbrakeEggGranted = true;
            GrantFeatureEgg("handbrake", "Uovo della derapata",
                City.Economy.EggController.Rarity.Rare, "città→strada→derapata");
        }

        /// <summary>Riflesso uova del selettore grafico: il primo cambio di
        /// profilo lascia indietro un uovo raro. Richiamato da
        /// QualityProfileSelector.Apply solo quando l'utente cambia profilo.</summary>
        public void OnQualityProfileApplied(int profileIndex, string profileName)
        {
            if (qualityEggGranted) return;
            qualityEggGranted = true;
            GrantFeatureEgg("quality-" + profileName.ToLowerInvariant(),
                "Uovo del profilo " + profileName,
                City.Economy.EggController.Rarity.Rare,
                "città→impostazioni→qualità");
        }

        /// <summary>Riflesso uova delle prestazioni adattive: quando il gioco
        /// torna a regime dopo un calo di frame, lascia UNO uovo indicatore con
        /// luogo e coordinate nel normale canale FeatureEggHidden. Chiave
        /// dedicata, nessun premio duplicato rispetto al profilo qualita'.</summary>
        public void OnAdaptivePerformanceImproved()
        {
            if (adaptivePerfEggGranted) return;
            adaptivePerfEggGranted = true;
            GrantAuditEgg("performance->adattivo->recupero",
                "Uovo della fluidita'",
                "città→impostazioni→prestazioni");
        }

        /// <summary>Riflesso uova del joystick alternativo derivato da Zone Zero:
        /// il primo passaggio al nuovo input lascia un uovo accanto al player.
        /// Lo stato della scelta viaggia anche su Android con AltTouchChanged.</summary>
        public void OnAlternateTouchEnabled()
        {
            if (touchEggGranted) return;
            touchEggGranted = true;
            GrantFeatureEgg("touch-zone-zero", "Uovo del joystick fluido",
                City.Economy.EggController.Rarity.Rare,
                "città→impostazioni→input touch");
        }

        /// <summary>Riflesso uova della Città Gioco: la prima attivazione del
        /// quartiere fittizio lascia un uovo accanto al player. La posizione
        /// viene registrata dal normale FeatureEggHidden → EggCapturedInCity.</summary>
        public void OnFictionalCityEntered()
        {
            if (fictionalCityEggGranted) return;
            fictionalCityEggGranted = true;
            GrantFeatureEgg("fictional-city", "Uovo della città di carta",
                City.Economy.EggController.Rarity.Epic,
                "città→città-gioco→ricetta-osm");
        }

        /// <summary>Riflesso uova del profilo di guida: la prima volta che si
        /// sale dentro un mezzo e la prima volta che si sale sopra un due ruote
        /// lasciano un uovo accanto al veicolo. Il nome del mezzo finisce nel
        /// luogo registrato, così il profilo Android può dire dove è stato
        /// trovato (città → veicolo → dentro/sopra → tipo).</summary>
        public void OnVehicleMounted(VehicleMountKind kind, string vehicleType)
        {
            bool straddled = kind == VehicleMountKind.Straddled;
            if (straddled ? mountStraddledEggGranted : mountInsideEggGranted) return;
            if (straddled) mountStraddledEggGranted = true;
            else mountInsideEggGranted = true;

            string place = straddled ? "sopra" : "dentro";
            string id = "vehicle-mount-" + place;
            string label = straddled
                ? "Uovo del guidatore in sella"
                : "Uovo del guidatore";
            GrantFeatureEgg(id, label, EggController.Rarity.Rare,
                "città→veicolo→" + place + "→" + vehicleType);
        }

        /// <summary>Riflesso uova dell'animazione menu derivata da Zone Zero:
        /// il primo passaggio lascia un uovo accanto al player, con luogo e
        /// coordinate che viaggiano via FeatureEggHidden.</summary>
        public void OnMenuAnimationEnabled()
        {
            if (menuAnimEggGranted) return;
            menuAnimEggGranted = true;
            GrantFeatureEgg("menu-zone-zero", "Uovo dell'ingresso animato",
                EggController.Rarity.Rare, "città→impostazioni→animazione menu");
        }

        /// <summary>Riflesso uova della console QA derivata da SanAndreasUnity:
        /// il primo accesso lascia un uovo "denominato" accanto al player.
        /// La console resta un viewer locale: nessun dato di gioco viene
        /// modificato dai comandi disponibili.</summary>
        public void OnQaConsoleEnabled()
        {
            if (qaConsoleEggGranted) return;
            qaConsoleEggGranted = true;
            GrantFeatureEgg("console-qa", "Uovo del registro di bordo",
                EggController.Rarity.Uncommon, "città→strumenti→console QA");
        }

        /// <summary>Piazza un uovo legato a una funzionalita' appena scoperta
        /// e comunica l'evento ad Android con posizione e timestamp. L'uovo
        /// usa il normale EggController: quando viene raccolto, OnEggCollected
        /// invia EggCapturedInCity con lat/lng, quindi Android sa sempre
        /// dove e' stato trovato (Regola del Riflesso + bridge obbligatorio).</summary>
        private void GrantFeatureEgg(string featureId, string label,
            City.Economy.EggController.Rarity rarity, string place)
        {
            if (EggSpawnManager.Instance == null || player == null) return;
            Vector3 at = player.transform.position +
                player.transform.right * 2.5f + Vector3.up * 0.4f;
            SpawnFeatureEggAt(featureId, label, rarity, place, at);
        }

        /// <summary>Uovo del compagno NPC: stessa cattura canonica delle altre
        /// uova-feature, ma piazzato accanto al pedone reclutato. Il bridge
        /// FeatureEggHidden e EggCapturedInCity restano identici, cosi'
        /// Android registra luogo e coordinate senza nuovi formati.</summary>
        public void GrantCompanionEgg(string featureId, string label, Vector3 at, string place)
        {
            if (EggSpawnManager.Instance == null || player == null) return;
            SpawnFeatureEggAt(featureId, label,
                EggController.Rarity.Rare, place, at);
        }

        /// <summary>Riflesso uova della vegetazione: l'uovo viene piazzato
        /// DENTRO il parco (cespugli/sassi/fiori), non accanto al player.
        /// Posizione testuale e coordinate viaggiano via FeatureEggHidden con
        /// lo stesso formato delle altre uova-feature.</summary>
        public void GrantVegetationEgg(string featureId, string label,
            Vector3 at, string place)
        {
            if (EggSpawnManager.Instance == null) return;
            SpawnFeatureEggAt(featureId, label, EggController.Rarity.Rare,
                place, at);
        }

        /// <summary>Uovo-indizio delle migliorie dell'audit open source: stesso
        /// canale FeatureEggHidden delle altre feature, senza premi ne' valute.
        /// </summary>
        public void GrantAuditEgg(string featureId, string label, string place)
        {
            GrantFeatureEgg(featureId, label, EggController.Rarity.Uncommon, place);
        }

        /// <summary>Stesso uovo-indizio dell'audit, ma piazzato nel punto
        /// dell'azione (per la prima casa: la porta reale) invece che accanto
        /// al player. FeatureEggHidden resta il canale unico con coordinate.</summary>
        public void GrantAuditEggAt(string featureId, string label, string place, Vector3 at)
        {
            SpawnFeatureEggAt(featureId, label, EggController.Rarity.Uncommon, place, at);
        }

        private void SpawnFeatureEggAt(string featureId, string label,
            City.Economy.EggController.Rarity rarity, string place, Vector3 at)
        {
            var egg = EggSpawnManager.Instance.SpawnRewardEgg(
                at, rarity, City.Economy.EggController.EggType.Strada, place);
            if (egg == null) return;

            string lat = "0", lng = "0";
            if (City.OSM.WorldOrigin.Initialized)
            {
                var g = City.OSM.WorldOrigin.ToGeo(at);
                lat = g.lat.ToString("F6", System.Globalization.CultureInfo.InvariantCulture);
                lng = g.lng.ToString("F6", System.Globalization.CultureInfo.InvariantCulture);
            }
            long ts = System.DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
            string json = "{\"feature\":\"" + JsonEscape(featureId) +
                "\",\"label\":\"" + JsonEscape(label) +
                "\",\"lat\":\"" + lat + "\",\"lng\":\"" + lng +
                "\",\"place\":\"" + JsonEscape(place) +
                "\",\"tsMt\":" + ts + "}";
            try { Huntix.Bridge.UnityBridge.SendMessageToAndroid("FeatureEggHidden", json); }
            catch (System.Exception e) { OsmDiag.Log("[Egg] FeatureEggHidden failed: " + e.Message); }
            // 3ddriving (idea, non codice): cache locale opzionale del diario
            // uova, scritta solo su questo evento esplicito, mai per frame.
            City.Economy.EggJournal.Record(featureId, lat, lng, rarity.ToString(), ts);
            City.Environment.EventBus.Publish(
                new City.Environment.EggHintObservedEvent(featureId, lat, lng));
            if (ui != null) ui.ShowToast("Hai scovato un uovo: " + label + "!");
        }

        /// <summary>Voce unica nel diario Android al primo indizio uovo della
        /// sessione. EventBus.SubscribeOnce garantisce che non si ripeta;</summary>
        private void SendFirstEggHintDiary(City.Environment.EggHintObservedEvent evt)
        {
            using (City.Diagnostics.PerfProbe.Measure("egg-hint"))
            {
                string json = "{\"kind\":\"uovo\",\"label\":\"" +
                    JsonEscape("Primo indizio uovo: " + evt.Feature) +
                    "\",\"place\":\"" + JsonEscape("città→indizio") +
                    "\",\"lat\":\"" + evt.Lat + "\",\"lng\":\"" + evt.Lng +
                    "\",\"tsMt\":" + System.DateTimeOffset.UtcNow.ToUnixTimeMilliseconds() + "}";
                try { Huntix.Bridge.UnityBridge.SendMessageToAndroid("ActivityLogEvent", json); }
                catch (System.Exception e) { OsmDiag.Log("[Game] EggHint diary failed: " + e.Message); }
            }
        }

        // ── Input routing ──────────────────────────────────────────

        public void OnOrbitDelta(float dx)
        {
            OnLookDelta(dx, 0f);
        }

        /// <summary>Route del drag sulla zona destra: X = orbita attorno al
        /// player, Y = sguardo in alto/in basso. Il player resta SEMPRE in
        /// terza persona; la vista si muove in tutte le direzioni senza
        /// toccare la base di marcia del joystick.</summary>
        public void OnLookDelta(float dx, float dy)
        {
            if (rig != null) rig.Orbit(dx, dy);
        }

        // ── Ingresso edificio (interno 3D) ────────────────────────

        public void OnEntranceFocusChanged(BuildingEntrance entrance)
        {
            // Le abitazioni a ingresso naturale non devono MAI mostrare il
            // prompt "ENTRA IN CASA": si entra camminando. Difesa aggiuntiva
            // nel caso in cui un vecchio trigger chiami ancora questo metodo.
            if (entrance != null && entrance.naturalEntry &&
                City.Interior.HouseAccess.IsResidential(entrance))
            {
                // Nessun prompt d'ingresso: si entra camminando. Il focus resta
                // disponibile per il menu contestuale (acquisto/rientro), che
                // non è un pulsante per entrare.
                currentEntrance = entrance;
                if (ui != null) ui.HideInteract();
                return;
            }
            if (entrance != null && entrance.IsFocused)
            {
                currentEntrance = entrance;
                bool blocked = currentVehicleFocus != null || currentMissionNPC != null;
                // Concessionaria/officina/garage = "case aperte" (vista 3a
                // persona): non devono auto-aprire un interno in 1a persona.
                bool inOpenPoi = City.Vehicle.VehiclePoiZone.PlayerInOpenRoomVehicle();
                // Negozi espliciti (fix #2): si apre SOLO con un tap
                // (OnInteractPressed -> currentEntrance.Interact()), mai in
                // automatico attraversando la porta. Qui si mostra solo il
                // prompt d'interazione.
                if (ui != null && !blocked && !inOpenPoi)
                {
                    // Casa visitabile OSM: prompt dedicato in italiano. Le
                    // altre porte conservano NEGOZIO/APRI esattamente come prima.
                    bool visitHouse = City.Interior.Visit.VisitInteriorRegistry
                        .IsConfigured(entrance.osmId);
                    string prompt = visitHouse ? "ENTRA IN CASA"
                        : (entrance.IsShop ? "NEGOZIO" : "APRI");
                    ui.ShowInteract(prompt);
                }
            }
            else if (entrance == null || currentEntrance == entrance)
            {
                currentEntrance = null;
                RefreshInteractLabel();
            }
        }

        // ── Zone POI veicoli (concessionaria / officina / garage) ──

        public void OnPoiZoneFocusChanged(VehiclePoiZone zone)
        {
            if (zone != null && zone.IsFocused)
            {
                currentPoiZone = zone;
                if (ui != null) ui.ShowInteract(zone.Label);
            }
            else if (zone == null || currentPoiZone == zone)
            {
                currentPoiZone = null;
                RefreshInteractLabel();
            }
        }

        // ── Porte / interazione edifici ───────────────────────────

        public void OnDoorFocusChanged(InteractDoor door)
        {
            if (door.IsFocused)
            {
                currentDoor = door;
                if (ui != null) ui.ShowInteract(door.label);
            }
            else if (door == null || currentDoor == door)
            {
                currentDoor = null;
                RefreshInteractLabel();
            }
        }

        public void OnInteractPressed()
        {
            if (City.Environment.FurnitureInteract.IsSleeping)
            {
                City.Environment.FurnitureInteract.WakeUp();
                return;
            }
            if (IsDriving)
            {
                ExitVehicle();
                return;
            }

            // Dentro un edificio: se un oggetto interno (es. bancone negozio)
            // ha una azione contestuale, eseguila subito.
            if (IsInInterior)
            {
                var mgr = City.Interior.InteriorManager.Instance;
                if (mgr != null && mgr.CurrentInteriorAction != null)
                {
                    mgr.CurrentInteriorAction();
                    return;
                }
            }

            // taxi del fischio in attesa: il tap fa salire nel taxi
            if (City.Vehicle.TaxiService.Instance != null &&
                City.Vehicle.TaxiService.Instance.TryBoard(this))
            {
                return;
            }

            // La TUA auto ha priorita' anche dentro il piazzale della
            // concessionaria: appena consegnata ci entri subito, senza che
            // il tap venga dirottato sul negozio.
            if (currentVehicleFocus != null &&
                currentVehicleFocus.data != null &&
                currentVehicleFocus.IsOwned())
            {
                EnterVehicle(currentVehicleFocus.controller);
                return;
            }

            // Priorita: zona POI > veicolo > porta > missione > ingresso edificio.
            // Dentro un concessionaria/officina il tap apre il relativo negozio,
            // anche se il tap cade su un veicolo (mostra) o un altro veicolo parcheggiato.
            if (currentPoiZone != null)
            {
                currentPoiZone.Interact();
                return;
            }
            if (currentVehicleFocus != null)
            {
                if (currentVehicleFocus.data == null)
                {
                    if (ui != null) ui.ShowToast("Veicolo non disponibile al momento");
                    return;
                }
                // niente acquisti per strada: offri le indicazioni
                OfferNearest("dealer", "CONCESSIONARIA",
                    "Puoi comprare le auto solo in concessionaria");
                return;
            }
            if (currentDoor != null)
            {
                currentDoor.Interact();
                return;
            }
            if (currentMissionNPC != null)
            {
                currentMissionNPC.OnPlayerInteract();
                return;
            }
            if (currentEntrance != null)
            {
                currentEntrance.Interact();
                return;
            }
            // Ultima priorità: avvio/arresto della simulazione nello stadio o
            // nell'ippodromo. Le priorità esistenti restano invariate.
            if (City.Events.VenueDirector.TryInteractNearby())
            {
                return;
            }
        }

        public void OpenShop(Shop shop)
        {
            if (ui != null) ui.OpenShop(shop);
        }

        /// <summary>
        /// Quando un focus a priorità alta viene perso, mostra la label del focus
        /// a priorità più bassa ancora attivo (invece di nascondere tutto).
        /// </summary>
        public void RefreshInteractLabelNow()
        {
            RefreshInteractLabel();
        }

        private void RefreshInteractLabel()
        {
            if (ui == null) return;
            // taxista in attesa: priorita' assoluta sulla label
            if (City.Vehicle.TaxiService.Instance != null &&
                City.Vehicle.TaxiService.Instance.HasPrompt)
            {
                ui.ShowInteract("TAXI: ENTRA");
                return;
            }
            if (currentVehicleFocus != null)
            {
                if (currentVehicleFocus.data == null)
                {
                    // spawn degradato: prompt generico invece di
                    // NullReferenceException che rompe la catena di input
                    ui.ShowInteract("VEICOLO");
                }
                else if (currentVehicleFocus.IsOwned())
                {
                    string code = !string.IsNullOrEmpty(currentVehicleFocus.vehicleCode) ? " [" + currentVehicleFocus.vehicleCode + "]" : "";
                    string label = "ENTRA " + currentVehicleFocus.data.vehicleName + code;
                    ui.ShowInteract(label);
                }
                else if (currentVehicleFocus.OwnedByOther)
                {
                    // auto gia' venduta a un altro giocatore: resta informativo
                    ui.ShowInteract(currentVehicleFocus.label);
                }
                else
                {
                    // auto non di proprieta': NESSUNA scritta automatica
                    // sull'avvicinamento. L'offerta va in concessionaria
                    // appare SOLO premendo sull'auto.
                    ui.HideInteract();
                }
            }
            else if (currentDoor != null)
            {
                ui.ShowInteract(currentDoor.label);
            }
            else if (currentMissionNPC != null)
            {
                string label = "";
                if (currentMissionNPC.state == NPCMission.MissionState.Available)
                    label = "MISSIONE";
                else if (currentMissionNPC.state == NPCMission.MissionState.Active)
                    label = currentMissionNPC.description + " (" + currentMissionNPC.currentCount + "/" + currentMissionNPC.targetCount + ")";
                else
                    label = "COMPLETATA";
                ui.ShowInteract(label);
            }
            else if (currentPoiZone != null)
            {
                ui.ShowInteract(currentPoiZone.Label);
            }
            else if (currentEntrance != null)
            {
                // Niente pulsanti: entrambi gestiti da OnEntranceFocusChanged
            }
            else
            {
                ui.HideInteract();
            }
        }

        // ── Uova ─────────────────────────────────────────────────

        // GIORNO 5 - riflesso uova: le uova rare/epiche/leggendarie hanno un
        // suono di raccolta DEDICATO, generato a runtime (nessun asset audio
        // nuovo) sullo stesso pattern del clacson di VehicleController.
        private static AudioClip _rareChimeClip;
        private static AudioSource _eggChimeSource;

        /// <summary>Nota doppia (A5 -> E6) con inviluppo quadratico: suono
        /// riconoscibile anche a volume basso e distinto dal "trovato" generico
        /// di Android (SoundManager.playEggFound).</summary>
        private static AudioClip BuildRarityChime()
        {
            const int sampleRate = 22050;
            const float lenS = 0.42f;
            int n = Mathf.RoundToInt(sampleRate * lenS);
            var data = new float[n];
            for (int i = 0; i < n; i++)
            {
                float t = i / (float)sampleRate;
                float env = 1f - t / lenS;
                env *= env;
                float f = t < 0.16f ? 880f : 1320f;
                float tone = Mathf.Sin(2f * 3.14159265f * f * t) +
                             0.25f * Mathf.Sin(2f * 3.14159265f * f * 2f * t);
                data[i] = tone * env * 0.22f;
            }
            var clip = AudioClip.Create("UovoRaro", n, 1, sampleRate, false);
            clip.SetData(data, 0);
            return clip;
        }

        private static void PlayRarityChime(EggController.Rarity rarity)
        {
            if (rarity != EggController.Rarity.Rare &&
                rarity != EggController.Rarity.Epic &&
                rarity != EggController.Rarity.Legendary) return;
            if (Instance == null) return;
            if (_eggChimeSource == null)
            {
                _eggChimeSource = Instance.GetComponent<AudioSource>();
                if (_eggChimeSource == null)
                    _eggChimeSource = Instance.gameObject.AddComponent<AudioSource>();
                _eggChimeSource.playOnAwake = false;
                _eggChimeSource.spatialBlend = 0f; // 2D: feedback immediato
                _eggChimeSource.volume = 0.4f;
            }
            if (_rareChimeClip == null) _rareChimeClip = BuildRarityChime();
            _eggChimeSource.PlayOneShot(_rareChimeClip, 1f);
            OsmDiag.Log("[EggChime] suono dedicato per uovo " + rarity);
        }

        public void OnEggCollected(EggController egg)
        {
            int reward = Mathf.Max(1, Mathf.RoundToInt(egg.value * egg.captureMultiplier));
            Wallet.Earn(reward);

            if (MissionManager.Instance != null)
                MissionManager.Instance.OnEggCollected();

            if (ui != null)
                ui.ShowToast("Uova raccolta! +" + reward + " €");

            // GIORNO 5 - riflesso uova: solo rare e superiori ricevono il
            // chime dedicato; comuni/non comuni restano come prima.
            PlayRarityChime(egg.rarity);

            if (EggSpawnManager.Instance != null)
                EggSpawnManager.Instance.RemoveEgg(egg.gameObject);

            // Bestiario cacciatore: registra la combinazione tipo×rarita' la
            // prima volta che viene scoperta.
            bool first = City.Economy.EggDex.Record(egg);
            if (first && ui != null)
                ui.ShowToast("Nuova voce nel Bestiario: " + egg.eggType + " (" + egg.rarity + ")");

            // Riflesso uova: se veniva da un contenitore, segna la chiave come
            // trovata. Lo snapshot CityWorldSync la porta ad Android e il
            // restore Android→Unity evita che l'uovo ricompaia nello stesso
            // cassetto dopo una rigenerazione del chunk.
            City.Interior.ContainerEgg.MarkFound(egg);

            // Uovo del budget: segna il trofeo come trovato nello snapshot,
            // cosi' Android se lo ricorda e non lo fa rinascere.
            City.Economy.BudgetEggWatcher.MarkCaptured(egg);

            // GIORNO 2 - riflesso uova: conta le uova indoor (cassetto o
            // player dentro un edificio) vs outdoor (chunk). La telemetria
            // lo riporta nel beacon [AR] come uova=I<indoor>/O<outdoor>.
            bool eggIndoor = !string.IsNullOrEmpty(egg.containerEggKey) ||
                (City.Interior.InteriorManager.Instance != null &&
                 City.Interior.InteriorManager.Instance.IsInside);
            City.Diagnostics.SessionTelemetry.EggCollected(eggIndoor);

            // eco-sistema Huntix: l'uovo va anche nell'inventario uova generale
            // (collezione/evoluzione) lato Android, non solo come monete City.
            SendEggToHuntix(egg);
        }

        /// <summary>Invia l'uovo catturato nell'inventario Huntix (Android e
        /// browser: stesso evento, stesso payload, un solo universo).
        /// Payload: rarita' (5 livelli: common..legendary), gems (premio
        /// premium della caccia), power/xp derivati, e POSIZIONE del ritrovamento
        /// (lat/lng + luogo testuale) per il futuro "DOVE HO TROVATO L'UOVO".</summary>
        private void SendEggToHuntix(EggController egg)
        {
#if (UNITY_ANDROID || UNITY_WEBGL) && !UNITY_EDITOR
            string rarityId;
            switch (egg.rarity)
            {
                case City.Economy.EggController.Rarity.Common: rarityId = "common"; break;
                case City.Economy.EggController.Rarity.Uncommon: rarityId = "uncommon"; break;
                case City.Economy.EggController.Rarity.Rare: rarityId = "rare"; break;
                case City.Economy.EggController.Rarity.Epic: rarityId = "epic"; break;
                case City.Economy.EggController.Rarity.Legendary: rarityId = "legendary"; break;
                default: rarityId = "common"; break;
            }
            // Il premio gemme della caccia alle uova (scala premium 5 livelli).
            int gems = 0;
            switch (egg.rarity)
            {
                case City.Economy.EggController.Rarity.Common: gems = 1; break;
                case City.Economy.EggController.Rarity.Uncommon: gems = 3; break;
                case City.Economy.EggController.Rarity.Rare: gems = 8; break;
                case City.Economy.EggController.Rarity.Epic: gems = 20; break;
                case City.Economy.EggController.Rarity.Legendary: gems = 50; break;
            }
            // power/xp derivati dalla rarita' e dal valore dell'uovo
            int power = Mathf.Max(1, egg.value * 3);
            int xp = Mathf.Max(10, egg.value * 6);
            // Posizione del ritrovamento: coordinate reali + luogo (per il profilo).
            string lat = "0", lng = "0";
            string place = string.IsNullOrEmpty(egg.placeHint) ? egg.eggType.ToString() : egg.placeHint;
            if (City.OSM.WorldOrigin.Initialized)
            {
                var g = City.OSM.WorldOrigin.ToGeo(egg.transform.position);
                lat = g.lat.ToString("F6", System.Globalization.CultureInfo.InvariantCulture);
                lng = g.lng.ToString("F6", System.Globalization.CultureInfo.InvariantCulture);
            }
            // Id stabile: per le uova budget e' quello generato allo spawn e
            // salvato nello snapshot; per le altre resta il comportamento
            // precedente (timestamp). Consente l'idempotenza lato Android.
            bool isBudget = egg.eggType == City.Economy.EggController.EggType.Budget;
            string eggId = string.IsNullOrEmpty(egg.containerEggKey)
                ? "city_" + System.DateTimeOffset.UtcNow.ToUnixTimeMilliseconds()
                    .ToString(System.Globalization.CultureInfo.InvariantCulture)
                : egg.containerEggKey;
            string fantasyName = isBudget ? "Uovo del budget" : "Uovo di MiAcittà";
            long tsMt = System.DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
            string json = "{\"eggId\":\"" + JsonEscape(eggId) +
                "\",\"kind\":\"" + (isBudget ? "budget" : "city") +
                "\",\"rarityId\":\"" + rarityId +
                "\",\"fantasyName\":\"" + fantasyName +
                "\",\"power\":" + power + ",\"xpReward\":" + xp +
                ",\"gems\":" + gems + ",\"tsMt\":" + tsMt +
                ",\"lat\":\"" + lat + "\",\"lng\":\"" + lng + "\",\"place\":\"" + JsonEscape(place) + "\"}";
            try { Huntix.Bridge.UnityBridge.SendMessageToAndroid("EggCapturedInCity", json); }
            catch (System.Exception e) { UnityEngine.Debug.LogWarning("EggCapturedInCity failed: " + e.Message); }
#endif
        }

        /// <summary>Escape minimo per i campi testuali del payload uova: il nome
        /// dell'edificio OSM puo' contenere virgolette e il place contiene "→".</summary>
        private static string JsonEscape(string s)
        {
            if (string.IsNullOrEmpty(s)) return "";
            return s.Replace("\\", "\\\\").Replace("\"", "\\\"");
        }

        // ── NPC missione: focus ──────────────────────────────────

        public void OnMissionNPCFocusChanged(NPCMission mission, bool isFocused)
        {
            if (isFocused && mission != null)
            {
                currentMissionNPC = mission;
                string label = "";
                if (mission.state == NPCMission.MissionState.Available)
                    label = "MISSIONE";
                else if (mission.state == NPCMission.MissionState.Active)
                    label = mission.description + " (" + mission.currentCount + "/" + mission.targetCount + ")";
                else
                    label = "COMPLETATA";
                if (ui != null) ui.ShowInteract(label);
            }
            else if (!isFocused && currentMissionNPC == mission)
            {
                currentMissionNPC = null;
                RefreshInteractLabel();
            }
        }

        // ── Veicolo: fuoco / focus ────────────────────────────────

        public void OnVehicleFocusChanged(VehicleInteract vi)
        {
            if (vi != null && vi.IsFocused)
            {
                currentVehicleFocus = vi;
                // l'etichetta la calcola VehicleInteract (gestisce anche
                // "venduta ad altro giocatore" e vendita)
                if (ui == null) return;
                if (vi.IsOwned() || vi.OwnedByOther)
                    ui.ShowInteract(vi.label);
                else
                    // auto non di proprieta': niente scritta automatica
                    // sull'avvicinamento; l'offerta parte SOLO dal tap
                    ui.HideInteract();
            }
            else if (vi == null || currentVehicleFocus == vi)
            {
                currentVehicleFocus = null;
                RefreshInteractLabel();
            }
        }

        // ── Veicolo: entrare / uscire ─────────────────────────────

        /// <summary>
        /// Tap diretto sulla macchina (raycast di TouchInputHandler): se e'
        /// tua e sei abbastanza vicino ci entri; se e' altrui/vetrina e sei
        /// gia' in concessionaria si apre il negozio, altrimenti si offrono
        /// le indicazioni per comprarla.
        /// </summary>
        public void OnVehicleTapped(VehicleInteract vi)
        {
            if (vi == null) return;
            if (IsDriving) return;
            if (vi.data == null)
            {
                if (ui != null) ui.ShowToast("Veicolo non disponibile al momento");
                return;
            }

            if (vi.IsOwned())
            {
                if (player == null) return;
                Vector3 pa = player.transform.position;
                Vector3 va = vi.transform.position;
                pa.y = 0f; va.y = 0f;
                if ((pa - va).sqrMagnitude > 6f * 6f)
                {
                    if (ui != null) ui.ShowToast("Avvicinati all'auto per entrarci");
                    return;
                }
                EnterVehicle(vi.controller);
                return;
            }

            // auto altrui o in vetrina: gia' in concessionaria? apri il negozio
            if (currentPoiZone != null &&
                currentPoiZone.kind == VehiclePoiZone.PoiKind.Dealer)
            {
                currentPoiZone.Interact();
                return;
            }
            OfferNearest("dealer", "CONCESSIONARIA",
                "Puoi comprare le auto solo in concessionaria");
        }

        /// <summary>
        /// Toast + offerta di navigazione verso il POI piu' vicino del tipo
        /// dato (concessionaria per l'acquisto, officina per le panne).
        /// Dopo il SI' chiede COME raggiungerla (freccetta o teletrasporto).
        /// </summary>
        private void OfferNearest(string kind, string label, string reason)
        {
            if (ui != null) ui.ShowToast(reason);
            if (player == null)
                return;
            GeoCoord g = WorldOrigin.ToGeo(player.transform.position);
            var p = VehiclePoiRegistry.Nearest(kind, g.lat, g.lng);
            if (p == null)
                return;
            Vector3 w = WorldOrigin.ToWorld(p.lat, p.lng);
            float dist = Vector3.Distance(w, player.transform.position);
            string poiName = string.IsNullOrEmpty(p.name) ? label : p.name;
            OfferDialog.Offer(label,
                reason + ".\n" + label + " piu' vicina a " +
                    CompassUI.FormatDist(dist) +
                    "\nVuoi le indicazioni?",
                () =>
                {
                    // seconda domanda: come arrivarci? (si chiude subito)
                    OfferDialog.OfferTravel(poiName,
                        "Come vuoi raggiungere " + poiName + "?",
                        () => NavigateToPoi(poiName, kind, p.lat, p.lng),
                        () => TeleportToPoi(p.lat, p.lng));
                },
                null);
        }

        /// <summary>Navigazione: la freccetta rossa punta al POI.</summary>
        private void NavigateToPoi(string name, string kind,
            double lat, double lng)
        {
            NavigationState.Set(name, kind, lat, lng);
            if (ui != null)
                ui.ShowToast("Indicazioni impostate: " + name);
        }

        /// <summary>Snap alla superficie del terreno usando raycast (preferito)
/// o fallback DEM. Evita che il player finisca sotto la strada o nel terreno.
///
/// Delegato a CityChunkedWorld.TryGroundColumn: UNA sola implementazione per
/// spawn, uscita dal veicolo e teletrasporto. Il vecchio codice qui dentro
/// prendeva il collider PIU' ALTO della colonna (`if (hit.y &gt; bestY)`),
/// sbagliato in ogni caso masilenziosamente corretto finche' il mondo era
/// piatto; col DEM metteva il player sul tetto dell'edificio piu' alto.
/// </summary>
        private Vector3 SnapToGroundForTeleport(Vector3 pos)
        {
            Vector3 snapped;
            string colName;
            if (CityChunkedWorld.TryGroundColumn(pos, player != null
                    ? player.transform : null, 1.2f, 400f, out snapped, out colName))
            {
                OsmDiag.Log("[Game][SnapTp] superficie -> y=" +
                    snapped.y.ToString("F2", System.Globalization.CultureInfo.InvariantCulture) +
                    " (collider " + colName + ")");
                return snapped;
            }
            // fallback: DEM
            float dem = TileElevation.HeightAtWorld(pos);
            if (dem > 0f)
            {
                pos.y = dem + 1.2f;
                OsmDiag.Log("[Game][SnapTp] DEM fallback -> y=" + pos.y.ToString("F2"));
                return pos;
            }
            // ulteriore fallback: 1.2m (SpawnBridge)
            pos.y = 1.2f;
            return pos;
        }

        /// <summary>Teletrasporto immediato sul POI (con fade nero).</summary>
        private void TeleportToPoi(double lat, double lng)
        {
            if (player == null)
                return;
            Vector3 pos = WorldOrigin.ToWorld(lat, lng);
            // Snap alla superficie del terreno: raycast prima, fallback DEM.
            // Senza questo il player verrebbe piazzato a y=1.2 (SpawnBridge)
            // se il DEM non e' caricato, ma il terreno fisico e' gia' a quota
            // DEM -> player incastrato sotto la strada.
            pos = SnapToGroundForTeleport(pos);
            Quaternion rot = Quaternion.identity;
            if (Camera.main != null)
                rot = Quaternion.Euler(0f, Camera.main.transform.eulerAngles.y, 0f);
            NavigationState.Clear();
            TeleportPlayer(pos, rot);
            if (ui != null)
                ui.ShowToast("Sei arrivato!");
        }

        /// <summary>
        /// Teletrasporto verso una destinazione trovata dalla ricerca (o scelta
        /// nella mappa espansa). A differenza del vecchio TeleportToPoi qui
        /// reinizializziamo l'origine del mondo SUL POI prima di calcolare la
        /// posizione: il World Streaming prefetcha il settore, mette il ponte
        /// di sicurezza sotto il player e poi lo snapiamo con TryGroundColumn.
        /// Nessun proxy altimetrico, nessun tetto degli edifici.
        /// </summary>
        public void TeleportToSearchedPoi(string name, string kind,
            double lat, double lng)
        {
            if (player == null) return;
            var cw = City.OSM.CityChunkedWorld.Instance;
            if (cw != null) cw.Teleport(lat, lng);
            Vector3 pos = City.OSM.WorldOrigin.ToWorld(lat, lng);
            pos = SnapToGroundForTeleport(pos);
            Quaternion rot = Quaternion.identity;
            if (Camera.main != null)
                rot = Quaternion.Euler(0f, Camera.main.transform.eulerAngles.y, 0f);
            NavigationState.Clear();
            TeleportPlayer(pos, rot);

            string label = string.IsNullOrEmpty(name) ? kind : name;
            // Snapshot della ricerca: nessun formato nuovo, solo una preferenza
            // e un log sul ponte Android (Mandato: bridge bidirezionale).
            try
            {
                PlayerPrefs.SetString("huntix_last_searched_destination",
                    label + "|" + kind + "|" +
                    lat.ToString("F6", System.Globalization.CultureInfo.InvariantCulture) +
                    "|" + lng.ToString("F6", System.Globalization.CultureInfo.InvariantCulture));
                PlayerPrefs.Save();
                Huntix.Bridge.UnityBridge.LogToAndroid("Ricerca",
                    "Destinazione raggiunta: " + label + " (" + kind + ")");
            }
            catch (System.Exception e)
            {
                OsmDiag.Log("[Game][Search] snapshot: " + e.Message);
            }
            if (ui != null) ui.ShowToast("Sei arrivato a " + label + "!");

            // Riflesso della caccia alle uova: solo la PRIMA visita a questa
            // destinazione da ricerca genera l'indizio, senza duplicati.
            string eggKey = "huntix_search_egg_" +
                System.Math.Abs((label + kind).GetHashCode()).ToString();
            if (PlayerPrefs.GetInt(eggKey, 0) == 0)
            {
                PlayerPrefs.SetInt(eggKey, 1);
                PlayerPrefs.Save();
                // TeleportPlayer passa da un fade: l'uovo va piazzato DOPO lo
                // spostamento, non vicino al punto di partenza.
                StartCoroutine(SettleAfterSearchTeleport(label, kind));
            }
        }

        /// <summary>Dopo il fade il settore-streaming ha caricato i chunk: ri-
        /// aggancia il player alla superficie reale (TryGroundColumn esclude
        /// gli edifici) e solo allora piazza l'uovo. </summary>
        private System.Collections.IEnumerator SettleAfterSearchTeleport(
            string label, string kind)
        {
            yield return new WaitForSeconds(1.2f);
            if (player != null)
            {
                Vector3 settled = SnapToGroundForTeleport(player.transform.position);
                var cc = player.GetComponent<CharacterController>();
                if (cc != null) cc.enabled = false;
                player.transform.position = settled;
                if (cc != null) cc.enabled = true;
                player.Stop();
            }
            GrantAuditEgg("ricerca->" + kind + "->" + label,
                "Uovo della ricerca: " + label, label);
        }

        public void EnterVehicle(VehicleController vc)
        {
            if (vc == null || IsDriving || transitionBusy) return;
            if (player == null) return;

            // panne da chilometraggio (senza danni): si va in officina
            if (!vc.CanStart() && vc.Damage == VehicleDamage.None)
            {
                if (vc.IsOutOfFuel)
                {
                    if (ui != null)
                        ui.ShowToast("Serbatoio vuoto! Fai benzina al distributore.");
                    OfferNearest("fuel", "DISTRIBUTORE",
                        "Serbatoio vuoto: fai benzina al distributore");
                    return;
                }
                OfferNearest("repair", "OFFICINA",
                    "Motore in panne! Ripara l'auto in officina");
                return;
            }

            // in fiamme: prima i vigili del fuoco, poi il carro attrezzi
            if (vc.Damage == VehicleDamage.Fire)
            {
                RescueDirector.Ensure().OfferFireThenTow(vc);
                return;
            }

            // incidentata: non parte proprio, serve il carro attrezzi
            if (vc.Damage == VehicleDamage.Wrecked)
            {
                RescueDirector.Ensure().OfferTow(vc);
                return;
            }

            // gomma a terra: scegli fra carro attrezzi e guida zoppicante
            if (vc.Damage == VehicleDamage.Flat)
            {
                RescueDirector.Ensure().OfferFlatChoice(vc,
                    () => StartEnterVehicle(vc));
                return;
            }

            StartEnterVehicle(vc);
        }

        /// <summary>Entrata scenografica: nero, montaggio, via.</summary>
        public void StartEnterVehicle(VehicleController vc)
        {
            if (vc == null || IsDriving || transitionBusy) return;
            if (player == null) return;
            // Uscire dalla zona POI aperta se il player sale in auto dentro
            // concessionaria/officina/garage: col collider spento in guida
            // OnTriggerExit non scatta e focus+camera indoor resterebbero
            // bloccati (prompt e camera stretta ovunque dopo l'uscita).
            City.Vehicle.VehiclePoiZone.ReleaseFocusedZone();
            // Salire in auto mentre si è dentro un interno in-place: esci
            // subito dall'edificio (no-op se non si è dentro) per non restare
            // con la camera indoor forzata + giocatore in stato "dentro".
            if (City.Interior.InteriorManager.Instance != null)
                City.Interior.InteriorManager.Instance.ExitInterior();
            StartCoroutine(EnterRoutine(vc));
        }

        private IEnumerator StartVehicleBob(VehicleController vc, float duration)
        {
            if (vc == null) yield break;
            var t = vc.transform;
            var originalRot = t.localRotation;
            float elapsed = 0f;
            const float ampDeg = 1.8f;
            const float freq = 6f;
            while (elapsed < duration)
            {
                elapsed += Time.deltaTime;
                float pitch = Mathf.Sin(elapsed * freq) * ampDeg;
                t.localRotation = originalRot * Quaternion.Euler(pitch, 0f, 0f);
                yield return null;
            }
            t.localRotation = originalRot;
        }

        private IEnumerator EnterRoutine(VehicleController vc)
        {
            transitionBusy = true;
            var fader = this.fader;
            try
            {
                if (fader != null)
                {
                    fader.gameObject.SetActive(true);
                    fader.FadeToBlack(null);
                    var bob = StartCoroutine(StartVehicleBob(vc, fader.duration));
                    yield return new WaitForSeconds(fader.duration);
                    StopCoroutine(bob);
                }

                // Profilo di guida: il personaggio resta VISIBILE e sale dove
                // il mezzo lo prevede (dentro auto/pullman, sopra due ruote).
                // Il CharacterController resta spento: la posizione è fissata
                // al veicolo e la guida continua a usare il Rigidbody di vc.
                VehicleMountKind mountKind = VehicleMountProfile.KindOf(vc.data);
                string vehicleType = vc.data != null ? vc.data.vehicleName : "veicolo";
                float camDistance, camHeight, camPitch;
                VehicleMountProfile.CameraProfile(mountKind, vehicleType,
                    out camDistance, out camHeight, out camPitch);

                CharacterController cc =
                    player.GetComponent<CharacterController>();
                if (cc != null) cc.enabled = false;
                using (City.Diagnostics.PerfProbe.Measure("mount"))
                {
                    // Era nascosto in guida nel vecchio comportamento: ora il
                    // modello deve essere visibile dentro/sopra il mezzo.
                    player.gameObject.SetActive(true);
                    player.transform.SetParent(vc.transform, false);
                    player.transform.localPosition =
                        VehicleMountProfile.DriverLocalPosition(vc);
                    // azzera lo yaw residuo della camminata: prima la camera di
                    // guida inseguiva questo angolo e se eri entrato di lato la
                    // vista restava perpendicolare all'auto
                    player.transform.localRotation = Quaternion.identity;
                }

                // riallinea subito la camera dietro al veicolo, guardando
                // nel suo stesso verso: dopo il fade sei gia' in guida
                if (rig != null) rig.SetYaw(vc.transform.rotation);

                vc.StartDriving();

                // se l'auto era stata ritrovata abbandonata, rientrare
                // chiude la pratica di recupero sul server
                var enteredVi = vc.GetComponentInChildren<VehicleInteract>();
                if (enteredVi != null && VehicleOwnershipApi.Instance != null)
                    VehicleOwnershipApi.Instance.ClearAbandonedIfFound(
                        enteredVi.vehicleCode);

                if (rig != null) rig.SetDrivingMode(true, camDistance, camHeight, camPitch);

                CurrentVehicle = vc;
                IsDriving = true;

                try
                {
                    City.Diagnostics.SessionTelemetry.Instance?.Driving(true,
                        vehicleType,
                        enteredVi != null ? enteredVi.vehicleCode : "");
                    // Ponte bidirezionale + telemetria del posto a bordo.
                    VehicleMountProfile.Notify(vc, mountKind,
                        enteredVi != null ? enteredVi.vehicleCode : "");
                    // Riflesso uova: dentro e sopra sono due scoperte distinte.
                    OnVehicleMounted(mountKind, vehicleType);
                }
                catch (System.Exception e)
                {
                    OsmDiag.Log("[Game] VehicleMount notify/uovo FALLITO: " + e.Message);
                }

                if (ui != null)
                {
                    ui.HideInteract();
                    ui.ShowDrivingUI(true);
                }

                if (fader != null)
                {
                    fader.FadeFromBlack(null);
                    if (vc != null)
                    {
                        var bob = StartCoroutine(StartVehicleBob(vc, fader.duration));
                        yield return new WaitForSeconds(fader.duration);
                        StopCoroutine(bob);
                    }
                    fader.gameObject.SetActive(false);
                }
                Debug.Log("[Game] Entrato nel veicolo: " + (vc.data != null ? vc.data.vehicleName : vc.name));
            }
            finally
            {
                transitionBusy = false;
            }
        }

        public void ExitVehicle()
        {
            if (!IsDriving || CurrentVehicle == null) return;
            if (player == null) return;
            if (transitionBusy) return;
            StartCoroutine(ExitRoutine());
        }

        private IEnumerator ExitRoutine()
        {
            transitionBusy = true;
            var fader = this.fader;
            try
            {
                if (fader != null)
                {
                    fader.gameObject.SetActive(true);
                    fader.FadeToBlack(null);
                }
                if (fader != null)
                {
                    var bob = StartCoroutine(StartVehicleBob(CurrentVehicle, fader.duration));
                    yield return new WaitForSeconds(fader.duration);
                    StopCoroutine(bob);
                }
                var vc = CurrentVehicle;
                vc.StopDriving();
                vc.SetInput(0f, 0f, false);

                player.transform.SetParent(null, false);
                player.gameObject.SetActive(true);

                Vector3 exitPos = vc.transform.position
                    + vc.transform.right * 2f
                    + Vector3.up * 0.1f;

                // Snap al terreno reale: il vehicle potrebbe essere su
                // collider a y~0 (SpawnBridge) o su terreno costiero piatto.
                // Senza snap il player finisce a y~0.1 e GroundProbeAndRescue
                // ci mette 2 s a correggere (o non lo corregge affatto se
                // il player e' sopra il ponte di sicurezza, non sotto).
                exitPos = SnapToGround(exitPos);

                CharacterController cc =
                    player.GetComponent<CharacterController>();
                if (cc != null) cc.enabled = false;
                player.transform.position = exitPos;
                // il giocatore esce SEMPRE in piedi sulla strada: prende solo
                // la direzione (yaw) del veicolo, non il suo rollio/pitch che
                // dopo un urto potrebbero essere inclinati o ribaltati.
                player.transform.rotation =
                    Quaternion.Euler(0f, vc.transform.eulerAngles.y, 0f);
                if (cc != null) cc.enabled = true;
                // Azzera input/velocita' residue: senza questo il player
                // esce dall'auto e "scappa" per qualche frame nella vecchia
                // direzione di camminata (moveInput mai resettato in guida).
                player.Stop();

                if (rig != null) rig.SetDrivingMode(false);

                // se il veicolo e' del giocatore, registra il parcheggio
                // sul server: resta dove lo ha lasciato (anche per gli altri)
                var exitedVi = vc.GetComponentInChildren<VehicleInteract>();
                string vcode = exitedVi != null ? exitedVi.vehicleCode : null;
                Vector3 vpos = vc.transform.position;
                float vheading = vc.transform.eulerAngles.y;

                IsDriving = false;
                CurrentVehicle = null;

                // telemetria AR: fine guida (dopo le coordinate parcheggio)
                try
                {
                    City.Diagnostics.SessionTelemetry.Instance?.Driving(false,
                        vc.data != null ? vc.data.vehicleName : "auto", vcode);
                }
                catch (System.Exception) {}

                if (!string.IsNullOrEmpty(vcode) &&
                    (Inventory.Has("vehicle_" + vcode) ||
                     VehicleOwnershipApi.IsOwnedSafe(vcode)))
                {
                    GeoCoord g = WorldOrigin.ToGeo(vpos);
                    VehicleOwnershipApi.Ensure().Park(
                        vcode, g.lat, g.lng, vheading, null);
                }

                if (ui != null)
                {
                    ui.ShowDrivingUI(false);
                    ui.HideInteract();
                }

                if (fader != null)
                {
                    fader.FadeFromBlack(null);
                    if (vc != null)
                    {
                        var bob = StartCoroutine(StartVehicleBob(vc, fader.duration));
                        yield return new WaitForSeconds(fader.duration);
                        StopCoroutine(bob);
                    }
                    fader.gameObject.SetActive(false);
                }
                Debug.Log("[Game] Uscito dal veicolo");
            }
            finally
            {
                transitionBusy = false;
            }
        }

        /// <summary>Chiamato quando l'auto in guida prende fuoco: fa scendere
        /// il giocatore di corsa e offre i vigili del fuoco.</summary>
        public void OnVehicleCaughtFire(VehicleController vc)
        {
            if (vc == null) return;
            StartCoroutine(FireExitRoutine(vc));
        }

        private IEnumerator FireExitRoutine(VehicleController vc)
        {
            yield return new WaitForSeconds(1.2f);
            if (IsDriving && CurrentVehicle == vc && !transitionBusy)
                ExitVehicle();
            yield return new WaitForSeconds(0.4f);
            if (vc != null && vc.Damage == VehicleDamage.Fire)
                RescueDirector.Ensure().OfferFireThenTow(vc);
        }

        // ── Teleport ──────────────────────────────────────────────

        public void TeleportPlayer(Vector3 pos, Quaternion rot)
        {
            Vector3 src = player != null ? player.transform.position : Vector3.zero;
            AppDiag.Log("Game", "TELEPORT -> " + Huntix.Diagnostics.AppDiag.F(pos) +
                " da " + Huntix.Diagnostics.AppDiag.F(src) +
                " inInterior=" + IsInInterior +
                " inPocket=" + City.Interior.Victorian.VictorianGrandInterior.IsInsidePocket);
            OsmDiag.Log("[Audit] Teleport invio (" +
                src.x.ToString("F1") + "," + src.z.ToString("F1") + ") y=" +
                src.y.ToString("F2") + " -> (" +
                pos.x.ToString("F1") + "," + pos.z.ToString("F1") + ") y=" +
                pos.y.ToString("F2") + " dem=" +
                TileElevation.HeightAtWorld(pos).ToString("F2"));
            try
            {
                City.Diagnostics.SessionTelemetry.Instance?.Mark(
                    "TELEPORT -> ({0:F0},{1:F0})", pos.x, pos.z);
            }
            catch (System.Exception) {}
            if (fader == null)
            {
                SetPlayerPosition(pos, rot);
                return;
            }
            StartCoroutine(DoTeleport(pos, rot));
        }

        private IEnumerator DoTeleport(Vector3 pos, Quaternion rot)
        {
            if (player != null) player.Stop();
            fader.gameObject.SetActive(true);
            fader.FadeToBlack(null);
            yield return new WaitForSeconds(fader.duration);
            SetPlayerPosition(pos, rot);
            fader.FadeFromBlack(null);
            yield return new WaitForSeconds(fader.duration);
            fader.gameObject.SetActive(false);
        }

        private void SetPlayerPosition(Vector3 pos, Quaternion rot)
        {
            if (player == null) return;
            CharacterController cc = player.GetComponent<CharacterController>();
            if (cc != null) cc.enabled = false;
            player.transform.position = pos;
            player.transform.rotation = rot;
            if (cc != null) cc.enabled = true;
            player.Stop();
            if (rig != null) rig.SetYaw(rot);
            OsmDiag.Log("[Audit] Teleport applicato (" +
                player.transform.position.x.ToString("F1") + "," +
                player.transform.position.z.ToString("F1") + ") y=" +
                player.transform.position.y.ToString("F2") + " dem=" +
                TileElevation.HeightAtWorld(player.transform.position).ToString("F2"));
        }

        /// <summary>Piazza la posizione sulla superficie del terreno reale
        /// (escludendo SpawnBridge e il collider del player) tramite
        /// RaycastAll dal alto. Se non trova nulla usa la quota DEM come
        /// fallback. Serve per evitare che il player finisca a y~0 sul ponte
        /// di sicurezza dopo l'uscita da un veicolo.</summary>
        private Vector3 SnapToGround(Vector3 pos)
        {
            Vector3 snapped;
            string colName;
            if (CityChunkedWorld.TryGroundColumn(pos, player != null
                    ? player.transform : null, 1.0f, 400f, out snapped, out colName))
            {
                OsmDiag.Log("[Game][Snap] superficie -> y=" +
                    snapped.y.ToString("F2", System.Globalization.CultureInfo.InvariantCulture) +
                    " (collider " + colName + ")");
                return snapped;
            }
            // fallback: DEM
            float dem = TileElevation.HeightAtWorld(pos);
            if (dem > 0f)
            {
                pos.y = dem + 1.0f;
                OsmDiag.Log("[Game][Snap] DEM fallback -> y=" + pos.y.ToString("F2"));
                return pos;
            }
            // ulteriore fallback: mantieni 1.2m (SpawnBridge)
            pos.y = 1.2f;
            OsmDiag.Log("[Game][Snap] NESSUN RAYCAST/DEM -> y=1.2 implicito (player a " +
                pos.x.ToString("F1") + "," + pos.z.ToString("F1") + ")");
            return pos;
        }
    }
}
