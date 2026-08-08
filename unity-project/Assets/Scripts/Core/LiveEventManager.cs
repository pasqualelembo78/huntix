using UnityEngine;
using Huntix.Bridge;
using Huntix.Outdoor;

namespace Huntix.Core
{
    /// <summary>
    /// LiveEventManager — eventi live con moltiplicatori + sky overlay (Fase 1, passo 4).
    ///
    /// Android (gamification.LiveEventManager, Firestore/calendario) è la sorgente di
    /// verità: questo modulo interroga Bridge.GetLiveEvent() e, quando l'evento attivo
    /// cambia (attivazione/termine), pilota SkyOverlay.StartEventOverlay/EndEventOverlay
    /// e mette a disposizione i moltiplicatori (XP, spawn, bonus leggendari) per il resto
    /// del gameplay Esplora.
    /// </summary>
    public class LiveEventManager : MonoBehaviour
    {
        public static LiveEventManager Instance { get; private set; }

        [Header("Event Settings")]
        public float eventCheckInterval = 30f;

        private ActiveEvent _active;
        private float _checkTimer;

        [System.Serializable]
        public class ActiveEvent
        {
            public string id;
            public string title;
            public string description;
            public string emoji;
            public string colorHex;
            public float duration;
            public float xpMultiplier;
            public float eggSpawnMultiplier;
            public float legendaryChanceBonus;
            public int rewardGems;

            public Color BannerColor
            {
                get
                {
                    if (!string.IsNullOrEmpty(colorHex))
                    {
                        string hex = colorHex;
                        if (hex.StartsWith("#")) hex = hex.Substring(1);
                        if (hex.Length >= 6)
                        {
                            byte r = byte.Parse(hex.Substring(0, 2), System.Globalization.NumberStyles.HexNumber);
                            byte g = byte.Parse(hex.Substring(2, 2), System.Globalization.NumberStyles.HexNumber);
                            byte b = byte.Parse(hex.Substring(4, 2), System.Globalization.NumberStyles.HexNumber);
                            return new Color32(r, g, b, 204);
                        }
                    }
                    return new Color(0.2f, 0.1f, 0.5f, 0.8f);
                }
            }
        }

        public ActiveEvent CurrentEvent => _active;

        /// Moltiplicatore XP dell'evento attivo (1 se assente).
        public float XpMultiplier => _active != null && _active.xpMultiplier > 0f ? _active.xpMultiplier : 1f;

        /// Moltiplicatore spawn uova (1 se assente).
        public float EggSpawnMultiplier => _active != null && _active.eggSpawnMultiplier > 0f ? _active.eggSpawnMultiplier : 1f;

        /// Bonus probabilità leggendaria (+300% => 3.0).
        public float LegendaryChanceBonus => _active != null ? _active.legendaryChanceBonus : 0f;

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
            _checkTimer = 0f;
        }

        private void Start()
        {
            RefreshEvent();
        }

        private void Update()
        {
            _checkTimer += Time.deltaTime;
            if (_checkTimer >= eventCheckInterval)
            {
                _checkTimer = 0f;
                RefreshEvent();
            }
        }

        /// <summary>Interroga Android e aggiorna lo sky overlay se l'evento è cambiato.</summary>
        public void RefreshEvent()
        {
            string json = UnityBridge.GetLiveEvent();
            if (string.IsNullOrEmpty(json) || json == "{}" || json == "\"\"")
            {
                if (_active != null)
                {
                    Debug.Log($"[LiveEventManager] Evento terminato: {_active.title}");
                    _active = null;
                    if (SkyOverlay.Instance != null) SkyOverlay.Instance.EndEventOverlay();
                }
                return;
            }

            ActiveEvent ev;
            try { ev = JsonUtility.FromJson<ActiveEvent>(json); }
            catch (System.Exception e) { Debug.LogWarning("[LiveEventManager] " + e.Message); return; }
            if (ev == null || string.IsNullOrEmpty(ev.id)) return;

            if (_active == null || _active.id != ev.id)
            {
                _active = ev;
                if (SkyOverlay.Instance != null)
                    SkyOverlay.Instance.StartEventOverlay(ev.title, ev.emoji, ev.BannerColor, Mathf.Max(1f, ev.duration));
                Debug.Log($"[LiveEventManager] Evento attivo: {ev.emoji} {ev.title} (x{ev.xpMultiplier})");
            }
        }
    }
}
