using UnityEngine;
using Huntix.Bridge;

namespace Huntix.Core
{
    public class RaidManager : MonoBehaviour
    {
        public static RaidManager Instance { get; private set; }

        [Header("Raid Settings")]
        public float raidCheckInterval = 60f;
        public double raidRadiusM = 1000d;

        private float _checkTimer;
        private bool _raidAvailable;
        private string _activeRaidPoiId;
        private int _raidTier;
        private float _raidTimeLeft;

        [System.Serializable]
        public class RaidState
        {
            public string poiId;
            public int tier;
            public long startTime;
            public long endTime;
            public bool isEligible;
            public int playerCount;
            public int maxPlayers;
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
            _checkTimer = 0f;
            _raidAvailable = false;
            _activeRaidPoiId = "";
            _raidTier = 0;
            _raidTimeLeft = 0f;
        }

        private void Update()
        {
            _checkTimer += Time.deltaTime;
            if (_checkTimer >= raidCheckInterval)
            {
                _checkTimer = 0f;
                CheckRaidAvailability();
            }
            if (_raidTimeLeft > 0f)
            {
                _raidTimeLeft -= Time.deltaTime;
                if (_raidTimeLeft <= 0f)
                {
                    _raidAvailable = false;
                    _activeRaidPoiId = "";
                    _raidTier = 0;
                    Debug.Log("[RaidManager] Raid scaduto");
                }
            }
        }

        private void CheckRaidAvailability()
        {
            string json = UnityBridge.GetNearbyRaids();
            if (string.IsNullOrEmpty(json) || json == "{}") return;
            Debug.Log($"[RaidManager] Raid disponibili: {json}");
        }

        public void StartRaid(string poiId, int tier)
        {
            _raidAvailable = true;
            _activeRaidPoiId = poiId;
            _raidTier = tier;
            _raidTimeLeft = 120f;
            Debug.Log($"[RaidManager] Raid avviato al POI {poiId} tier {tier}");
            UnityBridge.SendMessageToAndroid("RaidStarted", $"{{\"poiId\":\"{poiId}\",\"tier\":{tier}}}");
        }

        public void EndRaid(bool success, int rewardMVC)
        {
            if (!_raidAvailable) return;
            Debug.Log($"[RaidManager] Raid concluso: success={success}, reward={rewardMVC} MVC");
            UnityBridge.SendMessageToAndroid("RaidEnded", $"{{\"success\":{success},\"rewardMVC\":{rewardMVC},\"poiId\":\"{_activeRaidPoiId}\"}}");
            _raidAvailable = false;
            _activeRaidPoiId = "";
            _raidTier = 0;
            _raidTimeLeft = 0f;
        }

        public bool IsRaidAvailable() => _raidAvailable;
        public string GetActiveRaidPoiId() => _activeRaidPoiId;
        public int GetRaidTier() => _raidTier;
        public float GetRaidTimeLeft() => _raidTimeLeft;
    }
}
