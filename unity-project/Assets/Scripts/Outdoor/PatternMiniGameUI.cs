using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using Huntix.Bridge;

namespace Huntix.Outdoor
{
    /// <summary>
    /// PatternMiniGameUI — mini-game "Pattern" (riconoscimento sequenza):
    /// mostra una sequenza di simboli; il player deve ripetere la sequenza.
    /// UI costruita a runtime (nessuna dipendenza dalla scena).
    /// </summary>
    public class PatternMiniGameUI : MonoBehaviour
    {
        public static PatternMiniGameUI Instance { get; private set; }

        private Canvas _canvas;
        private GameObject _panel;
        private Text _title;
        private GameObject[] _buttons;
        private string[] _sequence;
        private int _level = 0;
        private int _playerInput = 0;
        private int _score = 0;
        private bool _active = false;
        private bool _showing = false;
        private string _eggId = "";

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
            if (_title != null) _title.text = $"Pattern: {egg.displayLabel} ({egg.rarity})";
            if (_panel != null) _panel.SetActive(true);
            StartSequence();
        }

        private void StartSequence()
        {
            _showing = true;
            // Genera sequenza di 3 simboli
            _sequence = new string[] { "a", "b", "c" };
            for (int i = 0; i < _sequence.Length; i++)
            {
                int delay = 0.5f;
                StartCoroutine(ShowStep(i, delay));
                yield break;
            }
        }

        private System.Collections.IEnumerator ShowStep(int step, float delay)
        {
            if (_showing)
            {
                yield return new WaitForSeconds(delay);
                ShowButton(step);
                yield return new WaitForSeconds(0.4f);
                _showing = false;
            }
        }

        private void ShowButton(int index)
        {
            // Crea 4 pulsanti (a, b, c, d)
            if (_buttons == null)
            {
                _buttons = new GameObject[4];
                for (int i = 0; i < 4; i++)
                {
                    var b = new GameObject($"Button_{i}");
                    b.transform.SetParent(_panel.transform, false);
                    b.AddComponent<RectTransform>().anchorMin = new Vector2(0.5f, 0.5f);
                    b.AddComponent<RectTransform>().anchorMax = new Vector2(0.5f, 0.5f);
                    b.AddComponent<RectTransform>().sizeDelta = new Vector2(100f, 60f);
                    b.AddComponent<RectTransform>().anchoredPosition = new Vector2(0f, -80f - i * 80f);
                    var im = b.AddComponent<Image>();
                    im.color = new Color(0.5f, 0.5f, 0.5f, 1f);
                    im.sprite = null;
                    _buttons[i] = b;
                }
            }

            // Evidenzia il passo corrente
            for (int i = 0; i < _buttons.Length; i++)
            {
                var img = _buttons[i].GetComponent<Image>();
                if (img != null)
                {
                    img.color = (i == index) ? Color.green : Color.gray;
                    img.raycastTarget = true;
                }
            }

            // Click handler per ogni pulsante
            for (int i = 0; i < _buttons.Length; i++)
            {
                int idx = i;
                _buttons[i].GetComponent<Button>().onClick.RemoveAllListeners();
                _buttons[i].GetComponent<Button>().onClick.AddListener(() => OnTap(idx));
            }
        }

        private void OnTap(int index)
        {
            if (!_active) return;
            if (_showing) return;

            // Verifica se corrisponde al prossimo step della sequenza
            // (la sequenza è a random e il player deve ripeterla correttamente)
            // In practice:
            // - se il step è corretto, aggiungi al punteggio e crea un nuovo step
            // - se non è corretto, falli

            string[] colors = new string[] { "rosso", "blu", "verde", "giallo", "rosso", "blu", "verde", "giallo" };

            // Se è il primo passaggio, è corretto
            if (_playerInput == _level)
            {
                _score++;
                if (_title != null) _title.text = $"Corretto! {_score} step";
                _level++;
                _playerInput = 0;
                // Prossimo step
                StartSequence();
            }
        }

        private void OnClosePressed()
        {
            _active = false;
            if (_panel != null) _panel.SetActive(false);
        }

        private void BuildUI()
        {
            var canvasGo = new GameObject("PatternCanvas");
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

            _title = MakeText(_panel.transform, "Pattern!", 34, new Vector2(0f, 120f));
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