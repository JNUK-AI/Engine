"""Regression fixtures for import-time geometry decisions."""

from importlib.util import find_spec
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest

if __name__ == "__main__" and any(
    find_spec(name) is None for name in ("numpy", "shapely", "rasterio")
):
    sys.exit(77)

import numpy as np
import shapely as sh

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from engine_validation import GeometryAudit
from engine_buildings import RouteClearance


class GeometryTests(unittest.TestCase):
    def test_protected_bank_on_incline(self):
        z, x = np.indices((24, 50))
        road = (z >= 7) & (z <= 14)
        blocked = z < 7
        for rise in (0.25, 0.35):
            original = x * 0.08 + np.maximum(0, 11 - z) * rise
            grid = original.copy()
            audit = GeometryAudit()
            audit.grade(
                grid, [(sh.LineString([(0, 11.5), (50, 11.5)]), 8)], blocked, road
            )
            if rise == 0.25:
                self.assertEqual(audit.metrics["newly_steep_initial_fit"], 50)
                self.assertEqual(audit.metrics["steep_resolved_by_refinement"], 50)
            self.assertEqual(audit.metrics["newly_steep"], 0)
            self.assertEqual(audit.metrics["steep_after"], 0)
            np.testing.assert_array_equal(grid[blocked], original[blocked])
            np.testing.assert_allclose(grid[11], original[11], atol=0.05)

    def test_rounded_perimeter_and_invalid_limit(self):
        z, x = np.indices((24, 50))
        original = (x * 0.08 + np.maximum(0, 11 - z) * 0.25).astype(np.float32)
        grid = original.copy()
        blocked = z < 7
        mask = np.zeros_like(blocked)
        mask[7, 0] = True
        ways = [(sh.LineString([(0, 11.5), (50, 11.5)]), 8)]
        audit = GeometryAudit()
        for limit in (0, -1, np.nan, np.inf):
            with self.assertRaises(ValueError):
                audit.grade(grid, ways, blocked, mask, limit=limit)
        np.testing.assert_array_equal(grid, original)
        audit.grade(grid, ways, blocked, mask)
        self.assertEqual(audit.metrics["newly_steep_initial_fit"], 1)
        # The clamped western edge must recover all supporting samples.
        np.testing.assert_array_equal(grid[6:9, :2], original[6:9, :2])
        self.assertEqual(audit.metrics["newly_steep"], 0)

    def test_sustained_climb(self):
        z, x = np.indices((22, 54))
        for rise in (-0.36, 0.36):
            original = (100 + rise * x + 0.01 * z).astype(np.float32)
            grid = original.copy()
            audit = GeometryAudit()
            mask = (z >= 8) & (z <= 13)
            audit.grade(
                grid,
                [(sh.LineString([(0, 11), (54, 11)]), 6)],
                np.zeros_like(mask),
                mask,
            )
            np.testing.assert_allclose(grid[mask], original[mask], atol=0.001)
            self.assertEqual(
                audit.metrics["steep_after"], audit.metrics["steep_before"]
            )

    def test_road_repair_and_residual(self):
        grid = np.zeros((30, 40))
        grid[13, 10] = 2
        grid[13, 28] = -7
        grid[1, 2] = 4
        blocked = np.zeros_like(grid, bool)
        mask = np.zeros_like(blocked)
        mask[12:19] = True
        audit = GeometryAudit()
        audit.grade(grid, [(sh.LineString([(1, 15), (39, 15)]), 8)], blocked, mask)
        self.assertLess(grid[13, 10], 0.1)
        self.assertEqual(grid[13, 28], -7)
        self.assertEqual(grid[1, 2], 4)
        self.assertEqual({f["status"] for f in audit.findings}, {"repaired", "review"})
        for f in audit.findings:
            self.assertAlmostEqual(
                f["x"], 10 if f["status"] == "repaired" else 28, delta=2
            )
            self.assertAlmostEqual(f["z"], 13, delta=2)

    def test_building_topology_and_overlap(self):
        audit = GeometryAudit()
        bow = sh.Polygon([(0, 0), (4, 4), (4, 0), (0, 4)])
        self.assertTrue(audit.outline(bow, "source-1").is_valid)
        audit.buildings(
            [
                ("a", sh.box(0, 0, 3, 3)),
                ("b", sh.box(2, 1, 5, 3)),
                ("c", sh.box(5, 1, 7, 3)),
            ]
        )
        self.assertEqual([f["status"] for f in audit.findings], ["repaired", "review"])
        self.assertEqual(audit.findings[-1]["area_m2"], 2)

    def test_foundation_and_review_export(self):
        with TemporaryDirectory() as folder:
            path = Path(folder) / "report.json"
            ground = np.full((12, 16), 10.0)
            with GeometryAudit(path) as audit:
                audit.foundations(
                    [
                        ("house", sh.box(2, 2, 6, 7), 10.8),
                        ("supported", sh.box(8, 2, 12, 7), 8.0),
                    ],
                    ground,
                )
            self.assertEqual(len(audit.findings), 1)
            self.assertEqual(audit.findings[0]["gap_m"], 0.8)
            self.assertIn("house", path.with_suffix(".csv").read_text())

    def test_tree_exclusions_and_review(self):
        audit = GeometryAudit()
        ground = np.zeros((8, 10))
        surface = ground + 8
        surface[4, 6] = 42
        surface[3, 4] = 0
        blocked = np.zeros_like(ground, bool)
        blocked[1, 3] = True
        trees = [(3, 1), (2, 1), (2, 1), (6, 4), (4, 3)]
        self.assertEqual(
            list(audit.trees(trees, ground, surface, blocked)), [(2, 1), (6, 4)]
        )
        self.assertEqual(sum(f["status"] == "repaired" for f in audit.findings), 3)
        self.assertEqual(audit.findings[0]["x"], 3.5)

    def test_report_survives_blocked_import(self):
        routes = RouteClearance([(sh.LineString([(1, 1), (6, 1)]), 1, False)])
        mask = np.zeros((8, 16), bool)
        mask[2, 7] = True
        with TemporaryDirectory() as folder:
            path = Path(folder) / "audit.json"
            with self.assertRaises(ValueError):
                with GeometryAudit(path) as audit:
                    audit.routes(routes, mask)
            report = json.loads(path.read_text())
            self.assertEqual(report["status"], "failed")
            self.assertEqual(report["findings"][0]["status"], "error")
            mask[:] = False
            with GeometryAudit(path) as audit:
                self.assertGreater(audit.routes(routes, mask), 0)
            self.assertEqual(json.loads(path.read_text())["findings"], [])


if __name__ == "__main__":
    unittest.main()
