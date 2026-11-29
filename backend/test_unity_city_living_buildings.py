#!/usr/bin/env python3
# Test statici degli edifici reali differenziati della città viva: kit CC0
# importato integralmente, 12 prefab con mesh/texture vere, ponte bidirezionale
# Android, riflesso uova con posizione, conservazione dei sistemi esistenti.
import os
import re
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))


def read(path):
    with open(os.path.join(ROOT, path), encoding='utf-8', errors='replace') as f:
        return f.read()


CATALOG = read('unity-project/Assets/City/Scripts/OSM/CityLivingBuildings.cs')
PLACER = read('unity-project/Assets/City/Scripts/OSM/BuildingPlacer.cs')
MENU = read('unity-project/Assets/City/Scripts/UI/HamburgerMenu.cs')
MANAGER = read('unity-project/Assets/Scripts/Core/GameManager.cs')
BRIDGE = read('app/src/main/java/com/intelligame/huntix/bridge/Bridge.kt')
IPC = read('app/src/main/java/com/intelligame/huntix/bridge/UnityIpc.kt')
ACTIVITY = read('app/src/main/java/com/intelligame/huntix/bridge/BridgeActivity.java')
SETUP = read('unity-project/Assets/Editor/CityLivingBuildingsSetup.cs')

KIT = os.path.join(ROOT, 'unity-project/Assets/Resources/CityLiving/Kit')
BUILDINGS = os.path.join(ROOT, 'unity-project/Assets/Resources/CityLiving/Buildings')

TYPES = ['Casa', 'Bar', 'Pizzeria', 'Panificio', 'Scuola', 'Ospedale',
         'Cinema', 'Dentista', 'Officina', 'SalaGiochi', 'Scommesse',
         'Autorimessa']


class TestEdificiReali(unittest.TestCase):
    def test_kit_cc0_importato_integro(self):
        models = os.path.join(KIT, 'Models')
        textures = os.path.join(KIT, 'Textures')
        source = os.path.join(KIT, 'Source')
        self.assertGreaterEqual(len([f for f in os.listdir(models) if f.endswith('.fbx')]), 150)
        self.assertGreaterEqual(len([f for f in os.listdir(textures) if f.endswith('.png')]), 30)
        self.assertTrue(os.path.isdir(os.path.join(source, 'glTF')))
        self.assertTrue(os.path.isfile(os.path.join(KIT, 'License_Standard.txt')))
        license_text = read('unity-project/Assets/Resources/CityLiving/Kit/License_Standard.txt')
        self.assertIn('CC0 1.0 Universal', license_text)

    def test_dodici_prefab_reali_differenziati(self):
        # GUID dei FBX reali del kit: i prefab li referenziano come PrefabInstance
        # (m_SourcePrefab), non con un campo m_Mesh inline come le mesh procedurali.
        kit_models = os.path.join(KIT, 'Models')
        kit_guids = {}
        for name in os.listdir(kit_models):
            if not name.endswith('.fbx.meta'):
                continue
            meta = read('unity-project/Assets/Resources/CityLiving/Kit/Models/' + name)
            match = re.search(r'^guid: (\w+)', meta, re.M)
            if match:
                kit_guids[match.group(1)] = name[:-len('.fbx.meta')]
        self.assertGreaterEqual(len(kit_guids), 150)

        for kind in TYPES:
            path = 'unity-project/Assets/Resources/CityLiving/Buildings/' + kind + '.prefab'
            self.assertTrue(os.path.isfile(os.path.join(ROOT, path)), kind)
            prefab = read(path)
            self.assertIn('Insegna_' + kind, prefab, kind)
            sources = re.findall(
                r'm_SourcePrefab: \{fileID: \d+, guid: (\w+), type: 3\}', prefab)
            self.assertGreaterEqual(len(sources), 4, kind)
            models = set(kit_guids.get(guid, '?') for guid in sources)
            self.assertNotIn('?', models, kind)
            # Ogni edificio ha un volume reale del kit più porte/finestre/dettagli.
            self.assertTrue(any(n.startswith('Building_') for n in models), kind)
        self.assertIn('Building_Small_1', SETUP)
        self.assertIn('Building_Medium_2_001', SETUP)
        self.assertIn('Building_Large_2', SETUP)
        self.assertIn('T_RedBrick_BaseColor', SETUP)
        self.assertIn('Universal Render Pipeline/Lit', SETUP)
        # Nessun cubo primitive: gli edifici sono modelli del kit, non fallback.
        self.assertNotIn('CreatePrimitive', SETUP)

    def test_catalogo_deterministico_e_additivo(self):
        self.assertIn('Resources.Load<GameObject>("CityLiving/Buildings/" + kind)', CATALOG)
        self.assertIn('PickIndex(b)', CATALOG)
        self.assertIn('Hash(b.id)', CATALOG)
        self.assertIn('VisitInteriorRegistry.IsConfigured(b.id)', CATALOG)
        self.assertIn('TryPick(b, out variantKind', PLACER)
        self.assertIn('prefabVia = "CityLiving:" + variantKind', PLACER)
        self.assertIn('SuggestedHeight(variantKind, w, d, h)', PLACER)
        # I percorsi storici restano: Kenney e Quaternius non cancellati.
        self.assertIn('bool useQ = City.UI.CityStyle.UseQuaternius', PLACER)
        self.assertIn('LoadKenney(folder, prefabName)', PLACER)
        self.assertIn('Edifici reali: On', MENU)

    def test_interni_coerenti_con_la_tipologia(self):
        self.assertIn('forcedInterior', PLACER)
        self.assertIn('variantInterior) ', PLACER)
        self.assertIn('string.IsNullOrEmpty(variantInterior) ? MapInteriorType(b.t) : variantInterior', PLACER)
        self.assertIn(
            'entranceComp.buildingName = CityLivingBuildings.Label(variantKind, b.id)',
            PLACER)

    def test_bridge_bidirezionale(self):
        self.assertIn('BridgeEvent = "CityLivingBuildingsChanged"', CATALOG)
        self.assertIn('UnityBridge.SendMessageToAndroid(BridgeEvent, json)', CATALOG)
        self.assertIn('RestoreFromAndroid(bool on)', CATALOG)
        self.assertIn('"CityLivingBuildingsChanged"', IPC)
        self.assertIn('"CityLivingBuildingsChanged" -> handleCityLivingBuildingsChanged(jsonData)', BRIDGE)
        self.assertIn('putBoolean("city_living_buildings", on)', BRIDGE)
        self.assertIn('j.put("cityLivingBuildings", cityLivingBuildings)', ACTIVITY)
        self.assertIn('City.OSM.CityLivingBuildings.RestoreFromAndroid(on)', MANAGER)

    def test_riflesso_uova_con_luogo_e_coordinate(self):
        self.assertIn('PlaceRoot = "città→edifici→"', CATALOG)
        self.assertIn('VegetationFeatureBridge.MarkEgg(key)', CATALOG)
        self.assertIn('GrantVegetationEgg(key,', CATALOG)
        self.assertIn('NoteSpawned(variantKind, b, inst.transform.position)', PLACER)
        self.assertIn('city-living egg=%s', CATALOG)
        # Nessun bump del CacheVersion: formato geo/graph invariato.
        self.assertNotIn('CacheVersion', CATALOG)


if __name__ == '__main__':
    unittest.main()
