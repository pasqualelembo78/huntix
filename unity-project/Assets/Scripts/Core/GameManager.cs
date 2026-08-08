using UnityEngine;
using UnityEngine.SceneManagement;
using System;
using Huntix.Bridge;
using Huntix.Outdoor;
using Huntix.Weather;
using Huntix.UI;

namespace Huntix.Core
{
    public class GameManager : MonoBehaviour
    {
        public static GameManager Instance { get; private set; }

        public string CurrentMode { get; private set; }
        public bool IsInUnity { get; private set; }

        /// <summary>True se la sezione corrente è in modalità AR (GameModeManager).</summary>
        public bool IsARMode
        {
            get { return GameModeManager.ARMode; }
        }

        private void Awake()
        {
            if (Instance != null && Instance != this)
            {
                Destroy(gameObject);
                return;
            }
            Instance = this;
            DontDestroyOnLoad(gameObject);
            IsInUnity = true;

            // Modalità AR/NORMALE (AR-first): creato per primo così tutti i moduli
            // possono leggere GameModeManager.ARMode già all'avvio.
            if (GameModeManager.Instance == null)
            {
                var go = new GameObject("GameModeManager");
                go.AddComponent<GameModeManager>();
            }
        }

        private void Start()
        {
            UnityBridge.Init();
            BootstrapExplore();
            // Inizializza il GameModeManager (AR/NORMALE) se necessario.
            if (GameModeManager.Instance == null)
            {
                var gmGo = new GameObject("GameModeManager");
                gmGo.AddComponent<GameModeManager>();
            }
            // Inizializza il LiveEventManager per eventi live con sky overlay.
            if (Huntix.Core.LiveEventManager.Instance == null)
            {
                var lemGo = new GameObject("LiveEventManager");
                lemGo.AddComponent<Huntix.Core.LiveEventManager>();
            }
            // Inizializza il WeatherSystem per meteo + giorno/notte overlay.
            if (Huntix.Weather.WeatherSystem.Instance == null)
            {
                var wsGo = new GameObject("WeatherSystem");
                wsGo.AddComponent<Huntix.Weather.WeatherSystem>();
            }
            // Inizializza l'ARSessionManager se in modalità AR.
            if (GameModeManager.ARMode)
            {
                if (Huntix.AR.ARSessionManager.Instance == null)
                {
                    var arGo = new GameObject("ARSessionManager");
                    arGo.AddComponent<Huntix.AR.ARSessionManager>();
                }
            }
            // Inizializza l'EggInventoryManager per inventario + squadra + termoculle.
            if (Huntix.Inventory.EggInventoryManager.Instance == null)
            {
                var eimGo = new GameObject("EggInventoryManager");
                eimGo.AddComponent<Huntix.Inventory.EggInventoryManager>();
            }
            // Inizializza il RaidManager per raid sui POI.
            if (RaidManager.Instance == null)
            {
                var raidGo = new GameObject("RaidManager");
                raidGo.AddComponent<RaidManager>();
            }
            // Inizializza il SkyOverlay per eventi live + meteo/giorno-notte.
            if (Huntix.Outdoor.SkyOverlay.Instance == null)
            {
                var skyGo = new GameObject("SkyOverlay");
                skyGo.AddComponent<Huntix.Outdoor.SkyOverlay>();
            }
            // Se l'Activity Unity è stata lanciata con una modalità (es. Esplora),
            // carica subito la scena giusta (Esplora con personaggio + POI).
            string mode = UnityBridge.GetMode();
            // Inizializza il modulo Indoor (nascondi-e-cerca, Fase 2) se la modalità è indoor.
            if (mode == "indoor")
            {
                if (Huntix.Indoor.IndoorGameManager.Instance == null)
                {
                    var igGo = new GameObject("IndoorGameManager");
                    igGo.AddComponent<Huntix.Indoor.IndoorGameManager>();
                }
            }
            // Inizializza l'hub dei mini-giochi (Fase 3) se la modalità è minigames.
            if (mode == "minigames")
            {
                if (Huntix.Minigames.MinigamesHubManager.Instance == null)
                {
                    var mgGo = new GameObject("MinigamesHubManager");
                    mgGo.AddComponent<Huntix.Minigames.MinigamesHubManager>();
                }
            }
            // Inizializza l'hub delle uova (termoculle + schiusa, Fase 4) se la modalità è uova.
            if (mode == "uova")
            {
                if (Huntix.Eggs.EggHubManager.Instance == null)
                {
                    var eggGo = new GameObject("EggHubManager");
                    eggGo.AddComponent<Huntix.Eggs.EggHubManager>();
                }
            }
            // Inizializza l'hub gestionale (profilo/impostazioni/codex/streak/missioni/
            // borsa/altro, Fase 5) se la modalità è una delle sezioni gestionali.
            if (mode == "profilo" || mode == "impostazioni" || mode == "codex" ||
                mode == "streak" || mode == "missioni" || mode == "borsa" ||
                mode == "altro")
            {
                if (Huntix.Settings.SettingsHubManager.Instance == null)
                {
                    var hubGo = new GameObject("SettingsHubManager");
                    hubGo.AddComponent<Huntix.Settings.SettingsHubManager>();
                }
            }
            if (!string.IsNullOrEmpty(mode))
            {
                LoadSceneForMode(mode);
            }
        }

        private void LoadSceneForMode(string mode)
        {
            CurrentMode = mode;
            Debug.Log($"[GameManager] Mode set to: {mode}");
            string scene = mode switch
            {
                "outdoor" or "esplora" or "reallife" => "Esplora",
                "indoor" => "Indoor",
                // Scene placeholder in attesa del porting delle sezioni:
                "minigames" or "uova" or "raid" or "chat" or "social"
                    or "profilo" or "negozio" or "squadra" or "classifica"
                    or "impostazioni" or "codex" or "streak" or "missioni"
                    or "borsa" or "altro" => "Menu",
                _ => null
            };
            if (scene != null && SceneManager.GetActiveScene().name != scene)
                SceneManager.LoadScene(scene);

            if (mode == "outdoor" || mode == "esplora" || mode == "reallife")
                BootstrapEsplora();
        }

        // Crea il gameplay Esplora (uova/palestre + HUD + joystick) se assente.
        private void BootstrapEsplora()
        {
            if (EsploraGameplayManager.Instance == null)
            {
                var go = new GameObject("EsploraGameplayManager");
                go.AddComponent<EsploraGameplayManager>();
            }
        }

        // Crea il modulo Esplora (marker POI AR) e la sua UI se assenti in scena.
        private void BootstrapExplore()
        {
            if (ExploreManager.Instance == null)
            {
                var go = new GameObject("ExploreManager");
                go.AddComponent<ExploreManager>();
            }
            if (ExploreUIController.Instance == null)
            {
                var go = new GameObject("ExploreUIController");
                go.AddComponent<ExploreUIController>();
            }
        }

        public void SetMode(string mode)
        {
            CurrentMode = mode;
            Debug.Log($"[GameManager] Mode set to: {mode}");
        }

        public void ReturnToAndroid()
        {
            Debug.Log("[GameManager] Returning to Android native UI");
            UnityBridge.QuitToAndroid();
        }

        public void LoadScene(string sceneName)
        {
            SceneManager.LoadScene(sceneName);
        }

        public string CurrentParams { get; private set; } = "";

        public void OnEvent(string eventName, string jsonData)
        {
            Debug.Log($"[GameManager] Event received: {eventName} - {jsonData}");

            // BridgeActivity invia {"action":"setMode","mode":"..."} / {"action":"setParams","params":"..."}
            if (!string.IsNullOrEmpty(eventName) && eventName.Contains("\"setMode\"", StringComparison.Ordinal))
            {
                HandleSetMode(eventName);
                return;
            }
            if (!string.IsNullOrEmpty(eventName) && eventName.Contains("\"setParams\"", StringComparison.Ordinal))
            {
                HandleSetParams(eventName);
                return;
            }

            // Formato legacy messenger (EggHuntApplication): "Evento|{json}"
            if (!string.IsNullOrEmpty(eventName) && eventName.IndexOf('|') > 0)
            {
                int idx = eventName.IndexOf('|');
                HandleGameEvent(eventName.Substring(0, idx), eventName.Substring(idx + 1));
                return;
            }

            switch (eventName)
            {
                case "EggCaptured":
                    HandleEggCaptured(jsonData);
                    break;
                case "MVCUpdated":
                    HandleMVCUpdated(jsonData);
                    break;
                case "ReturnToMenu":
                    ReturnToAndroid();
                    break;
                default:
                    HandleGameEvent(eventName, jsonData);
                    break;
            }
        }

        private void HandleSetMode(string json)
        {
            try
            {
                var match = System.Text.RegularExpressions.Regex.Match(json, "\"mode\"\\s*:\\s*\"([^\"]+)\"");
                if (match.Success)
                    LoadSceneForMode(match.Groups[1].Value);
            }
            catch (System.Exception e)
            {
                Debug.LogWarning($"[GameManager] HandleSetMode: {e.Message}");
            }
        }

        private void HandleSetParams(string json)
        {
            try
            {
                var match = System.Text.RegularExpressions.Regex.Match(json, "\"params\"\\s*:\\s*\"([^\"]*)\"");
                if (match.Success)
                    CurrentParams = match.Groups[1].Value;
            }
            catch (System.Exception e)
            {
                Debug.LogWarning($"[GameManager] HandleSetParams: {e.Message}");
            }
        }

        private void HandleGameEvent(string ev, string data)
        {
            switch (ev)
            {
                case "CatchResult":
                case "EggOpened":
                case "EggCaptured":
                case "TaskRewardClaimed":
                case "EventRewardClaimed":
                case "WeatherChanged":
                case "RaidStarted":
                case "RaidEnded":
                case "LiveEventStarted":
                case "LiveEventEnded":
                case "QuestUpdated":
                case "IndoorNPCNearby":
                case "IndoorNPCDialogue":
                case "IndoorNPCFar":
                    Debug.Log($"[GameManager] Game event {ev}: {data}");
                    if (ev == "WeatherChanged" && SkyOverlay.Instance != null)
                    {
                        // WeatherSystem handles weather state changes.
                        ApplyWeatherEvent(data);
                    }
                    if ((ev == "LiveEventStarted" || ev == "LiveEventEnded") && SkyOverlay.Instance != null)
                    {
                        ApplyEventOverlay(ev, data);
                    }
                    break;
                default:
                    Debug.Log($"[GameManager] Event not handled: {ev}");
                    break;
            }
        }

        private void HandleEggCaptured(string jsonData)
        {
            Debug.Log($"[GameManager] Egg captured: {jsonData}");
        }

        private void ApplyWeatherEvent(string jsonData)
        {
            try
            {
                var m = System.Text.RegularExpressions.Regex.Match(jsonData, @"""weather""\s*:\s*""([^""]+)""");
                if (m.Success)
                {
                    string weather = m.Groups[1].Value;
                    if (WeatherSystem.Instance != null)
                    {
                        WeatherType wt = WeatherType.CLEAR;
                        if (System.Enum.TryParse(weather, out WeatherType parsed)) wt = parsed;
                        WeatherSystem.Instance.SetWeatherFromEvent(wt);
                    }
                }
            }
            catch (System.Exception e)
            {
                Debug.LogWarning($"[GameManager] ApplyWeatherEvent: {e.Message}");
            }
        }

        private void ApplyEventOverlay(string ev, string jsonData)
        {
            if (SkyOverlay.Instance == null) return;
            bool active = ev == "LiveEventStarted";
            if (!active)
            {
                SkyOverlay.Instance.EndEventOverlay();
                return;
            }
            try
            {
                var titleM = System.Text.RegularExpressions.Regex.Match(jsonData, @"""title""\s*:\s*""([^""]*)""");
                var emojiM = System.Text.RegularExpressions.Regex.Match(jsonData, @"""emoji""\s*:\s*""([^""]*)""");
                var colorM = System.Text.RegularExpressions.Regex.Match(jsonData, @"""colorHex""\s*:\s*""([^""]*)""");
                var durationM = System.Text.RegularExpressions.Regex.Match(jsonData, @"""duration""\s*:\s*([0-9.]+)");
                string title = titleM.Success ? titleM.Groups[1].Value : "Evento Live";
                string emoji = emojiM.Success ? emojiM.Groups[1].Value : "⚔️";
                Color color = colorM.Success ? HexToColor(colorM.Groups[1].Value) : new Color(0.2f, 0.1f, 0.5f, 0.8f);
                float duration = durationM.Success ? float.Parse(durationM.Groups[1].Value) : 3600f;
                SkyOverlay.Instance.StartEventOverlay(title, emoji, color, duration);
            }
            catch (System.Exception e)
            {
                Debug.LogWarning($"[GameManager] ApplyEventOverlay: {e.Message}");
            }
        }

        private static Color HexToColor(string hex)
        {
            if (hex.StartsWith("#")) hex = hex.Substring(1);
            if (hex.Length == 6)
            {
                byte r = byte.Parse(hex.Substring(0, 2), System.Globalization.NumberStyles.HexNumber);
                byte g = byte.Parse(hex.Substring(2, 2), System.Globalization.NumberStyles.HexNumber);
                byte b = byte.Parse(hex.Substring(4, 2), System.Globalization.NumberStyles.HexNumber);
                return new Color32(r, g, b, 204);
            }
            return new Color(0.2f, 0.1f, 0.5f, 0.8f);
        }

        private void HandleMVCUpdated(string jsonData)
        {
            Debug.Log($"[GameManager] MVC updated: {jsonData}");
        }

        // ── Esplora: ricezione POI da Android (Overpass) ─────────────
        public void OnPoisReceived(string jsonData)
        {
            Debug.Log($"[GameManager] PoisReceived: {jsonData}");
            var em = ExploreManager.Instance;
            if (em != null) em.OnPoisReceived(jsonData);
        }

        public void OnPoisFailed(string message)
        {
            Debug.LogWarning($"[GameManager] Pois fetch failed: {message}");
        }

        public void RequestPois(double lat, double lng, int radiusMeters)
        {
            Debug.Log($"[GameManager] RequestPois({lat},{lng},{radiusMeters}m)");
            UnityBridge.RequestPoisNearby(lat, lng, radiusMeters);
        }
    }
}