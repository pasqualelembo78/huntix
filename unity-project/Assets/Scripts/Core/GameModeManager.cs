using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using UnityEngine.XR.ARFoundation;
using Huntix.Bridge;

namespace Huntix.Core
{
    public enum GameRenderMode
    {
        AR = 0,
        Normal = 1
    }

    /// <summary>
    /// GameModeManager — toggle AR ↔ NORMALE (regola AR-first, sezione 7 di unity.txt).
    ///
    /// Ogni sezione di gioco ha due modalità: AR (camera passthrough AR Foundation)
    /// e NORMALE (stessa mappa in mondo 3D virtuale senza camera). La scelta viene
    /// salvata in SharedPreferences (huntix_ar_mode) e applicata all'avvio e a ogni
    /// toggle in-game. Default AR se la scena contiene la sessione AR (AR-first),
    /// altrimenti NORMALE come fallback universale.
    ///
    /// La mappa è SEMPRE la stessa (GeoWorldOffset): la modalità cambia solo il
    /// layer di presentazione (camera AR passthrough vs camera 3D + cielo/luce).
    /// </summary>
    public class GameModeManager : MonoBehaviour
    {
        public static GameModeManager Instance { get; private set; }

        public const string PrefKey = "huntix_ar_mode";

        public GameRenderMode Mode { get; private set; } = GameRenderMode.AR;

        public event System.Action<GameRenderMode> ModeChanged;

        private Camera _mainCam;
        private GameObject _ground;
        private Light _sun;
        private ARSession _arSession;
        private ARSessionOrigin _arOrigin;
        private Camera _arCamera;
        private bool _uiBuilt;
        private Text _toggleLabel;

        public static bool ARMode
        {
            get { return Instance != null && Instance.Mode == GameRenderMode.AR; }
        }

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
        }

        private void Start()
        {
            ResolveReferences();
            GameRenderMode saved = ReadSavedMode();
            Mode = (saved == GameRenderMode.AR && !IsARSupported())
                ? GameRenderMode.Normal
                : saved;
            ApplyMode();
            BuildUI();
        }

        private void OnDestroy()
        {
            if (Instance == this) Instance = null;
        }

        // ── Riferimenti scena (possono comparire a runtime) ──────────
        private void ResolveReferences()
        {
            if (_arSession == null) _arSession = FindObjectOfType<ARSession>();
            if (_arOrigin == null) _arOrigin = FindObjectOfType<ARSessionOrigin>();
            if (_arOrigin != null && _arOrigin.camera != null) _arCamera = _arOrigin.camera;

            // La camera "normale" non deve mai finire sulla camera AR.
            if (_mainCam == null || IsArCamera(_mainCam))
                _mainCam = FindNormalCamera();

            if (_ground == null) _ground = GameObject.Find("Ground");
            if (_sun == null) _sun = FindObjectOfType<Light>();
        }

        private static bool IsArCamera(Camera c)
        {
            if (c == null) return false;
            if (c.GetComponentInParent<ARSessionOrigin>() != null) return true;
            if (c.GetComponent<ARCameraManager>() != null) return true;
            return false;
        }

        private static Camera FindNormalCamera()
        {
            var cams = FindObjectsOfType<Camera>();
            foreach (var c in cams)
                if (!IsArCamera(c)) return c;
            // Fallback: nessuna camera normale in scena → ne crea una.
            var go = new GameObject("NormalCamera");
            go.tag = "MainCamera";
            var cam = go.AddComponent<Camera>();
            cam.clearFlags = CameraClearFlags.SolidColor;
            cam.backgroundColor = new Color(0.35f, 0.6f, 0.9f);
            cam.nearClipPlane = 0.3f;
            cam.farClipPlane = 1000f;
            go.transform.position = new Vector3(0f, 5f, -12f);
            go.transform.rotation = Quaternion.Euler(25f, 0f, 0f);
            return cam;
        }

        private GameRenderMode ReadSavedMode()
        {
            string saved = UnityBridge.GetSharedPreference(PrefKey);
            if (saved == "1" || saved == "true" || saved == "AR") return GameRenderMode.AR;
            if (saved == "0" || saved == "false" || saved == "Normal") return GameRenderMode.Normal;
            // AR-first: default AR se la sessione AR è presente in scena, altrimenti NORMALE.
            return (_arSession != null || _arOrigin != null) ? GameRenderMode.AR : GameRenderMode.Normal;
        }

        public bool IsARSupported()
        {
            return _arSession != null || _arOrigin != null;
        }

        public void ToggleMode()
        {
            SetMode(Mode == GameRenderMode.AR ? GameRenderMode.Normal : GameRenderMode.AR);
        }

        public void SetMode(GameRenderMode mode)
        {
            if (mode == GameRenderMode.AR && !IsARSupported())
            {
                UnityBridge.ShowToast("AR non disponibile su questo dispositivo");
                if (Mode == GameRenderMode.AR)
                {
                    Mode = GameRenderMode.Normal;
                    Persist();
                    ApplyMode();
                }
                return;
            }
            if (mode == Mode)
            {
                ApplyMode();
                return;
            }
            Mode = mode;
            Persist();
            ApplyMode();
            ModeChanged?.Invoke(mode);
        }

        private void Persist()
        {
            UnityBridge.SetSharedPreference(PrefKey, Mode == GameRenderMode.AR ? "1" : "0");
        }

        /// <summary>
        /// Applica la modalità corrente: cambia SOLO il layer di presentazione.
        /// La mappa/marker/POI/uova restano identici in entrambe le modalità.
        /// </summary>
        private void ApplyMode()
        {
            ResolveReferences();
            bool ar = Mode == GameRenderMode.AR && IsARSupported();
            if (Mode == GameRenderMode.AR && !ar)
            {
                Mode = GameRenderMode.Normal;
            }

            // Sessione AR (passthrough)
            if (_arSession != null) _arSession.enabled = ar;
            if (_arOrigin != null) _arOrigin.gameObject.SetActive(ar);
            if (_arCamera != null)
            {
                _arCamera.gameObject.SetActive(ar);
                _arCamera.tag = ar ? "MainCamera" : "Untagged";
            }

            // Vista normale (camera 3D + cielo + luce + piano sintetico)
            if (_mainCam != null)
            {
                _mainCam.gameObject.SetActive(!ar);
                _mainCam.tag = ar ? "Untagged" : "MainCamera";
                if (!ar) _mainCam.clearFlags = CameraClearFlags.SolidColor;
            }
            if (_ground != null) _ground.SetActive(!ar);
            if (_sun != null) _sun.enabled = !ar;

            Debug.Log("[GameModeManager] Modalità: " + (ar ? "AR" : "NORMALE"));
            RefreshLabel();
        }

        // ── UI runtime: pulsante toggle in alto a destra ─────────────
        private void BuildUI()
        {
            if (_uiBuilt) return;
            _uiBuilt = true;
            EnsureEventSystem();

            var canvasGo = new GameObject("ModeToggleCanvas");
            canvasGo.transform.SetParent(transform, false);
            var canvas = canvasGo.AddComponent<Canvas>();
            canvas.renderMode = RenderMode.ScreenSpaceOverlay;
            canvasGo.AddComponent<CanvasScaler>().uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
            canvasGo.AddComponent<GraphicRaycaster>();

            var btnGo = new GameObject("ModeToggleButton");
            btnGo.transform.SetParent(canvasGo.transform, false);
            var btnRect = btnGo.AddComponent<RectTransform>();
            btnRect.anchorMin = btnRect.anchorMax = new Vector2(1f, 1f);
            btnRect.pivot = new Vector2(1f, 1f);
            btnRect.sizeDelta = new Vector2(150f, 52f);
            btnRect.anchoredPosition = new Vector2(-16f, -16f);
            var btn = btnGo.AddComponent<Button>();
            var btnImg = btnGo.AddComponent<Image>();
            btnImg.color = new Color(0f, 0f, 0f, 0.55f);
            btn.targetGraphic = btnImg;

            var labelGo = new GameObject("Label");
            labelGo.transform.SetParent(btnGo.transform, false);
            var labelRect = labelGo.AddComponent<RectTransform>();
            labelRect.anchorMin = labelRect.anchorMax = Vector2.one * 0.5f;
            labelRect.sizeDelta = new Vector2(150f, 40f);
            _toggleLabel = labelGo.AddComponent<Text>();
            _toggleLabel.font = DefaultFont();
            _toggleLabel.fontSize = 20;
            _toggleLabel.color = Color.white;
            _toggleLabel.alignment = TextAnchor.MiddleCenter;
            _toggleLabel.raycastTarget = false;

            btn.onClick.AddListener(ToggleMode);
            RefreshLabel();
        }

        private void RefreshLabel()
        {
            if (_toggleLabel != null)
                _toggleLabel.text = Mode == GameRenderMode.AR ? "📷 AR" : "🗺️ 3D";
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
    }
}
