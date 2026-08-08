using UnityEngine;

namespace Huntix.Settings
{
    /// <summary>
    /// Definizioni dati della sezione Gestionale (Fase 5).
    /// Popolate da JsonUtility.FromJson dai JSON prodotti dal bridge Kotlin:
    /// - getProfileState() / getSettingsState() / getCodexState()
    /// - getStreakState() / claimStreak() / getMissionState() / claimMission()
    /// - getBagState() / setFidato() / doDailyCheckIn() / renamePlayer() / logout()
    /// Pattern del repo: classi [System.Serializable] con campi public.
    /// </summary>
    public static class SettingsDefs
    {
        [System.Serializable]
        public class ProfileState
        {
            public string playerId;
            public string name;
            public int level;
            public long xp;
            public long xpProgressInLevel;
            public long xpNeededForNextLevel;
            public int levelProgressPercent;
            public long power;
            public int gems;
            public int strength;
            public int energy;
            public int eggsFound;
            public int gymTrainings;
            public long weeklyXp;
            public int totalLoginDays;
            public string teamId;
            public string playerGender;
            public string equippedAvatarFrameId;
            public long mvcBalance;
            public string mvcBalanceText;
            public long totalMvcEarned;
            public bool canCheckInToday;
        }

        [System.Serializable]
        public class SimpleResult
        {
            public bool success;
            public long mvc;
            public int xp;
        }

        [System.Serializable]
        public class SettingsState
        {
            public bool sound;
            public bool music;
            public bool notifications;
        }

        [System.Serializable]
        public class CodexCreature
        {
            public string id;
            public string name;
            public string emoji;
            public string rarityId;
            public string description;
            public int ownedCount;
            public int hatchedCount;
            public bool locked;
        }

        [System.Serializable]
        public class RarityGroup
        {
            public string id;
            public string name;
            public string emoji;
            public string colorHex;
            public int ownedCount;
        }

        [System.Serializable]
        public class CodexState
        {
            public RarityGroup[] rarities;
            public CodexCreature[] creatures;
        }

        [System.Serializable]
        public class StreakState
        {
            public int currentStreak;
            public int longestStreak;
            public bool todayClaimed;
            public bool canClaimToday;
            public int shieldsAvailable;
            public int totalClaims;
            public int[] claimedDays;
            public int todayReward;
            public string todayLabel;
            public bool isMilestone;
        }

        [System.Serializable]
        public class MissionTask
        {
            public string id;
            public string title;
            public string description;
            public string emoji;
            public int target;
            public int progress;
            public int rewardMvc;
            public int rewardXp;
            public string type;
            public string category;
            public bool claimed;
            public bool isComplete { get { return progress >= target; } }
        }

        [System.Serializable]
        public class MissionState
        {
            public MissionTask[] daily;
            public MissionTask[] weekly;
            public int totalCompleted;
        }

        [System.Serializable]
        public class BagItem
        {
            public string id;
            public string creatureId;
            public string name;
            public string emoji;
            public string nickname;
            public int level;
            public string rarityId;
            public string rarityName;
            public int hp;
            public int attack;
            public int defense;
            public int speed;
            public bool fidato;
        }

        [System.Serializable]
        public class BagState
        {
            public int count;
            public BagItem[] items;
        }

        public static string GenderLabel(string gender)
        {
            if (gender == "male") return "\u2642\uFE0F Maschio";
            if (gender == "female") return "\u2640\uFE0F Femmina";
            return "Non scelto";
        }
    }
}
