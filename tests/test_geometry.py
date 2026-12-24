"""Regression fixtures for import-time geometry decisions."""

from importlib.util import find_spec
import csv
import json
from pathlib import Path
from typing import NamedTuple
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
from orion_geography import road_slopes
from orion_roads import ProfileFit, RoadTerrain
from orion_validation import Elevations, GeometryAudit, GradingContext
from orion_buildings import Building, RouteClearance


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


class CrossingInference(unittest.TestCase):
    def test_network(self):
        from orion_crossings import CrossingMap, Signals, Markers, generate

        path = sh.LineString([(20, 5), (20, 35)])
        roads = [(sh.LineString([(0, 20), (16, 20), (24, 20), (40, 20)]), 6, False)]

        def plans(paths, conflicts, audit):
            return list(
                generate(
                    roads,
                    Signals({(16, 20): 1, (24, 20): -1}, {}),
                    CrossingMap(
                        paths,
                        sh.box(0, 17, 40, 23),
                        [],
                        conflicts,
                        sh.box(0, 0, 40, 40),
                    ),
                    audit,
                    Markers(width=3, depth=2, pitch=0.5, stud=0.1),
                )
            )

        audit = GeometryAudit()
        self.assertFalse(plans([], [], audit))
        self.assertEqual(audit.findings[0]["issue"], "crossing.unresolved")
        self.assertFalse(plans([path], [sh.Point(19, 20)], audit))
        ((plan, index, ends),) = plans([path], [], audit)
        self.assertFalse(plan.site.explicit)
        self.assertEqual(plan.site.point, (20, 20))
        self.assertEqual(index, 0)
        self.assertEqual(ends, ((16, 20), (24, 20)))

    def test_opposed(self):
        from orion_crossings import paired
        from orion_roadside import approaches

        a, b = (15, 10), (23, 10)
        line = sh.LineString([(0, 10), a, (19, 10), b, (40, 10)])
        network = approaches([line])

        def centres(controls):
            return [p for p, _, _ in paired([line], network, controls)]

        self.assertEqual(centres({a: 1, b: -1}), [(19, 10)])
        self.assertEqual(centres({a: -1, b: 1}), [])
        self.assertEqual(centres({a: 1, b: 1}), [])
        network = approaches([line, sh.LineString([(19, 10), (19, 16)])])
        self.assertEqual(centres({a: 1, b: -1}), [])

    def test_purpose(self):
        from orion_crossings import CrossingEvidence, resolve
        from orion_roadside import approaches

        p = (20, 10)
        lines = [sh.LineString([(0, 10), p]), sh.LineString([p, (40, 10)])]
        arms = approaches(lines)[p]
        paths = [sh.LineString([(20, 1), (20, 7)]), sh.LineString([(20, 13), (20, 18)])]
        audit = GeometryAudit()

        def site(paths, explicit=False, competing=False):
            return resolve(
                p, arms, 6, CrossingEvidence(explicit, paths, competing), audit
            )

        self.assertIsNone(site([]))
        self.assertEqual(audit.findings[-1]["status"], "review")
        self.assertIsNone(site(paths[:1]))
        self.assertIsNone(site(paths[:1] * 2))
        self.assertIsNone(site([sh.LineString([(0, 7), (40, 7)]), paths[1]]))
        self.assertIsNone(site(paths, competing=True))
        self.assertIsNotNone(site([], explicit=True))
        self.assertIsNotNone(site(paths))
        self.assertIsNone(
            resolve(
                p, arms + [arms[0]], 6, CrossingEvidence(False, paths, False), audit
            )
        )


class CrossingLayout(unittest.TestCase):
    def test_signal_island(self):
        from orion_crossings import Markers, RefugeSize, Site, layout, signal_refuge

        site = Site((15, 15), np.array([1.0, 0.0]), np.array([0.0, 1.0]), 3.65, True)
        road = sh.box(1, 11.35, 30, 18.65)
        audit = GeometryAudit()
        plan = layout(
            site,
            road,
            sh.Polygon(),
            audit,
            Markers(width=3, depth=2, pitch=0.5, stud=0.1),
        )

        def fit(asphalt):
            return signal_refuge(
                plan,
                asphalt,
                sh.Polygon(),
                audit,
                RefugeSize(lane=3, island=1.1, gap=3, nose=2),
            )

        self.assertIsNone(fit(sh.box(1, 12, 30, 18)))
        bend = sh.Polygon(
            [(1, 11.35), (15, 11.35), (30, 12.10), (30, 19.40), (15, 18.65), (1, 18.65)]
        )
        self.assertIsNotNone(fit(bend))
        ends, middle, studs = fit(road)
        self.assertFalse(ends.intersects(studs))
        self.assertTrue(middle.contains(sh.Point(15, 15)))
        self.assertTrue(ends.contains(sh.Point(17.5, 15)))
        self.assertFalse(ends.intersects(plan.corridor.buffer(-0.01)))
        self.assertGreater(studs.area, 0)

    def test_splitter(self):
        from orion_crossings import splitters

        p, q = (6, 10), (14, 10)
        roads = [
            (sh.LineString([(6, 0), p, (10, 20)]), 1),
            (sh.LineString([(10, 20), q, (14, 0)]), 1),
        ]
        link = sh.LineString([(0, 10), p, q, (20, 10)])
        road = sh.box(3, 0, 17, 20) - sh.box(8, 3, 12, 15)

        def fit(roads, road=road, blocked=()):
            return list(
                splitters(
                    (roads, [link]), road, sh.STRtree(blocked), GeometryAudit(), (3, 2)
                )
            )

        self.assertFalse(fit(roads, sh.box(3, 0, 17, 20)))
        self.assertFalse(fit(roads, blocked=[sh.Point(10, 10)]))
        self.assertFalse(fit([roads[0], (roads[1][0], -1)]))
        ends, middle = fit(roads)[0]
        self.assertTrue(middle.contains(sh.Point(10, 10)))
        self.assertFalse(ends.intersects(sh.Point(10, 10).buffer(1.4)))
        self.assertTrue(ends.contains(sh.Point(10, 12)))

    def test_refuge(self):
        from orion_crossings import RefugeMap, RefugeSize, refuges

        p = (20, 20)
        lines = [sh.LineString([p, (20, z)]) for z in (0, 40)]
        paths = [sh.LineString([p, (x, 20)]) for x in (10, 30)]
        road = sh.box(16, 0, 24, 40)

        def fit(links=paths, width=8, obstacles=(), paint=sh.Polygon(), explicit=False):
            return list(
                refuges(
                    ([(line, width, True) for line in lines], links),
                    {p} if explicit else set(),
                    RefugeMap(road, paint, sh.STRtree(obstacles)),
                    GeometryAudit(),
                    RefugeSize(lane=3, island=1.4, gap=3, nose=2),
                )
            )

        self.assertFalse(fit(paths[:1]))
        self.assertFalse(fit(width=7))
        self.assertFalse(fit(obstacles=[sh.Point(20, 22)]))
        self.assertFalse(fit(paint=sh.box(19.9, 17, 20.1, 19)))
        self.assertFalse(fit([sh.LineString([(20, 10), p, (20, 30)])]))
        for result in [fit(), fit(explicit=True, paint=sh.box(19.9, 17, 20.1, 19))]:
            self.assertEqual(len(result), 1)
            ends, middle, clear, crossing = result[0]
            self.assertTrue(crossing.covers(middle))
            self.assertTrue(middle.contains(sh.Point(p)))
            self.assertEqual(len(ends.geoms), 2)
            self.assertTrue(ends.disjoint(sh.box(16, 18.6, 24, 21.4)))
            self.assertTrue(clear.covers(ends))

    def test_fit(self):
        from orion_crossings import CrossingEvidence, Markers, resolve, layout, validate
        from orion_roadside import approaches

        p = (12, 20)
        arms = approaches([sh.LineString([(12, 0), p, (12, 40)])])[p]
        road = sh.box(9, 0, 15, 40)
        audit = GeometryAudit()
        site = resolve(p, arms, 6, CrossingEvidence(True, [], False), audit)

        def fit(road, blocked):
            return layout(
                site,
                road,
                blocked,
                audit,
                Markers(width=3, depth=2, pitch=0.5, stud=0.1),
            )

        self.assertIsNone(fit(road, sh.box(7, 19, 8, 20)))
        self.assertIsNone(fit(road - sh.box(11, 19, 13, 21), sh.GeometryCollection()))
        plan = fit(road, sh.GeometryCollection())
        self.assertTrue(plan.studs.contains(sh.Point(12, 21.5)))
        self.assertTrue(plan.landings.contains(sh.Point(8, 20)))
        self.assertFalse(plan.landings.intersects(road.buffer(-0.01)))
        self.assertFalse(validate(site, 2, 1, audit))
        self.assertTrue(validate(site, 2, 2, audit))
        self.assertEqual(sum(f["status"] == "review" for f in audit.findings), 3)


class ParcelNetwork(unittest.TestCase):
    def test_shared(self):
        from orion_boundaries import network

        a = sh.box(-2, 1, 5, 9) - sh.box(1, 3, 2, 5)
        b = sh.box(5, 1, 8, 9)
        lines = network([a, b, sh.reverse(b)], sh.box(0, 0, 10, 10), GeometryAudit())
        self.assertAlmostEqual(sum(x.length for x in lines), 38)
        self.assertFalse(sh.union_all(lines).intersects(sh.Point(0, 4)))
        audit = GeometryAudit()
        self.assertFalse(
            network([sh.Polygon([(0, 0), (2, 2), (0, 2), (2, 0)])], b, audit)
        )
        self.assertEqual(audit.findings[0]["status"], "review")


class BoundaryEvidence(unittest.TestCase):
    def test_row_support(self):
        from orion_boundaries import row_sites
        from orion_vegetation import canopy_height, supported_crowns

        ground = np.zeros((24, 40))
        surface = ground.copy()
        surface[11:14, 5:20] = 6
        surface[12, 12] = 9
        surface[12, 28] = 14
        sites = list(row_sites([sh.LineString([(4, 12), (34, 12)])], ground, surface))
        x, z = np.array(sites).T

        def green(x, z):
            return np.ones_like(x, dtype=bool)

        accepted = list(
            supported_crowns(
                canopy_height(surface, ground), [(6, 12)], green, green, (x, z)
            )
        )
        self.assertEqual(accepted, [(13, 12)])

    def test_ridge(self):
        from orion_boundaries import evidence

        ground = np.indices((30, 35))[1] * 0.2
        surface = ground.copy()
        surface[7, 4:15] += 1.6
        surface[7, 18:28] += 8
        line = sh.LineString([(4, 7.5), (28, 7.5)])

        def detect(green, mapped=()):
            return list(
                evidence(
                    [line],
                    ground,
                    surface,
                    lambda x, z: np.full(x.shape, green),
                    mapped,
                )
            )

        self.assertEqual(set(x[0] for x in detect(True)), {"hedge", "tree"})
        self.assertFalse(detect(False))
        self.assertFalse(detect(True, [line]))
        surface[:] = ground + 1.6
        self.assertFalse(detect(True))


class BoundaryClearance(unittest.TestCase):
    def test_clipped_fragment(self):
        from orion_boundaries import plantings

        blocked = np.zeros((16, 28), bool)
        eligible = np.ones((32, 56), bool)
        candidates = [(x, 4, 1.5) for x in (4, 6, 7, 8)]
        self.assertEqual(
            [
                p[0]
                for p in plantings(candidates, [], blocked, eligible, GeometryAudit())
            ],
            [6, 7, 8],
        )

    def test_vegetation_clearance(self):
        from orion_boundaries import plantings

        blocked = np.zeros((16, 28), bool)
        eligible = np.ones((32, 56), bool)
        blocked[4, 8] = True
        eligible[8, 22] = False
        candidates = [(x, 4, 1.5) for x in (2, 3, 8, 11, 17, 17.1, 18, 19)]
        self.assertEqual(
            list(
                plantings(candidates, [(2.5, 4.5)], blocked, eligible, GeometryAudit())
            ),
            [(17, 4, 1.5), (18, 4, 1.5), (19, 4, 1.5)],
        )

    def test_obstructions(self):
        from orion_boundaries import panels

        line = sh.LineString([(0, 5), (20, 5)])
        wall = ("wall", line, 1.5, "a")
        fence = ("fence", sh.reverse(line), 1.4, "b")
        gate = sh.box(7, 3, 10, 7)
        audit = GeometryAudit()
        parts = list(panels([wall, wall, fence], sh.box(1, 1, 19, 9), [gate], audit))
        self.assertTrue(parts)
        self.assertTrue(
            all(
                kind == "wall" and p.length <= 2 and p.distance(gate) > 0.1
                for kind, p, h in parts
            )
        )
        self.assertLess(sum(p.length for k, p, h in parts), 15)
        self.assertEqual({r["status"] for r in audit.findings}, {"repaired", "review"})
        self.assertTrue(list(panels([wall], sh.box(1, 1, 19, 9), [], GeometryAudit())))


class GeometryValidation(unittest.TestCase):
    def test_review_export(self):
        with TemporaryDirectory() as folder:
            path = Path(folder) / "audit.json"
            with GeometryAudit(path) as audit:
                audit.record("repaired", "road.grade", (2, 4), "Corrected.")
                audit.record("confirmed", "tree.tall", (5, 5), "Corroborated.")
                audit.record("review", "bridge.join", (6, 8), "Inspect.")
            report = json.loads(path.read_text())
            self.assertEqual(report["status"], "complete")
            self.assertEqual(
                [f["status"] for f in report["findings"]],
                ["repaired", "confirmed", "review"],
            )
            with path.with_suffix(".csv").open() as stream:
                (row,) = csv.DictReader(stream)
            self.assertEqual(
                (row["issue"], float(row["x"]), float(row["z"])), ("bridge.join", 6, 8)
            )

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


class RoadControls(unittest.TestCase):
    def test_arms(self):
        from orion_roadside import approaches, turn

        line = sh.LineString([(0, 0), (0, 10), (0, 24)])
        branch = sh.LineString([(8, 10), (0, 10)])
        network = approaches([line, branch])
        self.assertEqual(len(network[0, 10]), 3)
        self.assertEqual(len(network[0, 0]), 1)
        south, north, west = network[0, 10]
        np.testing.assert_equal(south.at(3)[0], [0, 7])
        np.testing.assert_equal(north.at(3)[0], [0, 13])
        with self.assertRaises(ValueError):
            west.at(10)
        self.assertEqual(turn(south, west), -1)
        self.assertEqual(turn(north, west), 1)
        self.assertEqual(turn(south, north), 0)

    def test_bands(self):
        from orion_roadside import bands

        for width in (3.5, 6.5):
            stripes = bands(width, 0.5, 0.715)
            self.assertGreater(len(stripes), 1)
            self.assertAlmostEqual(sum(a + b for a, b in stripes), 0)
            for a, b in stripes:
                self.assertTrue(0.5 <= b - a <= 0.715)
        self.assertEqual(bands(1, 0.5, 0.715), [])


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


class GeometryBuildings(unittest.TestCase):
    def test_retained_station(self):
        from orion_buildings import retained_station

        wall = ((50, 10), (50, 30))
        self.assertAlmostEqual(retained_station(wall, 0.4, ((50, 14), (50, 30))), 0.25)
        self.assertEqual(retained_station(wall, 0.4, wall), 0.4)
        for changed in (
            wall[::-1],
            ((51, 10), (51, 30)),
            ((50, 10), (50, 17)),
            ((50, 19), (50, 30)),
            ((50, 10), (50, 10)),
        ):
            self.assertIsNone(retained_station(wall, 0.4, changed))

    def test_junction_corner(self):
        from orion_buildings import WalkingClearance

        ground = np.zeros((60, 60))
        main = sh.LineString([(2, 30), (30, 30), (55, 30)])
        side = sh.LineString([(30, 30), (30, 56)])
        corner = sh.box(32, 32.6, 43, 45)
        for arm in (side, sh.reverse(side), sh.LineString([(30, 29), (30, 56)])):
            roads = [(main, 6), (arm, 4)]
            routes = [(axis, False, [axis.buffer(width / 2 + 1.5)])
                      for axis, width in roads]
            walks = WalkingClearance(
                routes, (ground, ground + 8), GeometryAudit(), carriageways=roads
            )
            result, _ = walks.resolve(corner, None, "shop")
            if arm == side or arm == sh.reverse(side):
                self.assertAlmostEqual(result.bounds[1], 34.5)
            else:
                self.assertEqual(result, corner)
            for wall in (sh.box(32, 33.2, 43, 45), sh.box(5, 32, 12, 40)):
                self.assertEqual(walks.resolve(wall, None, "wall")[0], wall)

    def test_walking_clearance(self):
        from orion_buildings import WalkingClearance

        ground = np.full((50, 50), 20.0)
        surface = ground + 9
        portal = sh.LineString([(20, 20), (28, 20)])
        approach = sh.LineString([(20, 20), (5, 20)])
        cross = sh.LineString([(20, 20), (20, 42)])
        routes = [
            (line, line == portal, [line.buffer(3, cap_style="flat")])
            for line in (portal, approach, cross)
        ]
        audit = GeometryAudit(None)
        walks = WalkingClearance(routes, (ground, surface), audit)
        gate = sh.box(20, 13, 28, 27)
        roof, opening = walks.resolve(gate, portal.buffer(1.8), "gate")
        self.assertEqual(roof, gate)
        self.assertAlmostEqual((roof - opening).area, 64)
        flank = sh.box(10, 22, 19, 30)
        trimmed = walks.resolve(flank, None, "edge")[0]
        self.assertAlmostEqual(trimmed.area, 63)
        self.assertTrue(trimmed.exterior.is_ccw)
        wall = sh.box(22, 31, 29, 40)
        self.assertEqual(walks.resolve(wall, None, "high")[0], wall)
        surface[31:40, 22] = 20.1
        self.assertAlmostEqual(walks.resolve(wall, None, "low")[0].area, 54)
        self.assertTrue(any(item["status"] == "review" for item in audit.findings))
        with self.assertRaises(ValueError):
            WalkingClearance(routes, (ground, surface[:-1]), audit)

    def test_roof_connection(self):
        from orion_buildings import WalkingClearance

        ground = np.zeros((40, 40))
        surface = ground + 8
        axis = sh.LineString([(15, 10), (15, 20)])
        corridor = axis.buffer(3, cap_style="flat")
        gate = sh.box(9, 10, 17, 20)
        neighbour = sh.box(17, 10, 23, 20)
        for height in (8, 0):
            surface[:, 17:] = height
            walks = WalkingClearance(
                [(axis, True, [corridor])], (ground, surface), GeometryAudit()
            )
            wall, _ = walks.resolve(neighbour, None, "shop")
            roof, opening = walks.resolve(gate, axis.buffer(2), "passage")
            joined = walks.connect(roof, opening)
            self.assertTrue((joined - opening).equals(roof - opening))
            self.assertEqual(joined.touches(wall), bool(height))
            self.assertTrue(walks.connect(gate, None).equals(gate))

    def test_portal_corner(self):
        from orion_buildings import WalkingClearance

        grid = np.zeros((40, 40))
        gate = sh.LineString([(20, 20), (10, 20)])
        street = sh.LineString([(20, 20), (30, 24)])
        routes = [
            (line, line == gate, [line.buffer(3, cap_style="flat")])
            for line in (gate, street)
        ]
        walks = WalkingClearance(routes, (grid, grid), GeometryAudit())
        point = sh.Point(20.4, 17.5)
        self.assertTrue(sh.union_all(walks.joins).contains(point))
        wall = sh.box(16, 10, 24, 18)
        self.assertFalse(walks.resolve(wall, None, "house")[0].contains(point))

    def test_tenant_intervals(self):
        from orion_buildings import tenant_frontages

        solids = {1: sh.box(0, 0, 18, 10), 2: sh.box(18, 0, 30, 10)}
        walls = {1: [((0, 0), (18, 0))]}
        paths = [sh.LineString([(0, -6), (30, -6)])]
        tenants = [(sh.Point(4, 2), "studio", "A"), (sh.Point(13, 4), "office", "B")]

        def fit(records):
            return tenant_frontages(solids, walls, records, paths)

        runs, review = fit(tenants)
        self.assertFalse(review)
        self.assertEqual(runs, fit(tenants[::-1])[0])
        first, second = runs[1, 0]
        self.assertLessEqual(first[1], second[0])
        self.assertEqual([first[3], second[3]], ["A", "B"])
        for records in [[(sh.Point(18, 2), "studio", "C")],
                        [tenants[0], (sh.Point(5, 2), "office", "D")]]:
            runs, review = fit(records)
            self.assertFalse(runs)
            self.assertTrue(review)
        solids[3] = sh.box(0, -5, 18, -1)
        self.assertFalse(fit(tenants)[0])

    def test_facade_names(self):
        from orion_buildings import facade_names

        owner = sh.box(10, 20, 30, 40)
        site = sh.box(0, 0, 100, 100)
        owners = {1: owner, 2: sh.box(50, 20, 70, 40)}
        classes = {1: "arts", 2: "workshop"}
        evidence = [(site, "arts", "Arts Centre", 1)]
        self.assertEqual(facade_names(owners, classes, evidence), ({1: "Arts Centre"}, []))
        evidence.append((sh.Point(20, 30), "arts", "Theatre", 2))
        self.assertEqual(facade_names(owners, classes, evidence), ({1: "Theatre"}, []))
        evidence.append((sh.Point(18, 30), "arts", "Annexe", 2))
        names, issues = facade_names(owners, classes, evidence)
        self.assertFalse(names)
        self.assertTrue(issues)

    def test_facade_profiles(self):
        from orion_buildings import facade_plan
        shell = sh.box(10, 10, 30, 30)
        shed = sh.box(32, 10, 36, 15)
        walls = [((10, 10), (30, 10)), ((30, 30), (10, 30))]
        access = [sh.LineString([(5, 5), (35, 5)])]

        def plan(evidence):
            return facade_plan(
                ({1: shell, 2: shed}, {1: walls}),
                evidence,
                access,
                {"studio": 3, "hall": 4},
            )

        result, issues = plan([(shell, "studio")])
        self.assertFalse(issues)
        self.assertEqual(result[1], ("studio", [(6, 3), (6, -1)]))
        self.assertNotIn(2, result)
        for evidence in [[(sh.box(0, 0, 50, 50), "hall")],
                         [(shell, "studio"), (sh.Point(15, 15), "hall")]]:
            result, issues = plan(evidence)
            self.assertFalse(result)
            self.assertTrue(issues)
        self.assertEqual(plan([(sh.Point(15, 15), "hall")])[0][1][1][0], (5, 2))

    def test_facade_access(self):
        from orion_buildings import facade_plan

        shell = sh.box(0, 0, 16, 12)
        footprints = {1: shell, 2: sh.box(9, -4, 11, -2)}
        walls = {1: [((0, 0), (16, 0))]}
        paths = [sh.LineString([(0, -6), (16, -6)])]
        evidence = [(shell, "hall")]
        with self.assertRaises(ValueError):
            facade_plan((footprints, walls), evidence, paths, {"hall": 0})
        result, _ = facade_plan((footprints, walls), evidence, paths, {"hall": 4})
        self.assertEqual(result[1][1], [(4, -1)])
        result, _ = facade_plan(({1: shell}, walls), evidence, paths, {"hall": 4})
        self.assertEqual(result[1][1], [(4, 2)])
        result, issues = facade_plan(
            ({1: shell, 2: sh.box(16, 0, 24, 12)}, walls),
            [(sh.Point(16, 6), "hall")],
            paths,
            {"hall": 4},
        )
        self.assertFalse(result)
        self.assertTrue(issues)

    @staticmethod
    def fitted(name, poly, top, strip=False):
        fit = ((0, 0), (1, 0), 1, 0, top)
        return name, Building([(poly, fit, set(), 0, 0)], poly, None, True), strip

    def test_wall_and_building_joins(self):
        fitted = self.fitted
        wall = fitted("wall", sh.box(0, 4, 20, 6), 6, True)
        tower = fitted("tower", sh.box(8, 1, 12, 9), 10)
        wing = fitted("wing", sh.box(11, 5, 18, 8), 8, True)
        for batch in ([wall, tower, wing], [wing, tower, wall]):
            audit = GeometryAudit()
            result = audit.reconcile_buildings(batch)
            shapes = {source: item.lower for source, item in result}
            self.assertEqual(shapes["wall"].geom_type, "MultiPolygon")
            self.assertTrue(shapes["tower"].equals(tower[1].lower))
            self.assertTrue(
                sh.union_all(list(shapes.values())).equals(
                    sh.union_all([item.lower for _, item, _ in batch])
                )
            )
            for source, item in result:
                self.assertTrue(item.parts[0][0].equals(item.lower))
            audit.buildings(list(shapes.items()))
            self.assertEqual([f["status"] for f in audit.findings], ["repaired"] * 3)

        retail = fitted("retail", sh.box(0, 0, 10, 10), 7)
        for offset, expected in [(9.8, "repaired"), (4, "review"), (10, None)]:
            shop = fitted("shop", sh.box(offset, 0, offset + 10, 10), 9)
            audit = GeometryAudit()
            result = audit.reconcile_buildings([retail, shop])
            audit.buildings([(name, item.lower) for name, item in result])
            self.assertEqual(
                [f["status"] for f in audit.findings], [expected] if expected else []
            )
        # A narrow strip entirely inside a building may be stacked or
        # a duplicate. Leave the choice of which feature to keep for review.
        for candidate in (
            fitted("contained", sh.box(2, 2, 8, 3), 4, True),
            fitted("elevated", sh.box(9.8, 0, 15, 10), 12, True),
        ):
            if candidate[0] == "elevated":
                part, fit, shared, _, style = candidate[1].parts[0]
                candidate[1].parts[0] = (part, fit, shared, 8, style)
            audit = GeometryAudit()
            result = audit.reconcile_buildings([retail, candidate])
            audit.buildings([(name, item.lower) for name, item in result])
            self.assertEqual([f["status"] for f in audit.findings], ["review"])

        retail[1].portal = (retail[1].lower, None, 0, 3)
        audit = GeometryAudit()
        result = audit.reconcile_buildings([retail, wall])
        self.assertTrue(result[1][1].lower.equals(wall[1].lower))
        self.assertFalse(audit.findings)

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


class GeometryTrees(unittest.TestCase):
    def test_connected_crown_on_bank(self):
        z, x = np.indices((19, 19))
        g = np.where(x > 9, 15.0, 0.0)
        surface = 36.0 - 0.4 * abs(z - 9) - 0.5 * abs(x - 9)
        for split, green in [(False, True), (True, True), (False, False)]:
            blocked = ((x == 7) | (z == 7) | (z == 11)) & split
            audit = GeometryAudit()
            self.assertEqual(
                list(
                    audit.trees(
                        [(9, 9)],
                        Elevations(g, surface),
                        blocked,
                        evidence_at=lambda a, b: [green],
                    )
                ),
                [(9, 9)],
            )
            self.assertEqual(
                audit.findings[0]["status"],
                "confirmed" if green and not split else "review",
            )

    def test_canopy_evidence(self):
        ground = np.zeros((16, 16))
        surface = ground.copy()
        surface[1:8, 1:8] = 33
        surface[4, 4] = surface[11, 11] = 36
        for green in (True, False):
            audit = GeometryAudit()
            trees = [(4, 4), (11, 11)]
            self.assertEqual(
                list(
                    audit.trees(
                        trees,
                        Elevations(ground, surface),
                        ground > 0,
                        evidence_at=lambda x, z: np.full_like(x, green, dtype=bool),
                    )
                ),
                trees,
            )
            self.assertEqual(
                [f["status"] for f in audit.findings],
                ["confirmed" if green else "review", "review"],
            )
        self.assertEqual(surface[4, 4], 36)
        for cliff in (True, False):
            if cliff:
                ground[1, 1] = -12
            else:
                ground[1, 1] = 0
                surface[1:8, 1:8] = 36
            audit = GeometryAudit()
            list(
                audit.trees(
                    [(4, 4)],
                    Elevations(ground, surface),
                    ground > 0,
                    evidence_at=lambda x, z: [True],
                )
            )
            self.assertEqual(audit.findings[0]["status"], "review")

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
            list(audit.trees(trees, Elevations(ground, surface), blocked)),
            [(2, 1), (6, 4)],
        )
        self.assertEqual(sum(f["status"] == "repaired" for f in audit.findings), 3)
        self.assertEqual(audit.findings[0]["x"], 3.5)
        reviews = [f for f in audit.findings if f["status"] == "review"]
        self.assertEqual(
            [(f["issue"], f["x"], f["z"]) for f in reviews], [("tree.tall", 6.5, 4.5)]
        )


def layout(items, blocked=(), terrain=None):
    from orion_environment import layout

    audit = GeometryAudit()
    records = layout(
        items, blocked, np.zeros((120, 120)) if terrain is None else terrain, audit
    )
    return records, audit


class FacilityLayout(unittest.TestCase):
    def test_priority_and_clearance(self):
        items = [
            ("way/3", sh.box(5, 5, 33, 32), {"leisure": "playground"}),
            ("node/2", sh.Point(14, 14), {"playground": "swing"}),
        ]
        strip = sh.box(20, 0, 23, 40)
        records, audit = layout(items, [strip])
        self.assertEqual(records, layout(items[::-1], [strip])[0])
        objects = [r for r in records if not r.floor]
        self.assertTrue(objects)
        self.assertEqual(objects[0].centre, (14, 14))
        self.assertEqual(objects[0].origin, "mapped")
        self.assertEqual(sum(r.kind == "swing" for r in objects), 1)
        for i, r in enumerate(records):
            self.assertTrue(items[0][1].covers(r.shape))
            self.assertLess(r.shape.intersection(strip).area, 1e-6)
            if not r.floor:
                self.assertFalse(
                    any(r.shape.intersects(b.shape) for b in records[:i] if not b.floor)
                )

    def test_export_overlap(self):
        from orion_environment import Record, validate

        r = Record("bench", (12, 12, 1, 0, 1.9, 0.7), "mapped", "node/1")
        with self.assertRaises(ValueError):
            validate([r, r], sh.box(0, 0, 30, 30), sh.STRtree([]))
        with self.assertRaises(ValueError):
            validate([r], sh.box(0, 0, 30, 30), sh.STRtree([r.shape]))
        validate([r], sh.box(0, 0, 30, 30), sh.STRtree([]))

    def test_reject_bad_geometry(self):
        from orion_environment import Record

        for fields in [
            (2, 3, 0, 0, 1, 1),
            (float("nan"), 2, 1, 0, 1, 1),
            (2, 2, 1, 0, -1, 2),
        ]:
            with self.assertRaises(ValueError):
                Record("bench", fields, "mapped", "node/1")


class RecreationGeometry(unittest.TestCase):
    def test_point_playground_and_bowls_green(self):
        play = ("node/1", sh.Point(25, 25), {"leisure": "playground"})
        ground = ("way/1", sh.box(5, 5, 40, 40), {"landuse": "recreation_ground"})
        green = (
            "way/2",
            sh.box(45, 45, 80, 80),
            {"leisure": "pitch", "sport": "bowls"},
        )
        rows, audit = layout([play, ground, green])
        self.assertEqual(sum(r.kind == "spinner" for r in rows), 1)
        self.assertTrue(any(r.kind == "turf" for r in rows))
        self.assertFalse(any(f["status"] == "review" for f in audit.findings))
        for items in ([play], [play, (*ground[:2], dict(ground[2], access="private"))]):
            rows, audit = layout(items)
            self.assertFalse(rows)
            self.assertTrue(audit.findings)

    def test_enclosed_bowl(self):
        ground = np.zeros((120, 120))
        ground[14:24, 12:23] = -1.5
        items = [
            ("way/1", sh.box(6, 6, 32, 33), {"leisure": "skate_park"})
        ]
        rows, audit = layout(items, terrain=ground)
        self.assertEqual(audit.metrics["skate_bowls"], 1)
        self.assertTrue(any(r.kind == "coping" for r in rows))
        self.assertTrue(
            all(
                not r.shape.intersects(sh.box(12, 14, 22, 23))
                for r in rows
                if not r.floor and r.kind != "coping"
            )
        )
        self.assertEqual(ground[19, 17], -1.5)
        ground[14:24, :15] = -1.5
        self.assertEqual(layout(items, terrain=ground)[1].metrics["skate_bowls"], 0)

    def test_sports(self):
        for sport, expected in [
            ("skateboard", {"ramp", "rail"}),
            ("tennis", {"net", "court"}),
            ("soccer", {"goal", "field"}),
        ]:
            records, _ = layout(
                [("way/4", sh.box(5, 5, 40, 65), {"leisure": "pitch", "sport": sport})]
            )
            self.assertTrue(expected.issubset({r.kind for r in records}))
        records, audit = layout(
            [("way/2", sh.box(2, 2, 15, 15), {"leisure": "playground"})],
            [sh.box(0, 0, 40, 40)],
        )
        self.assertFalse(records)
        self.assertTrue(audit.findings)


class AmenityPlacement(unittest.TestCase):
    def test_blocked_and_sloping(self):
        items = [("node/1", sh.Point(20, 20), {"amenity": "bench"})]
        rows, audit = layout(items, [sh.box(19, 19, 21, 21)])
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0].origin, "adjusted")
        self.assertFalse(rows[0].shape.intersects(sh.box(19, 19, 21, 21)))
        self.assertEqual(audit.findings[0]["status"], "repaired")
        rows, audit = layout(items, terrain=np.indices((120, 120))[1] * 3)
        self.assertFalse(rows)
        self.assertEqual(audit.findings[0]["status"], "review")

    def test_park_seating(self):
        paths = sh.box(0, 44, 111, 46)
        items = [
            ("way/5", sh.box(2, 2, 110, 109), {"leisure": "park"}),
            ("way/6", sh.box(40, 20, 65, 40), {"leisure": "playground"}),
            ("node/3", sh.Point(65, 48), {"amenity": "bench"}),
        ]
        from orion_environment import FacilityContext, layout

        rows = layout(
            items,
            [paths],
            np.zeros((120, 120)),
            GeometryAudit(),
            FacilityContext(paths=paths),
        )
        self.assertEqual(sum(r.kind == "bench" for r in rows), 1)
        self.assertTrue(any(r.kind == "table" for r in rows))
        self.assertTrue(all(not r.shape.intersects(paths) for r in rows))

    def test_rear_edge(self):
        from orion_environment import FacilityContext, layout

        road = sh.box(2, 44, 110, 52)
        walks = sh.union_all([sh.box(2, 42, 110, 44), sh.box(2, 52, 110, 54)])
        stop = {"highway": "bus_stop", "shelter": "yes", "bench": "yes"}
        items = [("node/1", sh.Point(40, 38), stop), ("node/2", sh.Point(80, 51), stop)]
        rows = layout(
            items,
            [road, walks],
            np.zeros((120, 120)),
            GeometryAudit(),
            FacilityContext(roads=road, walks=walks),
        )
        pads = sh.union_all([r.shape for r in rows if r.kind == "platform"])
        self.assertTrue(pads.touches(walks))
        self.assertEqual(pads.intersection(walks).area, 0)
        rows = [r for r in rows if not r.floor]
        self.assertEqual(len(rows), 6)
        for r in rows:
            self.assertTrue(pads.covers(r.shape))
            self.assertFalse(walks.intersects(r.shape))
            self.assertLess(walks.distance(r.shape), 0.10)
            self.assertEqual(r.centre[1] < 44, r.source == "node/1")
            self.assertEqual(r.values[2], 1 if r.source == "node/1" else -1)
        station = ("way/2", sh.box(20, 30, 55, 49), {"amenity": "bus_station"})
        station_rows = layout(
            [station, items[0]],
            [road, walks],
            np.zeros((120, 120)),
            GeometryAudit(),
            FacilityContext(roads=road, walks=walks),
        )
        self.assertEqual(station_rows[0].centre, (40, 38))
        blocked = sh.box(36, 39, 44, 41.99)
        audit = GeometryAudit()
        rows = layout(
            items[:1],
            [road, walks, blocked],
            np.zeros((120, 120)),
            audit,
            FacilityContext(roads=road, walks=walks),
        )
        self.assertFalse(rows)
        self.assertTrue(audit.findings)

    def test_adjacent_path_and_constrained_station(self):
        from orion_environment import FacilityContext, layout

        road = sh.box(2, 20, 90, 28)
        walk = sh.box(2, 18, 42, 20)
        path = sh.union_all([sh.box(2, 16, 90, 17.9), sh.box(45, 16, 80, 19.3)])
        stop = {"highway": "bus_stop"}
        items = [
            ("node/1", sh.Point(20, 16), stop),
            ("way/1", sh.box(45, 10, 80, 30), {"amenity": "bus_station"}),
            ("node/2", sh.Point(60, 19.6), dict(stop, shelter="yes")),
        ]
        for depth in (0.95, 0.2):
            wall = sh.box(45, 1, 80, 16 - depth)
            audit = GeometryAudit()
            rows = layout(
                items,
                [road, walk, path, wall],
                np.zeros((100, 100)),
                audit,
                FacilityContext(road, path, walks=walk),
            )
            flags = [r for r in rows if r.kind == "stop"]
            self.assertEqual(len(flags), 2)
            self.assertLess(flags[0].centre[1], 16)
            self.assertEqual(flags[1].centre, (60, 19.6))
            shelters = [r for r in rows if r.kind == "shelter"]
            self.assertEqual(len(shelters), int(depth > 0.9))
            if shelters:
                self.assertLess(shelters[0].shape.distance(path), 0.30)
                self.assertFalse(shelters[0].shape.intersects(wall))
            else:
                self.assertTrue(any("shelter" in str(f) for f in audit.findings))

    def test_separated_table(self):
        from orion_environment import FacilityContext, layout

        z, x = np.indices((100, 100))
        grid = np.maximum(0, 25 - z).astype(float)
        items = [("node/1", sh.Point(20, 21), {"leisure": "picnic_table"})]
        before = grid.copy()
        rows = layout(items, [], grid, GeometryAudit())
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0].origin, "adjusted")
        road = sh.box(1, 24, 95, 25)
        self.assertFalse(
            layout(items, [road], grid, GeometryAudit(), FacilityContext(roads=road))
        )
        np.testing.assert_array_equal(grid, before)

    def test_pedestrian_edge(self):
        from orion_environment import FacilityContext, layout

        for width in (2, 5):
            path = sh.box(10, 10, 80, 10 + width)
            walls = [sh.box(5, 1, 85, 10), sh.box(5, 10 + width, 85, 25)]
            items = [("node/1", sh.Point(30, 10.8), {"amenity": "bicycle_parking"})]
            rows = layout(
                items,
                walls,
                np.zeros((100, 100)),
                GeometryAudit(),
                FacilityContext(paths=path, pedestrian=[path]),
            )
            self.assertEqual(len(rows), int(width == 5))
            if rows:
                self.assertTrue(path.covers(rows[0].shape))
                self.assertFalse(rows[0].shape.intersects(sh.box(10, 12, 80, 14)))

    def test_bench_support(self):
        from orion_environment import FacilityContext, layout, terrain_levels

        # A linear slope through cell centres is exact on either triangle.
        z, x = np.indices((100, 100))
        ground = 0.2 * (x + 0.5) + 0.3 * (z + 0.5)
        probes = np.array([[15.25, 16.75], [15.75, 16.25]])
        np.testing.assert_allclose(terrain_levels(ground, probes), probes @ [0.2, 0.3])

        road = sh.box(2, 20, 90, 28)
        walk = sh.box(2, 18, 90, 20)
        stop = ("node/1", sh.Point(50, 17.75), {"highway": "bus_stop", "bench": "yes"})
        for slope in (0.1, 0.5):
            rows = layout(
                [stop],
                [road, walk],
                slope * x,
                GeometryAudit(),
                FacilityContext(road, walks=walk),
            )
            self.assertEqual(sum(r.kind == "stop" for r in rows), 1)
            self.assertEqual(sum(r.kind == "bench" for r in rows), int(slope < 0.2))

    def test_stop_evidence(self):
        records, _ = layout(
            [
                (
                    "node/1",
                    sh.Point(20, 20),
                    {"highway": "bus_stop", "shelter": "no", "bench": "no"},
                )
            ]
        )
        self.assertEqual([r.kind for r in records], ["stop"])


class TransmissionScenery(unittest.TestCase):
    def test_masked_tidal_surface(self):
        import rasterio
        from orion_geography import MosaicGrid, mosaic

        with TemporaryDirectory() as folder:
            path = Path(folder) / "coast.tif"
            with rasterio.open(
                path, "w", driver="GTiff", width=2, height=2, count=1,
                dtype="float32", nodata=-999, crs="EPSG:27700",
                transform=rasterio.transform.from_origin(100, 200, 1, 1),
            ) as tile:
                tile.write(np.array([[3, -999], [2, -2]], dtype="float32"), 1)
            options = dict(west=100, north=200, width=2, depth=2, epsg=27700)
            with self.assertRaises(ValueError):
                mosaic([path], MosaicGrid(**options))
            np.testing.assert_array_equal(
                mosaic([path], MosaicGrid(**options), nodata=0), [[3, 0], [2, -2]]
            )
            options["width"] = 3
            with self.assertRaises(ValueError):
                mosaic([path], MosaicGrid(**options), nodata=0)

    def test_clipped_network(self):
        from orion_power import transmission

        towers = {1: (10, 40, None), 2: (310, 40, 60), 3: (600, 40, None)}
        routes = [(11, [1, 2, 3], 220, 2), (12, [2, 1], 220, 2)]
        profile = {220: (38, 7)}
        bounds = (0, 0, 500, 100)
        rows = transmission(towers, routes, profile, bounds)
        self.assertEqual([r[0] for r in rows], ["T", "T", "T", "S", "S"])
        self.assertEqual(rows[1][-2], 60)
        self.assertEqual(rows[-1][2:4], (2, 3))
        self.assertEqual(transmission(towers, [(1, [1, 9, 2], 220, 2)], profile, bounds), [])
        self.assertEqual(transmission(towers, routes, profile, (0, 200, 500, 300)), [])


class PowerDistribution(unittest.TestCase):
    def test_crown_clearance(self):
        from orion_power import CrownClearance, clear_crowns
        from orion_environment import Record

        ground = np.zeros((120, 160))
        rows = [
            Record("pole", (20, 40, 0, 1, 2.4, 10), "mapped", "a"),
            Record("pole_transformer", (120, 40, 0, -1, 2.4, 10), "mapped", "b"),
            Record("conductor", (20, 40, 120, 40, 2.5, 3), "mapped", "w"),
        ]
        crowns = [
            (70, 40, 0, 12),
            (70, 45, 0, 8),
            (70, 55, 0, 14),
            (120, 43, 0, 9),
            (70, 42, 0, 3),
            (20, 40, 0, 10),
        ]
        audit = GeometryAudit()
        result = clear_crowns(
            crowns,
            rows,
            ground,
            audit,
            CrownClearance(clearance=3, reach=lambda height: height * 0.5),
        )
        self.assertGreater(result[0], 4)
        self.assertLessEqual(result[0], 4.5)
        self.assertLess(result[1], 8)
        self.assertEqual(result[2], 14)
        self.assertLess(result[3], 6)
        self.assertEqual(result[4], 3)
        self.assertIsNone(result[5])
        self.assertTrue(any(f["status"] == "review" for f in audit.findings))

    def test_electrical_frames(self):
        from orion_environment import Record

        for kind, width, depth in (
            ("pole", 2.4, 2),
            ("pole_transformer", 1, 9),
            ("transformer", 1, 1),
            ("substation", 2, 3),
            ("palisade", 4, 0.3),
            ("service_gate", 0.2, 0.15),
        ):
            with self.assertRaises(ValueError):
                Record(kind, (5, 8, 0, 1, width, depth), "mapped", "site")
        self.assertEqual(
            Record("pole", (5, 8, 0, 1, 2.4, 9), "mapped", "site").centre, (5, 8)
        )

    def test_network(self):
        from orion_power import PowerSurvey, distribution

        grid = np.zeros((90, 100))
        poles = {"a": ((10, 20), False), "b": ((60, 20), True)}
        lines = [("route", ["a", "b"]), ("reverse", ["b", "a"])]

        def layout(routes, terrain=grid, blocked=()):
            return distribution(
                poles,
                routes,
                [],
                PowerSurvey(terrain, grid, blocked, default_height=10),
                GeometryAudit(),
            )

        records = layout(lines)
        self.assertCountEqual(
            [r.kind for r in records], ["pole", "pole_transformer", "conductor"]
        )
        self.assertFalse(
            any(r.kind == "conductor" for r in layout([("gap", ["a", "missing", "b"])]))
        )
        hill = grid.copy()
        hill[:, 32:38] = 5
        sag = next(r.values[4] for r in layout(lines, hill) if r.kind == "conductor")
        self.assertGreater(sag, 0)
        self.assertLessEqual(sag, 0.5)
        # A narrow crest between the regular metre samples still limits sag.
        hill.fill(0)
        hill[:, 34:36] = 5
        poles["a"] = ((10.5, 20), False)
        poles["b"] = ((60.5, 20), True)
        sag = next(r.values[4] for r in layout(lines, hill) if r.kind == "conductor")
        self.assertLessEqual(sag, 0.5)
        hill[:, 32:38] = 12
        self.assertFalse(any(r.kind == "conductor" for r in layout(lines, hill)))
        blocked = [sh.box(9, 19, 11, 21)]
        self.assertEqual(
            [r.kind for r in layout(lines, blocked=blocked)], ["pole_transformer"]
        )

    def test_station(self):
        from orion_power import PowerSurvey, distribution

        grid = np.zeros((90, 100))
        sites = [
            ("yard", "substation", sh.box(20, 20, 30, 27)),
            ("unit", "transformer", sh.Point(25, 24)),
        ]
        records = distribution(
            {},
            [],
            sites,
            PowerSurvey(grid, grid, [], default_height=10),
            GeometryAudit(),
        )
        kinds = [r.kind for r in records]
        self.assertEqual(kinds.count("transformer"), 1)
        self.assertIn("service_gate", kinds)
        self.assertNotIn("substation", kinds)
        self.assertFalse(
            distribution(
                {},
                [],
                sites,
                PowerSurvey(grid, grid, [sh.box(18, 18, 32, 30)], default_height=10),
                GeometryAudit(),
            )
        )


if __name__ == "__main__":
    unittest.main()
