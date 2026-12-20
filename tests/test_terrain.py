"""Synthetic checks for the optional metre-grid import tools."""

from importlib.util import find_spec
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest

if __name__ == "__main__" and any(
    find_spec(name) is None for name in ("numpy", "rasterio", "shapely")
):
    sys.exit(77)

import numpy as np
import rasterio
from rasterio.transform import from_origin
import shapely as sh

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from orion_geography import grade_roads, mosaic


class TerrainTests(unittest.TestCase):

    def test_vertex_grade(self):
        from orion_geography import grade_vertices

        heights = np.array([[0.0, 3.0, 0.0, 8.0], [0.0, 0.2, 0.4, 7.0]])
        mask = np.array([[True, True, False]])
        fixed = np.zeros_like(heights, dtype=bool)
        fixed[:, 0] = True
        grade_vertices(heights, mask, fixed, 5.0, 0.15)
        self.assertLessEqual(abs(np.diff(heights[:, :3], axis=1)).max(), 0.75)
        self.assertLessEqual(abs(np.diff(heights[:, :3], axis=0)).max(), 0.75)
        np.testing.assert_array_equal(heights[:, [0, 3]], [[0.0, 8.0], [0.0, 7.0]])
        before = heights.copy()
        grade_vertices(heights, mask, fixed, 5.0, 0.15)
        np.testing.assert_array_equal(before, heights)
        fixed[:] = True
        heights[0, 1] = 8.0
        with self.assertRaises(ValueError):
            grade_vertices(heights, mask, fixed, 5.0, 0.15)

    def test_lane_sections(self):
        from orion_roads import RoadProfile, resolve_section

        profile = RoadProfile(3.6, 2, 0.025, 0.1, 0.06, 0.02)
        road = resolve_section(profile, {"lanes": "3"}, "three")
        self.assertAlmostEqual(road.width, 10.8)
        np.testing.assert_allclose(road.dividers, [-1.8, 1.8])
        explicit = resolve_section(
            profile,
            {"lanes:forward": "2", "lanes:backward": "1", "width": "9 m"},
            "mapped",
        )
        self.assertEqual(explicit.width, 9)
        np.testing.assert_allclose(explicit.dividers, [-1.5, 1.5])
        reverse = resolve_section(
            profile, {"width:lanes": "3|4", "oneway": "-1"}, "reverse"
        )
        (boundary,) = reverse.boundaries(sh.LineString([(10, 20), (10, 0)]))
        self.assertAlmostEqual(boundary.centroid.x, 10.5)
        self.assertFalse(resolve_section(profile, {"lanes": "1"}, "single").dividers)
        self.assertRaises(ValueError, RoadProfile, 0, 2, 0.025, 0.1, 0.06, 0.02)

    def test_grade_and_camber(self):
        from orion_roads import RoadProfile, resolve_section
        from orion_geography import smooth_profile

        profile = RoadProfile(3.5, 2, 0.025, 0.10, 0.06, 0.02)
        section = resolve_section(profile, {}, "hill")
        t = np.arange(51, dtype=float)
        h = 20 + t * 0.18
        np.testing.assert_allclose(smooth_profile(t, h, 0.02), h)
        hump = h.copy()
        hump[22:29] += 0.65
        smooth = smooth_profile(t, hump, 0.02)
        self.assertLess(np.abs(np.diff(smooth, 2)).max(), 0.2)
        np.testing.assert_allclose(smooth[[0, -1]], h[[0, -1]])
        grid = np.tile(h, (21, 1))
        line = sh.LineString([(0.5, 10.5), (50.5, 10.5)])
        grade_roads(grid, [(line, 7)], np.zeros_like(grid, bool), sections=[section])
        np.testing.assert_allclose(grid[10], h, atol=0.005)
        np.testing.assert_allclose(grid[[7, 13], 25], h[25] - 0.075, atol=0.015)

    def test_mosaic(self):
        with TemporaryDirectory() as folder:

            def tile(name, west, north, values):
                path = Path(folder) / name
                with rasterio.open(
                    path,
                    "w",
                    driver="GTiff",
                    width=len(values[0]),
                    height=len(values),
                    count=1,
                    dtype="int16",
                    crs="EPSG:32630",
                    nodata=-999,
                    transform=from_origin(west, north, 1, 1),
                ) as output:
                    output.write(np.array(values, dtype="int16"), 1)
                return path

            left = tile("left.tif", 99, 201, [[0, 0], [0, 1], [0, 4]])
            right = tile("right.tif", 101, 200, [[2, 3, 0], [5, 6, 0], [0, 0, 0]])
            shifted = tile("shift.tif", 100.5, 200, [[1]])
            missing = tile("missing.tif", 100, 200, [[1], [-999]])

            def read(paths, epsg=32630):
                return mosaic(paths, west=100, north=200, width=3, depth=2, epsg=epsg)

            for paths in ([left], [shifted, right], [missing, right]):
                with self.assertRaises(ValueError):
                    read(paths)
            with self.assertRaises(ValueError):
                read([left, right], 32631)
            grid = read([left, right])
            self.assertEqual(grid.dtype, np.float32)
            np.testing.assert_array_equal(grid, [[1, 2, 3], [4, 5, 6]])

    def test_invalid_inputs_leave_terrain_unchanged(self):
        line = sh.LineString([(1, 6), (11, 6)])
        ground = np.eye(12)
        mask = np.zeros_like(ground, bool)
        for width in (0, -1, np.nan, np.inf):
            with self.assertRaises(ValueError):
                grade_roads(ground, [(line, 4), (line, width)], mask)
        for invalid in (mask[:-1], mask.astype(int)):
            with self.assertRaises(ValueError):
                grade_roads(ground, [(line, 4)], invalid)
        with self.assertRaises(ValueError):
            grade_roads(ground.astype(int), [(line, 4)], mask)
        np.testing.assert_array_equal(ground, np.eye(12))
        grade_roads(ground, [(line, 4)], mask)
        self.assertLess(ground[5, 5], 1)

    def test_road_grade(self):
        z, x = np.indices((40, 40))
        slope = 12 + 0.08 * x + 0.02 * z
        ground = slope.copy()
        ground[17, 12:28] += 1.4
        ground[19:24, 19:22] -= 3
        ground[30, 20] += 2
        ground[23, 9] -= 9
        line = sh.LineString([(-5, 20.5), (45, 20.5)])
        ways = [(line, 8)]
        blocked = np.zeros(ground.shape, bool)
        blocked[17, 13] = True
        grade_roads(ground, ways, blocked)
        self.assertAlmostEqual(ground[17, 13], slope[17, 13] + 1.4)
        self.assertAlmostEqual(ground[30, 20], slope[30, 20] + 2)
        self.assertAlmostEqual(ground[23, 9], slope[23, 9] - 9)
        np.testing.assert_allclose(ground[17:24, 18:23], slope[17:24, 18:23], atol=0.15)
        np.testing.assert_allclose(ground[20, :15], slope[20, :15], atol=0.01)

    def test_junction_blends_without_way_order_bias(self):
        ways = [
            (sh.LineString([(0, 10.5), (210, 10.5)]), 6),
            (sh.LineString([(100.5, 0), (100.5, 22)]), 6),
        ]
        z, x = np.indices((22, 210))
        slope = 10 + 0.04 * x + 0.06 * z
        slope[12, 102] += 2
        results = []
        for order in (ways, ways[::-1]):
            ground = slope.copy()
            grade_roads(ground, order, np.zeros_like(ground, bool))
            results.append(ground)
        np.testing.assert_allclose(*results)
        # Both centre lines are two metres away. Their estimates carry equal weight.
        expected = (slope[10, 102] + slope[12, 100]) / 2
        self.assertAlmostEqual(results[0][12, 102], expected + 0.08)


if __name__ == "__main__":
    unittest.main()
