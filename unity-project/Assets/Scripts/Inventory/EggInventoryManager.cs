using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using System.Collections.Generic;
using Huntix.Bridge;

namespace Huntix.Inventory
{
    /// <summary>
    /// EggInventoryManager — inventario uova (max 300) + squadra battle (max 3) +
    /// termoculle in Unity (Fase 1, passo 6 di unity.txt).
    ///
    /// Android (EggInventoryManager.kt + TermocullaManager.kt) è la sorgente di verità:
    /// questo modulo interroga Bridge.GetEggInventory()/GetTermocullas(), applica le
    /// azioni (toggle squadra, avvio schiusa, ritiro uovo schiuso) e mostra un pannello
    /// UI runtime con inventario, squadra e progresso delle termoculle.
    /// </summary>
    public class EggInventoryManager : MonoBehaviour
    {
        public static EggInventoryManager Instance { get; private set; }

        public const int MAX_INVENTORY = 300;
        public const int MAX_BATTLE_TEAM = 3;

        [Header("Sync")]
        public float syncInterval = 5f;

        private List<EggEntry> _eggs = new List<EggEntry>();
        private List<HatchEntry> _hatches = new List<HatchEntry>();
        private List<Termoculla> _termocullas = new List<Termoculla>();
        private int _teamCount;
        private int _inventoryMax = MAX_INVENTORY;
        private int _teamMax = MAX_BATTLE_TEAM;
        private float _syncTimer;
        private float _nextSync = 1f;

        private bool _uiBuilt;
        private GameObject _panel;
        private Text _listText;
        private Text _toggleLabel;

        [System.Serializable]
        public class EggEntry
        {
            public string istanzaId;
            public string eggId;
            public string rarityId;
            public string fantasyName;
            public int power;
            public int xpReward;
            public double caughtAt;
            public bool inBattleTeam;
        }

        [System.Serializable]
        public class InventoryState
        {
            public EggEntry[] eggs;
            public int count;
            public int max;
            public int teamCount;
            public int teamMax;
        }

        [System.Serializable]
        public class Termoculla
        {
            public string id;
            public string type;
            public int usiRimanenti;
            public string name;
        }

        [System.Serializable]
        public class HatchEntry
        {
            public string istanzaId;
            public string termocullaId;
            public string rarityId;
            public float distanceRequired;
            public float distanceWalked;
            public double startMs;
            public string fantasyName;
            public bool Ready => distanceWalked >= distanceRequired && distanceRequired > 0f;
        }

        [System.Serializable]
        public class TermocullaState
        {
            public Termoculla[] termocullas;
            public HatchEntry[] activeEggs;
        }

        // ── Accesso dati ────────────────────────────────────────────
        public int TotalCount => _eggs.Count;
        public int TeamCount => _teamCount;
        public List<EggEntry> GetEggs() => new List<EggEntry>(_eggs);
        public List<EggEntry> GetAllEggs() => new List<EggEntry>(_eggs);
        public List<EggEntry> GetBattleTeam() => _eggs.FindAll(e => e.inBattleTeam);
        public List<HatchEntry> GetHatches() => new List<HatchEntry>(_hatches);

        public int GetUniqueRarityCount()
        {
            var set = new HashSet<string>();
            foreach (var e in _eggs)
                if (!string.IsNullOrEmpty(e.rarityId)) set.Add(e.rarityId);
            return set.Count;
        }

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
        }

        private void Start()
        {
            SyncInventory();
            SyncTermocullas();
        }

        private void Update()
        {
            _syncTimer += Time.deltaTime;
            if (_syncTimer >= _nextSync)
            {
                _syncTimer = 0f;
                _nextSync = syncInterval;
                SyncInventory();
                SyncTermocullas();
            }
        }

        // ── Sincronizzazione da Android ─────────────────────────────
        public void SyncInventory()
        {
            string json = UnityBridge.GetEggInventory();
            if (string.IsNullOrEmpty(json) || json == "{}") return;
            InventoryState state;
            try { state = JsonUtility.FromJson<InventoryState>(json); }
            catch { return; }
            if (state == null) return;

            _eggs.Clear();
            if (state.eggs != null) _eggs.AddRange(state.eggs);
            _inventoryMax = state.max > 0 ? state.max : MAX_INVENTORY;
            _teamMax = state.teamMax > 0 ? state.teamMax : MAX_BATTLE_TEAM;
            _teamCount = _eggs.FindAll(e => e.inBattleTeam).Count;
            if (state.teamCount > 0) _teamCount = state.teamCount;
            RefreshPanel();
        }

        public void SyncTermocullas()
        {
            string json = UnityBridge.GetTermocullas();
            if (string.IsNullOrEmpty(json) || json == "{}") return;
            TermocullaState state;
            try { state = JsonUtility.FromJson<TermocullaState>(json); }
            catch { return; }
            if (state == null) return;

            _termocullas.Clear();
            if (state.termocullas != null) _termocullas.AddRange(state.termocullas);
            _hatches.Clear();
            if (state.activeEggs != null) _hatches.AddRange(state.activeEggs);
            RefreshPanel();
        }

        // ── Azioni (bridge Android) ─────────────────────────────────
        public void ToggleTeam(string istanzaId)
        {
            if (UnityBridge.ToggleBattleTeam(istanzaId))
            {
                SyncInventory();
                UnityBridge.ShowToast("Squadra aggiornata");
            }
            else
            {
                UnityBridge.ShowToast($"Squadra piena ({_teamMax}) o uovo non trovato");
            }
        }

        public void StartHatchAuto()
        {
            EggEntry egg = _eggs.Find(e => !e.inBattleTeam && !_hatches.Exists(h => h.istanzaId == e.istanzaId));
            if (egg == null)
            {
                UnityBridge.ShowToast("Nessun uovo da mettere in schiusa");
                return;
            }
            string termocullaId = FindFreeTermocullaId();
            if (termocullaId == null)
            {
                UnityBridge.ShowToast("Nessuna termoculla libera");
                return;
            }
            if (UnityBridge.TryStartHatch(egg.istanzaId, termocullaId))
            {
                UnityBridge.ShowToast("🥚 Uovo in schiusa!");
                SyncTermocullas();
                SyncInventory();
            }
            else
            {
                UnityBridge.ShowToast("Schiusa non avviata");
            }
        }

        public void CollectReadyHatch()
        {
            HatchEntry ready = _hatches.Find(h => h.Ready);
            if (ready == null)
            {
                UnityBridge.ShowToast("Nessuna schiusa pronta");
                return;
            }
            string json = UnityBridge.CollectHatchedEgg(ready.istanzaId);
            if (string.IsNullOrEmpty(json) || json == "{}") return;
            string name = ExtractField(json, "fantasyName");
            if (string.IsNullOrEmpty(name)) name = ready.fantasyName;
            UnityBridge.ShowToast($"🐣 Schiuso: {name}!");
            SyncTermocullas();
            SyncInventory();
        }

        private string FindFreeTermocullaId()
        {
            foreach (var t in _termocullas)
            {
                bool used = _hatches.Exists(h => h.termocullaId == t.id);
                bool broken = !t.type.Equals("basic") && t.usiRimanenti <= 0;
                if (!used && !broken) return t.id;
            }
            return null;
        }

        private static string ExtractField(string json, string key)
        {
            var m = System.Text.RegularExpressions.Regex.Match(json, "\"" + key + "\"\\s*:\\s*\"([^\"]*)\"");
            return m.Success ? m.Groups[1].Value : "";
        }

        // ── UI runtime ──────────────────────────────────────────────
        public void TogglePanel()
        {
            if (_panel == null) BuildUI();
            _panel.SetActive(!_panel.activeSelf);
        }

        private void RefreshPanel()
        {
            if (!_uiBuilt || _listText == null) return;

            System.Text.StringBuilder sb = new System.Text.StringBuilder();
            sb.AppendLine($"<b>🥚 Borsa {_eggs.Count}/{_inventoryMax} · Squadra {_teamCount}/{_teamMax}</b>");

            var team = GetBattleTeam();
            sb.AppendLine("");
            sb.AppendLine("<b>⭐ SQUADRA</b>");
            if (team.Count == 0) sb.AppendLine("(nessuna uovo nel team)");
            foreach (var e in team)
                sb.AppendLine($"  {RarityEmoji(e.rarityId)} {Label(e)} · ⚔️ {e.power}");

            sb.AppendLine("");
            sb.AppendLine("<b>🧰 TERMOCULLE</b>");
            if (_hatches.Count == 0) sb.AppendLine("(nessuna schiusa attiva)");
            foreach (var h in _hatches)
            {
                float pct = h.distanceRequired > 0f ? h.distanceWalked / h.distanceRequired : 0f;
                if (h.Ready)
                    sb.AppendLine($"  🐣 {h.fantasyName} — PRONTA!");
                else
                    sb.AppendLine($"  🥚 {h.fantasyName} · {h.distanceWalked:F1}/{h.distanceRequired:F0} km ({pct * 100f:F0}%)");
            }

            sb.AppendLine("");
            sb.AppendLine("<b>🧺 INVENTARIO (recenti)</b>");
            int shown = 0;
            foreach (var e in _eggs)
            {
                if (shown >= 6) { sb.AppendLine($"  ...e altre {_eggs.Count - shown}"); break; }
                shown++;
                sb.AppendLine($"  {RarityEmoji(e.rarityId)} {Label(e)} · ⚔️ {e.power}{(e.inBattleTeam ? " · ⭐" : "")}");
            }

            _listText.text = sb.ToString();
            if (_toggleLabel != null)
                _toggleLabel.text = _panel.activeSelf ? "Chiudi" : "🥚 Borsa";
        }

        private static string Label(EggEntry e)
        {
            if (!string.IsNullOrEmpty(e.fantasyName)) return e.fantasyName;
            if (!string.IsNullOrEmpty(e.eggId)) return e.eggId;
            return e.istanzaId;
        }

        private static string RarityEmoji(string rarityId)
        {
            switch (rarityId)
            {
                case "legendary": return "🌟";
                case "epic": return "🟣";
                case "rare": return "🔵";
                case "uncommon": return "🟢";
                default: return "🥚";
            }
        }

        private void BuildUI()
        {
            EnsureEventSystem();

            // Pannello centrale
            var panelGo = new GameObject("InventoryPanel");
            panelGo.transform.SetParent(transform, false);
            var panelRect = panelGo.AddComponent<RectTransform>();
            panelRect.anchorMin = new Vector2(0.5f, 1f);
            panelRect.anchorMax = new Vector2(0.5f, 1f);
            panelRect.pivot = new Vector2(0.5f, 1f);
            panelRect.sizeDelta = new Vector2(460f, 620f);
            panelRect.anchoredPosition = new Vector2(0f, -24f);
            var panelBg = panelGo.AddComponent<Image>();
            panelBg.color = new Color(0f, 0f, 0f, 0.88f);
            _panel = panelGo;

            _listText = MakeText(panelGo.transform, "", 20, new Vector2(-210f, -8f), new Vector2(420f, 560f));
            _listText.alignment = TextAnchor.UpperLeft;
            _listText.horizontalOverflow = HorizontalWrapMode.Overflow;

            // Pulsanti azione
            MakeButton(panelGo.transform, "🧺 Uovo → Termoculla", new Vector2(-150f, -590f), new Vector2(200f, 42f), () => StartHatchAuto());
            MakeButton(panelGo.transform, "🐣 Ritira pronto", new Vector2(120f, -590f), new Vector2(190f, 42f), () => CollectReadyHatch());

            // Pulsante toggle (angolo basso destro, fuori dal pannello)
            var btnGo = new GameObject("InventoryToggleButton");
            btnGo.transform.SetParent(transform, false);
            var btnRect = btnGo.AddComponent<RectTransform>();
            btnRect.anchorMin = btnRect.anchorMax = new Vector2(1f, 0f);
            btnRect.pivot = new Vector2(1f, 0f);
            btnRect.sizeDelta = new Vector2(150f, 50f);
            btnRect.anchoredPosition = new Vector2(-16f, 16f);
            var img = btnGo.AddComponent<Image>();
            img.color = new Color(0f, 0f, 0f, 0.55f);
            var btn = btnGo.AddComponent<Button>();
            btn.targetGraphic = img;
            btn.onClick.AddListener(TogglePanel);

            var lbl = new GameObject("Label");
            lbl.transform.SetParent(btnGo.transform, false);
            var lblRect = lbl.AddComponent<RectTransform>();
            lblRect.anchorMin = lblRect.anchorMax = new Vector2(0.5f, 0.5f);
            lblRect.sizeDelta = new Vector2(150f, 40f);
            _toggleLabel = lbl.AddComponent<Text>();
            _toggleLabel.font = DefaultFont();
            _toggleLabel.fontSize = 20;
            _toggleLabel.color = Color.white;
            _toggleLabel.alignment = TextAnchor.MiddleCenter;
            _toggleLabel.raycastTarget = false;

            _uiBuilt = true;
            _panel.SetActive(false);
            RefreshPanel();
        }

        // ── Helper UI ───────────────────────────────────────────────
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

        private static void MakeButton(Transform parent, string label, Vector2 pos, Vector2 size, UnityEngine.Events.UnityAction onClick)
        {
            var go = new GameObject("Btn_" + label.Replace(' ', '_'));
            go.transform.SetParent(parent, false);
            var rect = go.AddComponent<RectTransform>();
            rect.anchorMin = rect.anchorMax = new Vector2(0.5f, 0.5f);
            rect.sizeDelta = size;
            rect.anchoredPosition = pos;
            var img = go.AddComponent<Image>();
            img.color = new Color(0.2f, 0.6f, 0.9f, 1f);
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
            t.fontSize = 18;
            t.color = Color.white;
            t.alignment = TextAnchor.MiddleCenter;
            t.raycastTarget = false;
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
