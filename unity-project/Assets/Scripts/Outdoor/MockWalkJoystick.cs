using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using Huntix.Bridge;

namespace Huntix.Outdoor
{
    /// <summary>
    /// MockWalkJoystick — levetta analogica "cammina sul posto".
    ///
    /// Trascina il pallino: Bridge.SetWalkVector(x, y) muove il giocatore sul
    /// motore Android (manager.OutdoorManager.walkStep). Rilasciando, StopWalk.
    /// Un pulsante "⏩ Avvicinati" attiva la levetta automatica
    /// (Bridge.SimulateApproach) verso l'uovo/palestra più vicina.
    /// UI costruita a runtime (nessuna dipendenza dalla scena).
    /// </summary>
    public class MockWalkJoystick : MonoBehaviour,
        IPointerDownHandler, IPointerUpHandler, IDragHandler
    {
        public static MockWalkJoystick Instance { get; private set; }

        private Canvas _canvas;
        private RectTransform _base;
        private RectTransform _knob;
        private const float Radius = 60f;

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
            BuildUI();
        }

        private void BuildUI()
        {
            var canvasGo = new GameObject("JoystickCanvas");
            canvasGo.transform.SetParent(transform, false);
            _canvas = canvasGo.AddComponent<Canvas>();
            _canvas.renderMode = RenderMode.ScreenSpaceOverlay;
            canvasGo.AddComponent<CanvasScaler>().uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
            canvasGo.AddComponent<GraphicRaycaster>();

            // Base: riceve il drag (raycastTarget true)
            _base = MakeCircle("JoystickBase", new Color(1f, 1f, 1f, 0.35f), Radius * 2f, _canvas.transform, true);
            _base.anchorMin = _base.anchorMax = new Vector2(0f, 0f);
            _base.pivot = new Vector2(0f, 0f);
            _base.anchoredPosition = new Vector2(36f, 36f);

            // Knob: solo visuale (raycastTarget false)
            _knob = MakeCircle("JoystickKnob", new Color(0.3f, 0.9f, 0.4f, 0.9f), Radius, _base, false);
            _knob.anchorMin = _knob.anchorMax = new Vector2(0.5f, 0.5f);
            _knob.anchoredPosition = Vector2.zero;

            // Pulsante "Avvicinati" (levetta auto)
            var btnGo = new GameObject("ApproachButton");
            btnGo.transform.SetParent(_canvas.transform, false);
            var btnRect = btnGo.AddComponent<RectTransform>();
            btnRect.anchorMin = btnRect.anchorMax = new Vector2(1f, 0f);
            btnRect.pivot = new Vector2(1f, 0f);
            btnRect.sizeDelta = new Vector2(150f, 60f);
            btnRect.anchoredPosition = new Vector2(-24f, 36f);
            var btn = btnGo.AddComponent<Button>();
            var btnImg = btnGo.AddComponent<Image>();
            btnImg.color = new Color(0.2f, 0.7f, 0.9f, 0.9f);
            btn.targetGraphic = btnImg;
            var btnText = new GameObject("Text");
            btnText.transform.SetParent(btnGo.transform, false);
            var textRect = btnText.AddComponent<RectTransform>();
            textRect.anchorMin = textRect.anchorMax = Vector2.one * 0.5f;
            textRect.sizeDelta = new Vector2(150f, 40f);
            var text = btnText.AddComponent<Text>();
            text.font = DefaultFont();
            text.text = "⏩ Avvicinati";
            text.fontSize = 22;
            text.color = Color.white;
            text.alignment = TextAnchor.MiddleCenter;
            btn.onClick.AddListener(OnApproachPressed);
        }

        private void OnApproachPressed()
        {
            string msg = UnityBridge.SimulateApproach();
            if (!string.IsNullOrEmpty(msg))
                UnityBridge.ShowToast(msg);
        }

        private static RectTransform MakeCircle(string name, Color color, float diameter, Transform parent, bool raycast)
        {
            var go = new GameObject(name);
            go.transform.SetParent(parent, false);
            var rect = go.AddComponent<RectTransform>();
            rect.sizeDelta = new Vector2(diameter, diameter);
            var img = go.AddComponent<Image>();
            img.sprite = CircleSprite();
            img.color = color;
            img.raycastTarget = raycast;
            return rect;
        }

        private static Sprite CircleSprite()
        {
            const int size = 128;
            var tex = new Texture2D(size, size, TextureFormat.RGBA32, false);
            float r = size / 2f;
            var px = new Color32[size * size];
            for (int y = 0; y < size; y++)
            {
                for (int x = 0; x < size; x++)
                {
                    float dx = x - r + 0.5f;
                    float dy = y - r + 0.5f;
                    px[y * size + x] = (dx * dx + dy * dy) <= r * r
                        ? new Color32(255, 255, 255, 255)
                        : new Color32(0, 0, 0, 0);
                }
            }
            tex.SetPixels32(px);
            tex.Apply();
            return Sprite.Create(tex, new Rect(0, 0, size, size), new Vector2(0.5f, 0.5f));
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

        // ── Eventi pointer ──────────────────────────────────────────

        public void OnPointerDown(PointerEventData eventData)
        {
            UpdateKnob(eventData);
        }

        public void OnDrag(PointerEventData eventData)
        {
            UpdateKnob(eventData);
        }

        public void OnPointerUp(PointerEventData eventData)
        {
            _knob.anchoredPosition = Vector2.zero;
            UnityBridge.StopWalk();
        }

        private void UpdateKnob(PointerEventData eventData)
        {
            Vector2 local;
            RectTransformUtility.ScreenPointToLocalPointInRectangle(
                _base, eventData.position, eventData.pressEventCamera, out local);
            Vector2 v = local;
            if (v.magnitude > Radius) v = v.normalized * Radius;
            _knob.anchoredPosition = v;
            Vector2 n = Radius > 0f ? v / Radius : Vector2.zero;
            if (n.magnitude > 1f) n = n.normalized;
            UnityBridge.SetWalkVector(n.x, n.y);
        }
    }
}
