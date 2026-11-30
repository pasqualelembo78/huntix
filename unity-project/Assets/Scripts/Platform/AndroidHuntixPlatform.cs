using Huntix.Bridge;
using UnityEngine;

namespace Huntix.Platform
{
    /// <summary>
    /// Adapter Android: delega al bridge JNI GIÀ ESISTENTE. Nessun comportamento
    /// vecchio viene modificato o rimosso: questa classe è solo un involucro
    /// dietro IHuntixPlatform, usabile anche dai futuri target.
    /// </summary>
    public sealed class AndroidHuntixPlatform : IHuntixPlatform
    {
        public string Name { get { return "android"; } }

        public void Init()
        {
            UnityBridge.Init();
        }

        public void SaveProfile(string json)
        {
            UnityBridge.SaveData(json);
        }

        public string LoadProfile()
        {
            return UnityBridge.LoadData();
        }

        public void SendEvent(string eventName, string jsonData)
        {
            UnityBridge.SendMessageToAndroid(eventName, jsonData);
        }

        public void ShowToast(string message)
        {
            UnityBridge.ShowToast(message);
        }

        public void Log(string tag, string message)
        {
            UnityBridge.LogToAndroid(tag, message);
        }

        public string GetPreference(string key)
        {
            return UnityBridge.GetSharedPreference(key);
        }

        public void SetPreference(string key, string value)
        {
            UnityBridge.SetSharedPreference(key, value);
        }

        public string GetCurrentLocation()
        {
            return UnityBridge.GetCurrentLocation();
        }

        public void SendToUnity(string gameObject, string method, string jsonData)
        {
#if UNITY_ANDROID && !UNITY_EDITOR
            try
            {
                using (var jc = new AndroidJavaClass("com.unity3d.player.UnityPlayer"))
                    jc.CallStatic("UnitySendMessage", gameObject, method, jsonData);
            }
            catch (System.Exception e)
            {
                Debug.LogWarning("[AndroidPlatform] UnitySendMessage: " + e.Message);
            }
#endif
        }

        public void OpenActivity(string className)
        {
            UnityBridge.OpenAndroidActivity(className);
        }

        public void ExitToHome()
        {
            UnityBridge.ExitCityToHome();
        }

        public string GetPlayerName() { return UnityBridge.GetPlayerName(); }
        public long GetPlayerXp() { return UnityBridge.GetPlayerXp(); }
        public int GetPlayerLevel() { return UnityBridge.GetPlayerLevel(); }
        public long GetPlayerPower() { return UnityBridge.GetPlayerPower(); }
        public int GetPlayerGems() { return UnityBridge.GetPlayerGems(); }
        public int GetPlayerEnergy() { return UnityBridge.GetPlayerEnergy(); }
        public int GetEggCount() { return UnityBridge.GetEggCount(); }

        public void AddXpFromCity(long amount) { UnityBridge.AddXpFromCity(amount); }
        public void AddPowerFromCity(long amount) { UnityBridge.AddPowerFromCity(amount); }
        public void AddGemsFromCity(int amount) { UnityBridge.AddGemsFromCity(amount); }
        public void SyncEnergyFromCity(int energy) { UnityBridge.SyncEnergyFromCity(energy); }
        public void SetPlayerNameFromCity(string newName) { UnityBridge.SetPlayerNameFromCity(newName); }

        public void PushCityStateSnapshot(string json)
        {
            UnityBridge.PushCityStateSnapshot(json);
        }

        public string GetCityStateSnapshot()
        {
            return UnityBridge.GetCityStateSnapshot();
        }
    }
}
