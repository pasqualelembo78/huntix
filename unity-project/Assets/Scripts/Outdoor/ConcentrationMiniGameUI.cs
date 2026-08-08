using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using Huntix.Bridge;

namespace Huntix.Outdoor
{
    /// <summary>
    /// ConcentrationMiniGameUI — mini-game "Concentration" (cattura corrispondenze):
    /// mostra 4-6 cerchi colorati. Il player clicca una coppia;
    /// se uguale, viene contato. Altrimenti la coppia esce.
    /// UI costruita a runtime (nessuna dipendenza dalla scena).
    /// </summary>
    public class ConcentrationMiniGameUI : MonoBehaviour
    {
        public static ConcentrationMiniGameUI Instance { get; private set; }

        private Canvas _canvas;
        private GameObject _panel;
        private Text _title;
        private GameObject[] _circles;
        private int[] _selected;
        private string[] _colors;
        private int _round = 0;
        private int _score = 0;
        private string _eggId = "";
        private bool _active = false;
        private bool _pairsReady = false;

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
            _round = 0;
            _score = 0;
            _pairsReady = false;
            _active = true;
            if (_title != null) _title.text = $"Concentration: {egg.displayLabel} ({egg.rarity})";
            if (_panel != null) _panel.SetActive(true);
            StartRound();
        }

        private void StartRound()
        {
            _round++;
            _selected = new int[2];
            _pairsReady = true;
            // Genera 4 colori casuali
            string[] colors = new string[] { "rosso", "blu", "verde", "giallo" };
            _colors = colors;
            // Crea i cerchi
            if (_circles != null) foreach (var c in _circles) Destroy(c);
            _circles = new GameObject[4];
            for (int i = 0; i < 4; i++)
            {
                var c = new GameObject($"Circle_{i}");
                c.transform.SetParent(_panel.transform, false);
                c.AddComponent<RectTransform>().anchorMin = new Vector2(0.5f, 0.5f);
                c.AddComponent<RectTransform>().anchorMax = new Vector2(0.5f, 0.5f);
                c.AddComponent<RectTransform>().sizeDelta = new Vector2(100f, 100f);
                c.AddComponent<RectTransform>().anchoredPosition = new Vector2(0f, 60f * i - 80f);
                var im = c.AddComponent<Image>();
                im.color = Color.Lerp(Color.red, new Color(1, 1, 1, 1), (float)i / 4f);
                im.sprite = null;
                _circles[i] = c;
            }
        }

        private void OnCircleTapped(int index)
        {
            if (!_active || _pairsReady) return;
            // Se non ho ancora selezionato il primo, seleziona
            if (_selected.Length < 2)
            {
                _selected[0] = index;
                _pairsReady = false;
                // Evidenzia il cerchio selezionato
                foreach (var c in _circles)
                    c.GetComponent<Image>().color = Color.gray;
                _circles[index].GetComponent<Image>().color = Color.yellow;
                return;
            }
            // Secondo: verifica corrispondenza
            var c1 = _circles[_selected[0]];
            var c2 = _circles[_selected[1]];
            if (c1 != null && c2 != null)
            {
                c1.GetComponent<Image>().color = Color.gray;
                c2.GetComponent<Image>().color = Color.gray;
            }
            if (index == _selected[0] || index == _selected[1])
            {
                _score++;
                if (_title != null) _title.text = $"Cattura! {_score} coppie";
                if (_pairsReady)
                {
                    _pairsReady = false;
                    StartRound();
                }
            }
            else
            {
                // Pippo
                UnityBridge.ShowToast("Corretto!");
                _pairsReady = true;
            }
        }

        private void OnClosePressed()
        {
            _active = false;
            if (_panel != null) _panel.SetActive(false);
        }

        private void BuildUI()
        {
            var canvasGo = new GameObject("ConcentrationCanvas");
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

            _title = MakeText(_panel.transform, "Concentration!", 34, new Vector2(0f, 120f));
            _title.alignment = TextAnchor.MiddleCenter;

            // Indicatore punteggio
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

            // Seleziona prima coppia
            _selected = new int[2];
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