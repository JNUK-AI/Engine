"""Subway, junction priority and yield regression fixtures."""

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
from test_geometry_buildings import layout


class Branch(NamedTuple):
    """Branch length in metres, signed traffic direction and coordinate order."""

    length: float = 25
    flow: int = 0
    reverse: bool = False


def junction_fixture(audit, cross=False, rank=2, branch=Branch(), blocked=()):
    from orion_junctions import Road, junctions

    p = (30, 30)
    line = sh.LineString([(30, 30 - branch.length), p])
    roads = [
        Road(sh.LineString([(0, 30), p]), 6, rank, 0, "A"),
        Road(sh.LineString([(60, 30), p]), 6, rank, 0, "A"),
        Road(line.reverse() if branch.reverse else line, 6, 1, branch.flow, "B"),
    ]
    if cross:
        roads.append(Road(sh.LineString([p, (30, 60)]), 6, 1, 0, "B"))
    return list(junctions(roads, set(blocked), audit))


class PedestrianSubways(unittest.TestCase):
    def setUp(self):
        from orion_subways import Access, Profile

        self.profile = Profile(2.6, 2.3, 0.22, 0.16, 0.28, 1 / 12, 1.15, 0.90, 0.45)
        self.line = sh.LineString([(40, 30), (40, 46)])
        self.grid = np.full((80, 80), 12.0)
        self.ends = [
            [Access(sh.LineString([p, (x, p[1])]), 1.6, x < 40) for x in (20, 72)]
            for p in self.line.coords
        ]

    def test_openings_and_road(self):
        from orion_subways import SubwaySite, fit

        road = sh.box(0, 34, 80, 42)
        cells, faces, grades, steps = fit(
            self.line, self.ends, SubwaySite(self.grid, road), self.profile
        )
        self.assertEqual(steps, [16, 16])
        self.assertEqual(len(grades), 2)
        self.assertTrue(all(z < 34 or z >= 42 for x, z in cells))
        self.assertTrue(np.all(self.grid == 12))
        self.assertEqual(set(k for k, _ in faces), set("GFTCWLRBHP"))
        for kind, tri in faces:
            if kind in ("T", "C"):
                np.testing.assert_allclose(tri[:, 1], 9.48 if kind == "T" else 11.78)
        # Every removed metre is covered by a replacement or an access face.
        area = sum(
            sh.Polygon(tri[:, [0, 2]]).area
            for kind, tri in faces
            if kind in ("F", "G", "P")
        )
        self.assertAlmostEqual(area, len(cells), places=3)

    def test_flush_crossfall_and_protected_edges(self):
        from orion_subways import SubwaySite, fit, elevation

        self.grid += np.arange(80)[:, None] * 0.05
        branch = sh.LineString([(20, 30), (16, 30)])
        _, faces, _, steps = fit(
            self.line,
            self.ends,
            SubwaySite(self.grid, sh.Polygon(), [(branch, 1.6)]),
            self.profile,
        )
        # Every vertical face is a genuine riser. No extra strip at the lip.
        self.assertEqual(sum(k == "R" for k, t in faces), 2 * sum(steps))
        lips = [v for k, t in faces if k == "F" for v in t if v[0] in (20, 72)]
        self.assertGreaterEqual(len(lips), 8)
        for x, y, z in lips:
            self.assertAlmostEqual(y, elevation(self.grid, np.array([x, z])), places=3)
        self.assertTrue(
            any(
                k == "P" and sh.Polygon(t[:, [0, 2]]).covers(sh.Point(19.5, 30))
                for k, t in faces
            )
        )
        self.assertEqual(sum(k == "H" for k, t in faces), 8)
        guards = sh.union_all(
            [sh.LineString(t[:2, [0, 2]]) for k, t in faces if k == "B"]
        )
        for z in (32.5, 43.5):
            self.assertTrue(guards.covers(sh.LineString([(38.7, z), (41.3, z)])))
        for z in (30, 46):
            self.assertFalse(guards.intersects(sh.LineString([(19, z), (73, z)])))
        for k, (a, b, c) in faces:
            if k in ("B", "H"):
                self.assertAlmostEqual(
                    c[1] - a[1],
                    self.profile.parapet if k == "B" else self.profile.handrail,
                    places=3,
                )

    def test_move_only_limiting_mouth_and_preserve_survey(self):
        from orion_subways import SubwaySite, fit

        # A shallow bank near the first portal limits the entire flat roof.
        self.grid[31:33, 38:42] = 11.5
        self.grid[29:31, 71:73] = 11.8
        self.grid[45:47, 71:73] = 11.8
        original = self.grid.copy()
        info = {}
        _, faces, grades, _ = fit(
            self.line,
            self.ends,
            SubwaySite(self.grid, sh.box(0, 34, 80, 42)),
            self.profile,
            diagnostics=info,
        )
        self.assertGreater(info["portal_setbacks"][0], 2.5)
        self.assertEqual(info["portal_setbacks"][1], 2.5)
        self.assertLessEqual(max(grades), self.profile.grade)
        np.testing.assert_array_equal(self.grid, original)
        for k, t in faces:
            if k == "C":
                self.assertLessEqual(t[0, 1] + self.profile.slab, 12.0001)
        # A genuine steep approach on a flat roof still needs review.
        _, _, grades, _ = fit(
            self.line,
            self.ends,
            SubwaySite(np.full_like(self.grid, 12), sh.Polygon()),
            self.profile,
        )
        self.assertGreater(max(grades), self.profile.grade)

    def test_retract_from_paving_and_fit_short_stairs(self):
        from orion_subways import SubwaySite, fit, Access

        self.ends[1][0] = Access(sh.LineString([(40, 46), (34, 46)]), 1.5, True)
        paving = sh.box(36, 32, 44, 35)
        info = {}
        _, faces, _, steps = fit(
            self.line,
            self.ends,
            SubwaySite(self.grid, paving),
            self.profile,
            diagnostics=info,
        )
        self.assertLess(info["portal_setbacks"][0], 2)
        self.assertEqual(steps, [16, 16])
        for kind, tri in faces:
            if kind == "F":
                self.assertFalse(sh.Polygon(tri[:, [0, 2]]).intersects(paving))

    def test_upper_walk_continues_around_opening(self):
        from orion_subways import SubwaySite, fit

        path = sh.LineString([(32, 31.8), (48, 31.8)])
        info = {}
        _, faces, _, _ = fit(
            self.line,
            self.ends,
            SubwaySite(self.grid, sh.Polygon(), [(path, 1.2)]),
            self.profile,
            diagnostics=info,
        )
        self.assertEqual(info["surface_connections"], 1)
        paint = sh.union_all([sh.Polygon(t[:, [0, 2]]) for k, t in faces if k == "P"])
        self.assertTrue(paint.covers(sh.Point(40, 33)))

    def test_ramp_rail_yields_to_same_way_and_separate_branches(self):
        from orion_subways import SubwaySite, Access, fit

        # Both representations have a path joining the north side of a ramp.
        node = (72, 30)
        branch = sh.LineString([(65, 25), node])
        for same_way in (True, False):
            with self.subTest(same_way=same_way):
                points = [(40, 30), node]
                if same_way:
                    points.append((65, 25))
                self.ends[0][1] = Access(sh.LineString(points), 1.6, False)
                _, faces, _, _ = fit(
                    self.line,
                    self.ends,
                    SubwaySite(
                        self.grid, sh.Polygon(), [] if same_way else [(branch, 1.6)]
                    ),
                    self.profile,
                )
                rails = [
                    sh.LineString(t[:2, [0, 2]])
                    for k, t in faces
                    if k == "H" and t[0, 0] > 40 and t[0, 2] < 35
                ]
                self.assertEqual(len(rails), 2)
                self.assertGreater(min(r.distance(branch) for r in rails), 0.4)
                self.assertEqual(max(r.length for r in rails), 30)
                self.assertLess(min(r.length for r in rails), 29)
                self.assertFalse(
                    any(
                        sh.LineString(t[:2, [0, 2]]).intersects(branch)
                        for k, t in faces
                        if k in ("W", "B")
                    )
                )
                self.assertTrue(
                    any(
                        k == "F"
                        and abs(x - 71) < 1.0e-5
                        and abs(z - 29.2) < 1.0e-5
                        and abs(y - 12) < 1.0e-5
                        for k, t in faces
                        for x, y, z in t
                    )
                )

    def test_no_opening_at_unconnected_path_stairs_or_exposed_drop(self):
        from orion_subways import Access, path_opening

        start, end, offset = np.array([[42.0, 30.0], [72.0, 30.0], [0.0, -0.74]])

        def opening(stairs, branch):
            arm = Access(sh.LineString([(40, 30), (72, 30)]), 1.6, stairs)
            return path_opening(
                arm,
                [(branch, 1.6)],
                (start, end, offset),
                (10, 12),
                (self.grid, self.profile),
            )

        branch = sh.LineString([(65, 25), (72, 30)])
        self.assertEqual(opening(True, branch), 0)
        self.assertEqual(opening(False, sh.LineString([(65, 25), (72, 31)])), 0)
        self.grid[:, 69:73] = 13.0
        self.assertEqual(opening(False, branch), 0)

    def test_never_bypass_a_surface_junction(self):
        from orion_subways import SubwaySite, fit

        junction = (40, 31.8)
        paths = [
            (sh.LineString([(32, 31.8), junction, (48, 31.8)]), 1.2),
            (sh.LineString([junction, (40, 38)]), 1.2),
        ]
        with self.assertRaisesRegex(ValueError, "Surface junction"):
            fit(
                self.line,
                self.ends,
                SubwaySite(self.grid, sh.Polygon(), paths),
                self.profile,
            )

    def test_refuse_obstructed_or_missing_portal(self):
        from orion_subways import SubwaySite, fit

        with self.assertRaisesRegex(ValueError, "obstructed"):
            fit(
                self.line,
                self.ends,
                SubwaySite(self.grid, sh.box(39, 29, 41, 31)),
                self.profile,
            )
        self.ends[1] = []
        with self.assertRaises(ValueError):
            fit(self.line, self.ends, SubwaySite(self.grid, sh.Polygon()), self.profile)

    def test_ceiling_uses_low_interior_terrain_vertex(self):
        from orion_subways import underside

        self.grid[36:38, 39:41] = 9
        self.assertAlmostEqual(underside(sh.box(35, 35, 46, 46), self.grid, 0.2), 8.8)


class JunctionPriority(unittest.TestCase):

    def test_priority_returns(self):
        from orion_junctions import Road, junctions, priority_returns

        main = sh.LineString([(0, 40), (40, 40), (80, 40)])
        minor = sh.LineString([(40, 40), (40, 0)])
        for line in (minor, minor.reverse()):
            roads = [Road(main, 8, 3), Road(line, 6, 1)]
            (site,) = junctions(roads, set(), GeometryAudit())
            for radius in (6, 10):
                patches = priority_returns(site, roads, radius)
                self.assertEqual(len(patches), 2)
                paving = sh.union_all([p.paving for p in patches])
                for side in (-1, 1):
                    centre = sh.Point(40 + side * (3 + radius), 36 - radius)
                    self.assertAlmostEqual(paving.distance(centre), radius, delta=0.002)
            blocked = priority_returns(site, roads, 6, sh.Point(36.5, 35.5))
            self.assertEqual(len(blocked), 1)
            self.assertTrue(blocked[0].paving.covers(sh.Point(43.5, 35.5)))
        short = Road(sh.LineString([(40, 40), (40, 32)]), 6, 1)
        (site,) = junctions([roads[0], short], set(), GeometryAudit())
        self.assertFalse(priority_returns(site, [roads[0], short], 6))

    def test_neighbouring_returns(self):
        from orion_returns import conflicting_returns
        from orion_junctions import Road, junctions, priority_returns

        main = Road(sh.LineString([(0, 40), (30, 40), (44, 40), (90, 40)]), 8, 2)
        roads = [main] + [
            Road(sh.LineString([(x, 40), (x, 0)]), 6, 1) for x in (30, 44)
        ]
        corners = [
            c
            for e in junctions(roads, set(), GeometryAudit())
            for c in priority_returns(e, roads, 6)
        ]
        self.assertEqual(len(corners), 4)
        self.assertEqual(len(conflicting_returns(corners)), 2)
        self.assertFalse(conflicting_returns(corners[:2]))

    def test_return_walks(self):
        from orion_returns import return_walks
        from orion_junctions import Road, junctions, priority_returns

        roads = [
            Road(sh.LineString([(0, 40), (40, 40), (80, 40)]), 8, 2),
            Road(sh.LineString([(40, 0), (40, 40)]), 6, 1),
        ]
        (site,) = junctions(roads, set(), GeometryAudit())
        corners = priority_returns(site, roads, 6)
        first = sh.box(0, 34.4, 80, 36)
        self.assertFalse(return_walks(corners, [first], 1.6))
        walks = return_walks(corners, [first, sh.box(35.4, 0, 37, 40)], 1.6)
        self.assertEqual(len(walks), 1)
        self.assertTrue(walks[0].covers(sh.Point(34.6, 33.6)))

    def test_diagonal_connector(self):
        from orion_junctions import Road, junctions

        p, q, corner = (20, 30), (50, 43), (50, 30)
        # The third road meets both continuous streets at a shallow angle.
        main = Road(sh.LineString([(0, 30), p, corner, (75, 30)]), 5, 1)
        diagonal = Road(sh.LineString([p, q]), 5, 1)
        for connected in (True, False):
            vertical = Road(
                sh.LineString([(50, 0), *([corner] if connected else []), q, (50, 80)]),
                5,
                1,
            )
            entries = list(
                junctions([main, vertical, diagonal], set(), GeometryAudit())
            )
            self.assertEqual(
                any(tuple(e.arm.at(0)[0]) == p for e in entries), connected
            )

    def test_access_tail_and_unmarked_arms(self):
        from dataclasses import replace
        from orion_junctions import Road, junctions

        p = (30, 30)
        roads = [
            Road(sh.LineString([(30, 0), p]), 5, 1),
            Road(sh.LineString([(22, 30), p, (38, 30)]), 5, 1),
            Road(sh.LineString([(38, 30), (48, 30)]), 3, 0, access_only=True),
        ]
        audit = GeometryAudit()
        self.assertFalse(list(junctions(roads, set(), audit)))
        self.assertEqual(audit.findings[-1]["issue"], "junction.turning_head")
        roads.append(Road(sh.LineString([(48, 30), (60, 30)]), 6, 2))
        self.assertEqual(len(list(junctions(roads, set(), audit))), 1)
        self.assertFalse(
            list(junctions([replace(r, markings=False) for r in roads], set(), audit))
        )
        self.assertEqual(audit.findings[-1]["issue"], "junction.unmarked")

    def test_skew_and_divergence(self):
        from orion_junctions import Road, junctions

        p = (50, 50)
        main = Road(sh.LineString([(0, 50), p, (100, 50)]), 7, 3, route="A")
        side = Road(sh.LineString([(0, 25), p]), 5, 1, route="B")
        audit = GeometryAudit()
        self.assertEqual(len(list(junctions([main, side], set(), audit))), 1)
        opposite = Road(sh.LineString([(100, 75), p]), 5, 1, route="C")
        self.assertEqual(len(list(junctions([main, side, opposite], set(), audit))), 2)
        # A nearly parallel road is not a conventional give-way approach.
        parallel = Road(sh.LineString([(0, 46), p]), 5, 1)
        self.assertFalse(list(junctions([main, parallel], set(), audit)))
        self.assertEqual(audit.findings[-1]["status"], "review")
        fork = [
            Road(sh.LineString([q, p]), 4, 2, d)
            for q, d in [((0, 50), 1), ((100, 50), -1), ((100, 42), -1)]
        ]
        self.assertFalse(list(junctions(fork, set(), audit)))
        self.assertEqual(audit.findings[-1]["issue"], "junction.diverge")

    def test_private_access_before_junction(self):
        from orion_junctions import Road, junctions

        p = (50, 50)
        q = (50, 43)
        roads = [
            Road(sh.LineString([(0, 50), p, (100, 50)]), 7, 3),
            Road(sh.LineString([(50, 0), q, p]), 5, 1),
        ]

        def limit(private, blocked=()):
            drive = Road(sh.LineString([(30, 43), q]), 3, 0, driveway=private)
            (entry,) = junctions(roads + [drive], blocked, GeometryAudit())
            return entry.limit

        self.assertEqual(limit(False), 7)
        self.assertEqual(limit(True), 50)
        self.assertEqual(limit(True, [q]), 7)

    def test_split_side_road(self):
        from orion_junctions import Road, junctions

        p = (30, 20)
        roads = [
            Road(sh.LineString([(30, -10), p]), 5, 1, route="B"),
            Road(sh.LineString([(24, 35), p, (36, 35)]), 5, 1, route="B"),
            Road(
                sh.LineString([(0, 35), (24, 35), (36, 35), (60, 35)]), 6, 2, route="A"
            ),
        ]
        audit = GeometryAudit()
        entries = list(junctions(roads, set(), audit))
        self.assertEqual(len(entries), 2)
        self.assertEqual([f["issue"] for f in audit.findings], ["junction.fork"])
        # The same shape without a connection at one mouth is ambiguous.
        roads[2] = Road(sh.LineString([(0, 35), (24, 35), (60, 35)]), 6, 2, route="A")
        audit = GeometryAudit()
        list(junctions(roads, set(), audit))
        self.assertIn("junction.priority", [f["issue"] for f in audit.findings])

    def test_dead_end_turning_head(self):
        from orion_junctions import Road, junctions

        p = (30, 30)
        roads = [
            Road(sh.LineString([(30, 0), p]), 5, 1, route="A"),
            Road(sh.LineString([(21, 30), p, (39, 30)]), 5, 1, route="A"),
        ]
        audit = GeometryAudit()
        self.assertFalse(list(junctions(roads, set(), audit)))
        self.assertEqual(audit.findings[-1]["status"], "confirmed")
        # A continuing link or an intermediate junction rules out a dead end.
        for x in [39, 35]:
            roads[1] = Road(
                sh.LineString([(21, 30), p, (35, 30), (39, 30)]), 5, 1, route="A"
            )
            extension = Road(sh.LineString([(x, 30), (x, 60)]), 5, 1)
            self.assertTrue(
                any(
                    tuple(s.arm.at(0)[0]) == p
                    for s in junctions(roads + [extension], set(), audit)
                )
            )

    def test_bending_through_road(self):
        from orion_junctions import Road, junctions

        p = (30, 30)

        def solve(ends, spur_end, rank=1, group="", reverse=False):
            a, b = ends
            through = sh.LineString([a, p, b])
            spur = sh.LineString([spur_end, p])
            roads = [
                Road(through.reverse() if reverse else through, 5.5, 1, group=group),
                Road(spur, 5, rank, group=group),
            ]
            return list(junctions(roads, set(), GeometryAudit()))

        for reverse in [False, True]:
            (entry,) = solve(((5, 20), (55, 20)), (30, 55), reverse=reverse)
            self.assertEqual(entry.arm.road, 1)
        self.assertFalse(solve(((5, 20), (55, 20)), (30, 55), rank=2))
        self.assertFalse(solve(((5, 30), (55, 30)), (54, 32)))
        self.assertFalse(solve(((5, 30), (30, 5)), (55, 55)))
        self.assertFalse(solve(((5, 30), (55, 30)), (30, 5), rank=2))
        self.assertEqual(
            len(solve(((5, 30), (55, 30)), (30, 5), rank=2, group="local")), 1
        )

    def test_endpoint_roundoff_and_split(self):
        from orion_roadside import approaches
        from orion_junctions import Road, junctions

        # Accumulated segment length may exceed the GEOS length by one ULP.
        line = sh.LineString([(0, 0), (0.37, 13)])
        arm = approaches([line])[(0.37, 13)][0]
        np.testing.assert_allclose(arm.at(0)[0], [0.37, 13])
        p = (30, 30)
        roads = [
            Road(sh.LineString([point, p]), 6, 1, flow, "A")
            for point, flow in [((30, 10), 0), ((10, 30), 1), ((50, 30), -1)]
        ]
        audit = GeometryAudit()
        self.assertFalse(list(junctions(roads, set(), audit)))
        self.assertFalse(audit.findings)

    def test_graph(self):
        from orion_junctions import Road, junctions

        audit = GeometryAudit()
        self.assertEqual(len(junction_fixture(audit, rank=1)), 1)
        self.assertEqual(len(junction_fixture(audit, True)), 2)
        self.assertEqual(len(junction_fixture(audit, True, branch=Branch(flow=-1))), 1)
        self.assertEqual(
            len(junction_fixture(audit, branch=Branch(flow=-1, reverse=True))), 1
        )
        self.assertFalse(junction_fixture(audit, blocked=[(30, 30)]))
        self.assertFalse(junction_fixture(audit, True, rank=1))
        self.assertEqual(audit.findings[-1]["status"], "review")
        roads = [
            Road(sh.LineString([(0, 0), (20, 0)]), 6, 2),
            Road(sh.LineString([(10, -10), (10, 10)]), 6, 1),
        ]
        self.assertFalse(list(junctions(roads, set(), audit)))


class JunctionYield(unittest.TestCase):
    def test_two_way_mouth(self):
        from orion_junctions import (
            ApproachPaint,
            Profile,
            fit,
            approach_marks,
            validate,
        )

        profile = Profile(0.6, 0.3, 0.2, 0.3, 2.7, 3.75, 1.25, 0.1)
        audit = GeometryAudit()
        (site,) = junction_fixture(audit)
        asphalt = sh.box(27, 5, 33, 30)
        for side in (-1, 1):
            layout = fit(site, profile, side, 3)
            complete = approach_marks(
                layout, profile, 3, ApproachPaint(0.1, (4, 2, 0.1), 2), asphalt.covers
            )
            self.assertEqual(len(sh.get_parts(complete.exit_row)), 3)
            self.assertTrue(complete.exit_row.disjoint(layout.lane))
            self.assertTrue(complete.divider.contains(sh.Point(30, 25)))
            self.assertFalse(complete.divider.contains(sh.Point(30, 22)))
            self.assertTrue(complete.divider.contains(sh.Point(30, 19)))
            self.assertTrue(
                validate(complete, (asphalt, complete.paint), None, False, audit)
            )
            with self.assertRaises(ValueError):
                validate(complete, (asphalt, layout.paint), None, False, audit)
            for width, clear in [(6, asphalt.covers), (3, lambda shape: False)]:
                original = fit(site, profile, side, width)
                result = approach_marks(
                    original, profile, width, ApproachPaint(0.1, (4, 2, 0.1), 2), clear
                )
                self.assertTrue(original.paint.equals(result.paint))

    def test_tile_edge_rows(self):
        from orion_junctions import Profile, fit

        profile = Profile(0.6, 0.3, 0.2, 0.3, 2.7, 3.75, 1.25, 0.1)
        (site,) = junction_fixture(GeometryAudit())
        full = fit(site, profile, 1, 3)
        window = sh.box(0, 0, 32, 60)
        clipped = fit(site, profile, 1, 3, window=window)
        self.assertTrue(clipped.cropped)
        self.assertFalse(full.cropped)
        self.assertTrue(window.covers(clipped.rows))
        self.assertEqual(len(sh.get_parts(clipped.rows)), 4)
        self.assertTrue(full.rows.covers(clipped.rows))
        self.assertIsNone(fit(site, profile, 1, 3, window=sh.box(0, 0, 31, 60)))

    def test_geometry(self):
        from orion_junctions import SignSearch, Profile, fit, sign_position, validate

        profile = Profile(0.6, 0.3, 0.2, 0.3, 2.7, 3.75, 1.25, 0.1)
        audit = GeometryAudit()
        (site,) = junction_fixture(audit)
        asphalt = sh.box(27, 5, 33, 30) | sh.box(0, 27, 60, 33)
        for side in (-1, 1):
            result = fit(site, profile, side, 3)
            self.assertTrue(asphalt.covers(result.paint))
            self.assertLess(result.paint.bounds[3], 27)
            self.assertGreater((result.paint.centroid.x - 30) * side, 0)
            self.assertIsNotNone(result.triangle)
            search = SignSearch([0.8], [1])
            self.assertIsNone(sign_position(result, search, lambda p: False))
            sign = sign_position(result, search, lambda p: True)
            target = sign[0] + sign[1] * 0.23
            refined = sign_position(
                result,
                SignSearch([0.8], iter([1, 1.5]), refinement=0.01),
                lambda p: np.linalg.norm(p - target) < 0.004,
            )
            np.testing.assert_allclose(refined[0], target)
            with self.assertRaises(ValueError):
                sign_position(
                    result, SignSearch([0.8], [1], refinement=0), lambda p: True
                )
            self.assertGreater((sign[0][0] - 30) * side, 3)
            self.assertFalse(
                validate(result, (asphalt, result.paint), None, True, audit)
            )
            for finish, bad in [
                (sh.GeometryCollection(), sign),
                (result.paint, (sign[0], -sign[1])),
                (result.paint, (np.array([30, 20]), sign[1])),
            ]:
                with self.assertRaises(ValueError):
                    validate(result, (asphalt, finish), bad, True, audit)
            self.assertTrue(
                validate(result, (asphalt, result.paint), sign, True, audit)
            )
        self.assertIsNone(
            fit(junction_fixture(audit, branch=Branch(length=2))[0], profile, 1, 3)
        )
        self.assertIsNone(
            fit(
                junction_fixture(audit, branch=Branch(length=6))[0], profile, 1, 3
            ).triangle
        )
        with self.assertRaises(ValueError):
            fit(site, profile, 1, 7)


def pinch(audit, priority=1, reverse=False, extra=(), length=16):
    from orion_calming import plan

    a, b = (30, 20), (30 + length, 20)
    roads = [
        (sh.LineString([(0, 20), a]), 6),
        (sh.LineString([b, a] if reverse else [a, b]), 3.5),
        (sh.LineString([(80, 20), b]), 6),
        *extra,
    ]
    return plan(roads, 1, priority, audit)


def ring_fixture(flow=0, reverse=False):
    from orion_roundabouts import entries

    a, b = (10, 20), (30, 20)
    branch = sh.LineString([(0, 20), a])
    roads = [
        (sh.LineString([a, (10, 10), (30, 10), b]), 4),
        (sh.LineString([b, (30, 30), (10, 30), a]), 4),
        (branch.reverse() if reverse else branch, 6),
        (sh.LineString([b, (50, 20)]), 6),
    ]
    return list(entries(roads, [0, 1], [1, 1, flow, 1]))
