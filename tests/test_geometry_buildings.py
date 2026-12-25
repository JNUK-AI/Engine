"""Building, tree, facility, recreation and amenity fixtures."""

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
