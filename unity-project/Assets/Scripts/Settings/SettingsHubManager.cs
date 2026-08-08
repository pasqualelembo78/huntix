using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using System.Collections.Generic;
using Huntix.Bridge;

namespace Huntix.Settings
{
    /// <summary>
    /// ⚙️ Hub Gestionale in Unity (Fase 5).
    /// Una sola schermata con tab per: Profilo, Impostazioni, Codex, Streak,
    /// Missioni, Borsa, Altro (legale/aiuto). Ogni tab legge i dati via bridge
    /// sincrono locale (SharedPreferences/manager) e ricarica ogni pochi secondi.
    /// - Profilo: stats, MVC, check-in giornaliero, rinomina.
    /// - Impostazioni: suoni/musica/notifiche (huntix_settings) + logout.
    /// - Codex: creature per rarità con conteggi possedute/schiuse.
    /// - Streak: contatore + riscossione giornaliera + scudo.
    /// - Missioni: ricerca daily/weekly con riscossione premi.
    /// - Borsa: creature possedute (SurpriseManager) con "Fidato".
    /// - Altro: legale/aiuto/versioni.
    /// La modalità Unity (mode) decide il tab iniziale: profilo, impostazioni,
    /// codex, streak, missioni, borsa, altro.
    /// </summary>
    public class SettingsHubManager : MonoBehaviour
    {
        public static SettingsHubManager Instance { get; private set; }

        private static readonly string[] TabIds =
        { "profilo", "impostazioni", "codex", "streak", "missioni", "borsa", "altro" };
        private static readonly string[] TabLabels =
        { "\U0001F464 Profilo", "\u2699\uFE0F Impost.", "\U0001F4D2 Codex", "\U0001F525 Streak", "\U0001F4CB Missioni", "\uD83C\uDF92 Borsa", "\u2696\uFE0F Altro" };

        private GameObject _canvasGo;
        private RectTransform _content;
        private Transform _scrollContent;
        private Text _summaryText;
        private readonly List<Button> _tabButtons = new List<Button>();
        private int _tab;
        private string _lastJson = "";
        private float _refreshTimer;
        private const float RefreshInterval = 3f;
        private readonly List<GameObject> _dialogs = new List<GameObject>();

        private static readonly Color Accent = new Color(0.93f, 0.32f, 0.16f);
        private static readonly Color CardColor = new Color(0.10f, 0.08f, 0.24f, 0.95f);
        private static readonly Color SubColor = new Color(0.75f, 0.75f, 0.85f);
        private static readonly Color Blue = new Color(0.30f, 0.45f, 0.9f);
        private static readonly Color Green = new Color(0.16f, 0.55f, 0.3f);
        private static readonly Color Red = new Color(0.8f, 0.3f, 0.3f);
        private static readonly Color DarkBtn = new Color(0.20f, 0.18f, 0.4f);

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
        }

        private void OnDestroy()
        {
            if (Instance == this) Instance = null;
        }

        private void Start()
        {
            EnsureEventSystem();
            _tab = InitialTabFromMode();
            BuildUi();
            Refresh();
        }

        private int InitialTabFromMode()
        {
            string mode = UnityBridge.GetMode();
            for (int i = 0; i < TabIds.Length; i++)
            {
                if (mode == TabIds[i]) return i;
            }
            return 0;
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

        private void Refresh()
        {
            if (_scrollContent == null) return;
            // Il tab "Altro" non ha dati dal bridge: lo renderizza direttamente.
            if (_tab == 6)
            {
                if (_lastJson == "altro") return;
                _lastJson = "altro";
                RenderActiveTab("{}");
                return;
            }
            string json = FetchActiveTab();
            if (string.IsNullOrEmpty(json) || json == "{}") return;
            if (json == _lastJson) return;
            _lastJson = json;
            RenderActiveTab(json);
        }

        private string FetchActiveTab()
        {
            switch (_tab)
            {
                case 0: return UnityBridge.GetProfileState();
                case 1: return UnityBridge.GetSettingsState();
                case 2: return UnityBridge.GetCodexState();
                case 3: return UnityBridge.GetStreakState();
                case 4: return UnityBridge.GetMissionState();
                case 5: return UnityBridge.GetBagState();
                default: return "";
            }
        }

        // ─── UI ───────────────────────────────────────────────────────

        private void BuildUi()
        {
            var canvasGo = new GameObject("SettingsHub_Canvas", typeof(Canvas), typeof(CanvasScaler), typeof(GraphicRaycaster));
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

            var title = MakeText(_content, "\u2699\uFE0F  Gestione", 46, FontStyle.Bold, TextAnchor.MiddleCenter, Accent);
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

            // Tab bar (sotto il titolo)
            var tabRow = new GameObject("Tabs", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            tabRow.transform.SetParent(_content, false);
            var trt = tabRow.GetComponent<RectTransform>();
            trt.anchorMin = new Vector2(0f, 1f);
            trt.anchorMax = new Vector2(1f, 1f);
            trt.anchoredPosition = new Vector2(0f, -186f);
            trt.sizeDelta = new Vector2(0f, 72f);
            var thlg = tabRow.GetComponent<HorizontalLayoutGroup>();
            thlg.spacing = 6f;
            thlg.childForceExpandWidth = true;
            thlg.childAlignment = TextAnchor.MiddleCenter;

            for (int i = 0; i < TabLabels.Length; i++)
            {
                int idx = i;
                var btn = MakeTabButton(tabRow.transform, TabLabels[i]);
                btn.onClick.AddListener(() => SetTab(idx));
                _tabButtons.Add(btn);
            }

            // Area scrollabile
            var viewport = new GameObject("Viewport", typeof(RectTransform), typeof(Image), typeof(Mask), typeof(ScrollRect));
            viewport.transform.SetParent(_content, false);
            var vrt = viewport.GetComponent<RectTransform>();
            vrt.anchorMin = new Vector2(0f, 0f);
            vrt.anchorMax = new Vector2(1f, 1f);
            vrt.offsetMin = new Vector2(8f, 140f);
            vrt.offsetMax = new Vector2(-8f, -278f);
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

            UpdateTabColors();
        }

        private void SetTab(int idx)
        {
            _tab = idx;
            _lastJson = "";
            UpdateTabColors();
            Refresh();
        }

        private void UpdateTabColors()
        {
            for (int i = 0; i < _tabButtons.Count; i++)
            {
                if (_tabButtons[i] != null)
                    _tabButtons[i].GetComponent<Image>().color = i == _tab ? Accent : DarkBtn;
            }
            _summaryText.text = TabLabels[_tab] + "  \u2022  " + _lastJson.Length + " B";
        }

        // ─── Render tab ───────────────────────────────────────────────

        private void RenderActiveTab(string json)
        {
            foreach (Transform child in _scrollContent) Destroy(child.gameObject);
            switch (_tab)
            {
                case 0: RenderProfile(json); break;
                case 1: RenderSettings(json); break;
                case 2: RenderCodex(json); break;
                case 3: RenderStreak(json); break;
                case 4: RenderMissions(json); break;
                case 5: RenderBag(json); break;
                case 6: RenderAltro(); break;
            }
        }

        private SettingsDefs.ProfileState ParseProfile(string json)
        {
            try { return JsonUtility.FromJson<SettingsDefs.ProfileState>(json); }
            catch { return null; }
        }

        private void RenderProfile(string json)
        {
            var p = ParseProfile(json);
            if (p == null)
            {
                var t = MakeText(_scrollContent, "\u274C  Profilo non disponibile.", 22, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
                t.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 60f);
                return;
            }

            _summaryText.text = p.name + "  \u2022  Lv." + p.level + "  \u2022  " + (p.mvcBalanceText ?? p.mvcBalance.ToString());

            var header = CardStart(150);
            var col = CardCol(header);
            var t1 = MakeText(col, p.name, 30, FontStyle.Bold, TextAnchor.MiddleLeft, Color.white);
            t1.horizontalOverflow = HorizontalWrapMode.Wrap;
            MakeText(col, "\u2B50 Lv." + p.level + "  \u2022  " + p.xpProgressInLevel + " / " + p.xpNeededForNextLevel + " XP (" + p.levelProgressPercent + "%)", 20, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
            MakeProgressBar(col, Mathf.Clamp01(p.levelProgressPercent / 100f));
            var row = CardRow(header, 0);
            var s1 = MakeText(row, "\u2694\uFE0F Potenza " + p.power + "\n\uD83D\uDCAA Forza " + p.strength, 20, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
            s1.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 0f);
            var s2 = MakeText(row, "\uD83D\uDC8E Gemme " + p.gems + "\n\u26A1 Energia " + p.energy, 20, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
            s2.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 0f);

            var mvcCard = CardStart(120);
            var mvcCol = CardCol(mvcCard);
            var t2 = MakeText(mvcCol, "\uD83D\uDCB0 MVC: " + (p.mvcBalanceText ?? p.mvcBalance.ToString()), 26, FontStyle.Bold, TextAnchor.MiddleLeft, new Color(0.95f, 0.72f, 0.2f));
            t2.horizontalOverflow = HorizontalWrapMode.Wrap;
            MakeText(mvcCol, "Totale guadagnati: " + p.totalMvcEarned + "  \u2022  Uova: " + p.eggsFound + "  \u2022  Allenamenti: " + p.gymTrainings, 18, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
            var mvcRow = CardRow(mvcCard, 0);
            MakeButton(mvcRow, "\uD83D\uDCC5  Check-in (" + (p.canCheckInToday ? "+5 MVC" : "fatto") + ")", 20, p.canCheckInToday ? Green : DarkBtn, () => DoCheckIn());

            var infoCard = CardStart(110);
            var infoCol = CardCol(infoCard);
            MakeText(infoCol, "\uD83D\uDCCA Statistiche", 22, FontStyle.Bold, TextAnchor.MiddleLeft, Accent);
            MakeText(infoCol, "Login totali: " + p.totalLoginDays + " giorni  \u2022  XP settimana: " + p.weeklyXp + "\nSesso: " + SettingsDefs.GenderLabel(p.playerGender) + "  \u2022  Squadra: " + (string.IsNullOrEmpty(p.teamId) ? "nessuna" : p.teamId), 18, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);

            var renameRow = CardRow(CardStart(100), 0);
            MakeButton(renameRow, "\u270F\uFE0F  Rinomina", 22, Blue, () => ShowRenameDialog(p.name));
            MakeButton(renameRow, "\uD83D\uDD1C  Esci dal gioco", 22, Red, () => { QuitToAndroid(); });
        }

        private void DoCheckIn()
        {
            string res = UnityBridge.DoDailyCheckIn();
            var r = Parse<SettingsDefs.SimpleResult>(res);
            if (r != null && r.success)
            {
                UnityBridge.ShowToast("Check-in: +" + r.mvc + " MVC");
                _lastJson = "";
                Refresh();
            }
            else UnityBridge.ShowToast("Check-in già effettuato.");
        }

        private void RenderSettings(string json)
        {
            var s = Parse<SettingsDefs.SettingsState>(json);
            if (s == null) return;

            _summaryText.text = "Impostazioni  \u2022  audio e notifiche";
            SectionHeader("Audio & Notifiche");
            ToggleCard("\U0001F50A Suoni", s.sound, val => ApplySetting("sound", val));
            ToggleCard("\U0001F3B5 Musica", s.music, val => ApplySetting("music", val));
            ToggleCard("\U0001F514 Notifiche", s.notifications, val => ApplySetting("notifications", val));

            SectionHeader("Account & Privacy");
            var row = CardRow(CardStart(100), 0);
            MakeButton(row, "\U0001F464  Profilo", 22, Blue, () => SetTab(0));
            MakeButton(row, "\uD83D\uDDD1\uFE0F  Logout", 22, Red, () => ShowLogoutDialog());

            SectionHeader("Sessione");
            var leg = MakeText(_scrollContent, "\u26A0\uFE0F  Il logout chiude la sessione e pulisce i dati locali.\nPuoi sempre riaccedere dal Login.", 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
            leg.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 80f);
        }

        private void ApplySetting(string key, bool val)
        {
            bool ok = UnityBridge.SetSettingsState("{\"" + key + "\":" + (val ? "true" : "false") + "}");
            UnityBridge.ShowToast(ok ? "Impostazione salvata" : "Errore salvataggio");
        }

        private void ToggleCard(string label, bool value, System.Action<bool> onToggle)
        {
            var card = CardStart(96);
            var row = CardRow(card, 0);
            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(row.transform, false);
            col.AddComponent<LayoutElement>().flexibleWidth = 1f;
            var cvlg = col.GetComponent<VerticalLayoutGroup>();
            cvlg.spacing = 2f;
            cvlg.childForceExpandWidth = true;
            var t = MakeText(col.transform, label, 24, FontStyle.Bold, TextAnchor.MiddleLeft, Color.white);
            t.horizontalOverflow = HorizontalWrapMode.Wrap;
            MakeButton(row.transform, value ? "\u2705  Attivo" : "\u26D4  Spento", 20, value ? Green : DarkBtn, () => onToggle(!value));
        }

        private void RenderCodex(string json)
        {
            var c = Parse<SettingsDefs.CodexState>(json);
            if (c == null || c.creatures == null) return;

            int ownedTotal = 0;
            if (c.rarities != null) foreach (var r in c.rarities) ownedTotal += r.ownedCount;
            _summaryText.text = "Codex  \u2022  " + c.creatures.Length + " creature  \u2022  " + ownedTotal + " possedute";

            string currentRarity = "";
            if (c.rarities != null)
            {
                foreach (var r in c.rarities)
                {
                    if (r.ownedCount > 0)
                    {
                        SectionHeader(r.emoji + "  " + r.name + "  \u2022  " + r.ownedCount + " possedute");
                        currentRarity = r.id;
                        foreach (var cr in c.creatures)
                        {
                            if (cr.rarityId != r.id) continue;
                            CreatureRow(cr);
                        }
                    }
                }
            }
            bool hasUnowned = false;
            foreach (var cr in c.creatures)
            {
                if (cr.locked) { hasUnowned = true; break; }
            }
            if (hasUnowned)
            {
                SectionHeader("\U0001F512  Da scoprire");
                foreach (var cr in c.creatures)
                {
                    if (cr.locked) CreatureRow(cr);
                }
            }
            if (currentRarity == "" && !hasUnowned && c.creatures.Length > 0)
            {
                SectionHeader("\U0001F4D2  Tutte le creature");
                foreach (var cr in c.creatures) CreatureRow(cr);
            }
        }

        private void CreatureRow(SettingsDefs.CodexCreature cr)
        {
            var card = CardStart(86);
            var row = CardRow(card, 0);
            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(row.transform, false);
            col.AddComponent<LayoutElement>().flexibleWidth = 1f;
            var cvlg = col.GetComponent<VerticalLayoutGroup>();
            cvlg.spacing = 2f;
            cvlg.childForceExpandWidth = true;
            var t = MakeText(col.transform, cr.emoji + "  " + cr.name, 22, FontStyle.Bold, TextAnchor.MiddleLeft, cr.locked ? SubColor : Color.white);
            t.horizontalOverflow = HorizontalWrapMode.Wrap;
            string sub = cr.locked ? "\U0001F512  Non ancora scoperta" : "\U0001F393 " + cr.ownedCount + " possedute  \u2022  \U0001F41E " + cr.hatchedCount + " schiuse";
            MakeText(col.transform, sub, 18, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
            MakeText(row.transform, cr.locked ? "\U0001F512" : "\u2705", 22, FontStyle.Normal, TextAnchor.MiddleCenter, cr.locked ? SubColor : Green);
        }

        private void RenderStreak(string json)
        {
            var s = Parse<SettingsDefs.StreakState>(json);
            if (s == null) return;

            _summaryText.text = "Streak  \u2022  " + s.currentStreak + " giorni";
            var header = CardStart(160);
            var col = CardCol(header);
            MakeText(col, "\U0001F525  " + s.currentStreak + " giorni", 40, FontStyle.Bold, TextAnchor.MiddleCenter, new Color(0.95f, 0.72f, 0.2f));
            string next = s.isMilestone ? "\uD83C\uDFC6 Giorno traguardo!" : "Prossimo: " + s.todayLabel + " (" + s.todayReward + " MVC)";
            MakeText(col, s.todayClaimed ? "\u2705  Riscosso oggi  \u2022  " + next : "\U0001F3AF  Riscuoti oggi: " + s.todayLabel + "  \u2022  +" + s.todayReward + " MVC", 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
            var row = CardRow(header, 0);
            MakeButton(row, "\uD83C\uDF81  Riscuoti", 24, s.canClaimToday ? Green : DarkBtn, () => ClaimStreakPressed());
            MakeText(row.transform, "\uD83D\uDEE1\uFE0F Scudi: " + s.shieldsAvailable, 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);

            SectionHeader("Record e dettagli");
            var rec = CardStart(100);
            var recCol = CardCol(rec);
            MakeText(recCol, "\uD83C\uDFC6 Record: " + s.longestStreak + " giorni  \u2022  Riscossioni totali: " + s.totalClaims, 20, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
            MakeText(recCol, "Giorni riscossi: " + (s.claimedDays != null ? string.Join(" \u2022 ", System.Array.ConvertAll(s.claimedDays, d => d.ToString())) : ""), 18, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);

            SectionHeader("Calendario 30 giorni");
            var grid = new GameObject("Days", typeof(RectTransform), typeof(GridLayoutGroup));
            grid.transform.SetParent(_scrollContent, false);
            var grt = grid.GetComponent<RectTransform>();
            grt.sizeDelta = new Vector2(0f, 620f);
            grid.AddComponent<LayoutElement>().preferredHeight = 620f;
            var glg = grid.GetComponent<GridLayoutGroup>();
            glg.cellSize = new Vector2(74f, 74f);
            glg.spacing = new Vector2(6f, 6f);
            glg.constraint = GridLayoutGroup.Constraint.FixedColumnCount;
            glg.constraintCount = 5;
            glg.childAlignment = TextAnchor.UpperLeft;
            var claimed = s.claimedDays != null ? s.claimedDays : new int[0];
            for (int d = 1; d <= 30; d++)
            {
                bool c = System.Array.IndexOf(claimed, d) >= 0;
                var cell = new GameObject("Day", typeof(RectTransform), typeof(Image));
                cell.transform.SetParent(grid.transform, false);
                cell.GetComponent<Image>().color = c ? new Color(0.95f, 0.72f, 0.2f, 0.25f) : new Color(0.10f, 0.08f, 0.24f, 0.95f);
                bool milestone = d % 7 == 0;
                MakeText(cell.transform, (milestone ? "\uD83C\uDFC6 " : "") + d, 20, milestone ? FontStyle.Bold : FontStyle.Normal, TextAnchor.MiddleCenter, c ? new Color(0.95f, 0.72f, 0.2f) : SubColor);
            }
        }

        private void ClaimStreakPressed()
        {
            string res = UnityBridge.ClaimStreak();
            var r = Parse<SettingsDefs.SimpleResult>(res);
            if (r != null && r.success)
            {
                UnityBridge.ShowToast("Streak riscosso: +" + r.mvc + " MVC");
                _lastJson = "";
                Refresh();
            }
            else UnityBridge.ShowToast("Streak già riscosso oggi.");
        }

        private void RenderMissions(string json)
        {
            var m = Parse<SettingsDefs.MissionState>(json);
            if (m == null) return;

            _summaryText.text = "Missioni  \u2022  " + m.totalCompleted + " completate";
            SectionHeader("\U0001F4C5  Daily");
            int dailyDone = 0;
            if (m.daily != null)
            {
                foreach (var t in m.daily)
                {
                    MissionRow(t);
                    if (t.claimed) dailyDone++;
                }
            }
            if (m.daily == null || m.daily.Length == 0)
                EmptyNote("Nessuna missione daily attiva.");
            SectionHeader("\U0001F4C6  Weekly");
            if (m.weekly != null)
            {
                foreach (var t in m.weekly) MissionRow(t);
            }
            if (m.weekly == null || m.weekly.Length == 0)
                EmptyNote("Nessuna missione weekly attiva.");
        }

        private void MissionRow(SettingsDefs.MissionTask t)
        {
            var card = CardStart(118);
            var col = CardCol(card);
            var t1 = MakeText(col, t.emoji + "  " + t.title, 22, FontStyle.Bold, TextAnchor.MiddleLeft, t.claimed ? SubColor : Color.white);
            t1.horizontalOverflow = HorizontalWrapMode.Wrap;
            string sub = t.claimed ? "\u2705  Completata" : (t.isComplete ? "\uD83C\uDF89  Pronta per il premio!" : t.progress + " / " + t.target);
            MakeText(col, sub + "  \u2022  +" + t.rewardMvc + " MVC" + (t.rewardXp > 0 ? "  \u2022  +" + t.rewardXp + " XP" : ""), 18, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
            if (!t.claimed) MakeProgressBar(col, Mathf.Clamp01(t.target <= 0 ? 0f : (float)t.progress / t.target));
            var row = CardRow(card, 0);
            MakeButton(row.transform, t.claimed ? "\u2705" : (t.isComplete ? "\U0001F381  Riscuoti" : "\u23F3"), 20, t.isComplete && !t.claimed ? Green : DarkBtn, () => ClaimMissionPressed(t.id));
        }

        private void ClaimMissionPressed(string taskId)
        {
            string res = UnityBridge.ClaimMission(taskId);
            var r = Parse<SettingsDefs.SimpleResult>(res);
            if (r != null && r.success)
            {
                UnityBridge.ShowToast("Premio: +" + r.mvc + " MVC, +" + r.xp + " XP");
                _lastJson = "";
                Refresh();
            }
            else UnityBridge.ShowToast("Missione non completata.");
        }

        private void RenderBag(string json)
        {
            var b = Parse<SettingsDefs.BagState>(json);
            if (b == null || b.items == null) return;

            _summaryText.text = "Borsa  \u2022  " + b.count + " creature";
            if (b.items.Length == 0)
            {
                EmptyNote("\uD83C\uDF92  Borsa vuota: schiudi uova e cattura creature per riempirla.");
                return;
            }
            foreach (var it in b.items)
            {
                var card = CardStart(118);
                var col = CardCol(card);
                var t1 = MakeText(col, it.emoji + "  " + (string.IsNullOrEmpty(it.nickname) ? it.name : it.nickname), 22, FontStyle.Bold, TextAnchor.MiddleLeft, Color.white);
                t1.horizontalOverflow = HorizontalWrapMode.Wrap;
                string tag = it.fidato ? "  \u2B50 FIDATO" : "";
                MakeText(col, it.rarityName + tag + "  \u2022  Lv." + it.level + "  \u2022  HP " + it.hp + "  ATK " + it.attack + "  DEF " + it.defense + "  VEL " + it.speed, 17, FontStyle.Normal, TextAnchor.MiddleLeft, SubColor);
                var row = CardRow(card, 0);
                MakeButton(row.transform, it.fidato ? "\u2B50  Fidato" : "\u2714\uFE0F  Scegli fidato", 20, it.fidato ? new Color(0.95f, 0.72f, 0.2f) : Blue, () => SetFidatoPressed(it.id));
            }
        }

        private void SetFidatoPressed(string ownedId)
        {
            bool ok = UnityBridge.SetFidato(ownedId);
            UnityBridge.ShowToast(ok ? "Creatura fidato aggiornata" : "Errore");
            _lastJson = "";
            Refresh();
        }

        private void RenderAltro()
        {
            _summaryText.text = "Altro  \u2022  legale e aiuto";
            SectionHeader("\u2696\uFE0F  Legale");
            var legal = MakeText(_scrollContent, "Huntix — app educativa.\nDati e statistiche salvati localmente sul dispositivo; la chat, gli amici, le squadre e le classifiche richiedono la connessione ai servizi Firebase.", 20, FontStyle.Normal, TextAnchor.UpperLeft, SubColor);
            legal.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 140f);
            SectionHeader("\u2753  Aiuto");
            var help = MakeText(_scrollContent, "\u2022 Pesca le uova in Esplora con la pesca AR.\n\u2022 Mettile in termocolla e cammina per farle schiudere.\n\u2022 Allenati, completa missioni e costruisci la tua squadra.\n\u2022 Per assistenza scrivi a support@huntix.app.", 20, FontStyle.Normal, TextAnchor.UpperLeft, Color.white);
            help.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 180f);
            SectionHeader("\U0001F4F1  Versione");
            var ver = MakeText(_scrollContent, "Huntix Unity \u2022 build 2026.08.08\nSolo bridge dati locali: le sezioni social sono in coda.", 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
            ver.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 90f);
        }

        // ─── Dialog ───────────────────────────────────────────────────

        private void ShowRenameDialog(string current)
        {
            var overlay = new GameObject("RenameDialog", typeof(RectTransform), typeof(Image));
            overlay.transform.SetParent(_canvasGo.transform, false);
            var ort = overlay.GetComponent<RectTransform>();
            ort.anchorMin = Vector2.zero;
            ort.anchorMax = Vector2.one;
            ort.offsetMin = Vector2.zero;
            ort.offsetMax = Vector2.zero;
            overlay.GetComponent<Image>().color = new Color(0.02f, 0.01f, 0.08f, 0.85f);
            overlay.AddComponent<Button>().onClick.AddListener(() => CloseDialog(overlay));
            _dialogs.Add(overlay);

            var panel = new GameObject("Box", typeof(RectTransform), typeof(Image));
            panel.transform.SetParent(overlay.transform, false);
            panel.GetComponent<Image>().color = CardColor;
            var prt = panel.GetComponent<RectTransform>();
            prt.anchorMin = new Vector2(0.1f, 0.3f);
            prt.anchorMax = new Vector2(0.9f, 0.62f);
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

            MakeText(crt, "\u270F\uFE0F  Rinomina profilo", 26, FontStyle.Bold, TextAnchor.MiddleCenter, Accent);

            var inputGo = new GameObject("Input", typeof(RectTransform), typeof(Image), typeof(InputField));
            inputGo.transform.SetParent(col.transform, false);
            inputGo.GetComponent<Image>().color = new Color(0.05f, 0.04f, 0.13f, 0.9f);
            var irt = inputGo.GetComponent<RectTransform>();
            irt.sizeDelta = new Vector2(0f, 70f);
            inputGo.AddComponent<LayoutElement>().preferredHeight = 70f;
            var input = inputGo.GetComponent<InputField>();
            var txt = MakeText(inputGo.transform, current, 22, FontStyle.Normal, TextAnchor.MiddleLeft, Color.white);
            txt.rectTransform.anchorMin = Vector2.zero;
            txt.rectTransform.anchorMax = Vector2.one;
            txt.rectTransform.offsetMin = new Vector2(12f, 0f);
            txt.rectTransform.offsetMax = new Vector2(-12f, 0f);
            input.textComponent = txt;
            input.text = current;
            input.characterLimit = 20;

            var btnRow = new GameObject("Btns", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            btnRow.transform.SetParent(col.transform, false);
            btnRow.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 80f);
            btnRow.GetComponent<HorizontalLayoutGroup>().spacing = 10f;
            MakeButton(btnRow.transform, "\u2714\uFE0F  Salva", 24, Green, () => { RenamePressed(input.text); CloseDialog(overlay); });
            MakeButton(btnRow.transform, "\u274C  Annulla", 24, DarkBtn, () => CloseDialog(overlay));
        }

        private void RenamePressed(string name)
        {
            if (string.IsNullOrWhiteSpace(name)) { UnityBridge.ShowToast("Nome vuoto."); return; }
            bool ok = UnityBridge.RenamePlayer(name.Trim());
            UnityBridge.ShowToast(ok ? "Nome aggiornato" : "Errore (profilo non caricato)");
            _lastJson = "";
            Refresh();
        }

        private void ShowLogoutDialog()
        {
            var overlay = new GameObject("LogoutDialog", typeof(RectTransform), typeof(Image));
            overlay.transform.SetParent(_canvasGo.transform, false);
            var ort = overlay.GetComponent<RectTransform>();
            ort.anchorMin = Vector2.zero;
            ort.anchorMax = Vector2.one;
            ort.offsetMin = Vector2.zero;
            ort.offsetMax = Vector2.zero;
            overlay.GetComponent<Image>().color = new Color(0.02f, 0.01f, 0.08f, 0.85f);
            overlay.AddComponent<Button>().onClick.AddListener(() => CloseDialog(overlay));
            _dialogs.Add(overlay);

            var panel = new GameObject("Box", typeof(RectTransform), typeof(Image));
            panel.transform.SetParent(overlay.transform, false);
            panel.GetComponent<Image>().color = CardColor;
            var prt = panel.GetComponent<RectTransform>();
            prt.anchorMin = new Vector2(0.1f, 0.34f);
            prt.anchorMax = new Vector2(0.9f, 0.6f);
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

            MakeText(crt, "\uD83D\uDDD1\uFE0F  Uscire?", 26, FontStyle.Bold, TextAnchor.MiddleCenter, Red);
            MakeText(crt, "Chiuderà la sessione e pulirà i dati locali.\nI tuoi progressi salvati online restano.", 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);

            var btnRow = new GameObject("Btns", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            btnRow.transform.SetParent(col.transform, false);
            btnRow.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 80f);
            btnRow.GetComponent<HorizontalLayoutGroup>().spacing = 10f;
            MakeButton(btnRow.transform, "\uD83D\uDD1C  Esci", 24, Red, () => { UnityBridge.Logout(); QuitToAndroid(); });
            MakeButton(btnRow.transform, "\u274C  Annulla", 24, DarkBtn, () => CloseDialog(overlay));
        }

        private void CloseDialog(GameObject overlay)
        {
            if (overlay != null) _dialogs.Remove(overlay);
            if (overlay != null) Destroy(overlay);
        }

        private void QuitToHome()
        {
            UnityBridge.SendMessageToAndroid("ExitSettings", "{}");
            UnityBridge.QuitToAndroid();
        }

        private void QuitToAndroid()
        {
            UnityBridge.QuitToAndroid();
        }

        // ─── Helper UI ────────────────────────────────────────────────

        private static T Parse<T>(string json) where T : class
        {
            if (string.IsNullOrEmpty(json) || json == "{}") return null;
            try { return JsonUtility.FromJson<T>(json); }
            catch { return null; }
        }

        private void SectionHeader(string text)
        {
            var go = new GameObject("Section", typeof(RectTransform), typeof(Image));
            go.transform.SetParent(_scrollContent, false);
            go.GetComponent<Image>().color = new Color(0.93f, 0.32f, 0.16f, 0.12f);
            var rt = go.GetComponent<RectTransform>();
            rt.sizeDelta = new Vector2(0f, 60f);
            go.AddComponent<LayoutElement>().preferredHeight = 60f;
            var t = MakeText(go.transform, text, 23, FontStyle.Bold, TextAnchor.MiddleLeft, Accent);
            var trt = t.rectTransform;
            trt.anchorMin = Vector2.zero;
            trt.anchorMax = Vector2.one;
            trt.offsetMin = new Vector2(20f, 0f);
            trt.offsetMax = new Vector2(-20f, 0f);
        }

        private void EmptyNote(string text)
        {
            var t = MakeText(_scrollContent, text, 20, FontStyle.Normal, TextAnchor.MiddleCenter, SubColor);
            t.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 60f);
        }

        private GameObject CardStart(float height)
        {
            var card = new GameObject("Card", typeof(RectTransform), typeof(Image));
            card.transform.SetParent(_scrollContent, false);
            card.GetComponent<Image>().color = CardColor;
            var rt = card.GetComponent<RectTransform>();
            rt.sizeDelta = new Vector2(0f, height);
            card.AddComponent<LayoutElement>().preferredHeight = height;
            return card;
        }

        private RectTransform CardCol(GameObject card)
        {
            var col = new GameObject("Col", typeof(RectTransform), typeof(VerticalLayoutGroup));
            col.transform.SetParent(card.transform, false);
            var crt = col.GetComponent<RectTransform>();
            crt.anchorMin = Vector2.zero;
            crt.anchorMax = Vector2.one;
            crt.offsetMin = new Vector2(16f, 10f);
            crt.offsetMax = new Vector2(-16f, -44f);
            var cvlg = col.GetComponent<VerticalLayoutGroup>();
            cvlg.spacing = 4f;
            cvlg.childForceExpandWidth = true;
            return crt;
        }

        private RectTransform CardRow(GameObject card, int _)
        {
            var row = new GameObject("Row", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            row.transform.SetParent(card.transform, false);
            var rrt = row.GetComponent<RectTransform>();
            rrt.anchorMin = new Vector2(0f, 0f);
            rrt.anchorMax = new Vector2(1f, 0f);
            rrt.anchoredPosition = new Vector2(0f, 12f);
            rrt.sizeDelta = new Vector2(0f, 84f);
            var rhlg = row.GetComponent<HorizontalLayoutGroup>();
            rhlg.spacing = 10f;
            rhlg.childForceExpandWidth = true;
            rhlg.childAlignment = TextAnchor.MiddleLeft;
            return rrt;
        }

        private void MakeProgressBar(Transform parent, float progress)
        {
            var barGo = new GameObject("Bar", typeof(RectTransform), typeof(Image));
            barGo.transform.SetParent(parent, false);
            var brt = barGo.GetComponent<RectTransform>();
            brt.sizeDelta = new Vector2(0f, 16f);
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

        private Button MakeTabButton(Transform parent, string text)
        {
            var go = new GameObject("Tab", typeof(RectTransform), typeof(Image), typeof(Button));
            go.transform.SetParent(parent, false);
            go.GetComponent<RectTransform>().sizeDelta = new Vector2(0f, 64f);
            go.GetComponent<Image>().color = DarkBtn;
            var btn = go.GetComponent<Button>();
            var colors = btn.colors;
            colors.normalColor = Color.white;
            colors.highlightedColor = new Color(0.8f, 0.8f, 0.8f);
            btn.colors = colors;
            go.AddComponent<LayoutElement>().preferredHeight = 64f;
            MakeText(go.transform, text, 18, FontStyle.Bold, TextAnchor.MiddleCenter, Color.white);
            return btn;
        }

        private Button MakeButton(Transform parent, string text, int size, Color color, UnityEngine.Events.UnityAction onClick)
        {
            var go = new GameObject("Button", typeof(RectTransform), typeof(Image), typeof(Button));
            go.transform.SetParent(parent, false);
            var rect = go.GetComponent<RectTransform>();
            rect.sizeDelta = new Vector2(240f, 72f);
            go.GetComponent<Image>().color = color;
            var btn = go.GetComponent<Button>();
            var colors = btn.colors;
            colors.normalColor = Color.white;
            colors.highlightedColor = new Color(0.8f, 0.8f, 0.8f);
            btn.colors = colors;
            var le = go.AddComponent<LayoutElement>();
            le.preferredHeight = 72f;
            le.preferredWidth = 240f;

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

        public static void EnsureEventSystem()
        {
            if (EventSystem.current != null) return;
            new GameObject("EventSystem", typeof(EventSystem), typeof(StandaloneInputModule));
        }
    }
}
