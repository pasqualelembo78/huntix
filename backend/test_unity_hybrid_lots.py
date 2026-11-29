#!/usr/bin/env python3
# Test statici della modalità ibrida (strade OSM reali + lotti abitativi
# generati sul ciglio). È un'OPZIONE disattivata di default: nessun tile/geo/
# graph viene toccato, il mondo reale e Città Gioco restano intatti.
# Verifichiamo default OFF, ponte bidirezionale, riflesso uova, protezione
# delle case configurate, esclusione parchi/POI e Persistenza Android.
import os
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))


def read(path):
    with open(os.path.join(ROOT, path), encoding='utf-8', errors='replace') as f:
        return f.read()


HYBRID = read('unity-project/Assets/City/Scripts/OSM/HybridRoadEdgeLots.cs')
CHUNK = read('unity-project/Assets/City/Scripts/OSM/ChunkBuilder.cs')
PLACER = read('unity-project/Assets/City/Scripts/OSM/BuildingPlacer.cs')
MENU = read('unity-project/Assets/City/Scripts/UI/HamburgerMenu.cs')
MANAGER = read('unity-project/Assets/Scripts/Core/GameManager.cs')
BRIDGE = read('app/src/main/java/com/intelligame/huntix/bridge/Bridge.kt')
IPC = read('app/src/main/java/com/intelligame/huntix/bridge/UnityIpc.kt')
ACTIVITY = read('app/src/main/java/com/intelligame/huntix/bridge/BridgeActivity.java')
PROBE = read('unity-project/Assets/City/Scripts/Diagnostics/PerfProbe.cs')


class TestLottiIbridi(unittest.TestCase):
    def test_opzione_disattivata_di_default(self):
        self.assertIn('PrefKey = "huntix_hybrid_lots"', HYBRID)
        self.assertIn('PlayerPrefs.GetInt(PrefKey, 0) == 1', HYBRID)
        self.assertIn('Lotti ibridi: Off', MENU)
        self.assertIn('MaxLotsPerChunk = 40', HYBRID)

    def test_strade_reali_e_civici_senza_toccare_i_tile(self):
        self.assertIn('geo.roads', HYBRID)
        self.assertIn('NearestCivic(geo, toLocal, center)', HYBRID)
        self.assertIn('RoadRenderer.RoadWidth(road.hw)', HYBRID)
        self.assertIn('FootprintInside(bounds, center, yaw)', HYBRID)
        self.assertIn('ParkAvoidRadiusM', HYBRID)
        # Il layer e' in memoria: nessuna scrittura su disco/geo/graph.
        self.assertNotIn('File.WriteAll', HYBRID)
        self.assertNotIn('TileClient.CacheVersion', HYBRID)

    def test_case_configurate_e_poi_protetti(self):
        self.assertIn('VisitInteriorRegistry.IsConfigured(cb.id)', CHUNK)
        self.assertIn('protectedSpots', CHUNK)
        self.assertIn('CoversPoint(hybridLots, p)', CHUNK)
        self.assertIn('ibridoSoppressi++', CHUNK)

    def test_porta_e_interno_lazy_come_le_case_osm(self):
        self.assertIn('bool forceEntrance = false', PLACER)
        self.assertIn('if (!forceEntrance)', PLACER)
        self.assertIn('MaybeAddEntrance(parent, inst, b, baseB,', PLACER)
        self.assertIn('gen.SetOsmId(b.id);', PLACER)
        self.assertIn('"hybrid-house"', HYBRID)

    def test_bridge_bidirezionale(self):
        self.assertIn('BridgeEvent = "HybridLotsChanged"', HYBRID)
        self.assertIn('UnityBridge.SendMessageToAndroid(BridgeEvent, json)', HYBRID)
        self.assertIn('"HybridLotsChanged" -> handleHybridLotsChanged(jsonData)', BRIDGE)
        self.assertIn('putBoolean("hybrid_lots", on)', BRIDGE)
        self.assertIn('"HybridLotsChanged"', IPC)
        self.assertIn('j.put("hybridLots", hybridLots)', ACTIVITY)
        self.assertIn('hybridLots', MANAGER)
        self.assertIn('RestoreFromAndroid(on)', MANAGER)

    def test_riflesso_uova_con_luogo_e_coordinate(self):
        self.assertIn('GrantLotEgg(hybridLots[0]', CHUNK)
        self.assertIn('VegetationFeatureBridge.MarkEgg(key)', HYBRID)
        self.assertIn('GrantVegetationEgg(key, "Uovo del salone ibrido", at, place)', HYBRID)
        self.assertIn('PlaceRoot = "città→ibrido→"', HYBRID)
        self.assertIn('hybrid egg=%s', HYBRID)

    def test_misurazione_e_reload_sicuro(self):
        self.assertIn('PerfProbe.Measure("hybrid")', HYBRID)
        self.assertIn('"hybrid" };', PROBE)
        self.assertIn('SlotCount = 22', PROBE)
        self.assertIn('game.IsDriving', HYBRID)
        self.assertIn('InteriorManager.Instance.IsInside', HYBRID)
        self.assertIn('cw.Manager.UnloadAll()', HYBRID)


if __name__ == '__main__':
    unittest.main()
