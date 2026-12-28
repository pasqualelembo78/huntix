"""Regression tests for OSM road ownership at tile boundaries."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from tile_builder import split_way_by_tile, tile_key


class SplitWayByTileTests(unittest.TestCase):
    def assert_segments_owned_once(self, points):
        runs = split_way_by_tile(points)
        owners = []
        for run in runs:
            self.assertGreaterEqual(len(run), 2)
            run_keys = set()
            for index in range(run[0], run[-1]):
                midpoint = (
                    (points[index][0] + points[index + 1][0]) * 0.5,
                    (points[index][1] + points[index + 1][1]) * 0.5,
                )
                run_keys.add(tile_key(*midpoint))
                owners.append(index)
            self.assertEqual(len(run_keys), 1, "a run must belong to one tile")
        self.assertEqual(sorted(owners), list(range(len(points) - 1)))
        self.assertEqual(len(owners), len(set(owners)), "segments must not duplicate")
        return runs

    def test_crossing_latitude_tile_boundary(self):
        points = [(34.07, 5.0), (34.10, 5.0), (34.12, 5.0)]
        runs = self.assert_segments_owned_once(points)
        self.assertEqual(runs, [[0, 1], [1, 2]])

    def test_crossing_longitude_tile_boundary(self):
        points = [(41.0, 5.10), (41.0, 5.14), (41.0, 5.16)]
        runs = self.assert_segments_owned_once(points)
        self.assertEqual(runs, [[0, 1], [1, 2]])

    def test_same_tile_remains_single_run(self):
        points = [(41.0, 5.01), (41.001, 5.02), (41.002, 5.03)]
        runs = self.assert_segments_owned_once(points)
        self.assertEqual(runs, [[0, 1, 2]])

    def test_short_way_is_not_lost(self):
        points = [(41.0, 5.01), (41.0001, 5.0101)]
        runs = self.assert_segments_owned_once(points)
        self.assertEqual(runs, [[0, 1]])


if __name__ == "__main__":
    unittest.main()
