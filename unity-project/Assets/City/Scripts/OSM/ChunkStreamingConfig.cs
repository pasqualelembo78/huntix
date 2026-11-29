using City.Diagnostics;
using UnityEngine;

namespace City.OSM
{
    /// <summary>
    /// Configurazione del caricamento chunk lato Unity, leggibile e scrivibile
    /// anche da Android (ponte bidirezionale del Mandato).
    ///
    /// I valori predefiniti NON cambiano il comportamento storico: un build
    /// alla volta, raggio di carico 3, raggio di scarico 4, step di 12 edifici.
    /// Solo su memoria bassa (profilo adattivo) il raggio attivo e quello di
    /// costruzione vengono ristretti: i chunk lontani non vengono istanziati
    /// finche' il player non si avvicina, e quelli fuori dall'anello attivo
    /// vengono scaricati subito invece di restare in memoria fino a 4 chunk.
    ///
    /// Tutte le preferenze sono salvate in PlayerPrefs: Android puo' inviarle
    /// (setChunkStreaming) e leggerle indietro nello specchio ChunkStreamingStats.
    /// </summary>
    public static class ChunkStreamingConfig
    {
        public const int DefaultMaxConcurrentBuilds = 1;
        public const int MaxAllowedConcurrentBuilds = 2;
        public const int DefaultBuildBudgetMs = 12;
        public const int DefaultActiveRing = 4;   // = ChunkManager.UnloadRadius
        public const int DefaultBuildRing = 3;    // = ChunkManager.LoadRadius
        public const int DefaultYieldEveryBuildings = 12;
        public const int CompactAfterBuilds = 4;
        public const float CompactCooldownS = 8f;

        private const string PrefMaxBuilds = "huntix_chunk_max_builds";
        private const string PrefBudgetMs = "huntix_chunk_build_budget_ms";
        private const string PrefActiveRing = "huntix_chunk_active_ring";
        private const string PrefBuildRing = "huntix_chunk_build_ring";
        private const string PrefYieldEvery = "huntix_chunk_yield_every";
        private const string PrefDiagnostics = "huntix_chunk_streaming_diag";

        /// <summary>0 = nessun override: resta il budget del profilo adattivo.</summary>
        public static int BuildBudgetMs
        {
            get { return Mathf.Clamp(PlayerPrefs.GetInt(PrefBudgetMs, 0), 0, 16); }
        }

        public static int MaxConcurrentBuilds
        {
            get
            {
                return Mathf.Clamp(PlayerPrefs.GetInt(PrefMaxBuilds,
                    DefaultMaxConcurrentBuilds), 1, MaxAllowedConcurrentBuilds);
            }
        }

        public static int ActiveRing
        {
            get { return Mathf.Clamp(PlayerPrefs.GetInt(PrefActiveRing, DefaultActiveRing), 1, 4); }
        }

        public static int BuildRing
        {
            get { return Mathf.Clamp(PlayerPrefs.GetInt(PrefBuildRing, DefaultBuildRing), 1, 3); }
        }

        public static int YieldEveryBuildings
        {
            get { return Mathf.Clamp(PlayerPrefs.GetInt(PrefYieldEvery, DefaultYieldEveryBuildings), 4, 32); }
        }

        public static bool Diagnostics
        {
            get { return PlayerPrefs.GetInt(PrefDiagnostics, 1) != 0; }
        }

        /// <summary>Raggio di scarico EFFETTIVO. Su RAM bassa si accorcia a 2
        /// (5x5 chunk tenuti in scena); il Player resta sempre dentro l'anello
        /// centrale 3x3, quindi non cade nel vuoto.</summary>
        public static int EffectiveUnloadRadius()
        {
            var profile = AdaptivePerformanceProfile.Instance;
            int ring = ActiveRing;
            if (profile != null && profile.Current == AdaptivePerformanceProfile.Tier.Low)
                ring = Mathf.Min(ring, 2);
            else if (profile != null && profile.Current == AdaptivePerformanceProfile.Tier.Medium)
                ring = Mathf.Min(ring, 3);
            return Mathf.Clamp(ring, 1, 4);
        }

        /// <summary>Raggio massimo costruito in questa fase. Su RAM bassa viene
        /// limitato al solo 3x3 attorno al player: le tile restano in cache su
        /// disco e gli anelli esterni si costruiscono quando servono davvero.
        /// LoadRadius resta 3: e' una soglia di priorita', non un taglio del mondo.</summary>
        public static int BuildRingForMemory()
        {
            var profile = AdaptivePerformanceProfile.Instance;
            int ring = BuildRing;
            if (profile != null && profile.Current == AdaptivePerformanceProfile.Tier.Low)
                ring = 1;
            else if (profile != null && profile.Current == AdaptivePerformanceProfile.Tier.Medium)
                ring = Mathf.Min(ring, 2);
            return Mathf.Clamp(ring, 1, 3);
        }

        /// <summary>Comandi Android -> Unity. Solo valori numerici/booleani
        /// riconosciuti: un payload malformato non puo' sbloccare il mondo.</summary>
        public static void ApplyFromAndroid(string json)
        {
            if (string.IsNullOrEmpty(json)) return;
            int beforeBuilds = MaxConcurrentBuilds;
            int beforeBudget = BuildBudgetMs;
            int beforeActive = ActiveRing;
            int beforeRing = BuildRing;
            int beforeYield = YieldEveryBuildings;

            TryInt(json, "maxBuilds", PrefMaxBuilds, 1, MaxAllowedConcurrentBuilds);
            TryInt(json, "buildBudgetMs", PrefBudgetMs, 0, 16);
            TryInt(json, "activeRing", PrefActiveRing, 1, 4);
            TryInt(json, "buildRing", PrefBuildRing, 1, 3);
            TryInt(json, "yieldEveryBuildings", PrefYieldEvery, 4, 32);
            TryBool(json, "diagnostics", PrefDiagnostics);
            PlayerPrefs.Save();

            OsmDiag.Log("[StreamingConfig] impostazioni Android applicate: builds " +
                beforeBuilds + "->" + MaxConcurrentBuilds +
                ", budget " + beforeBudget + "->" + BuildBudgetMs + "ms" +
                ", scarico " + beforeActive + "->" + ActiveRing +
                ", costruzione " + beforeRing + "->" + BuildRing +
                ", step edifici " + beforeYield + "->" + YieldEveryBuildings +
                ", diagnostica=" + Diagnostics);
        }

        /// <summary>Stato esposto ad Android: pref + valori effettivi del profilo.</summary>
        public static string StatusJson()
        {
            return "{\"maxBuilds\":" + MaxConcurrentBuilds +
                ",\"buildRing\":" + BuildRingForMemory() +
                ",\"unloadRing\":" + EffectiveUnloadRadius() +
                ",\"yieldEveryBuildings\":" + YieldEveryBuildings +
                ",\"buildBudgetMs\":" + BuildBudgetMs +
                ",\"diagnostics\":" + (Diagnostics ? 1 : 0) + "}";
        }

        private static void TryInt(string json, string key, string pref, int min, int max)
        {
            var m = System.Text.RegularExpressions.Regex.Match(
                json, "\"" + key + "\"\\s*:\\s*(-?\\d+)");
            if (!m.Success) return;
            int value;
            if (!int.TryParse(m.Groups[1].Value, out value)) return;
            PlayerPrefs.SetInt(pref, Mathf.Clamp(value, min, max));
        }

        private static void TryBool(string json, string key, string pref)
        {
            var m = System.Text.RegularExpressions.Regex.Match(
                json, "\"" + key + "\"\\s*:\\s*(true|false|0|1)",
                System.Text.RegularExpressions.RegexOptions.IgnoreCase);
            if (!m.Success) return;
            string v = m.Groups[1].Value.ToLowerInvariant();
            PlayerPrefs.SetInt(pref, v == "true" || v == "1" ? 1 : 0);
        }
    }
}
