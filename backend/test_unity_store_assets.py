#!/usr/bin/env python3
# Test statici dell'import degli asset FREE dell'Unity Asset Store nella
# città viva: sorgenti e prefab wrapper presenti, GUID unici, configurazione
# del progetto intatta, fallback procedurali conservati, riflesso uova e
# rispetto dei guardrail (CacheVersion, bridge bidirezionale).
import glob
import os
import re
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
ASSETS = os.path.join(ROOT, 'unity-project/Assets')


def read(path):
    with open(os.path.join(ROOT, path), encoding='utf-8', errors='replace') as f:
        return f.read()


ADAPTER = read('unity-project/Assets/City/Scripts/Interior/Living/CityLivingAssets.cs')
DECORATOR = read('unity-project/Assets/City/Scripts/Interior/Living/DollhouseInteriorDecorator.cs')
VEGETATION = read('unity-project/Assets/City/Scripts/OSM/VegetationPlacer.cs')
BRIDGE = read('unity-project/Assets/City/Scripts/Diagnostics/VegetationFeatureBridge.cs')
CITY = read('unity-project/Assets/City/Scripts/OSM/CityLivingBuildings.cs')
HOUSES = read('unity-project/Assets/City/Scripts/Interior/Visit/HouseInteriorState.cs')
IPC = read('app/src/main/java/com/intelligame/huntix/bridge/UnityIpc.kt')
ANDROID = read('app/src/main/java/com/intelligame/huntix/bridge/Bridge.kt')
MANIFEST = read('unity-project/Packages/manifest.json')
LINK = read('unity-project/Assets/AddressableAssetsData/link.xml')
TILE_CLIENT = read('unity-project/Assets/City/Scripts/OSM/TileClient.cs')
NOTICES = read('THIRD_PARTY_NOTICES.md')
LICENSES = read('unity-project/Assets/ThirdPartyLicenses.md')

SOURCES = {
    'dollhouse': 'unity-project/Assets/LowPolyInteriorsFree',
    'traffic': 'unity-project/Assets/Tarbo-CITY-TrafficLights',
    'bench': 'unity-project/Assets/WoodenParkBench',
    'cartoon': 'unity-project/Assets/ithappy/Cartoon_City_Free',
    'diner': 'unity-project/Assets/RetroDiner',
    'fastfood': 'unity-project/Assets/Brick Project Studio',
    'tavern': 'unity-project/Assets/Low Poly Tarvern Pack',
}
WRAPPERS = {
    'dollhouse': 'unity-project/Assets/Resources/CityLiving/Dollhouse',
    'traffic': 'unity-project/Assets/Resources/CityLiving/Traffic',
    'bench': 'unity-project/Assets/Resources/CityLiving/Bench',
    'cartoon': 'unity-project/Assets/Resources/CityLiving/Cartoon',
    'diner': 'unity-project/Assets/Resources/CityLiving/Shops/RetroDiner',
    'fastfood': 'unity-project/Assets/Resources/CityLiving/Shops/FastFood',
    'tavern': 'unity-project/Assets/Resources/CityLiving/Shops/Tavern',
}
STORE_DECORATOR = read(
    'unity-project/Assets/City/Scripts/Interior/Living/StoreAssetDecorator.cs')
GENERATOR = read('unity-project/Assets/City/Scripts/Interior/InteriorGenerator.cs')
PROPS = read('unity-project/Assets/City/Scripts/Environment/PropSpawner.cs')


class TestAssetStoreImport(unittest.TestCase):
    def test_sorgenti_store_importate(self):
        dollhouse = os.path.join(ROOT, SOURCES['dollhouse'])
        self.assertGreaterEqual(len(glob.glob(os.path.join(dollhouse, 'Prefabs/**/*.prefab'),
                                              recursive=True)), 300)
        self.assertGreaterEqual(len(glob.glob(os.path.join(dollhouse, 'Models/**/*.fbx'),
                                              recursive=True)), 300)
        self.assertTrue(os.path.isfile(os.path.join(ROOT, SOURCES['traffic'],
            'Prefabs/Props/Road/TB_CITY_Prop_TrafficLight_A_White.prefab')))
        self.assertTrue(os.path.isfile(os.path.join(ROOT, SOURCES['bench'],
            'Prefabs/WoodenParkBench.prefab')))
        cartoon = os.path.join(ROOT, SOURCES['cartoon'])
        self.assertGreaterEqual(len(glob.glob(os.path.join(cartoon,
            'Prefabs/**/*.prefab'), recursive=True)), 70)
        # I tre unitypackage annidati di conversione pipeline non sono importati.
        self.assertEqual(glob.glob(os.path.join(cartoon, '**/*.unitypackage'),
                                   recursive=True), [])
        # I tre locali FREE: sorgenti reali importate, senza script né PDF.
        diner = os.path.join(ROOT, SOURCES['diner'])
        fastfood = os.path.join(ROOT, SOURCES['fastfood'])
        tavern = os.path.join(ROOT, SOURCES['tavern'])
        self.assertGreaterEqual(len(glob.glob(os.path.join(diner,
            '**/*.prefab'), recursive=True)), 20)
        self.assertGreaterEqual(len(glob.glob(os.path.join(fastfood,
            '**/*.prefab'), recursive=True)), 180)
        self.assertGreaterEqual(len(glob.glob(os.path.join(tavern,
            '**/*.prefab'), recursive=True)), 30)
        for folder in (diner, fastfood, tavern):
            self.assertEqual(glob.glob(os.path.join(folder, '**/*.cs'),
                                       recursive=True), [])
            self.assertEqual(glob.glob(os.path.join(folder, '**/*.pdf'),
                                       recursive=True), [])

    def test_prefab_wrapper_con_meta_propri(self):
        expected = {'dollhouse': 10, 'traffic': 1, 'bench': 1,
                    'diner': 10, 'fastfood': 10, 'tavern': 10}
        for kind, count in expected.items():
            folder = os.path.join(ROOT, WRAPPERS[kind])
            prefabs = glob.glob(os.path.join(folder, '*.prefab'))
            self.assertEqual(len(prefabs), count, kind)
            for prefab in prefabs:
                self.assertTrue(os.path.isfile(prefab + '.meta'), prefab)
                meta = open(prefab + '.meta', encoding='utf-8').read()
                self.assertRegex(meta, r'(?m)^guid: [0-9a-fA-F]{32}$', prefab)
        cartoon = os.path.join(ROOT, WRAPPERS['cartoon'])
        for group, count in (('Buildings', 4), ('Props', 5)):
            prefabs = glob.glob(os.path.join(cartoon, group, '*.prefab'))
            self.assertEqual(len(prefabs), count, group)
            for prefab in prefabs:
                self.assertTrue(os.path.isfile(prefab + '.meta'), prefab)

    def test_guid_unici_in_tutto_il_progetto(self):
        guids = {}
        for meta in glob.glob(os.path.join(ASSETS, '**/*.meta'), recursive=True):
            text = open(meta, encoding='utf-8', errors='ignore').read(4096)
            match = re.search(r'^guid:\s*([0-9a-fA-F]{32})', text, re.M)
            if not match:
                continue
            guid = match.group(1).lower()
            self.assertNotIn(guid, guids, 'GUID duplicato: ' + guid)
            guids[guid] = meta
        self.assertGreater(len(guids), 8000)

    def test_configurazione_progetto_intatta(self):
        # Il pacchetto Traffic conteneva un manifest propria: non importata.
        self.assertIn('"com.unity.render-pipelines.universal": "14.0.11"', MANIFEST)
        self.assertIn('"com.unity.xr.arfoundation": "5.1.3"', MANIFEST)
        self.assertNotIn('com.unity.collab-proxy', MANIFEST)
        self.assertNotIn('1.14.9', MANIFEST)
        self.assertTrue(LINK.startswith('<linker>'))
        self.assertIn('Cinemachine.CinemachineBrain', LINK)
        self.assertIn('</linker>', LINK)

    def test_cache_version_non_bumpato(self):
        self.assertIn('public const int CacheVersion = 5;', TILE_CLIENT)
        self.assertNotIn('CacheVersion = 6', TILE_CLIENT)

    def test_adapter_additivo_e_fallback(self):
        for folder in ('DollhouseFolder', 'TrafficFolder', 'BenchFolder'):
            self.assertIn('Resources.LoadAll<GameObject>(' + folder + ')', ADAPTER)
        self.assertIn('Resources.LoadAll<GameObject>(CartoonFolder + "Props/")', ADAPTER)
        self.assertIn('Resources.LoadAll<GameObject>(CartoonFolder + "Buildings/")', ADAPTER)
        self.assertIn('Resources.LoadAll<GameObject>(DinerFolder)', ADAPTER)
        self.assertIn('Resources.LoadAll<GameObject>(FastFoodFolder)', ADAPTER)
        self.assertIn('Resources.LoadAll<GameObject>(TavernFolder)', ADAPTER)
        self.assertIn('public static GameObject ShopPrefab(string group, string hint)', ADAPTER)
        self.assertIn('public static GameObject PlaceModel(', ADAPTER)
        self.assertIn('BuildFallbackSignal', ADAPTER)
        self.assertIn('BuildFallbackBench', ADAPTER)
        # Il palo-insegna resta il fallback del semaforo; la panchina ha un
        # fallback dedicato. Entrambe le strade restano attive senza import.
        self.assertIn('GameObject.CreatePrimitive(PrimitiveType.Cylinder)', VEGETATION)
        self.assertIn('CityLivingAssets.TrafficPrefab()', VEGETATION)
        self.assertIn('BuildFallbackBench', VEGETATION)
        # I kit Kenney/Quaternius e la città viva restano attivi.
        self.assertIn('UseQuaternius', read(
            'unity-project/Assets/City/Scripts/OSM/BuildingPlacer.cs'))
        self.assertIn('BridgeEvent = "CityLivingBuildingsChanged"', CITY)

    def test_riflesso_uova_una_tantum_con_luogo(self):
        self.assertIn('NoteImported("dollhouse"', DECORATOR)
        self.assertIn('NoteImported(\n                            "bench"', VEGETATION)
        self.assertIn('NoteImported(\n                        "traffic"', VEGETATION)
        self.assertIn('NoteImported(\n                    "cartoon", pos + Vector3.up * 1f)', VEGETATION)
        self.assertIn('PlaceCartoon(parent, "Fountain", center', VEGETATION)
        self.assertIn('PlaceCartoon(parent, "Bus_Stop",', VEGETATION)
        self.assertIn('CityLivingAssets.CartoonPrefab(hint)', VEGETATION)
        self.assertIn('GetComponentsInChildren<Collider>()', VEGETATION)
        self.assertIn('GetComponentsInChildren<Light>()', VEGETATION)
        self.assertIn('"store-asset->" + kind', ADAPTER)
        self.assertIn('FeatureEggHidden', ADAPTER)
        self.assertIn('GrantVegetationEgg(key, nome, at,', ADAPTER)
        self.assertIn('"città→arredo→" + kind + "→via OSM"', ADAPTER)
        self.assertIn('_eggs.Add(kind)', ADAPTER)
        self.assertIn('VegetationFeatureBridge.MarkEgg(key)', ADAPTER)
        # Il canale e il bridge dei toggle esistenti non cambiano.
        self.assertIn('UnityBridge.SendMessageToAndroid("VegetationFeatureChanged"', BRIDGE)
        self.assertIn('"VegetationFeatureChanged" -> handleVegetationFeatureChanged', ANDROID)
        self.assertIn('"VegetationFeatureChanged"', IPC)

    def test_bridge_degli_switch_che_governano_gli_asset(self):
        # Gli arredi vivono dentro i toggle gia' bridgeati: visita case per i
        # mobili, Citta Gioco per le case, vegetazione per semafori/panchine.
        self.assertIn('BridgeEvent = "HouseVisitChanged"', HOUSES)
        self.assertIn('UnityBridge.SendMessageToAndroid(BridgeEvent', HOUSES)
        self.assertIn('"HouseVisitChanged" ->', ANDROID)
        self.assertIn('"HouseVisitChanged"', IPC)
        self.assertIn('BridgeEvent = "CityLivingBuildingsChanged"', CITY)
        self.assertIn('"CityLivingBuildingsChanged" ->', ANDROID)
        self.assertIn('RestoreFromAndroid(bool on)', CITY)

    def test_negozi_free_interno_esterno_e_uova(self):
        # Interno: i tre kit REALI sono classificati per tipologia OSM.
        for kind in ('tavern-store', 'diner-store', 'fastfood-store',
                     'farmacia-store'):
            self.assertIn('"' + kind + '"', STORE_DECORATOR)
        self.assertIn('new Slot("tavern", "Bar Counter"', STORE_DECORATOR)
        self.assertIn('new Slot("diner", "Dinner_Table"', STORE_DECORATOR)
        self.assertIn('new Slot("fastfood", "FFK_CounterTable_01_01"',
                      STORE_DECORATOR)
        self.assertIn('new Slot("dollhouse", "fridge"', STORE_DECORATOR)
        self.assertIn('CityLivingAssets.PlaceModel(', STORE_DECORATOR)
        self.assertIn('CityLivingAssets.NoteImported(eggs[i], at)',
                      STORE_DECORATOR)
        # I contenitori uovo canonici restano riconosciuti da ContainerEgg.
        for name in ('CassettoTavernaStore', 'FrigoRistoranteStore',
                     'FrigoFarmaciaStore', 'ArmadioFarmaciaStore'):
            self.assertIn(name, STORE_DECORATOR)
        self.assertIn('StoreAssetDecorator.Decorate(parent, type,',
                      GENERATOR)
        # Esterno: prop reale spostato di lato, senza collider e senza
        # bloccare la porta (solo POI solidi).
        self.assertIn('StoreAssetDecorator.PlaceExteriorProp(', PROPS)
        self.assertIn('rot * Vector3.right) * 1.15f', STORE_DECORATOR)
        self.assertIn('if (solid && (kind == InteractableProp.Kind.Cafe',
                      PROPS)
        self.assertIn('NoteImported(pharmacy ? "farmacia-store"',
                      STORE_DECORATOR)
        # Il riflesso uova usa solo il canale già bridgeato.
        for label in ('Uovo del ristorante', 'Uovo del fast food',
                      'Uovo della taverna', 'Uovo della farmacia'):
            self.assertIn(label, ADAPTER)
        self.assertIn('"città→negozio→" + kind + "→via OSM"', ADAPTER)

    def test_stadio_di_calcio_senza_giocatori_in_circolo(self):
        builder = read('unity-project/Assets/City/Scripts/Events/'
                       'FootballStadiumBuilder.cs')
        director = read('unity-project/Assets/City/Scripts/Events/VenueDirector.cs')
        # Il vecchio palazzetto da pallamano KCISA e' stato rimosso del tutto.
        self.assertFalse(os.path.exists(os.path.join(ROOT,
            'unity-project/Assets/HandballStadium')))
        self.assertFalse(os.path.exists(os.path.join(ROOT,
            'unity-project/Assets/Resources/EventVenues/KcisaStadium')))
        self.assertFalse(os.path.exists(os.path.join(ROOT,
            'unity-project/Assets/City/Scripts/Events/KcisaStadiumBuilder.cs')))
        # Nuovo stadio: quattro lati completi con il pack CC0 football.
        self.assertIn('HuntixVenuePack.Get(Folder, name)', builder)
        self.assertIn('VenueMaterials.Apply(go)', builder)
        self.assertIn('FootballStadiumBuilder.Build(root.transform)', director)
        for name in ('ThreeLevelStandingTerrace', 'ThreeRowSeatedStandBay',
                     'CantileverStandRoofBay', 'FullSizeOpenNetSoccerGoal',
                     'FourLampFloodlightMast', 'ClubNeutralElevatedScoreboard'):
            self.assertIn(name, builder)
        self.assertNotIn('SpawnPlayer(', director)
        self.assertNotIn('GiocatoreAnimato', director)
        self.assertNotIn('sim.AddActor(go, false', director)
        self.assertIn('"stadio-ingresso"', director)
        self.assertIn('"stadio-tribuna"', director)
        self.assertIn('"stadio-centro-campo"', director)
        fbx = glob.glob(os.path.join(ROOT,
            'unity-project/Assets/Resources/EventVenues/stadium/*.fbx'))
        self.assertEqual(len(fbx), 34)
        # I due campi erano corrotti (mesh NaN) e sono stati rigenerati.
        for name in ('Pitch.fbx', '105By68MMarkedSoccerPitch.fbx'):
            path = os.path.join(ROOT,
                'unity-project/Assets/Resources/EventVenues/stadium', name)
            self.assertGreater(os.path.getsize(path), 100_000, name)

    def test_note_licenze_aggiornate(self):
        for doc in (NOTICES, LICENSES):
            for asset_id in ('411314', '154053', '348356', '328170',
                             '391942', '239419', '394336'):
                self.assertIn(asset_id, doc)
            self.assertIn('unity.com/legal/as-terms', doc)
        self.assertNotIn('**Non importati**: A DOLLHOUSE', NOTICES)
        self.assertNotIn('Nessun file di questi asset è redistribuito', LICENSES)
        self.assertIn('Assets/LowPolyInteriorsFree/', LICENSES)
        self.assertIn('Assets/Tarbo-CITY-TrafficLights/', LICENSES)
        self.assertIn('Assets/WoodenParkBench/', LICENSES)
        self.assertIn('Assets/ithappy/Cartoon_City_Free/', LICENSES)


if __name__ == '__main__':
    unittest.main()
