using System.Collections;
using System.Globalization;
using UnityEngine;
using City.UI;
using City.World;
using Huntix.Bridge;
using Huntix.Diagnostics;

namespace City.Interior
{
    [RequireComponent(typeof(Collider))]
    public class BuildingEntrance : MonoBehaviour
    {
        public string buildingName = "Edificio";
        public string buildingType = "house";
        public float buildingWidth = 8f;
        public float buildingDepth = 8f;
        public float buildingHeight = 8f;
        public int floorCount = 1;
        public Shop shop;

        /// <summary>Id OSM dell'edificio reale associato. Zero per gli ingressi
        /// storici: solo gli id presenti in VisitInteriorRegistry diventano
        /// case visitabili, tutti gli altri conservano il flusso attuale.</summary>
        public long osmId;

        /// <summary>Zona POI veicolo associata (concessionaria/officina/garage):
        /// passata all'interno per il bancone che apre i menu veicolo.</summary>
        public City.Vehicle.VehiclePoiZone poiZone;

        /// <summary>True se l'edificio è costruito IN-PLACE (guscio reale con
        /// porta e finestre): si entra/esce attraversando fisicamente la porta,
        /// senza tooltip/tap/teletrasporto.</summary>
        public bool inPlace;

        /// <summary>Ingresso naturale: camminando sulla soglia si entra senza
        /// pulsanti, menu o riquadri. Usato per le abitazioni; i negozi
        /// conservano il flusso a tap esistente.</summary>
        public bool naturalEntry;

        /// <summary>Porta frontale del prefab (case con guscio dedicato): il
        /// giocatore varca la soglia e continua a camminare dentro, senza fade
        /// e senza che un controllo geometrico lo richiami quando è di lato.
        /// Il teleporto resta solo il passaggio tecnico verso la tasca,
        /// eseguito nell'istante esatto in cui si attraversa la porta.</summary>
        public bool seamlessDoor;

        /// <summary>Via d'accesso. MainDoor è l'unica attiva oggi; le altre
        /// categorie sono predisposte per finestre/garage/grondaie/furtività
        /// future senza riscrivere il sistema.</summary>
        public HouseAccess.EntryKind entryKind = HouseAccess.EntryKind.MainDoor;

        /// <summary>Casa già assegnata a un altro proprietario: visitabile se
        /// accessibile, mai proposta come acquistabile.</summary>
        public bool reservedByOther;

        /// <summary>Riservato a future restrizioni di accesso. Oggi nessuna
        /// casa è restritta: tutte le abitazioni accessibili sono visitabili.</summary>
        public bool restrictedAccess;

        /// <summary>Istante dell'ultimo ingresso naturale: evita che il trigger
        /// della porta appena varcata ridia "uscita" durante il fade.</summary>
        private float _naturalEntryAt = -100f;
        private bool _naturalExitHandled;

        /// <summary>Istante dell'ultima uscita: il teleporto di uscita lascia
        /// il player a 1,6 m fuori dalla porta, dentro il margine del fallback
        /// geometrico. Senza questa grazia rientrerebbe subito dopo il fade.</summary>
        private float _naturalExitAt = -100f;

        /// <summary>Finestra di grazia dopo l'ingresso. Il teleporto di ingresso
        /// lascia il giocatore dentro i trigger d'uscita (quello dell'interno e
        /// soprattutto quello della tasca vittoriana: entryLocal z=5,15 contro
        /// exit trigger z=5,85±0,4). Senza questa guardia l'uscita scattava
        /// 48 ms dopo l'entrata (log 12:32:45.209 → 12:32:45.257).</summary>
        public const float NaturalEntryGraceS = 2f;

        /// <summary>True finché un'uscita automatica va ignorata dopo l'ingresso
        /// naturale. Usata sia da ExitTrigger sia da VictorianExit.</summary>
        public bool NaturalEntryGraceActive =>
            Time.time - _naturalEntryAt < NaturalEntryGraceS;

        /// <summary>True finché un rientro automatico va ignorato dopo l'uscita.
        /// Usato dal trigger e dal fallback geometrico.</summary>
        public bool NaturalExitGraceActive =>
            Time.time - _naturalExitAt < NaturalEntryGraceS;

        public void MarkNaturalEntryTime()
        {
            _naturalEntryAt = Time.time;
            _naturalExitHandled = false;
            AppDiag.House("GRACIA_INGRESSO attiva per " + AppDiag.F2(NaturalEntryGraceS) +
                "s (" + buildingName + ")");
        }

        public void MarkNaturalExitTime()
        {
            _naturalExitAt = Time.time;
            AppDiag.House("GRACIA_USCITA attiva per " + AppDiag.F2(NaturalEntryGraceS) +
                "s (" + buildingName + ")");
        }

        /// <summary>True mentre la coroutine di ingresso è in volo: evita che
        /// trigger e fallback geometrico avviino due fade sullo stesso fader.</summary>
        public bool IsEntryInProgress => _enteringPrefab;

        /// <summary>Prossimità alla fascia d'ingresso, usata come fallback
        /// quando OnTriggerEnter non scatta (player già dentro il volume al
        /// momento in cui il collider viene creato, CC disabilitato, ecc.).
        /// Si misura nello SPAZIO LOCALE del trigger, già ruotato verso la
        /// facciata giusta: nessun quad/segnaposto e nessun prompt.</summary>
        public bool IsNearNaturalApproach(Vector3 worldPos, float marginMeters)
        {
            if (!naturalEntry || !HouseAccess.IsResidential(this)) return false;
            var col = GetComponent<BoxCollider>();
            if (col == null || !col.enabled) return false;
            Vector3 s = transform.lossyScale;
            Vector3 local = transform.InverseTransformPoint(worldPos);
            Vector3 half = col.size * 0.5f;
            float sx = Mathf.Max(Mathf.Abs(s.x), 1e-3f);
            float sy = Mathf.Max(Mathf.Abs(s.y), 1e-3f);
            float sz = Mathf.Max(Mathf.Abs(s.z), 1e-3f);
            float mx = marginMeters / sx;
            float my = marginMeters / sy;
            float mz = marginMeters / sz;
            return Mathf.Abs(local.x) <= half.x + mx &&
                   Mathf.Abs(local.y) <= half.y + my &&
                   Mathf.Abs(local.z) <= half.z + mz;
        }

        /// <summary>Per gli ingresso in-place: true per il trigger TUTTO DENTRO
        /// (che marchia il giocatore come "dentro"), false per il trigger TUTTO
        /// FUORI (che lo marchia "fuori" quando riattraversa la porta).</summary>
        public bool isExit;

        private bool focused;
        public bool IsFocused => focused;

        public bool IsShop => buildingType == "shop";

        private bool autoEntryStarted;
        private bool _enteringPrefab;
        private GameObject _doorMark;

        /// <summary>True solo per le case visitabili del registro: il portale
        /// deve essere visibile appena il chunk carica, non solo quando il
        /// lazy dell'interno si attiva vicino al player.</summary>
        public bool forceDoorMarker;

        /// <summary>Crea il segnaposto visivo della porta SOLO quando serve
        /// (chiamato da InteriorGenerator.BuildInteriorNow, entro 30 m dal
        /// player). Prima era un Quad/Renderer creato per ogni edificio della
        /// citta' in fase di build chunk: ~15.700 Renderer in piu'.</summary>
        public void EnsureDoorMarker()
        {
            // Ingresso naturale: niente quad/stipiti luminosi. La porta del
            // prefab (o il varco reale del guscio) è già visibile: un riquadro
            // giallo segnalerebbe artificialmente un ingresso che si usa
            // semplicemente camminandoci attraverso.
            if (naturalEntry) return;
            // REVIEW: non escludere gli edifici in-place: prima il Quad veniva
            // creato per OGNI ingresso da BuildingPlacer.MaybeAddEntrance,
            // anche in-place. Il varco geometrico e il segnaposto coesistono.
            if (_doorMark != null) return;
            var mark = GameObject.CreatePrimitive(PrimitiveType.Quad);
            Object.Destroy(mark.GetComponent<Collider>());
            mark.name = "PortaSegnaposto";
            mark.transform.SetParent(transform, false);
            mark.transform.localPosition = Vector3.zero;
            // Il quad guarda lungo il +Z locale del trigger: BuildingPlacer
            // ruota il trigger verso la porta vera del registro, non verso il
            // facciata presunta del prefab.
            mark.transform.localRotation = Quaternion.identity;
            Vector3 s = transform.lossyScale;
            float w = forceDoorMarker ? 2.9f : 2.3f;
            float h = forceDoorMarker ? 2.5f : 2.1f;
            mark.transform.localScale = new Vector3(
                s.x != 0f ? w / s.x : w,
                s.y != 0f ? h / s.y : h, 1f);
            var mat = forceDoorMarker
                ? City.OSM.BuildingPlacer.DoorMarkMaterial(true)
                : City.OSM.BuildingPlacer.DoorMarkMaterial();
            mark.GetComponent<Renderer>().sharedMaterial = mat;
            _doorMark = mark;
            if (!forceDoorMarker) return;
            // Solo le due case configurate: tre stipiti luminosi rendono
            // l'ingresso riconoscibile anche su una facciata chiara. Nessun
            // collider e nessun Update, costo trascurabile (2 portali).
            DoorFramePart("StipiteSx", -w * 0.5f, 0f, 0.16f, h, 0.18f, s, mat);
            DoorFramePart("StipiteDx", w * 0.5f, 0f, 0.16f, h, 0.18f, s, mat);
            DoorFramePart("Architrave", 0f, h * 0.5f, w + 0.16f, 0.18f, 0.18f, s, mat);
        }

        private void DoorFramePart(string name, float x, float y,
            float worldW, float worldH, float worldD, Vector3 s, Material mat)
        {
            var part = GameObject.CreatePrimitive(PrimitiveType.Cube);
            Object.Destroy(part.GetComponent<Collider>());
            part.name = name;
            part.transform.SetParent(transform, false);
            part.transform.localPosition = new Vector3(
                s.x != 0f ? x / s.x : x,
                s.y != 0f ? y / s.y : y,
                s.z != 0f ? 0.04f / s.z : 0.04f);
            part.transform.localScale = new Vector3(
                s.x != 0f ? worldW / s.x : worldW,
                s.y != 0f ? worldH / s.y : worldH,
                s.z != 0f ? worldD / s.z : worldD);
            part.GetComponent<Renderer>().sharedMaterial = mat;
        }

        private static void LogEntrance(string msg)
        {
            // Categoria [HOUSE_DIAG] richiesta dal Mandato: AppDiag gestisce
            // soppressione del re-forward e invio una sola volta ad Android.
            AppDiag.House(msg);
        }

        private void Awake()
        {
            var rb = gameObject.GetComponent<Rigidbody>();
            if (rb == null)
            {
                rb = gameObject.AddComponent<Rigidbody>();
                rb.isKinematic = true;
                rb.useGravity = false;
            }
            AppDiag.House("AWAKEN name=" + buildingName + " type=" + buildingType +
                " osmId=" + osmId.ToString(System.Globalization.CultureInfo.InvariantCulture) +
                " inPlace=" + inPlace + " natural=" + naturalEntry +
                " isExit=" + isExit + " entryKind=" + entryKind +
                " restricted=" + restrictedAccess + " reserved=" + reservedByOther +
                " path=" + AppDiag.Path(transform) +
                " pos=" + AppDiag.F(transform.position) +
                " [" + AppDiag.Components(gameObject) + "]");
        }

        private void OnTriggerEnter(Collider other)
        {
            if (!other.CompareTag("Player")) return;

            var cwRef = City.OSM.CityChunkedWorld.Instance;
            float doorDist = Vector3.Distance(other.transform.position, transform.position);
            AppDiag.House("TRIGGER_ENTER name=" + buildingName + " osm=" + osmId +
                " isExit=" + isExit + " natural=" + naturalEntry + " inPlace=" + inPlace +
                " player=" + AppDiag.F(other.transform.position) +
                " doorDist=" + AppDiag.F2(doorDist) +
                " spawned=" + (cwRef == null ? "?" : cwRef.PlayerSpawned.ToString()) +
                " entrante=" + _enteringPrefab +
                " trigger=" + AppDiag.Collider(GetComponent<Collider>()) +
                " sovrapposti=" + AppDiag.Overlaps(other.transform.position, 0.6f));

            // Player NON ancora spawnato (gate di avvio: CC spento, in attesa
            // dei primi chunk): ignora i trigger porta. Un edificio puo' coprire
            // l'origine e il suo trigger d'ingresso includere lo spawn, marcando
            // il giocatore come "dentro" una casa prima ancora di muoversi
            // (finto ingresso automatico alla partenza).
            if (cwRef != null && !cwRef.PlayerSpawned)
            {
                AppDiag.House("RIFIUTATO: player non ancora spawnato");
                return;
            }

            var mgr = InteriorManager.Instance;

            // ABITAZIONI: ingresso e uscita naturali. Nessun prompt, nessun tap:
            // varcare la soglia basta. Questo ramo va PRIMA di inPlace: una casa
            // con ingresso naturale non deve mai finire nel percorso "varco
            // fisico" dei gusci, che non prevede il fade della porta prefab.
            if (naturalEntry && HouseAccess.IsResidential(this))
            {
                if (restrictedAccess && mgr != null && !mgr.IsInside)
                {
                    AppDiag.HouseWarn("RIFIUTATO: accesso ristretto");
                    return;
                }
                // Uscita dal fade: il player è ancora vicino alla porta, non
                // deve rientrare da solo un istante dopo aver scelto "esci".
                if (NaturalExitGraceActive)
                {
                    AppDiag.House("RIFIUTATO: grazia uscita attiva");
                    return;
                }
                if (IsEntryInProgress)
                {
                    AppDiag.House("RIFIUTATO: ingresso già in corso");
                    return;
                }
                if (mgr != null && mgr.IsInside)
                {
                    if (!_naturalExitHandled &&
                        Time.time - _naturalEntryAt > NaturalEntryGraceS)
                    {
                        AppDiag.House("USCITA NATURALE via trigger: " + buildingName);
                        _naturalExitHandled = true;
                        mgr.MarkOutside(this);
                    }
                    else
                    {
                        AppDiag.House("RIFIUTATO: già dentro in grazia ingresso (gap=" +
                            AppDiag.F2(Time.time - _naturalEntryAt) + "s)");
                    }
                    return;
                }
                focused = false;
                LogEntrance("soglia raggiunta: ingresso naturale (" + buildingName + ")");
                StartAutoEntry();
                return;
            }

            // Edificio IN-PLACE: il passaggio fisico attraverso la porta è
            // l'ingresso/uscita. Il trigger "entry" (dentro) marca dentro, il
            // trigger "exit" (fuori) marca fuori quando ci si affaccia.
            if (inPlace)
            {
                if (isExit)
                {
                    // Teleport alla soglia con CC riabilitato: si attraversano
                    // entrambi i trigger insieme → falso "uscito" un attimo dopo
                    // l'ingresso. Se il player è ancora chiaramente DENTRO
                    // l'impronta non è uscito davvero (l'uscita vera viene
                    // comunque rilevata dal ticker geometrico oltre il muro).
                    var gen = GetComponentInParent<InteriorGenerator>();
                    if (gen != null && gen.DeepInside(other.transform.position))
                    {
                        AppDiag.House("IN-PLACE uscita ignorata: player ancora DeepInside");
                        return;
                    }
                    AppDiag.House("IN-PLACE MARK_OUTSIDE: " + buildingName);
                    if (mgr != null) mgr.MarkOutside(this);
                }
                else
                {
                    AppDiag.House("IN-PLACE MARK_INSIDE: " + buildingName);
                    if (mgr != null && !mgr.IsInside) mgr.MarkInside(this);
                }
                return;
            }

            if (mgr != null && mgr.IsInside)
            {
                focused = false;
                if (Game.Instance != null)
                    Game.Instance.OnEntranceFocusChanged(this);
                return;
            }
            LogEntrance("OnTriggerEnter: " + buildingName + " (" + buildingType + ")");
            if (autoEntryStarted) return;
            focused = true;
            if (Game.Instance != null)
                Game.Instance.OnEntranceFocusChanged(this);
            ApplyCameraOverride(true);
        }

        private void OnTriggerExit(Collider other)
        {
            if (!other.CompareTag("Player")) return;
            AppDiag.House("TRIGGER_EXIT name=" + buildingName + " inPlace=" + inPlace +
                " natural=" + naturalEntry + " player=" + AppDiag.F(other.transform.position));
            if (inPlace) return; // l'uscita è gestita dal trigger "exit" fuori
            // Ingresso naturale: nessun prompt da spegnere. L'uscita è gestita
            // dall'OnTriggerEnter della stessa porta quando si cammina fuori.
            if (naturalEntry && HouseAccess.IsResidential(this)) return;

            focused = false;
            if (Game.Instance != null)
                Game.Instance.OnEntranceFocusChanged(this);
            ApplyCameraOverride(false);
        }

        public void StartAutoEntry()
        {
            if (inPlace)
            {
                AppDiag.House("START_AUTO_ENTRY RIFIUTATO: inPlace");
                return;
            }
            if (restrictedAccess)
            {
                AppDiag.HouseWarn("START_AUTO_ENTRY RIFIUTATO: restrictedAccess");
                return;
            }
            if (autoEntryStarted || IsEntryInProgress)
            {
                AppDiag.House("START_AUTO_ENTRY RIFIUTATO: già in corso");
                return;
            }
            AppDiag.House("START_AUTO_ENTRY " + buildingName + " osm=" + osmId);
            autoEntryStarted = true;
            Enter();
            autoEntryStarted = false;
        }

        public void Interact()
        {
            if (inPlace)
            {
                LogEntrance("in-place: si entra attraversando la porta, tappare non serve (" + buildingName + ")");
                return;
            }
            if (naturalEntry && HouseAccess.IsResidential(this))
            {
                // Nessun tap per le case: se il giocatore ha raggiunto la porta
                // l'ingresso è già partito dal trigger. Evita doppio fade.
                return;
            }
            if (autoEntryStarted) return;
            Enter();
        }

        private void Enter()
        {
            if (restrictedAccess)
            {
                AppDiag.HouseWarn("ENTER RIFIUTATO: restrictedAccess " + buildingName);
                return;
            }
            if (City.Vehicle.VehiclePoiZone.PlayerInOpenRoomVehicle())
            {
                LogEntrance("ingresso ignorato: dentro zona aperta veicolo (concessionaria/officina/garage, vista 3a persona)");
                return;
            }
            if (inPlace)
            {
                LogEntrance("in-place: si entra attraversando la porta, tappare non serve (" + buildingName + ")");
                return;
            }
            // Edifici PREFAB (Quaternius): interno reale nel mondo, ingresso con
            // fade scenografico (esterno nascosto, player dentro l'impronta).
            var gen = GetComponentInParent<InteriorGenerator>();
            if (gen == null || !gen.IsPrefabExterior)
            {
                LogEntrance("entrata non supportata: edificio senza interno prefab (" + buildingName + ")");
                return;
            }
            AppDiag.House("ENTER avviato: " + buildingName + " osm=" + osmId +
                " prefab=" + (gen != null) + " path=" + AppDiag.Path(transform));
            StartCoroutine(EnterPrefab(gen));
        }

        private IEnumerator EnterPrefab(InteriorGenerator gen)
        {
            // flag anti doppio-ingresso: un doppio tap su "APRI" (o un tap +
            // auto-entry nello stesso frame) avviava due coroutine sullo stesso
            // ScreenFader -> doppio teleport e possibile fade nero bloccato.
            if (_enteringPrefab)
            {
                AppDiag.HouseWarn("ENTER_PREFAB RIFIUTATO: già in corso (doppio ingresso)");
                yield break;
            }
            _enteringPrefab = true;
            try
            {
                Game g = Game.Instance;
                if (g == null || g.player == null)
                {
                    AppDiag.HouseWarn("ENTER_PREFAB RIFIUTATO: Game/player null");
                    yield break;
                }
                var mgr = InteriorManager.Instance;
                if (mgr != null && mgr.IsInside)
                {
                    AppDiag.HouseWarn("ENTER_PREFAB RIFIUTATO: già dentro");
                    yield break;
                }

                // NIENTE fade: il giocatore passa dalla porta e continua a
                // camminare. Il cambio di ambiente avviene nell'istante del
                // varco, senza schermata nera né "svanimento" del personaggio.
                bool builtNow = !gen.InteriorBuilt;
                if (builtNow) gen.BuildInteriorNow();
                AppDiag.House("ENTER_PREFAB buildInterior=" + builtNow +
                    " osm=" + osmId + " root=" + AppDiag.Path(gen.InteriorRoot) +
                    " sorgente=" + AppDiag.InteriorSource(gen.InteriorRoot));
                gen.SetLight(true); // subito, senza attendere il ticker 0,25s
                gen.SetPrefabExteriorVisible(false);
                AppDiag.House("GUSCIO esterno nascosto per " + buildingName);

                // dentro l'impronta, poco oltre la soglia, rivolto verso la stanza.
                // La soglia e' quella del trigger porta (lato giusto del registro).
                Vector3 pos = gen.PrefabEnterWorld;
                Quaternion rot = gen.PrefabEnterRotation;
                AppDiag.House("INGRESSO_SENZA_FADE varco=" + AppDiag.F(transform.position) +
                    " portaFrontale=" + seamlessDoor + " osm=" + osmId +
                    " player=" + AppDiag.F(g.player.transform.position));
                AppDiag.House("TELEPORT_INGRESSO -> " + AppDiag.F(pos) +
                    " da " + AppDiag.F(g.player.transform.position) +
                    " rot=" + AppDiag.F2(rot.eulerAngles.y) + "°");
                InteriorTeleport.Move(pos, rot, g);

                if (mgr != null) mgr.MarkInside(this);
                MarkNaturalEntryTime();
            }
            finally
            {
                _enteringPrefab = false;
            }
        }

        private void ApplyCameraOverride(bool active)
        {
            if (City.Vehicle.VehiclePoiZone.PlayerInOpenRoomVehicle()) return;
            var rig = Game.Instance != null ? Game.Instance.rig : null;
            if (rig == null) return;
            float dist = 6.0f;
            float height = 2.6f;
            float pitch = 20f;
            rig.SetIndoorOverride(active, "building", dist, height, pitch);
        }

        private void OnDisable()
        {
            if (focused) ApplyCameraOverride(false);
        }
    }
}
