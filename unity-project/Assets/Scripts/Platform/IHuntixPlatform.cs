using System;

namespace Huntix.Platform
{
    /// <summary>
    /// Contratto unico della piattaforma (Mandato §2 e §3): Android, WebGL e
    /// i futuri iOS/Desktop parlano lo stesso JSON. Le implementazioni sono
    /// ADDITIVE:UnityBridge e gli Activity esistenti restano intatti.
    ///
    /// Direzione Unity → piattaforma: SaveData / SendEvent / i setter qui sotto.
    /// Direzione piattaforma → Unity: il JS/WebGL usa SendToUnity(method, json)
    /// che chiama unityInstance.SendMessage("GameManager", ...), lo stesso
    /// canale usato da Android con UnitySendMessage.
    /// </summary>
    public interface IHuntixPlatform
    {
        string Name { get; }

        void Init();

        /// <summary>Snapshot completo del profilo (stesso schema Android).</summary>
        void SaveProfile(string json);
        string LoadProfile();

        /// <summary>Evento uovo → profilo, con posizione e rarità nel JSON.</summary>
        void SendEvent(string eventName, string jsonData);

        void ShowToast(string message);
        void Log(string tag, string message);

        string GetPreference(string key);
        void SetPreference(string key, string value);

        /// <summary>JSON {lat,lng,mock,acc}; sul browser è la posizione
        /// memorizzata dalla pagina via Geolocation API.</summary>
        string GetCurrentLocation();

        /// <summary>Inbound piattaforma → Unity ( equivalente UnitySendMessage).</summary>
        void SendToUnity(string gameObject, string method, string jsonData);

        void OpenActivity(string className);
        void ExitToHome();

        // ── Profilo unico: stessi campi del getPlayerProfileJson Android ──
        string GetPlayerName();
        long GetPlayerXp();
        int GetPlayerLevel();
        long GetPlayerPower();
        int GetPlayerGems();
        int GetPlayerEnergy();
        int GetEggCount();
        void AddXpFromCity(long amount);
        void AddPowerFromCity(long amount);
        void AddGemsFromCity(int amount);
        void SyncEnergyFromCity(int energy);
        void SetPlayerNameFromCity(string newName);

        // ── Snapshot città (ripristino all'avvio) ──────────────────────
        void PushCityStateSnapshot(string json);
        string GetCityStateSnapshot();
    }
}
