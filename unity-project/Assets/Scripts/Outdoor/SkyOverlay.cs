using UnityEngine;
using UnityEngine.UI;
using Huntix.Core;
using Huntix.Weather;

namespace Huntix.Outdoor
{
    public class SkyOverlay : MonoBehaviour
    {
        public static SkyOverlay Instance { get; private set; }

        [Header("References")]
        public Camera normalCamera;
        public Light sun;
        public ParticleSystem cloudParticles;
        public ParticleSystem rainParticles;
        public ParticleSystem snowParticles;
        public Material skyboxNormal;
        public Material skyboxEvent;
        public Canvas eventCanvas;

        [Header("Event Overlays")]
        public Image eventBanner;
        public Text eventTimerText;
        public Text eventMultiplierText;

        private bool _isEventActive;
        private float _eventTimer;
        private float _eventDuration;
        private Color _eventColor;
        private Text _bannerLabel;

        private void Awake()
        {
            if (Instance != null && Instance != this)
            {
                Destroy(gameObject);
                return;
            }
            Instance = this;
            DontDestroyOnLoad(gameObject);
            BuildRuntimeUI();
        }

        private void Start()
        {
            if (GameModeManager.Instance != null)
                GameModeManager.Instance.ModeChanged += OnModeChanged;
        }

        private void OnDestroy()
        {
            if (GameModeManager.Instance != null)
                GameModeManager.Instance.ModeChanged -= OnModeChanged;
        }

        private void OnModeChanged(GameRenderMode mode)
        {
            ApplySkyForMode(mode);
        }

        private void ApplySkyForMode(GameRenderMode mode)
        {
            if (mode == GameRenderMode.AR && normalCamera != null)
            {
                normalCamera.gameObject.SetActive(false);
            }
            else if (mode == GameRenderMode.Normal && normalCamera != null)
            {
                normalCamera.gameObject.SetActive(true);
                if (sun != null) sun.enabled = true;
                if (cloudParticles != null) cloudParticles.Play();
            }
        }

        public void SetWeather(float hourOfDay, Huntix.Core.WeatherType weather)
        {
            if (sun != null)
            {
                float sunAngle = Mathf.Lerp(20f, -20f, hourOfDay / 24f);
                sun.transform.localRotation = Quaternion.Euler(sunAngle, 0f, 0f);
                float intensity = Mathf.Lerp(0.3f, 1.2f, Mathf.Clamp01(sunAngle / 90f));
                sun.intensity = intensity;
            }

            if (rainParticles != null)
            {
                if (weather == Huntix.Core.WeatherType.RAIN || weather == Huntix.Core.WeatherType.STORM)
                    rainParticles.Play();
                else
                    rainParticles.Stop();
            }

            if (snowParticles != null)
            {
                if (weather == Huntix.Core.WeatherType.SNOW)
                    snowParticles.Play();
                else
                    snowParticles.Stop();
            }

            if (cloudParticles != null)
            {
                if (weather == Huntix.Core.WeatherType.CLOUDY || weather == Huntix.Core.WeatherType.FOG)
                    cloudParticles.Play();
                else
                    cloudParticles.Stop();
            }
        }

        public void StartEventOverlay(string title, string emoji, Color color, float durationSeconds)
        {
            _isEventActive = true;
            _eventTimer = 0f;
            _eventDuration = durationSeconds;
            _eventColor = color;

            if (eventBanner != null)
            {
                eventBanner.gameObject.SetActive(true);
                eventBanner.color = color;
                if (_bannerLabel != null)
                    _bannerLabel.text = $"{emoji} {title}";
            }

            if (eventMultiplierText != null)
            {
                string mult = "";
                if (GameManager.Instance != null && GameManager.Instance.IsInUnity)
                {
                    var lem = Huntix.Core.LiveEventManager.Instance;
                    if (lem != null && lem.XpMultiplier > 1f) mult = $"×{lem.XpMultiplier} XP";
                }
                eventMultiplierText.text = mult;
            }

            if (skyboxNormal != null && skyboxEvent != null)
            {
                if (!GameModeManager.ARMode)
                {
                    RenderSettings.skybox = skyboxEvent;
                }
            }

            Debug.Log($"[SkyOverlay] Evento live avviato: {title} ({emoji}) per {durationSeconds}s");
        }

        public void EndEventOverlay()
        {
            _isEventActive = false;
            if (eventBanner != null) eventBanner.gameObject.SetActive(false);
            if (skyboxEvent != null && skyboxNormal != null)
            {
                RenderSettings.skybox = skyboxNormal;
            }
            Debug.Log("[SkyOverlay] Evento live terminato");
        }

        private void Update()
        {
            if (_isEventActive)
            {
                _eventTimer += Time.deltaTime;
                float remaining = _eventDuration - _eventTimer;
                if (remaining <= 0f)
                {
                    EndEventOverlay();
                }
                else if (eventTimerText != null)
                {
                    int mins = Mathf.CeilToInt(remaining / 60f);
                    eventTimerText.text = $"{mins}m";
                }
            }
        }

        private void BuildRuntimeUI()
        {
            if (eventCanvas == null)
            {
                var canvasGo = new GameObject("SkyOverlayCanvas");
                canvasGo.transform.SetParent(transform);
                eventCanvas = canvasGo.AddComponent<Canvas>();
                eventCanvas.renderMode = RenderMode.ScreenSpaceOverlay;
                canvasGo.AddComponent<CanvasScaler>().uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
                canvasGo.AddComponent<GraphicRaycaster>();
            }

            if (eventBanner == null)
            {
                var bannerGo = new GameObject("EventBanner");
                bannerGo.transform.SetParent(eventCanvas.transform);
                var bannerRect = bannerGo.AddComponent<RectTransform>();
                bannerRect.anchorMin = new Vector2(0.5f, 1f);
                bannerRect.anchorMax = new Vector2(0.5f, 1f);
                bannerRect.sizeDelta = new Vector2(400f, 80f);
                bannerRect.anchoredPosition = new Vector2(0f, -20f);
                eventBanner = bannerGo.AddComponent<Image>();
                eventBanner.color = new Color(0.2f, 0.1f, 0.5f, 0.8f);
                eventBanner.raycastTarget = false;
                eventBanner.gameObject.SetActive(false);

                var label = new GameObject("Label").AddComponent<Text>();
                label.font = Resources.GetBuiltinResource<Font>("Arial.ttf");
                label.text = "⚔️ EVENTO LIVE";
                label.fontSize = 24;
                label.color = Color.white;
                label.alignment = TextAnchor.MiddleCenter;
                label.rectTransform.SetParent(bannerGo.transform);
                label.rectTransform.anchorMin = Vector2.zero;
                label.rectTransform.anchorMax = Vector2.one;
                label.rectTransform.offsetMin = Vector2.zero;
                label.rectTransform.offsetMax = Vector2.zero;
                _bannerLabel = label;
            }

            if (eventTimerText == null && eventBanner != null)
            {
                var timerGo = new GameObject("TimerText");
                timerGo.transform.SetParent(eventBanner.rectTransform);
                var timerRect = timerGo.AddComponent<RectTransform>();
                timerRect.anchorMin = new Vector2(1f, 1f);
                timerRect.anchorMax = new Vector2(1f, 1f);
                timerRect.sizeDelta = new Vector2(120f, 40f);
                timerRect.anchoredPosition = new Vector2(-16f, -12f);
                eventTimerText = timerGo.AddComponent<Text>();
                eventTimerText.font = Resources.GetBuiltinResource<Font>("Arial.ttf");
                eventTimerText.text = "";
                eventTimerText.fontSize = 18;
                eventTimerText.color = Color.white;
                eventTimerText.alignment = TextAnchor.MiddleCenter;
                eventTimerText.raycastTarget = false;
            }
        }
    }
}
