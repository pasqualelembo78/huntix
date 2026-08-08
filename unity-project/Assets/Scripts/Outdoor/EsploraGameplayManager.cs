using UnityEngine;
using UnityEngine.UI;
using System.Collections;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using Huntix.AR;
using Huntix.Bridge;
using Huntix.UI;

namespace Huntix.Outdoor
{
    // ── Strutture speculari al JSON Android (Bridge.getOutdoorState) ──
    [System.Serializable]
    public class EggState
    {
        public string id;
        public string name;
        public string displayLabel;
        public string rarity;
        public string element;
        public double lat;
        public double lng;
        public bool found;
        public int distanceM;
        public int catchRadiusM;
    }

    [System.Serializable]
    public class PoiState
    {
        public string id;
        public string name;
        public double lat;
        public double lng;
        public string type;
        public string buildingType;
        public int distanceM;
        public bool spun;
        public long cooldownMs;
    }

    [System.Serializable]
    public class OutdoorState
    {
        public double lat;
        public double lng;
        public bool mock;
        public EggState[] eggs;
        public PoiState[] pois;
    }

    // ── Strutture speculari al JSON Android (Bridge.getPlayerState) ──
    [System.Serializable]
    public class LiveEventState
    {
        public string id;
        public string title;
        public string emoji;
        public string colorHex;
        public long remainingMs;
        public float xpMultiplier;
        public float eggSpawnMultiplier;
        public float legendaryChanceBonus;
    }

    [System.Serializable]
    public class PlayerState
    {
        public double mvc;
        public int level;
        public long xp;
        public long xpForCurrentLevel;
        public long xpForNextLevel;
        public int xpProgressPercent;
        public int eggsFound;
        public int inventoryCount;
        public int inventoryMax;
        public string weather;
        public string zone;
        public LiveEventState @event;
    }

    /// <summary>
    /// EsploraGameplayManager — gameplay Esplora in Unity.
    ///
    /// Android (Bridge → manager.OutdoorManager) è la sorgente di verità per
    /// posizione, uova attive e POI. Questo modulo:
    ///  - interroga Bridge.GetOutdoorState() e colloca i marker (uova/palestre)
    ///    nel piano 3D via GeospatialAnchor.GeoWorldOffset;
    ///  - gestisce il tap su uova (mini-game cattura → Bridge.TryCatchEgg) e
    ///    su palestre (spin → Bridge.SpinPoi, con cooldown);
    ///  - aggiorna l'HUD da Bridge.GetPlayerState() (livello/XP/MVC/inventario/meteo).
    /// </summary>
    public class EsploraGameplayManager : MonoBehaviour
    {
        public static EsploraGameplayManager Instance { get; private set; }

        [Header("Sync")]
        public float syncInterval = 2f;
        public float maxVisibleRangeM = 400f;
        public double reoriginThresholdM = 80d;

        private Dictionary<string, EggMarker> _eggs = new Dictionary<string, EggMarker>();
        private Dictionary<string, GymMarker> _gyms = new Dictionary<string, GymMarker>();
        private double _originLat, _originLng;
        private bool _hasOrigin;
        private double _playerLat, _playerLng;
        private OutdoorState _lastState;
        private bool _running;
        private Text _statusText;

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
        }

        private void Start()
        {
            _running = true;
            if (HUDController.Instance == null)
            {
                var hudGo = new GameObject("HUDController");
                hudGo.AddComponent<HUDController>();
            }
            if (MockWalkJoystick.Instance == null)
            {
                var jGo = new GameObject("MockWalkJoystick");
                jGo.AddComponent<MockWalkJoystick>();
            }
            if (CaptureMinigameUI.Instance == null)
            {
                var cGo = new GameObject("CaptureMinigameUI");
                cGo.AddComponent<CaptureMinigameUI>();
            }
            BuildStatusUI();
            SyncWorld();
            RefreshPlayerState();
            StartCoroutine(SyncRoutine());
        }

        private IEnumerator SyncRoutine()
        {
            var wait = new WaitForSeconds(syncInterval);
            while (_running)
            {
                SyncWorld();
                RefreshPlayerState();
                yield return wait;
            }
        }

        public void SyncWorld()
        {
            string json = UnityBridge.GetOutdoorState();
            if (string.IsNullOrEmpty(json) || json == "{}") return;
            OutdoorState state;
            try { state = JsonUtility.FromJson<OutdoorState>(json); }
            catch { return; }
            if (state == null) return;

            _lastState = state;
            _playerLat = state.lat;
            _playerLng = state.lng;

            if (!_hasOrigin)
            {
                _originLat = _playerLat;
                _originLng = _playerLng;
                _hasOrigin = true;
            }
            else if (HaversineM(_originLat, _originLng, _playerLat, _playerLng) > reoriginThresholdM)
            {
                ReOrigin(_playerLat, _playerLng);
            }

            SyncEggs(state);
            SyncGyms(state);
        }

        private void ReOrigin(double lat, double lng)
        {
            var delta = GeospatialAnchor.GeoWorldOffset(lat, lng, 0, _originLat, _originLng, 0);
            foreach (var m in _eggs.Values) if (m != null) m.transform.position -= delta;
            foreach (var m in _gyms.Values) if (m != null) m.transform.position -= delta;
            _originLat = lat;
            _originLng = lng;
        }

        private void SyncEggs(OutdoorState state)
        {
            var wanted = new HashSet<string>();
            if (state.eggs != null)
            {
                foreach (var egg in state.eggs)
                {
                    if (egg.found) continue;
                    if (egg.distanceM > maxVisibleRangeM) continue;
                    wanted.Add(egg.id);
                    Vector3 pos = GeospatialAnchor.GeoWorldOffset(egg.lat, egg.lng, 0, _originLat, _originLng, 0);
                    if (_eggs.TryGetValue(egg.id, out var existing) && existing != null)
                    {
                        existing.transform.position = pos;
                        existing.catchRadiusM = egg.catchRadiusM;
                        var label = existing.GetComponentInChildren<TextMesh>();
                        if (label != null)
                            label.text = EggEmoji(egg.rarity) + " " + egg.displayLabel + "\n" + egg.distanceM + " m";
                    }
                    else
                    {
                        var marker = Instantiate(GameObject.CreatePrimitive(PrimitiveType.Sphere), transform);
                        marker.name = "Egg_" + egg.id;
                        marker.transform.position = pos;
                        marker.transform.localScale = new Vector3(0.6f, 0.6f, 0.6f);
                        var rend = marker.GetComponent<Renderer>();
                        if (rend != null) rend.material.color = RarityColor(egg.rarity);
                        AttachLabel(marker, EggEmoji(egg.rarity) + " " + egg.displayLabel + "\n" + egg.distanceM + " m");
                        var em = marker.AddComponent<EggMarker>();
                        em.eggId = egg.id;
                        em.rarity = egg.rarity;
                        em.catchRadiusM = egg.catchRadiusM;
                        _eggs[egg.id] = em;
                    }
                }
            }
            RemoveGone(_eggs, wanted, e => e.gameObject);
        }

        private void SyncGyms(OutdoorState state)
        {
            var wanted = new HashSet<string>();
            if (state.pois != null)
            {
                foreach (var poi in state.pois)
                {
                    if (poi.type != "gym") continue;
                    if (poi.distanceM > maxVisibleRangeM) continue;
                    wanted.Add(poi.id);
                    Vector3 pos = GeospatialAnchor.GeoWorldOffset(poi.lat, poi.lng, 0, _originLat, _originLng, 0);
                    Color c = poi.cooldownMs > 0 ? new Color(0.45f, 0.45f, 0.45f) : new Color(0.6f, 0.3f, 1f);
                    if (_gyms.TryGetValue(poi.id, out var existing) && existing != null)
                    {
                        existing.transform.position = pos;
                        existing.cooldownMs = poi.cooldownMs;
                        var rend = existing.GetComponent<Renderer>();
                        if (rend != null) rend.material.color = c;
                    }
                    else
                    {
                        var marker = Instantiate(GameObject.CreatePrimitive(PrimitiveType.Cylinder), transform);
                        marker.name = "Gym_" + poi.id;
                        marker.transform.position = pos;
                        marker.transform.localScale = new Vector3(0.8f, 1.6f, 0.8f);
                        var rend = marker.GetComponent<Renderer>();
                        if (rend != null) rend.material.color = c;
                        AttachLabel(marker, "🏟 " + poi.name);
                        var gm = marker.AddComponent<GymMarker>();
                        gm.poiId = poi.id;
                        gm.cooldownMs = poi.cooldownMs;
                        _gyms[poi.id] = gm;
                    }
                }
            }
            RemoveGone(_gyms, wanted, g => g.gameObject);
        }

        private static void RemoveGone<T>(Dictionary<string, T> dict, HashSet<string> wanted, System.Func<T, GameObject> toGo)
            where T : MonoBehaviour
        {
            var gone = new List<string>();
            foreach (var kvp in dict)
            {
                if (kvp.Value == null || !wanted.Contains(kvp.Key))
                    gone.Add(kvp.Key);
            }
            foreach (var id in gone)
            {
                if (dict.TryGetValue(id, out var m) && m != null)
                    Destroy(toGo(m));
                dict.Remove(id);
            }
        }

        private static void AttachLabel(GameObject marker, string text)
        {
            var txt = new GameObject("Label");
            txt.transform.SetParent(marker.transform, false);
            txt.transform.localPosition = new Vector3(0f, 1.4f, 0f);
            var tm = txt.AddComponent<TextMesh>();
            tm.text = text;
            tm.characterSize = 0.14f;
            tm.fontSize = 48;
            tm.anchor = TextAnchor.MiddleCenter;
            tm.color = Color.white;
        }

        // ── Interazioni ─────────────────────────────────────────────

        public void OnEggTapped(EggMarker marker)
        {
            if (marker == null) return;
            if (CaptureMinigameUI.Instance != null && CaptureMinigameUI.Instance.IsActive)
            {
                UnityBridge.ShowToast("Completa prima la cattura in corso");
                return;
            }
            EggState egg = null;
            if (_lastState != null && _lastState.eggs != null)
            {
                foreach (var e in _lastState.eggs)
                    if (e.id == marker.eggId) { egg = e; break; }
            }
            if (egg == null) { UnityBridge.ShowToast("Uovo non più disponibile"); return; }
            if (egg.found) { UnityBridge.ShowToast("Già catturato"); return; }
            double d = HaversineM(_playerLat, _playerLng, egg.lat, egg.lng);
            if (d > egg.catchRadiusM)
            {
                UnityBridge.ShowToast($"Avvicinati: mancano {(int)d} m (raggio: {egg.catchRadiusM} m)");
                return;
            }
            if (CaptureMinigameUI.Instance != null)
                CaptureMinigameUI.Instance.StartCatch(egg);
        }

        public void OnGymTapped(GymMarker marker)
        {
            if (marker == null) return;
            string json = UnityBridge.SpinPoi(marker.poiId);
            ShowMessageFrom(json);
            SyncWorld();
            RefreshPlayerState();
        }

        /// <summary>Chiamata dopo una cattura riuscita/fallita nel mini-game.</summary>
        public void OnCatchResolved()
        {
            SyncWorld();
            RefreshPlayerState();
        }

        public void RefreshPlayerState()
        {
            string json = UnityBridge.GetPlayerState();
            if (string.IsNullOrEmpty(json) || json == "{}") return;
            PlayerState ps;
            try { ps = JsonUtility.FromJson<PlayerState>(json); }
            catch { return; }
            if (ps == null) return;

            var hud = HUDController.Instance;
            if (hud != null)
            {
                hud.UpdateLevel(ps.level, (int)ps.xp, (int)Mathf.Max(1, ps.xpForNextLevel - ps.xpForCurrentLevel));
                hud.UpdateMVC((int)ps.mvc);
                hud.UpdateEggCount(ps.inventoryCount);
                string weatherLabel = ps.weather + " / " + ps.zone;
                if (ps.@event != null)
                    weatherLabel += " " + ps.@event.emoji;
                hud.UpdateWeather(weatherLabel);
            }
            if (_statusText != null)
            {
                string ev = ps.@event != null ? $"  {ps.@event.emoji} {ps.@event.title}" : "";
                _statusText.text =
                    $"Lv.{ps.level}  XP {ps.xp}  💰 {ps.mvc}  🥚 {ps.inventoryCount}/{ps.inventoryMax}\n" +
                    $"{ps.weather} / {ps.zone}{ev}";
            }
        }

        public static void ShowMessageFrom(string json)
        {
            string msg = "Fatto!";
            if (!string.IsNullOrEmpty(json))
            {
                var m = Regex.Match(json, "\"message\"\\s*:\\s*\"([^\"]*)\"");
                if (m.Success) msg = m.Groups[1].Value;
            }
            UnityBridge.ShowToast(msg);
        }

        // ── Utilità ─────────────────────────────────────────────────

        /// <summary>Mini-HUD a runtime (top-left): livello/XP, MVC, uova, meteo.</summary>
        private void BuildStatusUI()
        {
            var canvasGo = new GameObject("EsploraStatusCanvas");
            canvasGo.transform.SetParent(transform, false);
            var canvas = canvasGo.AddComponent<Canvas>();
            canvas.renderMode = RenderMode.ScreenSpaceOverlay;
            canvasGo.AddComponent<CanvasScaler>().uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
            canvasGo.AddComponent<GraphicRaycaster>();

            var panel = new GameObject("StatusPanel");
            panel.transform.SetParent(canvasGo.transform, false);
            var panelRect = panel.AddComponent<RectTransform>();
            panelRect.anchorMin = new Vector2(0f, 1f);
            panelRect.anchorMax = new Vector2(0f, 1f);
            panelRect.pivot = new Vector2(0f, 1f);
            panelRect.sizeDelta = new Vector2(420f, 90f);
            panelRect.anchoredPosition = new Vector2(16f, -16f);
            var bg = panel.AddComponent<Image>();
            bg.color = new Color(0f, 0f, 0f, 0.55f);
            bg.raycastTarget = false;

            var textGo = new GameObject("StatusText");
            textGo.transform.SetParent(panel.transform, false);
            var textRect = textGo.AddComponent<RectTransform>();
            textRect.anchorMin = textRect.anchorMax = Vector2.zero;
            textRect.offsetMin = new Vector2(10f, 10f);
            textRect.offsetMax = new Vector2(-10f, -10f);
            _statusText = textGo.AddComponent<Text>();
            _statusText.font = DefaultFont();
            _statusText.fontSize = 22;
            _statusText.color = Color.white;
            _statusText.alignment = TextAnchor.MiddleLeft;
            _statusText.horizontalOverflow = HorizontalWrapMode.Overflow;
            _statusText.raycastTarget = false;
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

        private static Color RarityColor(string rarity)
        {
            switch (rarity)
            {
                case "LEGENDARY": return new Color(1f, 0.84f, 0f);
                case "EPIC": return new Color(0.7f, 0.3f, 1f);
                case "RARE": return new Color(0.3f, 0.6f, 1f);
                case "UNCOMMON": return new Color(0.3f, 0.9f, 0.4f);
                default: return new Color(0.9f, 0.9f, 0.9f);
            }
        }

        private static string EggEmoji(string rarity)
        {
            switch (rarity)
            {
                case "LEGENDARY": return "⭐";
                case "EPIC": return "🟣";
                case "RARE": return "🔵";
                case "UNCOMMON": return "🟢";
                default: return "🥚";
            }
        }

        private static double HaversineM(double lat1, double lon1, double lat2, double lon2)
        {
            const double R = 6371000.0;
            double dLat = (lat2 - lat1) * System.Math.PI / 180.0;
            double dLon = (lon2 - lon1) * System.Math.PI / 180.0;
            double a = System.Math.Sin(dLat / 2) * System.Math.Sin(dLat / 2) +
                       System.Math.Cos(lat1 * System.Math.PI / 180.0) * System.Math.Cos(lat2 * System.Math.PI / 180.0) *
                       System.Math.Sin(dLon / 2) * System.Math.Sin(dLon / 2);
            return 2 * R * System.Math.Atan2(System.Math.Sqrt(a), System.Math.Sqrt(1 - a));
        }
    }
}
