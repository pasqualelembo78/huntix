#!/usr/bin/env python3
"""Static regression checks for the Unreal world builder."""

import os
import unittest


ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as handle:
        return handle.read()


class TestUnrealWorldBuilderAssets(unittest.TestCase):
    def test_character_has_airborne_recovery_watchdog(self):
        source = read("unreal/Source/Huntix/Private/HuntixCharacter.cpp")
        header = read("unreal/Source/Huntix/Public/HuntixCharacter.h")
        self.assertIn("AirborneElapsed", header)
        self.assertIn("[Ground] RECOVERY watchdog", source)
        self.assertIn("AirborneElapsed >= 6.f", source)

    def test_traversal_is_disabled_under_indoor_ceilings(self):
        source = read("unreal/Source/Huntix/Private/HuntixCharacter.cpp")
        self.assertIn("CeilingStart", source)
        self.assertIn("bInsideStarterHouse", source)
        self.assertIn("[Traversal] blocked indoor ceilingZ=", source)

    def test_real_tree_mesh_replaces_engine_cone_and_cylinder(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("/Game/KenneyNature/tree_default.tree_default", source)
        self.assertIn("Trees->SetStaticMesh(TreeMeshAsset.Object)", source)
        self.assertNotIn("Trees->SetStaticMesh(ConeMesh.Object)", source)
        self.assertNotIn("Trunks->AddInstance", source)

    def test_tree_instances_are_sized_and_grounded_from_mesh_bounds(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("TreeMesh->GetBounds()", source)
        self.assertIn("GroundZ - MeshMinZ * Scale", source)

    def test_junction_components_are_actor_owned_and_rebuilt_across_tiles(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        header = read("unreal/Source/Huntix/Public/HuntixWorldBuilder.h")
        self.assertIn("TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RoadCrossroads", header)
        self.assertIn("TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RoadIntersections", header)
        self.assertIn("TObjectPtr<UHierarchicalInstancedStaticMeshComponent> RoadEnds", header)
        self.assertIn("for (const FHuntixTileGeo& JunctionGeo : Tiles->GetLoadedGeos())", source)
        self.assertNotIn("static UHierarchicalInstancedStaticMeshComponent* CrossComp", source)

    def test_real_traffic_meshes_are_selected(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("Vehicles->SetStaticMesh(SedanMeshAsset.Object)", source)
        self.assertIn("Vehicles->SetStaticMesh(SuvMeshAsset.Object)", source)
        self.assertNotIn("Vehicles->SetStaticMesh(CubeMesh.Object)", source)
        self.assertIn("VehicleMesh->GetBounds()", source)
        self.assertIn("VehicleInstanceScale", source)

    def test_real_sidewalk_mesh_and_vegetation_instances_are_used(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        header = read("unreal/Source/Huntix/Public/HuntixWorldBuilder.h")
        self.assertIn("Sidewalk_Straight_3m.Sidewalk_Straight_3m", source)
        self.assertIn("Bushes = MakeISM", source)
        self.assertIn("Grass = MakeISM", source)
        self.assertIn("BushBatch", source)
        self.assertIn("GrassBatch", source)
        self.assertIn("TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Bushes", header)
        self.assertIn("TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Grass", header)

    def test_road_segments_overlap_and_sidewalks_join_at_nodes(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("const float PieceLen = Length + Width * 100.f", source)
        self.assertIn("(Length + 250.f) / SideExt.X", source)

    def test_roadside_vegetation_uses_distance_sampling_and_reports_counts(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("constexpr float GrassSpacing = 1800.f", source)
        self.assertIn("constexpr float BushSpacing = 6500.f", source)
        self.assertNotIn("Hash % 7", source)
        self.assertNotIn("Hash % 29", source)
        self.assertIn("vegetationRoad=(grass:%d bush:%d)", source)
        self.assertIn("grass=%d bushes=%d", source)

    def test_road_and_foliage_assets_are_logged_at_runtime(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("size=%.0fx%.0fx%.0f grass=%s bush=%s", source)

    def test_park_foliage_is_clipped_to_osm_polygon_and_uses_dem_height(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("bool PointInPolygon(", source)
        self.assertIn("PointInPolygon(Candidate, ParkLocalPolygon)", source)
        self.assertIn("const float StepM = FMath::Clamp(", source)
        self.assertIn("ElevationAt(SampleLat, SampleLng) * 100.f", source)
        self.assertIn("parkVeg=(grass:%d bush:%d)", source)

    def test_surface_fallbacks_are_tinted_and_all_building_slots_are_replaced(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("MakeColor(TerrainMaterial, GrassBase", source)
        self.assertIn("MakeColor(RoadMaterial, RoadBase", source)
        self.assertIn("ApplyBuildingPalette", source)
        self.assertIn("Mesh->GetStaticMaterials()", source)
        self.assertIn("Component->SetMaterial(Index, Material)", source)
        self.assertIn("BuildingGlassMaterial", source)
        self.assertIn("BuildingAccentMaterials.IsValidIndex", source)

    def test_fog_is_not_washing_out_the_mobile_scene(self):
        source = read("unreal/Source/Huntix/Private/HuntixGameMode.cpp")
        self.assertIn("SetFogDensity(0.00035f)", source)
        self.assertIn("SetStartDistance(4500.f)", source)

    def test_building_fallback_does_not_use_cube_meshes(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("nessun cubo sostitutivo definitivo", source)
        self.assertIn("UStaticMesh* BSmall = SmallBld.Succeeded() ? SmallBld.Object.Get() : nullptr", source)

    def test_referenced_kenney_assets_are_in_content(self):
        paths = (
            "unreal/Content/KenneyNature/tree_default.uasset",
            "unreal/Content/KenneyRoads/road-crossroad.uasset",
            "unreal/Content/KenneyRoads/road-intersection.uasset",
            "unreal/Content/KenneyRoads/road-end.uasset",
            "unreal/Content/KenneyVehicles/sedan.uasset",
            "unreal/Content/KenneyVehicles/suv.uasset",
            "unreal/Content/KenneyNature/plant_bush.uasset",
            "unreal/Content/DowntownKit/Meshes/Sidewalk_Straight_3m.uasset",
            "unreal/Content/Huntix/Vegetation/Meshes/Natura/Grass_Clump_Small.uasset",
        )
        for path in paths:
            self.assertTrue(os.path.isfile(os.path.join(ROOT, path)), path)

    def test_fog_change_remains_in_current_base_branch(self):
        source = read("unreal/Source/Huntix/Private/HuntixGameMode.cpp")
        self.assertIn("SetFogDensity(0.00035f)", source)
        self.assertIn("SetStartDistance(4500.f)", source)


if __name__ == "__main__":
    unittest.main()
