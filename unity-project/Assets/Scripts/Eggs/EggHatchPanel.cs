using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using System.Collections;
using Huntix.Bridge;
using Huntix.AR;

namespace Huntix.Eggs
{
    /// <summary>
    /// EggHatchPanel — apertura di un uovo pronto (Fase 4).
    /// - NORMALE: uovo 3D fluttuante davanti alla camera + UI screen-space overlay.
    /// - AR: uovo 3D appoggiato sul piano reale (ARRaycastManager) + UI world-space.
    /// Sequenza (porting di EggOpeningAnimationActivity): pulse → shake → burst →
    /// rivelazione creatura + opzione "Potenzia rarità" (pity system) → Continua.
    /// I dati arrivano già completati da UnityBridge.HatchReadyEgg (borsa + collezione
    /// aggiornate lato Android); qui si gioca solo l'animazione.
    /// </summary>
    public class EggHatchPanel : MonoBehaviour
    {
        public static event System.Action OnAnyClosed;

        public EggHatchDefs.HatchResult Result { get; private set; }

        private static readonly Color _accent = new Color(0.93f, 0.32f, 0.16f);
        private static readonly Color _dim = new Color(0.75f, 0.75f, 0.85f, 1f);
        private static readonly Color _green = new Color(0.15f, 0.85f, 0.45f);

        private bool _isAr;
        private EggHatchDefs.RarityInfo _rarity;
        private GameObject _canvasGo;
        private RectTransform _content;
        private GameObject _eggGo;
        private Transform _eggTf;
        private GameObject _hintGroup;
        private GameObject _revealGroup;
        private int _phase; // 0 pulse, 1 burst, 2 reveal, 3 done
        private bool _tapped;
        private bool _upgraded;

        private Text _titleText;
        private Text _rarityLabelText;
        private Text _hintText;
        private Text _creatureEmojiText;
        private Text _creatureNameText;
        private Text _descText;
        private Text _statsText;
        private Text _moveText;
        private Text _xpText;
        private Text _upgradeStatusText;
        private Button _upgradeButton;
        private Button _continueButton;

        public void Setup(EggHatchDefs.HatchResult data, bool arMode)
        {
            Result = data;
            if (data.rarity != null)
                _rarity = data.rarity;
            else
                _rarity = new EggHatchDefs.RarityInfo
                {
                    id = data.rarityId,
                    name = EggHatchDefs.RarityName(data.rarityId),
                    emoji = EggHatchDefs.RarityEmoji(data.rarityId)
                };
            _isAr = arMode && ARSessionManager.Instance != null;
            EnsureEventSystem();
            CreateEgg();
            CreateCanvas();
            _phase = 0;
            StartCoroutine(PulseLoop());
        }

        private void Update()
        {
            if (_phase != 0 || _tapped || _eggGo == null) return;
            if (Input.touchCount > 0 && Input.GetTouch(0).phase == TouchPhase.Began)
                TryTapEgg(Input.GetTouch(0).position);
            else if (Input.GetMouseButtonDown(0))
                TryTapEgg(Input.mousePosition);
        }

        private void TryTapEgg(Vector2 screenPos)
        {
            var cam = GetCamera();
            if (cam == null) return;
            Ray ray = cam.ScreenPointToRay(screenPos);
            RaycastHit hit;
            if (Physics.Raycast(ray, out hit, 100f) &&
                hit.collider != null && hit.collider.transform.IsChildOf(_eggGo.transform))
            {
                OnHatchTap();
            }
        }

        private void OnHatchTap()
        {
            if (_phase != 0 || _tapped) return;
            _tapped = true;
            StopAllCoroutines();
            StartCoroutine(BurstAndReveal());
        }

        // ─── Uovo 3D (piano reale in AR, fluttuante in NORMALE) ─────────

        private void CreateEgg()
        {
            var cam = GetCamera();
            Vector3 eggPos;
            if (_isAr)
            {
                var ar = ARSessionManager.Instance;
                if (ar != null && ar.IsTracking())
                {
                    var hit = ar.GetLastHitPose();
                    eggPos = hit.position + Vector3.up * 0.10f;
                }
                else if (cam != null)
                {
                    eggPos = cam.transform.position + cam.transform.forward * 1.5f;
                    eggPos.y = cam.transform.position.y;
                }
                else
                {
                    eggPos = new Vector3(0f, 1.7f, 2f);
                }
            }
            else if (cam != null)
            {
                eggPos = cam.transform.position + cam.transform.forward * 1.5f;
                eggPos.y = cam.transform.position.y;
            }
            else
            {
                eggPos = new Vector3(0f, 1.7f, 2f);
            }

            _eggGo = GameObject.CreatePrimitive(PrimitiveType.Sphere);
            _eggGo.name = "HatchEgg";
            _eggTf = _eggGo.transform;
            _eggTf.position = eggPos;
            _eggTf.localScale = new Vector3(0.18f, 0.24f, 0.18f);

            var rnd = _eggGo.GetComponent<Renderer>();
            if (rnd != null)
                rnd.material.color = EggHatchDefs.HexToColor(_rarity.colorHex);

            // Anello glow sotto l'uovo (aura di rarità).
            var ring = GameObject.CreatePrimitive(PrimitiveType.Sphere);
            ring.name = "GlowRing";
            ring.transform.SetParent(_eggTf, false);
            ring.transform.localPosition = new Vector3(0f, -0.13f, 0f);
            ring.transform.localScale = new Vector3(2.2f, 0.18f, 2.2f);
            Object.Destroy(ring.GetComponent<Collider>());
            var rr = ring.GetComponent<Renderer>();
            if (rr != null)
                rr.material.color = EggHatchDefs.HexToColor(_rarity.glowColorHex) * 0.85f;

            var collider = _eggGo.GetComponent<Collider>();
            if (collider != null) collider.enabled = true;
        }

        private IEnumerator PulseLoop()
        {
            while (true)
            {
                float t = 0f;
                while (t < 1f)
                {
                    t += Time.deltaTime / 0.8f;
                    float s = 1f + Mathf.Sin(t * Mathf.PI) * 0.15f;
                    _eggTf.localScale = new Vector3(0.18f * s, 0.24f * s, 0.18f * s);
                    yield return null;
                }
            }
        }

        private IEnumerator BurstAndReveal()
        {
            // Shake.
            float shake = 0f;
            while (shake < 0.6f)
            {
                shake += Time.deltaTime;
                _eggTf.localPosition += new Vector3(Mathf.Sin(shake * 60f) * 0.02f, 0f, 0f);
                yield return null;
            }
            Handheld.Vibrate();

            // Burst.
            float b = 0f;
            while (b < 0.4f)
            {
                b += Time.deltaTime / 0.4f;
                float s = Mathf.Lerp(1f, 2.4f, b);
                _eggTf.localScale = new Vector3(0.18f * s, 0.24f * s, 0.18f * s);
                yield return null;
            }
            if (_eggGo != null) Object.Destroy(_eggGo);

            _phase = 2;
            _hintGroup.SetActive(false);
            _revealGroup.SetActive(true);
            Handheld.Vibrate();
            StartCoroutine(PunchIn(_revealGroup.transform));
            LoadUpgradeInfo();
        }

        private IEnumerator PunchIn(Transform target)
        {
            target.localScale = Vector3.one * 0.6f;
            float t = 0f;
            while (t < 0.3f)
            {
                t += Time.deltaTime / 0.3f;
                target.localScale = Vector3.one * Mathf.Lerp(0.6f, 1f, t);
                yield return null;
            }
            target.localScale = Vector3.one;
        }

        // ─── Canvas (screen-space in NORMALE, world-space in AR) ──────

        private void CreateCanvas()
        {
            var canvasGo = new GameObject("HatchCanvas", typeof(Canvas), typeof(CanvasScaler), typeof(GraphicRaycaster));
            canvasGo.transform.SetParent(transform, false);
            var canvas = canvasGo.GetComponent<Canvas>();
            var scaler = canvasGo.GetComponent<CanvasScaler>();
            scaler.uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
            scaler.referenceResolution = new Vector2(1080, 1920);

            var cam = GetCamera();
            if (_isAr && cam != null)
            {
                canvas.renderMode = RenderMode.WorldSpace;
                canvas.worldCamera = cam;
                var rt = canvasGo.GetComponent<RectTransform>();
                rt.sizeDelta = new Vector2(1080, 1920);
                canvasGo.transform.localScale = new Vector3(0.0006f, 0.0006f, 1f);
                Vector3 pos = cam.transform.position + cam.transform.forward * 1.15f;
                canvasGo.transform.position = pos;
                canvasGo.transform.rotation = Quaternion.LookRotation(cam.transform.position - pos);
            }
            else
            {
                canvas.renderMode = RenderMode.ScreenSpaceOverlay;
            }
            _canvasGo = canvasGo;

            var content = new GameObject("Content", typeof(RectTransform));
            content.transform.SetParent(canvasGo.transform, false);
            _content = content.GetComponent<RectTransform>();
            _content.anchorMin = Vector2.zero;
            _content.anchorMax = Vector2.one;
            _content.offsetMin = Vector2.zero;
            _content.offsetMax = Vector2.zero;

            BuildHint();
            BuildReveal();
        }

        private void BuildHint()
        {
            _hintGroup = new GameObject("Hint", typeof(RectTransform));
            var hrt = _hintGroup.GetComponent<RectTransform>();
            hrt.SetParent(_content, false);
            hrt.anchorMin = Vector2.zero;
            hrt.anchorMax = Vector2.one;
            hrt.offsetMin = Vector2.zero;
            hrt.offsetMax = Vector2.zero;

            var t = hrt;
            _titleText = MakeText(t, _rarity.emoji + "  Uovo Misterioso", 42, FontStyle.Bold, TextAnchor.MiddleCenter, new Vector2(0f, 820f));
            MakeText(t, _rarity.emoji, 110, FontStyle.Normal, TextAnchor.MiddleCenter, new Vector2(0f, 470f));
            _rarityLabelText = MakeText(t, _rarity.name, 26, FontStyle.Bold, TextAnchor.MiddleCenter, new Vector2(0f, 300f));
            if (_rarityLabelText != null) _rarityLabelText.color = EggHatchDefs.HexToColor(_rarity.colorHex);
            _hintText = MakeText(t, "\uD83D\uDC45 Tocca per aprire", 26, FontStyle.Normal, TextAnchor.MiddleCenter, _dim, new Vector2(0f, -440f));

            MakeButton(t, "\uD83D\uDC45  Tocca per aprire", 30, _accent, new Vector2(0f, -560f), new Vector2(720f, 110f), OnHatchTap);
        }

        private void BuildReveal()
        {
            _revealGroup = new GameObject("Reveal", typeof(RectTransform));
            var rrt = _revealGroup.GetComponent<RectTransform>();
            rrt.SetParent(_content, false);
            rrt.anchorMin = Vector2.zero;
            rrt.anchorMax = Vector2.one;
            rrt.offsetMin = Vector2.zero;
            rrt.offsetMax = Vector2.zero;
            _revealGroup.SetActive(false);

            var t = rrt;
            _titleText = MakeText(t, "\uD83C\uDF89 Creatura Schiusa!", 40, FontStyle.Bold, TextAnchor.MiddleCenter, new Vector2(0f, 820f));
            _creatureEmojiText = MakeText(t, Result.creatureEmoji, 130, FontStyle.Normal, TextAnchor.MiddleCenter, new Vector2(0f, 470f));
            _creatureNameText = MakeText(t, Result.creatureName, 42, FontStyle.Bold, TextAnchor.MiddleCenter, new Vector2(0f, 290f));
            _rarityLabelText = MakeText(t, _rarity.emoji + " " + _rarity.name, 24, FontStyle.Bold, TextAnchor.MiddleCenter, new Vector2(0f, 210f));
            if (_rarityLabelText != null) _rarityLabelText.color = EggHatchDefs.HexToColor(_rarity.colorHex);
            _descText = MakeText(t, Result.description, 24, FontStyle.Normal, TextAnchor.MiddleCenter, _dim, new Vector2(0f, 50f));
            _statsText = MakeText(t, "\u2764\uFE0F " + Result.baseHp + "   \u2694\uFE0F " + Result.baseAttack + "   \uD83D\uDEE1\uFE0F " + Result.baseDefense + "   \u26A1 " + Result.baseSpeed, 26, FontStyle.Bold, TextAnchor.MiddleCenter, new Vector2(0f, -120f));
            _moveText = MakeText(t, Result.specialMoveEmoji + " " + Result.specialMoveName + " (" + Result.specialMoveDamage + ")", 26, FontStyle.Bold, TextAnchor.MiddleCenter, _accent, new Vector2(0f, -210f));
            _xpText = MakeText(t, "+" + Result.xpReward + " XP", 26, FontStyle.Bold, TextAnchor.MiddleCenter, _green, new Vector2(0f, -300f));

            _upgradeButton = MakeButton(t, "\u26A1 Potenzia rarità", 26, new Color(0.30f, 0.45f, 0.9f), new Vector2(0f, -620f), new Vector2(700f, 100f), OnUpgradeClick);
            _upgradeStatusText = MakeText(t, "", 22, FontStyle.Normal, TextAnchor.MiddleCenter, _dim, new Vector2(0f, -740f));
            _continueButton = MakeButton(t, "\uD83D\uDEAA  Continua", 28, _green, new Vector2(0f, -860f), new Vector2(700f, 100f), Close);
        }

        // ─── Upgrade rarità (pity system) ─────────────────────────────

        private void LoadUpgradeInfo()
        {
            string json = UnityBridge.GetHatchUpgradeInfo(_rarity.id);
            EggHatchDefs.UpgradeInfo info = null;
            if (!string.IsNullOrEmpty(json) && json != "{}")
            {
                try { info = JsonUtility.FromJson<EggHatchDefs.UpgradeInfo>(json); }
                catch { }
            }
            if (info == null || string.IsNullOrEmpty(info.nextRarityId) || _upgradeButton == null)
            {
                if (_upgradeButton != null) _upgradeButton.gameObject.SetActive(false);
                if (_upgradeStatusText != null)
                    _upgradeStatusText.text = "\u2139\uFE0F Rarità massima: " + _rarity.name + ".";
                return;
            }
            if (_upgradeButton != null)
            {
                var lbl = _upgradeButton.GetComponentInChildren<Text>();
                string pityNote = info.pity > 0 ? " (pity +" + (info.pity * 2) + "%)" : "";
                if (lbl != null) lbl.text = "\u26A1 POTENZIA \u2192 " + info.nextRarity.emoji + " " + info.nextRarity.name + " (" + info.chanceText + ")" + pityNote;
            }
        }

        private void OnUpgradeClick()
        {
            if (_upgraded) return;
            _upgraded = true;
            string json = UnityBridge.UpgradeHatchRarity(_rarity.id);
            EggHatchDefs.UpgradeResult result = null;
            if (!string.IsNullOrEmpty(json) && json != "{}")
            {
                try { result = JsonUtility.FromJson<EggHatchDefs.UpgradeResult>(json); }
                catch { }
            }
            if (result == null)
            {
                if (_upgradeStatusText != null) _upgradeStatusText.text = "Nessuna rarità superiore.";
                return;
            }
            if (result.success && result.newRarity != null)
            {
                _rarity = result.newRarity;
                if (_upgradeButton != null) _upgradeButton.interactable = false;
                if (_creatureEmojiText != null) _creatureEmojiText.text = _rarity.emoji;
                if (_rarityLabelText != null)
                {
                    _rarityLabelText.text = _rarity.emoji + " " + _rarity.name + " \u2728 UPGRADE!";
                    _rarityLabelText.color = EggHatchDefs.HexToColor(_rarity.colorHex);
                }
                if (_titleText != null) _titleText.text = "\uD83C\uDF89 Potenziato!";
                if (_upgradeStatusText != null)
                    _upgradeStatusText.text = "🎉 Rarità potenziata a " + _rarity.name + "!";
                if (_upgradeButton != null) _upgradeButton.gameObject.SetActive(false);
                Handheld.Vibrate();
                StartCoroutine(PunchIn(_revealGroup.transform));
            }
            else
            {
                if (_upgradeButton != null) _upgradeButton.interactable = false;
                if (_upgradeStatusText != null)
                    _upgradeStatusText.text = "\u274C Fallito... pity +2% (tot: " + Mathf.RoundToInt(result.chanceUsed * 100f) + "%)";
            }
        }

        // ─── Chiusura ─────────────────────────────────────────────────

        private void Close()
        {
            _phase = 3;
            if (OnAnyClosed != null) OnAnyClosed();
            Destroy(gameObject);
        }

        // ─── Helper UI ────────────────────────────────────────────────

        private Text MakeText(Transform parent, string text, int size, FontStyle style, TextAnchor anchor, Vector2 pos)
        {
            return MakeText(parent, text, size, style, anchor, Color.white, pos);
        }

        private Text MakeText(Transform parent, string text, int size, FontStyle style, TextAnchor anchor, Color color, Vector2 pos)
        {
            var go = new GameObject("Text", typeof(RectTransform), typeof(Text));
            go.transform.SetParent(parent, false);
            var rect = go.GetComponent<RectTransform>();
            rect.anchorMin = rect.anchorMax = new Vector2(0.5f, 0.5f);
            rect.sizeDelta = new Vector2(900f, size * 2f);
            rect.anchoredPosition = pos;
            var t = go.GetComponent<Text>();
            t.text = text;
            t.fontSize = size;
            t.fontStyle = style;
            t.alignment = anchor;
            t.color = color;
            t.font = DefaultFont();
            t.horizontalOverflow = HorizontalWrapMode.Wrap;
            t.verticalOverflow = VerticalWrapMode.Overflow;
            return t;
        }

        private Button MakeButton(Transform parent, string text, int size, Color color, Vector2 pos, Vector2 sizeDelta, UnityEngine.Events.UnityAction onClick)
        {
            var go = new GameObject("Button", typeof(RectTransform), typeof(Image), typeof(Button));
            go.transform.SetParent(parent, false);
            var rect = go.GetComponent<RectTransform>();
            rect.anchorMin = rect.anchorMax = new Vector2(0.5f, 0.5f);
            rect.sizeDelta = sizeDelta;
            rect.anchoredPosition = pos;
            go.GetComponent<Image>().color = color;
            var btn = go.GetComponent<Button>();
            var colors = btn.colors;
            colors.normalColor = Color.white;
            colors.highlightedColor = new Color(0.8f, 0.8f, 0.8f);
            btn.colors = colors;

            var lbl = new GameObject("Label", typeof(RectTransform), typeof(Text));
            lbl.transform.SetParent(go.transform, false);
            var lrt = lbl.GetComponent<RectTransform>();
            lrt.anchorMin = Vector2.zero;
            lrt.anchorMax = Vector2.one;
            lrt.offsetMin = Vector2.zero;
            lrt.offsetMax = Vector2.zero;
            var t = lbl.GetComponent<Text>();
            t.text = text;
            t.fontSize = size;
            t.fontStyle = FontStyle.Bold;
            t.alignment = TextAnchor.MiddleCenter;
            t.color = Color.white;
            t.font = DefaultFont();

            btn.onClick.AddListener(onClick);
            return btn;
        }

        private Camera GetCamera()
        {
            if (Camera.main != null) return Camera.main;
            var cam = Object.FindObjectOfType<Camera>();
            if (cam != null) return cam;
            var ar = ARSessionManager.Instance;
            if (ar != null)
            {
                Pose p;
                if (ar.TryGetCameraPose(out p)) return null;
            }
            var go = new GameObject("HatchCamera");
            var c = go.AddComponent<Camera>();
            c.clearFlags = CameraClearFlags.SolidColor;
            c.backgroundColor = new Color(0.05f, 0.04f, 0.13f);
            go.transform.position = new Vector3(0f, 1.6f, -4f);
            return c;
        }

        private static Font DefaultFont()
        {
            return Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");
        }

        public static void EnsureEventSystem()
        {
            if (EventSystem.current != null) return;
            new GameObject("EventSystem", typeof(EventSystem), typeof(StandaloneInputModule));
        }
    }
}
