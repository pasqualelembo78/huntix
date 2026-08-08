using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using System.Collections.Generic;
using Huntix.Bridge;

namespace Huntix.Indoor
{
    public enum IndoorPhase { ScanRoom, SetupSafe, SetupEggs, Playing, Stats }

    public enum IndoorPlayState { Searching, NearEgg, Throwing, KeyObtained, NearSafe, TicketShown }

    [System.Serializable]
    public class IndoorEggOffset
    {
        public float x;
        public float y;
        public float z;
    }

    /// <summary>Stato sessione indoor ricevuto da Bridge.GetIndoorState().</summary>
    [System.Serializable]
    public class IndoorState
    {
        public string[] players;
        public int eggCount;
        public IndoorEggOffset[] eggOffsets;
        public int[] eggColors;
        public string[] eggShapes;
        public bool[] trapMask;
        public string safeType;
        public string turnMode;
        public string[] riddles;
        public string roomCode;
        public bool isIndoorMp;
        public bool isHost;
        public string currentPlayer;
    }

    [System.Serializable]
    public class IndoorSetupData
    {
        public IndoorEggOffset[] eggOffsets;
        public int[] eggColors;
        public string[] eggShapes;
        public bool[] trapMask;
        public string[] players;
        public string[] riddles;
        public int eggCount;
        public string safeType;
        public string turnMode;
    }

    /// <summary>
    /// IndoorGameManager — nascondi-e-cerca indoor (Fase 2 di unity.txt) con modalita'
    /// AR (piano reale) e NORMALE (stanza virtuale), toggle via GameModeManager.
    ///
    /// Android e' la sorgente di verita' della persistenza: GameDataManager ("current"
    /// SavedSession) per il setup, IndoorSessionManager/IndoorRoomManager (Firebase)
    /// per il multiplayer. Questo modulo interroga Bridge.GetIndoorState(), applica la
    /// stessa state machine dell'IndoorGameViewModel nativo (ScanRoom → SetupSafe →
    /// SetupEggs → Playing → Stats) e rimanda i risultati via IndoorMarkEggFound /
    /// IndoorFinishGame.
    /// </summary>
    public class IndoorGameManager : MonoBehaviour
    {
        public static IndoorGameManager Instance { get; private set; }

        [Header("Game Settings")]
        public float syncInterval = 5f;
        public float revealDistMeters = 3f;
        public float catchDistMeters = 1.5f;
        public float moveSpeed = 4f;
        public int penaltySecs = 30;

        private IndoorPhase _phase = IndoorPhase.SetupSafe;
        private IndoorPlayState _playState = IndoorPlayState.Searching;

        private string[] _players = { "Giocatore" };
        private int _currentPlayerIdx;
        private string _currentPlayer = "Giocatore";

        private int _eggCount;
        private List<Vector3> _eggOffsets = new List<Vector3>();
        private List<int> _eggColors = new List<int>();
        private List<string> _eggShapes = new List<string>();
        private List<bool> _trapMask = new List<bool>();
        private string _safeType = "classic";
        private string _turnMode = "sequential";

        private int _currentEggIdx;
        private int _realEggsCaught;
        private bool _keyInPocket;
        private double _huntStartMs;
        private double _eggStartMs;
        private double _penaltyAccumMs;
        private double _elapsedMs;
        private List<double> _eggTimesMs = new List<double>();

        private Vector3 _safePos = new Vector3(0f, 0f, 0f);
        private bool _safePlaced;
        private readonly List<GameObject> _eggMarkers = new List<GameObject>();
        private GameObject _safeMarker;
        private Transform _playerTransform;
        private float _scanTimer;
        private float _syncTimer;
        private float _nextSync = 1f;

        // ── UI runtime ─────────────────────────────────────────────
        private bool _uiBuilt;
        private Text _phaseText;
        private Text _progressText;
        private Text _timerText;
        private GameObject _btnAction;
        private Text _btnLabel;
        private GameObject _btnSecondary;
        private Text _btnSecondaryLabel;
        private RuntimeJoystick _joystick;

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
        }

        private void Start()
        {
            SyncFromAndroid();
            LoadProgress();
            BuildUI();
        }

        private void Update()
        {
            UpdatePlayer();
            UpdateTimer();
            UpdateProximity();
            UpdateHud();
            UpdatePhaseAuto();

            _syncTimer += Time.deltaTime;
            if (_syncTimer >= _nextSync)
            {
                _syncTimer = 0f;
                _nextSync = syncInterval;
                SyncFromAndroid();
            }
        }

        // ── Sincronizzazione da Android ────────────────────────────
        public void SyncFromAndroid()
        {
            string json = UnityBridge.GetIndoorState();
            if (string.IsNullOrEmpty(json) || json == "{}") return;
            IndoorState state;
            try { state = JsonUtility.FromJson<IndoorState>(json); }
            catch { return; }
            if (state == null) return;

            if (state.players != null && state.players.Length > 0)
            {
                _players = state.players;
                if (string.IsNullOrEmpty(_currentPlayer) && _players.Length > 0)
                    _currentPlayer = _players[0];
            }
            if (!string.IsNullOrEmpty(state.currentPlayer))
                _currentPlayer = state.currentPlayer;

            _eggCount = state.eggCount;
            _safeType = string.IsNullOrEmpty(state.safeType) ? "classic" : state.safeType;
            _turnMode = string.IsNullOrEmpty(state.turnMode) ? "sequential" : state.turnMode;

            _eggOffsets.Clear();
            if (state.eggOffsets != null)
                foreach (var off in state.eggOffsets)
                    _eggOffsets.Add(new Vector3(off.x, off.y, off.z));

            _eggColors.Clear();
            if (state.eggColors != null) _eggColors.AddRange(state.eggColors);
            _eggShapes.Clear();
            if (state.eggShapes != null) _eggShapes.AddRange(state.eggShapes);
            _trapMask.Clear();
            if (state.trapMask != null) _trapMask.AddRange(state.trapMask);

            _safePlaced = _eggCount > 0 || state.eggOffsets != null && state.eggOffsets.Length > 0;
            if (_phase == IndoorPhase.SetupSafe && _safePlaced) _phase = IndoorPhase.SetupEggs;
        }

        // ── Transizioni di fase ────────────────────────────────────
        public void SetupSafe()
        {
            if (_phase != IndoorPhase.SetupSafe && _phase != IndoorPhase.ScanRoom) return;

            if (IsARMode())
            {
                var ar = Huntix.AR.ARSessionManager.Instance;
                Pose pose;
                if (ar != null && ar.TryGetCameraPose(out pose))
                    _safePos = pose.position;
                else if (Camera.main != null)
                    _safePos = Camera.main.transform.position + Camera.main.transform.forward * 2f;
            }
            else
            {
                _safePos = new Vector3(0f, 0f, 0f);
            }

            SpawnSafe();
            _phase = IndoorPhase.SetupEggs;
            SavePhase();
            Debug.Log($"[IndoorGameManager] Cassaforte posizionata a {_safePos}");
        }

        public void StartHunt()
        {
            if (_phase != IndoorPhase.SetupEggs && _phase != IndoorPhase.ScanRoom) return;

            if (_eggOffsets.Count == 0 || _eggCount == 0)
            {
                int n = _eggCount > 0 ? _eggCount : 4;
                _eggOffsets.Clear();
                _eggColors.Clear();
                _eggShapes.Clear();
                _trapMask.Clear();
                var rnd = new System.Random();
                for (int i = 0; i < n; i++)
                {
                    float angle = (float)rnd.NextDouble() * Mathf.PI * 2f;
                    float radius = Mathf.Lerp(1.5f, 4f, (float)rnd.NextDouble());
                    _eggOffsets.Add(new Vector3(Mathf.Cos(angle) * radius, 0f, Mathf.Sin(angle) * radius));
                    _eggColors.Add(rnd.Next(0, 5));
                    _eggShapes.Add(PickShape());
                    _trapMask.Add(i == n - 1 && n > 1);
                }
                _eggCount = n;
            }

            SaveSetupToAndroid();

            _currentEggIdx = 0;
            _realEggsCaught = 0;
            _keyInPocket = false;
            _penaltyAccumMs = 0;
            _eggTimesMs.Clear();
            _currentPlayerIdx = 0;
            if (_players.Length > 0) _currentPlayer = _players[0];
            _huntStartMs = ElapsedRealtimeMs();
            _eggStartMs = _huntStartMs;
            _playState = IndoorPlayState.Searching;
            _phase = IndoorPhase.Playing;
            SavePhase();
            Debug.Log($"[IndoorGameManager] Caccia avviata: {_eggCount} uova");
        }

        private static string PickShape()
        {
            string[] shapes = { "sphere", "cube", "cylinder", "diamond" };
            return shapes[new System.Random().Next(shapes.Length)];
        }

        private void SaveSetupToAndroid()
        {
            var data = new IndoorSetupData();
            data.eggCount = _eggCount;
            data.safeType = _safeType;
            data.turnMode = _turnMode;
            data.players = _players;
            data.eggOffsets = new IndoorEggOffset[_eggOffsets.Count];
            for (int i = 0; i < _eggOffsets.Count; i++)
            {
                var v = _eggOffsets[i];
                data.eggOffsets[i] = new IndoorEggOffset { x = v.x, y = v.y, z = v.z };
            }
            data.eggColors = _eggColors.ToArray();
            data.eggShapes = _eggShapes.ToArray();
            data.trapMask = _trapMask.ToArray();
            UnityBridge.SaveIndoorSetup(JsonUtility.ToJson(data));
        }

        // ── Gameplay: cattura / cassaforte / turni ─────────────────
        public void CatchEgg()
        {
            if (_phase != IndoorPhase.Playing) return;
            if (_playState != IndoorPlayState.NearEgg && _playState != IndoorPlayState.Throwing) return;

            int idx = _currentEggIdx;
            bool isTrap = idx < _trapMask.Count && _trapMask[idx];

            if (isTrap)
            {
                _penaltyAccumMs += penaltySecs * 1000L;
                _eggStartMs = ElapsedRealtimeMs();
                MarkEggFound(idx);
                MoveToNextEgg();
                Debug.Log($"[IndoorGameManager] Trap! Penalty +{penaltySecs}s");
                return;
            }

            double elapsed = ElapsedRealtimeMs() - _eggStartMs;
            _eggTimesMs.Add(elapsed);
            _realEggsCaught++;
            _keyInPocket = true;
            _playState = IndoorPlayState.KeyObtained;
            MarkEggFound(idx);
            Debug.Log($"[IndoorGameManager] Uovo {idx + 1} catturato (chiave ottenuta)");
        }

        public void OpenSafe()
        {
            if (_phase != IndoorPhase.Playing) return;
            if (_playState != IndoorPlayState.NearSafe || !_keyInPocket) return;
            _playState = IndoorPlayState.TicketShown;
            Debug.Log("[IndoorGameManager] Cassaforte aperta — ticket mostrato");
        }

        public void CloseTicket()
        {
            if (_phase != IndoorPhase.Playing) return;
            if (_playState != IndoorPlayState.TicketShown) return;
            MoveToNextEgg();
        }

        private void MoveToNextEgg()
        {
            _keyInPocket = false;
            _playState = IndoorPlayState.Searching;
            _eggStartMs = ElapsedRealtimeMs();

            bool alternated = _turnMode == "alternating" || _turnMode == "alternated";
            if (alternated && _players.Length > 1)
                NextPlayer();

            _currentEggIdx++;
            if (_currentEggIdx >= _eggCount)
            {
                FinishGame();
            }
        }

        private void NextPlayer()
        {
            _currentPlayerIdx = (_currentPlayerIdx + 1) % Mathf.Max(1, _players.Length);
            _currentPlayer = _players[_currentPlayerIdx];
        }

        public void FinishGame()
        {
            _elapsedMs = ElapsedRealtimeMs() - _huntStartMs + _penaltyAccumMs;
            _phase = IndoorPhase.Stats;
            SavePhase();

            var data = new IndoorFinishData();
            data.playerName = _currentPlayer;
            data.eggsFound = _realEggsCaught;
            data.totalMs = _elapsedMs;
            data.eggCount = _eggCount;
            data.eggStats = new IndoorEggStat[_eggTimesMs.Count];
            for (int i = 0; i < _eggTimesMs.Count; i++)
            {
                data.eggStats[i] = new IndoorEggStat { eggNumber = i + 1, timeMs = _eggTimesMs[i] };
            }
            UnityBridge.IndoorFinishGame(JsonUtility.ToJson(data));
            Debug.Log($"[IndoorGameManager] Partita finita: {_realEggsCaught}/{_eggCount} uova in {_elapsedMs}ms");
        }

        private void MarkEggFound(int idx)
        {
            if (idx >= 0 && idx < _eggMarkers.Count)
            {
                _eggMarkers[idx].SetActive(false);
            }
            UnityBridge.IndoorMarkEggFound(idx, _realEggsCaught, (long)_elapsedMs);
        }

        public void RestartGame()
        {
            _phase = IndoorPhase.SetupEggs;
            SavePhase();
            ClearRoom();
            if (_safePlaced) SpawnSafe();
        }

        public void ExitIndoor()
        {
            SavePhase();
            UnityBridge.SendMessageToAndroid("ExitIndoor", "{}");
            UnityBridge.QuitToAndroid();
        }

        // ── Prossimita' / stato di gioco ───────────────────────────
        private void UpdateProximity()
        {
            if (_phase != IndoorPhase.Playing) return;
            if (_playState != IndoorPlayState.Searching && _playState != IndoorPlayState.KeyObtained) return;

            Vector3 playerPos = PlayerPosition();
            if (_playState == IndoorPlayState.Searching && _currentEggIdx < _eggOffsets.Count)
            {
                Vector3 eggPos = _safePos + _eggOffsets[_currentEggIdx];
                float dist = DistanceXZ(playerPos, eggPos);
                if (dist <= catchDistMeters && !IsTrapCurrent())
                {
                    _playState = IndoorPlayState.NearEgg;
                }
                else if (dist <= revealDistMeters)
                {
                    _playState = IndoorPlayState.NearEgg;
                }
                else if (_playState != IndoorPlayState.Throwing)
                {
                    _playState = IndoorPlayState.Searching;
                }
            }
            else if (_playState == IndoorPlayState.KeyObtained && _keyInPocket)
            {
                float dist = DistanceXZ(playerPos, _safePos);
                if (dist <= catchDistMeters)
                    _playState = IndoorPlayState.NearSafe;
                else
                    _playState = IndoorPlayState.KeyObtained;
            }
        }

        private bool IsTrapCurrent()
        {
            return _currentEggIdx < _trapMask.Count && _trapMask[_currentEggIdx];
        }

        private Vector3 PlayerPosition()
        {
            if (IsARMode() && Camera.main != null)
                return Camera.main.transform.position;
            if (_playerTransform != null)
                return _playerTransform.position;
            return _safePos;
        }

        private static float DistanceXZ(Vector3 a, Vector3 b)
        {
            float dx = a.x - b.x;
            float dz = a.z - b.z;
            return Mathf.Sqrt(dx * dx + dz * dz);
        }

        private bool IsARMode()
        {
            return Huntix.Core.GameModeManager.ARMode;
        }

        private void UpdatePlayer()
        {
            if (_playerTransform == null)
            {
                var p = GameObject.FindWithTag("Player");
                if (p != null) _playerTransform = p.transform;
            }
            if (_playerTransform == null && _safePlaced)
            {
                var go = GameObject.CreatePrimitive(PrimitiveType.Capsule);
                go.name = "IndoorPlayer";
                go.tag = "Player";
                go.transform.position = _safePos + Vector3.up * 1f;
                _playerTransform = go.transform;
            }
        }

        // ── Timer ──────────────────────────────────────────────────
        private void UpdateTimer()
        {
            if (_phase == IndoorPhase.Playing)
                _elapsedMs = ElapsedRealtimeMs() - _huntStartMs + _penaltyAccumMs;
        }

        private static double ElapsedRealtimeMs()
        {
            return (double)System.Diagnostics.Stopwatch.GetTimestamp() * 1000.0 / System.Diagnostics.Stopwatch.Frequency;
        }

        // ── Fase ScanRoom: attende piano AR o timeout ──────────────
        private void UpdatePhaseAuto()
        {
            if (_phase != IndoorPhase.ScanRoom) return;
            _scanTimer += Time.deltaTime;
            var ar = Huntix.AR.ARSessionManager.Instance;
            if ((ar != null && ar.IsTracking()) || _scanTimer >= 8f)
            {
                _phase = IndoorPhase.SetupSafe;
                SavePhase();
            }
        }

        // ── Scene objects: cassaforte + uova ───────────────────────
        private void SpawnSafe()
        {
            if (_safeMarker != null) Destroy(_safeMarker);
            var go = GameObject.CreatePrimitive(PrimitiveType.Cube);
            go.name = "IndoorSafe";
            go.transform.position = _safePos;
            go.transform.localScale = new Vector3(0.7f, 1f, 0.5f);
            go.transform.SetParent(transform, false);
            var r = go.GetComponent<Renderer>();
            if (r != null) r.material.color = new Color(0.6f, 0.4f, 0.1f);
            _safeMarker = go;
            SpawnEggs();
        }

        private void SpawnEggs()
        {
            ClearEggs();
            for (int i = 0; i < _eggOffsets.Count; i++)
            {
                GameObject marker;
                string shape = i < _eggShapes.Count ? _eggShapes[i] : "sphere";
                switch (shape)
                {
                    case "cube": marker = GameObject.CreatePrimitive(PrimitiveType.Cube); break;
                    case "cylinder": marker = GameObject.CreatePrimitive(PrimitiveType.Cylinder); break;
                    default: marker = GameObject.CreatePrimitive(PrimitiveType.Sphere); break;
                }
                marker.name = "IndoorEgg_" + i;
                marker.transform.position = _safePos + _eggOffsets[i] + Vector3.up * 0.5f;
                marker.transform.localScale = Vector3.one * 0.4f;
                marker.transform.SetParent(transform, false);
                var renderer = marker.GetComponent<Renderer>();
                if (renderer != null)
                {
                    if (i < _trapMask.Count && _trapMask[i])
                        renderer.material.color = Color.red;
                    else
                        renderer.material.color = EggColor(i < _eggColors.Count ? _eggColors[i] : 0);
                }
                _eggMarkers.Add(marker);
            }
        }

        private static Color EggColor(int idx)
        {
            switch (idx % 5)
            {
                case 0: return new Color(0.3f, 0.7f, 1f);
                case 1: return new Color(0.9f, 0.3f, 0.9f);
                case 2: return new Color(0.4f, 0.9f, 0.4f);
                case 3: return new Color(1f, 0.8f, 0.2f);
                default: return Color.white;
            }
        }

        private void ClearRoom()
        {
            ClearEggs();
            if (_safeMarker != null) { Destroy(_safeMarker); _safeMarker = null; }
        }

        private void ClearEggs()
        {
            foreach (var m in _eggMarkers)
                if (m != null) Destroy(m);
            _eggMarkers.Clear();
        }

        // ── Persistenza fase/progresso (ricomposizione) ───────────
        private void SavePhase()
        {
            UnityBridge.SetSharedPreference("indoor_phase", ((int)_phase).ToString());
            UnityBridge.SetSharedPreference("indoor_eggIdx", _currentEggIdx.ToString());
            UnityBridge.SetSharedPreference("indoor_key", _keyInPocket ? "1" : "0");
        }

        private void LoadProgress()
        {
            string phaseStr = UnityBridge.GetSharedPreference("indoor_phase");
            if (string.IsNullOrEmpty(phaseStr)) return;
            int phase;
            if (!int.TryParse(phaseStr, out phase)) return;
            _phase = (IndoorPhase)Mathf.Clamp(phase, 0, (int)IndoorPhase.Stats);

            string eggIdxStr = UnityBridge.GetSharedPreference("indoor_eggIdx");
            int eggIdx;
            if (int.TryParse(eggIdxStr, out eggIdx)) _currentEggIdx = eggIdx;

            _keyInPocket = UnityBridge.GetSharedPreference("indoor_key") == "1";

            if (_phase == IndoorPhase.Playing)
            {
                _huntStartMs = ElapsedRealtimeMs();
                _eggStartMs = _huntStartMs;
                _playState = IndoorPlayState.Searching;
                _keyInPocket = false;
                if (_safePlaced) SpawnEggs();
            }
        }

        // ── UI runtime ─────────────────────────────────────────────
        private void UpdateHud()
        {
            if (!_uiBuilt) return;

            string phaseLabel = _phase.ToString();
            if (_phaseText != null)
                _phaseText.text = $"INDOOR · {phaseLabel} · {_currentPlayer}";

            if (_progressText != null)
            {
                if (_phase == IndoorPhase.Playing)
                {
                    string key = _keyInPocket ? "🔑 sì" : "🔒 no";
                    _progressText.text = $"Uova {_currentEggIdx}/{_eggCount} · Catturate {_realEggsCaught} · Chiave: {key} · Stato: {_playState}";
                }
                else
                {
                    _progressText.text = $"Uova configurate: {_eggCount}";
                }
            }

            if (_timerText != null && _phase == IndoorPhase.Playing)
            {
                int secs = Mathf.Max(0, (int)(_elapsedMs / 1000.0));
                int mins = secs / 60;
                _timerText.text = $"{mins}:{secs % 60:D2}";
            }
            else if (_timerText != null)
            {
                _timerText.text = "";
            }

            UpdateActionButtons();
        }

        private void UpdateActionButtons()
        {
            if (_btnAction == null) return;
            string label = "";
            bool showAction = false;
            bool showSecondary = false;
            string secondaryLabel = "";

            switch (_phase)
            {
                case IndoorPhase.SetupSafe:
                case IndoorPhase.ScanRoom:
                    label = "📌 Posiziona cassaforte";
                    showAction = true;
                    break;
                case IndoorPhase.SetupEggs:
                    label = "🚀 Avvia caccia";
                    showAction = true;
                    break;
                case IndoorPhase.Playing:
                    switch (_playState)
                    {
                        case IndoorPlayState.NearEgg:
                            label = "🥚 Cattura";
                            showAction = true;
                            break;
                        case IndoorPlayState.KeyObtained:
                        case IndoorPlayState.NearSafe:
                            label = "🔑 Apri cassaforte";
                            showAction = true;
                            break;
                        case IndoorPlayState.TicketShown:
                            label = "🎟 Chiudi ticket";
                            showAction = true;
                            break;
                        default:
                            label = "";
                            break;
                    }
                    showSecondary = true;
                    secondaryLabel = "↩️ Esci";
                    break;
                case IndoorPhase.Stats:
                    label = "🔄 Rigioca";
                    showAction = true;
                    showSecondary = true;
                    secondaryLabel = "↩️ Esci";
                    break;
            }

            _btnAction.SetActive(showAction);
            if (showAction) _btnLabel.text = label;
            _btnSecondary.SetActive(showSecondary);
            if (showSecondary) _btnSecondaryLabel.text = secondaryLabel;
        }

        private void OnActionClicked()
        {
            switch (_phase)
            {
                case IndoorPhase.SetupSafe:
                case IndoorPhase.ScanRoom:
                    SetupSafe();
                    break;
                case IndoorPhase.SetupEggs:
                    StartHunt();
                    break;
                case IndoorPhase.Playing:
                    switch (_playState)
                    {
                        case IndoorPlayState.NearEgg:
                            CatchEgg();
                            break;
                        case IndoorPlayState.KeyObtained:
                        case IndoorPlayState.NearSafe:
                            OpenSafe();
                            break;
                        case IndoorPlayState.TicketShown:
                            CloseTicket();
                            break;
                        default:
                            break;
                    }
                    break;
                case IndoorPhase.Stats:
                    RestartGame();
                    break;
            }
        }

        private void BuildUI()
        {
            EnsureEventSystem();

            var canvasGo = new GameObject("IndoorGameCanvas");
            canvasGo.transform.SetParent(transform, false);
            var canvas = canvasGo.AddComponent<Canvas>();
            canvas.renderMode = RenderMode.ScreenSpaceOverlay;
            canvasGo.AddComponent<CanvasScaler>().uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
            canvasGo.AddComponent<GraphicRaycaster>();

            _phaseText = MakeText(canvasGo.transform, "INDOOR", 22, new Vector2(0f, -24f), new Vector2(500f, 30f));
            _progressText = MakeText(canvasGo.transform, "", 18, new Vector2(0f, -58f), new Vector2(600f, 30f));
            _timerText = MakeText(canvasGo.transform, "", 26, new Vector2(0f, 24f), new Vector2(200f, 40f));

            _btnAction = MakeButton(canvasGo.transform, "", new Vector2(0f, -110f), new Vector2(260f, 56f), OnActionClicked, new Color(0.2f, 0.6f, 0.9f, 1f));
            _btnLabel = _btnAction.GetComponentInChildren<Text>();

            _btnSecondary = MakeButton(canvasGo.transform, "", new Vector2(0f, -176f), new Vector2(180f, 46f), ExitIndoor, new Color(0.5f, 0.5f, 0.5f, 1f));
            _btnSecondaryLabel = _btnSecondary.GetComponentInChildren<Text>();

            _joystick = gameObject.AddComponent<RuntimeJoystick>();
            _joystick.Init(this, IsARMode());

            _uiBuilt = true;
        }

        // ── Helper UI (stesso stile degli altri moduli) ────────────
        private static Text MakeText(Transform parent, string text, int size, Vector2 pos, Vector2 sizeDelta)
        {
            var go = new GameObject("Text");
            go.transform.SetParent(parent, false);
            var rect = go.AddComponent<RectTransform>();
            rect.anchorMin = rect.anchorMax = new Vector2(0.5f, 0.5f);
            rect.sizeDelta = sizeDelta;
            rect.anchoredPosition = pos;
            var t = go.AddComponent<Text>();
            t.font = DefaultFont();
            t.text = text;
            t.fontSize = size;
            t.color = Color.white;
            t.alignment = TextAnchor.MiddleCenter;
            t.raycastTarget = false;
            return t;
        }

        private static GameObject MakeButton(Transform parent, string label, Vector2 pos, Vector2 size,
            UnityEngine.Events.UnityAction onClick, Color color)
        {
            var go = new GameObject("Btn");
            go.transform.SetParent(parent, false);
            var rect = go.AddComponent<RectTransform>();
            rect.anchorMin = rect.anchorMax = new Vector2(0.5f, 0.5f);
            rect.sizeDelta = size;
            rect.anchoredPosition = pos;
            var img = go.AddComponent<Image>();
            img.color = color;
            var btn = go.AddComponent<Button>();
            btn.targetGraphic = img;
            btn.onClick.AddListener(onClick);

            var lbl = new GameObject("Label");
            lbl.transform.SetParent(go.transform, false);
            var lblRect = lbl.AddComponent<RectTransform>();
            lblRect.anchorMin = lblRect.anchorMax = new Vector2(0.5f, 0.5f);
            lblRect.sizeDelta = size;
            var t = lbl.AddComponent<Text>();
            t.font = DefaultFont();
            t.text = label;
            t.fontSize = 20;
            t.color = Color.white;
            t.alignment = TextAnchor.MiddleCenter;
            t.raycastTarget = false;
            return go;
        }

        private static void EnsureEventSystem()
        {
            if (EventSystem.current != null) return;
            new GameObject("EventSystem", typeof(EventSystem), typeof(StandaloneInputModule));
        }

        private static Font DefaultFont()
        {
            try
            {
                var font = Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");
                if (font != null) return font;
            }
            catch { }
            try
            {
                return Resources.GetBuiltinResource<Font>("Arial.ttf");
            }
            catch { }
            return null;
        }

        // ── Joystick runtime (solo NORMALE) ────────────────────────
        public void OnJoystick(Vector2 input)
        {
            if (IsARMode() || _phase != IndoorPhase.Playing) return;
            if (_playerTransform == null) return;
            var move = new Vector3(input.x, 0f, input.y) * moveSpeed * Time.deltaTime;
            _playerTransform.Translate(move, Space.World);
        }
    }

    [System.Serializable]
    public class IndoorEggStat
    {
        public int eggNumber;
        public double timeMs;
    }

    [System.Serializable]
    public class IndoorFinishData
    {
        public string playerName;
        public int eggsFound;
        public double totalMs;
        public int eggCount;
        public IndoorEggStat[] eggStats;
    }

    /// <summary>Joystick minimale: area di drag in basso a sinistra (mobile).</summary>
    public class RuntimeJoystick : MonoBehaviour, IDragHandler, IPointerUpHandler, IPointerDownHandler
    {
        private IndoorGameManager _owner;
        private Vector2 _center;
        private Vector2 _current;

        public void Init(IndoorGameManager owner, bool hidden)
        {
            _owner = owner;
            enabled = true;
        }

        public void OnPointerDown(PointerEventData eventData)
        {
            _center = eventData.position;
            _current = _center;
        }

        public void OnDrag(PointerEventData eventData)
        {
            _current = eventData.position;
            if (_owner != null)
            {
                Vector2 delta = _current - _center;
                float len = delta.magnitude;
                if (len > 50f) delta = delta / len * 50f;
                _owner.OnJoystick(delta / 50f);
            }
        }

        public void OnPointerUp(PointerEventData eventData)
        {
            if (_owner != null) _owner.OnJoystick(Vector2.zero);
            _current = _center;
        }
    }
}
