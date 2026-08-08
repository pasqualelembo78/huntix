using UnityEngine;
using System.Collections;
using System.Collections.Generic;

namespace Huntix.Bridge
{
    public static class UnityBridge
    {
        private const string BridgeClass = "com.intelligame.huntix.bridge.Bridge";

        // Tutti i comandi passano dai metodi @JvmStatic dell'object Kotlin Bridge:
        // nessun getBridge() su istanza (il metodo non esiste in BridgeActivity).

        public static void Init()
        {
            // Non necessario: i metodi sono statici lato Android.
        }

        // Modalità con cui è stata lanciata l'Activity Unity (extra "unity_mode"
        // di BridgeActivity: esplora/outdoor/indoor/reallife/minigames/uova/raid/
        // chat/social/profilo/negozio/squadra/classifica/impostazioni/codex/missioni/altro).
        // Vuota se assente.
        public static string GetMode()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            try
            {
                using (var unityPlayer = new AndroidJavaClass("com.unity3d.player.UnityPlayer"))
                using (var activity = unityPlayer.GetStatic<AndroidJavaObject>("currentActivity"))
                using (var intent = activity.Call<AndroidJavaObject>("getIntent"))
                {
                    return intent.Call<string>("getStringExtra", "unity_mode") ?? "";
                }
            }
            catch (System.Exception e)
            {
                Debug.LogWarning("[UnityBridge] GetMode: " + e.Message);
            }
            #endif
            return "";
        }

        public static string GetParams()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            try
            {
                using (var unityPlayer = new AndroidJavaClass("com.unity3d.player.UnityPlayer"))
                using (var activity = unityPlayer.GetStatic<AndroidJavaObject>("currentActivity"))
                using (var intent = activity.Call<AndroidJavaObject>("getIntent"))
                {
                    return intent.Call<string>("getStringExtra", "unity_params") ?? "";
                }
            }
            catch (System.Exception e)
            {
                Debug.LogWarning("[UnityBridge] GetParams: " + e.Message);
            }
            #endif
            return "";
        }

        public static void SaveData(string json)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("saveData", json);
            #endif
        }

        public static string LoadData()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("loadData");
            #endif
            return "{}";
        }

        public static void ShowToast(string message)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("showToast", message);
            #endif
        }

        public static void OpenAndroidActivity(string className)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("openAndroidActivity", className);
            #endif
        }

        public static string GetSharedPreference(string key)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getSharedPreference", key);
            #endif
            return "";
        }

        public static void SetSharedPreference(string key, string value)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("setSharedPreference", key, value);
            #endif
        }

        public static void SendMessageToAndroid(string eventName, string jsonData)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            var jc = new AndroidJavaClass(BridgeClass);
            jc.CallStatic("onUnityMessage", eventName, jsonData);
            #endif
        }

        public static void QuitToAndroid()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            // Chiude l'Activity Unity → si torna alla Home nativa.
            CallStatic("quitToAndroid");
            #endif
        }

        // ── Huntix POI (clone rewrite, Kotlin bridge) ──────────────
        // Coordinate corrente (reale o mock-walk) della mappa 3D.
        // Ritorna JSON: {"lat":..,"lng":..,"mock":bool,"acc":float}
        public static string GetCurrentLocation()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass("com.intelligame.huntix.bridge.StoreUnityBridge"))
            {
                return jc.CallStatic<string>("getCurrentLocation") ?? "{\"lat\":0.0,\"lng\":0.0,\"mock\":false}";
            }
            #endif
            return "{\"lat\":0.0,\"lng\":0.0,\"mock\":false}";
        }

        // Attiva/disattiva la simulazione di camminata (levetta "cammina senza muoversi").
        public static void SetMockWalk(bool enable)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("setMockWalk", enable);
            #endif
        }

        // Cattura la creatura/POI con storeId (chiamato ad es. da AR proximity).
        // La risposta arriva Unity → Android via Bridge.tryCatch, che a sua volta
        // riconosce con GameManager.SendMessage("OnEvent", "CatchResult|{json}")
        public static void TryCatch(string storeId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("tryCatch", storeId);
            #endif
        }

        // ── Esplora gameplay (motore app-root manager.OutdoorManager) ──
        // Stato completo: posizione giocatore + uova attive + POI outdoor.
        // JSON: {"lat":..,"lng":..,"mock":bool,"eggs":[{...}],"pois":[{...}]}
        public static string GetOutdoorState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getOutdoorState");
            #endif
            return "{}";
        }

        // Stato giocatore: MVC, livello/XP, inventario, meteo, zona, evento live.
        public static string GetPlayerState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getPlayerState");
            #endif
            return "{}";
        }

        // Cattura uovo tramite il motore app-root. Ritorna JSON:
        // {"success":bool,"message":"...","egg":{...}} (egg presente se success).
        public static string TryCatchEgg(string eggId, float foodBonus)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("tryCatchEgg", eggId, foodBonus);
            #endif
            return "{\"success\":false,\"message\":\"Editor mode\"}";
        }

        // Spinnata POI (palestra/stop). Ritorna JSON:
        // {"success":bool,"message":"...","gems":N,"xp":N,"cooldownMs":N}
        public static string SpinPoi(string poiId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("spinPoi", poiId);
            #endif
            return "{\"success\":false,\"message\":\"Editor mode\"}";
        }

        // Levetta analogica: camminata continua (x=est+, y=nord+), [-1,1].
        public static void SetWalkVector(float x, float y)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("setWalkVector", x, y);
            #endif
        }

        public static void StopWalk()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("stopWalk");
            #endif
        }

        // Levetta "avvicinati": sposta il giocatore verso l'obiettivo più vicino.
        public static string SimulateApproach()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("simulateApproach");
            #endif
            return "";
        }

        // Avvia/arresta il motore uova/POI (spawn, GPS, weather) per la sessione Esplora.
        public static void StartOutdoorEngine()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("startOutdoorEngine");
            #endif
        }

        public static void StopOutdoorEngine()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("stopOutdoorEngine");
            #endif
        }

        // ── Esplora: richiede POI OSM intorno a (lat,lng) entro [radiusMeters]. ──
        // Il risultato arriva da Android via UnitySendMessage("GameManager",
        // "OnPoisReceived", "{\"pois\":[...],\"count\":N,...}").
        public static void RequestPoisNearby(double lat, double lng, int radiusMeters)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass("com.intelligame.huntix.bridge.StoreUnityBridge"))
            {
                jc.CallStatic("requestPoisNearby", lat, lng, radiusMeters);
            }
            #endif
        }

        // Apre la pagina del POI (custom JSON / web / JSON sintetico OSM).
        public static void OpenPoiPage(string osmId, string name, string buildingType,
                                       string poiType, string pageType, string url,
                                       double lat, double lng, string category)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass("com.intelligame.huntix.bridge.StoreUnityBridge"))
            {
                jc.CallStatic("openPoiPage", osmId, name, buildingType, poiType,
                              url, pageType, lat, lng, category);
            }
            #endif
        }

        private static void CallStatic(string method, params object[] args)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass(BridgeClass))
            {
                jc.CallStatic(method, args);
            }
            #endif
        }

        private static string CallStaticString(string method, params object[] args)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass(BridgeClass))
            {
                return jc.CallStatic<string>(method, args);
            }
            #endif
            return "";
        }
    }
}