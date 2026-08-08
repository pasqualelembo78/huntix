using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using Huntix.Bridge;
using Huntix.Inventory;

namespace Huntix.Core
{
    [System.Serializable]
    public class RaidBossInfo
    {
        public string creatureId;
        public string name;
        public string emoji;
        public int tier;
        public int baseHp;
        public int baseAttack;
        public string rewardRarity;
    }

    [System.Serializable]
    public class RaidInfo
    {
        public string id;
        public RaidBossInfo boss;
        public int currentHp;
        public int maxHp;
        public double spawnMs;
        public double expiresMs;
        public int participants;
        public bool defeated;
        public bool completed;
    }

    [System.Serializable]
    public class RaidList
    {
        public RaidInfo[] raids;
    }

    /// <summary>
    /// RaidManager — raid sui POI (palestre): boss tier 1-5, danno = attacco squadra,
    /// loot in MVC (Fase 1, passo 7 di unity.txt).
    ///
    /// Android (managers.RaidManager) è la sorgente di verità: spawn/HP/expiry. Questo
    /// modulo interroga Bridge.GetNearbyRaids(), mostra un banner con boss/HP/tier e
    /// un pulsante "Combatti" che infligge danno nel tempo (DamageRaid); a sconfitta
    /// invia RaidEnded ad Android per il loot.
    /// </summary>
    public class RaidManager : MonoBehaviour
    {
        public static RaidManager Instance { get; private set; }

        [Header("Raid Settings")]
        public float raidCheckInterval = 15f;
        public int damagePerTick = 120;
        public float fightDurationSec = 6f;

        private float _checkTimer;
        private float _nextCheck = 1f;
        private readonly List<RaidInfo> _raids = new List<RaidInfo>();
        private RaidInfo _active;
        private bool _fighting;
        private float _fightTimer;

        private bool _uiBuilt;
        private GameObject _banner;
        private Text _bossText;
        private Text _hpText;
        private Image _hpBar;
        private Text _tierText;
        private GameObject _fightBtn;

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
        }

        private void Start()
        {
            RefreshRaids();
        }

        private void Update()
        {
            _checkTimer += Time.deltaTime;
            if (_checkTimer >= _nextCheck)
            {
                _checkTimer = 0f;
                _nextCheck = raidCheckInterval;
                RefreshRaids();
            }
            if (_fighting && _active != null)
            {
                _fightTimer -= Time.deltaTime;
                if (_fightTimer <= 0f) ApplyDamage();
            }
        }

        /// <summary>Interroga Android e aggiorna il banner dei raid attivi.</summary>
        public void RefreshRaids()
        {
            string json = UnityBridge.GetNearbyRaids();
            if (string.IsNullOrEmpty(json) || json == "{}") return;

            string wrapped = "{\"raids\":" + json + "}";
            RaidList list;
            try { list = JsonUtility.FromJson<RaidList>(wrapped); }
            catch { return; }
            if (list == null || list.raids == null) return;

            _raids.Clear();
            foreach (var r in list.raids)
                if (!r.defeated) _raids.Add(r);

            if (_active != null)
            {
                var cur = _raids.Find(r => r.id == _active.id);
                if (cur != null) _active = cur;
                else if (!_fighting) { _active = null; }
            }
            UpdateBanner();
        }

        public RaidInfo NearestRaid()
        {
            // Primo raid attivo (id determinista); gli altri verranno ordinati per vicinanza ai POI.
            return _raids.Count > 0 ? _raids[0] : null;
        }

        public void StartFight(RaidInfo raid)
        {
            if (_fighting || raid == null) return;
            _active = raid;
            _fighting = true;
            _fightTimer = fightDurationSec;
            UpdateBanner();
        }

        public void CloseRaid()
        {
            _fighting = false;
            _active = null;
            UpdateBanner();
        }

        private void ApplyDamage()
        {
            if (_active == null) { _fighting = false; return; }

            int damage = damagePerTick + TeamAttackBonus();
            string json = UnityBridge.DamageRaid(_active.id, damage);
            if (string.IsNullOrEmpty(json) || json == "{}")
            {
                _fighting = false;
                UpdateBanner();
                return;
            }

            RaidInfo updated;
            try { updated = JsonUtility.FromJson<RaidInfo>(json); }
            catch { updated = _active; }

            _active.currentHp = updated.currentHp;
            _active.defeated = updated.defeated || updated.completed;

            if (_active.defeated || _active.currentHp <= 0)
            {
                int mvc = MvcForTier(_active.boss.tier);
                int gems = _active.boss.tier * 2;
                UnityBridge.SendMessageToAndroid("RaidEnded",
                    $"{{\"success\":true,\"rewardMVC\":{mvc},\"poiId\":\"{_active.id}\"}}");
                UnityBridge.ShowToast($"🏆 Raid vinto! +{mvc} MVC, +{gems} 💎");
                Debug.Log($"[RaidManager] Raid {_active.id} completato: +{mvc} MVC");
                _fighting = false;
                _active = null;
                RefreshRaids();
                return;
            }

            _fightTimer = fightDurationSec;
            UpdateBanner();
        }

        private int TeamAttackBonus()
        {
            int bonus = 0;
            if (EggInventoryManager.Instance != null)
            {
                foreach (var e in EggInventoryManager.Instance.GetBattleTeam())
                    bonus += Mathf.Max(0, e.power / 10);
            }
            return bonus;
        }

        private static int MvcForTier(int tier)
        {
            switch (tier)
            {
                case 1: return 80;
                case 2: return 160;
                case 3: return 320;
                case 4: return 640;
                default: return 1000;
            }
        }

        // ── UI runtime: banner raid in alto ─────────────────────────
        private void UpdateBanner()
        {
            if (_banner == null) BuildUI();

            if (_active != null && !_active.defeated)
            {
                _banner.SetActive(true);
                var b = _active.boss;
                _bossText.text = $"{b.emoji} {b.name}";
                _tierText.text = $"TIER {b.tier}";
                int hp = Mathf.Max(0, _active.currentHp);
                int max = Mathf.Max(1, _active.maxHp);
                _hpText.text = $"HP {hp}/{max}";
                if (_hpBar != null) _hpBar.fillAmount = (float)hp / max;
                _fightBtn.SetActive(!_fighting);
            }
            else
            {
                _banner.SetActive(false);
            }
        }

        private void BuildUI()
        {
            EnsureEventSystem();

            var bannerGo = new GameObject("RaidBanner");
            bannerGo.transform.SetParent(transform, false);
            var rect = bannerGo.AddComponent<RectTransform>();
            rect.anchorMin = new Vector2(0.5f, 1f);
            rect.anchorMax = new Vector2(0.5f, 1f);
            rect.pivot = new Vector2(0.5f, 1f);
            rect.sizeDelta = new Vector2(360f, 150f);
            rect.anchoredPosition = new Vector2(0f, -16f);
            var bg = bannerGo.AddComponent<Image>();
            bg.color = new Color(0.15f, 0.05f, 0.30f, 0.9f);
            _banner = bannerGo;

            _bossText = MakeText(bannerGo.transform, "BOSS", 26, new Vector2(0f, 38f), new Vector2(340f, 40f));
            _tierText = MakeText(bannerGo.transform, "TIER 1", 18, new Vector2(0f, 4f), new Vector2(340f, 30f));

            // Barra HP
            var barGo = new GameObject("HpBar");
            barGo.transform.SetParent(bannerGo.transform, false);
            var barRect = barGo.AddComponent<RectTransform>();
            barRect.anchorMin = barRect.anchorMax = new Vector2(0.5f, 0.5f);
            barRect.sizeDelta = new Vector2(300f, 22f);
            barRect.anchoredPosition = new Vector2(0f, -28f);
            var barBg = barGo.AddComponent<Image>();
            barBg.color = new Color(0.1f, 0.1f, 0.1f, 1f);
            var fill = new GameObject("Fill");
            fill.transform.SetParent(barGo.transform, false);
            var fillRect = fill.AddComponent<RectTransform>();
            fillRect.anchorMin = fillRect.anchorMax = Vector2.zero;
            fillRect.sizeDelta = Vector2.zero;
            _hpBar = fill.AddComponent<Image>();
            _hpBar.color = new Color(0.9f, 0.2f, 0.2f, 1f);
            _hpBar.type = Image.Type.Filled;
            _hpBar.fillMethod = Image.FillMethod.Horizontal;
            _hpBar.fillAmount = 1f;

            _hpText = MakeText(bannerGo.transform, "HP", 16, new Vector2(0f, -48f), new Vector2(340f, 24f));

            // Pulsante Combatti
            var btnGo = new GameObject("FightBtn");
            btnGo.transform.SetParent(bannerGo.transform, false);
            var btnRect = btnGo.AddComponent<RectTransform>();
            btnRect.anchorMin = btnRect.anchorMax = new Vector2(0.5f, 0.5f);
            btnRect.sizeDelta = new Vector2(180f, 44f);
            btnRect.anchoredPosition = new Vector2(-95f, -84f);
            var btnImg = btnGo.AddComponent<Image>();
            btnImg.color = new Color(0.9f, 0.4f, 0.1f, 1f);
            var btn = btnGo.AddComponent<Button>();
            btn.targetGraphic = btnImg;
            btn.onClick.AddListener(() =>
            {
                var raid = NearestRaid();
                if (raid != null) StartFight(raid);
            });
            MakeText(btnGo.transform, "⚔️ Combatti", 18, Vector2.zero, new Vector2(180f, 44f));
            _fightBtn = btnGo;

            // Pulsante Chiudi
            var closeGo = new GameObject("CloseBtn");
            closeGo.transform.SetParent(bannerGo.transform, false);
            var closeRect = closeGo.AddComponent<RectTransform>();
            closeRect.anchorMin = closeRect.anchorMax = new Vector2(0.5f, 0.5f);
            closeRect.sizeDelta = new Vector2(100f, 44f);
            closeRect.anchoredPosition = new Vector2(115f, -84f);
            var closeImg = closeGo.AddComponent<Image>();
            closeImg.color = new Color(0.4f, 0.4f, 0.4f, 1f);
            var closeBtn = closeGo.AddComponent<Button>();
            closeBtn.targetGraphic = closeImg;
            closeBtn.onClick.AddListener(CloseRaid);
            var closeLbl = new GameObject("Label");
            closeLbl.transform.SetParent(closeGo.transform, false);
            var closeLblRect = closeLbl.AddComponent<RectTransform>();
            closeLblRect.anchorMin = closeLblRect.anchorMax = new Vector2(0.5f, 0.5f);
            closeLblRect.sizeDelta = new Vector2(100f, 40f);
            var closeTxt = closeLbl.AddComponent<Text>();
            closeTxt.font = DefaultFont();
            closeTxt.text = "Chiudi";
            closeTxt.fontSize = 18;
            closeTxt.color = Color.white;
            closeTxt.alignment = TextAnchor.MiddleCenter;
            closeTxt.raycastTarget = false;

            _banner.SetActive(false);
        }

        private static Text MakeText(Transform parent, string value, int size, Vector2 pos, Vector2 sizeDelta)
        {
            var go = new GameObject("Text");
            go.transform.SetParent(parent, false);
            var rect = go.AddComponent<RectTransform>();
            rect.anchorMin = rect.anchorMax = new Vector2(0.5f, 0.5f);
            rect.sizeDelta = sizeDelta;
            rect.anchoredPosition = pos;
            var t = go.AddComponent<Text>();
            t.font = DefaultFont();
            t.text = value;
            t.fontSize = size;
            t.color = Color.white;
            t.alignment = TextAnchor.MiddleCenter;
            t.raycastTarget = false;
            return t;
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
