using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using Huntix.Bridge;

namespace Huntix.Outdoor
{
    /// <summary>
    /// ElementShieldMiniGameUI — mini-game "ElementShield" (scudo difensivo):
    /// un blocco scudo si muove verso l'oggetto; il player deve toccarlo
    /// (toccandolo) per difendersi. Se non tocca, perde.
    /// UI costruita a runtime (nessuna dipendenza dalla scena).
    /// </summary>
    public class ElementShieldMiniGameUI : MonoBehaviour
    {
        public static ElementShieldMiniGameUI Instance { get; private set; }

        private Canvas _canvas;
        private GameObject _panel;
        private Text _title;
        private GameObject _shield;
        private GameObject[] _obstacles;
        private int _score = 0;
        private int _level = 0;
        private bool _active = false;
        private string _eggId = "";
        private float _shieldPos = 0f;

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
            BuildUI();
        }

        private void Update()
        {
            if (!_active) return;
        }

        public void StartCatch(EggState egg)
        {
            if (egg == null) return;
            _eggId = egg.id;
            _level = 0;
            _score = 0;
            _active = true;
            if (_title != null) _title.text = $"ElementShield: {egg.displayLabel} ({egg.rarity})";
            if (_panel != null) _panel.SetActive(true);
            StartObstacles();
        }

        private void StartObstacles()
        {
            // Crea il blocco scudo (player)
            _shield = new GameObject("Shield");
            _shield.transform.SetParent(_panel.transform, false);
            _shield.AddComponent<RectTransform>().anchorMin = new Vector2(0.5f, 0.5f);
            _shield.AddComponent<RectTransform>().anchorMax = new Vector2(0.5f, 0.5f);
            _shield.AddComponent<RectTransform>().sizeDelta = new Vector2(60f, 60f);
            _shield.AddComponent<RectTransform>().anchoredPosition = new Vector2(0f, 0f);
            var shieldImg = _shield.AddComponent<Image>();
            shieldImg.color = new Color(0, 1f, 0.5f, 1f); // verde

            // Crea ostacoli
            _obstacles = new GameObject[5];
            for (int i = 0; i < _obstacles.Length; i++)
            {
                var o = new GameObject($"Obstacle_{i}");
                o.transform.SetParent(_panel.transform, false);
                o.AddComponent<RectTransform>().anchorMin = new Vector2(0.5f, 0.5f);
                o.AddComponent<RectTransform>().anchorMax = new Vector2(0.5f, 0.5f);
                o.AddComponent<RectTransform>().sizeDelta = new Vector2(60f, 60f);
                o.AddComponent<RectTransform>().anchoredPosition = new Vector2(0f, 140f - i * 30f);
                var oImg = o.AddComponent<Image>();
                oImg.color = new Color(1f, 0.2f, 0.2f, 1f); // rosso
                _obstacles[i] = o;
            }

            // Tocca meccanismo
            _shield.GetComponent<RectTransform>().anchoredPosition = new Vector2(0f, 0f);
        }

        private void OnShieldTapped()
        {
            if (!_active) return;
            _score++;
            _level++;
            if (_title != null) _title.text = $"Scudo! {_score} punteggio";
            // Sposta l'obstacolo successivo
            if (_obstacles != null)
                _obstacles[0].GetComponent<RectTransform>().anchoredPosition =
                    new Vector2(0f, 140f - Mathf.Min(_level, 5) * 30f);
        }

        private void OnClosePressed()
        {
            _active = false;
            if (_panel != null) _panel.SetActive(false);
        }

        private void BuildUI()
        {
            var canvasGo = new GameObject("ShieldCanvas");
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

            _title = MakeText(_panel.transform, "ElementShield!", 34, new Vector2(0f, 120f));
            _title.alignment = TextAnchor.MiddleCenter;

            // Score
            var scoreGo = new GameObject("Score");
            scoreGo.transform.SetParent(_panel.transform, false);
            var scoreRect = scoreGo.AddComponent<RectTransform>();
            scoreRect.anchorMin = new Vector2(0f, 0f);
            scoreRect.anchorMax = new Vector2(1f, 0f);
            scoreRect.sizeDelta = new Vector2(400f, 50f);
            scoreRect.anchoredPosition = new Vector2(0f, 120f);
            var scoreText = scoreGo.AddComponent<Text>();
            scoreText.font = DefaultFont();
            scoreText.text = "Punteggio: 0";
            scoreText.fontSize = 28;
            scoreText.color = Color.white;
            scoreText.alignment = TextAnchor.MiddleCenter;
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