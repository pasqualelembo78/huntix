using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using System.Collections.Generic;
using Huntix.Bridge;

namespace Huntix.Eggs
{
    /// <summary>
    /// 🥚 Hub Uova in Unity (Fase 4).
    /// Termoculle + uova in schiusa + "da schiudere" + squadra, via
    /// UnityBridge.GetEggHatchOverview. Ricarica lo stato ogni pochi secondi.
    /// - Termoculla libera → "Schiudi" (dialog con le uova in attesa).
    /// - In schiusa → progresso km/percentuale.
    /// - Pronta → "Raccogli" → UnityBridge.HatchReadyEgg → animazione apertura
    ///   (EggHatchPanel) in modalità NORMALE o AR (toggle in alto).
    /// - Squadra (max 3) letta da UnityBridge.GetEggInventory, visualizzazione.
    /// - Pending "da schiudere" → "→ Termoculla" (prima libera).
    /// </summary>
    public class EggHubManager : MonoBehaviour
    {
        public static EggHubManager Instance { get; private set; }

        private GameObject _canvasGo;
        private RectTransform _content;
        private Transform _scrollContent;
        private Text _summaryText;
        private Text _modeHintText;
        private Button _btnMode3d;
        private Button _btnModeAr;
        private bool _hatchAr = true;
        private string _lastOverviewJson = "";
        private float _refreshTimer;
        private const float RefreshInterval = 3f;
        private readonly List<GameObject> _dialogs = new List<GameObject>();

        private static readonly Color Accent = new Color(0.93f, 0.32f, 0.16f);
        private static readonly Color CardColor = new Color(0.10f, 0.08f, 0.24f, 0.95f);
        private static readonly Color SubColor = new Color(0.75f, 0.75f, 0.85f);
        private static readonly Color Blue = new Color(0.30f, 0.45f, 0.9f);
        private static readonly Color Green = new Color(0.16f, 0.55f, 0.3f);
        private static readonly Color DarkBtn = new Color(0.20f, 0.18f, 0.4f);

        // JSON inventario (sezione squadra)
        [System.Serializable]
        private class InventoryState
        {
            public EggItem[] eggs;
            public int count;
            public int max;
            public int teamCount;
            public int teamMax;
        }

        [System.Serializable]
        private class EggItem
        {
            public string istanzaId;
            public string eggId;
            public string rarityId;
            public string fantasyName;
            public int power;
            public bool inBattleTeam;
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
            EggHatchPanel.OnAnyClosed += OnPanelClosed;
        }

        private void OnDisable()
        {
            EggHatchPanel.OnAnyClosed -= OnPanelClosed;
        }

        private void OnDestroy()
        {
            if (Instance == this) Instance = null;
        }

        private void Start()
        {
            EnsureEventSystem();
            BuildUi();
            Refresh();
        }

        private void Update()
        {
            _refreshTimer += Time.deltaTime;
            if (_refreshTimer >= RefreshInterval)
            {
                _refreshTimer = 0f;
                if (_canvasGo != null && _canvasGo.activeSelf && _dialogs.Count == 0) Refresh();
            }
        }

        private void OnPanelClosed()
        {
            if (_canvasGo != null) _canvasGo.SetActive(true);
            Refresh();
        }

        // ─── UI ───────────────────────────────────────────────────────

        private void BuildUi()
        {
            var canvasGo = new GameObject("EggHub_Canvas", typeof(Canvas), typeof(CanvasScaler), typeof(GraphicRaycaster));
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

            var title = MakeText(_content, "\uD83E\uDD5A  Uova", 46, FontStyle.Bold, TextAnchor.MiddleCenter, Accent);
            var titleRt = title.rectTransform;
            titleRt.anchorMin = new Vector2(0f, 1f);
            titleRt.anchorMax = new Vector2(1f, 1f);
            titleRt.anchoredPosition = new Vector2(0f, -46f);
            titleRt.sizeDelta = new Vector2(0f, 90f);

            _summaryText = MakeText(_content, "", 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
            var sumRt = _summaryText.rectTransform;
            sumRt.anchorMin = new Vector2(0f, 1f);
            sumRt.anchorMax = new Vector2(1f, 1f);
            sumRt.anchoredPosition = new Vector2(0f, -120f);
            sumRt.sizeDelta = new Vector2(0f, 40f);

            // Toggle modalità schiusa (3D / AR)
            var modeRow = new GameObject("Mode", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            modeRow.transform.SetParent(_content, false);
            var mrt = modeRow.GetComponent<RectTransform>();
            mrt.anchorMin = new Vector2(0f, 1f);
            mrt.anchorMax = new Vector2(1f, 1f);
            mrt.anchoredPosition = new Vector2(0f, -186f);
            mrt.sizeDelta = new Vector2(0f, 60f);
            var mhlg = modeRow.GetComponent<HorizontalLayoutGroup>();
            mhlg.spacing = 10f;
            mhlg.childForceExpandWidth = true;

            _btnMode3d = MakeButton(modeRow.transform, "\U0001F4F1  Apertura 3D", 22, _hatchAr ? DarkBtn : Accent, () => SetMode(false));
            _btnModeAr = MakeButton(modeRow.transform, "\U0001F52E  Apertura AR", 22, _hatchAr ? Accent : DarkBtn, () => SetMode(true));
            _modeHintText = MakeText(_content, "", 16, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
            var hintRt = _modeHintText.rectTransform;
            hintRt.anchorMin = new Vector2(0f, 1f);
            hintRt.anchorMax = new Vector2(1f, 1f);
            hintRt.anchoredPosition = new Vector2(0f, -238f);
            hintRt.sizeDelta = new Vector2(0f, 34f);

            // Area scrollabile
            var viewport = new GameObject("Viewport", typeof(RectTransform), typeof(Image), typeof(Mask), typeof(ScrollRect));
            viewport.transform.SetParent(_content, false);
            var vrt = viewport.GetComponent<RectTransform>();
            vrt.anchorMin = new Vector2(0f, 0f);
            vrt.anchorMax = new Vector2(1f, 1f);
            vrt.offsetMin = new Vector2(8f, 140f);
            vrt.offsetMax = new Vector2(-8f, -292f);
            viewport.GetComponent<Image>().color = Color.clear;
            var mask = viewport.GetComponent<Mask>();
            mask.showMaskGraphic = false;

            var scrollContent = new GameObject("ScrollContent", typeof(RectTransform), typeof(VerticalLayoutGroup), typeof(ContentSizeFitter));
            scrollContent.transform.SetParent(viewport.transform, false);
            var srt = scrollContent.GetComponent<RectTransform>();
            srt.anchorMin = new Vector2(0f, 1f);
            srt.anchorMax = new Vector2(1f, 1f);
            srt.pivot = new Vector2(0.5f, 1f);
            srt.sizeDelta = new Vector2(0f, 0f);
            var svlg = scrollContent.GetComponent<VerticalLayoutGroup>();
            svlg.spacing = 10f;
            svlg.childForceExpandWidth = true;
            svlg.childForceExpandHeight = false;
            var scsf = scrollContent.GetComponent<ContentSizeFitter>();
            scsf.verticalFit = ContentSizeFitter.FitMode.PreferredSize;
            _scrollContent = scrollContent.transform;

            var scroll = viewport.GetComponent<ScrollRect>();
            scroll.content = srt;
            scroll.horizontal = false;
            scroll.vertical = true;
            scroll.movementType = ScrollRect.MovementType.Clamped;
            scroll.viewport = vrt;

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
            MakeButton(backRow.transform, "\uD83D\uDD1C  Esci", 26, DarkBtn, QuitToAndroid);

            UpdateModeButtons();
        }

        private void SetMode(bool ar)
        {
            _hatchAr = ar;
            UpdateModeButtons();
        }

        private void UpdateModeButtons()
        {
            if (_btnMode3d != null)
            {
                _btnMode3d.GetComponent<Image>().color = _hatchAr ? DarkBtn : Accent;
                _btnModeAr.GetComponent<Image>().color = _hatchAr ? Accent : DarkBtn;
            }
            if (_modeHintText != null)
            {
                _modeHintText.text = _hatchAr
                    ? "\U0001F52E  In AR l'uovo appare sul pavimento reale: inquadra il pavimento e tocca l'uovo per aprirlo."
                    : "\U0001F4F1  In 3D l'uovo fluttua davanti alla fotocamera: tocca l'uovo per aprirlo.";
            }
        }

        // ─── Refresh dati ─────────────────────────────────────────────

        private void Refresh()
        {
            string json = UnityBridge.GetEggHatchOverview();
            if (string.IsNullOrEmpty(json) || json == "{}") return;
            if (json == _lastOverviewJson && _scrollContent != null) return;
            _lastOverviewJson = json;

            EggHatchDefs.HatchOverview overview = null;
            try { overview = JsonUtility.FromJson<EggHatchDefs.HatchOverview>(json); }
            catch { return; }
            if (overview == null) return;

            Render(overview);
        }

        private void Render(EggHatchDefs.HatchOverview overview)
        {
            foreach (Transform child in _scrollContent) Destroy(child.gameObject);

            _summaryText.text =
                "\uD83D\uDED1 " + FormatKm(overview.totalKm) + "  \u2022  \uD83D\uDCAA " + overview.sessionSteps + " passi oggi  \u2022  " +
                "\uD83E\uDD5A " + overview.inventoryCount + "/" + overview.inventoryMax + "  \u2022  " +
                "\u2694\uFE0F Squadra " + overview.teamCount + "/" + overview.teamMax;

            // — Termoculle —
            SectionHeader("Termoculle");
            int freeCount = 0;
            var termocullas = overview.termocullas;
            if (termocullas != null)
            {
                foreach (var termo in termocullas)
                {
                    if (termo.status == "free") freeCount++;
                    TermoCullaCard(termo, overview);
                }
            }
            if (termocullas == null || termocullas.Length == 0)
            {
                var empty = MakeText(_scrollContent, "\uD83C\uDF21\uFE0F  Nessuna termoculla disponibile.", 22, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
                empty.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 60f);
            }

            // — Da schiudere —
            SectionHeader("Da schiudere (" + (overview.pendingEggs != null ? overview.pendingEggs.Length : 0) + ")");
            var pending = overview.pendingEggs;
            if (pending != null)
            {
                foreach (var p in pending) PendingEggCard(p, freeCount);
            }
            if (pending == null || pending.Length == 0)
            {
                var none = MakeText(_scrollContent, "\uD83E\uDD5A  Nessun uovo in attesa: catturali con la pesca e mettili in termoculla.", 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
                none.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 60f);
            }

            // — In schiusura —
            var active = overview.activeEggs;
            if (active != null && active.Length > 0)
            {
                SectionHeader("In schiusura");
                foreach (var a in active) ActiveEggCard(a);
            }

            // — Squadra —
            SectionHeader("Squadra (" + overview.teamCount + "/" + overview.teamMax + ")");
            RenderTeam();

            // — Schiusi di recente —
            var hatched = overview.hatchedEggs;
            if (hatched != null && hatched.Length > 0)
            {
                SectionHeader("Schiusi di recente");
                foreach (var h in hatched) HatchedCard(h);
            }
        }

        private void SectionHeader(string text)
        {
            var go = new GameObject("Section", typeof(RectTransform), typeof(Image));
            go.transform.SetParent(_scrollContent, false);
            go.GetComponent<Image>().color = new Color(0.93f, 0.32f, 0.16f, 0.12f);
            var rt = go.GetComponent<RectTransform>();
            rt.sizeDelta = new Vector2(0f, 64f);
            go.AddComponent<LayoutElement>().preferredHeight = 64f;
            var t = MakeText(go.transform, text, 24, FontStyle.Bold, TextAnchor.MiddleLeft, new Color(0.93f, 0.32f, 0.16f));
            var trt = t.rectTransform;
            trt.anchorMin = Vector2.zero;
            trt.anchorMax = Vector2.one;
            trt.offsetMin = new Vector2(20f, 0f);
            trt.offsetMax = new Vector2(-20f, 0f);
        }

        private void TermoCullaCard(EggHatchDefs.TermocullaInfo termo, EggHatchDefs.HatchOverview overview)
        {
            var card = new GameObject("Termo", typeof(RectTransform), typeof(Image));
            card.transform.SetParent(_scrollContent, false);
            card.GetComponent<Image>().color = CardColor;
            var rt = card.GetComponent<RectTransform>();
            rt.sizeDelta = new Vector2(0f, 118f);
            card.AddComponent<LayoutElement>().preferredHeight = 118f;

            var row = new GameObject("Row", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            row.transform.SetParent(card.transform, false);
            var rrt = row.GetComponent<RectTransform>();
            rrt.anchorMin = Vector2.zero;
            rrt.anchorMax = Vector2.one;
            rrt.offsetMin = new Vector2(16f, 8f);
            rrt.offsetMax = new Vector2(-16f, -8f);
            var rhlg = row.GetComponent<HorizontalLayoutGroup>();
            rhlg.spacing = 10f;
            rhlg.childForceExpandWidth = true;
            rhlg.childAlignment = TextAnchor.MiddleLeft;

            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(row.transform, false);
            var crt = col.GetComponent<RectTransform>();
            crt.sizeDelta = new Vector2(0f, 0f);
            var colLe = col.AddComponent<LayoutElement>();
            colLe.preferredWidth = 620f;
            colLe.flexibleWidth = 1f;
            var cvlg = col.GetComponent<VerticalLayoutGroup>();
            cvlg.spacing = 4f;
            cvlg.childForceExpandWidth = true;

            string statusText;
            Color statusColor;
            switch (termo.status)
            {
                case "hatching":
                    statusText = "\uD83C\uDF21\uFE0F  In schiusura";
                    statusColor = new Color(0.95f, 0.72f, 0.2f);
                    break;
                case "ready":
                    statusText = "\uD83C\uDF89  Uovo pronto!";
                    statusColor = Green;
                    break;
                case "broken":
                    statusText = "\uD83D\uDDD1\uFE0F  Termoculla rotta";
                    statusColor = new Color(0.8f, 0.3f, 0.3f);
                    break;
                default:
                    statusText = "\u2705  Libera";
                    statusColor = Green;
                    break;
            }

            var nameText = MakeText(crt, (termo.type == "base" ? "\U0001F9F1\uFE0F " : "\uD83C\uDF9F\uFE0F ") + termo.name, 24, FontStyle.Bold, TextAnchor.MiddleLeft, Color.white);
            nameText.horizontalOverflow = HorizontalWrapMode.Wrap;
            string extra = termo.isIllimitato ? "  \u267E\uFE0F illimitata" : "  \u2022  " + termo.usiRimanenti + " usi";
            MakeText(crt, statusText + extra, 19, FontStyle.Normal, TextAnchor.MiddleLeft, statusColor);

            // Azioni
            if (termo.status == "free")
            {
                MakeButton(row.transform, "Schiudi", 22, Accent, () => ShowPlaceDialog(termo, overview));
            }
            else if (termo.status == "ready")
            {
                MakeButton(row.transform, "Raccogli", 22, Green, () => Collect(termo, overview));
            }
        }

        private void PendingEggCard(EggHatchDefs.PendingEgg p, int freeCount)
        {
            var card = new GameObject("Pending", typeof(RectTransform), typeof(Image));
            card.transform.SetParent(_scrollContent, false);
            card.GetComponent<Image>().color = CardColor;
            var rt = card.GetComponent<RectTransform>();
            rt.sizeDelta = new Vector2(0f, 104f);
            card.AddComponent<LayoutElement>().preferredHeight = 104f;

            var row = new GameObject("Row", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            row.transform.SetParent(card.transform, false);
            var rrt = row.GetComponent<RectTransform>();
            rrt.anchorMin = Vector2.zero;
            rrt.anchorMax = Vector2.one;
            rrt.offsetMin = new Vector2(16f, 8f);
            rrt.offsetMax = new Vector2(-16f, -8f);
            var rhlg = row.GetComponent<HorizontalLayoutGroup>();
            rhlg.spacing = 10f;
            rhlg.childForceExpandWidth = true;
            rhlg.childAlignment = TextAnchor.MiddleLeft;

            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(row.transform, false);
            col.AddComponent<LayoutElement>().flexibleWidth = 1f;
            var cvlg = col.GetComponent<VerticalLayoutGroup>();
            cvlg.spacing = 4f;
            cvlg.childForceExpandWidth = true;

            string rname = p.rarity != null && !string.IsNullOrEmpty(p.rarity.name) ? p.rarity.name : EggHatchDefs.RarityName(p.rarityId);
            var t1 = MakeText(col.transform, EggHatchDefs.RarityEmoji(p.rarityId) + "  " + p.fantasyName, 23, FontStyle.Bold, TextAnchor.MiddleLeft, Color.white);
            t1.horizontalOverflow = HorizontalWrapMode.Wrap;
            MakeText(col.transform, rname + "  \u2022  " + p.distanceLabel + "  \u2022  " + p.xpReward + " XP", 18, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);

            if (freeCount > 0)
                MakeButton(row.transform, "\u27A1\uFE0F Termoculla", 20, Blue, () => PlaceInFirstFree(p));
        }

        private void ActiveEggCard(EggHatchDefs.ActiveEgg a)
        {
            var card = new GameObject("Active", typeof(RectTransform), typeof(Image));
            card.transform.SetParent(_scrollContent, false);
            card.GetComponent<Image>().color = CardColor;
            var rt = card.GetComponent<RectTransform>();
            rt.sizeDelta = new Vector2(0f, 156f);
            card.AddComponent<LayoutElement>().preferredHeight = 156f;

            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(card.transform, false);
            var crt = col.GetComponent<RectTransform>();
            crt.anchorMin = Vector2.zero;
            crt.anchorMax = Vector2.one;
            crt.offsetMin = new Vector2(16f, 8f);
            crt.offsetMax = new Vector2(-16f, -8f);
            var cvlg = col.GetComponent<VerticalLayoutGroup>();
            cvlg.spacing = 4f;
            cvlg.childForceExpandWidth = true;

            string rname = a.rarity != null && !string.IsNullOrEmpty(a.rarity.name) ? a.rarity.name : EggHatchDefs.RarityName(a.rarityId);
            var t1 = MakeText(col.transform, EggHatchDefs.RarityEmoji(a.rarityId) + "  " + a.fantasyName, 23, FontStyle.Bold, TextAnchor.MiddleLeft, Color.white);
            t1.horizontalOverflow = HorizontalWrapMode.Wrap;

            int pct = Mathf.Clamp(Mathf.RoundToInt(a.progress * 100f), 0, 100);
            string line = rname + "  \u2022  " + FormatKm(a.distanceWalked) + " / " + FormatKm(a.distanceRequired) + "  \u2022  " + pct + "%";
            if (a.isReady) line += "  \uD83C\uDF89";
            else line += "  \u2022  mancano " + FormatKm(a.remainingKm);
            MakeText(col.transform, line, 18, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);

            MakeProgressBar(col.transform, Mathf.Clamp01(a.progress));
        }

        private void RenderTeam()
        {
            string json = UnityBridge.GetEggInventory();
            if (string.IsNullOrEmpty(json) || json == "{}")
            {
                var t = MakeText(_scrollContent, "\u2694\uFE0F  Squadra vuota: seleziona fino a 3 uova dalla Borsa.", 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
                t.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 60f);
                return;
            }
            InventoryState inv = null;
            try { inv = JsonUtility.FromJson<InventoryState>(json); }
            catch { return; }
            if (inv == null || inv.eggs == null)
            {
                var t = MakeText(_scrollContent, "\u2694\uFE0F  Squadra vuota: seleziona fino a 3 uova dalla Borsa.", 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
                t.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 60f);
                return;
            }
            bool any = false;
            foreach (var e in inv.eggs)
            {
                if (!e.inBattleTeam) continue;
                any = true;
                TeamCard(e);
            }
            if (!any)
            {
                var t = MakeText(_scrollContent, "\u2694\uFE0F  Squadra vuota: seleziona fino a 3 uova dalla Borsa.", 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
                t.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 60f);
            }
        }

        private void TeamCard(EggItem e)
        {
            var card = new GameObject("Team", typeof(RectTransform), typeof(Image));
            card.transform.SetParent(_scrollContent, false);
            card.GetComponent<Image>().color = CardColor;
            var rt = card.GetComponent<RectTransform>();
            rt.sizeDelta = new Vector2(0f, 88f);
            card.AddComponent<LayoutElement>().preferredHeight = 88f;

            var row = new GameObject("Row", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            row.transform.SetParent(card.transform, false);
            var rrt = row.GetComponent<RectTransform>();
            rrt.anchorMin = Vector2.zero;
            rrt.anchorMax = Vector2.one;
            rrt.offsetMin = new Vector2(16f, 8f);
            rrt.offsetMax = new Vector2(-16f, -8f);
            var rhlg = row.GetComponent<HorizontalLayoutGroup>();
            rhlg.spacing = 10f;
            rhlg.childForceExpandWidth = true;
            rhlg.childAlignment = TextAnchor.MiddleLeft;

            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(row.transform, false);
            col.AddComponent<LayoutElement>().flexibleWidth = 1f;
            var cvlg = col.GetComponent<VerticalLayoutGroup>();
            cvlg.spacing = 2f;
            cvlg.childForceExpandWidth = true;

            string rname = EggHatchDefs.RarityName(e.rarityId);
            var t1 = MakeText(col.transform, EggHatchDefs.RarityEmoji(e.rarityId) + "  " + e.fantasyName, 22, FontStyle.Bold, TextAnchor.MiddleLeft, Color.white);
            t1.horizontalOverflow = HorizontalWrapMode.Wrap;
            MakeText(col.transform, rname + "  \u2022  potenza " + e.power, 18, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
            MakeText(row.transform, "\u2694\uFE0F Squadra", 18, FontStyle.Normal, TextAnchor.MiddleCenter, Green);
        }

        private void HatchedCard(EggHatchDefs.HatchedEggEntry h)
        {
            var card = new GameObject("Hatched", typeof(RectTransform), typeof(Image));
            card.transform.SetParent(_scrollContent, false);
            card.GetComponent<Image>().color = CardColor;
            var rt = card.GetComponent<RectTransform>();
            rt.sizeDelta = new Vector2(0f, 78f);
            card.AddComponent<LayoutElement>().preferredHeight = 78f;

            var row = new GameObject("Row", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            row.transform.SetParent(card.transform, false);
            var rrt = row.GetComponent<RectTransform>();
            rrt.anchorMin = Vector2.zero;
            rrt.anchorMax = Vector2.one;
            rrt.offsetMin = new Vector2(16f, 8f);
            rrt.offsetMax = new Vector2(-16f, -8f);
            var rhlg = row.GetComponent<HorizontalLayoutGroup>();
            rhlg.spacing = 10f;
            rhlg.childForceExpandWidth = true;
            rhlg.childAlignment = TextAnchor.MiddleLeft;

            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(row.transform, false);
            col.AddComponent<LayoutElement>().flexibleWidth = 1f;
            var cvlg = col.GetComponent<VerticalLayoutGroup>();
            cvlg.spacing = 2f;
            cvlg.childForceExpandWidth = true;

            var t1 = MakeText(col.transform, h.emoji + "  " + h.displayName, 22, FontStyle.Bold, TextAnchor.MiddleLeft, Color.white);
            t1.horizontalOverflow = HorizontalWrapMode.Wrap;
            MakeText(col.transform, "\uD83C\uDFF0\uFE0F Liv " + h.level + "  \u2022  " + EggHatchDefs.RarityName(h.sourceRarityId), 18, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
        }

        // ─── Azioni ───────────────────────────────────────────────────

        private void ShowPlaceDialog(EggHatchDefs.TermocullaInfo termo, EggHatchDefs.HatchOverview overview)
        {
            var overlay = new GameObject("PlaceDialog", typeof(RectTransform), typeof(Image));
            overlay.transform.SetParent(_canvasGo.transform, false);
            var ort = overlay.GetComponent<RectTransform>();
            ort.anchorMin = Vector2.zero;
            ort.anchorMax = Vector2.one;
            ort.offsetMin = Vector2.zero;
            ort.offsetMax = Vector2.zero;
            overlay.GetComponent<Image>().color = new Color(0.02f, 0.01f, 0.08f, 0.85f);
            overlay.AddComponent<Button>().onClick.AddListener(() => CloseDialog(overlay));
            _dialogs.Add(overlay);

            var panel = new GameObject("DialogBox", typeof(RectTransform), typeof(Image));
            panel.transform.SetParent(overlay.transform, false);
            panel.GetComponent<Image>().color = CardColor;
            var prt = panel.GetComponent<RectTransform>();
            prt.anchorMin = new Vector2(0.06f, 0.16f);
            prt.anchorMax = new Vector2(0.94f, 0.78f);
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
            vlg.spacing = 10f;
            vlg.childForceExpandWidth = true;

            MakeText(crt, "\uD83C\uDF21\uFE0F  " + termo.name + "\nQuale uovo mettere in termoculla?", 26, FontStyle.Bold, TextAnchor.MiddleCenter, Accent);

            var pending = overview.pendingEggs;
            if (pending != null && pending.Length > 0)
            {
                foreach (var p in pending)
                {
                    string label = EggHatchDefs.RarityEmoji(p.rarityId) + "  " + p.fantasyName + "  \u2022  " + p.distanceLabel;
                    MakeButton(crt, label, 22, Blue, () => PlacePending(p, termo, overlay));
                }
            }
            else
            {
                MakeText(crt, "Nessun uovo da schiudere.\nCattura uova con la pesca: compariranno qui.", 22, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
            }
            MakeButton(crt, "\u274C  Chiudi", 22, DarkBtn, () => CloseDialog(overlay));
        }

        private void PlacePending(EggHatchDefs.PendingEgg p, EggHatchDefs.TermocullaInfo termo, GameObject overlay)
        {
            bool ok = UnityBridge.StartHatch(p.istanzaId, termo.id);
            CloseDialog(overlay);
            if (ok)
            {
                UnityBridge.ShowToast("Uovo in schiusura: " + termo.name);
                _lastOverviewJson = "";
                Refresh();
            }
            else
            {
                UnityBridge.ShowToast("Impossibile avviare la schiusa.");
            }
        }

        private void PlaceInFirstFree(EggHatchDefs.PendingEgg p)
        {
            var termo = FindFirstFree();
            if (termo == null)
            {
                UnityBridge.ShowToast("Nessuna termoculla libera.");
                return;
            }
            PlacePending(p, termo, null);
        }

        private EggHatchDefs.TermocullaInfo FindFirstFree()
        {
            string json = UnityBridge.GetEggHatchOverview();
            if (string.IsNullOrEmpty(json) || json == "{}") return null;
            EggHatchDefs.HatchOverview overview = null;
            try { overview = JsonUtility.FromJson<EggHatchDefs.HatchOverview>(json); }
            catch { return null; }
            if (overview == null || overview.termocullas == null) return null;
            foreach (var t in overview.termocullas)
            {
                if (t.status == "free") return t;
            }
            return null;
        }

        private void Collect(EggHatchDefs.TermocullaInfo termo, EggHatchDefs.HatchOverview overview)
        {
            var activeEgg = FindActiveEgg(overview, termo);
            if (activeEgg == null)
            {
                UnityBridge.ShowToast("Uovo non trovato.");
                return;
            }
            string result = UnityBridge.HatchReadyEgg(activeEgg.istanzaId);
            if (string.IsNullOrEmpty(result) || result == "{}")
            {
                UnityBridge.ShowToast("Nessun uovo pronto da raccogliere.");
                return;
            }
            EggHatchDefs.HatchResult data = null;
            try { data = JsonUtility.FromJson<EggHatchDefs.HatchResult>(result); }
            catch { data = null; }
            if (data == null)
            {
                UnityBridge.ShowToast("Errore nella raccolta.");
                return;
            }
            OpenHatchPanel(data);
        }

        private EggHatchDefs.ActiveEgg FindActiveEgg(EggHatchDefs.HatchOverview overview, EggHatchDefs.TermocullaInfo termo)
        {
            if (overview.activeEggs == null) return null;
            foreach (var a in overview.activeEggs)
            {
                if (a.termocullaId == termo.id) return a;
            }
            return null;
        }

        private void OpenHatchPanel(EggHatchDefs.HatchResult data)
        {
            if (_canvasGo != null) _canvasGo.SetActive(false);
            var go = new GameObject("EggHatchPanel");
            var panel = go.AddComponent<EggHatchPanel>();
            panel.Setup(data, _hatchAr);
        }

        private void QuitToHome()
        {
            UnityBridge.SendMessageToAndroid("ExitUova", "{}");
            UnityBridge.QuitToAndroid();
        }

        private void QuitToAndroid()
        {
            UnityBridge.QuitToAndroid();
        }

        private void CloseDialog(GameObject overlay)
        {
            if (overlay != null) _dialogs.Remove(overlay);
            if (overlay != null) Destroy(overlay);
        }

        // ─── Helper UI ────────────────────────────────────────────────

        private void MakeProgressBar(Transform parent, float progress)
        {
            var barGo = new GameObject("Bar", typeof(RectTransform), typeof(Image));
            barGo.transform.SetParent(parent, false);
            var brt = barGo.GetComponent<RectTransform>();
            brt.sizeDelta = new Vector2(0f, 18f);
            barGo.GetComponent<Image>().color = new Color(0.05f, 0.04f, 0.13f, 0.9f);

            var fillGo = new GameObject("Fill", typeof(RectTransform), typeof(Image));
            fillGo.transform.SetParent(barGo.transform, false);
            var frt = fillGo.GetComponent<RectTransform>();
            frt.anchorMin = Vector2.zero;
            frt.anchorMax = new Vector2(1f, 1f);
            frt.offsetMin = Vector2.zero;
            frt.offsetMax = Vector2.zero;
            var fill = fillGo.GetComponent<Image>();
            fill.color = Accent;
            fill.type = Image.Type.Filled;
            fill.fillMethod = Image.FillMethod.Horizontal;
            fill.fillAmount = Mathf.Clamp01(progress);
        }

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

        private Button MakeButton(Transform parent, string text, int size, Color color, UnityEngine.Events.UnityAction onClick)
        {
            var go = new GameObject("Button", typeof(RectTransform), typeof(Image), typeof(Button));
            go.transform.SetParent(parent, false);
            var rect = go.GetComponent<RectTransform>();
            rect.sizeDelta = new Vector2(220f, 72f);
            go.GetComponent<Image>().color = color;
            var btn = go.GetComponent<Button>();
            var colors = btn.colors;
            colors.normalColor = Color.white;
            colors.highlightedColor = new Color(0.8f, 0.8f, 0.8f);
            btn.colors = colors;
            var le = go.AddComponent<LayoutElement>();
            le.preferredHeight = 72f;
            le.preferredWidth = 220f;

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
            t.horizontalOverflow = HorizontalWrapMode.Wrap;

            btn.onClick.AddListener(onClick);
            return btn;
        }

        public static string FormatKm(float km)
        {
            if (km >= 1000f) return (km / 1000f).ToString("0.#") + " km";
            if (km >= 1f) return km.ToString("0.#") + " km";
            return Mathf.RoundToInt(km * 1000f) + " m";
        }

        public static void EnsureEventSystem()
        {
            if (EventSystem.current != null) return;
            new GameObject("EventSystem", typeof(EventSystem), typeof(StandaloneInputModule));
        }
    }
}
