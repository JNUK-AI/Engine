"""Crossing, parcel, clearance and validation fixtures."""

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
