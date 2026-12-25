"""Metric road paint and roadside layout, independent of regional policy."""

import math
from collections import defaultdict
from dataclasses import dataclass
import numpy as np
import shapely as sh
from shapely.ops import substring



def dashes(line, mark, gap, width, inset=0):
    """Yield complete flat-ended marks in metres, following the actual bends."""
    if not all(math.isfinite(x) and x > 0 for x in (width, mark, gap)) or not (
        math.isfinite(inset) and inset >= 0
    ):
        raise ValueError("Invalid broken line dimensions")
    for start in np.arange(inset, line.length - inset - mark + 1e-9, mark + gap):
        yield substring(line, start, start + mark).buffer(width / 2, cap_style="flat")


def frame(line, distance, direction=1):
    """Return station, travel and left vectors in east/south coordinates."""
    if direction not in (-1, 1) or not 0 <= distance <= line.length:
        raise ValueError("Invalid approach station")
    a = line.interpolate(max(0, distance - 1))
    b = line.interpolate(distance + 1)
    delta = np.subtract(b.coords[0], a.coords[0])
    length = np.linalg.norm(delta)
    if not length:
        raise ValueError("Undefined road tangent")
    along = direction * delta / length
    return np.array(line.interpolate(distance).coords[0]), along, along[::-1] * [1, -1]


def stations(line, spacing, setback):
    """Distribute posts symmetrically with a minimum clearance from both ends."""
    if not (0 < spacing < math.inf and 0 <= setback < math.inf):
        raise ValueError("Invalid post spacing")
    if line.length < 2 * setback or not line.length:
        return
    count = max(1, round(line.length / spacing))
    for i in range(count):
        distance = line.length * (i + 0.5) / count
        if setback <= distance <= line.length - setback:
            yield distance


@dataclass(frozen=True)
class PostClearance:
    """Post radius, rear setback and required clear footway in metres."""

    radius: float
    inset: float
    clear: float


class FootwayPosts:
    """Fit a circular post base to the rear of the first adjacent walk."""

    def __init__(self, walks, clearance, *, audit=None, limit=3.0, returns=()):
        radius, inset, clear = clearance.radius, clearance.inset, clearance.clear
        if not (0 < radius <= inset < math.inf and 0 < clear < math.inf):
            raise ValueError("Invalid post or footway clearance")
        self.walks = sh.STRtree(sh.get_parts(walks))
        self.returns = sh.STRtree(returns)
        self.radius = radius
        self.inset = inset
        self.clear = clear
        self.audit = audit
        self.limit = limit

    def position(self, kerb, outward, verge, limit=3.0):
        """Trace a unit outward normal. A clipped or narrow walk vetoes this side."""
        if not (0 < verge < limit < math.inf):
            raise ValueError("Invalid verge or search distance")
        p = np.asarray(kerb)
        n = np.asarray(outward)
        # An inferred return can move the kerb out from the nominal
        # half-width. Only traverse pavement attached to this station.
        if len(self.returns):
            ray = sh.LineString([p, p + 2 * limit * n])
            start = sh.Point(p)
            ids = self.returns.query(start, predicate="intersects")
            if len(ids):
                parts = sh.get_parts(sh.union_all(self.returns.geometries[ids]) & ray)
                reach = max(
                    (part.length for part in parts if part.covers(start)), default=0
                )
                if reach >= ray.length:
                    return None
                p = p + reach * n
        ray = sh.LineString([p - self.radius * n, p + limit * n])
        ids = self.walks.query(ray, predicate="intersects")
        candidate = p + verge * n
        if not len(ids):
            # Avoid grazing the end of a walk on a bare verge.
            if len(
                self.walks.query(
                    sh.Point(candidate), predicate="dwithin", distance=self.radius
                )
            ):
                return None
            return candidate
        parts = sh.get_parts(sh.intersection(self.walks.geometries.take(ids), ray))
        start, end = min(
            (min(dist), max(dist))
            for part in parts
            if len(dist := (sh.get_coordinates(part) - p) @ n)
        )
        if start > self.radius:
            return candidate if start > verge + self.radius else None
        if (
            end >= limit - 0.001
            or end - max(0, start) < self.inset + self.radius + self.clear
        ):
            return None
        candidate = p + (end - self.inset) * n
        base = sh.Point(candidate).buffer(self.radius)
        if not any(self.walks.geometries[i].covers(base) for i in ids):
            return None
        return candidate

    def validate(self, point, outward, *, trial=False):
        """Check the exported base and the clear route back towards the kerb."""
        p = np.round(point, 3)
        n = np.asarray(outward)
        base = sh.Point(p).buffer(self.radius)
        ids = self.walks.query(base, predicate="intersects")
        if not len(ids):
            return "verge"
        # Allow for millimetre coordinates on both polygon and post.
        probe = sh.LineString(
            [p - n * (self.clear + self.radius - 0.002), p + n * (self.inset - 0.002)]
        )
        beyond = sh.Point(p + n * (self.inset + 0.002))
        for walk in self.walks.geometries.take(ids):
            if walk.covers(base) and walk.covers(probe) and not walk.covers(beyond):
                return "footway"
        if trial:
            return None
        if self.audit is not None:
            self.audit.record(
                "error",
                "furniture.footway",
                p,
                "Check rear edge, post footprint and pedestrian clearance",
            )
        raise ValueError("Invalid footway post clearance")

    def reserve(self, kerb, outward, verge, accept):
        """Try one side, preserving all project-specific clearance and spacing tests."""
        p = self.position(kerb, outward, verge, self.limit)
        if p is None:
            return None
        p = np.round(p, 3)
        surface = self.validate(p, outward, trial=True)
        if surface is None or not accept(p):
            return None
        if self.audit is not None:
            key = f"validated_{surface}_posts"
            self.audit.metrics[key] = self.audit.metrics.get(key, 0) + 1
        return p


class PostIndex:
    """Reserve clear locations against fixed obstacles, junctions and earlier posts."""

    def __init__(self, obstacles, junctions):
        self.obstacles = sh.STRtree(list(obstacles))
        self.junctions = sh.STRtree(list(junctions))
        self.positions = {}

    def accept(self, point, clearance, setback, separation):
        """Reserve a post if all three minimum metric distances hold."""
        if not all(
            math.isfinite(x) and x >= 0 for x in (clearance, setback, separation)
        ):
            raise ValueError("Invalid post clearance")
        p = sh.Point(point)
        if not np.isfinite(p.coords[0]).all():
            return False
        for tree, distance in ((self.obstacles, clearance), (self.junctions, setback)):
            if len(tree.query(p, predicate="dwithin", distance=distance)):
                return False
        # Search neighbouring grid buckets even when two roads share a verge.
        x, z = (math.floor(v / 10) for v in point)
        reach = math.ceil(separation / 10)
        for i in range(x - reach, x + reach + 1):
            for j in range(z - reach, z + reach + 1):
                if any(
                    math.dist(point, q) <= separation
                    for q in self.positions.get((i, j), ())
                ):
                    return False
        self.positions.setdefault((x, z), []).append(tuple(point))
        return True


def rail_panels(line, excluded, pitch):
    """Clip a mapped rail before subdividing its bends into bounded straight panels."""
    if not 0 < pitch < math.inf:
        raise ValueError("Invalid rail pitch")
    for part in sh.get_parts(line - excluded):
        if part.geom_type != "LineString":
            continue
        points = sh.segmentize(part, pitch).coords
        for a, b in zip(points, points[1:]):
            if math.dist(a, b) >= 0.01:
                yield sh.LineString([a, b])


@dataclass(frozen=True)
class Approach:
    """One arm arriving at a vertex, indexed by input road and traversal sign."""

    road: int
    line: sh.LineString
    station: float
    direction: int

    @property
    def length(self):
        """Available distance upstream on the source way."""
        return self.station if self.direction > 0 else self.line.length - self.station

    def at(self, setback):
        """Return an incoming travel frame at a nonnegative upstream distance."""
        if not 0 <= setback <= self.length:
            raise ValueError("Approach too short")
        return frame(self.line, self.station - self.direction * setback, self.direction)


def approaches(lines):
    """Index arms on either side of each exact vertex without joining overpasses."""
    result = defaultdict(list)
    for i, line in enumerate(lines):
        points = list(line.coords)
        station = 0
        total = line.length
        for vertex, (a, b) in enumerate(zip(points, points[1:]), 1):
            length = math.dist(a, b)
            if length:
                result[a].append(Approach(i, line, station, -1))
                # Match the GEOS endpoint exactly despite summation roundoff.
                station = (
                    total if vertex == len(points) - 1 else min(total, station + length)
                )
                result[b].append(Approach(i, line, station, 1))
    return result


def _stop_approach(arm, controls, network):
    """Bound the divided approach at the nearest junction or control."""
    # Bound the search by the next junction or conflicting control.
    points = list(arm.line.coords)
    if arm.direction > 0:
        points.reverse()
    end = next(
        (
            i
            for i, p in enumerate(points[1:], 1)
            if p in controls or len(network[p]) != 2
        ),
        len(points) - 1,
    )
    if end < len(points) - 1:
        line = sh.LineString(points[: end + 1])
        if arm.direction > 0:
            line = sh.reverse(line)
        arm = Approach(
            arm.road, line, line.length if arm.direction > 0 else 0, arm.direction
        )
    return arm


def shared_stop(network, arm, shared, divided, controls):
    """Return the incoming arm at the widening and shared distance in metres.

    Supply road indices for bidirectional single lanes and roads with
    separate directional lanes. Follow exact vertices upstream only. A
    branch, intervening control, loop or unsupported exit needs review.
    """
    if arm.road not in shared:
        return arm, 0
    seen = set()
    distance = 0
    while arm.road in shared:
        if arm.road in seen:
            return None
        seen.add(arm.road)
        points = list(arm.line.coords)
        if arm.direction > 0:
            points.reverse()
        # An arm can start at a junction internal to the source way.
        remaining = arm.line.length
        for a, b in zip(points, points[1:]):
            length = math.dist(a, b)
            if remaining <= arm.length + 1e-7 and length:
                if b in controls or len(network[b]) != 2:
                    return None
                distance += length
            remaining -= length
        onward = [a for a in network[points[-1]] if a.road != arm.road]
        if len(onward) != 1:
            return None
        arm = onward[0]
    if arm.road not in divided:
        return None
    return _stop_approach(arm, controls, network), distance


def turn(incoming, outgoing):
    """Classify a left, straight or right exit from the approach in the XZ plane."""
    _, _, left = incoming.at(min(5, incoming.length / 2))
    _, reverse, _ = outgoing.at(min(5, outgoing.length / 2))
    side = float(left @ reverse)
    return 0 if abs(side) < 0.5 else (1 if side > 0 else -1)


def bands(width, minimum, maximum):
    """Fit centred alternating strips with unpainted edges and equal pitch."""
    if not 0 < minimum <= maximum < math.inf or not 0 < width < math.inf:
        raise ValueError("Invalid crossing dimensions")
    count = int(width / minimum)
    if count % 2 == 0:
        count -= 1
    if count < 3 or width / count > maximum:
        return []
    pitch = width / count
    return [
        ((i - count / 2) * pitch, (i + 1 - count / 2) * pitch)
        for i in range(1, count, 2)
    ]


def _passing_network(roads, taper):
    """Connect compatible two-way sections and locate allocation changes."""
    network = approaches(line for line, _ in roads)
    neighbours = defaultdict(set)
    switches = set()
    joins = {}
    for node, arms in network.items():
        if len(arms) != 2:
            continue
        a, b = arms
        i, j = a.road, b.road
        first, x = roads[i]
        second, y = roads[j]
        if i == j or x is None or y is None or not math.isclose(abs(x), abs(y)):
            continue
        # Directions point into the node. Convert offsets to the same frame.
        direction, other = a.at(0)[1], b.at(0)[1]
        if direction @ other > -0.95:
            continue
        if math.isclose(x * a.direction, y * b.direction):
            if min(first.length, second.length) <= 2 * taper:
                continue
            switches.add((i, node))
            switches.add((j, node))
        else:
            # A common mitre keeps the offset continuous across a bend.
            normal = (direction - other)[::-1] * [-1, 1]
            joins[node] = np.asarray(node) + normal * x * a.direction / (
                1 - direction @ other
            )
        neighbours[i].add(j)
        neighbours[j].add(i)

    return neighbours, switches, joins


def _taper_axes(line, offset, start, end, joins):
    """Generate and check both painted axes between the supplied taper limits."""
    coords = np.array(line.coords)
    # Insert the taper limits even on sparse, long straight segments.
    interior = np.cumsum(np.linalg.norm(np.diff(coords, axis=0), axis=1))[:-1]
    stations = np.unique(np.r_[0, interior, start, line.length - end, line.length])
    axis = []
    for s in stations:
        point, _, left = frame(line, s)
        fraction = min(
            s / start if start else 1, (line.length - s) / end if end else 1, 1
        )
        axis.append(point - left * offset * fraction)
    for k in (0, -1):
        if line.coords[k] in joins:
            axis[k] = joins[line.coords[k]]
    solid = sh.LineString(axis)
    broken = sh.offset_curve(substring(line, start, line.length - end), -offset)
    if (
        not solid.is_simple
        or broken.is_empty
        or not solid.disjoint(broken)
        or not line.buffer(abs(offset) * 3).covers(solid)
    ):
        raise ValueError("Invalid passing lane geometry")
    return solid, broken


def passing_lanes(roads, taper):
    """Return solid and broken axes for connected, symmetric 2+1 sections.

    Each road supplies a line and a signed offset to the opposing flow, or
    None for an ineligible road. Only an actual change of lane allocation
    establishes an alternating corridor. Taper is the run on each side.
    """
    if not 0 < taper < math.inf:
        raise ValueError("Expected a positive taper length")
    neighbours, switches, joins = _passing_network(roads, taper)
    pending = [i for i, _ in switches]
    result = {}
    while pending:
        i = pending.pop()
        if i in result:
            continue
        line, offset = roads[i]
        start = taper if (i, line.coords[0]) in switches else 0
        end = taper if (i, line.coords[-1]) in switches else 0
        result[i] = _taper_axes(line, offset, start, end, joins)
        pending.extend(neighbours[i])
    return result

from orion_roadside_items import (
    ForkArm,
    PassingFork,
    _fork_stem,
    _fit_branches,
    _check_transitions,
    junction_forks,
    check_lane_links,
    align_fork_lanes,
    _splitter_tip,
    passing_fork,
    _fork_surface,
    fork_separators,
    deck_strokes,
    paired_strokes,
    marker_row,
    edge_markers,
)
