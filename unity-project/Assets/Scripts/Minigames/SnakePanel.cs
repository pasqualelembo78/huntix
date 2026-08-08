using UnityEngine;
using UnityEngine.UI;
using System.Collections.Generic;

namespace Huntix.Minigames
{
    /// <summary>
    /// 🐍 Snake (porting C# di SnakeActivity).
    /// Il serpente cresce mangiando uova; non scontrarti con te stesso.
    /// Board renderizzata su Texture2D (RawImage) per variante NORMALE e AR.
    /// </summary>
    public class SnakePanel : MiniGamePanel
    {
        private const int COLS = 22;
        private const int ROWS = 26;

        private readonly List<Vector2Int> _snake = new List<Vector2Int>();
        private Vector2Int _food;
        private int _dirX = 1;
        private int _dirY = 0;
        private int _nextDirX = 1;
        private int _nextDirY = 0;
        private int _score;

        private Texture2D _tex;
        private RawImage _boardImage;
        private float _accumulator;
        private float _tickSeconds = 0.12f;

        protected override void BuildGame()
        {
            var col = MakeColumn(_content);

            MakeText(col, _def.emoji + " " + _def.label, 40, FontStyle.Bold, TextAnchor.MiddleCenter, accent);
            _levelText = MakeText(col, "", 22, FontStyle.Normal, TextAnchor.MiddleCenter, dim);
            _scoreText = MakeText(col, "Punti: 0", 28, FontStyle.Bold, TextAnchor.MiddleCenter, Color.white);

            var state = GetState();
            float difficulty = state != null ? state.difficulty : 0f;
            _tickSeconds = Mathf.Max(0.04f, (120f - 40f * difficulty) / 1000f);

            _tex = new Texture2D(COLS, ROWS);
            _tex.filterMode = FilterMode.Point;
            _tex.wrapMode = TextureWrapMode.Clamp;

            var imgGo = new GameObject("Board", typeof(RectTransform), typeof(RawImage));
            imgGo.transform.SetParent(col, false);
            var irt = imgGo.GetComponent<RectTransform>();
            irt.sizeDelta = new Vector2(760f, 898f);
            _boardImage = imgGo.GetComponent<RawImage>();
            _boardImage.texture = _tex;
            _boardImage.color = Color.white;

            var pad = new GameObject("Pad", typeof(RectTransform), typeof(HorizontalLayoutGroup));
            pad.transform.SetParent(col, false);
            var prt = pad.GetComponent<RectTransform>();
            prt.sizeDelta = new Vector2(640f, 110f);
            pad.GetComponent<HorizontalLayoutGroup>().spacing = 10f;

            MakeButton(pad.transform, "\u25C0", 30, dim, () => SetDir(-1, 0));
            MakeButton(pad.transform, "\u25B2", 30, dim, () => SetDir(0, 1));
            MakeButton(pad.transform, "\u25BC", 30, dim, () => SetDir(0, -1));
            MakeButton(pad.transform, "\u25B6", 30, dim, () => SetDir(1, 0));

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
            _snake.Clear();
            _snake.Add(new Vector2Int(6, ROWS / 2));
            _snake.Add(new Vector2Int(5, ROWS / 2));
            _snake.Add(new Vector2Int(4, ROWS / 2));
            _dirX = 1; _dirY = 0;
            _nextDirX = 1; _nextDirY = 0;
            _score = 0;
            _running = true;
            _accumulator = 0f;
            if (_scoreText != null) _scoreText.text = "Punti: 0";
            PlaceFood();
            RenderBoard();
            var overlay = _content.Find("Overlay");
            if (overlay != null) Destroy(overlay.gameObject);
        }

        private void SetDir(int x, int y)
        {
            if (_dirX != -x || _dirY != -y)
            {
                _nextDirX = x;
                _nextDirY = y;
            }
        }

        private void Update()
        {
            if (!_running) return;
            if (Input.GetKeyDown(KeyCode.LeftArrow)) SetDir(-1, 0);
            if (Input.GetKeyDown(KeyCode.RightArrow)) SetDir(1, 0);
            if (Input.GetKeyDown(KeyCode.UpArrow)) SetDir(0, 1);
            if (Input.GetKeyDown(KeyCode.DownArrow)) SetDir(0, -1);

            _accumulator += Time.unscaledDeltaTime;
            if (_accumulator >= _tickSeconds)
            {
                _accumulator = 0f;
                Step();
            }
        }

        private void PlaceFood()
        {
            var free = new List<Vector2Int>();
            for (int x = 0; x < COLS; x++)
                for (int y = 0; y < ROWS; y++)
                {
                    var p = new Vector2Int(x, y);
                    if (!_snake.Contains(p)) free.Add(p);
                }
            _food = free.Count == 0 ? Vector2Int.zero : free[Random.Range(0, free.Count)];
        }

        private void Step()
        {
            _dirX = _nextDirX;
            _dirY = _nextDirY;
            var head = _snake[0];
            int nx = Mathf.FloorToInt(Mathf.Repeat(head.x + _dirX, COLS));
            int ny = Mathf.FloorToInt(Mathf.Repeat(head.y + _dirY, ROWS));
            var newHead = new Vector2Int(nx, ny);
            if (_snake.Contains(newHead))
            {
                EndGame();
                return;
            }
            _snake.Insert(0, newHead);
            if (newHead == _food)
            {
                _score += 10;
                if (_scoreText != null) _scoreText.text = "Punti: " + _score;
                PlaceFood();
            }
            else
            {
                _snake.RemoveAt(_snake.Count - 1);
            }
            RenderBoard();
        }

        private void RenderBoard()
        {
            var dark = new Color(0.05f, 0.04f, 0.13f);
            var grid = new Color(0.10f, 0.08f, 0.20f);
            for (int x = 0; x < COLS; x++)
                for (int y = 0; y < ROWS; y++)
                    _tex.SetPixel(x, y, dark);

            for (int x = 0; x < COLS; x++)
                for (int y = 0; y < ROWS; y++)
                    if ((x % 2 == 0) == (y % 2 == 0)) _tex.SetPixel(x, y, grid);

            foreach (var p in _snake)
            {
                bool head = _snake.IndexOf(p) == 0;
                _tex.SetPixel(p.x, p.y, head ? new Color(0.0f, 1.0f, 0.53f) : new Color(0.0f, 0.78f, 0.42f));
            }
            _tex.SetPixel(_food.x, _food.y, new Color(1.0f, 0.85f, 0.35f));

            _tex.Apply();
        }

        private void EndGame()
        {
            if (!_running) return;
            _running = false;
            int mvc = Mathf.Max(_score / 2, 8);
            int xp = Mathf.Max(_score / 4, 2);
            Finish(_score, mvc, xp, "Snake: " + _score + " punti", _score >= 30, "");
        }
    }
}
