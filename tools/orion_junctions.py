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


def _upstream(arm, distance):
    """Extract a line directed towards the shared node."""
    return substring(
        arm.line, arm.station - arm.direction * min(distance, arm.length), arm.station
    )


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
        pair = _priority(arms, roads)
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


def fit(site, profile, side, incoming):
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
    bars = sh.union_all(rows)
    if bars.is_empty or bars.intersects(site.main) or not lane.covers(bars):
        return None
    station = line.length - line.project(rows[0].centroid)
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
            and not symbol.intersects(site.main)
            and not symbol.intersects(bars)
        ):
            triangle = symbol - symbol.buffer(-profile.stroke)
    return Layout(site, side, lane, bars, triangle, station)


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
