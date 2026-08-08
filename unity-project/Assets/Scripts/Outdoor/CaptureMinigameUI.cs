using UnityEngine;
using UnityEngine.UI;
using System.Text.RegularExpressions;
using Huntix.Bridge;

namespace Huntix.Outdoor
{
    /// <summary>
    /// CaptureMinigameUI — mini-game cattura (timing bar) per Esplora.
    ///
    /// Un indicatore oscilla avanti/indietro su una barra; premi "Cattura!"
    /// quando è dentro la zona verde. Se centri la zona, Bridge.TryCatchEgg
    /// esegue la cattura REALE sul motore Android (inventario/MVC/XP veri).
    /// UI costruita a runtime (nessuna dipendenza dalla scena).
    /// </summary>
    public class CaptureMinigameUI : MonoBehaviour
    {
        public static CaptureMinigameUI Instance { get; private set; }

        public bool IsActive => _active;

        private Canvas _canvas;
        private GameObject _panel;
        private Text _title;
        private RectTransform _bar;
        private RectTransform _indicator;
        private float _t = 0f;
        private const float Speed = 1.4f;
        private const float ZoneMin = 0.38f;
        private const float ZoneMax = 0.62f;
        private string _eggId = "";
        private bool _active = false;

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
            BuildUI();
            _panel.SetActive(false);
        }

        private void Update()
        {
            if (!_active || _indicator == null || _bar == null) return;
            _t += Time.deltaTime * Speed;
            float w = _bar.rect.width;
            if (w <= 0f) return;
            float halfInd = _indicator.rect.width * 0.5f;
            float min = -w * 0.5f + halfInd + 6f;
            float max = w * 0.5f - halfInd - 6f;
            float x = Mathf.Lerp(min, max, Mathf.PingPong(_t, 1f));
            _indicator.anchoredPosition = new Vector2(x, 0f);
        }

        public void StartCatch(EggState egg)
        {
            if (egg == null) return;
            _eggId = egg.id;
            _t = 0f;
            _active = true;
            if (_title != null) _title.text = $"Cattura: {egg.displayLabel}  ({egg.rarity})";
            if (_panel != null) _panel.SetActive(true);
        }

        private void OnCatchPressed()
        {
            if (!_active) return;
            float w = _bar.rect.width;
            float frac = w > 0f ? (_indicator.anchoredPosition.x + w * 0.5f) / w : 0.5f;
            if (frac >= ZoneMin && frac <= ZoneMax)
                DoCatch();
            else
                Fail("Non hai centrato la zona verde!");
        }

        private void DoCatch()
        {
            string json = UnityBridge.TryCatchEgg(_eggId, 1f);
            bool success = false;
            try
            {
                var m = Regex.Match(json, "\"success\"\\s*:\\s*(true|false)");
                if (m.Success) success = m.Groups[1].Value == "true";
            }
            catch { }
            ShowResult(success, json);
        }

        private void ShowResult(bool success, string json)
        {
            string msg = "L'uovo è fuggito! Riprova.";
            if (success)
            {
                var m = Regex.Match(json, "\"message\"\\s*:\\s*\"([^\"]*)\"");
                msg = m.Success ? m.Groups[1].Value : "Catturato!";
            }
            else
            {
                var m = Regex.Match(json, "\"message\"\\s*:\\s*\"([^\"]*)\"");
                if (m.Success) msg = m.Groups[1].Value;
            }
            UnityBridge.ShowToast(msg);
            Close();
        }

        private void Fail(string msg)
        {
            UnityBridge.ShowToast(msg);
            Close();
        }

        private void OnClosePressed()
        {
            UnityBridge.ShowToast("Cattura annullata");
            Close();
        }

        private void Close()
        {
            _active = false;
            if (_panel != null) _panel.SetActive(false);
            if (EsploraGameplayManager.Instance != null)
                EsploraGameplayManager.Instance.OnCatchResolved();
        }

        // ── UI a runtime ────────────────────────────────────────────

        private void BuildUI()
        {
            var canvasGo = new GameObject("CaptureCanvas");
            canvasGo.transform.SetParent(transform, false);
            _canvas = canvasGo.AddComponent<Canvas>();
            _canvas.renderMode = RenderMode.ScreenSpaceOverlay;
            canvasGo.AddComponent<CanvasScaler>().uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
            canvasGo.AddComponent<GraphicRaycaster>();

            _panel = new GameObject("Panel");
            _panel.transform.SetParent(_canvas.transform, false);
            var panelRect = _panel.AddComponent<RectTransform>();
            panelRect.anchorMin = Vector2.zero;
            panelRect.anchorMax = Vector2.one;
            panelRect.offsetMin = Vector2.zero;
            panelRect.offsetMax = Vector2.zero;
            var dim = _panel.AddComponent<Image>();
            dim.color = new Color(0f, 0f, 0f, 0.75f);
            dim.raycastTarget = true;

            _title = MakeText(_panel.transform, "Cattura!", 34, new Vector2(0f, 120f));
            _title.alignment = TextAnchor.MiddleCenter;

            // Barra
            var barGo = new GameObject("Bar");
            barGo.transform.SetParent(_panel.transform, false);
            _bar = barGo.AddComponent<RectTransform>();
            _bar.anchorMin = _bar.anchorMax = new Vector2(0.5f, 0.5f);
            _bar.sizeDelta = new Vector2(360f, 40f);
            _bar.anchoredPosition = new Vector2(0f, 30f);
            var barImg = barGo.AddComponent<Image>();
            barImg.color = new Color(0.15f, 0.15f, 0.15f, 1f);

            // Zona verde
            var zoneGo = new GameObject("TargetZone");
            zoneGo.transform.SetParent(_bar, false);
            var zoneRect = zoneGo.AddComponent<RectTransform>();
            zoneRect.anchorMin = zoneRect.anchorMax = new Vector2(0.5f, 0.5f);
            zoneRect.sizeDelta = new Vector2(ZoneMax * 360f - ZoneMin * 360f, 40f);
            zoneRect.anchoredPosition = Vector2.zero;
            var zoneImg = zoneGo.AddComponent<Image>();
            zoneImg.color = new Color(0.2f, 0.8f, 0.2f, 0.8f);
            zoneImg.raycastTarget = false;

            // Indicatore
            var indGo = new GameObject("Indicator");
            indGo.transform.SetParent(_bar, false);
            _indicator = indGo.AddComponent<RectTransform>();
            _indicator.anchorMin = _indicator.anchorMax = new Vector2(0.5f, 0.5f);
            _indicator.sizeDelta = new Vector2(28f, 28f);
            _indicator.anchoredPosition = Vector2.zero;
            var indImg = indGo.AddComponent<Image>();
            indImg.color = Color.white;
            indImg.raycastTarget = false;

            // Bottone cattura
            var btnGo = new GameObject("CatchButton");
            btnGo.transform.SetParent(_panel.transform, false);
            var btnRect = btnGo.AddComponent<RectTransform>();
            btnRect.anchorMin = btnRect.anchorMax = new Vector2(0.5f, 0.5f);
            btnRect.sizeDelta = new Vector2(220f, 70f);
            btnRect.anchoredPosition = new Vector2(0f, -70f);
            var btn = btnGo.AddComponent<Button>();
            var btnImg = btnGo.AddComponent<Image>();
            btnImg.color = new Color(0.2f, 0.7f, 0.9f, 1f);
            btn.targetGraphic = btnImg;
            var btnText = MakeText(btnGo.transform, "Cattura!", 30, Vector2.zero);
            btnText.alignment = TextAnchor.MiddleCenter;
            btn.onClick.AddListener(OnCatchPressed);

            // Bottone chiudi
            var closeGo = new GameObject("CloseButton");
            closeGo.transform.SetParent(_panel.transform, false);
            var closeRect = closeGo.AddComponent<RectTransform>();
            closeRect.anchorMin = closeRect.anchorMax = new Vector2(1f, 1f);
            closeRect.sizeDelta = new Vector2(80f, 50f);
            closeRect.anchoredPosition = new Vector2(-20f, -20f);
            var closeBtn = closeGo.AddComponent<Button>();
            var closeImg = closeGo.AddComponent<Image>();
            closeImg.color = new Color(0.7f, 0.2f, 0.2f, 1f);
            closeBtn.targetGraphic = closeImg;
            var closeText = MakeText(closeGo.transform, "✕", 30, Vector2.zero);
            closeText.alignment = TextAnchor.MiddleCenter;
            closeBtn.onClick.AddListener(OnClosePressed);
        }

        private static Text MakeText(Transform parent, string value, int size, Vector2 offset)
        {
            var go = new GameObject("Text");
            go.transform.SetParent(parent, false);
            var rect = go.AddComponent<RectTransform>();
            rect.anchorMin = rect.anchorMax = new Vector2(0.5f, 0.5f);
            rect.sizeDelta = new Vector2(360f, 50f);
            rect.anchoredPosition = offset;
            var text = go.AddComponent<Text>();
            text.font = DefaultFont();
            text.text = value;
            text.fontSize = size;
            text.color = Color.white;
            text.alignment = TextAnchor.MiddleCenter;
            text.horizontalOverflow = HorizontalWrapMode.Overflow;
            text.verticalOverflow = VerticalWrapMode.Overflow;
            return text;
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
