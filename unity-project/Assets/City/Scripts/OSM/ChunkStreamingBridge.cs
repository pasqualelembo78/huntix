using UnityEngine;

namespace City.OSM
{
    /// <summary>
    /// Ponte bidirezionale dello streaming chunk (obbligatorio per il Mandato).
    ///
    /// Unity -> Android: statistiche di caricamento (ChunkStreamingStats) nello
    /// stesso canale degli altri eventi Citta, con pref dedicati lato app.
    /// Android -> Unity: impostazioni via GameManager.setChunkStreaming, che
    /// richiama ChunkStreamingConfig.ApplyFromAndroid nello stesso messaggio.
    ///
    /// Riflesso uova: il primo chunk costruito con il nuovo schema lascia
    /// l'"Uovo del Quartiere Vivo" nel punto esatto del chunk, con lat/lng e
    /// timestamp registrati dal canale canonico FeatureEggHidden.
    /// </summary>
    public static class ChunkStreamingBridge
    {
        private const string EggFeatureId = "chunk_streaming_optimized";
        private const string EggLabel = "Uovo del Quartiere Vivo";
        private const string EggPlace = "città→streaming";
        private const string EggPref = "huntix_chunk_optimized_egg";

        public static void NotifyStats(string json)
        {
            if (!ChunkStreamingConfig.Diagnostics) return;
            try
            {
                Huntix.Bridge.UnityBridge.SendMessageToAndroid("ChunkStreamingStats", json ?? "{}");
            }
            catch (System.Exception e)
            {
                OsmDiag.Log("[StreamingBridge] ChunkStreamingStats: " + e.Message);
            }
        }

        /// <summary>Uovo una sola volta per installazione: se il player non e'
        /// ancora pronto quando finisce il primo chunk, si riprova al successivo.
        /// </summary>
        public static void GrantOptimizedEgg(Vector3 at)
        {
            if (PlayerPrefs.GetInt(EggPref, 0) != 0) return;
            var game = City.Game.Instance;
            if (game == null || game.player == null) return;
            try
            {
                game.GrantAuditEggAt(EggFeatureId, EggLabel, EggPlace, at);
                PlayerPrefs.SetInt(EggPref, 1);
                PlayerPrefs.Save();
                OsmDiag.Log("[StreamingBridge] " + EggLabel +
                    " piazzato nel primo chunk snellito (coordinate nel profilo Android)");
            }
            catch (System.Exception e)
            {
                OsmDiag.Log("[StreamingBridge] uovo chunk: " + e.Message);
            }
        }
    }
}
