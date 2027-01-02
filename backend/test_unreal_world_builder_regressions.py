#!/usr/bin/env python3
"""Static regression checks for the Unreal world builder."""

import os
import sys
import unittest


ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as handle:
        return handle.read()


class TestUnrealWorldBuilderAssets(unittest.TestCase):
    def test_backend_rejects_zero_or_dummy_dem_grids(self):
        dem_source = read("backend/preprocessing/dem.py")
        tile_server = read("backend/traffic/tile_server.py")
        dem_warm = read("backend/preprocessing/dem_warm.py")
        self.assertIn("def valid_elevation_grid", dem_source)
        self.assertIn("max(values) - min(values) < 0.25", dem_source)
        self.assertIn("return []", dem_source)
        self.assertIn("dem.valid_elevation_grid(grid, nrow * ncol)", tile_server)
        self.assertIn("DEM reale non disponibile", dem_warm)

    def test_valid_elevation_grid_runtime_rejects_flat_grid(self):
        sys.path.insert(0, os.path.join(ROOT, "backend", "preprocessing"))
        import dem
        zeros = [0.0] * 16
        flat_sea = [12.0] * 16
        real_hills = [100.0 + (i % 4) * 25.0 for i in range(16)]
        self.assertFalse(dem.valid_elevation_grid(zeros, 16))
        self.assertFalse(dem.valid_elevation_grid(flat_sea, 16))
        self.assertTrue(dem.valid_elevation_grid(real_hills, 16))

    def test_world_geometry_requires_real_dem_before_using_elevation(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("Tiles != nullptr && Tiles->HasElevationAt(Lat, Lng)", source)
        self.assertIn("auto HasElevationAt = [&]", source)
        self.assertIn("if (!HasElevationAt(P0.Lat, P0.Lng) ||", source)
        self.assertIn("if (!HasElevationAt(Lat, Lng)", source)
        self.assertIn("if (!HasElevationAt(R.Points[0].Lat", source)
        self.assertIn("if (!HasElevationAt(SampleLat, SampleLng)) continue", source)
        self.assertIn("if (!HasElevationAt(Tree.Lat, Tree.Lng)) continue", source)

    def test_missing_dem_grid_is_rejected_instead_of_flat_zero_terrain(self):
        builder = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        tile_header = read("unreal/Source/Huntix/Public/HuntixTileSubsystem.h")
        tile_cpp = read("unreal/Source/Huntix/Private/HuntixTileSubsystem.cpp")
        character = read("unreal/Source/Huntix/Private/HuntixCharacter.cpp")
        self.assertIn("terreno SKIP key=%s ele=%d rows=%d cols=%d values=%d", builder)
        self.assertIn("bool UHuntixTileSubsystem::HasElevationAt", tile_cpp)
        self.assertIn("bool HasElevationAt(double Lat, double Lng) const", tile_header)
        self.assertIn("&& Tiles->HasElevationAt(RefLat, RefLng)", character)
        self.assertIn("&& Tiles->HasElevationAt(Lat, Lng)", character)

    def test_traffic_is_reset_before_seeding_incremental_rebuild(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("void AHuntixWorldBuilder::SeedTraffic", source)
        self.assertIn("TrafficLanes.Reset()", source)
        self.assertIn("TrafficVehicles.Reset()", source)
        self.assertIn("ISM->ClearInstances()", source)

    def test_roads_are_clipped_from_starter_house_and_neighbor_footprints(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("SegmentCrossesStarterFootprint", source)
        self.assertIn("HuntixPlaces::StarterHouseHalfWidthM", source)
        self.assertIn("SegmentLength / 2.0f", source)
        self.assertIn("if (SegmentCrossesStarterFootprint(PieceGeoA, PieceGeoB))", source)
        self.assertNotIn("SegmentCrossesStarterFootprint(P0, P1)", source)
        self.assertIn("MaxRoadPieceLengthCm", source)

    def test_dem_house_footprint_is_cut_out_and_blended(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("CutoutElevationMeters = MaxHouseDem - 1.0", source)
        self.assertIn("DX <= 15.5f && DY <= 10.5f", source)
        self.assertIn("FMath::Max(DX - 13.0f, 0.f) / 2.5f", source)
        self.assertIn("FMath::Lerp(\n\t\t\t\t\t\tCutoutElevationMeters, Elevation, Blend)", source)
        self.assertIn("Terrain->CreateMeshSection_LinearColor", source)

    def test_dem_collision_cooks_async_with_character_dem_fallback(self):
        builder = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        character = read("unreal/Source/Huntix/Private/HuntixCharacter.cpp")
        self.assertIn("Terrain->bUseAsyncCooking = true", builder)
        self.assertIn("Tiles->GetElevationAt(Lat, Lng) * 100.0", character)
        self.assertIn("if (!bHasGround)", character)
        self.assertIn("TracePhysicalFloor(Loc, HalfHeight", character)

    def test_ground_trace_tolerates_terrain_boundary_without_widening_other_surfaces(self):
        character = read("unreal/Source/Huntix/Private/HuntixCharacter.cpp")
        self.assertIn("constexpr float TerrainStepTolerance = 10.f", character)
        self.assertIn("IsTerrain(Hit) ? TerrainStepTolerance : 0.f", character)
        self.assertIn("if (Hit.ImpactPoint.Z > HitMaxZ) continue", character)

    def test_pending_road_batches_are_invalidated_by_generation(self):
        header = read("unreal/Source/Huntix/Public/HuntixWorldBuilder.h")
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("uint32 Generation = 0", header)
        self.assertIn("uint32 RoadBuildGeneration = 0", header)
        self.assertIn("const uint32 GenerationAtStart = RoadBuildGeneration", source)
        self.assertIn("B.Generation != RoadBuildGeneration", source)
        self.assertIn(
            "{Roads, MoveTemp(RoadBatch), RoadBuildGeneration, RoadProbeTransformIndex}",
            source,
        )

    def test_incremental_road_queue_reports_progress_and_rendered_probe(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        header = read("unreal/Source/Huntix/Public/HuntixWorldBuilder.h")
        self.assertIn("ProbeTransformIndex = INDEX_NONE", header)
        self.assertIn("[Strade] progress generation=%u added=%d/%d", source)
        self.assertIn("[Strade] probe prepared index=%d", source)
        self.assertIn("[Strade] probe rendered index=%d", source)
        self.assertIn("GetInstanceTransform(ProbeInstanceIndex, ActualTransform, true)", source)
        self.assertIn("hasDem=%d demDelta=%.1f", source)
        self.assertIn(
            "newRoad=%d newSidewalk=%d newLines=%d newGrass=%d newBush=%d",
            source,
        )

    def test_road_render_diagnostic_uses_visible_static_mesh_markers(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        header = read("unreal/Source/Huntix/Public/HuntixWorldBuilder.h")
        self.assertNotIn("RoadProbeForwardMarker", header)
        self.assertNotIn("RoadProbeForwardMarker", source)
        self.assertIn("RoadProbeRoadMarker", header)
        self.assertIn("SetProbeColor(RoadProbeRoadMarker", source)
        self.assertIn("SetWorldLocation(RoadMarkerWorld)", source)
        self.assertIn("SetVisibility(true, true)", source)
        self.assertIn("[Strade] render markers: road=", source)

    def test_static_road_control_matches_hism_mesh(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        header = read("unreal/Source/Huntix/Public/HuntixWorldBuilder.h")
        self.assertIn("RoadProbeStaticRoadControl", header)
        self.assertIn("RoadProbeStaticRoadControl->SetStaticMesh(Roads->GetStaticMesh())", source)
        self.assertIn("RoadProbeStaticRoadControl->SetMaterial(0, RoadMaterial)", source)
        self.assertIn("staticRoadControl=%d", source)

    def test_probe_position_has_static_and_hism_cube_controls(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        header = read("unreal/Source/Huntix/Public/HuntixWorldBuilder.h")
        self.assertIn("RoadProbeStaticCubeControl", header)
        self.assertIn("RoadProbeHismCubeControl", header)
        self.assertIn("SetProbeColor(RoadProbeStaticCubeControl", source)
        self.assertIn("SetProbeColor(RoadProbeHismCubeControl", source)
        self.assertIn("RoadProbeStaticCubeControl->SetWorldLocation(StaticCubeWorld)", source)
        self.assertIn("RoadProbeHismCubeControl->AddInstance(FTransform(", source)
        self.assertIn("hismInstances=%d", source)

    def test_road_probe_separates_mesh_and_material_visibility(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        header = read("unreal/Source/Huntix/Public/HuntixWorldBuilder.h")
        self.assertIn("RoadProbeDebugMaterialControl", header)
        self.assertIn("RoadProbeRoadMaterialCubeControl", header)
        self.assertIn("SetProbeColor(RoadProbeDebugMaterialControl", source)
        self.assertIn(
            "RoadProbeRoadMaterialCubeControl->SetMaterial(0, RoadMaterial)",
            source,
        )
        self.assertIn("debugRoad=(%.1f,%.1f,%.1f)", source)
        self.assertIn("roadMaterialCube=(%.1f,%.1f,%.1f)", source)
        self.assertIn("RoadProbeDebugMaterialControl->SetStaticMesh(\n\t\t\t\t\t\t\t\tRoads->GetStaticMesh())", source)

    def test_road_pieces_and_verges_are_clipped_to_build_ring_and_dem(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("bOutsideBuildBounds", source)
        self.assertIn("HuntixGeo::ChunkIndex(PieceLat, PieceLng, PieceI, PieceJ)", source)
        self.assertIn("if (!InBuildRing(PieceI, PieceJ))", source)
        self.assertIn("if (!InBuildRing(SampleI, SampleJ)) continue;", source)
        self.assertIn("ToLocal(SampleLat, SampleLng,\n\t\t\t\t\t\t\t\tElevationAt(SampleLat, SampleLng) * 100.f)", source)
        self.assertIn("ElevationAt(SampleLat, SampleLng) * 100.f + RoadZ", source)
        self.assertIn("const int32 PieceCount = FMath::Max(1,", source)
        self.assertIn("bHasPieceInBuildRing", source)

    def test_road_curve_join_extensions_and_lateral_rotation(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("const float RoadStartJoinExtension = GetJoinExtension(Index - 1)", source)
        self.assertIn("const float RoadEndJoinExtension = GetJoinExtension(Index)", source)
        self.assertIn("FMath::Tan(FMath::Acos(TurnCos) * 0.5f)", source)
        self.assertIn("RoadStartJoinExtension * (125.f / HalfRoadWidth)", source)
        self.assertIn("SidePieceLength / SideExt.X", source)
        self.assertIn("SideStartExtension", source)
        self.assertIn("SideEndExtension", source)
        self.assertIn("PieceRotation.RotateVector(SideAcross)", source)
        self.assertIn("PieceRotation.RotateVector(FVector(0.f, 0.f, 11.5f))", source)
        self.assertIn("FMath::Atan2(PieceDelta.Z, PieceLength)", source)
        self.assertIn("RoadBatch.Add(FTransform(PieceRotation, RoadCenter", source)

    def test_road_mesh_instances_are_batched_into_ten_meter_pieces(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("constexpr float MaxRoadPieceLengthCm = 1000.f", source)
        self.assertIn(
            "FMath::Max(PieceLenCm, MaxRoadPieceLengthCm)",
            source,
        )

    def test_road_end_terminal_meshes_are_not_spawned_as_dense_wall_blocks(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("Le mesh di \"road end\" Kenney", source)
        self.assertIn("non creare geometria terminale aggiuntiva", source)
        self.assertNotIn("EndBatch.Add(FTransform(NodeRotation(N, true)", source)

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

    def test_road_segments_overlap_follow_dem_grade_and_surfaces_ignore_pawn(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("bOutsideBuildBounds", source)
        self.assertIn("HuntixGeo::ChunkIndex(PieceLat, PieceLng, PieceI, PieceJ)", source)
        self.assertIn("if (!InBuildRing(PieceI, PieceJ))", source)
        self.assertIn("if (!InBuildRing(SampleI, SampleJ)) continue;", source)
        self.assertIn("ToLocal(SampleLat, SampleLng,\n\t\t\t\t\t\t\t\tElevationAt(SampleLat, SampleLng) * 100.f)", source)
        self.assertIn("const float RoadStartJoinExtension = GetJoinExtension(Index - 1)", source)
        self.assertIn("const float RoadEndJoinExtension = GetJoinExtension(Index)", source)
        self.assertIn("FMath::Tan(FMath::Acos(TurnCos) * 0.5f)", source)
        self.assertIn("RoadStartJoinExtension * (125.f / HalfRoadWidth)", source)
        self.assertIn("SidePieceLength / SideExt.X", source)
        self.assertIn("for (UHierarchicalInstancedStaticMeshComponent* Surface :", source)
        self.assertIn("RoadIntersections.Get(), RoadEnds.Get()", source)
        self.assertIn("Surface->SetCollisionEnabled(ECollisionEnabled::QueryOnly)", source)
        self.assertIn("Surface->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore)", source)
        self.assertIn("FMath::Atan2(PieceDelta.Z, PieceLength)", source)
        self.assertIn("const int32 PieceCount = FMath::Max(1,", source)
        self.assertIn("ElevationAt(SampleLat, SampleLng) * 100.f + RoadZ", source)
        self.assertIn("RoadBatch.Add(FTransform(PieceRotation, RoadCenter", source)
        self.assertIn("SidewalkBatch.Add(FTransform(PieceRotation", source)
        self.assertIn("LineBatch.Add(FTransform(PieceRotation", source)
        self.assertIn("PieceRotation.RotateVector(SideAcross)", source)
        self.assertIn("PieceRotation.RotateVector(FVector(0.f, 0.f, 11.5f))", source)
        self.assertIn("grade=%.1f%% pitch=%.2f", source)
        self.assertIn("N.SlopeXZ += D.X * D.Z", source)
        self.assertIn("FVector2D(D.X, D.Y).IsNearlyZero()", source)
        self.assertIn("FRotationMatrix::MakeFromXZ(Forward, Normal)", source)
        self.assertIn("FTransform(NodeRotation(N, false)", source)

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
        self.assertIn("MakeColor(TerrainMaterial, TerrainBase", source)
        self.assertIn("MakeColor(RoadMaterial, RoadBase", source)
        self.assertIn("ApplyBuildingPalette", source)
        self.assertIn("Mesh->GetStaticMaterials()", source)
        self.assertIn("Component->SetMaterial(Index, Material)", source)
        self.assertIn("BuildingGlassMaterial", source)
        self.assertIn("BuildingAccentMaterials.IsValidIndex", source)

    def test_terrain_uses_dedicated_two_sided_material(self):
        source = read("unreal/Tools/make_huntix_materials.py")
        builder = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn('two_sided=False', source)
        self.assertIn('m.set_editor_property("two_sided", two_sided)', source)
        self.assertIn('make_world_surface("M_HuntixTerrain"', source)
        self.assertIn('0.0040, 0.95, two_sided=True)', source)
        self.assertIn('/Game/Huntix/Materials/M_HuntixTerrain.M_HuntixTerrain', builder)
        self.assertIn('if (TerrainBase == nullptr) TerrainBase = GrassBase', builder)
        self.assertIn('MakeColor(ParkMaterial, GrassBase', builder)

    def test_green_house_roads_use_consistent_road_height(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        character = read("unreal/Source/Huntix/Private/HuntixCharacter.cpp")
        self.assertIn("constexpr float RoadZ = 10.f", source)
        self.assertIn("bTerrainNearDem", character)
        self.assertIn("bInsideStarterHouse", character)

    def test_starter_house_elevation_samples_footprint_and_porch_densely(self):
        source = read("unreal/Source/Huntix/Private/HuntixGameMode.cpp")
        self.assertIn("OffsetX += 1.0", source)
        self.assertIn("OffsetY = -HalfY - 2.0", source)
        self.assertIn("GroundZ += 20.0", source)
        self.assertIn("samples=%d", source)

    def test_house_dem_diagnostic_reports_entry_samples_and_surface_hits(self):
        source = read("unreal/Source/Huntix/Private/HuntixGameMode.cpp")
        self.assertIn("[HOUSE_DEM_DIAG_V1] SpawnStarterHouse entered", source)
        self.assertIn("loadedSamples=%d", source)
        self.assertIn("maxAt=(%.7f,%.7f)", source)
        self.assertIn("HuntixHouseSurfaceDiag", source)
        self.assertIn("Params.AddIgnoredActor(HitActor)", source)
        self.assertIn('LogHouseSurface(TEXT("interior"), PlayerPoint)', source)
        self.assertIn('LogHouseSurface(TEXT("slab-center"), HouseOrigin)', source)
        self.assertIn('LogHouseSurface(TEXT("porch")', source)

    def test_repeated_floor_recovery_logs_are_throttled(self):
        source = read("unreal/Source/Huntix/Private/HuntixCharacter.cpp")
        self.assertIn("LastRecoverSupportLogS", source)
        self.assertIn("RecoverLogNowS - LastRecoverSupportLogS > 2.0", source)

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
