"""Roadside layout regression fixtures."""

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


class RoadsideLayout(unittest.TestCase):
    def test_shared_stop(self):
        from orion_roadside import approaches, shared_stop

        lines = [
            sh.LineString([(0, 0), (5, 0), (10, 0)]),
            sh.LineString([(18, 6), (10, 0)]),
            sh.LineString([(40, 6), (18, 6)]),
        ]
        network = approaches(lines)
        start = network[0, 0][0]
        result = shared_stop(network, start, {0, 1}, {2}, set())
        arm, distance = result
        self.assertEqual((arm.road, arm.direction), (2, 1))
        self.assertAlmostEqual(distance, 20)
        self.assertTrue(np.allclose(arm.at(3)[0], (21, 6)))
        self.assertEqual(shared_stop(network, arm, {0, 1}, {2}, set()), (arm, 0))
        self.assertIsNone(shared_stop(network, start, {0, 1}, {2}, {(5, 0)}))
        self.assertIsNone(shared_stop(network, start, {0, 1}, set(), set()))
        branch = approaches(lines + [sh.LineString([(5, 0), (5, 10)])])
        self.assertIsNone(shared_stop(branch, start, {0, 1}, {2}, set()))

    def test_shared_stop_limit(self):
        from orion_roadside import approaches, shared_stop

        lines = [
            sh.LineString([(0, 0), (6, 0), (13, 0)]),
            sh.LineString([(13, 0), (19, 0), (55, 0)]),
            sh.LineString([(19, 0), (19, 10)]),
        ]
        network = approaches(lines)
        arm, distance = shared_stop(network, network[6, 0][1], {0}, {1}, set())
        self.assertEqual(distance, 7)
        self.assertEqual(arm.length, 6)
        self.assertTrue(np.allclose(arm.at(3)[1], (-1, 0)))
        with self.assertRaises(ValueError):
            arm.at(7)

    def test_deck_lane(self):
        from orion_roads import deck_lane

        deck = sh.LineString([(4, 10), (44, 10)])
        self.assertTrue(np.allclose(deck_lane(deck, (20, 6), (5, 1), 8, -2), (20, 8)))
        self.assertTrue(
            np.allclose(deck_lane(deck, (20, 14), (-5, 1), 8, -2), (20, 12))
        )
        for position, heading in [
            ((3, 8), (1, 0)),
            ((20, 8), (0, 1)),
            ((20, 19), (1, 0)),
        ]:
            self.assertIsNone(deck_lane(deck, position, heading, 8, -2))

    def test_reversed_lane_centres(self):
        from orion_roads import lane_centres

        # Offsets are relative to travel, including unequal outer lanes.
        widths = [3, 3, 4]
        self.assertEqual(lane_centres(widths), [-3.5, -0.5, 3])
        self.assertEqual(lane_centres(widths, reverse=True), [-3, 0.5, 3.5])
        self.assertEqual(lane_centres([3, 3], reverse=True), [-1.5, 1.5])
        with self.assertRaises(ValueError):
            lane_centres([3, 0], reverse=True)

    def test_lane_centres(self):
        from orion_roads import lane_centres, lane_links

        self.assertEqual(lane_centres([5]), [0])
        self.assertEqual(lane_centres([3, 4, 3]), [-3.5, 0, 3.5])
        for widths in ([], [0], [3, -1], [np.nan]):
            with self.assertRaises(ValueError):
                lane_centres(widths)
        a, b, c = (50, 10), (70, 10), (86, 22)
        offset = lane_centres([3.6, 3.6])[0]
        nodes = lane_links([(a, b, offset, 10), (b, c, offset, 10)])
        axis = sh.LineString([a, b, c])
        self.assertLess(nodes[0][1], a[1])
        for x, y, *_ in nodes:
            self.assertAlmostEqual(axis.distance(sh.Point(x, y)), 1.8)

    def test_yield_setback(self):
        from orion_roadside import Approach
        from orion_roads import yield_setbacks, lane_links

        a, b = (28, 21), (28, 50)
        arm = Approach(0, sh.LineString([a, b]), 29, 1)
        stops = yield_setbacks([(arm, sh.box(10, 46, 60, 54))], 3)
        self.assertEqual(stops, {(a, b): 7})
        links = lane_links([(a, b, -1, 10), (b, a, -1, 10)], stops)
        self.assertEqual([n[4] for n in links if n[4]], [4.5])
        with self.assertRaises(ValueError):
            yield_setbacks([], -1)

    def test_shared_groups(self):
        from orion_roads import lane_features

        a, b, c, d, e = [(x, 10) for x in range(0, 50, 10)]
        edges = [(a, b), (b, a), (b, c), (c, b), (c, d), (d, c), (c, e)]
        ranges = [(2*i, 2*i+1, p, q) for i, (p, q) in enumerate(edges)]
        flags = lane_features(ranges, set(), set(edges[:-1]))
        groups = [mask >> 3 for _, _, mask in flags]
        self.assertEqual(groups, [1, 1, 1, 1, 2, 2])
        with self.assertRaises(ValueError):
            lane_features(ranges, set(), {(a, b)})

    def test_lane_features(self):
        from orion_roads import lane_links, lane_features

        a, b, c, d, e = (2, 1), (4, 1), (4, 4), (1, 4), (4, 8)
        sections = []
        lane_links([(u, v, 0, 6) for u, v in [(a, b), (b, c), (c, d), (c, e)]],
                   sections=sections)
        features = lane_features(sections, {(a, b), (b, c), (c, d)})
        self.assertEqual(features, [(0, 1, 1), (2, 3, 7), (4, 5, 1)])
        self.assertEqual(lane_features(sections, set()), [(2, 3, 2)])

    def test_lane_branches(self):
        from orion_roads import lane_links

        lanes = [
            ((0, 0), (0, 20), -1, 8),
            ((0, 20), (0, 40), -1, 8),
            ((0, 20), (20, 20), -1, 8),
            ((0, 20), (0, 0), -1, 8),
            ((0, 20.1), (-20, 20), -1, 8),
        ]
        branches = []
        nodes = lane_links(lanes, branches=branches)
        self.assertEqual(len(branches), 1)
        start, turn = branches[0]
        self.assertGreater(nodes[turn][0], 2)
        self.assertGreater(nodes[nodes[start][3]][1], 20)
        self.assertEqual(nodes, lane_links(lanes))

    def test_traffic_links(self):
        from orion_roads import lane_links

        lanes = [
            ((10, 12), (10, 32), -2, 9),
            ((10, 32), (10, 52), -2, 8),
            ((10, 32), (10, 12), -2, 9),
            ((10, 52.1), (10, 72), -2, 9),
        ]
        links = lane_links(lanes)
        index = 0
        for _ in range(len(links)):
            x, z, limit, following, hold = links[index]
            self.assertEqual(hold, 0)
            self.assertAlmostEqual(x, 12)
            if following == index:
                break
            self.assertGreater(links[following][1], z)
            index = following
        self.assertTrue(47 < z < 52)
        self.assertEqual(limit, 8)
        with self.assertRaises(ValueError):
            lane_links([((1, 2), (1, 2), 0, 5)])

    def test_edge_markers(self):
        from orion_roadside import edge_markers

        line = sh.LineString([(0, 0), (80, 0)])
        for sign in (-1, 1):
            row = list(edge_markers(line, 3, sign, 18, 450))
            np.testing.assert_allclose(row[0], [[9, -3 * sign], [sign, 0]])
            self.assertEqual(row[1][0][0], 27)
        bend = sh.LineString([(0, 0), (12, 0), (12, 40)])
        self.assertEqual(list(edge_markers(bend, 3, 1, 18, 450))[1][0][1], 6)
        with self.assertRaises(ValueError):
            list(edge_markers(line, 3, 1, 0, 450))

    def test_paired_markings(self):
        from orion_roadside import paired_strokes, marker_row

        line = sh.LineString([(0, 0), (12, 0)])
        a, b = paired_strokes(line, 0.15, 0.175)
        self.assertAlmostEqual(a.distance(b), 0.325)
        parts = [line, sh.LineString([(25, 0), (12, 0)])]
        points = [p[0] for p, _ in marker_row(parts, 3, 4.5)]
        np.testing.assert_allclose(np.diff(sorted(points)), 25 / 6)
        self.assertEqual(list(marker_row([], 3, 4.5)), [])
        with self.assertRaises(ValueError):
            list(marker_row(parts, 5, 4))
        with self.assertRaises(ValueError):
            paired_strokes(line, 0.15, -1)

    def test_deck_strokes(self):
        from orion_roadside import deck_strokes
        from orion_bridges import Deck

        deck = Deck(np.array([[0, 0], [5, 0], [10, 0]]), np.array([1, 3, 2]), 7, "span")
        strokes = list(deck_strokes(deck, sh.LineString([(2, 1), (8, 1)]), 0.15))
        np.testing.assert_allclose(
            strokes, [(2, 1, 1.8, 5, 1, 3, 0.15), (5, 1, 3, 8, 1, 2.4, 0.15)]
        )
        with self.assertRaises(ValueError):
            list(deck_strokes(deck, sh.LineString([(2, 4), (8, 4)]), 0.15))

    def test_terminal_station(self):
        from orion_roadside import approaches

        line = sh.LineString(
            [(40, 170 * 0.17), (30, 11.23), (21, 9.07), (10, 4), (0, 0)]
        )
        network = approaches([line])
        self.assertEqual(network[0, 0][0].length, line.length)
        self.assertLess(network[10, 4][0].length, line.length)

    def test_junction_alignment(self):
        from orion_roadside import junction_forks
        from orion_validation import GeometryAudit

        stem = sh.LineString([(-22, 0), (0, 0)])
        left = sh.LineString([(0, 0), (12, -3), (22, -3), (34, 0)])
        right = sh.LineString([(34, 0), (22, 3), (12, 3), (0, 0)])
        end = sh.LineString([(34, 0), (53, 0)])
        roads = [(stem, 7, 2, 0), (left, 4, 1, 1), (right, 4, 1, 1), (end, 7, 2, 0)]
        audit = GeometryAudit()
        forks = list(junction_forks(roads, audit))
        self.assertEqual(len(forks), 2)
        for _, _, fit in forks:
            self.assertAlmostEqual(fit.separator.length, 8.246, delta=0.01)
            self.assertAlmostEqual(abs(fit.arms[0].running.coords[0][1]), 1.75)
        self.assertEqual(audit.metrics["junctions"], 2)
        changed = roads.copy()
        changed[1] = (left, 7, 2, 1)
        self.assertFalse(list(junction_forks(changed, audit)))
        self.assertTrue(any(f["issue"] == "lane.allocation" for f in audit.findings))
        # A side road, an overpass and an ordinary count transition cannot
        # authorise construction of a new island or removal of a lane.
        side = sh.LineString([(0, 0), (0, -12)])
        through = sh.LineString([(0, 0), (23, 0)])
        crossing = sh.LineString([(10, -5), (10, 5)])
        audit = GeometryAudit()
        self.assertFalse(
            list(
                junction_forks(
                    [
                        roads[0],
                        (side, 6, 2, 0),
                        (through, 10, 3, 0),
                        (crossing, 7, 2, 0),
                    ],
                    audit,
                )
            )
        )
        self.assertEqual(audit.metrics["junctions"], 1)
        self.assertEqual(audit.findings[0]["issue"], "lane.transition")

    def test_through_links(self):
        from orion_roads import lane_links
        from orion_roadside import check_lane_links, align_fork_lanes, junction_forks
        from orion_validation import GeometryAudit

        a, b, c, d = (-20, 0), (0, 0), (20, 0), (0, 20)
        sections, branches = [], []
        nodes = lane_links(
            [(a, b, -1.75, 10), (b, c, 0, 10), (b, d, 0, 8)], None, branches, sections
        )
        audit = GeometryAudit()
        check_lane_links(nodes, sections, branches, audit)
        self.assertEqual(audit.metrics["junction_movements"], 2)
        self.assertEqual(len(audit.findings), 1)
        self.assertAlmostEqual(audit.findings[0]["gap_m"], 1.75)

        left = sh.LineString([b, (20, -5)])
        right = sh.LineString([b, (20, 5)])
        roads = [(sh.LineString([a, b]), 7, 2, 0), (left, 4, 1, 1), (right, 4, 1, -1)]
        _, _, fit = next(junction_forks(roads, GeometryAudit()))
        sections, branches = [], []
        edge = tuple(left.coords)
        nodes = lane_links(
            [(a, b, -1.75, 10), (*edge, 0, 10), (d, b, 0, 8)], None, branches, sections
        )
        first, last, *_ = sections[1]
        unchanged = nodes[last].copy()
        align_fork_lanes(nodes, sections, {edge: [(left, fit.arms[0])]})
        self.assertLess(nodes[first][1], -1.5)
        self.assertEqual(nodes[last], unchanged)
        audit = GeometryAudit()
        check_lane_links(nodes, sections, branches, audit)
        self.assertFalse(audit.findings)

    def test_passing_fork(self):
        from orion_roadside import passing_fork

        stem = sh.LineString([(-60, 0), (0, 0)])
        left = sh.LineString([(0, 0), (12, -0.4), (45, -6)])
        right = sh.LineString([(0, 0), (15, 2), (48, 14)])
        arms = [(left, 7), (right, 5)]
        fork = passing_fork(stem, 10.5, 1.75, arms)
        self.assertIsNotNone(fork)
        self.assertEqual(fork.separator.coords[0], (0, 1.75))
        self.assertGreater(fork.separator.coords[-1][0], 15)
        self.assertEqual(fork.arms[0].axis.coords[0], (0, -1.75))
        for branch, sign in zip(fork.arms, (-1, 1)):
            self.assertAlmostEqual(branch.running.coords[0][1], 3.5 * sign)
            self.assertTrue(fork.surface.covers(branch.running))
        self.assertIsNone(passing_fork(stem, 10.5, 1.75, arms[::-1]))
        self.assertIsNone(passing_fork(stem, 10.5, 1.75, [arms[0], (left, 5)]))
        self.assertIsNone(
            passing_fork(
                stem, 10.5, 1.75, [(left, 7), (sh.LineString([(0, 0), (3, 1)]), 5)]
            )
        )

    def test_fork_separator(self):
        from orion_roads import split_edges
        from orion_roadside import fork_separators

        stem = sh.LineString([(-20, 0), (0, 0)])
        upper = sh.LineString([(20, 8), (0, 0)])
        lower = sh.LineString([(0, 0), (20, -8)])
        roads = [(stem, 9, 0), (upper, 3, 1), (lower, 6, 1)]
        splits = split_edges(roads)

        def links(axis):
            return list(
                fork_separators(
                    [
                        (l, w, splits.get(i, ()), axis if i == 0 else None)
                        for i, (l, w, _) in enumerate(roads)
                    ]
                )
            )

        axis = sh.LineString([(-20, 1.5), (0, 1.5)])
        (extension,) = links(axis)
        self.assertEqual(extension.coords[0], axis.coords[-1])
        tip = sh.Point(extension.coords[-1])
        self.assertAlmostEqual(tip.distance(upper), 1.5)
        self.assertAlmostEqual(tip.distance(lower), 3)
        self.assertFalse(links(None))
        self.assertFalse(links(sh.LineString([(-20, -1.5), (0, -1.5)])))
        roads[1] = (upper.reverse(), 3, -1)
        roads[0] = (stem.reverse(), 9, 0)
        splits = split_edges(roads)
        self.assertTrue(links(axis.reverse())[0].equals(extension))
        splits.pop(2)
        self.assertFalse(links(axis))

    def test_alternating_lanes(self):
        from orion_roadside import passing_lanes

        # The middle section was digitised in reverse.
        a = sh.LineString([(0, 0), (50, 0)])
        b = sh.LineString([(100, 0), (50, 0)])
        c = sh.LineString([(100, 0), (150, 0)])
        links = [(a, -2), (b, 2), (c, 2)]
        runs = passing_lanes(links, 20)
        self.assertEqual(set(runs), {0, 1, 2})
        first, middle, last = [runs[i][0] for i in range(3)]
        self.assertEqual(first.coords[-1], middle.coords[-1])
        self.assertEqual(middle.coords[0], last.coords[0])
        self.assertEqual(middle.coords[0], (100, 0))
        self.assertEqual(middle.coords[-1], (50, -2))
        self.assertEqual(last.coords[-1], (150, 2))
        self.assertEqual(runs[2][1].coords[0], (120, -2))
        self.assertFalse(passing_lanes(links[:2], 20))
        self.assertFalse(
            passing_lanes(links + [(sh.LineString([(100, 0), (100, 20)]), None)], 20)
        )
        with self.assertRaises(ValueError):
            passing_lanes(links, 0)

    def test_footway_posts(self):
        from orion_roadside import FootwayPosts, PostClearance

        walks = sh.union_all(
            [sh.box(0, 0, 10, 2), sh.box(12, 0, 18, 1.1), sh.box(0, 2.3, 10, 3)]
        )
        fit = FootwayPosts(walks, PostClearance(0.12, 0.16, 1))
        np.testing.assert_allclose(fit.position((5, 0), (0, 1), 0.9), (5, 1.84))
        self.assertIsNone(fit.position((15, 0), (0, 1), 0.9))
        self.assertIsNone(fit.position((0.05, 0), (0, 1), 0.9))
        np.testing.assert_allclose(fit.position((25, 0), (0, -1), 0.9), (25, -0.9))
        with self.assertRaises(ValueError):
            FootwayPosts(walks, PostClearance(0.2, 0.1, 1))

    def test_widened_kerb(self):
        from orion_roadside import FootwayPosts, PostClearance

        fit = FootwayPosts(
            sh.box(0, 2, 10, 3.6),
            PostClearance(0.12, 0.16, 1),
            returns=[sh.box(0, -3, 10, 2)],
        )
        np.testing.assert_allclose(fit.position((5, 0), (0, 1), 0.85), (5, 3.44))
        np.testing.assert_allclose(fit.position((15, 0), (0, 1), 0.85), (15, 0.85))

    def test_furniture_validation(self):
        from orion_roadside import FootwayPosts, PostClearance
        from orion_validation import GeometryAudit

        audit = GeometryAudit()
        fit = FootwayPosts(
            sh.box(0, 0, 10, 1.6), PostClearance(0.12, 0.16, 1), audit=audit
        )
        p = fit.reserve((5, 0), (0, 1), 0.8, lambda p: True)
        np.testing.assert_allclose(p, [5, 1.44])
        self.assertIsNone(fit.reserve((5, 0), (0, 1), 0.8, lambda p: False))
        self.assertEqual(audit.metrics["validated_footway_posts"], 1)
        for point in [(5, 0.8), (5, 1.59)]:
            with self.assertRaises(ValueError):
                fit.validate(point, (0, 1))
        self.assertEqual(len(audit.findings), 2)
        self.assertTrue(all(f["status"] == "error" for f in audit.findings))

    def test_broken_lines(self):
        from orion_roadside import dashes

        line = sh.LineString([(0, 0), (20, 0)])
        marks = list(dashes(line, 2, 4, 0.1, 3))
        self.assertEqual([mark.bounds[0] for mark in marks], [3, 9, 15])
        self.assertAlmostEqual(sum(m.area for m in marks), 0.6)
        with self.assertRaises(ValueError):
            list(dashes(line, 0, 4, 0.1))

    def test_rail_clearance(self):
        from orion_roadside import rail_panels

        line = sh.LineString([(0, 2), (7, 2), (7, 7)])
        gap = sh.box(2, 1, 4, 3)
        panels = list(rail_panels(line, gap, 2))
        self.assertAlmostEqual(sum(p.length for p in panels), 10)
        for panel in panels:
            self.assertLessEqual(panel.length, 2)
            self.assertAlmostEqual(panel.intersection(gap).length, 0)
        self.assertFalse(list(rail_panels(line, line.buffer(2), 2)))

    def test_posts(self):
        from orion_roadside import frame, stations, PostIndex

        line = sh.LineString([(0, 0), (60, 0)])
        self.assertEqual(list(stations(line, 30, 5)), [15, 45])
        self.assertFalse(list(stations(sh.LineString([(0, 0), (8, 0)]), 30, 5)))
        for sign in (-1, 1):
            p, along, left = frame(line, 15, sign)
            np.testing.assert_allclose(p + 4 * left, [15, -4 * sign])
            np.testing.assert_allclose(along, [sign, 0])
        posts = PostIndex([sh.Point(15, 4)], [sh.Point(45, 0)])
        self.assertFalse(posts.accept((15, 4), 1, 5, 10))
        self.assertFalse(posts.accept((45, 4), 1, 5, 10))
        self.assertTrue(posts.accept((15, -4), 1, 5, 10))
        self.assertFalse(posts.accept((16, -4), 1, 5, 10))
