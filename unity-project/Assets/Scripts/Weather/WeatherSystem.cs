using UnityEngine;
using Huntix.Bridge;
using Huntix.Core;
using Huntix.Outdoor;

namespace Huntix.Weather
{
    [System.Serializable]
    public class WeatherState
    {
        public string weather;
        public string zone;
        public float hourOfDay;
        public bool isDay;
    }

    /// <summary>
    /// WeatherSystem — meteo OpenWeatherMap + giorno/notte come OVERLAY visivo
    /// sopra la mappa Esplora (Fase 1, passo 5 di unity.txt).
    ///
    /// Android (managers.WeatherZoneManager) è la sorgente di verità (OpenWeatherMap,
    /// cached in SharedPreferences): questo modulo interroga Bridge.GetWeatherState()
    /// e applica SOLO la resa visiva (luce del sole, colore ambient, particelle di
    /// pioggia/neve/nebbia/tempesta) senza toccare la mappa. In modalità AR le
    /// particelle restano ancórate alla scena (overlay), mai alla mappa 2D.
    /// </summary>
    public class WeatherSystem : MonoBehaviour
    {
        public static WeatherSystem Instance { get; private set; }

        public WeatherType CurrentWeather { get; private set; }
        public string CurrentZone { get; private set; } = "UNKNOWN";
        public float HourOfDay { get; private set; } = 12f;
        public bool IsDay { get; private set; } = true;

        [Header("Weather Settings")]
        public float syncInterval = 15f;

        private float _syncTimer;
        private float _nextSync = 2f;
        private Light _sun;
        private readonly Color _dayAmbient = new Color(0.55f, 0.55f, 0.60f);
        private readonly Color _nightAmbient = new Color(0.10f, 0.12f, 0.20f);

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
            CurrentWeather = WeatherType.CLEAR;
            _syncTimer = 0f;
        }

        private void Start()
        {
            EnsureSun();
            SyncFromAndroid();
        }

        private void Update()
        {
            _syncTimer += Time.deltaTime;
            if (_syncTimer >= _nextSync)
            {
                _syncTimer = 0f;
                _nextSync = syncInterval;
                SyncFromAndroid();
            }
        }

        /// <summary>Legge meteo/ora/zona da Android e aggiorna la resa visiva.</summary>
        public void SyncFromAndroid()
        {
            string json = UnityBridge.GetWeatherState();
            if (string.IsNullOrEmpty(json) || json == "{}") return;

            WeatherState state;
            try { state = JsonUtility.FromJson<WeatherState>(json); }
            catch { return; }
            if (state == null) return;

            bool weatherChanged = false;
            if (!string.IsNullOrEmpty(state.weather) && System.Enum.TryParse(state.weather, out WeatherType parsed))
            {
                if (parsed != CurrentWeather) { CurrentWeather = parsed; weatherChanged = true; }
            }
            if (!string.IsNullOrEmpty(state.zone)) CurrentZone = state.zone;
            if (state.hourOfDay > 0f) HourOfDay = state.hourOfDay;
            IsDay = state.isDay;

            ApplyVisuals();

            if (weatherChanged)
                UnityBridge.SendMessageToAndroid("WeatherChanged", $"{{\"weather\":\"{CurrentWeather}\"}}");
        }

        /// <summary>Imposta il meteo da evento Android (GameManager.ApplyWeatherEvent).</summary>
        public void SetWeatherFromEvent(WeatherType weather)
        {
            if (weather == CurrentWeather) return;
            CurrentWeather = weather;
            ApplyVisuals();
            UnityBridge.SendMessageToAndroid("WeatherChanged", $"{{\"weather\":\"{CurrentWeather}\"}}");
        }

        private void ApplyVisuals()
        {
            EnsureSun();
            ApplyDayNight();
            ApplyParticles();
            if (SkyOverlay.Instance != null)
                SkyOverlay.Instance.SetWeather(HourOfDay, CurrentWeather);
        }

        // ── Giorno/notte: rotazione del sole + luce ambient ────────
        private void ApplyDayNight()
        {
            if (_sun == null) return;

            float sunAngle = Mathf.Lerp(-60f, 70f, HourOfDay / 24f);
            _sun.transform.rotation = Quaternion.Euler(sunAngle, 180f, 0f);

            bool night = !IsDay;
            float targetIntensity = night
                ? 0.15f
                : Mathf.Lerp(0.6f, 1.2f, Mathf.Clamp01(sunAngle / 70f));
            _sun.intensity = Mathf.Lerp(_sun.intensity, targetIntensity, Time.deltaTime * 2f);
            _sun.color = night ? new Color(0.6f, 0.65f, 1f) : Color.white;

            Color targetAmbient = night ? _nightAmbient : _dayAmbient;
            RenderSettings.ambientLight = Color.Lerp(RenderSettings.ambientLight, targetAmbient, Time.deltaTime * 2f);
        }

        // ── Particelle runtime (pioggia/neve/nebbia/tempesta) ───────
        private void ApplyParticles()
        {
            EnsureEffect("Rain", WeatherType.RAIN, new Vector3(0f, 18f, 0f), 900f, 4f, new Color(0.6f, 0.7f, 1f));
            EnsureEffect("Snow", WeatherType.SNOW, new Vector3(0f, 14f, 0f), 500f, 2f, Color.white);
            EnsureEffect("Fog", WeatherType.FOG, new Vector3(0f, 6f, 0f), 120f, 1.5f, new Color(0.7f, 0.7f, 0.7f));
            EnsureEffect("Storm", WeatherType.STORM, new Vector3(0f, 20f, 0f), 1000f, 6f, new Color(0.8f, 0.85f, 1f));
        }

        private void EnsureEffect(string effectName, WeatherType activeFor, Vector3 localPos, float rate, float speed, Color color)
        {
            Transform existing = transform.Find(effectName);
            ParticleSystem ps = existing != null ? existing.GetComponent<ParticleSystem>() : null;

            if (ps == null)
            {
                var go = new GameObject(effectName);
                go.transform.SetParent(transform, false);
                go.transform.localPosition = localPos;
                ps = go.AddComponent<ParticleSystem>();
                var main = ps.main;
                main.startSpeed = speed;
                main.startSize = 0.15f;
                main.startColor = color;
                main.gravityModifier = 2f;
                main.startLifetime = 6f;
                var emission = ps.emission;
                emission.rateOverTime = rate;
                var shape = ps.shape;
                shape.shapeType = ParticleSystemShapeType.Cone;
                shape.angle = 12f;
                shape.radius = 30f;
                var psr = go.AddComponent<ParticleSystemRenderer>();
                psr.renderMode = ParticleSystemRenderMode.Stretch;
                psr.material = DefaultParticleMaterial();
                psr.alignment = ParticleSystemRenderSpace.World;
            }

            if (CurrentWeather == activeFor && !ps.isPlaying) ps.Play();
            else if (CurrentWeather != activeFor && ps.isPlaying) ps.Stop();
        }

        private static Material DefaultParticleMaterial()
        {
            try
            {
                var shader = Shader.Find("Legacy Shaders/Particles/Alpha Blended");
                if (shader != null) return new Material(shader);
            }
            catch { }
            try
            {
                var shader = Shader.Find("Universal Render Pipeline/Particles/Unlit");
                if (shader != null) return new Material(shader);
            }
            catch { }
            return null;
        }

        private void EnsureSun()
        {
            if (_sun != null) return;
            var light = FindObjectOfType<Light>();
            if (light != null && light.type == LightType.Directional)
            {
                _sun = light;
                return;
            }
            var go = new GameObject("Sun");
            go.transform.SetParent(transform, false);
            _sun = go.AddComponent<Light>();
            _sun.type = LightType.Directional;
            _sun.intensity = 1f;
            _sun.shadows = LightShadows.Soft;
        }

        public float GetRarityBoost(Huntix.Core.EggElement element)
        {
            switch (CurrentWeather)
            {
                case WeatherType.RAIN:
                    return element == Huntix.Core.EggElement.WATER ? 1.5f : 1.0f;
                case WeatherType.SNOW:
                    return element == Huntix.Core.EggElement.EARTH ? 1.5f : 1.0f;
                case WeatherType.WINDY:
                    return element == Huntix.Core.EggElement.AIR ? 1.5f : 1.0f;
                case WeatherType.STORM:
                    return element == Huntix.Core.EggElement.FIRE ? 1.5f : 1.0f;
                default:
                    return 1.0f;
            }
        }
    }
}
