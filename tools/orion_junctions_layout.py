"""Junction assembly, sight triangles, approach paint and sign placement."""


from collections.abc import Iterable, Sequence
from dataclasses import dataclass, replace
from itertools import combinations
import numpy as np
import shapely as sh
from shapely.ops import substring
from orion_returns import tangent_corner
from orion_roadside import Approach, approaches, dashes
from orion_junctions import (
    Entry,
    Layout,
    _approach_stops,
    _junction_priority,
    _uncontrolled,
    _upstream,
)


def junctions(roads, blocked, audit):
    """Use exact connected nodes and stop each approach at the next junction."""
    network = approaches(r.line for r in roads)
    stops = _approach_stops(network, roads, blocked)
    for node, arms in network.items():
        if (
            len(arms) not in (3, 4)
            or node in blocked
            or any(roads[a.road].rank <= 0 for a in arms)
        ):
            continue
        if _uncontrolled(node, arms, roads, audit):
            continue
        pair = _junction_priority((node, arms), roads, network, stops, audit)
        if pair is None:
            continue
        i, j, minor, rank = pair

        def available(arm):
            distances = [(arm.station - s) * arm.direction for s in stops[arm.road]]
            return min([arm.length] + [d for d in distances if d > 0.001])

        through = tuple((arm, available(arm)) for arm in (arms[i], arms[j]))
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
            yield Entry(
                a, road.width, main, rank, len(arms) == 4, available(a), through
            )


def priority_returns(site, roads, radius, protected=None):
    """Fit left-hand turns on both sides of a two-way priority approach.

    Use the directed arms from the same priority decision as the markings.
    Each fit stops at the next junction, never extending a short survey line.
    Return the fitted corners and their tangent arcs.
    """
    if roads[site.arm.road].flow or any(roads[a.road].flow for a, _ in site.through):
        return []
    minor = _upstream(site.arm, min(site.limit, 3 * radius + site.width))
    patches = []
    for arm, available in site.through:
        width = roads[arm.road].width
        major = _upstream(arm, min(available, 3 * radius + width))
        # Substring interpolation can differ by a few ulps at a shared node.
        if major.geom_type != "LineString" or minor.geom_type != "LineString":
            continue
        if np.linalg.norm(np.subtract(major.coords[-1], minor.coords[-1])) > 0.001:
            continue
        major = sh.LineString([*major.coords[:-1], minor.coords[-1]])
        u = site.arm.at(min(3, site.limit / 2))[1]
        v = arm.at(min(3, available / 2))[1]
        if abs(u @ v) > 0.5:
            continue
        if u @ (v[::-1] * [1, -1]) > 0:
            incoming, outgoing, w, size = minor, major.reverse(), site.width, width
        else:
            incoming, outgoing, w, size = major, minor.reverse(), width, site.width
        patch = tangent_corner(
            (incoming, w), (outgoing, size), radius, protected, details=True
        )
        if patch is not None:
            patches.append(patch)
    return patches


def _row(main, lane, distance, profile, width):
    """Follow the through-road edge across the usable approach width."""
    parts = sh.get_parts(sh.line_merge(main.buffer(distance).boundary & lane))
    arcs = [part for part in parts if part.length >= max(profile.dash, width * 0.75)]
    # A lane crossing the edge at 18 degrees spans 1/sin(18°) lane
    # widths. Reject multiple intersections or a winding arc beyond that.
    if len(arcs) != 1 or arcs[0].length > width * 3.4:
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


def _triangle(site, profile, approach, station, footprints):
    """Place a hollow triangle only inside the available upstream lane."""
    side, incoming = approach
    lane, window, bars = footprints
    half = site.width / 2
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
    return triangle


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
    triangle = _triangle(site, profile, (side, incoming), station, (lane, window, bars))
    return Layout(site, side, lane, bars, triangle, station, rows is not original)


@dataclass(frozen=True)
class ApproachPaint:
    """Exit stroke width, warning dash dimensions in metres and maximum dash count."""

    edge_width: float
    warning: tuple
    count: int


def _divider(line, lateral, main, offset):
    """Clip the divider at the actual intersection with the forward row."""
    # Start at the actual intersection with the forward row. The incoming
    # row centroid is offset from this station on skew approaches.
    divider = sh.offset_curve(line, lateral)
    if divider.geom_type != "LineString" or divider.is_empty:
        return None
    start = divider.intersection(main.buffer(offset).boundary)
    if start.geom_type != "Point" or start.is_empty:
        return None
    axis = substring(divider, divider.project(start), 0)
    if axis.geom_type != "LineString":
        return None
    return axis


def _paint_divider(layout, axis, corridor, paint, clear):
    """Stop at the first conflicting or incomplete warning dash."""
    marks = []
    for mark in dashes(axis, *paint.warning):
        if (
            len(marks) >= paint.count
            or not corridor.covers(mark)
            or mark.intersects(layout.site.main)
            or mark.intersects(layout.paint)
            or not clear(mark)
        ):
            break
        marks.append(mark)
    return replace(layout, divider=sh.union_all(marks)) if marks else layout


def approach_marks(layout, profile, incoming, paint, clear):
    """Extend a fitted mouth into the outgoing lane and back along its divider."""
    site = layout.site
    edge_width = paint.edge_width
    if not 0 < incoming <= site.width or not 0 < edge_width < np.inf:
        raise ValueError("Invalid approach dimensions")
    if incoming == site.width or layout.cropped:
        return layout
    line = _upstream(site.arm, min(20, site.limit))
    half = site.width / 2
    corridor = line.buffer(half, cap_style="flat")
    outgoing = (corridor - layout.lane).buffer(-edge_width * 0.55)
    offset = profile.thickness / 2 + 0.05
    edge = _row(
        site.main,
        outgoing,
        offset,
        replace(profile, thickness=edge_width),
        site.width - incoming,
    )
    if (
        edge is not None
        and outgoing.buffer(edge_width * 0.55).covers(edge)
        and edge.disjoint(site.main)
        and clear(edge)
    ):
        layout = replace(layout, exit_row=edge)

    axis = _divider(line, layout.side * (incoming - half), site.main, offset)
    if axis is None:
        return layout
    return _paint_divider(layout, axis, corridor, paint, clear)


@dataclass(frozen=True)
class SignSearch:
    """Preferred verge offsets, upstream setbacks and optional refinement step in metres."""

    offsets: Sequence[float]
    setbacks: Iterable[float]
    refinement: float | None = None


def sign_position(layout, search, reserve, *, posts=None):
    """Try upstream verge locations in preference order, reserving only one."""
    site = layout.site

    offsets, setbacks, refinement = search.offsets, search.setbacks, search.refinement
    if refinement is not None:
        if not 0 < refinement < np.inf:
            raise ValueError("Invalid sign refinement")
        setbacks = tuple(setbacks)

    def candidates():
        yield from setbacks
        if refinement is not None:
            # A short gap between two exclusions can fall between samples.
            ordered = sorted(set(setbacks))
            for a, b in zip(ordered, ordered[1:]):
                for step in range(1, int(np.ceil((b - a) / refinement))):
                    yield a + step * refinement

    for d in candidates():
        station = layout.station + d
        if station > site.limit:
            continue
        p, along, left = site.arm.at(station)
        for offset in offsets:
            normal = left * layout.side
            kerb = p + normal * (site.width / 2)
            if posts is not None:
                spot = posts.reserve(kerb, normal, offset, reserve)
                if spot is not None:
                    return spot, -along
            else:
                spot = kerb + normal * offset
                if reserve(spot):
                    return spot, -along
    return None


def _valid_sign(layout, sign, node, asphalt):
    """Require the sign to face incoming traffic and remain clear of asphalt."""
    arm = layout.site.arm
    p, facing = sign
    _, along, left = arm.at(layout.station)
    return not (
        layout.triangle is None
        or not np.isclose(np.linalg.norm(facing), 1, atol=0.002)
        or along @ facing > -0.85
        or (p - node) @ left * layout.side <= 0
        or asphalt.intersects(sh.Point(p).buffer(0.45))
    )


def validate(layout, surfaces, sign, requested, audit):
    """Check the combined paint and sign after placement and before publication."""
    asphalt, finish = surfaces
    arm = layout.site.arm
    node = arm.at(0)[0]

    def fail(reason):
        audit.record("error", "junction.geometry", node, reason)
        raise ValueError(reason)

    core = layout.paint.buffer(-0.003)
    incoming = replace(layout, exit_row=None, divider=None).paint.buffer(-0.003)
    if (
        core.is_empty
        or not layout.lane.covers(incoming)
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
        if not _valid_sign(layout, sign, node, asphalt):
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
