using UnityEngine;

namespace Huntix.Eggs
{
    /// <summary>
    /// Definizioni dati della sezione Uova (Fase 4).
    /// Popolate da JsonUtility.FromJson dai JSON prodotti dal bridge Kotlin:
    /// - GetEggHatchOverview() → HatchOverview
    /// - HatchReadyEgg()        → HatchResult
    /// - GetHatchUpgradeInfo()  → UpgradeInfo
    /// - UpgradeHatchRarity()   → UpgradeResult
    /// Pattern del repo: classi [System.Serializable] con campi public.
    /// </summary>
    public static class EggHatchDefs
    {
        [System.Serializable]
        public class RarityInfo
        {
            public string id;
            public string name;
            public string emoji;
            public string colorHex;
            public string glowColorHex;
            public int xpReward;
            public int power;
        }

        [System.Serializable]
        public class TermocullaInfo
        {
            public string id;
            public string type;
            public int usiRimanenti;
            public string name;
            public bool isIllimitato;
            public bool isBroken;
            public string status; // free | hatching | ready | broken
            public int activeEggIndex = -1;
        }

        [System.Serializable]
        public class ActiveEgg
        {
            public string istanzaId;
            public string termocullaId;
            public string rarityId;
            public float distanceRequired;
            public float distanceWalked;
            public float progress;
            public bool isReady;
            public float remainingKm;
            public string fantasyName;
            public string distanceLabel;
            public RarityInfo rarity;
        }

        [System.Serializable]
        public class PendingEgg
        {
            public string istanzaId;
            public string eggId;
            public string rarityId;
            public string fantasyName;
            public int power;
            public int xpReward;
            public string distanceLabel;
            public RarityInfo rarity;
        }

        [System.Serializable]
        public class HatchedEggEntry
        {
            public string istanzaId;
            public string sourceRarityId;
            public string creatureId;
            public double hatchedAt;
            public string emoji;
            public string displayName;
            public int level;
        }

        [System.Serializable]
        public class HatchOverview
        {
            public float totalKm;
            public int sessionSteps;
            public TermocullaInfo[] termocullas;
            public ActiveEgg[] activeEggs;
            public PendingEgg[] pendingEggs;
            public HatchedEggEntry[] hatchedEggs;
            public int inventoryCount;
            public int inventoryMax;
            public int teamCount;
            public int teamMax;
        }

        [System.Serializable]
        public class HatchResult
        {
            public string istanzaId;
            public string fantasyName;
            public string rarityId;
            public RarityInfo rarity;
            public int xpReward;
            public string creatureId;
            public string creatureName;
            public string creatureEmoji;
            public string description;
            public int baseHp;
            public int baseAttack;
            public int baseDefense;
            public int baseSpeed;
            public string specialMoveName;
            public string specialMoveEmoji;
            public int specialMoveDamage;
            public string ownedId;
        }

        [System.Serializable]
        public class UpgradeInfo
        {
            public string nextRarityId;
            public RarityInfo nextRarity;
            public float chance;
            public string chanceText;
            public int pity;
        }

        [System.Serializable]
        public class UpgradeResult
        {
            public bool success;
            public string oldRarityId;
            public string newRarityId;
            public RarityInfo newRarity;
            public float chanceUsed;
            public int pityCount;
        }

        /// <summary>Converte un colore hex "#RRGGBB" in Color (fallback bianco).</summary>
        public static Color HexToColor(string hex)
        {
            if (string.IsNullOrEmpty(hex)) return Color.white;
            hex = hex.TrimStart('#');
            if (hex.Length != 6) return Color.white;
            try
            {
                float r = System.Convert.ToInt32(hex.Substring(0, 2), 16) / 255f;
                float g = System.Convert.ToInt32(hex.Substring(2, 2), 16) / 255f;
                float b = System.Convert.ToInt32(hex.Substring(4, 2), 16) / 255f;
                return new Color(r, g, b, 1f);
            }
            catch { return Color.white; }
        }

        public static string RarityName(string rarityId)
        {
            switch (rarityId)
            {
                case "legendary": return "Cristallo Cosmico";
                case "epic": return "Cristallo di Fuoco";
                case "rare": return "Cristallo Viola";
                case "uncommon": return "Cristallo Azzurro";
                default: return "Cristallo Verde";
            }
        }

        public static string RarityEmoji(string rarityId)
        {
            switch (rarityId)
            {
                case "legendary": return "⭐";
                case "epic": return "🔥";
                case "rare": return "🔮";
                case "uncommon": return "🔮";
                default: return "💎";
            }
        }
    }
}
