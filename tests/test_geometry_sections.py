"""Road cross-section and profile regression fixtures."""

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


class GeometrySections(unittest.TestCase):
    def test_kerb_returns(self):
        from orion_returns import kerb_returns

        arms = [sh.box(-8, -4, 8, 0), sh.box(-2, -2, 2, 8)]
        road = sh.union_all(arms)
        walk = sh.box(-8, 0, 8, 1.6) - road
        extra = kerb_returns(road, arms, walk, 1)
        self.assertAlmostEqual(extra.area, 2 * (1 - np.pi / 4), delta=0.005)
        self.assertTrue(walk.covers(extra))
        # Both quarter circles must meet the straight runs tangentially.
        for side in (-1, 1):
            centre = sh.Point(3 * side, 1)
            self.assertAlmostEqual(extra.distance(centre), 1, delta=0.001)
            self.assertTrue(extra.covers(sh.Point(2.2 * side, 0.2)))
            self.assertFalse(extra.covers(sh.Point(2.4 * side, 0.4)))
        self.assertTrue(kerb_returns(road, [road], walk, 1).is_empty)
        narrow = walk & sh.box(-8, 0, 8, 0.4)
        self.assertTrue(kerb_returns(road, arms, narrow, 1).is_empty)
        with self.assertRaises(ValueError):
            kerb_returns(road, arms, walk, 0)

    def test_path_finishes(self):
        from orion_roads import path_finishes

        narrow = sh.box(0, 0, 10, 1.2)
        mapped = sh.box(4, -1, 6, 3)
        road = sh.box(7, -1, 8, 3)
        landing = sh.box(15, 0, 17, 2)
        available = (narrow | mapped | landing) - road
        routes = [(narrow, True, False), (mapped, False, True)]
        for order in (routes, routes[::-1]):
            plain, dark = path_finishes(available, order)
            self.assertTrue(dark.equals(narrow - road - mapped))
            self.assertTrue(plain.equals(mapped | landing))
            self.assertEqual(plain.intersection(dark).area, 0)
        # A touching path leaves a zero-width edge beside an area.
        cross = sh.box(0, 0, 2, 2)
        neighbour = sh.box(4, 0, 6, 2)
        other, dark = path_finishes(
            cross | neighbour, [(sh.box(-1, -1, 4, 3), True, True)]
        )
        self.assertTrue(dark.equals(cross))
        self.assertTrue(other.equals(neighbour))
        self.assertTrue(path_finishes(available, [])[0].equals(available))
        with self.assertRaises(ValueError):
            path_finishes(available, routes, precision=0)

    def test_island_paths(self):
        from orion_roads import island_paths, roundabout_limits

        first = sh.LineString([(5, 5), (35, 5), (35, 35)])
        second = sh.LineString([(5, 5), (5, 35), (35, 35)])
        rings, _ = roundabout_limits([first, second], [0, 1])
        roads = [(first, 8), (second, 4)]
        for stop in (5, 8, 9):
            path = sh.LineString([(20, 0), (20, stop)])
            self.assertFalse(island_paths(roads, rings, [path]))
        path = sh.LineString([(20, 0), (20, 15)])
        self.assertEqual(island_paths(roads, rings, [path]), {0, 1})

    def test_roundabout(self):
        from orion_roads import roundabout_limits, footway_surface, road_surface

        a, b, c, d, e = (10, 0), (20, 0), (20, 20), (0, 20), (0, 0)
        first = sh.LineString([a, b, c])
        second = sh.LineString([a, e, d, c])
        branch = sh.LineString([(5, -10), a])
        disconnected = sh.LineString([(11, -10), (11, 0)])
        through = sh.LineString([a, (10, 10)])
        for parts in (
            [first, second],
            [second.reverse(), first],
            [sh.LineString([a, b, c, d, e, a])],
        ):
            roads = [branch, disconnected, through, *parts]
            rings, cuts = roundabout_limits(roads, range(3, len(roads)))
            self.assertEqual(set(rings), set(range(3, len(roads))))
            self.assertEqual(set(cuts), {0})
            self.assertTrue(rings[3].equals(sh.box(0, 0, 20, 20)))
            self.assertTrue(cuts[0].equals(rings[3]))
            inner = sh.Point(11, 2)
            self.assertTrue(road_surface(branch, 7, ()).covers(inner))
            self.assertFalse(road_surface(branch, 7, (), cuts[0]).covers(inner))
            for arc, offset in ((first, 3), (first.reverse(), -3)):
                self.assertFalse(
                    footway_surface(arc, offset, ring=rings[3]).covers(inner)
                )
                self.assertTrue(
                    footway_surface(arc, offset, ring=rings[3], explicit=True).covers(
                        inner
                    )
                )
                self.assertTrue(
                    footway_surface(arc, -offset, ring=rings[3]).covers(
                        sh.Point(11, -2)
                    )
                )
        self.assertEqual(roundabout_limits([branch, first], [1]), ({}, {}))
        self.assertEqual(roundabout_limits([branch, first, second], []), ({}, {}))

    def test_frontage_walks(self):
        from orion_roads import FrontagePolicy, frontage_walks

        street = sh.LineString([(0, 0), (100, 0)])
        rural = sh.LineString([(0, 60), (100, 60)])
        houses = [sh.box(i, 8, i + 5, 15) for i in (5, 30, 50, 80)]
        path = sh.box(10, 3, 20, 5)

        def walks(buildings, area):
            return list(
                frontage_walks(
                    [(street, 6), (rural, 6)],
                    [area],
                    buildings,
                    [path],
                    FrontagePolicy(1.6, 30, 0.75),
                )
            )

        district = sh.box(-10, -20, 85, 70)
        (walk,) = walks(houses, district)
        self.assertTrue(walk.contains(sh.Point(45, -4)))
        self.assertTrue(walk.contains(sh.Point(45, 4)))
        self.assertFalse(walk.intersects(sh.Point(98, 4)))
        self.assertEqual((walk & path).area, 0)
        with self.assertRaises(ValueError):
            list(frontage_walks([], [], [], [], FrontagePolicy(1.6, 30, 1.1)))
        self.assertFalse(walks(houses[:1], district))
        self.assertFalse(walks(houses, sh.box(0, -10, 25, 30)))

    def test_split_edges(self):
        from orion_roads import split_edges

        stem = sh.LineString([(-20, 0), (0, 0)])
        upper = sh.LineString([(20, 8), (0, 0)])
        lower = sh.LineString([(0, 0), (20, -8)])
        roads = [(stem, 9, 0), (upper, 3, 1), (lower, 6, 1)]
        edges = split_edges(roads)
        self.assertEqual(set(edges), {1, 2})
        side, edge, flare = edges[1][0]
        self.assertTrue(flare.contains(sh.Point(2, 4)))
        self.assertEqual(side, -1)
        self.assertEqual(edge.coords[-1], (0, 4.5))
        self.assertAlmostEqual(sh.Point(edge.coords[0]).distance(upper), 1.5)
        walk = edge.buffer(side, single_sided=True)
        self.assertTrue(walk.contains(sh.Point(2, 5)))
        flipped = split_edges([roads[0], (upper.reverse(), 3, -1), roads[2]])
        sign, reverse, _ = flipped[1][0]
        self.assertTrue(walk.equals(reverse.buffer(sign, single_sided=True)))
        self.assertFalse(split_edges(roads[:2] + [(lower, 6, -1)]))
        self.assertFalse(split_edges(roads[:2] + [(lower, 3, 1)]))
        self.assertFalse(split_edges(roads + [(stem, 9, 0)]))

    def test_junction_caps(self):
        from orion_roads import junction_ends, road_surface

        node = (10, 10)
        branch = sh.LineString([(10, 0), node])
        through = sh.LineString([(0, 10), node, (20, 10)])
        left, right = [sh.LineString([end, node]) for end in ((0, 10), (20, 10))]
        for line in (branch, branch.reverse(), sh.LineString([(8, 0), node])):
            for roads in ([(through, 4)], [(left, 4), (right, 4)]):
                ends = junction_ends([(line, 6), *roads])
                self.assertEqual(ends, [{node}, *[set() for _ in roads]])
                surface = road_surface(line, 6, ends[0]) | through.buffer(2)
                self.assertFalse(surface.contains(sh.Point(10, 12.5)))
                self.assertTrue(surface.contains(sh.Point(10, 7)))
                self.assertTrue(surface.contains(sh.Point(10, -2)))

        # A bend, a geometric crossing without a shared vertex and a
        # shallow join cannot guarantee support across the full branch.
        for other in (
            left,
            sh.LineString([(0, 10), (20, 10)]),
            sh.LineString([(8, 0), node, (12, 20)]),
        ):
            self.assertFalse(junction_ends([(branch, 6), (other, 4)])[0])
        self.assertFalse(junction_ends([(branch, 4), (through, 6)])[0])
        continuation = sh.LineString([node, (11, 20)])
        self.assertFalse(
            junction_ends([(branch, 6), (through, 4), (continuation, 6)])[0]
        )

    def test_crossing_approach_ends(self):
        from orion_roads import crossing_ends, road_surface

        deck = sh.LineString([(3, 8), (15, 8)])
        approach = sh.LineString([(24, 8), (15, 8)])
        lower = sh.LineString([(9, 3), (9, 12)])
        self.assertFalse(crossing_ends([approach], [deck]))
        ends = crossing_ends([approach, lower], [deck])
        upper = road_surface(approach, 6, ends)
        self.assertFalse(upper.contains(sh.Point(14, 8)))
        self.assertTrue(upper.contains(sh.Point(25, 8)))
        self.assertTrue(road_surface(lower, 4, ends).contains(sh.Point(9, 8)))

    def test_shared_deck_profiles(self):
        from orion_roads import (
            SharedDeckWidths,
            RoadProfile,
            shared_deck_ends,
            shared_profile,
        )

        policy = RoadProfile(3, 2, 0.02, 0.1, 0.06, 0.02)
        tags = {"highway": "secondary", "lanes": "1", "foot": "yes", "bridge": "yes"}
        deck = [(12, 5), (12, 45)]
        ends = shared_deck_ends([(deck, tags)])
        road = {"highway": "secondary", "lanes": "1"}
        for end in deck:
            self.assertEqual(
                shared_profile(
                    policy, road, [end, (0, 0)], ends, SharedDeckWidths(3.5, 1.5)
                ).lane_width,
                6,
            )
        self.assertEqual(
            shared_profile(
                policy, tags, deck, ends, SharedDeckWidths(3.5, 1.5)
            ).lane_width,
            6.5,
        )
        for extra in (
            {"oneway": "yes"},
            {"width": "4"},
            {"highway": "residential"},
            {"lanes": "2"},
        ):
            self.assertIs(
                shared_profile(
                    policy, road | extra, deck, ends, SharedDeckWidths(3.5, 1.5)
                ),
                policy,
            )
        self.assertIs(
            shared_profile(
                policy, road, [(0, 0), (5, 6)], ends, SharedDeckWidths(3.5, 1.5)
            ),
            policy,
        )

    def test_lane_dimensions(self):
        from orion_roads import RoadProfile, resolve_section

        audit = GeometryAudit()
        policy = RoadProfile(3.5, 2, 0.025, 0.10, 0.06, 0.02)
        road = resolve_section(
            policy, {"lanes": "bad", "width": "2"}, "road", audit, (5, 10)
        )
        self.assertEqual(road.width, 2)
        self.assertTrue(any(f["issue"] == "road.width" for f in audit.findings))


class GeometryProfiles(unittest.TestCase):
    def test_terminal_slope(self):
        from orion_roads import terminal_slope

        hill = np.array([0.15, 0.16, 0.18, 0.21])
        survey = np.array([0.19, 0.07, 0.18, 0.26])
        self.assertTrue(terminal_slope(hill, survey, 3, 0.20))
        self.assertTrue(terminal_slope(-hill, -survey, 3, 0.20))
        self.assertFalse(
            terminal_slope(hill, np.array([0.19, -0.07, 0.18, 0.26]), 3, 0.20)
        )
        self.assertFalse(
            terminal_slope(hill, np.array([0.10, 0.10, 0.10, 0.42]), 3, 0.20)
        )
        self.assertFalse(terminal_slope(hill, -survey, 3, 0.20))

    def test_junction_bank(self):
        from orion_roads import RoadProfile, resolve_section, validate_sections

        z, x = np.indices((40, 60))
        road = resolve_section(RoadProfile(3, 2, 0.025, 0.18, 0.1, 0.03), {}, "side")
        main = resolve_section(road.profile, {}, "main")
        side = sh.LineString([(30, 5), (30, 20)])
        # Only the terminal station is banked and it meets a steep through road.
        grid = 10 + (x - 30) * 0.13 * np.clip((z - 9) / 7, 0, 1)
        for connected, locked, expected in [
            (True, False, "confirmed"),
            (False, False, "review"),
            (True, True, "review"),
        ]:
            through = sh.LineString(
                [(3, 20), (30, 20), (57, 20)] if connected else [(3, 20), (57, 20)]
            )
            audit = GeometryAudit()
            mask = (abs(z - 20) <= 3) | ((abs(x - 30) <= 3) & (z <= 20))
            validate_sections(
                audit,
                RoadTerrain(
                    grid.copy(), mask, original=grid, blocked=np.full_like(mask, locked)
                ),
                [(side, 6), (through, 6)],
                [road, main],
            )
            entry = next(
                f
                for f in audit.findings
                if f["source"] == "side" and f["issue"] == "road.crossfall"
            )
            self.assertEqual(entry["status"], expected)

    def test_sustained_excess(self):
        from orion_roads import RoadProfile, resolve_section, validate_sections

        z, x = np.indices((25, 55))
        section = resolve_section(
            RoadProfile(3, 2, 0.025, 0.18, 0.10, 0.015), {}, "slope"
        )
        mask = abs(z - 12) <= 3
        for direction in (-1, 1):
            for length, trend, status in (
                (12, 0.27, "confirmed"),
                (9, 0.27, "review"),
                (24, 0.27, "review"),
                (12, -0.27, "review"),
                (12, 0.16, "review"),
            ):
                with self.subTest(direction=direction, length=length, trend=trend):
                    grid = 10 + direction * x * 0.21
                    line = sh.LineString([(1.5, 12.5), (1.5 + length, 12.5)])
                    audit = GeometryAudit()
                    validate_sections(
                        audit,
                        RoadTerrain(
                            grid,
                            mask,
                            original=10 + direction * x * trend,
                            blocked=~mask,
                        ),
                        [(line, 6)],
                        [section],
                    )
                    self.assertEqual(audit.findings[0]["status"], status)
                    np.testing.assert_equal(grid, 10 + direction * x * 0.21)

    def test_wider_support(self):
        from orion_roads import RoadProfile, resolve_section, validate_sections

        z, x = np.indices((25, 55))
        section = resolve_section(
            RoadProfile(3, 2, 0.025, 0.15, 0.10, 0.015), {}, "ridge"
        )
        line = sh.LineString([(1.5, 12.5), (52.5, 12.5)])
        mask = abs(z - 12) <= 3
        slope = 10 + 0.08 * x
        ridge = slope + 0.5 * ((x >= 17) & (x < 22) & (z >= 12) & mask)
        for locked in (False, True):
            grid = ridge.copy()
            audit = GeometryAudit()
            validate_sections(
                audit,
                RoadTerrain(grid, mask, original=slope, blocked=~mask | locked),
                [(line, 6)],
                [section],
            )
            bend = next(f for f in audit.findings if f["issue"] == "road.curvature")
            self.assertEqual(bend["status"], "review" if locked else "repaired")
            self.assertLessEqual(abs(grid - ridge).max(), 0.20001)
            np.testing.assert_equal(grid[~mask | locked], ridge[~mask | locked])

    def test_localised_bank(self):
        from orion_roads import RoadProfile, resolve_section, validate_sections

        z, x = np.indices((25, 55))
        line = sh.LineString([(1.5, 12.5), (52.5, 12.5)])
        section = resolve_section(
            RoadProfile(3, 2, 0.025, 0.15, 0.10, 0.015), {}, "bank"
        )
        mask = abs(z - 12) <= 3
        for planar in (False, True):
            grid = 10 + x * 0.08 + (0.12 * (z - 12) if planar else (z >= 14) * 0.31)
            original = grid.copy()
            audit = GeometryAudit()
            validate_sections(
                audit,
                RoadTerrain(grid, mask, original=original, blocked=~mask),
                [(line, 6)],
                [section],
            )
            finding = next(f for f in audit.findings if f["issue"] == "road.crossfall")
            if planar:
                np.testing.assert_equal(grid, original)
                self.assertEqual(finding["status"], "review")
            else:
                self.assertEqual(finding["status"], "repaired")
                self.assertLessEqual(abs(grid - original).max(), 0.20001)
                np.testing.assert_equal(grid[~mask], original[~mask])

    def test_survey_trend(self):
        from orion_roads import RoadProfile, resolve_section, validate_sections

        z, x = np.indices((25, 55))
        section = resolve_section(
            RoadProfile(3, 2, 0.025, 0.15, 0.10, 0.015), {}, "hill"
        )
        mask = abs(z - 12) <= 3
        grid = 10 + x * 0.17
        for noise in (0.18, 2.0):
            original = grid.copy()
            original[:, 18:21] += noise
            audit = GeometryAudit()
            validate_sections(
                audit,
                RoadTerrain(grid, mask, original=original, blocked=~mask),
                [(sh.LineString([(1.5, 12.5), (52.5, 12.5)]), 6)],
                [section],
            )
            self.assertEqual(
                audit.findings[0]["status"], "confirmed" if noise < 1 else "review"
            )
            np.testing.assert_equal(grid, 10 + x * 0.17)

    def test_refine_profile(self):
        from orion_roads import RoadProfile, resolve_section, validate_sections

        z, x = np.indices((25, 64))
        slope = 10.0 + x * 0.14
        grid = slope.copy()
        grid[13:16, 18:23] += 0.24
        grid[11:14, 30:33] += 0.21
        mask = abs(z - 12) <= 3
        blocked = ~mask
        line = sh.LineString([(1.5, 12.5), (61.5, 12.5)])
        section = resolve_section(RoadProfile(3, 2, 0.025, 0.1, 0.06, 0.02), {}, "hill")
        audit = GeometryAudit()
        validate_sections(
            audit,
            RoadTerrain(grid, mask, original=slope, blocked=blocked),
            [(line, 6)],
            [section],
        )
        self.assertTrue(
            any(
                f["issue"] == "road.crossfall" and f["status"] == "repaired"
                for f in audit.findings
            )
        )
        self.assertTrue(
            any(
                f["issue"] == "road.curvature" and f["status"] == "repaired"
                for f in audit.findings
            )
        )
        np.testing.assert_equal(grid[blocked], slope[blocked])
        np.testing.assert_equal(grid[:, [1, 61]], slope[:, [1, 61]])
        audit = GeometryAudit()
        constant = slope.copy()
        validate_sections(
            audit,
            RoadTerrain(constant, mask, original=slope, blocked=blocked),
            [(line, 6)],
            [section],
        )
        np.testing.assert_equal(constant, slope)
        self.assertEqual(audit.findings[0]["status"], "confirmed")

    def test_shared_wall_support(self):
        from orion_roads import RoadProfile, resolve_section, validate_sections

        z, x = np.indices((21, 40))
        mask = abs(z - 10) <= 3
        grid = np.zeros_like(x, float)
        grid[11:14, 15:20] = 0.22
        blocked = z >= 13
        original = grid.copy()
        section = resolve_section(
            RoadProfile(3, 2, 0.025, 0.12, 0.06, 0.02), {}, "wall"
        )
        validate_sections(
            GeometryAudit(),
            RoadTerrain(grid, mask, original=np.zeros_like(grid), blocked=blocked),
            [(sh.LineString([(2.5, 10.5), (38.5, 10.5)]), 6)],
            [section],
        )
        np.testing.assert_equal(grid[12:], original[12:])

    def test_road_side_of_building_contact(self):
        from orion_roads import RoadProfile, resolve_section, validate_sections
        from orion_validation import wall_contacts
        from orion_bridges import Deck

        z, x = np.indices((21, 40))
        mask = abs(z - 10) <= 3
        buildings = z >= 13
        survey = np.zeros_like(x, float)
        bank = survey.copy()
        bank[11:14, 15:20] = 0.4
        section = resolve_section(
            RoadProfile(3, 2, 0.025, 0.12, 0.06, 0.02), {}, "bank"
        )
        deck = Deck(np.array([[10, 13], [25, 13]]), np.zeros(2), 4, "span")
        clear = np.zeros_like(mask)
        for fixed, decks, expected in (
            (clear, [], "repaired"),
            (buildings, [], "review"),
            (clear, [deck], "review"),
        ):
            with self.subTest(expected=expected, bridge=bool(decks)):
                grid = bank.copy()
                audit = GeometryAudit()
                validate_sections(
                    audit,
                    RoadTerrain(
                        grid,
                        mask,
                        original=survey,
                        blocked=buildings | fixed,
                        wall_only=wall_contacts(mask, buildings, fixed, decks),
                    ),
                    [(sh.LineString([(2.5, 10.5), (38.5, 10.5)]), 6)],
                    [section],
                )
                self.assertEqual(
                    [(f["issue"], f["status"]) for f in audit.findings],
                    [("road.crossfall", expected)],
                )
                self.assertLessEqual(abs(grid - bank).max(), 0.20 + 1e-8)
                start = 13 if expected == "repaired" else 12
                np.testing.assert_equal(grid[start:], bank[start:])

    def test_shared_grade_budget(self):
        from orion_roads import (
            RoadProfile,
            apply_corrections,
            resolve_section,
            sample_stretches,
        )

        z, x = np.indices((21, 40))
        ground = x * 0.2
        mask = abs(z - 10) <= 3
        section = resolve_section(
            RoadProfile(3, 2, 0.025, 0.15, 0.10, 0.02), {}, "climb"
        )
        line = sh.LineString([(2.5, 10.5), (8.5, 10.5)])
        stretches = list(sample_stretches([(line, 6)], [section], mask))
        baseline = [stretches[0].measure(ground)]
        measured = baseline
        original = ground.copy()
        caps = {}
        # A small reduction in slope is safe once, but not twice.
        for _ in range(2):
            proposals = {(j, i): [-0.04] for j in range(9, 12) for i in range(7, 10)}
            measured = apply_corrections(
                ProfileFit(
                    RoadTerrain(ground, mask, original=original, limit=0.3),
                    stretches,
                    caps,
                ),
                measured,
                proposals,
                grade_baseline=baseline,
            )
            np.testing.assert_allclose(measured[0][0], 0.2 - 0.04 / 6)

    def test_shared_edge_budget(self):
        from orion_roads import apply_corrections

        ground = np.zeros((12, 12))
        mask = np.ones_like(ground, bool)
        original = ground.copy()
        caps = {}
        # Each rise is safe on its own but their combined edge exceeds 5%.
        for cell in ((5, 5), (6, 5)):
            apply_corrections(
                ProfileFit(
                    RoadTerrain(ground, mask, original=original, limit=0.3), [], caps
                ),
                [],
                {cell: [0.14]},
            )
        self.assertEqual(ground[5, 5], 0.14)
        self.assertEqual(ground[6, 5], 0)
        self.assertLessEqual(road_slopes(ground, mask)[2].max(), 0.05)

    def test_neighbour_rollback(self):
        from orion_roads import (
            apply_corrections,
            sample_stretches,
            RoadProfile,
            resolve_section,
        )

        ground = np.zeros((20, 35))
        mask = np.ones_like(ground, bool)
        line = sh.LineString([(1.5, 10.5), (31.5, 10.5)])
        section = resolve_section(
            RoadProfile(3, 2, 0.025, 0.1, 0.06, 0.01), {}, "crossing"
        )
        stretches = list(sample_stretches([(line, 6)], [section], mask))
        initial = [s.measure(ground) for s in stretches]
        # An overlapping road would gain a new vertical kink. A separate
        # change would steepen a metre edge outside the sampled line.
        proposals = {(z, x): [0.1] for z in range(9, 12) for x in range(15, 18)}
        proposals[4, 4] = [0.30]
        proposals[3, 29] = [0.02]
        apply_corrections(
            ProfileFit(
                RoadTerrain(ground, mask, original=ground.copy(), limit=0.3), stretches
            ),
            initial,
            proposals,
        )
        self.assertEqual(ground[3, 29], 0.02)
        self.assertEqual(np.count_nonzero(ground), 1)

    def test_profile_limits(self):
        from orion_roads import RoadProfile, resolve_section

        audit = GeometryAudit()
        policy = RoadProfile(3.5, 2, 0.025, 0.10, 0.06, 0.02)
        line = sh.LineString([(2, 10), (48, 10)])
        z, x = np.indices((21, 51))
        grid = 10 + 0.15 * x + 0.10 * z + np.maximum(0, x - 25) * 0.15
        original = grid.copy()
        section = resolve_section(policy, {}, "hill")
        audit.grade(
            grid,
            [(line, 7)],
            np.ones_like(grid, bool),
            abs(z - 10) <= 4,
            GradingContext(sections=[section]),
        )
        np.testing.assert_equal(grid, original)
        self.assertCountEqual(
            [f["issue"] for f in audit.findings],
            ["road.grade", "road.crossfall", "road.curvature"],
        )
