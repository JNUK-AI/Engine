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


@dataclass(frozen=True)
class ForkArm:
    """Outward axis, outer traffic lane and join station on the original arm."""

    axis: sh.LineString
    running: sh.LineString
    station: float


@dataclass(frozen=True)
class PassingFork:
    """Full pavement, opposing divider and both arms up to a splitter tip."""

    surface: sh.Polygon
    separator: sh.LineString
    arms: tuple


def _fork_stem(roads, arms):
    """Find the two-way arm facing a pair of diverging one-way approaches."""
    flow = [roads[a.road][3] for a in arms]
    if len(arms) != 3 or flow.count(0) != 1 or None in flow:
        return None
    stem = arms[flow.index(0)]
    tangent = stem.at(0)[1]
    if all(tangent @ arm.at(0)[1] < -0.78 for arm in arms if arm is not stem):
        return stem
    return None


def _fit_branches(roads, arms, stem, node, audit):
    """Fit a complete fork or report the first unsupported condition for review."""
    branches = {
        -arm.direction * roads[arm.road][3]: arm for arm in arms if arm is not stem
    }
    _, width, count, _ = roads[stem.road]
    if set(branches) != {-1, 1} or len({a.road for a in arms}) != 3:
        audit.record(
            "review",
            "lane.direction",
            node,
            "Check branch directions and connectivity",
        )
        return
    ordered = [branches[1], branches[-1]]
    counts = [roads[a.road][2] for a in ordered]
    if sum(counts) != count or count not in (2, 3) or min(counts) < 1:
        audit.record(
            "review",
            "lane.allocation",
            node,
            "Check lane gain or loss at fork",
            lanes=[count, *counts],
        )
        return
    fit = None
    if all(a.length == a.line.length for a in arms):
        axis = stem.line if stem.direction > 0 else stem.line.reverse()
        offset = width * (counts[0] / count - 0.5)
        fit = passing_fork(
            axis,
            width,
            offset,
            [
                (
                    a.line if a.direction < 0 else a.line.reverse(),
                    roads[a.road][1],
                )
                for a in ordered
            ],
        )
    if fit is None:
        audit.record(
            "review",
            "lane.geometry",
            node,
            "Check branch curvature and splitter tip",
        )
    else:
        yield stem, ordered, fit
    return


def _check_transitions(roads, arms, node, audit):
    """Count through pairs and report abrupt changes of lane allocation or width."""
    directions = [a.at(0)[1] for a in arms]
    flow = [roads[a.road][3] for a in arms]
    through = 0
    # Only compare near-straight continuations with compatible travel.
    # Turning movements and side roads need not have the same capacity.
    for i, a in enumerate(arms):
        for j in range(i + 1, len(arms)):
            b = arms[j]
            if a.road == b.road or directions[i] @ directions[j] > -0.95:
                continue
            if (
                None in (flow[i], flow[j])
                or flow[i] * a.direction * flow[j] * b.direction > 0
            ):
                continue
            through += 1
            _, w, n, _ = roads[a.road]
            _, v, m, _ = roads[b.road]
            gap = abs(w - v) / 2
            if n != m or gap > 0.5:
                audit.record(
                    "review",
                    "lane.transition",
                    node,
                    "Check through lane allocation and edge taper",
                    lanes=[n, m],
                    gap_m=round(gap, 3),
                )
    return through


def junction_forks(roads, audit, bounds=None):
    """Screen all shared road vertices, yielding supported left-driving forks.

    Inputs are axis, width in metres, lane count and flow (0, +/-1, or None
    when protected). Yield the stem approach, ordered arms and proposed fit.
    A geometric crossing without a common vertex never establishes a join.
    """
    junctions = joins = through = 0
    for node, arms in approaches(r[0] for r in roads).items():
        if len(arms) < 2 or (bounds is not None and not bounds.covers(sh.Point(node))):
            continue
        if len(arms) == 2:
            if arms[0].road == arms[1].road:
                continue
            joins += 1
        else:
            junctions += 1
        stem = _fork_stem(roads, arms)
        if stem is not None:
            yield from _fit_branches(roads, arms, stem, node, audit)
        else:
            through += _check_transitions(roads, arms, node, audit)
    audit.metrics.update(junctions=junctions, way_joins=joins, through_pairs=through)


def check_lane_links(nodes, sections, branches, audit):
    """Measure lateral jumps across near-straight links at traffic junctions.

    Count every connected movement, including alternative turns. Compare the
    final stations against the local heading bisector so a normal bend alone
    does not look like a sideways step. Keep ambiguous transitions for review.
    """
    neighbours = defaultdict(set)
    exits = defaultdict(list)
    for first, last, a, b in sections:
        neighbours[a].add(b)
        neighbours[b].add(a)
        if nodes[last][3] != last:
            exits[last].append(nodes[last][3])
    for last, first in branches:
        exits[last].append(first)
    movements = through = 0
    for _, last, _, node in sections:
        if len(neighbours[node]) < 3:
            continue
        for first in exits[last]:
            movements += 1
            before = np.subtract(nodes[last][:2], nodes[last - 1][:2])
            after = np.subtract(nodes[first + 1][:2], nodes[first][:2])
            if min(np.linalg.norm(before), np.linalg.norm(after)) < 0.001:
                audit.record(
                    "review", "lane.station", node, "Check coincident traffic stations"
                )
                continue
            before /= np.linalg.norm(before)
            after /= np.linalg.norm(after)
            if before @ after < 0.9:
                continue
            through += 1
            along = before + after
            along /= np.linalg.norm(along)
            delta = np.subtract(nodes[first][:2], nodes[last][:2])
            lateral = abs(delta @ (along[::-1] * [-1, 1]))
            if lateral > 0.75 and lateral > 0.2 * np.linalg.norm(delta):
                audit.record(
                    "review",
                    "lane.link",
                    node,
                    "Check sideways movement between lane centres",
                    gap_m=round(float(lateral), 3),
                    source=last,
                    target=first,
                )
    audit.metrics.update(junction_movements=movements, through_movements=through)


def align_fork_lanes(nodes, sections, running):
    """Move only stations on the fitted arms, retaining links and setbacks."""
    for first, last, a, b in sections:
        if (a, b) not in running:
            continue
        for row in nodes[first : last + 1]:
            for road, branch in running[a, b]:
                station = road.project(sh.Point(row[:2]))
                if station >= branch.station:
                    continue
                path = branch.running
                # A second directed lane lies on the other side of the axis.
                direction = np.subtract(b, a)
                if np.subtract(row[:2], a) @ (direction[::-1] * [-1, 1]) > 0:
                    path = sh.LineString(
                        2 * np.asarray(branch.axis.coords) - np.asarray(path.coords)
                    )
                row[:2] = path.interpolate(
                    station / branch.station, normalized=True
                ).coords[0]
                break


def _splitter_tip(stem, width, offset, arms):
    """Find the first shared nose on both compatible branch offsets."""
    edges = []
    for (line, size), side in zip(arms, (-1, 1)):
        if line.coords[0] != stem.coords[-1] or not 0 < size < math.inf:
            return None
        start = width / 2 - side * offset
        if not 0.8 * start <= size <= 1.5 * start:
            return None
        edges.append(sh.offset_curve(line, -side * size / 2))
    tip = edges[0] & edges[1]
    # A bounded island can have a second nose where the same arms rejoin.
    # Each mouth owns only the first intersection along both outward axes.
    if (
        isinstance(tip, sh.MultiPoint)
        and len(tip.geoms) == 2
        and arms[0][0].coords[-1] == arms[1][0].coords[-1]
    ):
        a, b = sorted(tip.geoms, key=arms[0][0].project)
        if all(line.project(a) < line.project(b) for line, _ in arms):
            tip = a
    if tip.is_empty or not isinstance(tip, sh.Point):
        return None
    return tip


def passing_fork(stem, width, offset, arms):
    """Fit a symmetric 1+1 or 2+1 section to two outward ways ordered left to right.

    The stem ends at the common node. Offset is the signed opposing divider
    in the stem frame. Each arm supplies its axis and paved width in metres.
    Return None for ambiguous or unsupported geometry, leaving inputs intact.
    """
    if (
        len(arms) != 2
        or not 0 < width < math.inf
        or (offset != 0 and not math.isclose(abs(offset) * 6, width))
    ):
        return None
    origin, along, _ = frame(stem, stem.length)
    right = along[::-1] * [-1, 1]
    tip = _splitter_tip(stem, width, offset, arms)
    if tip is None:
        return None
    end = np.array(tip.coords[0])
    reach = (end - origin) @ along
    if (
        not 0.65 * width <= reach <= 6 * width
        or abs((end - origin) @ right - offset) > width / 4
    ):
        return None

    return _fork_surface((origin, along, right), width, offset, arms, tip)


def _fork_surface(axes, width, offset, arms, tip):
    """Interpolate the divider and both outer edges in the same stem frame."""
    origin, along, right = axes
    end = np.array(tip.coords[0])
    reach = (end - origin) @ along
    # Match the incoming tangent and the surveyed branch tangents. Use
    # corresponding samples across the section for paint and wheel paths.
    t = np.linspace(0, 1, math.ceil(reach) + 1)[:, None]

    def curve(start, finish, direction):
        a = origin + start * right
        b = a + along * reach / 3
        c = finish - direction * reach / 8
        return (
            (1 - t) ** 3 * a
            + 3 * (1 - t) ** 2 * t * b
            + 3 * (1 - t) * t**2 * c
            + t**3 * finish
        )

    middle = curve(offset, end, along)
    fitted, outer = [], []
    for (line, size), side in zip(arms, (-1, 1)):
        station = line.project(tip)
        if not 0 < station < line.length or not math.isclose(
            line.distance(tip), size / 2, abs_tol=0.001
        ):
            return None
        centre = np.array(line.interpolate(station).coords[0])
        normal = (centre - end) / (size / 2)
        tangent = normal[::-1] * [side, -side]
        if tangent @ along < 0.8 or (centre - origin) @ right * side <= 0:
            return None
        edge = curve(side * width / 2, 2 * centre - end, tangent)
        gap = (edge - middle) @ right * side
        # The tangent control can pull the outer edge inwards. Preserve
        # the narrower of the two projected carriageway widths throughout.
        minimum = min(width / 2 - side * offset, size * (tangent @ along))
        if min(gap) < 0.9 * minimum:
            return None
        edge += np.maximum(0, minimum - gap)[:, None] * side * right
        outer.append(edge)
        axis = (middle + edge) / 2
        running = (axis + edge) / 2 if side * offset < 0 else axis
        fitted.append(ForkArm(sh.LineString(axis), sh.LineString(running), station))
    surface = sh.Polygon(np.vstack([outer[0], end, outer[1][::-1]]))
    if not surface.is_valid or not surface.buffer(0.001).covers(sh.LineString(middle)):
        return None
    return PassingFork(surface, sh.LineString(middle), tuple(fitted))


def fork_separators(roads):
    """Join existing solid axes to island tips on fitted split carriageways.

    Each record supplies a centreline, width, split_edges output and optional
    solid axis. Only the two immediate branch segments can establish the tip.
    """
    arms = defaultdict(list)
    anchors = defaultdict(list)
    for line, width, splits, solid in roads:
        if solid is not None:
            for k in (0, -1):
                anchors[line.coords[k]].append(solid.coords[k])
        for side, edge, flare in splits:
            # The apex of the fitted triangle is the common centreline node.
            node = flare.exterior.coords[0]
            if node == line.coords[0]:
                segment = sh.LineString(line.coords[:2])
                outside = edge.coords[0]
            else:
                segment = sh.LineString(line.coords[-2:])
                outside = edge.coords[-1]
            inner = sh.offset_curve(segment, -side * width / 2)
            arms[node].append((inner, outside, width))

    for node, pair in arms.items():
        if len(pair) != 2 or len(anchors[node]) != 1:
            continue
        anchor = anchors[node][0]
        # The directional allocation must agree with both branch widths.
        if any(
            abs(math.dist(anchor, outside) - width) > 0.001
            for _, outside, width in pair
        ):
            continue
        tip = pair[0][0] & pair[1][0]
        if isinstance(tip, sh.Point) and not tip.is_empty:
            yield sh.LineString([anchor, tip.coords[0]])


def deck_strokes(deck, axis, width):
    """Split an elevated paint axis at deck stations and interpolate surveyed heights."""
    if not 0 < width < deck.width or not 0 < axis.length < math.inf:
        raise ValueError("Invalid deck stroke")
    centre = sh.LineString(deck.points)
    if not centre.buffer((deck.width - width) / 2).covers(axis):
        raise ValueError("Stroke outside deck")
    samples = sh.points(deck.points)
    stations = sh.line_locate_point(centre, samples)
    cuts = sh.line_locate_point(axis, samples)
    vertices = sh.line_locate_point(axis, sh.points(axis.coords))
    distances = np.unique(np.r_[vertices, cuts])
    points = sh.line_interpolate_point(axis, distances)
    levels = np.interp(sh.line_locate_point(centre, points), stations, deck.heights)
    for k in range(len(points) - 1):
        if distances[k + 1] - distances[k] > 0.002:
            yield (
                *points[k].coords[0],
                levels[k],
                *points[k + 1].coords[0],
                levels[k + 1],
                width,
            )


def paired_strokes(axis, width, gap):
    """Offset two stroke centrelines by half the summed width and clear gap."""
    if not all(0 < value < math.inf for value in (width, gap, axis.length)):
        raise ValueError("Invalid paired stroke dimensions")
    return tuple(sh.offset_curve(axis, side * (width + gap) / 2) for side in (-1, 1))


def marker_row(axes, minimum, maximum):
    """Yield positions and unit tangents at uniform pitch across connected spans."""
    if not 0 < minimum <= maximum < math.inf:
        raise ValueError("Invalid marker pitch")
    for line in sh.get_parts(sh.line_merge(sh.MultiLineString(axes))):
        count = math.ceil(line.length / maximum)
        pitch = max(minimum, line.length / count)
        if (count - 1) * pitch >= line.length:
            count -= 1
        for i in range(count):
            station = line.length / 2 + (i - (count - 1) / 2) * pitch
            point, along, _ = frame(line, station)
            yield point, along


def edge_markers(line, offset, direction, pitch, bend_radius):
    """Yield travel-oriented nearside markers, halving pitch on tight bends."""
    if not all(0 < v < math.inf for v in (offset, pitch, bend_radius)):
        raise ValueError("Invalid edge marker dimensions")
    station = pitch / 2
    while station < line.length:
        point, along, left = frame(line, station, direction)
        yield point + left * offset, along
        a = max(0, station - pitch / 2)
        b = min(line.length, station + pitch / 2)
        turn = np.linalg.norm(frame(line, a)[1] - frame(line, b)[1])
        station += pitch / 2 if turn * bend_radius > b - a else pitch
