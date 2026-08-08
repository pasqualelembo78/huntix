using UnityEngine;
using UnityEngine.UI;
using System.Collections;
using System.Collections.Generic;

namespace Huntix.Minigames
{
    /// <summary>
    /// 🧠 Memory (porting C# di MemoryGameActivity).
    /// Trova tutte le 8 coppie di uova: meno mosse = più MVC.
    /// </summary>
    public class MemoryPanel : MiniGamePanel
    {
        private static readonly string[] EGG_PAIRS =
        {
            "\U0001F95A\u2764\uFE0F", "\U0001F95A\U0001F535", "\U0001F95A\U0001F7E2", "\U0001F95A\U0001F7E1",
            "\U0001F95A\U0001F7E3", "\U0001F95A\u2B50", "\U0001F95A\U0001F48E", "\U0001F95A\U0001F451"
        };

        private readonly List<string> _cards = new List<string>();
        private readonly List<int> _flipped = new List<int>();
        private Button[] _buttons;
        private Image[] _cardImgs;
        private Text[] _cardTexts;
        private int _moves;
        private int _matchedPairs;
        private bool _locked;

        protected override void BuildGame()
        {
            var col = MakeColumn(_content);

            MakeText(col, _def.emoji + " " + _def.label, 40, FontStyle.Bold, TextAnchor.MiddleCenter, accent);
            _levelText = MakeText(col, "", 22, FontStyle.Normal, TextAnchor.MiddleCenter, dim);
            _scoreText = MakeText(col, "Mosse: 0", 28, FontStyle.Bold, TextAnchor.MiddleCenter, Color.white);

            var gridGo = new GameObject("Grid", typeof(RectTransform), typeof(GridLayoutGroup), typeof(Image));
            gridGo.transform.SetParent(col, false);
            var grt = gridGo.GetComponent<RectTransform>();
            grt.sizeDelta = new Vector2(880f, 880f);
            var grid = gridGo.GetComponent<GridLayoutGroup>();
            grid.cellSize = new Vector2(205f, 205f);
            grid.spacing = new Vector2(10f, 10f);
            grid.constraint = GridLayoutGroup.Constraint.FixedColumnCount;
            grid.constraintCount = 4;
            gridGo.GetComponent<Image>().color = Color.clear;

            _buttons = new Button[16];
            _cardImgs = new Image[16];
            _cardTexts = new Text[16];
            for (int i = 0; i < 16; i++)
            {
                int idx = i;
                var btnGo = new GameObject("Card", typeof(RectTransform), typeof(Image), typeof(Button));
                btnGo.transform.SetParent(gridGo.transform, false);
                var img = btnGo.GetComponent<Image>();
                img.color = cardBg;
                _cardImgs[i] = img;

                var btn = btnGo.GetComponent<Button>();
                _buttons[i] = btn;
                var colors = btn.colors;
                colors.normalColor = Color.white;
                colors.highlightedColor = new Color(0.85f, 0.85f, 0.85f);
                btn.colors = colors;
                btn.onClick.AddListener(() => OnCardFlipped(idx));

                var lbl = new GameObject("Value", typeof(RectTransform), typeof(Text));
                lbl.transform.SetParent(btnGo.transform, false);
                var lrt = lbl.GetComponent<RectTransform>();
                lrt.anchorMin = Vector2.zero;
                lrt.anchorMax = Vector2.one;
                lrt.offsetMin = Vector2.zero;
                lrt.offsetMax = Vector2.zero;
                var t = lbl.GetComponent<Text>();
                t.font = DefaultFont();
                t.fontSize = 60;
                t.alignment = TextAnchor.MiddleCenter;
                t.text = "\u2753";
                t.horizontalOverflow = HorizontalWrapMode.Overflow;
                t.verticalOverflow = VerticalWrapMode.Overflow;
                _cardTexts[i] = t;
            }

            var row2 = new GameObject("Row", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            row2.transform.SetParent(col, false);
            var r2rt = row2.GetComponent<RectTransform>();
            r2rt.sizeDelta = new Vector2(640f, 100f);
            row2.GetComponent<HorizontalLayoutGroup>().spacing = 10f;
            MakeButton(row2.transform, "\u274C  Esci", 26, dim, Close);

            Restart();
        }

        protected override void Restart()
        {
            _moves = 0;
            _matchedPairs = 0;
            _flipped.Clear();
            _locked = false;
            _running = true;
            _cards.Clear();
            foreach (string s in EGG_PAIRS) _cards.Add(s);
            foreach (string s in EGG_PAIRS) _cards.Add(s);
            for (int i = 0; i < _cards.Count; i++)
            {
                int j = Random.Range(i, _cards.Count);
                string tmp = _cards[i];
                _cards[i] = _cards[j];
                _cards[j] = tmp;
            }
            for (int i = 0; i < 16; i++)
            {
                _cardImgs[i].color = cardBg;
                _cardTexts[i].text = "\u2753";
                _buttons[i].interactable = true;
            }
            if (_scoreText != null) _scoreText.text = "Mosse: 0";
            var overlay = _content.Find("Overlay");
            if (overlay != null) Destroy(overlay.gameObject);
        }

        private void OnCardFlipped(int index)
        {
            if (_locked || _flipped.Contains(index) || index < 0 || index >= _cards.Count) return;
            if (!_running) return;

            _cardImgs[index].color = Color.white;
            _cardTexts[index].text = _cards[index];
            _buttons[index].interactable = false;
            _flipped.Add(index);

            if (_flipped.Count == 2)
            {
                _moves++;
                if (_scoreText != null) _scoreText.text = "Mosse: " + _moves;
                _locked = true;
                int i1 = _flipped[0];
                int i2 = _flipped[1];
                if (_cards[i1] == _cards[i2])
                {
                    _matchedPairs++;
                    StartCoroutine(MatchFlash(i1, i2));
                    _flipped.Clear();
                    _locked = false;
                    if (_matchedPairs == 8) StartCoroutine(WinDelay());
                }
                else
                {
                    StartCoroutine(FlipBackDelay(i1, i2));
                }
            }
        }

        private IEnumerator MatchFlash(int i1, int i2)
        {
            _cardImgs[i1].color = green;
            _cardImgs[i2].color = green;
            yield return null;
        }

        private IEnumerator FlipBackDelay(int i1, int i2)
        {
            yield return new WaitForSeconds(0.9f);
            _cardImgs[i1].color = cardBg;
            _cardTexts[i1].text = "\u2753";
            _buttons[i1].interactable = true;
            _cardImgs[i2].color = cardBg;
            _cardTexts[i2].text = "\u2753";
            _buttons[i2].interactable = true;
            _flipped.Clear();
            _locked = false;
        }

        private IEnumerator WinDelay()
        {
            yield return new WaitForSeconds(0.5f);
            OnGameWon();
        }

        private void OnGameWon()
        {
            if (!_running) return;
            _running = false;
            string label;
            int mvc;
            if (_moves < 10) { mvc = 200; label = "Eccellente! <" + _moves + " mosse!"; }
            else if (_moves < 15) { mvc = 120; label = "Bravo! <" + _moves + " mosse"; }
            else if (_moves < 20) { mvc = 80; label = "Bene! <" + _moves + " mosse"; }
            else { mvc = 40; label = _moves + " mosse - ci riprovi?"; }
            Finish(1, mvc, 0, label, true, "");
        }
    }
}
