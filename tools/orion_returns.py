"""Tangent kerb returns for inferred road junctions in local metres."""

import numpy as np
import shapely as sh


def kerb_returns(road, arms, paving, radius):
    """Return added carriageway at supported junctions in local metres."""
    if not np.isfinite(radius) or radius <= 0:
        raise ValueError("Expected a positive finite return radius")
    edges = sh.STRtree([arm.boundary for arm in arms])
    support = paving.buffer(0.002)
    sh.prepare(support)
    additions = []
    polygons = sh.get_parts(sh.orient_polygons(road))
    for ring in sh.get_rings(polygons):
        points = sh.get_coordinates(ring)[:-1]
        before = np.roll(points, 1, axis=0) - points
        after = np.roll(points, -1, axis=0) - points
        lengths = np.linalg.norm(before, axis=1)
        u = before / lengths[:, None]
        v = after / np.roll(lengths, -1)[:, None]
        # The road lies on the left. Only recesses turning 45–135 degrees
        # can be sharp junctions, excluding sampled bends and acute gores.
        sine = u[:, 0] * v[:, 1] - u[:, 1] * v[:, 0]
        for i in np.flatnonzero(sine >= np.sqrt(0.5)):
            angle = np.arccos(u[i] @ v[i])
            reach = radius / np.tan(angle / 2)
            if min(lengths[i], lengths[(i + 1) % len(points)]) < reach:
                continue
            tip = points[i]
            ends = tip + reach * np.array([u[i], v[i]])
            if not support.covers(sh.Polygon([tip, *ends])):
                continue
            # Require different source edges along the two tangent runs.
            runs = sh.linestrings([[tip, end] for end in ends])
            owners = [
                {
                    j
                    for j in edges.query(run, predicate="dwithin", distance=0.002)
                    if edges.geometries[j].buffer(0.002).covers(run)
                }
                for run in runs
            ]
            if not all(owners) or owners[0] & owners[1]:
                continue
            centre = ends[0] + radius * np.array([-u[i, 1], u[i, 0]])
            start = ends[0] - centre
            theta = np.linspace(
                np.arctan2(start[1], start[0]),
                np.arctan2(start[1], start[0]) + angle - np.pi,
                21,
            )
            arc = centre + radius * np.column_stack((np.cos(theta), np.sin(theta)))
            additions.append(sh.Polygon([tip, *arc]))
    return sh.union_all(additions)
