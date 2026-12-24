"""Tangent kerb returns for inferred road junctions in local metres."""

from dataclasses import dataclass
import numpy as np
import shapely as sh


@dataclass(frozen=True)
class Corner:
    """Overlapping road surface and circular kerb between tangent contacts."""

    paving: sh.Polygon
    arc: sh.LineString
    centre: sh.Point


def conflicting_returns(corners):
    """Reject both candidates if one would pave over another tangent arc."""
    index = sh.STRtree([corner.paving for corner in corners])
    conflicts = set()
    for i, corner in enumerate(corners):
        for j in index.query(corner.arc):
            if i != j and (corner.arc & corners[j].paving).length > 0.001:
                conflicts.update((i, j))
    return conflicts


def return_walks(corners, walks, width):
    """Connect existing footways only where both tangencies have walk support."""
    if not 0 < width < np.inf:
        raise ValueError("Invalid pavement width")
    index = sh.STRtree(walks)
    result = []
    for corner in corners:
        centre = np.asarray(corner.centre.coords[0])
        ends = np.asarray(corner.arc.coords)[[0, -1]]
        normals = centre - ends
        normals /= np.linalg.norm(normals, axis=1)[:, None]
        probes = sh.points(ends + normals * width / 2)
        if all(len(index.query(p, predicate="intersects")) for p in probes):
            result.append(corner.arc.buffer(width))
    return result


def _tangent_sector(approach, departure, radius):
    """Require unique offset intersection and contacts inside both axis extents."""
    incoming, width = approach
    outgoing, exit_width = departure
    joint = incoming.coords[-1]
    if joint != outgoing.coords[0]:
        return None
    axes = (incoming, outgoing)
    distances = (radius + width / 2, radius + exit_width / 2)
    centre = sh.intersection(
        *[sh.offset_curve(line, -d, quad_segs=128) for line, d in zip(axes, distances)]
    )
    if centre.is_empty or centre.geom_type != "Point":
        return None
    contacts = []
    for line, d in zip(axes, distances):
        station = line.project(centre)
        if not 0 < station < line.length or abs(line.distance(centre) - d) > 0.005:
            return None
        contacts.append(line.interpolate(station).coords[0])
    sector = sh.Polygon([joint, contacts[0], centre.coords[0], contacts[1]])
    if not sector.is_valid or sector.area == 0:
        return None
    return centre, sector


def tangent_corner(approach, departure, radius, protected=None, *, details=False):
    """Fit a left-hand tangent fillet between connected directed road axes.

    Use metres in east/south coordinates. The intersection of the two parallel
    offsets locates the rolling circle. Reject extrapolated contacts, ambiguities
    and new paving on protected features. Return the paving polygon, or a Corner with its arc when details are requested. Return None for an unsafe fit.
    """
    incoming, width = approach
    outgoing, exit_width = departure
    if not all(0 < d < np.inf for d in (width, exit_width, radius)):
        raise ValueError("Invalid corner dimensions")
    contact = _tangent_sector(approach, departure, radius)
    if contact is None:
        return None
    centre, sector = contact
    road = incoming.buffer(width / 2) | outgoing.buffer(exit_width / 2)
    # Keep the chord error below 2 mm at the project radius.
    segments = (
        max(16, int(np.ceil(np.pi / (4 * np.arccos(1 - min(0.002 / radius, 1))))))
        if details
        else 128
    )
    circle = centre.buffer(radius, quad_segs=segments)
    paving = sector - circle
    patch = paving - road
    if patch.is_empty or patch.geom_type != "Polygon" or patch.area < 0.01:
        return None
    if protected is not None and patch.intersects(protected):
        return None
    if details:
        arc = sh.line_merge(sector & circle.boundary)
        if not isinstance(arc, sh.LineString) or arc.is_empty:
            return None
        return Corner(paving, arc, centre)
    return paving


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
