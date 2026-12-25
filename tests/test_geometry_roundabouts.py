"""Roundabout, traffic calming and boundary context fixtures."""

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
from test_geometry_subways import pinch
from test_geometry_subways import ring_fixture


class RoundaboutEntries(unittest.TestCase):

    def test_exit_arms(self):
        from orion_roundabouts import arm_corner, exit_arms

        # The exit runs against digitisation, across a seam in the north rim.
        roads = [
            (sh.LineString([(0, 0), (30, 0), (45, 0)]), 8, 1),
            (sh.LineString([(45, 0), (60, 0), (60, 60), (0, 60), (0, 0)]), 8, 1),
            (sh.LineString([(60, -50), (60, 0)]), 5, -1),
            (sh.LineString([(30, -50), (30, 0)]), 6, 0),
        ]
        shared, site = exit_arms(roads, [0, 1])
        self.assertEqual(shared.road, 3)
        self.assertEqual(shared.outgoing.coords[0], (30, 0))
        self.assertEqual(shared.following.length, 30)
        self.assertIsNone(site.following)
        patch = arm_corner(shared, 8, 6, 6)
        for point in (sh.Point(26.5, -4.5), sh.Point(33.5, -4.5)):
            self.assertTrue(patch.covers(point))
            self.assertIsNone(arm_corner(shared, 8, 6, 6, point))
        # The next arm leaves only 15 m of usable arc for this entry.
        self.assertIsNone(arm_corner(shared, 8, 6, 14))
        self.assertEqual(site.road, 2)
        self.assertEqual(site.outgoing.coords[0], (60, 0))
        self.assertEqual(site.arc.length, 30)
        self.assertFalse(list(exit_arms(roads, [0])))
        roads[2] = (roads[2][0], 5, 1)
        self.assertEqual([s.road for s in exit_arms(roads, [0, 1])], [3])

    def test_parallel_departures(self):
        from orion_roundabouts import LaneGraph, ease_departures
        from orion_validation import GeometryAudit

        a, b, c = (0, 0), (10, 0), (20, -10)
        sections = [(0, 1, a, b), (2, 3, a, b), (4, 6, b, c)]
        points = [(4, 2), (8, 2), (4, -2), (8, -2), (11, -1), (14, -5), (17, -8)]
        nodes = [[x, y, 10, n, 0] for (x, y), n in zip(points, [1, 4, 3, 4, 5, 6, 6])]
        pavement = sh.box(-10, -15, 25, 10)
        audit = GeometryAudit()
        ease_departures(
            LaneGraph(nodes, sections, []), {(a, b)}, {(b, c)}, pavement, audit
        )
        self.assertEqual([tuple(n[:2]) for n in nodes[:4]], points[:4])
        # Shortening the outer turn would sharpen the inner one here.
        self.assertEqual(nodes[4][:2], list(points[4]))
        nodes[4][:2] = (12, -1)
        nodes[5][:2] = (15, -3)
        ease_departures(
            LaneGraph(nodes, sections, []), {(a, b)}, {(b, c)}, pavement, audit
        )
        self.assertEqual(nodes[4][:2], [13.5, -2])
        self.assertEqual(nodes[-1][:2], list(points[-1]))
        # A second feeder from outside the ring makes this exit ambiguous.
        nodes[4][:2] = points[4]
        ease_departures(
            LaneGraph(nodes, sections, [(0, 4)]), {(a, b)}, {(b, c)}, pavement, audit
        )
        self.assertEqual(nodes[4][:2], list(points[4]))

    def test_exit_corner(self):
        from orion_roundabouts import exit_corner, departure

        incoming = sh.LineString([(10, 90), (90, 90)])
        outgoing = sh.LineString([(90, 90), (90, 10)])
        corner = exit_corner((incoming, 8), (outgoing, 6), 20)
        self.assertTrue(corner.contains(sh.Point(85, 84)))
        self.assertFalse(corner.contains(sh.Point(80, 77)))
        centre = sh.Point(67, 66)
        self.assertAlmostEqual(corner.distance(centre), 20, delta=0.005)
        self.assertIsNone(exit_corner((incoming, 8), (outgoing.reverse(), 6), 20))
        self.assertIsNone(
            exit_corner((incoming, 8), (sh.LineString([(90, 90), (90, 85)]), 6), 20)
        )
        self.assertIsNone(
            exit_corner((incoming, 8), (outgoing, 6), 20, sh.Point(85, 84))
        )
        pavement = incoming.buffer(4) | outgoing.buffer(3) | corner
        points = [(75, 88), (90, 87), (90, 82), (90, 78), (90, 74)]
        path = departure(points, (1, 0), pavement, 1)
        self.assertLess(path[1][0], 90)
        self.assertTrue(pavement.covers(sh.LineString(path).buffer(1)))
        self.assertIsNone(departure(points, (1, 0), outgoing.buffer(3), 1))

    def test_approach_dashes(self):
        from orion_roundabouts import approach_dashes

        arcs = [(sh.LineString([(50, 50), (60, 50)]), 8)]
        clear = sh.box(55, 42, 55.1, 45)
        crossing = sh.box(55, 44, 55.1, 47)
        self.assertEqual(approach_dashes([clear, crossing], arcs), [clear])
        self.assertEqual(approach_dashes([clear, crossing], []), [clear, crossing])

    def test_circulating_bends(self):
        from orion_roundabouts import circulating_marks

        ring = sh.Point(150, 60).buffer(35, quad_segs=6).exterior
        marks = circulating_marks(ring, 4, 2, 0.1, tolerance=0.15)
        paint = sh.union_all(marks)
        self.assertTrue(ring.buffer(0.201).covers(paint))
        self.assertFalse(ring.buffer(0.1).covers(paint))
        self.assertEqual(len(marks), 36)
        with self.assertRaises(ValueError):
            circulating_marks(ring, 4, 2, 0.1, tolerance=-1)

    def test_circulating_marks(self):
        from orion_roundabouts import circulating_marks

        ring = sh.box(101, 204, 122, 224).exterior
        marks = circulating_marks(ring, 4, 2, 0.1)
        self.assertEqual(len(marks), 14)
        for mark in marks:
            self.assertAlmostEqual(mark.intersection(ring).length, 4)
        self.assertTrue(
            sh.union_all(marks).equals(
                sh.union_all(circulating_marks(sh.reverse(ring), 4, 2, 0.1))
            )
        )
        gaps = sh.line_merge(ring - sh.union_all(marks))
        for gap in sh.get_parts(gaps):
            self.assertAlmostEqual(gap.length, 82 / 14 - 4)
        self.assertFalse(circulating_marks(sh.LineString([(1, 0), (45, 0)]), 4, 2, 0.1))
        with self.assertRaises(ValueError):
            circulating_marks(ring, 4, 0, 0.1)

    def test_export_precision(self):
        from orion_roundabouts import EntryPaint, marking

        (site,) = ring_fixture(1)
        args = site, 1, 6
        original = marking(*args, EntryPaint(0.6, 0.3, 0.203))
        surface = sh.set_precision(original.envelope, 0.01)
        self.assertFalse(surface.covers(original))
        self.assertIsNone(marking(*args, EntryPaint(0.6, 0.3, 0.203), surface=surface))
        self.assertIsNone(
            marking(
                *args,
                EntryPaint(0.6, 0.3, 0.203, grid_size=0.01),
                surface=surface.buffer(-0.05)
            )
        )
        rounded = marking(
            *args, EntryPaint(0.6, 0.3, 0.203, grid_size=0.01), surface=surface
        )
        self.assertTrue(surface.covers(rounded))
        self.assertEqual(len(rounded.geoms), len(original.geoms))
        self.assertFalse(rounded.intersects(site.rim))
        self.assertTrue(marking(*args, EntryPaint(0.6, 0.3, 0.203)).equals(original))
        with self.assertRaises(ValueError):
            marking(*args, EntryPaint(0.6, 0.3, 0.203, grid_size=-1))

    def test_directions(self):
        from orion_roundabouts import EntryPaint, marking, entries

        self.assertFalse(ring_fixture(-1))
        self.assertFalse(ring_fixture(1, True))
        self.assertFalse(
            list(entries([(sh.LineString([(0, 0), (2, 0)]), 3)], [0], [1]))
        )
        for reverse in (False, True):
            (site,) = ring_fixture(0, reverse)
            for side in (-1, 1):
                ink = marking(site, side, 3, EntryPaint(0.6, 0.3, 0.2))
                self.assertLess(ink.bounds[2], 8)
                self.assertGreater((20 - ink.centroid.y) * side, 0)
                self.assertGreater(ink.area, 0.3)
        (site,) = ring_fixture(1)
        ink = marking(site, 1, 6, EntryPaint(0.6, 0.3, 0.2))
        self.assertLess(ink.bounds[1], 18)
        self.assertGreater(ink.bounds[3], 22)
        with self.assertRaises(ValueError):
            marking(site, 1, 7, EntryPaint(0.6, 0.3, 0.2))
        from dataclasses import replace

        short = replace(site, arm=replace(site.arm, station=1))
        self.assertIsNone(marking(short, 1, 3, EntryPaint(0.6, 0.3, 0.2)))


class RoundaboutBoards(unittest.TestCase):
    def test_validation(self):
        from orion_roundabouts import EntryPaint, board, marking, validate

        (site,) = ring_fixture()
        audit = GeometryAudit()
        ink = marking(site, 1, 3, EntryPaint(0.6, 0.3, 0.2))
        empty = sh.GeometryCollection()
        road = site.rim.boundary.buffer(0.01) | site.arm.line.buffer(
            3, cap_style="flat"
        )
        self.assertIsNone(board(site, 2, site.island, lambda p: True))
        positions = []

        def reserve(p):
            positions.append(p)
            return len(positions) > 1

        sign = board(site, 2, empty, reserve)
        p, face = sign
        self.assertLess(face[0], -0.9)
        self.assertTrue(site.island.contains(sh.Point(p)))
        self.assertGreater(len(positions), 1)
        self.assertFalse(validate(site, (road, ink), ink, (None, 2), audit))
        for visible, bad in [(empty, sign), (ink, (p, -face)), (ink, ([10, 20], face))]:
            with self.assertRaises(ValueError):
                validate(site, (road, visible), ink, (bad, 2), audit)
        self.assertTrue(validate(site, (road, ink), ink, (sign, 2), audit))


class TrafficCalming(unittest.TestCase):
    def test_through(self):
        audit = GeometryAudit()
        site = pinch(audit)
        self.assertTrue(site.surface.contains(sh.Point(31, 22.4)))
        self.assertFalse(site.surface.contains(sh.Point(38, 22)))
        self.assertTrue(site.surface.contains(sh.Point(38, 21.7)))
        self.assertEqual(site.yielding().at(0)[0].tolist(), [46, 20])
        self.assertEqual(pinch(audit, -1, True).yielding().at(0)[0].tolist(), [46, 20])
        self.assertIsNone(pinch(audit, 0).yielding())
        self.assertIsNone(pinch(audit, length=3))
        self.assertIsNone(
            pinch(audit, extra=[(sh.LineString([(30, 20), (30, 40)]), 5)])
        )
        self.assertTrue(all(f["status"] == "review" for f in audit.findings))


class InformalCrossing(unittest.TestCase):
    def test_dropped_kerbs(self):
        from orion_calming import AccessEvidence, RampProfile, dropped_kerbs, opening

        audit = GeometryAudit()
        site = pinch(audit)
        paving = sh.box(30, 15, 46, 25) - site.surface
        empty = sh.GeometryCollection()
        access = opening(
            site,
            (site.surface, paving, empty),
            AccessEvidence([], True, False),
            audit,
            width=2,
        )
        self.assertIsNotNone(access)

        def fit(candidate, pavement=paving, paint=empty):
            return dropped_kerbs(
                site,
                candidate,
                (pavement, paint),
                audit,
                RampProfile(run=1.5, warning=0.6, margin=0.1),
            )

        self.assertFalse(fit(None))
        drops = fit(access)
        self.assertEqual(len(drops), 2)
        for drop in drops:
            self.assertAlmostEqual(drop.warning.area, 1.2)
            self.assertAlmostEqual(sh.union_all(drop.panels).area, 5 * 1.5)
            self.assertAlmostEqual(sum(p.area for p in drop.panels), 5 * 1.5)
            a, b, c = drop.frame
            self.assertAlmostEqual(np.linalg.norm(c - (a + b) / 2), 1.5)
            self.assertAlmostEqual(site.surface.distance(sh.Point(a)), 0)
        access.tactile = False
        self.assertTrue(all(d.warning.is_empty for d in fit(access)))
        with self.assertRaises(ValueError):
            fit(access, empty)
        with self.assertRaises(ValueError):
            fit(access, paint=access.corridor)

    def test_opposite_frontage(self):
        from orion_calming import opposite_frontage

        audit = GeometryAudit()
        site = pinch(audit)
        path = sh.LineString([(20, 30), (50, 30)])
        home = sh.box(34, 7, 43, 10)

        def supports(paths, buildings, barriers=(), road=site.surface, reverse=False):
            return opposite_frontage(
                pinch(audit, reverse=reverse),
                road,
                (sh.STRtree(paths), sh.STRtree(buildings), sh.STRtree(barriers)),
                reach=10,
            )

        self.assertTrue(supports([path], [home]))
        self.assertTrue(supports([path], [home], reverse=True))
        self.assertFalse(supports([path], []))
        self.assertFalse(supports([path], [sh.box(34, 27, 43, 28)]))
        self.assertFalse(supports([path], [sh.box(34, 3, 43, 7)]))
        self.assertFalse(
            supports([path], [home], [sh.LineString([(32, 26), (44, 26)])])
        )
        self.assertFalse(
            supports([path], [home], road=site.surface | sh.box(32, 12, 44, 14))
        )

    def test_access(self):
        from orion_calming import AccessEvidence, opening

        audit = GeometryAudit()
        site = pinch(audit)
        paving = sh.box(30, 15, 46, 25) - site.surface

        def decide(
            walk, context, links=(), blocked=sh.GeometryCollection(), prohibited=False
        ):
            return opening(
                site,
                (site.surface, walk, blocked),
                AccessEvidence(links, context, prohibited),
                audit,
                width=2.4,
            )

        self.assertIsNotNone(decide(paving, True))
        self.assertIsNone(decide(paving, False))
        self.assertIsNone(decide(paving, True, prohibited=True))
        self.assertIsNone(decide(paving & sh.box(30, 20, 46, 25), True))
        self.assertIsNone(decide(paving, True, blocked=sh.Point(38, 22.5)))
        link = sh.LineString([(37, 10), (37, 30)])
        result = decide(paving, False, [link])
        self.assertAlmostEqual(result.centre[0], 37)
        self.assertTrue(result.landings.contains(sh.Point(37, 22.4)))


class CalmingValidation(unittest.TestCase):
    def test_clearance(self):
        from orion_calming import AccessEvidence, CrossingPosts, opening, validate

        audit = GeometryAudit()
        site = pinch(audit, 0)
        road = site.surface
        paving = sh.box(30, 15, 46, 25) - road
        access = opening(
            site,
            (road, paving, sh.GeometryCollection()),
            AccessEvidence([], True, False),
            audit,
            width=2.4,
        )

        def check(posts):
            return validate(site, road, ([], 0), posts, audit)

        with self.assertRaises(ValueError):
            check(CrossingPosts(access, [(38, 22.5)]))
        self.assertFalse(check(CrossingPosts(access, [(40, 22.5)])))
        with self.assertRaisesRegex(ValueError, "kerb"):
            check(CrossingPosts(access, [(40, 24)], max_kerb=0.65))
        corners = [(x, y) for x in (36, 40) for y in (17.7, 22.3)]
        self.assertTrue(check(CrossingPosts(access, corners, max_kerb=0.65)))
        self.assertEqual(audit.metrics["validated_kerb_bollards"], 4)
        self.assertFalse(check(CrossingPosts(access, corners[:-1], max_kerb=0.65)))

        self.assertTrue(check(CrossingPosts(access, [(40, 22.5), (40, 17.5)])))
        self.assert_finish(access, paving, audit)

    def assert_finish(self, access, paving, audit):
        from orion_calming import check_finish

        with self.assertRaises(ValueError):
            check_finish(
                access, access.landings, paving, sh.GeometryCollection(), audit
            )
        with self.assertRaises(ValueError):
            check_finish(
                access,
                access.landings,
                paving - access.landings,
                sh.Point(38, 20).buffer(0.1),
                audit,
            )
        check_finish(
            access,
            access.landings,
            paving - access.landings,
            sh.GeometryCollection(),
            audit,
        )

    def test_conflict(self):
        from orion_calming import CrossingPosts, validate

        audit = GeometryAudit()
        site = pinch(audit)
        signs = [(1, (-1, 0), True), (-1, (1, 0), False)]
        self.assertTrue(
            validate(site, site.surface, (signs, -1), CrossingPosts(None, []), audit)
        )
        self.assertFalse(
            validate(site, site.surface, (signs[:1], 1), CrossingPosts(None, []), audit)
        )
        self.assertFalse(
            validate(
                site,
                site.surface,
                ([(1, (1, 0), True), signs[1]], -1),
                CrossingPosts(None, []),
                audit,
            )
        )
        with self.assertRaises(ValueError):
            validate(
                site,
                site.surface - sh.box(37, 18, 39, 20),
                (signs, -1),
                CrossingPosts(None, []),
                audit,
            )
        self.assertEqual(audit.findings[-1]["status"], "error")
        self.assertTrue(
            validate(site, site.surface, (signs, -1), CrossingPosts(None, []), audit)
        )


class BoundaryContext(unittest.TestCase):
    def test_uses(self):
        from orion_plots import Profile, shared

        a, b = sh.box(0, 0, 10, 20), sh.box(10, 0, 20, 20)
        houses = [sh.box(2, 2, 7, 8), sh.box(12, 2, 17, 8)]

        def candidates(plots, zones, buildings):
            return list(shared(plots, zones, buildings, GeometryAudit()))

        profile = Profile(1, 100, 500, 1.6, True)
        field = Profile(2, 100, 500, 1.1, False)
        both = sh.box(0, 0, 20, 20)
        result = candidates([a, b], [(both, profile)], houses)
        self.assertEqual(len(result), 1)
        self.assertTrue(result[0][0].equals(sh.LineString([(10, 0), (10, 20)])))
        self.assertFalse(candidates([a, b], [(both, profile)], houses[:1]))
        self.assertFalse(candidates([a, b], [(a, profile), (b, field)], houses))
        self.assertFalse(candidates([a], [(both, field)], []))
        self.assertEqual(len(candidates([a, b], [(both, field)], [])), 1)


class BoundaryAccess(unittest.TestCase):
    def test_gate_at_road_mouth(self):
        from orion_plots import EntranceSurvey, entrances

        line = sh.LineString([(10, 10), (10, 40)])
        through = sh.LineString([(0, 10), (40, 10)])

        def solve(connected):
            audit = GeometryAudit()
            routes = [(line, 3.5)]
            if connected:
                routes.append((through, 7))
            result = list(
                entrances(
                    [((10, 12), 1.6, True)],
                    routes,
                    EntranceSurvey(
                        [],
                        [],
                        [line.buffer(1.75), through.buffer(4.6)],
                        sh.box(0, 0, 40, 40),
                    ),
                    audit,
                )
            )
            return result, audit.findings[-1]

        self.assertFalse(solve(False)[0])
        result, record = solve(True)
        self.assertEqual(record["status"], "repaired")
        self.assertEqual(len(result), 1)
        self.assertGreater(result[0][0][1], 14.8)
        self.assertLessEqual(result[0][0][1], 15.5)

    def test_built_jambs_and_setback(self):
        from orion_plots import EntranceSurvey, entrances

        path = sh.LineString([(2, 10), (18, 10)])

        def resolve(solids, leaf):
            audit = GeometryAudit()
            result = list(
                entrances(
                    [((10, 10), 1.6, leaf)],
                    [(path, 1.8)],
                    EntranceSurvey(
                        [],
                        [],
                        [path.buffer(0.9), *solids],
                        sh.box(0, 0, 20, 20),
                        buildings=solids,
                    ),
                    audit,
                )
            )
            return result, audit.findings[-1]["status"]

        returns = [sh.box(8, 2, 12, 8.85), sh.box(8, 11.15, 12, 18)]
        self.assertEqual(resolve(returns, False), ([], "confirmed"))
        self.assertEqual(resolve(returns, True), ([], "review"))
        self.assertEqual(
            resolve(returns + [sh.box(9, 9, 11, 11)], False), ([], "review")
        )
        result, status = resolve([sh.box(9.6, 11.2, 10.4, 18)], True)
        self.assertEqual(status, "repaired")
        self.assertEqual(len(result), 1)
        self.assertLessEqual(abs(result[0][0][0] - 10), 1)
        self.assertEqual(resolve([returns[0]], False), ([], "review"))

    def test_gate(self):
        from orion_plots import GateSite, gate

        audit = GeometryAudit()
        route = sh.box(9, 0, 11, 20)

        def fit(obstacles):
            return gate(
                (10, 10),
                (1, 0),
                (3.4, True),
                GateSite(sh.STRtree([route, *obstacles]), sh.box(0, 0, 20, 20)),
                audit,
            )

        a, b, leaf = fit([])
        self.assertTrue(leaf)
        self.assertAlmostEqual(a[1], 10)
        self.assertLess(min(a[0], b[0]), 9)
        self.assertGreater(max(a[0], b[0]), 11)
        self.assertFalse(fit([sh.box(1, 8, 19, 9.5), sh.box(1, 10.5, 19, 12)])[2])
        self.assertIsNone(fit([sh.box(1, 1, 19, 19)]))
        self.assertEqual([f["status"] for f in audit.findings], ["repaired", "review"])

    def test_existing_returns(self):
        from orion_plots import EntranceSurvey, entrances

        # A narrow mapped walk stops between two existing fence ends.
        walk = sh.LineString([(5, 10), (15, 10)])
        fixed = [walk.buffer(0.9), sh.box(9, 0, 11, 8.55), sh.box(9, 11.45, 11, 20)]
        result = list(
            entrances(
                [((10, 10), 1.6, True)],
                [(walk, 1.8)],
                EntranceSurvey([], [], fixed, sh.box(0, 0, 20, 20)),
                GeometryAudit(),
            )
        )
        self.assertEqual(len(result), 1)
        a, b, folded, sweep = result[0]
        self.assertTrue(folded)
        self.assertAlmostEqual(a[0], b[0])
        self.assertGreater(abs(b[1] - a[1]), 2.25)

    def test_short_end(self):
        from orion_plots import fences, Profile

        line = sh.LineString([(1, 4), (1.2, 4.1), (7, 4)])
        joins = [(sh.Point(1, 4), 3.0)]
        panels = list(
            fences([(line, Profile(1, 0, 500, 1.4, True))], [], joins, GeometryAudit())
        )
        self.assertTrue(panels)
        for p, kind, h, k in panels:
            self.assertLessEqual(abs(h - k), 0.3 * p.length + 0.001)

    def test_transition(self):
        from orion_plots import fences, Profile

        line = sh.LineString([(1, 4), (11, 4)])
        parts = list(
            fences(
                [(line, Profile(1, 0, 500, 1.7, True))],
                [],
                [(sh.Point(1, 4), 1.0)],
                GeometryAudit(),
            )
        )
        self.assertLess(parts[0][2], 1.7)
        self.assertEqual(parts[-1][3], 1.7)
        for a, b in zip(parts, parts[1:]):
            self.assertEqual(a[3], b[2])


class BoundaryValidation(unittest.TestCase):
    def test_preserve_passage(self):
        from orion_plots import verify

        corners = [(0, 0), (2, 0), (2, 2), (0, 2), (0, 0)]
        loop = [(sh.LineString([a, b]), 2, 1, 1) for a, b in zip(corners, corners[1:])]
        audit = GeometryAudit()
        self.assertEqual(len(list(verify(loop, [], audit))), 3)
        self.assertEqual(audit.findings[0]["issue"], "boundary.final")

    def test_final_review(self):
        from orion_plots import verify

        audit = GeometryAudit()
        panel = (sh.LineString([(1, 2), (3, 2)]), 1, 1.4, 1.5)
        self.assertEqual(list(verify([panel, panel], [], audit)), [panel])
        self.assertEqual(list(verify([panel], [sh.Point(2, 2)], audit)), [])
        self.assertEqual(len(audit.findings), 2)
        self.assertEqual(list(verify([panel], [], audit)), [panel])

    def test_clip(self):
        from orion_plots import fences, Profile

        line = sh.LineString([(0, 8), (30, 8)])
        blocked = sh.box(9, 4, 13, 12)
        audit = GeometryAudit()

        def build(height):
            return list(
                fences(
                    [(line, Profile(1, 0, 500, height, True))] * 2, [blocked], [], audit
                )
            )

        with self.assertRaises(ValueError):
            build(float("nan"))
        panels = build(1.5)
        self.assertTrue(panels)
        self.assertTrue(
            all(p.distance(blocked) > 0.2 and p.length <= 2.002 for p, *_ in panels)
        )
        self.assertLess(sum(p.length for p, *_ in panels), 26)
        self.assertTrue(audit.metrics["context_clipped_m"] > 0)
