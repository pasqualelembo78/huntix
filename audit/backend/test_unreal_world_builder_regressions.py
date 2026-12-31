#!/usr/bin/env python3
"""Static regression checks for the Unreal world builder."""

import os
import unittest


ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as handle:
        return handle.read()


class TestUnrealRoadAndEnvironmentAssets(unittest.TestCase):
    def test_real_road_and_intersection_meshes_are_referenced(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        for asset in (
            "/Game/DowntownKit/Meshes/Street_2Lane_noSidewalk",
            "/Game/DowntownKit/Meshes/Street_4WayIntersection",
            "/Game/DowntownKit/Meshes/Street_TIntersection",
        ):
            self.assertIn(asset, source)

    def test_real_vegetation_meshes_are_used_without_geometry_fallback(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        for mesh in ("Tree_Oak", "Tree_Pine", "Tree_Olive", "Bush_Low"):
            self.assertIn(mesh, source)
        self.assertIn("Nessun fallback a coni/cilindri", source)

    def test_elevation_sampling_is_cached(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("ElevationCache.Find(CacheKey)", source)
        self.assertIn("ElevationCache.Add(CacheKey, Elevation)", source)

    def test_intersection_detection_keeps_opposite_branches_distinct(self):
        source = read("unreal/Source/Huntix/Private/HuntixWorldBuilder.cpp")
        self.assertIn("FMath::Fmod(Existing - Bearing + 540.f, 360.f)", source)
        self.assertNotIn("FMath::Min(Delta, FMath::Abs(180.f - Delta))", source)

    def test_sky_light_and_height_fog_are_configured(self):
        source = read("unreal/Source/Huntix/Private/HuntixGameMode.cpp")
        self.assertIn("ADirectionalLight", source)
        self.assertIn("ASkyLight", source)
        self.assertIn("AExponentialHeightFog", source)
        self.assertIn("SetFogDensity(0.0018f)", source)

    def test_key_assets_exist_in_content(self):
        expected = (
            "unreal/Content/DowntownKit/Meshes/Street_2Lane_noSidewalk.uasset",
            "unreal/Content/DowntownKit/Meshes/Street_4WayIntersection.uasset",
            "unreal/Content/DowntownKit/Meshes/Street_TIntersection.uasset",
            "unreal/Content/Huntix/Vegetation/Meshes/Tree_Oak.uasset",
            "unreal/Content/Huntix/Vegetation/Meshes/Tree_Pine.uasset",
            "unreal/Content/Huntix/Vegetation/Meshes/Tree_Olive.uasset",
            "unreal/Content/Huntix/Materials/M_HuntixSky.uasset",
        )
        for path in expected:
            self.assertTrue(os.path.isfile(os.path.join(ROOT, path)), path)


if __name__ == "__main__":
    unittest.main()
