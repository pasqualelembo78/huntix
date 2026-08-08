using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using Huntix.AR;
using Huntix.Bridge;

namespace Huntix.Minigames
{
    /// <summary>
    /// Base per i minigiochi portati in Unity (Fase 3).
    /// - Variante NORMALE: canvas screen-space (1080x1920).
    /// - Variante AR: stesso contenuto su canvas world-space "tavolo fluttuante"
    ///   davanti alla camera (posa ARSessionManager se tracking).
    /// - Banner livello/obiettivo/stelle da UnityBridge.GetMiniGameState.
    /// - Fine partita: UnityBridge.CompleteMiniGame → overlay stelle/livello/premi.
    /// Le sottoclassi implementano BuildGame() (contenuto) e Restart().
    /// </summary>
    public abstract class MiniGamePanel : MonoBehaviour
    {
        public static event System.Action OnAnyClosed;

        public Color accent = new Color(0.93f, 0.32f, 0.16f);
        public Color bg = new Color(0.05f, 0.04f, 0.13f, 0.95f);
        public Color cardBg = new Color(0.10f, 0.08f, 0.25f, 1f);
        public Color green = new Color(0.15f, 0.85f, 0.45f);
        public Color dim = new Color(0.75f, 0.75f, 0.85f, 1f);

        [System.Serializable]
        public class MiniGameState
        {
            public string gameId;
            public string label;
            public string emoji;
            public int level;
            public int target;
            public int best;
            public int totalStars;
            public int[] stars;
            public float difficulty;
            public string mode;
            public string unit;
            public string desc;
            public string howTo;
            public string goal;
            public string dailySummary;
        }

        [System.Serializable]
        public class LevelResult
        {
            public string gameId;
            public int level;
            public int target;
            public int score;
            public int stars;
            public bool cleared;
            public bool levelUp;
            public int mvc;
            public int xp;
            public int gems;
            public string starsText;
        }

        protected MiniGameDef _def;
        protected bool _isAr;
        protected string _gameId;
        protected GameObject _canvasGo;
        protected RectTransform _content;
        protected Text _levelText;
        protected Text _scoreText;
        protected Text _stateText;
        protected bool _running;

        public string GameId { get { return _gameId; } }

        /// <summary>Chiamato dall'hub dopo AddComponent: crea canvas + contenuto.</summary>
        public void Setup(MiniGameDef def, bool arMode)
        {
            _def = def;
            _gameId = def.gameId;
            _isAr = arMode;
            _running = true;
            EnsureEventSystem();
            CreateRootCanvas();
            BuildGame();
            BuildLevelBanner();
        }

        // ─── Canvas ──────────────────────────────────────────────────

        private void CreateRootCanvas()
        {
            var canvasGo = new GameObject(_gameId + "_Canvas", typeof(Canvas), typeof(CanvasScaler), typeof(GraphicRaycaster));
            canvasGo.transform.SetParent(transform, false);
            var canvas = canvasGo.GetComponent<Canvas>();

            if (!_isAr)
            {
                canvas.renderMode = RenderMode.ScreenSpaceOverlay;
                var scaler = canvasGo.GetComponent<CanvasScaler>();
                scaler.uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
                scaler.referenceResolution = new Vector2(1080, 1920);
            }
            else
            {
                var cam = Camera.main != null ? Camera.main : Object.FindObjectOfType<Camera>();
                if (cam == null)
                {
                    _isAr = false;
                    canvas.renderMode = RenderMode.ScreenSpaceOverlay;
                    var scaler = canvasGo.GetComponent<CanvasScaler>();
                    scaler.uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
                    scaler.referenceResolution = new Vector2(1080, 1920);
                }
                else
                {
                    canvas.renderMode = RenderMode.WorldSpace;
                    canvas.worldCamera = cam;
                    var rt = canvasGo.GetComponent<RectTransform>();
                    rt.sizeDelta = new Vector2(1080, 1920);
                    canvasGo.transform.localScale = new Vector3(0.0006f, 0.0006f, 1f);

                    Vector3 pos;
                    Quaternion rot;
                    var ar = ARSessionManager.Instance;
                    Pose pose;
                    if (ar != null && ar.IsTracking() && ar.TryGetCameraPose(out pose))
                    {
                        pos = pose.position;
                        rot = pose.rotation;
                    }
                    else
                    {
                        pos = cam.transform.position;
                        rot = cam.transform.rotation;
                    }
                    Vector3 forward = rot * Vector3.forward;
                    Vector3 canvasPos = pos + forward * 1.2f;
                    canvasGo.transform.position = canvasPos;
                    canvasGo.transform.rotation = Quaternion.LookRotation(pos - canvasPos);
                }
            }

            _canvasGo = canvasGo;

            // Contenuto full-stretch sotto il canvas.
            var content = new GameObject("Content", typeof(RectTransform));
            content.transform.SetParent(canvasGo.transform, false);
            _content = content.GetComponent<RectTransform>();
            _content.anchorMin = Vector2.zero;
            _content.anchorMax = Vector2.one;
            _content.offsetMin = Vector2.zero;
            _content.offsetMax = Vector2.zero;
        }

        // ─── Banner livello ───────────────────────────────────────────

        protected void BuildLevelBanner()
        {
            var state = GetState();
            string txt = "";
            if (state != null && state.level > 0)
            {
                string unit = string.IsNullOrEmpty(state.unit) ? "punti" : state.unit;
                txt = "\u2B50 Livello " + state.level + "  \u2022  \uD83C\uDFAF Obiettivo: " + state.target +
                      "  \u2022  " + state.totalStars + " stelle  \u2022  \uD83C\uDFC6 Record: " + state.best;
            }
            else
            {
                txt = _def.emoji + " " + _def.label;
            }
            if (_levelText != null) _levelText.text = txt;
            else if (_stateText != null) _stateText.text = txt;
        }

        protected MiniGameState GetState()
        {
            string json = UnityBridge.GetMiniGameState(_gameId);
            if (string.IsNullOrEmpty(json) || json == "{}") return null;
            try { return JsonUtility.FromJson<MiniGameState>(json); }
            catch { return null; }
        }

        // ─── Sottoclassi ──────────────────────────────────────────────

        protected abstract void BuildGame();

        protected abstract void Restart();

        /// <summary>Conclude la partita: salva via bridge e mostra l'overlay esito.</summary>
        protected void Finish(int score, int mvc, int xp, string label, bool isWin, string giftEggRarityId)
        {
            _running = false;
            string json = UnityBridge.CompleteMiniGame(_gameId, score, mvc, xp, label, isWin, giftEggRarityId);
            LevelResult result = null;
            if (!string.IsNullOrEmpty(json) && json != "{}")
            {
                try { result = JsonUtility.FromJson<LevelResult>(json); }
                catch { }
            }
            ShowOverlay(score, label, result);
        }

        private void ShowOverlay(int score, string label, LevelResult result)
        {
            var overlay = new GameObject("Overlay", typeof(RectTransform), typeof(Image));
            overlay.transform.SetParent(_content, false);
            var ort = overlay.GetComponent<RectTransform>();
            ort.anchorMin = Vector2.zero;
            ort.anchorMax = Vector2.one;
            ort.offsetMin = Vector2.zero;
            ort.offsetMax = Vector2.zero;
            overlay.GetComponent<Image>().color = new Color(0.05f, 0.02f, 0.13f, 0.92f);

            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(overlay.transform, false);
            var crt = col.GetComponent<RectTransform>();
            crt.anchorMin = new Vector2(0f, 0.1f);
            crt.anchorMax = new Vector2(1f, 0.9f);
            crt.offsetMin = new Vector2(30f, 0f);
            crt.offsetMax = new Vector2(-30f, 0f);
            var vlg = col.GetComponent<VerticalLayoutGroup>();
            vlg.spacing = 14f;
            vlg.childForceExpandWidth = true;
            vlg.childForceExpandHeight = false;
            vlg.childAlignment = TextAnchor.MiddleCenter;

            MakeText(col.transform, _def.emoji, 90, FontStyle.Normal, TextAnchor.MiddleCenter);
            MakeText(col.transform, label, 34, FontStyle.Bold, TextAnchor.MiddleCenter);
            MakeText(col.transform, "Punteggio: " + score, 28, FontStyle.Bold, TextAnchor.MiddleCenter, green);

            if (result != null)
            {
                string starsTxt = string.IsNullOrEmpty(result.starsText) ? StarsText(result.stars) : result.starsText;
                string msg;
                Color c;
                if (result.levelUp)
                {
                    msg = "\uD83C\uDF89 Livello " + result.level + " superato! Livello " + (result.level + 1) + " sbloccato! Bonus +" + result.gems + " \uD83D\uDC8E";
                    c = green;
                }
                else if (result.cleared)
                {
                    msg = "\uD83C\uDFAF Livello " + result.level + " superato!";
                    c = green;
                }
                else
                {
                    msg = "Obiettivo: " + result.target + " \u2014 riprova!";
                    c = dim;
                }
                MakeText(col.transform, starsTxt + "  " + msg, 24, FontStyle.Bold, TextAnchor.MiddleCenter, c);
                MakeText(col.transform, "+" + result.mvc + " MVC  \u2022  +" + result.xp + " XP", 24, FontStyle.Normal, TextAnchor.MiddleCenter, accent);
            }

            MakeButton(col.transform, "\U0001F504  Gioca Ancora", 28, accent, Restart);
            MakeButton(col.transform, "\u2B05  Indietro", 28, dim, Close);
        }

        private static string StarsText(int n)
        {
            string s = "";
            for (int i = 0; i < 3; i++) s += i < n ? "\u2B50" : "\u2606";
            return s;
        }

        // ─── Esci ─────────────────────────────────────────────────────

        protected void Close()
        {
            OnAnyClosed?.Invoke();
            Destroy(gameObject);
        }

        // ─── Helper UI ────────────────────────────────────────────────

        /// <summary>Colonna centrata con layout verticale per i contenuti dei giochi.</summary>
        protected RectTransform MakeColumn(Transform parent)
        {
            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(parent, false);
            var crt = col.GetComponent<RectTransform>();
            crt.anchorMin = new Vector2(0f, 0f);
            crt.anchorMax = new Vector2(1f, 1f);
            crt.offsetMin = Vector2.zero;
            crt.offsetMax = Vector2.zero;
            var vlg = col.GetComponent<VerticalLayoutGroup>();
            vlg.spacing = 14f;
            vlg.childControlWidth = false;
            vlg.childControlHeight = false;
            vlg.childForceExpandWidth = false;
            vlg.childForceExpandHeight = false;
            vlg.childAlignment = TextAnchor.MiddleCenter;
            return crt;
        }

        protected Text MakeText(Transform parent, string text, int size, FontStyle style, TextAnchor anchor)
        {
            return MakeText(parent, text, size, style, anchor, Color.white);
        }

        protected Text MakeText(Transform parent, string text, int size, FontStyle style, TextAnchor anchor, Color color)
        {
            var go = new GameObject("Text", typeof(RectTransform), typeof(Text));
            go.transform.SetParent(parent, false);
            var rect = go.GetComponent<RectTransform>();
            rect.sizeDelta = new Vector2(900f, size * 2f);
            var t = go.GetComponent<Text>();
            t.text = text;
            t.fontSize = size;
            t.fontStyle = style;
            t.alignment = anchor;
            t.color = color;
            t.font = DefaultFont();
            t.horizontalOverflow = HorizontalWrapMode.Wrap;
            t.verticalOverflow = VerticalWrapMode.Overflow;
            return t;
        }

        protected Button MakeButton(Transform parent, string text, int size, Color color, UnityEngine.Events.UnityAction onClick)
        {
            var go = new GameObject("Button", typeof(RectTransform), typeof(Image), typeof(Button));
            go.transform.SetParent(parent, false);
            var rect = go.GetComponent<RectTransform>();
            rect.sizeDelta = new Vector2(640f, 90f);
            go.GetComponent<Image>().color = color;
            var btn = go.GetComponent<Button>();
            var colors = btn.colors;
            colors.normalColor = Color.white;
            colors.highlightedColor = new Color(0.8f, 0.8f, 0.8f);
            btn.colors = colors;
            var le = go.AddComponent<LayoutElement>();
            le.preferredHeight = 90f;

            var lbl = new GameObject("Label", typeof(RectTransform), typeof(Text));
            lbl.transform.SetParent(go.transform, false);
            var lrt = lbl.GetComponent<RectTransform>();
            lrt.anchorMin = Vector2.zero;
            lrt.anchorMax = Vector2.one;
            lrt.offsetMin = Vector2.zero;
            lrt.offsetMax = Vector2.zero;
            var t = lbl.GetComponent<Text>();
            t.text = text;
            t.fontSize = size;
            t.fontStyle = FontStyle.Bold;
            t.alignment = TextAnchor.MiddleCenter;
            t.color = Color.white;
            t.font = DefaultFont();

            btn.onClick.AddListener(onClick);
            return btn;
        }

        protected Image MakeImage(Transform parent, Color color, bool raycast = false)
        {
            var go = new GameObject("Image", typeof(RectTransform), typeof(Image));
            go.transform.SetParent(parent, false);
            var img = go.GetComponent<Image>();
            img.color = color;
            img.raycastTarget = raycast;
            return img;
        }

        protected static Font DefaultFont()
        {
            return Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");
        }

        public static void EnsureEventSystem()
        {
            if (EventSystem.current != null) return;
            new GameObject("EventSystem", typeof(EventSystem), typeof(StandaloneInputModule));
        }
    }
}
