"""Transmission scenery and power distribution fixtures."""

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
