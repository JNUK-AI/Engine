"""Synthetic building and vegetation fixtures in local metre coordinates."""

from importlib.util import find_spec
from pathlib import Path
import sys
import unittest

if __name__ == "__main__" and any(
    find_spec(name) is None for name in ("numpy", "shapely")
):
    sys.exit(77)

import numpy as np
import shapely as sh

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from orion_buildings import (
    BuildingOptions,
    OutlinePolicy,
    RouteClearance,
    additional_outlines,
    cap_triangles,
    resolve_outlines,
    fit_building,
    wall_edges,
)
from orion_roofs import profile, sections, mapped_rows, layout
from orion_vegetation import additional_crowns, woodland_crowns, hedge_points


class BuildingTests(unittest.TestCase):
    def test_frontage(self):
        from orion_roofs import frontage

        cell = sh.box(20, 20, 25, 28)
        axis = np.array([0.0, 1.0])
        streets = sh.STRtree([sh.LineString([(10, z), (30, z)]) for z in (13, 32)])
        top = ((20.0, 28.0), (25.0, 28.0))
        self.assertEqual(frontage(cell, (axis, set()), streets, 20), top)
        blockers = sh.STRtree([sh.box(20, 29, 25, 30)])
        self.assertIsNone(frontage(cell, (axis, set()), streets, 6, blockers))
        self.assertIsNone(frontage(cell, (axis, {top}), streets, 6))
        self.assertIsNone(frontage(cell, (axis, set()), sh.STRtree([]), 20))

    def test_property_sections(self):
        import orion_roofs

        row = sh.box(10, 12, 22, 20)
        fit = np.array([16.0, 16.0]), np.array([0.0, 1.0]), 4.0, 0.5, 6.0
        plots = sh.STRtree([sh.box(8, 8, 16, 24), sh.box(16, 8, 24, 24)])
        sites = [sh.Point(19, 16), sh.Point(13, 16)]
        z, x = np.mgrid[12:20, 10:22] + 0.5
        points = np.column_stack((x.ravel(), z.ravel()))
        levels = 8 - abs(points[:, 1] - 16) * 0.5

        def divide(locations, heights, index=plots):
            return orion_roofs.property_sections(
                row, fit, (locations, index), (points, heights), 0
            )

        self.assertFalse(divide(sites, levels, sh.STRtree([])))
        self.assertFalse(divide([sites[0], sites[0]], levels))
        self.assertFalse(divide([*sites, sh.Point(14, 17)], levels))
        conflict = sh.STRtree([sh.box(8, 8, 17, 24), sh.box(16, 8, 24, 24)])
        self.assertFalse(divide(sites, levels, conflict))
        steeper = 8.4 - abs(points[:, 1] - 16) * 0.6
        corrected = divide(sites, steeper)
        self.assertAlmostEqual(corrected[0][1][3], 0.6)
        self.assertAlmostEqual(corrected[1][1][-1], 6.0)
        one_side = levels + ((points[:, 0] > 16) & (points[:, 1] > 16)) * 1.2
        unchanged = divide(sites, one_side)
        self.assertEqual([f[-1] for _, f, _ in unchanged], [6, 6])
        levels[12] += 4
        pair = divide(sites, levels)
        self.assertEqual(len(pair), 2)
        self.assertTrue(sh.union_all([p for p, *_ in pair]).equals(row))
        self.assertEqual(pair[0][2], pair[1][2])
        self.assertEqual(len(pair[0][2]), 1)
        self.assertEqual(sorted(f[-1] for _, f, _ in pair), [6, 6])
        stepped = divide(sites[::-1], levels + (points[:, 0] > 16) * 1.2)
        self.assertAlmostEqual(np.ptp([f[-1] for _, f, _ in stepped]), 1.2)

    def test_obstacle_audit_and_cap_coverage(self):
        road = sh.LineString([(2, 1), (2, 5)])
        clearance = RouteClearance([(road, 1, False)])
        mask = np.zeros((12, 12), bool)
        with self.assertRaises(ValueError):
            clearance.verify(mask.astype(int))
        mask[6, 4] = True
        with self.assertRaises(ValueError):
            clearance.verify(mask)
        mask[6, 4] = False
        self.assertEqual(clearance.verify(mask), 21)
        courtyard = sh.box(4, 4, 12, 14) - sh.box(6, 6, 8, 8)
        sections = list(
            resolve_outlines(
                [(courtyard, "primary", 3), (sh.box(7, 1, 9, 2), "secondary", 4)],
                clearance,
                1,
                primary_area=1,
                secondary_area=8,
            )
        )
        self.assertEqual(len(sections), 1)
        self.assertEqual(sections[0][1:], ("primary", 3, None))
        triangles = [sh.Polygon(points) for points in cap_triangles(sections[0][0])]
        self.assertTrue(sh.union_all(triangles).equals(courtyard))
        self.assertEqual(sum(triangle.area for triangle in triangles), courtyard.area)

    def test_secondary_outlines(self):
        block = sh.box(2, 2, 12, 10)
        extra = sh.box(14, 2, 18, 10)
        additions = list(
            additional_outlines(
                [block],
                [block, extra],
                sh.box(0, 0, 20, 20),
                OutlinePolicy(min_area=8, overlap_fraction=0.12, setback=0.05),
            )
        )
        self.assertEqual(len(additions), 1)
        self.assertTrue(additions[0][0].equals(extra))
        self.assertEqual(additions[0][1], 1)

    def test_building_passages(self):
        block = sh.box(2, 2, 12, 10)
        road = sh.LineString([(7, 0), (7, 14)])
        corridor = RouteClearance([(road, 1, False)])
        self.assertEqual(len(corridor.resolve(block, True)[0].geoms), 2)
        upper, cut = RouteClearance([(road, 1, True)]).resolve(block, False)
        self.assertEqual(upper, block)
        ground = np.zeros((20, 20))
        ground[6, 7] = 1
        result = fit_building(
            upper,
            cut,
            ground,
            ground,
            BuildingOptions(
                shape="flat", percentile=65, fallback_height=3, clearance=3.5, style=0
            ),
        )
        self.assertFalse(result.measured)
        self.assertTrue(result.lower.disjoint(road))
        self.assertEqual(result.portal[-1], 4.5)
        self.assertAlmostEqual(result.parts[0][1][-1], 4.65)
        self.assertEqual(len(list(wall_edges(block))), 4)
        self.assertIsNone(
            fit_building(
                sh.box(1, 1, 1.1, 1.1),
                None,
                ground,
                ground,
                BuildingOptions(
                    shape=None, percentile=65, fallback_height=3, clearance=3, style=0
                ),
            )
        )


class VegetationTests(unittest.TestCase):
    def test_crowns_and_spacing(self):
        ground = np.zeros((26, 31))
        surface = ground.copy()
        mask = np.ones_like(ground, bool)
        for x in (7, 12, 22):
            surface[6:9, x - 1 : x + 2] = 4
            surface[7, x] = 10
        surface[17, 17] = 18
        self.assertEqual(
            list(woodland_crowns(surface, ground, mask)),
            [(7, 7), (12, 7), (22, 7), (17, 17)],
        )

        def peaks(existing=()):
            return list(
                additional_crowns(
                    surface,
                    ground,
                    existing,
                    lambda x, z: mask[z, x],
                    lambda x, z: x != 22,
                )
            )

        self.assertEqual(peaks(), [(7, 7)])
        self.assertEqual(peaks([(7, 8)]), [])
        mask[7, 7] = False
        self.assertEqual(peaks(), [(12, 7)])

    def test_mismatched_masks_and_integer_grids(self):
        surface = np.zeros((15, 17), dtype=np.int16)
        surface[6:9, 6:9] = 8
        surface[7, 7] = 10
        ground = np.zeros_like(surface)
        mask = surface > 0

        def select(x, z):
            return mask[z, x]

        with self.assertRaises(ValueError):
            list(woodland_crowns(surface, ground, mask[:-1]))
        with self.assertRaises(ValueError):
            list(additional_crowns(surface, ground[:-1], [], select, select))
        self.assertEqual(
            list(additional_crowns(surface, ground, [], select, select)), [(7, 7)]
        )

    def test_hedge(self):
        excluded = np.zeros((8, 8), bool)
        excluded[2, 3] = True
        eligible = np.ones((16, 16), bool)
        eligible[4, 8] = False
        line = sh.LineString([(0, 2), (6, 2)])
        with self.assertRaises(ValueError):
            list(hedge_points(line, excluded, eligible, spacing=0))
        with self.assertRaises(ValueError):
            list(hedge_points(line, excluded, eligible[:-1], spacing=1))
        self.assertEqual(
            list(hedge_points(line, excluded, eligible, spacing=1)),
            [(1, 2), (2, 2), (5, 2)],
        )


class RoofTests(unittest.TestCase):
    def test_direction_and_outliers(self):
        samples = np.linspace(8, 11, 101)
        samples[-1] = 80
        for shape, axis in (
            (sh.box(0, 0, 14, 8), (0, 1)),
            (sh.box(0, 0, 8, 14), (1, 0)),
        ):
            centre, normal, half, slope, eaves = profile(shape, None, samples, 10, 0)
            np.testing.assert_allclose(centre, shape.centroid.coords[0])
            np.testing.assert_allclose(np.abs(normal), axis)
            self.assertAlmostEqual(half, 4)
            self.assertGreater(slope, 0.3)
            self.assertLessEqual(slope, 0.8)
            self.assertLess(eaves, 10)
            self.assertLess(eaves + half * slope, 12)

    def test_flat_options_and_courtyard(self):
        shape = sh.box(0, 0, 12, 8)
        cloud = np.linspace(8, 11, 101)
        for footprint, hint, samples in (
            (shape, "flat", cloud),
            (shape, None, np.full(40, 10.0)),
            (shape - sh.box(2, 2, 6, 6), None, cloud),
        ):
            *_, slope, eaves = profile(footprint, hint, samples, 10, 0)
            self.assertEqual((slope, eaves), (0, 10))

    def test_wings(self):
        shape = sh.box(0, 0, 24, 8) | sh.box(0, 8, 8, 20)
        samples = np.array(
            [(x + 0.5, y + 0.5) for x in range(24) for y in range(20) if x < 8 or y < 8]
        )
        x, y = samples.T
        heights = 7 + np.maximum(4 - abs(x - 4), 4 - abs(y - 4)) * 0.55
        pieces = sections(shape, None, (samples, heights), 8.5, 0)
        self.assertEqual(len(pieces), 2)
        self.assertTrue(all(fit[3] > 0 for _, fit in pieces))
        self.assertAlmostEqual(np.dot(pieces[0][1][1], pieces[1][1][1]), 0, places=5)
        self.assertAlmostEqual(sum(p.area for p, _ in pieces), shape.area)
        self.assertAlmostEqual(
            sh.union_all([p for p, _ in pieces]).symmetric_difference(shape).area, 0
        )
        # Cross-gable valleys meet inside the main roof.
        shared = pieces[0][0].boundary & pieces[1][0].boundary
        self.assertGreater(shared.length, 9)
        self.assertEqual(len(sections(shape, "flat", (samples, heights), 8.5, 0)), 1)

    def test_party_walls(self):
        houses = []
        for i in range(4):
            poly = sh.box(i * 5, 0, i * 5 + 5, 10)
            fit = profile(poly, None, np.linspace(7, 10, 50), 9 + i * 0.1, 0)
            houses.append([(poly, fit, set(), 0, 1 + i)])
        # A pair alone is ambiguous. A run of shared walls fixes the direction.
        self.assertEqual(len(list(mapped_rows(houses[:2]))), 2)
        rows = list(mapped_rows(houses))
        self.assertEqual(len(rows), 1)
        self.assertEqual(len(rows[0]), 4)
        for poly, (centre, axis, half, slope, eaves), shared, base, style in rows[0]:
            self.assertAlmostEqual(abs(axis[1]), 1)
            self.assertAlmostEqual(half, 5)
            self.assertAlmostEqual(centre[1], 5)
            self.assertTrue(shared)
        self.assertEqual(sum(len(part[2]) for part in rows[0]), 6)

    def test_three_wings(self):
        shape = sh.box(0, 0, 36, 8) | sh.box(0, 8, 8, 24) | sh.box(28, 8, 36, 24)
        points = np.array(
            [
                (x + 0.5, z + 0.5)
                for x in range(36)
                for z in range(24)
                if x < 8 or x >= 28 or z < 8
            ]
        )
        x, z = points.T
        heights = 10 - np.minimum(abs(z - 4), np.minimum(abs(x - 4), abs(x - 32))) * 0.5
        pieces = layout(shape, None, (points, heights), 9, 0)
        self.assertEqual(len(pieces), 3)
        self.assertAlmostEqual(sum(p.area for p, _, _ in pieces), shape.area)
        self.assertTrue(all(shared for _, _, shared in pieces))
        self.assertTrue(all(fit[3] > 0 for _, fit, _ in pieces))

    def test_terrace(self):
        shape = sh.box(0, 0, 36, 8)
        samples = np.array([(x + 0.5, z + 0.5) for x in range(36) for z in range(8)])
        x, z = samples.T
        heights = 10 - abs(z - 4) * 0.5
        heights[50] = 55
        self.assertEqual(len(sections(shape, None, (samples, heights), 9, 0)), 1)
        self.assertEqual(
            len(sections(shape, None, (samples, heights + 0.08 * x), 10, 0)), 1
        )
        steps = heights + np.where(x > 24, 3, np.where(x > 12, 1.5, 0))
        pieces = sections(shape, None, (samples, steps), 10, 0)
        self.assertEqual(len(pieces), 3)
        self.assertEqual(sum(p.area for p, _ in pieces), shape.area)
        ridges = []
        for part, (_, axis, half, slope, level) in pieces:
            self.assertAlmostEqual(abs(axis[1]), 1)
            self.assertAlmostEqual(part.area, 96, delta=10)
            self.assertTrue(slope > 0)
            ridges.append(level + half * slope)
        np.testing.assert_allclose(np.diff(sorted(ridges)), [1.5, 1.5], atol=0.2)


if __name__ == "__main__":
    unittest.main()
