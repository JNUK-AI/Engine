"""Priority inference and metric control geometry at ordinary road junctions."""

from collections.abc import Iterable, Sequence
from dataclasses import dataclass, replace
from itertools import combinations
import numpy as np
import shapely as sh
from shapely.ops import substring
from orion_returns import tangent_corner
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
    driveway: bool = False
    markings: bool = True
    access_only: bool = False


@dataclass(frozen=True)
class Entry:
    """Incoming minor arm and local priority carriageway in metres."""

    arm: Approach
    width: float
    main: sh.Geometry
    rank: int
    cross: bool
    limit: float
    through: tuple = ()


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
    exit_row: sh.Geometry | None = None
    divider: sh.Geometry | None = None

    @property
    def paint(self):
        paint = self.rows
        for part in (self.triangle, self.exit_row, self.divider):
            if part is not None:
                paint = paint | part
        return paint


def _separate_minor(arms, roads, vectors, pair, skew):
    """Check angular separation and competing inbound movements."""
    i, j, minor = pair
    # At a bend a side road can point directly away from one arm.
    # Check separation from each physical arm, not its projected extension.
    dots = [vectors[k] @ vectors[m] for k in minor for m in (i, j)]
    if (skew and max(dots) > 0.95) or (not skew and max(map(abs, dots)) > 0.79):
        return False
    if len(minor) == 2:
        separation = vectors[minor[0]] @ vectors[minor[1]]
        directions = {roads[arms[k].road].flow * arms[k].direction for k in minor}
        # An inlet and outlet do not compete for incoming priority.
        if separation > (-0.4 if skew else -0.60) and not (
            skew and directions == {-1, 1} and separation < 0.5
        ):
            return False
    return True


def _traversable(a, b, first, second):
    """Require at least one legal movement across the proposed main road."""
    return not (
        first.flow
        and second.flow
        and first.flow * a.direction == second.flow * b.direction
    )


def _priority_rank(arms, roads, pair, skew):
    """Resolve route, rank and tie evidence for a traversable priority pair."""
    i, j, minor = pair
    a, b = arms[i], arms[j]
    first, second = roads[a.road], roads[b.road]
    if not _traversable(a, b, first, second):
        return None
    rank = min(first.rank, second.rank)
    other = max(roads[arms[k].road].rank for k in minor)
    if rank < other:
        return None
    continuous = a.road == b.road or bool(first.route and first.route == second.route)
    if rank != other:
        return rank
    if skew and not (len(minor) == 2 and continuous):
        return None
    if (len(minor) == 2 or first.rank != second.rank) and not continuous:
        return None
    return rank


def _priority(arms, roads, *, skew=False):
    """Find an opposed pair with a unique class or route advantage."""
    vectors = [a.at(min(3, a.length / 2))[1] for a in arms]
    candidates = []
    for i, j in combinations(range(len(arms)), 2):
        if vectors[i] @ vectors[j] > (-0.70 if skew else -0.78):
            continue
        minor = [k for k in range(len(arms)) if k not in (i, j)]
        if not _separate_minor(arms, roads, vectors, (i, j, minor), skew):
            continue
        rank = _priority_rank(arms, roads, (i, j, minor), skew)
        if rank is None:
            continue
        candidates.append((i, j, minor, rank))
    return candidates[0] if len(candidates) == 1 else None


def _outside_bend(same, named, branch, alignment, angles):
    """Require distinct named routes at an outside bend."""
    # At an outside bend, a single named way and a distinctly named
    # branch can agree even when none of the three pairs is straight.
    return (
        same
        and named
        and branch.route
        and alignment < -0.17
        and min(angles) > -0.78
        and max(angles) < 0
    )


def _comparable_roads(routes, continuity, alignment, angles):
    """Allow a lower-ranked continuation only within a declared class group."""
    first, second, branch = routes
    same, named = continuity
    return (
        first.group
        and first.group == second.group == branch.group
        and min(first.width, second.width) >= branch.width
        and (
            alignment < -0.75
            or (same and named and alignment < -0.70 and first.width > branch.width)
        )
        and max(map(abs, angles)) < 0.79
    )


def _bend_supported(routes, continuity, alignment, angles):
    """Resolve competing bends from rank, route continuity and angle evidence."""
    first, second, branch = routes
    same, named = continuity
    rank = min(first.rank, second.rank)
    if rank < branch.rank:
        return _comparable_roads(routes, continuity, alignment, angles)
    if rank > branch.rank and alignment < -0.78:
        # A skew merge still needs enough divergence to fit separate lanes.
        return max(map(abs, angles)) <= 0.87
    if not _outside_bend(same, named, branch, alignment, angles):
        # At least 120 degrees across the bend, with a distinct side
        # street. Reject a substantially straighter competing pair.
        skew = 0.60 if same and named else 0.45
        if alignment > -0.5 or max(angles) > skew or min(angles) < alignment - 0.15:
            return False
        if not named and alignment >= min(angles) - 0.02:
            return False
    return True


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
        if not _traversable(a, b, first, second):
            continue
        rank = min(first.rank, second.rank)
        alignment = vectors[i] @ vectors[j]
        angles = [vectors[k] @ vectors[m] for m in (i, j)]
        if not _bend_supported(
            (first, second, branch), (same, named), alignment, angles
        ):
            continue
        candidates.append((i, j, [k], rank))
    return candidates[0] if len(candidates) == 1 else None


def _upstream(arm, distance):
    """Extract a line directed towards the shared node."""
    return substring(
        arm.line, arm.station - arm.direction * min(distance, arm.length), arm.station
    )


def _access_tail(end, road, network, roads):
    """Trace service links to rule out any return to the public network."""
    seen = set()
    pending = [end]
    while pending:
        node = pending.pop()
        for arm in network[node]:
            if arm.road in seen or (node == end and arm.road == road):
                continue
            if not roads[arm.road].access_only:
                return False
            seen.add(arm.road)
            pending.extend(arm.line.coords)
    return bool(seen)


def _terminal_stubs(arms, roads, network, stops):
    """Collect short terminal approaches without a competing control."""
    stubs = []
    for a in arms:
        if a.length > 4 * roads[a.road].width:
            continue
        end = a.line.coords[0 if a.direction == 1 else -1]
        terminal = len(network[end]) == 1 or (
            len(network[end]) == 2 and _access_tail(end, a.road, network, roads)
        )
        if terminal and not any(
            (a.station - s) * a.direction > 0.001 for s in stops[a.road]
        ):
            stubs.append(a)
    return stubs


def _turning_head(arms, roads, network, stops):
    """Two short terminal spurs on a two-way street provide turning space."""
    if len(arms) != 3 or any(roads[a.road].flow for a in arms):
        return False
    if len({roads[a.road].rank for a in arms}) != 1:
        return False
    stubs = _terminal_stubs(arms, roads, network, stops)
    if len(stubs) != 2:
        return False
    left, right = stubs
    name = roads[left.road].route
    return (
        name == roads[right.road].route
        and (not name or all(roads[a.road].route == name for a in arms))
        and left.at(left.length / 2)[1] @ right.at(right.length / 2)[1] < 0
    )


def _common_through(line, road, network, roads):
    """Require both fork mouths to rejoin the same public through road."""
    through = []
    for p in (line.coords[0], line.coords[-1]):
        others = [m for m in network[p] if m.road != road]
        if len(others) == 2 and others[0].road == others[1].road:
            through.append(others[0].road)
    if len(through) == 2 and through[0] == through[1] and roads[through[0]].rank > 0:
        return True
    return False


def _interrupted(arm, stops):
    """A loop or another interior control rules out a simple fork."""
    line = arm.line
    return line.is_ring or any(
        0.001 < s < line.length - 0.001 and abs(s - arm.station) > 0.001
        for s in stops[arm.road]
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
        if _interrupted(a, stops):
            continue
        if _common_through(line, a.road, network, roads):
            return True
    return False


def _opposite_arm(arm, main, roads, network, stops):
    """Find the opposite through road at the end of a complete short link."""
    link = roads[arm.road]
    if (
        link.line.is_ring
        or arm.length > 12 * link.width
        or arm.length < link.line.length - 0.001
    ):
        return None
    if any(0.001 < s < arm.length - 0.001 for s in stops[arm.road]):
        return None
    end = arm.line.coords[0 if arm.direction == 1 else -1]
    others = [m for m in network[end] if m.road != arm.road]
    if len(others) != 2 or others[0].road != others[1].road or others[0].road == main:
        return None
    other = others[0].road
    if roads[other].rank < link.rank:
        return None

    return others[0]


def _corner_link(arms, roads, network, stops):
    """Recognise a short diagonal connecting two roads that meet nearby."""
    if len(arms) != 3:
        return None
    for k, arm in enumerate(arms):
        i, j = (k + 1) % 3, (k + 2) % 3
        main = arms[i].road
        if (
            main != arms[j].road
            or main == arm.road
            or roads[main].rank < roads[arm.road].rank
        ):
            continue
        opposite = _opposite_arm(arm, main, roads, network, stops)
        if opposite is None:
            continue

        # Both through roads must reach the same graph vertex within
        # one link length. Geometric crossings alone are insufficient.
        def nearby(a):
            return {
                p
                for p in a.line.coords
                if len(network[p]) >= 3
                and abs(a.station - a.line.project(sh.Point(p))) <= arm.length
            }

        if not nearby(arms[i]) & nearby(opposite):
            continue
        direction = arm.at(min(3, arm.length / 2))[1]
        vectors = [a.at(min(3, a.length / 2))[1] for a in (arms[i], arms[j])]
        if (
            vectors[0] @ vectors[1] < -0.78
            and max(v @ direction for v in vectors) < 0.95
        ):
            return i, j, [k], roads[main].rank
    return None


def _approach_stops(network, roads, blocked):
    """Index approach limits at protected nodes and competing junctions."""
    stops = {}
    for node, arms in network.items():
        if len(arms) >= 3 or node in blocked:
            # A private drive ending on an uninterrupted public way does
            # not end its approach. Keep every protected station a hard stop.
            drives = [a for a in arms if roads[a.road].driveway]
            public = [a for a in arms if roads[a.road].rank > 0]
            if (
                node not in blocked
                and len(arms) == 3
                and len(drives) == 1
                and len(public) == 2
                and public[0].road == public[1].road
            ):
                continue
            for a in arms:
                stops.setdefault(a.road, set()).add(a.station)
    return stops


def _uncontrolled(node, arms, roads, audit):
    """Identify continuation, divergence and explicit marking exclusions."""
    # A two-way route splitting into its inbound and outbound
    # carriageways is a continuation, not a priority junction.
    routes = {roads[a.road].route for a in arms}
    flows = {roads[a.road].flow * a.direction for a in arms}
    if len(arms) == 3 and len(routes) == 1 and "" not in routes and flows == {-1, 0, 1}:
        return True
    if sum(roads[a.road].flow * a.direction != -1 for a in arms) == 1 and all(
        roads[a.road].flow for a in arms
    ):
        audit.record(
            "confirmed",
            "junction.diverge",
            node,
            "Single incoming one-way arm splits without competing traffic.",
        )
        return True
    if not any(
        roads[a.road].markings and roads[a.road].flow != -a.direction for a in arms
    ):
        audit.record(
            "confirmed",
            "junction.unmarked",
            node,
            "All incoming arms explicitly exclude inferred markings.",
        )
        return True
    return False


def _junction_priority(junction, roads, network, stops, audit):
    """Reject non-competing heads, then assess ordinary, bending and skew priority."""
    node, arms = junction
    if _turning_head(arms, roads, network, stops):
        audit.record(
            "confirmed",
            "junction.turning_head",
            node,
            "Kept paired short dead ends clear for turning.",
        )
        return None
    if _split_mouth(arms, roads, network, stops):
        audit.record(
            "confirmed",
            "junction.fork",
            node,
            "Kept the internal fork clear between two mouths on one through road.",
        )
        return None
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
        pair = _priority(arms, roads, skew=True) or _corner_link(
            arms, roads, network, stops
        )
        if pair:
            audit.record(
                "confirmed",
                "junction.skew",
                node,
                "Inferred skew intersection from opposing approaches and unique priority.",
            )
    if pair is None:
        audit.record(
            "review",
            "junction.priority",
            node,
            "Verify route priority or non-standard junction geometry",
        )
        return None
    return pair

from orion_junctions_layout import (
    junctions,
    priority_returns,
    _row,
    _window_rows,
    _triangle,
    fit,
    ApproachPaint,
    _divider,
    _paint_divider,
    approach_marks,
    SignSearch,
    sign_position,
    _valid_sign,
    validate,
)
