"""Metric roundabout entry geometry. Travel signs follow the source lines."""

from dataclasses import dataclass
import numpy as np
import shapely as sh
from shapely.ops import substring
from orion_roads import roundabout_limits
from orion_roadside import Approach, dashes


@dataclass(frozen=True)
class ExitArm:
    """Outward axis and available rim arcs, including the entry for a shared arm."""

    road: int
    outgoing: sh.LineString
    arc: sh.LineString
    members: tuple
    diameter: float
    following: sh.LineString | None


def exit_arms(roads, members):
    """Trace left-driving exits of complete clockwise rings in east/south metres.

    Each road supplies its axis, width and permitted direction (0 or +/-1).
    Follow directed pieces through survey seams but stop at the preceding
    arm. Do not interpret a crossing without a shared vertex as a junction.
    """
    members = set(members)
    rims = []
    edges = {}
    for i in sorted(members):
        line, _, sign = roads[i]
        if not sign:
            continue
        rim = line if sign > 0 else line.reverse()
        rims.append(rim)
        for a, b in zip(rim.coords, rim.coords[1:]):
            edges[a, b] = i
    attachments = {}
    for i, (line, _, sign) in enumerate(roads):
        if i in members:
            continue
        for p in line.coords:
            attachments.setdefault(p, set()).add(i)
    for loop in sh.get_parts(sh.line_merge(sh.MultiLineString(rims), directed=True)):
        if not loop.is_ring or not sh.is_ccw(loop):
            continue
        points = list(loop.coords)
        indices = tuple(sorted({edges[a, b] for a, b in zip(points, points[1:])}))
        diameter = 2 * sh.minimum_bounding_radius(loop) + max(
            roads[i][1] for i in indices
        )
        points.pop()
        joins = [j for j, p in enumerate(points) if p in attachments]
        if len(joins) < 2:
            continue
        for k, j in enumerate(joins):
            p = points[j]
            if len(attachments[p]) != 1:
                continue
            (i,) = attachments[p]
            line, _, sign = roads[i]
            outward = (
                line
                if sign > 0 or (not sign and line.coords[0] == p)
                else line.reverse()
            )
            if outward.coords[0] != p or outward.is_closed:
                continue
            previous = joins[k - 1]
            arc = (
                points[previous : j + 1]
                if previous < j
                else points[previous:] + points[: j + 1]
            )
            following = None
            if not sign:
                stop = joins[(k + 1) % len(joins)]
                following = sh.LineString(
                    points[j : stop + 1]
                    if stop > j
                    else points[j:] + points[: stop + 1]
                )
            yield ExitArm(i, outward, sh.LineString(arc), indices, diameter, following)


def arm_corner(site, width, exit_width, radius, protected=None):
    """Fit both corners of a shared arm or neither, keeping neighbouring arms clear."""
    if site.following is None:
        return exit_corner(
            site.arc, width, site.outgoing, exit_width, radius, protected
        )
    # Adjacent arms can each use half the intervening rim. The incoming
    # traversal is the reverse of the same undivided outward axis.
    before = substring(site.arc, 0.5, 1, normalized=True)
    after = substring(site.following, 0, 0.5, normalized=True)
    left = exit_corner(before, width, site.outgoing, exit_width, radius, protected)
    right = exit_corner(
        site.outgoing.reverse(), exit_width, after, width, radius, protected
    )
    if left is None or right is None:
        return None
    return left | right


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


def _shared_departure(nodes, first, incoming, asphalt):
    """Allow parallel lanes more turning room before their common station.

    Move the join at most halfway towards the next station on its own
    axis. Retain both connections unless every approach gets a gentler
    change of heading and the swept width stays inside the road.
    """
    point = np.asarray(nodes[first][:2], dtype=float)
    end = np.asarray(nodes[first + 1][:2], dtype=float)
    join = (point + end) / 2

    def bend(start, via, heading):
        steps = np.array([heading, via - start, end - via])
        lengths = np.linalg.norm(steps, axis=1)
        if min(lengths) < 0.001:
            return np.inf
        return np.linalg.norm(np.diff(steps / lengths[:, None], axis=0), axis=1).max()

    for i in incoming:
        start = np.asarray(nodes[i][:2])
        heading = start - nodes[i - 1][:2]
        if bend(start, join, heading) >= bend(start, point, heading):
            return None
        if not asphalt.covers(sh.LineString([start, join, end]).buffer(1.1)):
            return None
    return [join]


def ease_departures(nodes, sections, branches, rings, corners, asphalt, audit):
    """Ease dedicated departure stations without changing links or rim traffic."""
    # Only change dedicated departure stations. Shared circulating stations,
    # successor indices and the give-way approaches stay in place.
    predecessors = {}
    for start, end in branches + [(i, row[3]) for i, row in enumerate(nodes)]:
        predecessors.setdefault(end, []).append(start)
    rim = {last: (a, b) for _, last, a, b in sections if (a, b) in rings}
    for first, last, a, b in sections:
        if (a, b) not in corners:
            continue
        incoming = predecessors.get(first, [])
        curve = None
        if len(incoming) == 1 and incoming[0] in rim:
            start = incoming[0]
            heading = np.subtract(nodes[start][:2], nodes[start - 1][:2])
            points = [nodes[start][:2]] + [row[:2] for row in nodes[first : last + 1]]
            fitted = departure(points, heading, asphalt, 1.1)
            if fitted is not None:
                curve = fitted[1:]
        elif len(incoming) > 1 and first < last:
            feeders = {rim.get(i) for i in incoming}
            if len(feeders) == 1 and None not in feeders:
                curve = _shared_departure(nodes, first, incoming, asphalt)
        if curve is None:
            audit.record("review", "roundabout.path", a, "Retained original exit path")
            continue
        for row, point in zip(nodes[first : last + 1], curve):
            row[:2] = point
        audit.record("confirmed", "roundabout.path", a, "Eased dedicated departure")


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
