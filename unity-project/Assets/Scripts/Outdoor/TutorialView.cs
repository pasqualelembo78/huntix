using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using Huntix.Bridge;

namespace Huntix.Outdoor
{
    /// <summary>
    /// TutorialView — tutorial 4 step (OutdoorTutorialActivity → Unity).
    /// Mostra 4 step con emoji, titolo, descrizione e pulsanti "Avanti / Indietro / Salta".
    /// UI costruita a runtime (nessuna dipendenza dalla scena).
    /// </summary>
    public class TutorialView : MonoBehaviour
    {
        public static TutorialView Instance { get; private set; }

        [Header("Step Data")]
        private static readonly string[] stepEmojis = { "🎯", "📱", "⚡", "🏆" };
        private static readonly string[] stepTitles = {
            "Caccia alle Uova",
            "Modalità AR",
            "Cattura e Ricompense",
            "Eventi e Sfide"
        };
        private static readonly string[] stepDescriptions = {
            "Cammina per la città e trova uova magiche nascoste nei dintorni. Più ti avvicini, più il radar indica la direzione.",
            "Attiva la vista AR per vedere le uova nel mondo reale. Segui la freccia e avvicinati per catturarle.",
            "Quando sei vicino, premi il pulsante Cattura. Uova rare danno più MVP e XP. Raccogli tutte le rarità!",
            "Partecipa agli eventi settimanali per bonus moltiplicatori. Controlla il calendario per gli orari."
        };

        private Canvas _canvas;
        private GameObject _panel;
        private Text _title;
        private Text _desc;
        private Text _stepLabel;
        private GameObject[] _dots;
        private int _currentStep;
        private bool _active;

        private void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
            BuildUI();
            ShowStep(0);
        }

        private void OnDestroy()
        {
            if (Instance == this) Instance = null;
        }

        private void BuildUI()
        {
            var canvasGo = new GameObject("TutorialCanvas");
            canvasGo.transform.SetParent(transform, false);
            _canvas = canvasGo.AddComponent<Canvas>();
            _canvas.renderMode = RenderMode.ScreenSpaceOverlay;
            canvasGo.AddComponent<CanvasScaler>().uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
            canvasGo.AddComponent<GraphicRaycaster>();

            _panel = new GameObject("Panel");
            _panel.transform.SetParent(_canvas.transform, false);
            var panelRect = _panel.AddComponent<RectTransform>();
            panelRect.anchorMin = new Vector2(0.5f, 0f);
            panelRect.anchorMax = new Vector2(0.5f, 1f);
            panelRect.offsetMin = Vector2.zero;
            panelRect.offsetMax = Vector2.zero;
            panelRect.sizeDelta = new Vector2(500f, 800f);
            panelRect.anchoredPosition = new Vector2(0f, 30f);
            var dim = _panel.AddComponent<Image>();
            dim.color = new Color(0f, 0f, 0f, 0.82f);
            dim.raycastTarget = true;

            // Titolo
            _title = MakeText(_panel.transform, stepEmojis[0] + " " + stepTitles[0], 42, new Vector2(0f, 260f));
            _title.alignment = TextAnchor.MiddleCenter;

            // Descrizione
            _desc = MakeText(_panel.transform, stepDescriptions[0], 22, new Vector2(0f, 200f));
            _desc.alignment = TextAnchor.MiddleCenter;

            // Step indicator
            var indicator = new GameObject("StepIndicator");
            indicator.transform.SetParent(_panel.transform, false);
            _stepLabel = new GameObject("StepLabel").AddComponent<Text>();
            _stepLabel.font = DefaultFont();
            _stepLabel.fontSize = 18;
            _stepLabel.color = Color.white;
            _stepLabel.alignment = TextAnchor.MiddleCenter;

            _dots = new GameObject[4];
            for (int i = 0; i < 4; i++)
            {
                var dot = new GameObject($"Dot_{i}");
                dot.transform.SetParent(_panel.transform, false);
                var dotRect = dot.AddComponent<RectTransform>();
                dotRect.anchorMin = new Vector2(0.5f, 0f);
                dotRect.anchorMax = new Vector2(0.5f, 0f);
                dotRect.sizeDelta = new Vector2(20f, 20f);
                dotRect.anchoredPosition = new Vector2(0f, -80f + i * 30f);
                var dotImg = dot.AddComponent<Image>();
                dotImg.color = new Color(0.5f, 0.5f, 0.5f, 0.5f);
                dotImg.raycastTarget = false;
                _dots[i] = dot;
            }

            // Pulsanti
            var btnGo = new GameObject("Buttons");
            btnGo.transform.SetParent(_panel.transform, false);
            var btnLayout = new GameObject("Layout");
            btnLayout.transform.SetParent(btnGo.transform, false);
            var btnLayoutRect = btnLayout.AddComponent<RectTransform>();
            btnLayoutRect.anchorMin = new Vector2(0.5f, 1f);
            btnLayoutRect.anchorMax = new Vector2(0.5f, 1f);
            btnLayoutRect.sizeDelta = new Vector2(400f, 55f);
            btnLayoutRect.anchoredPosition = new Vector2(0f, -240f);

            // Avanti
            var nextBtn = new GameObject("NextBtn");
            nextBtn.transform.SetParent(btnLayout.transform, false);
            var nextRect = nextBtn.AddComponent<RectTransform>();
            nextRect.anchorMin = new Vector2(0.5f, 0.5f);
            nextRect.anchorMax = new Vector2(0.5f, 0.5f);
            nextRect.sizeDelta = new Vector2(150f, 45f);
            nextRect.anchoredPosition = new Vector2(140f, 0f);
            var nextBtnImg = nextBtn.AddComponent<Image>();
            nextBtnImg.color = new Color(0.2f, 0.7f, 0.9f, 1f);
            nextBtn.AddComponent<Button>().onClick.AddListener(() => { _currentStep++; ShowStep(_currentStep); });

            // Indietro
            var prevBtn = new GameObject("PrevBtn");
            prevBtn.transform.SetParent(btnLayout.transform, false);
            var prevRect = prevBtn.AddComponent<RectTransform>();
            prevRect.anchorMin = new Vector2(0.5f, 0.5f);
            prevRect.anchorMax = new Vector2(0.5f, 0.5f);
            prevRect.sizeDelta = new Vector2(150f, 45f);
            prevRect.anchoredPosition = new Vector2(-140f, 0f);
            var prevBtnImg = prevBtn.AddComponent<Image>();
            prevBtnImg.color = new Color(0.2f, 0.7f, 0.9f, 1f);
            prevBtn.AddComponent<Button>().onClick.AddListener(() => { _currentStep--; ShowStep(_currentStep); });

            // Salta
            var skipBtn = new GameObject("SkipBtn");
            skipBtn.transform.SetParent(btnLayout.transform, false);
            var skipRect = skipBtn.AddComponent<RectTransform>();
            skipRect.anchorMin = new Vector2(0.5f, 0.5f);
            skipRect.anchorMax = new Vector2(0.5f, 0.5f);
            skipRect.sizeDelta = new Vector2(150f, 45f);
            skipRect.anchoredPosition = new Vector2(0f, -80f);
            var skipBtnImg = skipBtn.AddComponent<Image>();
            skipBtnImg.color = new Color(0.7f, 0.2f, 0.2f, 1f);
            skipBtn.AddComponent<Button>().onClick.AddListener(() => { FinishTutorial(); });

            _stepLabel.font = DefaultFont();
        }

        private void ShowStep(int step)
        {
            _currentStep = Mathf.Clamp(step, 0, 3);
            for (int i = 0; i < 4; i++)
                _dots[i].GetComponent<Image>().color = i == _currentStep ? new Color(0.2f, 0.8f, 0.2f, 1f) : new Color(0.4f, 0.4f, 0.4f, 1f);

            _title.text = stepEmojis[_currentStep] + " " + stepTitles[_currentStep];
            _desc.text = stepDescriptions[_currentStep];
            _stepLabel.text = $"Passo {(_currentStep + 1)}/{4}";

            for (int i = 0; i < 4; i++)
                _dots[i].gameObject.SetActive(i == _currentStep);
        }

        private void FinishTutorial()
        {
            _active = false;
            _panel.SetActive(false);
            // L'utente può iniziare la caccia
            UnityBridge.ShowToast("Tutorial completato! Ora sei pronto a cacciare!");
            // Aggiungi preferensi
            UnityBridge.SetSharedPreference("tutorial_seen", "true");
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