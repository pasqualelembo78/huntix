using System;
using System.Runtime.InteropServices;
using UnityEngine;

namespace Huntix.Platform
{
    /// <summary>
    /// Adapter WebGL: storage locale (IndexedDB/localStorage lato JS) e canale
    /// eventi verso il browser. Nessuna Activity, nessun JNI: lo stesso profilo
    /// JSON di Android, salvato con le stesse chiavi. Il flusso inverso passa
    /// da SendToUnity → unityInstance.SendMessage (come UnitySendMessage).
    ///
    /// La logica di gioco non deve sapere dove gira: vede solo IHuntixPlatform.
    /// </summary>
    public sealed class WebHuntixPlatform : IHuntixPlatform
    {
#if UNITY_WEBGL && !UNITY_EDITOR
        [DllImport("__Internal__")] private static extern void HuntixWebInit();
        [DllImport("__Internal__")] private static extern void HuntixWebSaveProfile(string json);
        [DllImport("__Internal__")] private static extern IntPtr HuntixWebLoadProfile();
        [DllImport("__Internal__")] private static extern void HuntixWebSendEvent(string name, string json);
        [DllImport("__Internal__")] private static extern void HuntixWebToast(string message);
        [DllImport("__Internal__")] private static extern void HuntixWebLog(string tag, string message);
        [DllImport("__Internal__")] private static extern IntPtr HuntixWebGetPref(string key);
        [DllImport("__Internal__")] private static extern void HuntixWebSetPref(string key, string value);
        [DllImport("__Internal__")] private static extern IntPtr HuntixWebGetLocation();
        [DllImport("__Internal__")] private static extern void HuntixWebSendToUnity(string gameObject, string method, string json);
        [DllImport("__Internal__")] private static extern void HuntixWebOpenActivity(string className);
        [DllImport("__Internal__")] private static extern void HuntixWebExitHome();
        [DllImport("__Internal__")] private static extern void HuntixWebFree(IntPtr ptr);
#else
        // Stub per editor/Altri target: il selettore istanzia solo l'adapter
        // corretto, ma i metodi devono esistere per compilare ovunque.
        private static void HuntixWebInit() { }
        private static void HuntixWebSaveProfile(string json) { }
        private static IntPtr HuntixWebLoadProfile() { return IntPtr.Zero; }
        private static void HuntixWebSendEvent(string name, string json) { }
        private static void HuntixWebToast(string message) { }
        private static void HuntixWebLog(string tag, string message) { }
        private static IntPtr HuntixWebGetPref(string key) { return IntPtr.Zero; }
        private static void HuntixWebSetPref(string key, string value) { }
        private static IntPtr HuntixWebGetLocation() { return IntPtr.Zero; }
        private static void HuntixWebSendToUnity(string gameObject, string method, string json) { }
        private static void HuntixWebOpenActivity(string className) { }
        private static void HuntixWebExitHome() { }
        private static void HuntixWebFree(IntPtr ptr) { }
#endif

        [Serializable]
        private sealed class WebProfile
        {
            public string name;
            public float xp;
            public int level;
            public float power;
            public int gems;
            public int energy;
            public int eggCount;
            public int eggsFound;
            public string playerId;
        }

        private static string FromPtr(IntPtr ptr, string fallback)
        {
            if (ptr == IntPtr.Zero) return fallback;
            string value = Marshal.PtrToStringUTF8(ptr) ?? fallback;
            HuntixWebFree(ptr);
            return value;
        }

        public string Name { get { return "webgl"; } }

        public void Init()
        {
            HuntixWebInit();
        }

        public void SaveProfile(string json)
        {
            if (string.IsNullOrEmpty(json)) return;
            HuntixWebSaveProfile(json);
        }

        public string LoadProfile()
        {
            return FromPtr(HuntixWebLoadProfile(), "{}");
        }

        public void SendEvent(string eventName, string jsonData)
        {
            HuntixWebSendEvent(eventName, jsonData ?? "{}");
        }

        public void ShowToast(string message)
        {
            HuntixWebToast(message);
        }

        public void Log(string tag, string message)
        {
            HuntixWebLog(tag, message);
        }

        public string GetPreference(string key)
        {
            return FromPtr(HuntixWebGetPref(key), "");
        }

        public void SetPreference(string key, string value)
        {
            HuntixWebSetPref(key, value ?? "");
        }

        public string GetCurrentLocation()
        {
            return FromPtr(HuntixWebGetLocation(), "{\"lat\":0.0,\"lng\":0.0,\"mock\":false}");
        }

        public void SendToUnity(string gameObject, string method, string jsonData)
        {
            HuntixWebSendToUnity(gameObject ?? "GameManager", method, jsonData ?? "{}");
        }

        public void OpenActivity(string className)
        {
            // Nessuna Activity nel browser: il log rende visibile il tentativo.
            HuntixWebLog("HuntixWeb", "OpenActivity ignorata sul browser: " + className);
        }

        public void ExitToHome()
        {
            SendEvent("NavigateHome", "{}");
        }

        private WebProfile ParseProfile()
        {
            try
            {
                return JsonUtility.FromJson<WebProfile>(LoadProfile()) ?? new WebProfile();
            }
            catch (Exception e)
            {
                Debug.LogWarning("[WebPlatform] profilo non valido: " + e.Message);
                return new WebProfile();
            }
        }

        /// <summary>Mutazione del profilo: il JSON viaggia sullo stesso canale
        /// eventi, così il browser può aggiornare localStorage e il backend
        /// (Fase 4) senza duplicare la logica di gioco.</summary>
        private void Mutate(string field, double delta)
        {
            string payload = "{\"field\":\"" + field + "\",\"delta\":" +
                delta.ToString(System.Globalization.CultureInfo.InvariantCulture) + "}";
            SendEvent("UnityProfileMutation", payload);
        }

        public string GetPlayerName()
        {
            string n = ParseProfile().name;
            return string.IsNullOrEmpty(n) ? "Giocatore" : n;
        }

        public long GetPlayerXp() { return (long)ParseProfile().xp; }
        public int GetPlayerLevel() { int l = ParseProfile().level; return l > 0 ? l : 1; }
        public long GetPlayerPower() { return (long)ParseProfile().power; }
        public int GetPlayerGems() { return ParseProfile().gems; }
        public int GetPlayerEnergy() { int e = ParseProfile().energy; return e > 0 ? e : 100; }
        public int GetEggCount() { return ParseProfile().eggCount; }

        public void AddXpFromCity(long amount) { Mutate("xp", amount); }
        public void AddPowerFromCity(long amount) { Mutate("power", amount); }
        public void AddGemsFromCity(int amount) { Mutate("gems", amount); }
        public void SyncEnergyFromCity(int energy) { Mutate("energy", energy - GetPlayerEnergy()); }
        private static string JsonString(string value)
        {
            return "\"" + (value ?? "").Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
        }

        public void SetPlayerNameFromCity(string newName)
        {
            SendEvent("UnityProfileMutation", "{\"field\":\"name\",\"value\":" +
                JsonString(newName) + "}");
        }

        public void PushCityStateSnapshot(string json)
        {
            if (string.IsNullOrEmpty(json)) return;
            SetPreference("huntix_city_snapshot", json);
            SendEvent("CityStateSync", json);
        }

        public string GetCityStateSnapshot()
        {
            return GetPreference("huntix_city_snapshot");
        }
    }
}
