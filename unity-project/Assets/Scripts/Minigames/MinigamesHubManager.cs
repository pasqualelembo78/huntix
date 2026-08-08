using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using System.Collections.Generic;
using Huntix.Bridge;

namespace Huntix.Minigames
{
    /// <summary>
    /// 🎮 Hub Minigiochi in Unity (Fase 3).
    /// Griglia dei giochi (tutti portati in C#), stelle/livello/record via
    /// UnityBridge.GetMiniGameState, dialog regole e scelta modalità
    /// NORMALE / AR. Il retro-compat verso le Activity native è stato rimosso
    /// in Fase 6 (file nativi eliminati).
    /// </summary>
    public class MinigamesHubManager : MonoBehaviour
    {
        public static MinigamesHubManager Instance { get; private set; }

        private GameObject _canvasGo;
        private RectTransform _content;
        private Transform _gridTransform;
        private readonly List<CardEntry> _cards = new List<CardEntry>();
        private Text _summaryText;

        private class CardEntry
        {
            public MiniGameDef def;
            public Button button;
            public Text stateText;
        }

        private void Awake()
        {
            if (Instance != null && Instance != this)
            {
                Destroy(gameObject);
                return;
            }
            Instance = this;
            DontDestroyOnLoad(gameObject);
        }

        private void OnEnable()
        {
            MiniGamePanel.OnAnyClosed += OnPanelClosed;
        }

        private void OnDisable()
        {
            MiniGamePanel.OnAnyClosed -= OnPanelClosed;
        }

        private void OnDestroy()
        {
            if (Instance == this) Instance = null;
        }

        private void Start()
        {
            EnsureEventSystem();
            BuildUi();
        }

        private void OnPanelClosed()
        {
            if (_canvasGo != null) _canvasGo.SetActive(true);
            RefreshStates();
        }

        // ─── UI ───────────────────────────────────────────────────────

        private void BuildUi()
        {
            var canvasGo = new GameObject("MinigamesHub_Canvas", typeof(Canvas), typeof(CanvasScaler), typeof(GraphicRaycaster));
            canvasGo.transform.SetParent(transform, false);
            var canvas = canvasGo.GetComponent<Canvas>();
            canvas.renderMode = RenderMode.ScreenSpaceOverlay;
            var scaler = canvasGo.GetComponent<CanvasScaler>();
            scaler.uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
            scaler.referenceResolution = new Vector2(1080, 1920);
            _canvasGo = canvasGo;

            var root = new GameObject("Root", typeof(RectTransform), typeof(Image));
            root.transform.SetParent(canvasGo.transform, false);
            root.GetComponent<Image>().color = new Color(0.05f, 0.04f, 0.13f, 0.96f);
            var rrt = root.GetComponent<RectTransform>();
            rrt.anchorMin = Vector2.zero;
            rrt.anchorMax = Vector2.one;
            rrt.offsetMin = Vector2.zero;
            rrt.offsetMax = Vector2.zero;
            _content = rrt;

            // Titolo (in alto)
            var title = MakeText(_content, "\uD83C\uDFAE Minigiochi", 46, FontStyle.Bold, TextAnchor.MiddleCenter, new Color(0.93f, 0.32f, 0.16f));
            var titleRt = title.rectTransform;
            titleRt.anchorMin = new Vector2(0f, 1f);
            titleRt.anchorMax = new Vector2(1f, 1f);
            titleRt.anchoredPosition = new Vector2(0f, -46f);
            titleRt.sizeDelta = new Vector2(0f, 90f);

            _summaryText = MakeText(_content, "", 22, FontStyle.Normal, TextAnchor.MiddleCenter, new Color(0.75f, 0.75f, 0.85f));
            var sumRt = _summaryText.rectTransform;
            sumRt.anchorMin = new Vector2(0f, 1f);
            sumRt.anchorMax = new Vector2(1f, 1f);
            sumRt.anchoredPosition = new Vector2(0f, -120f);
            sumRt.sizeDelta = new Vector2(0f, 44f);

            var viewport = new GameObject("Viewport", typeof(RectTransform), typeof(Image), typeof(Mask), typeof(ScrollRect));
            viewport.transform.SetParent(_content, false);
            var vrt = viewport.GetComponent<RectTransform>();
            vrt.anchorMin = new Vector2(0f, 0f);
            vrt.anchorMax = new Vector2(1f, 1f);
            vrt.offsetMin = new Vector2(8f, 140f);
            vrt.offsetMax = new Vector2(-8f, -150f);
            viewport.GetComponent<Image>().color = Color.clear;
            var mask = viewport.GetComponent<Mask>();
            mask.showMaskGraphic = false;

            var grid = new GameObject("Grid", typeof(RectTransform), typeof(VerticalLayoutGroup), typeof(ContentSizeFitter));
            grid.transform.SetParent(viewport.transform, false);
            var grt = grid.GetComponent<RectTransform>();
            grt.anchorMin = new Vector2(0f, 1f);
            grt.anchorMax = new Vector2(1f, 1f);
            grt.pivot = new Vector2(0.5f, 1f);
            grt.sizeDelta = new Vector2(0f, 0f);
            var gvlg = grid.GetComponent<VerticalLayoutGroup>();
            gvlg.spacing = 10f;
            gvlg.childForceExpandWidth = true;
            gvlg.childForceExpandHeight = false;
            var csf = grid.GetComponent<ContentSizeFitter>();
            csf.verticalFit = ContentSizeFitter.FitMode.PreferredSize;
            _gridTransform = grid.transform;

            var scroll = viewport.GetComponent<ScrollRect>();
            scroll.content = grt;
            scroll.horizontal = false;
            scroll.vertical = true;
            scroll.movementType = ScrollRect.MovementType.Clamped;
            scroll.viewport = vrt;

            BuildGrid(_gridTransform);

            // Barra inferiore
            var backRow = new GameObject("Back", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            backRow.transform.SetParent(_content, false);
            var brt = backRow.GetComponent<RectTransform>();
            brt.anchorMin = new Vector2(0f, 0f);
            brt.anchorMax = new Vector2(1f, 0f);
            brt.anchoredPosition = new Vector2(0f, 70f);
            brt.sizeDelta = new Vector2(0f, 100f);
            backRow.GetComponent<HorizontalLayoutGroup>().spacing = 10f;
            MakeButton(backRow.transform, "\u2B05  Torna alla Home", 26, new Color(0.30f, 0.28f, 0.5f), QuitToHome);
            MakeButton(backRow.transform, "\uD83D\uDD1C  Esci", 26, new Color(0.20f, 0.18f, 0.4f), QuitToAndroid);

            RefreshStates();
        }

        private void BuildGrid(Transform grid)
        {
            foreach (Transform child in grid) Destroy(child.gameObject);
            _cards.Clear();

            var visible = new List<MiniGameDef>(MiniGameDefs.All);

            int index = 0;
            while (index < visible.Count)
            {
                var row = new GameObject("Row", typeof(RectTransform), typeof(HorizontalLayoutGroup));
                row.transform.SetParent(grid, false);
                var rrt = row.GetComponent<RectTransform>();
                rrt.sizeDelta = new Vector2(0f, 460f);
                row.AddComponent<LayoutElement>().preferredHeight = 460f;
                var rhlg = row.GetComponent<HorizontalLayoutGroup>();
                rhlg.spacing = 10f;
                rhlg.childForceExpandWidth = true;
                rhlg.childForceExpandHeight = true;

                int end = Mathf.Min(index + 2, visible.Count);
                for (; index < end; index++)
                {
                    AddCard(row.transform, visible[index]);
                }
            }
        }

        private void AddCard(Transform row, MiniGameDef def)
        {
            var card = new GameObject("Card", typeof(RectTransform), typeof(Image), typeof(Button));
            card.transform.SetParent(row, false);
            card.GetComponent<Image>().color = new Color(0.10f, 0.08f, 0.24f, 0.95f);
            var btn = card.GetComponent<Button>();
            var colors = btn.colors;
            colors.normalColor = Color.white;
            colors.highlightedColor = new Color(0.8f, 0.8f, 0.8f);
            btn.colors = colors;
            btn.onClick.AddListener(() => ShowDialog(def));

            var vlgGo = new GameObject("CardCol", typeof(RectTransform), typeof(VerticalLayoutGroup));
            vlgGo.transform.SetParent(card.transform, false);
            var cvrt = vlgGo.GetComponent<RectTransform>();
            cvrt.anchorMin = Vector2.zero;
            cvrt.anchorMax = Vector2.one;
            cvrt.offsetMin = new Vector2(12f, 8f);
            cvrt.offsetMax = new Vector2(-12f, -8f);
            var cvlg = vlgGo.GetComponent<VerticalLayoutGroup>();
            cvlg.spacing = 6f;
            cvlg.childForceExpandWidth = true;
            cvlg.childAlignment = TextAnchor.UpperCenter;

            MakeText(cvrt, def.emoji, 54, FontStyle.Normal, TextAnchor.MiddleCenter);
            MakeText(cvrt, def.label, 28, FontStyle.Bold, TextAnchor.MiddleCenter);
            var stateText = MakeText(cvrt, "\u2014", 20, FontStyle.Normal, TextAnchor.MiddleCenter, new Color(0.75f, 0.75f, 0.85f));
            stateText.verticalOverflow = VerticalWrapMode.Overflow;

            string chips = "\uD83D\uDCBE Unity";
            MakeText(cvrt, chips, 18, FontStyle.Normal, TextAnchor.MiddleCenter, new Color(0.93f, 0.32f, 0.16f));

            _cards.Add(new CardEntry { def = def, button = btn, stateText = stateText });
        }

        private void RefreshStates()
        {
            foreach (var e in _cards)
            {
                var state = GetState(e.def.gameId);
                if (state != null && state.level > 0)
                    e.stateText.text = "\u2B50 Liv " + state.level + "  \u2022  " + state.totalStars + " stelle  \u2022  \uD83C\uDFC6 " + state.best;
                else
                    e.stateText.text = "\uD83D\uDCBE Portato in Unity";
            }
            var totals = GetState("");
            if (totals != null)
            {
                string daily = string.IsNullOrEmpty(totals.dailySummary) ? "Nessun gioco oggi" : totals.dailySummary;
                _summaryText.text = daily;
            }
        }

        private MiniGamePanel.MiniGameState GetState(string gameId)
        {
            string json = UnityBridge.GetMiniGameState(gameId);
            if (string.IsNullOrEmpty(json) || json == "{}") return null;
            try { return JsonUtility.FromJson<MiniGamePanel.MiniGameState>(json); }
            catch { return null; }
        }

        // ─── Dialog giochi ────────────────────────────────────────────

        private void ShowDialog(MiniGameDef def)
        {
            var overlay = new GameObject("Dialog", typeof(RectTransform), typeof(Image));
            overlay.transform.SetParent(_canvasGo.transform, false);
            var ort = overlay.GetComponent<RectTransform>();
            ort.anchorMin = Vector2.zero;
            ort.anchorMax = Vector2.one;
            ort.offsetMin = Vector2.zero;
            ort.offsetMax = Vector2.zero;
            overlay.GetComponent<Image>().color = new Color(0.02f, 0.01f, 0.08f, 0.85f);
            overlay.AddComponent<Button>().onClick.AddListener(() => Destroy(overlay));

            var panel = new GameObject("DialogBox", typeof(RectTransform), typeof(Image));
            panel.transform.SetParent(overlay.transform, false);
            panel.GetComponent<Image>().color = new Color(0.10f, 0.08f, 0.24f, 0.98f);
            var prt = panel.GetComponent<RectTransform>();
            prt.anchorMin = new Vector2(0.08f, 0.12f);
            prt.anchorMax = new Vector2(0.92f, 0.9f);
            prt.offsetMin = Vector2.zero;
            prt.offsetMax = Vector2.zero;

            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(panel.transform, false);
            var crt = col.GetComponent<RectTransform>();
            crt.anchorMin = Vector2.zero;
            crt.anchorMax = Vector2.one;
            crt.offsetMin = new Vector2(20f, 16f);
            crt.offsetMax = new Vector2(-20f, -16f);
            var vlg = col.GetComponent<VerticalLayoutGroup>();
            vlg.spacing = 12f;
            vlg.childForceExpandWidth = true;

            MakeText(crt, def.emoji + "  " + def.label, 40, FontStyle.Bold, TextAnchor.MiddleCenter, new Color(0.93f, 0.32f, 0.16f));

            var state = GetState(def.gameId);
            string rules = "";
            if (state != null)
            {
                rules = (state.desc.Length > 0 ? state.desc + "\n\n" : "") +
                        (state.howTo.Length > 0 ? "\uD83D\uDD17 " + state.howTo + "\n" : "") +
                        (state.goal.Length > 0 ? "\uD83C\uDFAF " + state.goal : "");
            }
            if (rules.Length == 0) rules = "Segui le indicazioni a schermo per giocare.";
            var rulesText = MakeText(crt, rules, 24, FontStyle.Normal, TextAnchor.UpperLeft, Color.white);
            rulesText.horizontalOverflow = HorizontalWrapMode.Wrap;
            rulesText.verticalOverflow = VerticalWrapMode.Overflow;

            MakeButton(crt, "\U0001F4F1  Gioca (Normale)", 28, new Color(0.93f, 0.32f, 0.16f), () => OpenUnityGame(def, false));
            MakeButton(crt, "\U0001F52E  Gioca (AR)", 28, new Color(0.30f, 0.45f, 0.9f), () => OpenUnityGame(def, true));
            MakeButton(crt, "\u274C  Chiudi", 24, new Color(0.30f, 0.28f, 0.5f), () => Destroy(overlay));
        }

        private void OpenUnityGame(MiniGameDef def, bool isAr)
        {
            if (_canvasGo != null) _canvasGo.SetActive(false);
            var go = new GameObject(def.gameId + "Panel");
            MiniGamePanel panel = null;
            switch (def.unityPanel)
            {
                case "2048": panel = go.AddComponent<Game2048Panel>(); break;
                case "Snake": panel = go.AddComponent<SnakePanel>(); break;
                case "Memory": panel = go.AddComponent<MemoryPanel>(); break;
            }
            if (panel == null)
            {
                if (_canvasGo != null) _canvasGo.SetActive(true);
                Destroy(go);
                return;
            }
            panel.Setup(def, isAr);
        }

        private void QuitToHome()
        {
            UnityBridge.SendMessageToAndroid("ExitMinigames", "{}");
            UnityBridge.QuitToAndroid();
        }

        private void QuitToAndroid()
        {
            UnityBridge.QuitToAndroid();
        }

        // ─── Helper UI ────────────────────────────────────────────────

        private Text MakeText(Transform parent, string text, int size, FontStyle style, TextAnchor anchor, Color color)
        {
            var go = new GameObject("Text", typeof(RectTransform), typeof(Text));
            go.transform.SetParent(parent, false);
            var t = go.GetComponent<Text>();
            t.text = text;
            t.fontSize = size;
            t.fontStyle = style;
            t.alignment = anchor;
            t.color = color;
            t.font = Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");
            t.horizontalOverflow = HorizontalWrapMode.Wrap;
            t.verticalOverflow = VerticalWrapMode.Overflow;
            return t;
        }

        private Text MakeText(Transform parent, string text, int size, FontStyle style, TextAnchor anchor)
        {
            return MakeText(parent, text, size, style, anchor, Color.white);
        }

        private Button MakeButton(Transform parent, string text, int size, Color color, UnityEngine.Events.UnityAction onClick)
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
            go.AddComponent<LayoutElement>().preferredHeight = 90f;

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
            t.font = Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");

            btn.onClick.AddListener(onClick);
            return btn;
        }

        public static void EnsureEventSystem()
        {
            if (EventSystem.current != null) return;
            new GameObject("EventSystem", typeof(EventSystem), typeof(StandaloneInputModule));
        }
    }
}
