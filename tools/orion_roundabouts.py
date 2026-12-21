"""Metric roundabout entry geometry. Travel signs follow the source lines."""

from dataclasses import dataclass
import numpy as np
import shapely as sh
from shapely.ops import substring
from orion_roads import roundabout_limits
from orion_roadside import Approach, dashes


def exit_corner(incoming, width, outgoing, exit_width, radius, protected=None):
    """Fit a left-hand tangent fillet between connected directed road axes.

    Use metres in east/south coordinates. The intersection of the two parallel
    offsets locates the rolling circle. Reject extrapolated contacts, ambiguities
    and new paving on protected features. Return an overlapping paving polygon for union or None.
    """
    if not all(0 < d < np.inf for d in (width, exit_width, radius)):
        raise ValueError("Invalid exit dimensions")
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
    road = incoming.buffer(width / 2) | outgoing.buffer(exit_width / 2)
    paving = sector - centre.buffer(radius, quad_segs=128)
    patch = paving - road
    if patch.is_empty or patch.geom_type != "Polygon" or patch.area < 0.01:
        return None
    if protected is not None and patch.intersects(protected):
        return None
    return paving


def departure(points, heading, pavement, clearance):
    """Ease a dedicated exit link from the rim heading to the outgoing tangent.

    Keep endpoints and station count. Reject reversals, turns with insufficient
    space for the swept half-width in metres and already straighter paths.
    """
    if len(points) < 3 or not np.linalg.norm(heading) or clearance <= 0:
        return None
    path = np.asarray(points, dtype=float)
    a, b = path[0], path[-1]
    length = np.linalg.norm(b - a)
    tail = b - path[-2]
    if not length or not np.linalg.norm(tail):
        return None
    start = heading / np.linalg.norm(heading)
    end = tail / np.linalg.norm(tail)
    if min(start @ (b - a), end @ (b - a)) <= 0:
        return None
    c = a + start * length / 3
    d = b - end * length / 3
    t = np.linspace(0, 1, len(path))[:, None]
    u = 1 - t
    curve = u**3 * a + 3 * u * u * t * c + 3 * u * t * t * d + t**3 * b

    def bend(samples):
        steps = np.diff(samples, axis=0)
        tangents = steps / np.linalg.norm(steps, axis=1)[:, None]
        return np.linalg.norm(
            np.diff(np.vstack([start, tangents, end]), axis=0), axis=1
        ).max()

    if bend(curve) >= bend(path) or not pavement.covers(
        sh.LineString(curve).buffer(clearance)
    ):
        return None
    return curve


def approach_dashes(marks, arcs):
    """Keep complete approach dashes outside same-level circulating lanes.

    Each arc supplies a directed axis and full carriageway width in metres.
    """
    surface = sh.union_all([line.buffer(width / 2) for line, width in arcs])
    sh.prepare(surface)
    return [mark for mark in marks if not surface.intersects(mark)]


def _smooth_ring(line, tolerance):
    """Round each join with a tangent quadratic within the supplied metre limit."""
    points = sh.get_coordinates(sh.remove_repeated_points(line))[:-1]
    offsets = np.roll(points, -1, axis=0) - points
    lengths = np.linalg.norm(offsets, axis=1)
    forward = offsets / lengths[:, None]
    back = -np.roll(forward, 1, axis=0)
    # At t=1/2 the curve is trim * (back + forward) / 4 from the
    # corner. Cap both trims at half a segment to avoid crossing.
    bend = np.linalg.norm(back + forward, axis=1)
    trim = np.minimum(lengths, np.roll(lengths, 1)) / 2
    trim = np.minimum(trim, 4 * tolerance / np.maximum(bend, 1e-12))
    t = np.linspace(0, 1, 9)[:, None]
    curves = points[:, None, :] + trim[:, None, None] * (
        (1 - t) ** 2 * back[:, None, :] + t**2 * forward[:, None, :]
    )
    result = sh.remove_repeated_points(sh.LinearRing(curves.reshape(-1, 2)))
    return sh.LineString(result.coords) if result.is_ring else line


def circulating_marks(axis, mark, gap, width, *, tolerance=0):
    """Fit whole marks to a simple loop, sharing the residual between all gaps."""
    if not all(0 < value < np.inf for value in (mark, gap, width)) or not (
        0 <= tolerance < np.inf
    ):
        raise ValueError("Invalid circulating mark dimensions")
    if not axis.is_ring:
        return []
    # Canonical seam and winding keep paint stable when source ways are split.
    line = sh.LineString(sh.normalize(sh.Polygon(axis)).exterior.coords)
    if tolerance:
        line = _smooth_ring(line, tolerance)
    count = round(line.length / (mark + gap))
    if count < 2 or count * mark >= line.length:
        return []
    spacing = line.length / count - mark
    return list(dashes(line, mark, spacing, width, inset=spacing / 2))


@dataclass(frozen=True)
class Entry:
    """A connected incoming arm, circulating outer envelope and central island."""

    arm: Approach
    width: float
    rim: sh.Geometry
    island: sh.Geometry


def entries(roads, members, directions):
    """Find both ends independently, omitting exits and incomplete rings."""
    lines = [line for line, _ in roads]
    rings, cuts = roundabout_limits(lines, members)
    surfaces = {}
    nodes = {}
    for i, region in rings.items():
        line, width = roads[i]
        surfaces.setdefault(region, []).append(line.buffer(width / 2))
        for node in line.coords:
            nodes[node] = region
    zones = {}
    for region, parts in surfaces.items():
        pavement = sh.union_all(parts)
        zones[region] = (region | pavement, region - pavement)
    for i in sorted(cuts):
        line, width = roads[i]
        for d, node, s in ((1, line.coords[-1], line.length), (-1, line.coords[0], 0)):
            region = nodes.get(node)
            if (
                region is None
                or not cuts[i].covers(sh.Point(node))
                or directions[i] == -d
            ):
                continue
            yield Entry(Approach(i, line, s, d), width, *zones[region])


def marking(site, side, incoming, mark, gap, thickness, *, surface=None, grid_size=0):
    """Fit a row of full dashes to the outer arc within the inbound lane band.

    Side +1 selects the left edge in travel coordinates, -1 the right.
    The incoming width may include multiple lanes of unequal widths.
    A positive grid size in metres matches the receiving surface precision
    before testing coverage on the optional surface. Reject grids that join
    or collapse dashes.
    """
    if (
        side not in (-1, 1)
        or not 0 <= grid_size < np.inf
        or not 0 < incoming <= site.width
        or not all(0 < v < np.inf for v in (mark, gap, thickness))
    ):
        raise ValueError("Invalid roundabout marking profile")
    arm = site.arm
    reach = min(arm.length, site.width * 2 + 8)
    approach = substring(arm.line, arm.station - arm.direction * reach, arm.station)
    half = site.width / 2
    # In east/south coordinates negative buffer offsets are travel-left.
    outer = approach.buffer(half, cap_style="flat")
    if incoming < site.width:
        boundary = sh.offset_curve(approach, side * (incoming - half))
        if boundary.is_empty:
            return None
        outer = outer & boundary.buffer(-side * incoming, single_sided=True)
    edge = site.rim.buffer(thickness / 2 + 0.10).boundary
    arcs = [
        arc
        for arc in sh.get_parts(edge & outer.buffer(-0.06))
        if arc.geom_type == "LineString" and arc.length >= mark
    ]
    if not arcs:
        return None
    arc = min(arcs, key=lambda g: g.distance(sh.Point(arm.at(0)[0])))
    if not 0.8 * incoming <= arc.length <= 2 * incoming:
        return None
    count = int((arc.length + gap) / (mark + gap))
    inset = max(0, (arc.length - count * mark - (count - 1) * gap) / 2)
    ink = sh.union_all(list(dashes(arc, mark, gap, thickness, inset)))
    if grid_size:
        rounded = sh.set_precision(ink, grid_size)
        if sh.get_num_geometries(rounded) != sh.get_num_geometries(ink):
            return None
        ink = rounded
    if ink.is_empty or site.rim.intersects(ink):
        return None
    if surface is not None and not surface.covers(ink):
        # Predicates use exact coordinates even after precision reduction.
        # Check for overhang at the same resolution as the exported overlay.
        if (
            not grid_size
            or not sh.difference(ink, surface, grid_size=grid_size).is_empty
        ):
            return None
    return ink


def footprint(position, facing, width):
    """Return the swept board extent, including rounding and post depth."""
    axis = np.array([facing[1], -facing[0]]) * width / 2
    return sh.LineString([position - axis, position + axis]).buffer(0.15)


def board(site, width, blocked, reserve):
    """Search around the nearest island edge, then farther in, facing upstream."""
    if not 0 < width < np.inf:
        raise ValueError("Invalid board width")
    mouth = sh.Point(site.arm.at(0)[0])
    eye = site.arm.at(min(12, site.arm.length))[0]
    for depth in (0.85, 1.45, 2.25, 3.25):
        core = site.island.buffer(-depth)
        if core.is_empty:
            break
        edge = min(sh.get_parts(core), key=mouth.distance).exterior
        station = edge.project(mouth)
        for shift in (0, -0.6, 0.6, -1.2, 1.2, -1.8, 1.8):
            p = np.array(edge.interpolate((station + shift) % edge.length).coords[0])
            face = (eye - p) / np.linalg.norm(eye - p)
            shape = footprint(p, face, width)
            if (
                site.island.covers(shape)
                and not blocked.intersects(shape)
                and reserve(p)
            ):
                return p, face
    return None


def validate(site, asphalt, finish, ink, sign, width, audit):
    """Fail invalid exported geometry and flag missing sign positions for review."""
    point, along, _ = site.arm.at(0)

    def fail(reason):
        audit.record("error", "roundabout.geometry", point, reason)
        raise ValueError(reason)

    if ink is not None:
        core = ink.buffer(-0.003)
        if (
            core.is_empty
            or not asphalt.covers(core)
            or not finish.covers(core)
            or core.intersects(site.rim)
        ):
            fail("Keep roundabout paint on the approach outside the circulating lanes")
    if sign is None:
        audit.record(
            "review", "roundabout.board", point, "Check island space and obstructions"
        )
        return False
    p, face = sign
    eye = site.arm.at(min(12, site.arm.length))[0]
    if not np.isclose(np.linalg.norm(face), 1, atol=0.001) or (
        eye - p
    ) @ face < 0.95 * np.linalg.norm(eye - p):
        fail("Face the sign towards incoming drivers")
    shape = footprint(p, face, width)
    if not site.island.covers(shape) or asphalt.intersects(shape):
        fail("Keep the entire board inside the island")
    return True
