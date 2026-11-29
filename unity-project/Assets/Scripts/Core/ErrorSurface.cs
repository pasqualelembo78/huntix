using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using UnityEngine;
using UnityEngine.Scripting;
using Huntix.Bridge;

namespace Huntix.Core
{
    [Preserve]
    public class ErrorSurface : MonoBehaviour
    {
        static readonly List<string> Log = new List<string>();
        static readonly List<string> Errors = new List<string>();
        static int _repeatCount;
        // Dedupe del forward Android: il logcat/console Unity resta completo,
        // ma un messaggio ripetuto ogni frame non inonda l'AppLog persistente.
        static string _lastSource;
        static float _lastForwardAt = -1000f;
        static int _forwardRepeats;
        const float RepeatWindowS = 2f;
        [System.ThreadStatic] static bool _inLogHandler;
        [System.ThreadStatic] static bool _skipAndroidOnce;
        static volatile bool _quitting;

        /// <summary>
        /// Mette in lista d'attesa un messaggio che NON deve essere rinviato ad
        /// Android: OsmDiag lo invia gia' da solo (UnityBridge.LogToAndroid) e
        /// il re-forward di Application.logMessageReceived produrrebbe DOPPIONI
        /// nel log (una riga con tag "OSM" e una copia col tag derivato dal
        /// prefisso [..] e pedice "[Log]"). La console Unity resta comunque.
        /// </summary>
        public static void SuppressNextAndroid()
        {
            _skipAndroidOnce = true;
        }

        [Preserve]
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        static void Install()
        {
            var go = new GameObject("__ErrorSurface__");
            DontDestroyOnLoad(go);
            go.AddComponent<ErrorSurface>();
        }

        void Awake()
        {
            Application.logMessageReceived += OnLogMessage;
            Application.quitting += () => _quitting = true;
            string header = $"[ErrorSurface] avviato. persistentDataPath={Application.persistentDataPath}";
            Log.Add(header);
            Debug.Log(header);
        }

        void OnDestroy()
        {
            _quitting = true;
            Application.logMessageReceived -= OnLogMessage;
        }

        void OnLogMessage(string condition, string stackTrace, LogType type)
        {
            if (_inLogHandler || _quitting) return;
            _inLogHandler = true;
            // se OsmDiag ha gia' inviato questo messaggio ad Android, non
            // rieseguire il forward: la riga e' gia' nel log con tag proprio.
            // (Un solo messaggio saltato: il flag e' thread-static one-shot.)
            bool skipAndroid = _skipAndroidOnce;
            _skipAndroidOnce = false;
            try
            {
                bool isProblem = type == LogType.Error || type == LogType.Exception || type == LogType.Assert;
                string line = "[" + type + "] " + condition + "\n" + stackTrace;

                Log.Add(line);
                if (Log.Count > 200) Log.RemoveRange(0, Log.Count - 200);
                if (isProblem)
                {
                    // mostra le prime righe di stack: la prima linea (condition)
                    // da sola non basta a localizzare l'origine dell'errore
                    string frames = "";
                    if (!string.IsNullOrEmpty(stackTrace))
                    {
                        var lines = stackTrace.Split('\n');
                        for (int li = 0; li < lines.Length && li < 4; li++)
                            frames += lines[li].TrimEnd() + "\n";
                    }
                    string entry = condition + (frames.Length > 0 ? "\n" + frames : "");

                    // dedupe: lo stesso errore per-frame non deve riempire lo schermo
                    if (Errors.Count == 0 || Errors[Errors.Count - 1] != entry)
                        Errors.Add(entry);
                    else
                        _repeatCount++;
                    if (Errors.Count > 20) Errors.RemoveAt(0);
                }

                string tag = CategoryFrom(condition);
                if (!skipAndroid)
                {
                    string shortMsg = "[" + type + "] " +
                        (condition.Length > 600 ? condition.Substring(0, 600) + "..." : condition);
                    string forward = ForwardText(shortMsg);
                    if (forward != null)
                    {
                        UnityBridge.LogToAndroid(tag, forward);
                        if (isProblem && !string.IsNullOrEmpty(stackTrace))
                        {
                            string frames = "";
                            var sl = stackTrace.Split('\n');
                            for (int li = 0; li < sl.Length && li < 5; li++)
                                frames += sl[li].TrimEnd() + "\n";
                            UnityBridge.LogToAndroid(tag, "STACK: " +
                                (frames.Length > 900 ? frames.Substring(0, 900) + "..." : frames));
                        }
                    }
                }

                try
                {
                    File.AppendAllText(Path.Combine(Application.persistentDataPath, "huntix-log.txt"),
                        System.DateTime.Now.ToString("HH:mm:ss") + " " + line + "\n");
                }
                catch (System.Exception)
                {
                }
            }
            finally
            {
                _inLogHandler = false;
            }
        }

        /// <summary>Categoria dal prefisso tra parentesi quadre: [HOUSE_DIAG]
        /// vince sempre; [Camera][Mode] diventa Camera/Mode.</summary>
        static string CategoryFrom(string condition)
        {
            if (string.IsNullOrEmpty(condition)) return "Unity";
            if (condition.IndexOf("[HOUSE_DIAG]", StringComparison.Ordinal) >= 0)
                return "HOUSE_DIAG";
            if (condition[0] != '[') return "Unity";
            int close = condition.IndexOf(']');
            if (close <= 1) return "Unity";
            string tag = condition.Substring(1, close - 1);
            // Tag annidati: [Camera][Mode] -> Camera/Mode
            while (close + 1 < condition.Length && condition[close + 1] == '[')
            {
                int close2 = condition.IndexOf(']', close + 2);
                if (close2 <= close + 2) break;
                tag += "/" + condition.Substring(close + 2, close2 - close - 2);
                close = close2;
            }
            return tag.Length > 40 ? tag.Substring(0, 40) : tag;
        }

        /// <summary>Dedupe con riepilogo: il primo evento e' sempre scritto;
        /// i successivi identici vengono contati e riassunti al massimo ogni
        /// 2 secondi (anche per errori, cosi' non si perde il conteggio).</summary>
        static string ForwardText(string message)
        {
            float now = Time.realtimeSinceStartup;
            bool same = string.Equals(message, _lastSource, StringComparison.Ordinal);
            if (same)
            {
                _forwardRepeats++;
                if (now - _lastForwardAt < RepeatWindowS) return null;
                // Riepilogo periodico: il contatore resta visibile in AppLog.
                int count = _forwardRepeats + 1;
                _lastForwardAt = now;
                _forwardRepeats = 0;
                return "(ripetuto x" + count + ") " + message;
            }
            _lastSource = message;
            _lastForwardAt = now;
            _forwardRepeats = 0;
            return message;
        }

        void OnGUI()
        {
            if (Errors.Count == 0) return;

            var style = new GUIStyle(UnityEngine.GUI.skin.label)
            {
                alignment = TextAnchor.UpperLeft,
                fontSize = 26,
                wordWrap = true
            };
            style.normal.textColor = Color.red;

            int n = Mathf.Min(4, Errors.Count);
            var sb = new StringBuilder();
            for (int i = Errors.Count - n; i < Errors.Count; i++)
            {
                sb.AppendLine(Errors[i]);
                if (_repeatCount > 0 && i == Errors.Count - 1)
                    sb.AppendLine("(ripetuto x" + (_repeatCount + 1) + ")");
                sb.AppendLine();
            }
            if (sb.Length > 4000)
            {
                sb.Length = 4000;
                sb.AppendLine("...");
            }

            float w = Mathf.Min(Screen.width, 900);
            float h = Mathf.Min(Screen.height, 520);
            Rect box = new Rect((Screen.width - w) / 2f, 40, w, h);
            UnityEngine.GUI.Box(box, GUIContent.none);
            UnityEngine.GUI.Label(new Rect(box.x + 12, box.y + 8, box.width - 24, box.height - 16), sb.ToString(), style);
        }
    }
}
