"""Grade, wall, deck and underpass regression fixtures."""

import csv
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from typing import NamedTuple
import unittest

import numpy as np
import shapely as sh

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from orion_buildings import Building, RouteClearance
from orion_geography import road_slopes
from orion_roads import ProfileFit, RoadTerrain
from orion_validation import Elevations, GeometryAudit, GradingContext


class GeometryGrades(unittest.TestCase):
    def test_protected_review_count(self):
        grid = np.indices((15, 20))[1] * 0.36
        blocked = np.zeros_like(grid, bool)
        blocked[4, 4] = True
        mask = np.zeros_like(blocked)
        mask[5, 3:8] = True
        audit = GeometryAudit()
        audit.grade(grid, [], blocked, mask)
        self.assertEqual(audit.findings[0]["cells"], 5)
        self.assertEqual(audit.findings[0]["touching_protected"], 3)

    def test_banks_beside_climbing_road(self):
        z, x = np.indices((31, 60))
        mask = abs(z - 15) <= 3
        line = sh.LineString([(0, 15.5), (60, 15.5)])
        for sign in (-1, 1):
            profile = 40 + sign * x * 0.12
            original = profile + sign * (z >= 18) * 7
            blocked = z >= 20
            grid = original.copy()
            audit = GeometryAudit()
            audit.grade(grid, [(line, 7)], blocked, mask)
            np.testing.assert_allclose(grid[18, 4:-4], profile[18, 4:-4], atol=0.15)
            np.testing.assert_array_equal(grid[blocked], original[blocked])
            np.testing.assert_allclose(grid[15], profile[15], atol=0.01)
            self.assertEqual(audit.metrics["newly_steep"], 0)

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
                audit.grade(grid, ways, blocked, mask, GradingContext(limit=limit))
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


class GeometryWalls(unittest.TestCase):
    def test_wall_edge_reconciliation(self):
        z, x = np.indices((24, 44))
        profile = 20 + x * 0.06
        survey = profile - np.where(z >= 13, 1.7, 0)
        mask = (z >= 9) & (z <= 12)
        line = sh.LineString([(0, 11), (44, 11)])
        building = z >= 13
        hard = np.zeros_like(mask)
        hard[:, :5] = True
        with self.assertRaises(ValueError):
            GeometryAudit().grade(
                survey.copy(),
                [],
                hard,
                mask,
                GradingContext(building_mask=building[:-1]),
            )
        for width, top, expected in [(4, 27, True), (2, 27, False), (4, 19, False)]:
            grid = survey.copy()
            audit = GeometryAudit()
            audit.grade(
                grid,
                [(line, width)],
                hard,
                mask,
                GradingContext(
                    building_mask=building,
                    walls=[("wall", sh.box(0, 13, 44, 24), 15, top)],
                ),
            )
            if expected:
                self.assertGreater(audit.metrics["wall_cells_resolved"], 0)
                centre = mask & (x > 10) & (x < 34) & (z == 12)
                self.assertLessEqual(road_slopes(grid, centre)[2].max(), 0.10)
                self.assertGreater(grid[13, 20], survey[13, 20] + 0.5)
            else:
                np.testing.assert_equal(grid[building], survey[building])
            np.testing.assert_equal(grid[hard | (z >= 14)], survey[hard | (z >= 14)])
            # The first grading pass can shift the camber by a few cm.
            self.assertAlmostEqual(grid[11, 32] - grid[11, 12], 1.2, delta=0.01)
            self.assertEqual(audit.metrics["newly_steep"], 0)


class GeometryDecks(unittest.TestCase):
    def test_rail_returns(self):
        ground = np.full((22, 28), 4.0)
        surface = ground.copy()
        surface[9:12, 2:23] = 10
        surface[10, 2:9] = 11.1
        audit = GeometryAudit()
        deck = audit.deck(
            sh.LineString([(2.5, 10.5), (22.5, 10.5)]),
            2.2,
            Elevations(ground, surface),
            "rail",
        )
        np.testing.assert_allclose(deck.heights, 10)
        self.assertTrue(any(f["status"] == "repaired" for f in audit.findings))

    def test_bent_path_landing(self):
        from orion_bridges import BridgeSurvey, connect_paths

        ground = np.full((32, 46), 8.0)
        ground[:, 10:30] = 3
        surface = np.full_like(ground, 8)
        line = sh.LineString([(18, 14), (32, 14)])
        path = sh.LineString([(3, 15), (16.5, 14), (18, 14)])
        audit = GeometryAudit()
        deck = audit.deck(line, 2, Elevations(ground, surface), "bent")
        cuts = connect_paths(
            audit, deck, line, [(path, 2)], BridgeSurvey(ground, surface)
        )
        self.assertEqual(len(cuts), 1)
        self.assertLess(deck.points[0, 0], 10)
        self.assertLess(path.distance(sh.Point(deck.points[0])), 0.001)
        self.assertTrue(cuts[0][2].covers(path.interpolate(10)))

    def test_parallel_path_requires_deck_evidence(self):
        from orion_bridges import BridgeSurvey, Deck, traced_landing

        ground = np.full((30, 100), 12.0)
        ground[:, 12:80] = 3
        surface = np.full_like(ground, 12.0)
        deck = Deck(np.array([[60.0, 10.0], [70.0, 10.0]]), np.full(2, 12.0), 2, "walk")
        road = Deck(np.array([[9.0, 15.0], [85.0, 15.0]]), np.full(2, 12.0), 8, "road")
        path = sh.LineString([(60, 10), (3, 10)])
        self.assertIsNone(
            traced_landing(deck, 0, path, BridgeSurvey(ground, surface, []))
        )
        surface[:, 32:34] = 13
        points, heights = traced_landing(
            deck, 0, path, BridgeSurvey(ground, surface, [road])
        )
        self.assertLess(points[-1, 0], 12)
        self.assertLess(max(heights), 12.04)
        surface[:, 32:40] = 13
        self.assertIsNone(
            traced_landing(deck, 0, path, BridgeSurvey(ground, surface, [road]))
        )
        surface[:, 32:40] = 3
        surface[11:, 32:40] = 12  # Returns from the neighbouring road alone.
        self.assertIsNone(
            traced_landing(deck, 0, path, BridgeSurvey(ground, surface, [road]))
        )

    def test_same_level_footway_exit(self):
        from orion_bridges import Deck, shared_landing, shared_rails

        ground = np.full((32, 50), 10.0)
        ground[:, :25] = 2
        road = Deck(
            np.array([[x, 15.0] for x in range(4, 41, 2)]), np.full(19, 10.0), 8, "road"
        )
        deck = Deck(
            np.array([[x, 12.5] for x in range(6, 25, 2)]), np.full(10, 10.1), 2, "path"
        )
        path = sh.LineString([(24, 12.5), (37, 8)])
        _, level, exit_path = shared_landing(deck, -1, path, [road], ground)
        self.assertAlmostEqual(level, 10)
        flags = shared_rails(road, deck, exit_path, ground)
        self.assertTrue((flags == 2).any())
        self.assertFalse((flags & 4).any())
        self.assertEqual(flags[0], 0)
        self.assertIsNone(shared_landing(deck, -1, path, [road], np.zeros_like(ground)))
        road.heights += 3
        self.assertIsNone(shared_landing(deck, -1, path, [road], ground))
        self.assertFalse(shared_rails(deck, road, None, ground).any())

    def test_parallel_wall_keeps_survey_line(self):
        from orion_buildings import clear_bridge_wall

        axis = sh.LineString([(2, 5), (14, 5)])
        wall = axis.buffer(0.85)
        audit = GeometryAudit()
        path = sh.LineString([(3, 5.8), (13, 5.8)])
        fitted = clear_bridge_wall(audit, wall, axis, [path], "strip")
        self.assertTrue(fitted.covers(axis))
        self.assertGreater(fitted.distance(path), 0.59)
        conflict = sh.LineString([(3, 5.1), (13, 5.1)])
        self.assertTrue(
            clear_bridge_wall(audit, wall, axis, [conflict], "strip").equals(wall)
        )
        self.assertEqual(audit.findings[-1]["status"], "review")

    def test_footbridge_banks(self):
        from orion_bridges import BridgeSurvey, connect_paths

        ground = np.full((24, 50), 10.0)
        ground[:, 11:39] = 4
        original = ground.copy()
        surface = np.full_like(ground, 10.0)
        line = sh.LineString([(18, 12), (32, 12)])
        paths = [
            (sh.LineString([(2, 12), (18, 12)]), 2),
            (sh.LineString([(32, 12), (48, 12)]), 2),
        ]
        audit = GeometryAudit()
        deck = audit.deck(line, 2, Elevations(ground, surface), "path")
        cuts = connect_paths(audit, deck, line, paths, BridgeSurvey(ground, surface))
        self.assertEqual(len(cuts), 2)
        for i, k, cut, seam in cuts:
            self.assertAlmostEqual(seam.length, deck.width)
            self.assertTrue(cut.covers(sh.Point(line.coords[i])))
            self.assertFalse(cut.intersects(sh.Point(paths[k][0].coords[i])))
            self.assertGreaterEqual(deck.heights[i], 10.006)
            self.assertLessEqual(deck.heights[i], 10.03)
        self.assertLess(deck.points[0, 0], 11)
        self.assertGreater(deck.points[-1, 0], 39)
        self.assertTrue((np.diff(deck.points[:, 0]) > 0).all())
        self.assertEqual(len(deck.points) - 1, audit.metrics["deck_segments"])
        np.testing.assert_array_equal(ground, original)

    def test_footbridge_interior_bank_peak(self):
        from orion_bridges import clear_landing

        points = np.array([[4.0, 5.0], [6.0, 5.0], [8.0, 5.0]])
        grid = np.zeros((12, 12))
        grid[4:6, 6:8] = 10.012
        heights = np.full(3, 10.0)
        self.assertTrue(clear_landing(points, heights, 2, grid))
        np.testing.assert_allclose(heights, [10, 10.016, 10.016])
        grid[4:6, 6:8] = 10.1
        original = heights.copy()
        self.assertFalse(clear_landing(points, heights, 2, grid))
        np.testing.assert_array_equal(heights, original)

    def test_footbridge_ambiguous_approaches(self):
        from orion_bridges import BridgeSurvey, connect_paths

        ground = np.full((24, 50), 10.0)
        ground[:, 11:39] = 4
        surface = np.full_like(ground, 10.0)
        surface[:, 14] = 5
        line = sh.LineString([(18, 12), (32, 12)])
        paths = [
            (sh.LineString([(18, 12), (2, 12)]), 2),
            (sh.LineString([(32, 12), (48, 12)]), 2),
            (sh.LineString([(32, 12), (40, 15)]), 2),
        ]
        audit = GeometryAudit()
        deck = audit.deck(line, 2, Elevations(ground, surface), "path")
        self.assertFalse(
            connect_paths(audit, deck, line, paths, BridgeSurvey(ground, surface))
        )
        np.testing.assert_array_equal(deck.points[[0, -1]], line.coords)
        self.assertEqual(
            sum(
                f["issue"] == "bridge.path_join" and f["status"] == "review"
                for f in audit.findings
            ),
            2,
        )

    def test_confirmed_footbridge_steps(self):
        ground = np.zeros((20, 20))
        surface = ground + 8
        ground[5, [2, 12]] = 7
        surface[5, [2, 12]] = 7
        audit = GeometryAudit()
        deck = audit.deck(
            sh.LineString([(2, 5), (12, 5)]), 2, Elevations(ground, surface), "steps"
        )
        np.testing.assert_equal(deck.heights[[0, -1]], [7, 7])
        self.assertEqual(sum(f["issue"] == "bridge.steep" for f in audit.findings), 2)

    def test_uncertain_approach(self):
        ground = np.zeros((20, 35))
        surface = ground + 4
        audit = GeometryAudit()
        deck = audit.deck(
            sh.LineString([(10, 10), (30, 10)]), 4, Elevations(ground, surface), "high"
        )
        blocked = np.zeros_like(ground, bool)
        route = sh.LineString([(1, 10), (10, 10)])
        audit.grade(
            ground,
            [(route, 4)],
            blocked,
            ~blocked,
            GradingContext(decks=[deck], surface=surface),
        )
        self.assertFalse(ground.any())
        self.assertTrue(
            any(
                f["issue"] == "bridge.join" and f["status"] == "review"
                for f in audit.findings
            )
        )

    def test_deck_rejection_and_review(self):
        ground = np.zeros((30, 30))
        audit = GeometryAudit()
        with self.assertRaises(ValueError):
            audit.deck(
                sh.LineString([(2, 2), (2, 2)]), 4, Elevations(ground, ground), "bad"
            )
        surface = np.indices(ground.shape)[1] * 0.4 + 6
        deck = audit.deck(
            sh.LineString([(2, 5), (26, 5)]), 4, Elevations(ground, surface), "incline"
        )
        self.assertTrue(
            any(
                f["issue"] == "bridge.steep" and f["status"] == "review"
                for f in audit.findings
            )
        )
        self.assertAlmostEqual(deck.heights[7] - deck.heights[4], 2.4)
        np.testing.assert_allclose(np.diff(deck.heights), 0.8)


class GeometryUnderpasses(unittest.TestCase):
    def test_split_lower_road(self):
        for branch in (False, True):
            g = np.indices((40, 40))[1] * 0.05 + 3
            surface = g + 6
            audit = GeometryAudit()
            deck = audit.deck(
                sh.LineString([(19.5, 5), (19.5, 35)]),
                6,
                Elevations(g, surface),
                "span",
            )
            ways = [
                (sh.LineString([(1, 20), (23, 20)]), 5),
                (sh.LineString([(38, 20), (23, 20)]), 5),
            ]
            if branch:
                ways.append((sh.LineString([(23, 20), (27, 32)]), 4))
            blocked = np.zeros_like(g, bool)
            audit.grade(
                g,
                ways,
                blocked,
                ~blocked,
                GradingContext(decks=[deck], surface=surface),
            )
            self.assertEqual(audit.metrics["underpass_runs"], int(not branch))
            self.assertEqual(
                [
                    f["status"]
                    for f in audit.findings
                    if f["issue"] == "bridge.underpass"
                ],
                ["review" if branch else "confirmed"],
            )

    def test_skew_underpass(self):
        z, x = np.indices((60, 55))
        slope = 4 + z * 0.06
        ground = slope.copy()
        ground[22:35, 23:28] += 1.2
        ground[22:35, 23] += 4
        surface = ground * 0 + 14
        audit = GeometryAudit()
        spans = [
            audit.deck(
                sh.LineString([(8, start), (43, start + 6)]),
                width,
                Elevations(ground, surface),
                "span",
            )
            for start, width in ((22, 9), (30, 4))
        ]
        blocked = np.zeros_like(x, bool)
        blocked[27, 28] = True
        ways = [(sh.LineString([(25.5, 1), (25.5, 59)]), 5)]
        audit.grade(
            ground,
            ways,
            blocked,
            abs(x - 25) <= 2,
            GradingContext(decks=spans, surface=surface),
        )
        np.testing.assert_allclose(ground[23:35, 23:28], slope[23:35, 23:28], atol=0.1)
        self.assertEqual(ground[27, 28], slope[27, 28])
        self.assertEqual(audit.metrics["underpass_runs"], 1)

    def test_underpass_outside_survey(self):
        ground = np.full((32, 40), 6.0)
        audit = GeometryAudit()
        surface = ground + 5
        span = audit.deck(
            sh.LineString([(4, 6), (36, 6)]), 8, Elevations(ground, surface), "edge"
        )
        line = sh.LineString([(20, -10), (20, 30)])
        mask = np.zeros_like(ground, bool)
        audit.grade(
            ground,
            [(line, 4)],
            mask,
            ~mask,
            GradingContext(decks=[span], surface=surface),
        )
        self.assertEqual(audit.metrics["underpass_runs"], 0)
        self.assertTrue(any(f["issue"] == "bridge.underpass" for f in audit.findings))

    def test_uncertain_underpass(self):
        ground = np.full((40, 40), 6.0)
        audit = GeometryAudit()
        surface = ground + 1
        span = audit.deck(
            sh.LineString([(4, 20), (36, 20)]), 8, Elevations(ground, surface), "low"
        )
        line = sh.LineString([(20, 2), (20, 37)])
        mask = np.zeros_like(ground, bool)
        audit.grade(
            ground,
            [(line, 4)],
            mask,
            ~mask,
            GradingContext(decks=[span], surface=surface),
        )
        self.assertEqual(audit.metrics["underpass_runs"], 0)
        self.assertTrue(any(f["issue"] == "bridge.underpass" for f in audit.findings))
        np.testing.assert_equal(ground, 6)

    def test_road_abutment_full_width(self):
        from orion_bridges import Deck, fit_road_ends
        from orion_geography import elevation

        deck = Deck(
            np.array([[x, 12.0] for x in range(8, 29, 2)]),
            np.full(11, 10.0),
            6,
            "crossing",
            0.018,
        )
        grid = np.full((25, 40), 9.98)
        grid[:, 12:24] = 4
        grid[9:11, 7:10] = 10.08
        grid[13:16, 27:29] = 9.86
        fixed = np.zeros_like(grid, bool)
        fixed[:, 12:24] = True
        before = grid.copy()
        audit = GeometryAudit()
        fit_road_ends(audit, [(deck, 0), (deck, -1)], grid, (fixed, ~fixed), 0.30)
        self.assertEqual(
            [f["status"] for f in audit.findings], ["repaired", "repaired"]
        )
        for x in [8, 28]:
            for z in np.linspace(9, 15, 25):
                self.assertAlmostEqual(
                    elevation(grid, np.array([x, z])) + 0.018, 10, delta=0.02
                )
        np.testing.assert_array_equal(grid[fixed], before[fixed])
        blocked = before.copy()
        fit_road_ends(audit, [(deck, 0)], blocked, (~fixed, fixed), 0.30)
        self.assertEqual(audit.findings[-1]["status"], "review")
        np.testing.assert_array_equal(blocked, before)

    def test_deck_and_underpass(self):
        z, x = np.indices((41, 51))
        surface = 12 + (x - 10) * 0.04
        ground = surface.copy()
        ground[:, 8:43] = 10
        ground[:, 20:31] = 5
        audit = GeometryAudit()
        deck = audit.deck(
            sh.LineString([(10.5, 20.5), (40.5, 20.5)]),
            8,
            Elevations(ground, surface),
            "span",
        )
        np.testing.assert_allclose(
            deck.heights, 12 + (deck.points[:, 0] - 10.5) * 0.04, atol=0.09
        )
        mask = (abs(z - 20) <= 3) & ((x <= 14) | (x >= 36))
        mask |= abs(x - 25) <= 2
        ways = [
            (sh.LineString(coords), width)
            for coords, width in (
                ([(0, 20.5), (10.5, 20.5)], 8),
                ([(40.5, 20.5), (50, 20.5)], 8),
                ([(25.5, 0), (25.5, 40)], 5),
            )
        ]
        blocked = np.zeros_like(mask)
        blocked[17, 9] = True
        audit.grade(
            ground, ways, blocked, mask, GradingContext(decks=[deck], surface=surface)
        )
        self.assertAlmostEqual(ground[20, 10], 12, delta=0.15)
        self.assertEqual(ground[17, 9], 10)
        self.assertEqual(ground[20, 25], 5)
        self.assertEqual(ground[20, 16], 10)
        self.assertEqual(audit.metrics["road_cells"], mask.sum() - 8 * 7)
        self.assertEqual(audit.metrics["newly_steep"], 0)
