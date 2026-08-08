using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using System.Collections.Generic;

namespace Huntix.Minigames
{
    /// <summary>
    /// 🧩 2048 Uova (porting C# di Game2048Activity).
    /// Unisci le uova dello stesso livello scorrendo (o con i pulsanti ◀▲▼▶).
    /// Arriva all'Uovo Arcobaleno (2048) per vincere.
    /// </summary>
    public class Game2048Panel : MiniGamePanel
    {
        private static readonly Color[] TIER_COLORS =
        {
            new Color(0.92f, 0.84f, 0.63f), new Color(0.89f, 0.73f, 0.47f), new Color(0.91f, 0.56f, 0.35f),
            new Color(0.95f, 0.69f, 0.47f), new Color(0.96f, 0.58f, 0.39f), new Color(0.81f, 0.37f, 0.66f),
            new Color(0.56f, 0.49f, 0.91f), new Color(0.37f, 0.62f, 0.91f), new Color(0.34f, 0.84f, 0.85f),
            new Color(0.40f, 0.88f, 0.48f), new Color(0.90f, 0.78f, 0.30f), new Color(1.00f, 0.84f, 0.00f)
        };

        private readonly int[] _board = new int[16];
        private int _score;
        private bool _reached2048;
        private Image[] _cellImages;
        private Text[] _cellTexts;

        protected override void BuildGame()
        {
            var col = MakeColumn(_content);

            // Titolo
            MakeText(col, _def.emoji + " " + _def.label, 40, FontStyle.Bold, TextAnchor.MiddleCenter, accent);
            _levelText = MakeText(col, "", 22, FontStyle.Normal, TextAnchor.MiddleCenter, dim);
            _scoreText = MakeText(col, "Punti: 0", 28, FontStyle.Bold, TextAnchor.MiddleCenter, Color.white);

            // Griglia 4x4
            var gridGo = new GameObject("Grid", typeof(RectTransform), typeof(GridLayoutGroup), typeof(Image));
            gridGo.transform.SetParent(col, false);
            var grt = gridGo.GetComponent<RectTransform>();
            grt.sizeDelta = new Vector2(900f, 900f);
            var grid = gridGo.GetComponent<GridLayoutGroup>();
            grid.cellSize = new Vector2(205f, 205f);
            grid.spacing = new Vector2(12f, 12f);
            grid.constraint = GridLayoutGroup.Constraint.FixedColumnCount;
            grid.constraintCount = 4;
            gridGo.GetComponent<Image>().color = new Color(0.10f, 0.09f, 0.19f);

            _cellImages = new Image[16];
            _cellTexts = new Text[16];
            for (int i = 0; i < 16; i++)
            {
                var cell = new GameObject("Cell", typeof(RectTransform), typeof(Image));
                cell.transform.SetParent(gridGo.transform, false);
                var img = cell.GetComponent<Image>();
                img.raycastTarget = false;
                _cellImages[i] = img;

                var lbl = new GameObject("Value", typeof(RectTransform), typeof(Text));
                lbl.transform.SetParent(cell.transform, false);
                var lrt = lbl.GetComponent<RectTransform>();
                lrt.anchorMin = Vector2.zero;
                lrt.anchorMax = Vector2.one;
                lrt.offsetMin = Vector2.zero;
                lrt.offsetMax = Vector2.zero;
                var t = lbl.GetComponent<Text>();
                t.font = DefaultFont();
                t.alignment = TextAnchor.MiddleCenter;
                t.horizontalOverflow = HorizontalWrapMode.Overflow;
                t.verticalOverflow = VerticalWrapMode.Overflow;
                t.raycastTarget = false;
                _cellTexts[i] = t;
            }

            // Swipe sulla griglia + pulsanti direzione.
            var catcher = gridGo.AddComponent<SwipeCatcher>();
            catcher.OnSwipe = dir => { TryMove(dir); };

            var padRow = new GameObject("Pad", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            padRow.transform.SetParent(col, false);
            var prt = padRow.GetComponent<RectTransform>();
            prt.sizeDelta = new Vector2(640f, 110f);
            var hlg = padRow.GetComponent<HorizontalLayoutGroup>();
            hlg.spacing = 10f;
            hlg.childForceExpandWidth = true;
            hlg.childForceExpandHeight = true;

            MakeButton(padRow.transform, "\u25C0", 30, dim, () => TryMove(0));
            MakeButton(padRow.transform, "\u25B2", 30, dim, () => TryMove(2));
            MakeButton(padRow.transform, "\u25BC", 30, dim, () => TryMove(3));
            MakeButton(padRow.transform, "\u25B6", 30, dim, () => TryMove(1));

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
            _score = 0;
            _reached2048 = false;
            _running = true;
            for (int i = 0; i < 16; i++) _board[i] = 0;
            AddRandomTile();
            AddRandomTile();
            RefreshBoard();
            var overlay = _content.Find("Overlay");
            if (overlay != null) Destroy(overlay.gameObject);
            if (_scoreText != null) _scoreText.text = "Punti: 0";
        }

        private void AddRandomTile()
        {
            var empty = new List<int>();
            for (int i = 0; i < 16; i++) if (_board[i] == 0) empty.Add(i);
            if (empty.Count == 0) return;
            _board[empty[Random.Range(0, empty.Count)]] = Random.value < 0.9f ? 2 : 4;
        }

        private static void MergeLeft(int[] line, out int[] result, out int points)
        {
            var nz = new List<int>();
            foreach (int v in line) if (v != 0) nz.Add(v);
            var outList = new List<int>();
            points = 0;
            int i = 0;
            while (i < nz.Count)
            {
                if (i + 1 < nz.Count && nz[i] == nz[i + 1])
                {
                    int v = nz[i] * 2;
                    outList.Add(v);
                    points += v;
                    i += 2;
                }
                else
                {
                    outList.Add(nz[i]);
                    i += 1;
                }
            }
            while (outList.Count < 4) outList.Add(0);
            result = outList.ToArray();
        }

        private bool TryMove(int direction)
        {
            if (!_running) return false;
            int[] before = (int[])_board.Clone();
            for (int r = 0; r < 4; r++)
            {
                for (int c = 0; c < 4; c++)
                {
                    int[] line;
                    if (direction == 0)
                        line = new int[] { _board[r * 4], _board[r * 4 + 1], _board[r * 4 + 2], _board[r * 4 + 3] };
                    else if (direction == 1)
                        line = new int[] { _board[r * 4 + 3], _board[r * 4 + 2], _board[r * 4 + 1], _board[r * 4] };
                    else if (direction == 2)
                        line = new int[] { _board[c], _board[4 + c], _board[8 + c], _board[12 + c] };
                    else
                        line = new int[] { _board[12 + c], _board[8 + c], _board[4 + c], _board[c] };

                    int[] merged;
                    int pts;
                    MergeLeft(line, out merged, out pts);

                    if (direction == 0) for (int k = 0; k < 4; k++) _board[r * 4 + k] = merged[k];
                    else if (direction == 1) for (int k = 0; k < 4; k++) _board[r * 4 + k] = merged[3 - k];
                    else if (direction == 2) for (int k = 0; k < 4; k++) _board[k * 4 + c] = merged[k];
                    else for (int k = 0; k < 4; k++) _board[k * 4 + c] = merged[3 - k];

                    _score += pts;
                }
            }

            if (!BoardEquals(before, _board))
            {
                AddRandomTile();
                if (_scoreText != null) _scoreText.text = "Punti: " + _score;
                for (int i = 0; i < 16; i++) if (_board[i] >= 2048) _reached2048 = true;
                RefreshBoard();
                if (!HasMoves()) EndGame();
                return true;
            }
            RefreshBoard();
            return false;
        }

        private static bool BoardEquals(int[] a, int[] b)
        {
            for (int i = 0; i < 16; i++) if (a[i] != b[i]) return false;
            return true;
        }

        private bool HasMoves()
        {
            for (int r = 0; r < 4; r++)
                for (int c = 0; c < 4; c++)
                {
                    int v = _board[r * 4 + c];
                    if (v == 0) return true;
                    if (c < 3 && _board[r * 4 + c + 1] == v) return true;
                    if (r < 3 && _board[(r + 1) * 4 + c] == v) return true;
                }
            return false;
        }

        private void EndGame()
        {
            if (!_running) return;
            _running = false;
            bool won = _reached2048;
            int maxEgg = 2;
            foreach (int v in _board) if (v > maxEgg) maxEgg = v;
            int mvc = won ? 80 : Mathf.Clamp(maxEgg / 2, 10, 200);
            int xp = won ? 30 : Mathf.Clamp(maxEgg / 4, 3, 80);
            string label = won ? "2048 Uova: Uovo Arcobaleno!" : "2048 Uova: max " + maxEgg;
            Finish(_score, mvc, xp, label, won, won ? "uncommon" : "");
        }

        private static int ValueToTier(int v)
        {
            if (v <= 2) return 0;
            return (int)(Mathf.Log(v, 2f)) - 1;
        }

        private void RefreshBoard()
        {
            for (int i = 0; i < 16; i++)
            {
                int v = _board[i];
                var img = _cellImages[i];
                var txt = _cellTexts[i];
                if (v == 0)
                {
                    img.color = new Color(0.10f, 0.09f, 0.19f);
                    txt.text = "";
                    continue;
                }
                int tier = Mathf.Clamp(ValueToTier(v), 0, TIER_COLORS.Length - 1);
                img.color = TIER_COLORS[tier];
                txt.text = v.ToString();
                txt.fontSize = v >= 1024 ? 52 : v >= 256 ? 62 : 74;
                txt.color = tier <= 1 ? new Color(0.47f, 0.43f, 0.40f) : Color.white;
            }
        }

        /// <summary>Rileva lo swipe sulla griglia (funziona anche su canvas world-space).</summary>
        private class SwipeCatcher : MonoBehaviour, IBeginDragHandler, IEndDragHandler
        {
            public System.Action<int> OnSwipe;
            private Vector2 _start;

            public void OnBeginDrag(PointerEventData e)
            {
                _start = e.position;
            }

            public void OnEndDrag(PointerEventData e)
            {
                Vector2 d = e.position - _start;
                if (Mathf.Abs(d.x) < 30f && Mathf.Abs(d.y) < 30f) return;
                int dir = Mathf.Abs(d.x) > Mathf.Abs(d.y) ? (d.x > 0 ? 1 : 0) : (d.y > 0 ? 3 : 2);
                if (OnSwipe != null) OnSwipe(dir);
            }
        }
    }
}
