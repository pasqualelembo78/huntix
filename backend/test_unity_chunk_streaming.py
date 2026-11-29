#!/usr/bin/env python3
# Verifiche statiche dell'ottimizzazione streaming chunk per Android.
# Nessun device: controlliamo le barriere strutturali che evitano il picco
# RAM/CPU misurato nel log del 29/11 (13 chunk costruiti, pending=36, OOM).
import os
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
        return f.read()


class TestChunkStreamingLimits(unittest.TestCase):
    def setUp(self):
        self.mgr = read("unity-project/Assets/City/Scripts/OSM/ChunkManager.cs")
        self.cfg = read("unity-project/Assets/City/Scripts/OSM/ChunkStreamingConfig.cs")
        self.builder = read("unity-project/Assets/City/Scripts/OSM/ChunkBuilder.cs")
        self.data = read("unity-project/Assets/City/Scripts/OSM/ChunkData.cs")
        self.terrain = read("unity-project/Assets/City/Scripts/OSM/TerrainChunk.cs")
        self.roads = read("unity-project/Assets/City/Scripts/OSM/RoadRenderer.cs")
        self.vegetation = read("unity-project/Assets/City/Scripts/OSM/VegetationPlacer.cs")

    def test_raggi_storici_intatti(self):
        self.assertIn("public const int LoadRadius = 3;", self.mgr)
        self.assertIn("public const int UnloadRadius = 4;", self.mgr)

    def test_una_build_default_e_massimo_due(self):
        self.assertIn("DefaultMaxConcurrentBuilds = 1", self.cfg)
        self.assertIn("MaxAllowedConcurrentBuilds = 2", self.cfg)
        self.assertIn("_activeBuilds >= MaxBuildsNow", self.mgr)
        self.assertIn("Mathf.Clamp(ChunkStreamingConfig.MaxConcurrentBuilds", self.mgr)

    def test_anello_di_costruzione_e_priorita(self):
        self.assertIn("BuildRingForMemory()", self.cfg)
        self.assertIn("RingDistance(_pending[i], _lastQueueCenter) <= maxRing", self.mgr)
        self.assertIn("SortPending(cur)", self.mgr)

    def test_scarico_anticipato_solo_fuori_anello_centrale(self):
        self.assertIn("EffectiveUnloadRadius()", self.cfg)
        self.assertIn("if (ring <= radius || ring <= 1) continue;", self.mgr)
        self.assertIn("Compatta le risorse native orfane", self.mgr)

    def test_step_edifici_configurabile_con_yield(self):
        self.assertIn("YieldEveryBuildings", self.cfg)
        self.assertIn("% BuildingsPerStepNow == 0", self.builder)
        self.assertIn("yield return null;", self.builder)

    def test_selezione_limitata_e_dedupe(self):
        self.assertIn("InsertByDistance", self.builder)
        self.assertIn("HashSet<long>();", self.builder)
        self.assertIn('" duplicati=" + duplicates', self.builder)
        self.assertNotIn("candidates.Sort(", self.builder)

    def test_mesh_runtime_distrutte(self):
        self.assertIn('RuntimeMeshPrefix = "chunk_"', self.data)
        self.assertIn("StartsWith(RuntimeMeshPrefix, System.StringComparison.Ordinal)", self.data)
        self.assertIn("HashSet<Mesh>()", self.data)
        self.assertIn("DestroyDeckMesh", self.builder)

    def test_mesh_runtime_marcate_alla_nascita(self):
        self.assertIn('ChunkData.RuntimeMeshPrefix + "terreno"', self.terrain)
        self.assertIn('ChunkData.RuntimeMeshPrefix + "asfalto"', self.roads)
        self.assertIn('ChunkData.RuntimeMeshPrefix + "marciapiedi"', self.roads)
        self.assertIn('ChunkData.RuntimeMeshPrefix + "deck"', self.roads)
        self.assertIn('ChunkData.RuntimeMeshPrefix + "parco"', self.vegetation)

    def test_coda_senza_duplicati(self):
        self.assertIn("_pendingSet", self.mgr)
        self.assertIn("_pendingSet.Add(c)", self.mgr)
        self.assertIn("_pendingSet.Remove(c)", self.mgr)


class TestChunkStreamingBridge(unittest.TestCase):
    def setUp(self):
        self.bridge = read("unity-project/Assets/City/Scripts/OSM/ChunkStreamingBridge.cs")
        self.game_manager = read("unity-project/Assets/Scripts/Core/GameManager.cs")
        self.ipc = read("app/src/main/java/com/intelligame/huntix/bridge/UnityIpc.kt")
        self.kt_bridge = read("app/src/main/java/com/intelligame/huntix/bridge/Bridge.kt")
        self.store = read("app/src/main/java/com/intelligame/huntix/bridge/StoreUnityBridge.kt")
        self.app_callback = read("app/src/main/java/com/intelligame/huntix/bridge/UnityAppCallback.kt")
        self.activity = read("app/src/main/java/com/intelligame/huntix/bridge/BridgeActivity.java")
        self.raccolta = read("scripts/raccogli_crash.sh")

    def test_evento_unity_android_whitelistato_e_smeccato(self):
        self.assertIn('"ChunkStreamingStats"', self.ipc)
        self.assertIn('"ChunkStreamingStats" -> StoreUnityBridge.onChunkStreamingStats(jsonData)',
                      self.kt_bridge)
        self.assertIn('fun onChunkStreamingStats', self.store)
        self.assertIn('putInt("pending"', self.store)

    def test_comando_android_unity(self):
        self.assertIn('"setChunkStreaming" -> {', self.app_callback)
        self.assertIn('StoreUnityBridge.setChunkStreaming(a.optString(0, "{}"))',
                      self.app_callback)
        self.assertIn('fun callApp(method: String, args: String = "[]")', self.ipc)
        self.assertIn('public void setChunkStreaming(string json)', self.game_manager)
        self.assertIn('case "setChunkStreaming":', self.game_manager)
        self.assertIn('ApplyStreamingSettings(jsonData)', self.game_manager)

    def test_ripristino_e_pref_dedicati(self):
        self.assertIn('fun restoreChunkStreaming()', self.store)
        self.assertIn('StoreUnityBridge.restoreChunkStreaming()', self.activity)
        self.assertIn('chunkStreamingPrefs = "huntix_chunk_streaming"', self.store)

    def test_riflesso_uova(self):
        self.assertIn('chunk_streaming_optimized', self.bridge)
        self.assertIn('Uovo del Quartiere Vivo', self.bridge)
        self.assertIn('FeatureEggHidden', read("unity-project/Assets/City/Scripts/Game.cs"))
        self.assertIn('GrantOptimizedEgg', self.bridge)

    def test_snapshot_chunk_su_applog(self):
        self.assertIn('AppLog.i(TAG, "ChunkStreamingStats: $riga")', self.store)
        self.assertIn('fun statsSnapshot(j: JSONObject): String', self.store)
        for campo in ('loaded', 'built', 'pending', 'activeBuilds', 'tiles',
                      'maxBuilds', 'buildRing', 'unloadRing', 'buildBudgetMs',
                      'yieldEveryBuildings', 'diagnostics'):
            self.assertIn('j.optInt("%s"' % campo, self.store)
        self.assertIn('p.getInt(key, 0)', self.store)
        self.assertIn('p.getLong("ts", 0L)', self.store)

    def test_pss_periodico_in_applog_solo_con_stats_vive(self):
        self.assertIn('import android.os.Debug', self.store)
        self.assertIn('Debug.getMemoryInfo(mi)', self.store)
        self.assertIn('mi.getTotalPss()', self.store)
        for chiave in ('summary.native-heap', 'summary.dalvik-heap',
                       'summary.graphics', 'summary.code'):
            self.assertIn('stat("%s")' % chiave, self.store)
        self.assertIn('"ChunkMem: pss="', self.store)
        self.assertIn('CHUNK_DIAG_MAX_AGE_MS', self.store)
        self.assertIn('CHUNK_DIAG_INTERVAL_MS', self.store)
        self.assertIn('startChunkMemoryDiag()', self.store)
        self.assertIn('stopChunkMemoryDiag()', self.store)

    def test_raccolta_crash_include_chunk_e_pss(self):
        self.assertTrue('ChunkStreamingStats|ChunkMem|' in self.raccolta)
        self.assertIn('ULTIMI CHUNK / PSS', self.raccolta)
        self.assertIn('meminfo.txt', self.raccolta)

    def test_diagnostica_non_tocca_default_nemmeno_uova(self):
        self.assertIn('private val chunkStreamingPrefs = "huntix_chunk_streaming"', self.store)
        self.assertIn('lastChunkStatsTs = 0L', self.store)
        self.assertNotIn('GrantOptimizedEgg', self.store)
        self.assertNotIn('chunk_streaming_optimized', self.store)


if __name__ == "__main__":
    unittest.main()
