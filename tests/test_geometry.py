"""Aggregated regression fixtures for import-time geometry decisions."""

from importlib.util import find_spec
from pathlib import Path
import sys
import unittest

if __name__ == "__main__" and any(
    find_spec(name) is None for name in ("numpy", "shapely", "rasterio")
):
    sys.exit(77)

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_geometry_subways import Branch, PedestrianSubways, JunctionPriority, JunctionYield
from test_geometry_roundabouts import RoundaboutEntries, RoundaboutBoards, TrafficCalming, InformalCrossing, CalmingValidation, BoundaryContext, BoundaryAccess, BoundaryValidation
from test_geometry_crossings import CrossingInference, CrossingLayout, ParcelNetwork, BoundaryEvidence, BoundaryClearance, GeometryValidation, RoadControls
from test_geometry_roadside import RoadsideLayout
from test_geometry_sections import GeometrySections, GeometryProfiles
from test_geometry_bridges import GeometryGrades, GeometryWalls, GeometryDecks, GeometryUnderpasses
from test_geometry_buildings import GeometryBuildings, GeometryTrees, FacilityLayout, RecreationGeometry, AmenityPlacement
from test_geometry_power import TransmissionScenery, PowerDistribution


if __name__ == "__main__":
    unittest.main()
