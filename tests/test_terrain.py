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

    def test_path_bank(self):
        from orion_geography import grade_paths, audit_grid_roads
        from orion_validation import GeometryAudit

        paths = [(sh.LineString([(5, 12.5), (45, 12.5)]), 2)]
        cm = np.tile(np.arange(11, dtype=np.int16) * 15, (6, 1))
        fixed = np.ones_like(cm, dtype=bool)
        fixed[3, 1:10] = False
        profile = dict(
            step=0.5,
            span=5,
            tyres=None,
            limits=dict(grade=0.16, crossfall=0.05, grade_change=0.1),
        )
        clean = cm.copy()
        with self.assertRaises(ValueError):
            grade_paths(
                cm,
                fixed,
                paths,
                5,
                (0, 0),
                targets=dict(grade=0.2, crossfall=0.05, grade_change=0.1),
                **profile
            )
        grade_paths(cm, fixed, paths, 5, (0, 0), **profile)
        np.testing.assert_array_equal(cm, clean)
        cm[3, 1:10] += np.array([100, 160, 120] * 3)
        cm[4] += 250
        original = cm.copy()
        grade_paths(cm, fixed, paths, 5, (0, 0), **profile)
        np.testing.assert_array_equal(cm[fixed], original[fixed])
        audit = GeometryAudit()
        audit_grid_roads(audit, cm * 0.01, paths, 5, (0, 0), **profile)
        self.assertNotIn("tyre_step", audit.metrics)
        self.assertFalse(audit.findings)

    def test_grid_repair(self):
        from orion_geography import repair_grid_roads

        road = sh.LineString([(5, 10), (45, 10)])
        cm = np.tile(np.arange(11, dtype=np.int16) * 10, (5, 1))
        cells = np.zeros((4, 10), dtype=bool)
        cells[1:3, 1:9] = True
        fixed = np.ones_like(cm, dtype=bool)

        def repair(budget):
            return repair_grid_roads(
                cm,
                cells,
                fixed,
                [(road, 6)],
                5,
                (0, 0),
                budget_cm=budget,
                step=2,
                span=5,
                tyres=(1.25, 0.78),
                limits=dict(
                    grade=0.16, crossfall=0.06, grade_change=0.1, tyre_step=0.41
                ),
            )

        cm[2, 5] += 32
        original = cm.copy()
        self.assertFalse(repair(20))
        fixed[2, 5] = False
        self.assertFalse(repair(1))
        with self.assertRaises(ValueError):
            repair(-1)
        np.testing.assert_array_equal(original, cm)
        # A lower crest would break the compliant edge to a fixed bank.
        cm[1, 5] = cm[2, 5] + 80
        blocked = cm.copy()
        self.assertFalse(repair(20))
        np.testing.assert_array_equal(blocked, cm)
        cm[:] = original
        self.assertTrue(repair(20))
        self.assertLessEqual(abs(int(cm[2, 5]) - 50), 25)
        self.assertLessEqual(abs(int(cm[2, 5]) - 82), 20)
        np.testing.assert_array_equal(cm[fixed], original[fixed])
        clean = cm.copy()
        self.assertFalse(repair(20))
        np.testing.assert_array_equal(cm, clean)

    def test_grid_edges(self):
        from orion_geography import audit_grid_edges
        from orion_validation import GeometryAudit

        audit = GeometryAudit()
        h = np.array([[1.0, 1.0, 1.0, 7.0], [1.0, 2.0, 1.0, 7.0]])
        cells = np.array([[True, True, False]])
        audit_grid_edges(audit, h, cells, 5, (-20, 40), 0.16)
        self.assertEqual(len(audit.findings), 2)
        self.assertAlmostEqual(audit.metrics["edge_grade"]["max"], 0.2)
        self.assertEqual(audit.findings[0]["x"], -20)
        self.assertEqual(audit.findings[0]["z"], 40)

    def test_grid_audit(self):
        from orion_geography import audit_grid_roads
        from orion_validation import GeometryAudit

        road = sh.LineString([(-40, 110), (0, 110)])
        heights = np.tile(np.arange(11) * 0.2, (5, 1))

        def scan(h):
            audit = GeometryAudit()
            audit_grid_roads(
                audit,
                h,
                [(road, 6)],
                5,
                (-45, 100),
                step=2,
                span=5,
                tyres=(1.25, 0.78),
                limits=dict(
                    grade=0.16, crossfall=0.06, grade_change=0.10, tyre_step=0.41
                ),
            )
            return audit

        good = scan(heights)
        self.assertFalse(good.findings)
        self.assertAlmostEqual(good.metrics["grade"]["max"], 0.04)
        self.assertEqual(good.metrics["grade_change"]["samples"], 19)
        heights[2, 5] += 3
        before = heights.copy()
        bad = scan(heights)
        np.testing.assert_array_equal(heights, before)
        self.assertTrue(any(f["issue"] == "road.tyre_step" for f in bad.findings))
        bumps = [f for f in bad.findings if f["issue"] == "road.grade_change"]
        self.assertEqual(len(bumps), 1)
        self.assertAlmostEqual(bumps[0]["x"], -20)
        self.assertAlmostEqual(bumps[0]["z"], 110)
        with self.assertRaises(ValueError):
            scan(heights[:, :2])
        self.assertFalse(scan(np.zeros_like(heights)).findings)

    def test_coarse_road_support(self):
        from orion_geography import fit_road_grid

        heights = np.full((13, 21), 18.0)
        fixed = np.zeros_like(heights, dtype=bool)
        fixed[6, 15] = True
        line = sh.LineString([(0, 28), (100, 28)])
        profile = (line, 6, np.array([0, 100]), np.array([1, 6]))
        touched = fit_road_grid(heights, fixed, [profile], 5)
        # Both outer corners of the cells touched by the road need the
        # same incline as the centre, even against high embankments.
        np.testing.assert_allclose(
            heights[4:8, 5:12], np.tile(1 + 0.25 * np.arange(5, 12), (4, 1))
        )
        self.assertTrue(touched[4, 6])
        self.assertEqual(heights[6, 15], 18)
        self.assertEqual(heights[0, 6], 18)
        self.assertFalse(touched[0, 6])
        with self.assertRaises(ValueError):
            fit_road_grid(heights, fixed, [profile], 0)

    def test_coarse_crest(self):
        from orion_geography import grade_vertices

        h = np.tile(np.arange(9) * 0.2, (3, 1))
        fixed = np.zeros_like(h, dtype=bool)
        fixed[:, [0, -1]] = True
        mask = np.ones((2, 8), dtype=bool)
        reference = h.copy()
        grade_vertices(h, mask, fixed, 5, 0.16, curvature=0.004)
        np.testing.assert_array_equal(h, reference)
        h[:, 4] += 0.5
        grade_vertices(h, mask, fixed, 5, 0.16, curvature=0.004)
        self.assertLess(abs(np.diff(h, 2, axis=1)).max(), 0.12)
        np.testing.assert_array_equal(h[:, [0, -1]], reference[:, [0, -1]])
        with self.assertRaises(ValueError):
            grade_vertices(h, mask, fixed, 5, 0.16, curvature=-1)

    def test_grid_sections(self):
        from orion_geography import grade_vertices

        h = np.array([[1.0, 1.4, 1.8], [1.0, 1.4, 1.8], [1.0, 1.4, 1.8]])
        fixed = np.zeros_like(h, dtype=bool)
        fixed[:, 0] = True
        mask = np.ones((2, 2), dtype=bool)
        sections = np.array([[[1.0, z], [9.0, z]] for z in (0.0, 2.0, 5.0, 8.0, 10.0)])
        grade_vertices(
            h, mask, fixed, 5, 0.16, sections=sections, crossfall=0.025, curvature=0.002
        )
        self.assertLessEqual((h[:, 2] - h[:, 0]).max(), 0.32)
        np.testing.assert_array_equal(h[:, 0], 1.0)
        before = h.copy()
        with self.assertRaises(ValueError):
            grade_vertices(h, mask, fixed, 5, 0.16, sections=sections, crossfall=-0.1)
        np.testing.assert_array_equal(h, before)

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
