"""Separate measured deck profiles, connected approaches and lower roads."""

from dataclasses import dataclass, field
from typing import Optional

import numpy as np
import shapely as sh
from shapely.ops import substring

from orion_geography import elevation, terrain_vertices, edge_points, road_slopes



@dataclass
class Deck:
    """Ordered local XZ stations and surface elevations in metres."""

    points: np.ndarray
    heights: np.ndarray
    width: float
    source: str
    road_lift: Optional[float] = None
    open_sides: dict = field(default_factory=dict)
    landings: set = field(default_factory=set)


@dataclass(frozen=True)
class BridgeSurvey:
    """Aligned bare-earth and surface grids in metres plus nearby decks."""

    ground: np.ndarray
    surface: np.ndarray
    companions: tuple | list = ()


@dataclass(frozen=True)
class _Trace:
    """Borrow station positions, writable heights and segment lengths in metres."""

    points: np.ndarray
    heights: np.ndarray
    lengths: np.ndarray


def _fit_lower(trace, context, tied, ids, predicted):
    """Accept a lower continuous trace only where measurements support the drop."""
    points, heights, lengths = trace.points, trace.heights, trace.lengths
    line, width, surface, limit = context
    x, z = points.astype(int).T
    trial = heights.copy()
    raised = 0
    for i, goal in zip(ids, predicted):
        p = points[i]
        j, k = np.mgrid[max(z[i] - 2, 0) : z[i] + 3, max(x[i] - 2, 0) : x[i] + 3]
        ok = (
            (j < len(surface))
            & (k < surface.shape[1])
            & (np.hypot(k + 0.5 - p[0], j + 0.5 - p[1]) <= 1.5)
        )
        j, k = j[ok], k[ok]
        vals = surface[j, k][
            sh.distance(line, sh.points(k + 0.5, j + 0.5)) <= width / 2
        ]
        close = vals[abs(vals - goal) <= 0.20]
        if not len(close):
            return False
        value = float(np.median(close))
        drop = heights[i] - value
        if drop < -0.20 or drop > 1.6 or (tied[i] and abs(drop) > 0.15):
            return False
        if not tied[i]:
            trial[i] = value
            raised += drop > 0.55
    changed = np.diff(heights) != np.diff(trial)
    if (
        raised < 2
        or (abs(np.diff(trial)[changed]) > lengths[changed] * min(limit, 0.15)).any()
    ):
        return False
    heights[:] = trial
    return True


def lower_deck_trace(line, width, survey, trace, limit):
    """Reject a raised rail only with a continuous measured path below it."""
    points, heights, lengths = trace.points, trace.heights, trace.lengths
    ground, surface = survey.ground, survey.surface
    if width > 3 or not (abs(np.diff(heights)) > lengths * limit).any():
        return
    x, z = points.astype(int).T
    tied = abs(ground[z, x] - surface[z, x]) <= 0.15

    context = line, width, surface, limit

    distance = np.r_[0, np.cumsum(lengths)]
    if tied[0] and tied[-1] and line.length <= 18:
        _fit_lower(
            trace,
            context,
            tied,
            range(1, len(points) - 1),
            np.interp(distance[1:-1], [0, line.length], heights[[0, -1]]),
        )
        return
    for step in (1, -1):
        ids = np.arange(len(points))[::step]
        h = heights[ids]
        for n in range(2, min(6, len(ids) - 2)):
            if h[n - 1] - h[n] < 0.55 or np.ptp(h[n : n + 3]) > 0.25:
                continue
            if _fit_lower(
                trace,
                context,
                tied,
                ids[: n + 1],
                np.full(n + 1, np.median(h[n : n + 3])),
            ):
                break


def _sample_deck(line, width, ground, surface, limit):
    """Validate the span and sample surface returns at regular intervals."""

    if (
        not np.isfinite([width, line.length, limit]).all()
        or width <= 0
        or line.length < 1
        or limit <= 0
        or ground.shape != surface.shape
    ):
        raise ValueError("Invalid span or survey")
    count = max(4, int(line.length / 2))
    points = sh.get_coordinates(
        sh.line_interpolate_point(line, np.linspace(0, line.length, count + 1))
    )
    lengths = np.linalg.norm(np.diff(points, axis=0), axis=1)
    if (
        (points < 0).any()
        or (points >= ground.shape[::-1]).any()
        or (lengths < 0.01).any()
    ):
        raise ValueError("Deck outside survey or collapsed segment")
    x, z = points.astype(int).T
    raw = surface[z, x]
    if not np.isfinite([raw, ground[z, x]]).all():
        raise ValueError("Missing bridge elevation")

    return points, lengths, raw


def _tie_end(end, lengths, terrain, limit):
    """Interpolate an approach only across a supported shallow slope."""
    count = len(lengths)
    # Tree returns can contaminate a short tail. Require the continuation
    # of two interior stations to independently predict the ground tie.
    distance = np.r_[0, np.cumsum(lengths)]
    for j in range(1, min(4, count - 1)):
        slope = (end[j + 1] - end[j]) / (distance[j + 1] - distance[j])
        if (
            abs(end[j] - end[j - 1]) > limit * (distance[j] - distance[j - 1])
            and abs(slope) < 0.15
            and abs(end[j] - distance[j] * slope - terrain) < 0.35
            and abs(terrain - end[j]) <= limit * distance[j]
        ):
            end[:j] = np.interp(distance[:j], [0, distance[j]], [terrain, end[j]])
            break


def _anchor_ends(trace, ground, raw, limit):
    """Prefer reliable ground ties at the two ends."""
    points, h, lengths = trace.points, trace.heights, trace.lengths
    x, z = points.astype(int).T
    for i, step in [(0, 1), (-1, -1)]:
        terrain = ground[z[i], x[i]]
        # Retain a measured step when both surveys agree, even when the
        # centre of a short pedestrian span is higher than either landing.
        if abs(terrain - raw[i]) <= 0.15:
            h[i] = terrain
            continue
        # A marginal tie is useful only if it agrees with the next station.
        if (
            abs(terrain - h[i]) <= 0.20
            and abs(terrain - h[i + step]) <= limit * lengths[i]
        ):
            h[i] = terrain
        elif (
            abs(raw[i] - h[i]) <= 0.15
            or abs(raw[i] - 2 * raw[i + step] + raw[i + 2 * step]) < 0.08
        ):
            h[i] = raw[i]
        _tie_end(h[::step], lengths[::step], terrain, limit)


def _smooth_kinks(h, lengths, limit):
    """Interpolate isolated reversals between compatible neighbours."""
    count = len(lengths)
    # Only bridge short reversals between compatible shoulders. Leave
    # sustained steep runs for review, including stairs and ramps.
    for i in range(1, count):
        left, right = np.diff(h[i - 1 : i + 2]) / lengths[i - 1 : i + 1]
        if left * right < 0 and max(abs(left), abs(right)) > limit:
            run = lengths[i - 1] + lengths[i]
            if abs(h[i + 1] - h[i - 1]) <= limit * run:
                h[i] = h[i - 1] + (h[i + 1] - h[i - 1]) * lengths[i - 1] / run


def fit_deck(alignment, survey, source, audit, limit):
    """Sample the deck every two metres and reject unsupported terrain ties."""
    line, width = alignment
    ground, surface = survey.ground, survey.surface
    points, lengths, raw = _sample_deck(line, width, ground, surface, limit)
    count = len(lengths)

    h = np.array(
        [np.median(raw[max(0, i - 2) : i + 3]) for i in range(len(raw))], float
    )
    # Truncated four-sample windows put the median half a station
    # inwards. Use a centred window on locally linear end runs.
    for i in (1, count - 1):
        if abs(raw[i - 1] - 2 * raw[i] + raw[i + 1]) < 0.08:
            h[i] = np.median(raw[i - 1 : i + 2])
    filtered = h.copy()
    trace = _Trace(points, h, lengths)
    _anchor_ends(trace, ground, raw, limit)
    _smooth_kinks(h, lengths, limit)
    before_rail = abs(np.diff(h)) / lengths
    lower_deck_trace(line, width, survey, trace, limit)
    points, h = points.round(3), h.round(3)
    grades = abs(np.diff(h)) / np.linalg.norm(np.diff(points, axis=0), axis=1)
    initial = np.maximum(abs(np.diff(filtered)) / lengths, before_rail)
    for i in np.flatnonzero((initial > limit + 1e-9) & (grades <= limit + 1e-9)):
        audit.record(
            "repaired",
            "bridge.steep",
            points[i],
            "Reconstructed deck from nearby surface returns and adjacent stations.",
            source=source,
            before=float(initial[i]),
            after=float(grades[i]),
        )
    for i in np.flatnonzero(grades > limit + 1e-9):
        audit.record(
            "review",
            "bridge.steep",
            points[i],
            "Check deck returns, ramp or stairs.",
            source=source,
            after=float(grades[i]),
        )
    audit.metrics["deck_segments"] = audit.metrics.get("deck_segments", 0) + count
    return Deck(points, h, width, source)


def clear_landing(points, heights, width, ground):
    """Clear every terrain triangle under an extension without changing the original span."""
    lift = np.zeros_like(heights)
    for k, (a, b) in enumerate(zip(points, points[1:])):
        axis = b - a
        side = axis[::-1] * [1, -1] * width / (2 * np.linalg.norm(axis))
        footprint = sh.Polygon([a - side, a + side, b + side, b - side])
        # Height difference is affine within each clipped triangle.
        for p in terrain_vertices(footprint):
            t = np.clip((p - a) @ axis / (axis @ axis), 0, 1)
            level = heights[k] + t * (heights[k + 1] - heights[k])
            deficit = elevation(ground, p) + 0.006 - level
            if deficit > 0:
                lift[k : k + 2] = np.maximum(lift[k : k + 2], deficit)
    lift = np.ceil(lift * 1000 - 1e-8) / 1000
    if lift[0] or max(lift) > 0.03:
        return False
    heights += lift
    return True


def _straight_bank(deck, i, section, heights, ground):
    """Confirm the linear tie over all measured sections."""
    p, bank = section
    origin = deck.points[i]
    distance = len(heights) - 1
    # Join on the second supported section. A single high cell or
    # an overhead return cannot justify spanning an entire approach.
    target = round(float(bank[1]), 3)
    if (
        abs(target - deck.heights[i]) <= 0.12 * distance
        and max(abs(np.linspace(deck.heights[i], target, distance + 1) - heights))
        <= 0.15
    ):
        count = (distance + 1) // 2
        points = np.linspace(origin, p, count + 1).round(3)
        levels = np.linspace(deck.heights[i], target, count + 1).round(3)
        if clear_landing(points, levels, deck.width, ground):
            return points[1:], levels[1:]
    return


def _outward(deck, i):
    """Unit direction pointing away from a deck end."""
    axis = deck.points[i] - deck.points[1 if i == 0 else -2]
    return axis / np.linalg.norm(axis)


def path_landing(deck, i, edge, ground, surface):
    """Find a straight survey-backed continuation to two stable bank sections."""
    origin = deck.points[i]
    axis = _outward(deck, i)
    length = np.linalg.norm(edge)
    if length < 2 or edge @ axis <= 0:
        return
    direction = edge / length
    lateral = direction[::-1] * [1, -1] * deck.width / 2
    heights = []
    stable = False
    for distance in range(0, min(26, int(length)) + 1):
        if distance * np.linalg.norm(axis - direction) > 0.15:
            return
        p = (origin + distance * direction).round(3)
        section = p + np.arange(-1, 2)[:, None] * lateral
        if (section < 0).any() or (section >= ground.shape[::-1]).any():
            return
        x, z = (p + (section - p) * 0.65).astype(int).T
        measured = float(np.median(surface[z, x]))
        bank = np.array([elevation(ground, q) for q in section])
        if not np.isfinite([measured, *bank]).all() or max(bank) > measured + 0.15:
            return
        heights.append(measured)
        tied = max(abs(bank - measured)) <= 0.12 and np.ptp(bank) <= 0.12
        if stable and tied:
            return _straight_bank(deck, i, (p, bank), heights, ground)
        stable = tied


def _companion_traces(deck, origin, h, companions):
    """Select compatible parallel spans by width and elevation."""

    traces = []
    for other in companions:
        if other.width < 2 * deck.width:
            continue
        line = sh.LineString(other.points)
        station = line.project(sh.Point(origin))
        run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(other.points, axis=0), axis=1))]
        if (
            line.distance(sh.Point(origin)) <= other.width / 2 + deck.width
            and abs(np.interp(station, run, other.heights) - h) < 0.20
        ):
            traces.append((other, line, run))

    return traces


def _bank_section(p, previous, axis, deck, ground):
    """Reject bends and out-of-bounds probes before sampling the bank."""

    direction = p - previous
    if np.linalg.norm(direction) < 0.95:
        return
    direction /= np.linalg.norm(direction)
    if direction @ axis < 0.97:
        return
    normal = direction[::-1] * [1, -1] * deck.width / 2
    cross = p + np.array([-normal, [0, 0], normal])
    if (cross < 0).any() or (cross >= ground.shape[::-1]).any():
        return
    bank = np.array([elevation(ground, q) for q in cross])

    return direction, cross, bank


def _parallel_level(trace, deck, section, surface, missing):
    """Check for local survey support beside the companion deck."""
    other, line, run = trace
    p, direction = section
    point = sh.Point(p)
    station = line.project(point)
    if line.distance(point) > other.width / 2 + deck.width + 5:
        return
    goal = np.interp(station, run, other.heights)
    if 0 < station < line.length:
        tangent = (
            np.array(line.interpolate(station + 0.1).coords[0])
            - line.interpolate(station - 0.1).coords[0]
        )
        if (
            abs(tangent @ direction) < 0.95 * np.linalg.norm(tangent)
            or abs(line.distance(point) - other.width / 2) > deck.width + 0.25
        ):
            return
    z, x = np.mgrid[int(p[1]) - 2 : int(p[1]) + 3, int(p[0]) - 2 : int(p[0]) + 3]
    valid = (
        (x >= 0)
        & (z >= 0)
        & (x < surface.shape[1])
        & (z < len(surface))
        & (np.hypot(x + 0.5 - p[0], z + 0.5 - p[1]) <= deck.width)
    )
    # A road return alone is not evidence of an adjacent footway.
    valid &= sh.distance(sh.points(x + 0.5, z + 0.5), line) >= other.width / 2
    vals = surface[z[valid], x[valid]]
    # Rail returns can obscure a few stations but cannot establish a deck alone.
    missing = 0 if (abs(vals - goal) <= 0.22).any() else missing + 1
    if missing > 4 or (
        missing and not ((vals - goal > 0.65) & (vals - goal < 1.35)).any()
    ):
        return
    measured = goal

    return measured, missing


def _trace_tie(points, levels, bank, parallel, terrain):
    """Accept a bank tie only if all segments clear terrain and satisfy the slope limit."""
    deck, ground = terrain
    h = levels[0]
    pts = np.array(points)
    target = max(bank) + 0.008
    if parallel:
        heights = np.array(levels)
        heights[-3:] += np.linspace(0, target - heights[-1], 3)
    else:
        heights = np.linspace(h, target, len(pts))
    heights = heights.round(3)
    if (
        max(abs(heights - levels)) <= 0.16
        and clear_landing(pts, heights, deck.width, ground)
        and max(abs(np.diff(heights))) <= 0.12
    ):
        return pts[1:], heights[1:]


def traced_landing(deck, i, path, survey):
    """Follow a gently bending path to a measured bank or along a parallel span."""
    origin = deck.points[i]
    h = deck.heights[i]
    axis = _outward(deck, i)
    traces = _companion_traces(deck, origin, h, survey.companions)
    ground, surface = survey.ground, survey.surface
    parallel = len(traces) == 1
    limit = 26
    if parallel:
        _, line, _ = traces[0]
        limit = min(150, line.length + 6)
    points = [origin]
    levels = [h]
    tied = False
    missing = 0
    for distance in np.arange(1, min(limit, path.length) + 0.001):
        p = np.array(path.interpolate(distance).coords[0]).round(3)
        section = _bank_section(p, points[-1], axis, deck, ground)
        if section is None:
            return
        direction, cross, bank = section
        if parallel:
            match = _parallel_level(traces[0], deck, (p, direction), surface, missing)
            if match is None:
                return
            measured, missing = match
        else:
            x, z = (p + (cross - p) * 0.65).astype(int).T
            measured = float(np.median(surface[z, x]))
        if (
            not np.isfinite([*bank, measured]).all()
            or abs(measured - levels[-1]) > 0.16
        ):
            return
        points.append(p)
        levels.append(measured)
        stable = max(abs(bank - measured)) < 0.16 and np.ptp(bank) < 0.14
        if stable and tied:
            tie = _trace_tie(points, levels, bank, parallel, (deck, ground))
            if tie is not None:
                return tie
        tied = stable


def _shared_exit(road, alignment, path, deck, ground):
    """Follow a shared footway until eight consecutive bank probes are stable."""
    line, run, footprint = alignment
    # Check the walking corridor until two metres of supported ground
    # and a centreline past the side of the companion span are available.
    clear = 0
    for d in np.arange(0.25, min(path.length, 20), 0.25):
        p = np.array(path.interpolate(d).coords[0])
        v = p - path.interpolate(d - 0.25).coords[0]
        if np.linalg.norm(v) < 0.24:
            break
        side = v[::-1] * [1, -1] * deck.width / (2 * np.linalg.norm(v))
        probes = np.array([p - side * 0.7, p, p + side * 0.7])
        if (probes < 0).any() or (probes >= ground.shape[::-1]).any():
            break
        bank = np.array([elevation(ground, q) for q in probes])
        locations = sh.points(probes)
        dist = sh.distance(line, locations)
        profile = np.interp(sh.line_locate_point(line, locations), run, road.heights)
        stable = abs(bank - profile) < 0.23
        if (
            not (stable | sh.contains(footprint, locations)).all()
            or max(bank - profile) > 0.28
        ):
            break
        clear = clear + 1 if stable.all() else 0
        if clear >= 8 and dist[1] > road.width / 2:
            return substring(path, 0, min(path.length, d + 2))


def shared_landing(deck, i, path, companions, ground):
    """Find a co-level deck carrying a footway until it reaches a supported bank."""
    origin = deck.points[i]
    h = deck.heights[i]
    matches = []
    for road in companions:
        if road.width < 2 * deck.width:
            continue
        line = sh.LineString(road.points)
        run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(road.points, axis=0), axis=1))]
        station = line.project(sh.Point(origin))
        level = np.interp(station, run, road.heights)
        if (
            line.distance(sh.Point(origin)) + deck.width / 2 > road.width / 2
            or abs(level - h) > 0.18
        ):
            continue
        footprint = line.buffer(road.width / 2, cap_style="flat")
        if not footprint.covers(sh.Point(origin).buffer(deck.width / 2)):
            continue
        # Verify an overlapping parallel run, not a point crossing.
        step = 1 if i == 0 else -1
        points = deck.points[::step][:5]
        along = sh.line_locate_point(line, sh.points(points))
        if (
            abs(along[-1] - station) < 0.98 * np.linalg.norm(points[-1] - origin)
            or max(
                abs(
                    np.interp(along, run, road.heights)
                    - deck.heights[::step][: len(points)]
                )
            )
            > 0.18
        ):
            continue
        exit_path = _shared_exit(road, (line, run, footprint), path, deck, ground)
        if exit_path is not None:
            matches.append((road, level, exit_path))
    if len(matches) == 1:
        return matches[0]


def _level_exit(edge, y, ground):
    """Check sample heights along the level exit."""

    return all(abs(elevation(ground, p) - h) < 0.30 for p, h in zip(edge, y))


def shared_rails(deck, other, exit_path, ground):
    """Omit generated rails inside a shared surface or across its level exit."""
    line = sh.LineString(other.points)
    run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(other.points, axis=0), axis=1))]
    footprint = line.buffer(other.width / 2, cap_style="flat")
    flags = np.zeros(len(deck.points) - 1, dtype=int)
    for j, (a, b) in enumerate(zip(deck.points, deck.points[1:])):
        axis = b - a
        side = axis[::-1] * [-1, 1] * deck.width / (2 * np.linalg.norm(axis))
        for sign, bit in [(-1, 2), (1, 4)]:
            edge = np.linspace(a, b, 5) + sign * side
            probes = sh.points(edge)
            y = np.linspace(*deck.heights[j : j + 2], 5)
            profile = np.interp(sh.line_locate_point(line, probes), run, other.heights)
            if (
                max(abs(profile - y)) < 0.20
                and sh.contains_xy(footprint, edge[:, 0], edge[:, 1]).all()
            ):
                flags[j] |= bit
            elif (
                exit_path is not None
                and exit_path.distance(sh.LineString(edge)) <= other.width / 2
                and _level_exit(edge, y, ground)
            ):
                flags[j] |= bit
    return flags


def _extend_deck(deck, i, landing, connection, survey):
    """Extend the measured walking deck and return its paint cut and seam."""
    k, j, path, width, end = connection
    audit, ground = survey
    origin = deck.points[i]
    gap = float(deck.heights[i] - elevation(ground, origin))
    deck.landings.add(i)
    points, heights = landing
    if i == 0:
        deck.points = np.vstack((points[::-1], deck.points))
        deck.heights = np.r_[heights[::-1], deck.heights]
    else:
        deck.points = np.vstack((deck.points, points))
        deck.heights = np.r_[deck.heights, heights]
    audit.metrics["deck_segments"] += len(points)
    audit.record(
        "repaired",
        "bridge.path_join",
        origin,
        "Extended measured walking deck to the connected bank.",
        source=deck.source,
        before=gap,
        after=abs(float(heights[-1]) - elevation(ground, points[-1])),
        extension_m=float(np.linalg.norm(points[-1] - origin)),
    )
    # Include the rounded cap at the old endpoint, stop flush at the bank.
    length = path.project(sh.Point(points[-1]))
    section = (
        substring(path, 0, length) if j == 0 else substring(path, length, path.length)
    )
    cut = section.buffer(width / 2 + 0.01, cap_style="flat")
    axis = points[-1] - (points[-2] if len(points) > 1 else origin)
    side = axis[::-1] * [1, -1] * deck.width / (2 * np.linalg.norm(axis))
    seam = sh.LineString([points[-1] - side, points[-1] + side])
    return i, k, cut | sh.Point(end).buffer(width / 2 + 0.01), seam


def _open_rails(deck, shared, ground):
    """Clear only the rail segments at shared exits."""

    for other, exit_path in shared:
        for a, b, path in [(deck, other, None), (other, deck, exit_path)]:
            for n, bits in enumerate(shared_rails(a, b, path, ground)):
                if bits:
                    a.open_sides[n] = a.open_sides.get(n, 0) | int(bits)


def _record_shared(support, deck, i, context, shared):
    """Record a shared exit before applying rail changes."""
    audit, gap = context
    origin = deck.points[i]
    other, level, exit_path = support
    shared.append((other, exit_path))
    audit.record(
        "repaired",
        "bridge.path_join",
        origin,
        "Clear interior railings along the shared deck and supported path exit.",
        source=deck.source,
        before=gap,
        after=float(abs(level - deck.heights[i])),
        support=other.source,
    )

from orion_bridges_geom import (
    connect_paths,
    approach,
    extend_lower,
    _deck_shadows,
    _merge_shadows,
    _anchors,
    _restore_lower,
    fit_underpasses,
    _deck_connections,
    _grade_join,
    bridge_masks,
    _seat_rows,
    _seat_trial,
    seat_road,
    fit_road_ends,
    check_joins,
)
