"""Priority inference and metric control geometry at ordinary road junctions."""

from dataclasses import dataclass
from itertools import combinations
import numpy as np
import shapely as sh
from shapely.ops import substring
from orion_roadside import Approach, approaches, dashes


@dataclass(frozen=True)
class Road:
    """Rank zero excludes a way. Flow is zero for two-way, ±1 in source order."""

    line: sh.LineString
    width: float
    rank: int
    flow: int = 0
    route: str = ""
    # Only explicitly comparable classes can defer to a wider local route.
    group: str = ""


@dataclass(frozen=True)
class Entry:
    """Incoming minor arm and local priority carriageway in metres."""

    arm: Approach
    width: float
    main: sh.Geometry
    rank: int
    cross: bool
    limit: float


@dataclass(frozen=True)
class Profile:
    """Project paint dimensions in metres, with row spacing centre to centre."""

    dash: float
    gap: float
    thickness: float
    spacing: float
    setback: float
    length: float
    base: float
    stroke: float

    def __post_init__(self):
        if (
            not all(0 < v < np.inf for v in vars(self).values())
            or self.spacing <= self.thickness
            or self.stroke * 2 >= self.base
        ):
            raise ValueError("Invalid junction marking profile")


@dataclass(frozen=True)
class Layout:
    """Fitted rows and optional approach symbol, with roadside placement frame."""

    site: Entry
    side: int
    lane: sh.Geometry
    rows: sh.Geometry
    triangle: sh.Geometry | None
    station: float
    cropped: bool = False

    @property
    def paint(self):
        return self.rows if self.triangle is None else self.rows | self.triangle


def _priority(arms, roads):
    """Find an opposed pair with a unique class or route advantage."""
    vectors = [a.at(min(3, a.length / 2))[1] for a in arms]
    candidates = []
    for i, j in combinations(range(len(arms)), 2):
        if vectors[i] @ vectors[j] > -0.78:
            continue
        minor = [k for k in range(len(arms)) if k not in (i, j)]
        if any(abs(vectors[k] @ vectors[m]) > 0.79 for k in minor for m in (i, j)):
            continue
        if len(minor) == 2 and vectors[minor[0]] @ vectors[minor[1]] > -0.60:
            continue
        a, b = arms[i], arms[j]
        first, second = roads[a.road], roads[b.road]
        # There must be a legal traversal across the priority pair.
        if (
            first.flow
            and second.flow
            and first.flow * a.direction == second.flow * b.direction
        ):
            continue
        rank = min(first.rank, second.rank)
        other = max(roads[arms[k].road].rank for k in minor)
        if rank < other:
            continue
        continuous = a.road == b.road or bool(
            first.route and first.route == second.route
        )
        if (
            rank == other
            and (len(minor) == 2 or first.rank != second.rank)
            and not continuous
        ):
            continue
        candidates.append((i, j, minor, rank))
    return candidates[0] if len(candidates) == 1 else None


def _continuation(arms, roads):
    """Resolve a skew or bending T only with independent route continuity."""
    if len(arms) != 3:
        return None
    vectors = [a.at(min(3, a.length / 2))[1] for a in arms]
    candidates = []
    for k in range(3):
        i, j = (k + 1) % 3, (k + 2) % 3
        a, b = arms[i], arms[j]
        first, second, branch = (roads[arms[m].road] for m in (i, j, k))
        same = a.road == b.road
        named = (
            first.route and first.route == second.route and first.route != branch.route
        )
        if not (same or named):
            continue
        if (
            first.flow
            and second.flow
            and first.flow * a.direction == second.flow * b.direction
        ):
            continue
        rank = min(first.rank, second.rank)
        alignment = vectors[i] @ vectors[j]
        angles = [vectors[k] @ vectors[m] for m in (i, j)]
        # At an outside bend, a single named way and a distinctly named
        # branch can agree even when none of the three pairs is straight.
        outside = (
            same
            and named
            and branch.route
            and alignment < -0.25
            and min(angles) > -0.78
            and max(angles) < 0
        )
        # A lower class may continue through a local T only when
        # the profile explicitly treats the classes as comparable.
        if rank < branch.rank:
            if not (
                first.group
                and first.group == second.group == branch.group
                and min(first.width, second.width) >= branch.width
                and alignment < -0.75
                and max(map(abs, angles)) < 0.79
            ):
                continue
        elif rank > branch.rank and alignment < -0.78:
            # A skew merge still needs enough divergence to fit separate lanes.
            if max(map(abs, angles)) > 0.87:
                continue
        elif not outside:
            # At least 120 degrees across the bend, with a distinct side
            # street. Reject a substantially straighter competing pair.
            skew = 0.60 if same and named else 0.45
            if alignment > -0.5 or max(angles) > skew or min(angles) < alignment - 0.15:
                continue
            if not named and alignment >= min(angles) - 0.02:
                continue
        candidates.append((i, j, [k], rank))
    return candidates[0] if len(candidates) == 1 else None


def _upstream(arm, distance):
    """Extract a line directed towards the shared node."""
    return substring(
        arm.line, arm.station - arm.direction * min(distance, arm.length), arm.station
    )


def _turning_head(arms, roads, network, stops):
    """Two short terminal spurs on a two-way street provide turning space."""
    if len(arms) != 3 or any(roads[a.road].flow for a in arms):
        return False
    if len({roads[a.road].rank for a in arms}) != 1:
        return False
    stubs = []
    for a in arms:
        if a.length > 4 * roads[a.road].width:
            continue
        end = a.line.coords[0 if a.direction == 1 else -1]
        if len(network[end]) == 1 and not any(
            (a.station - s) * a.direction > 0.001 for s in stops[a.road]
        ):
            stubs.append(a)
    if len(stubs) != 2:
        return False
    left, right = stubs
    name = roads[left.road].route
    return (
        name == roads[right.road].route
        and (not name or all(roads[a.road].route == name for a in arms))
        and left.at(left.length / 2)[1] @ right.at(right.length / 2)[1] < 0
    )


def _split_mouth(arms, roads, network, stops):
    """A short fork rejoining the same through way yields at its two mouths."""
    if len(arms) != 3 or len({roads[a.road].route for a in arms}) != 1:
        return False
    if not roads[arms[0].road].route or any(roads[a.road].flow for a in arms):
        return False
    for a, b in combinations(arms, 2):
        if a.road != b.road or max(a.length, b.length) > 5 * roads[a.road].width:
            continue
        if a.at(a.length / 2)[1] @ b.at(b.length / 2)[1] <= 0:
            continue
        line = a.line
        if line.is_ring or any(
            0.001 < s < line.length - 0.001 and abs(s - a.station) > 0.001
            for s in stops[a.road]
        ):
            continue
        through = []
        for p in (line.coords[0], line.coords[-1]):
            others = [m for m in network[p] if m.road != a.road]
            if len(others) == 2 and others[0].road == others[1].road:
                through.append(others[0].road)
        if (
            len(through) == 2
            and through[0] == through[1]
            and roads[through[0]].rank > 0
        ):
            return True
    return False


def junctions(roads, blocked, audit):
    """Use exact connected nodes and stop each approach at the next junction."""
    network = approaches(r.line for r in roads)
    stops = {}
    for node, arms in network.items():
        if len(arms) >= 3 or node in blocked:
            for a in arms:
                stops.setdefault(a.road, set()).add(a.station)
    for node, arms in network.items():
        if (
            len(arms) not in (3, 4)
            or node in blocked
            or any(roads[a.road].rank <= 0 for a in arms)
        ):
            continue
        # A two-way route splitting into its inbound and outbound
        # carriageways is a continuation, not a priority junction.
        routes = {roads[a.road].route for a in arms}
        flows = {roads[a.road].flow * a.direction for a in arms}
        if (
            len(arms) == 3
            and len(routes) == 1
            and "" not in routes
            and flows == {-1, 0, 1}
        ):
            continue
        if _turning_head(arms, roads, network, stops):
            audit.record(
                "confirmed",
                "junction.turning_head",
                node,
                "Kept paired short dead ends clear for turning.",
            )
            continue
        if _split_mouth(arms, roads, network, stops):
            audit.record(
                "confirmed",
                "junction.fork",
                node,
                "Kept the internal fork clear between two mouths on one through road.",
            )
            continue
        pair = _priority(arms, roads)
        if pair is None:
            pair = _continuation(arms, roads)
            if pair:
                audit.record(
                    "confirmed",
                    "junction.continuity",
                    node,
                    "Inferred through route from continuity and arm alignment.",
                    minor_road=arms[pair[2][0]].road,
                )
        if pair is None:
            audit.record(
                "review",
                "junction.priority",
                node,
                "Verify route priority or non-standard junction geometry",
            )
            continue
        i, j, minor, rank = pair
        main = sh.union_all(
            [
                _upstream(a, 20).buffer(roads[a.road].width / 2)
                for a in (arms[i], arms[j])
            ]
        )
        for k in minor:
            a = arms[k]
            road = roads[a.road]
            if road.flow == -a.direction:
                continue
            distances = [(a.station - s) * a.direction for s in stops[a.road]]
            limit = min([a.length] + [d for d in distances if d > 0.001])
            yield Entry(a, road.width, main, rank, len(arms) == 4, limit)


def _row(main, lane, distance, profile, width):
    """Follow the through-road edge across the usable approach width."""
    parts = sh.get_parts(sh.line_merge(main.buffer(distance).boundary & lane))
    arcs = [part for part in parts if part.length >= max(profile.dash, width * 0.75)]
    if len(arcs) != 1 or arcs[0].length > width * 1.8:
        return None
    arc = arcs[0]
    count = int((arc.length + profile.gap) / (profile.dash + profile.gap))
    inset = max(0, (arc.length - count * profile.dash - (count - 1) * profile.gap) / 2)
    return sh.union_all(
        list(dashes(arc, profile.dash, profile.gap, profile.thickness, inset))
    )


def _window_rows(rows, window, spacing):
    """At a survey edge keep matching runs of whole dashes on both rows."""
    if window is None or all(window.covers(row) for row in rows):
        return rows
    trimmed = []
    for row in rows:
        marks = sh.get_parts(row)
        kept = [m for m in marks if window.covers(m)]
        if len(kept) < 2 or len(kept) * 3 < len(marks) * 2:
            return None
        trimmed.append(sh.union_all(kept))
    if len(sh.get_parts(trimmed[0])) != len(sh.get_parts(trimmed[1])):
        return None
    # Reject opposite ends clipped from different rows.
    if trimmed[0].centroid.distance(trimmed[1].centroid) > spacing * 1.5:
        return None
    return trimmed


def fit(site, profile, side, incoming, *, window=None):
    """Fit both rows and, when clear, a hollow triangle pointing upstream."""
    if side not in (-1, 1) or not 0 < incoming <= site.width:
        raise ValueError("Invalid incoming width or side")
    line = _upstream(site.arm, min(20, site.limit))
    half = site.width / 2
    lane = line.buffer(half, cap_style="flat")
    if incoming < site.width:
        divider = sh.offset_curve(line, side * (incoming - half))
        lane = lane & divider.buffer(-side * incoming, single_sided=True)
    safe = lane.buffer(-profile.thickness * 0.55)
    rows = []
    for shift in (0, profile.spacing):
        row = _row(
            site.main, safe, profile.thickness / 2 + 0.05 + shift, profile, incoming
        )
        if row is None:
            return None
        rows.append(row)
    station = line.length - line.project(rows[0].centroid)
    original = rows
    rows = _window_rows(rows, window, profile.spacing)
    if rows is None:
        return None
    bars = sh.union_all(rows)
    if bars.is_empty or bars.intersects(site.main) or not lane.covers(bars):
        return None
    triangle = None
    start = station + profile.setback
    if start + profile.length <= site.limit:
        p, along, left = site.arm.at(start)
        centre = p + left * side * (half - incoming / 2)
        span = left * profile.base / 2
        symbol = sh.Polygon(
            [centre - span, centre + span, centre - along * profile.length]
        )
        if (
            lane.covers(symbol)
            and (window is None or window.covers(symbol))
            and not symbol.intersects(site.main)
            and not symbol.intersects(bars)
        ):
            triangle = symbol - symbol.buffer(-profile.stroke)
    return Layout(site, side, lane, bars, triangle, station, rows is not original)


def sign_position(layout, offsets, setbacks, reserve):
    """Try upstream verge locations in preference order, reserving only one."""
    site = layout.site
    for d in setbacks:
        station = layout.station + d
        if station > site.limit:
            continue
        p, along, left = site.arm.at(station)
        for offset in offsets:
            spot = p + left * layout.side * (site.width / 2 + offset)
            if reserve(spot):
                return spot, -along
    return None


def validate(layout, asphalt, finish, sign, requested, audit):
    """Check the combined paint and sign after placement and before publication."""
    arm = layout.site.arm
    node = arm.at(0)[0]

    def fail(reason):
        audit.record("error", "junction.geometry", node, reason)
        raise ValueError(reason)

    core = layout.paint.buffer(-0.003)
    if (
        core.is_empty
        or not layout.lane.covers(core)
        or core.intersects(layout.site.main)
        or not asphalt.covers(core)
        or not finish.covers(core)
    ):
        fail("Keep complete give-way paint within the minor approach")
    if layout.cropped:
        audit.record(
            "repaired",
            "junction.entry",
            node,
            "Kept matching whole dashes inside the survey boundary.",
        )
    if sign is not None:
        p, facing = sign
        _, along, left = arm.at(layout.station)
        if (
            layout.triangle is None
            or not np.isclose(np.linalg.norm(facing), 1, atol=0.002)
            or along @ facing > -0.85
            or (p - node) @ left * layout.side <= 0
            or asphalt.intersects(sh.Point(p).buffer(0.45))
        ):
            fail("Check give-way sign orientation, clearance and supporting triangle")
    elif requested:
        audit.record(
            "review",
            "junction.sign",
            node,
            "Check space for approach triangle and upright sign",
        )
        return False
    return True
