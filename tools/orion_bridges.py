"""Separate measured deck profiles, connected approaches and lower roads."""

from dataclasses import dataclass, field
from typing import Optional

import numpy as np
import shapely as sh
from shapely.ops import substring

from orion_geography import elevation, terrain_vertices, knots, road_slopes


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


def connect_paths(audit, deck, line, paths, survey):
    """Extend a walking deck in place and return end, path index, paint cut and seam.

    Paths carry a line and clear width. Only a unique shared endpoint can
    connect, so a nearby lower path cannot pull the deck onto another level.
    """
    ground, surface, companions = survey.ground, survey.surface, survey.companions
    cuts = []
    shared = []
    for i in (0, -1):
        origin = deck.points[i]
        gap = float(deck.heights[i] - elevation(ground, origin))
        if gap <= 0.30:
            continue
        end = line.coords[i]
        links = [
            (k, j)
            for k, (path, _) in enumerate(paths)
            for j in (0, -1)
            if path.coords[j] == end
        ]
        if not links:
            continue
        landing = None
        if len(links) == 1:
            k, j = links[0]
            path, width = paths[k]
            edge = np.array(path.coords[1 if j == 0 else -2]) - end
            if abs(width - deck.width) <= 0.25:
                outward = path if j == 0 else sh.reverse(path)
                support = shared_landing(deck, i, outward, companions, ground)
                if support is not None:
                    _record_shared(support, deck, i, (audit, gap), shared)
                    continue

                landing = path_landing(
                    deck, i, edge, ground, surface
                ) or traced_landing(deck, i, outward, survey)
        if landing is None:
            audit.record(
                "review",
                "bridge.path_join",
                origin,
                "Check path alignment and survey support for the elevated approach.",
                source=deck.source,
                gap_m=gap,
            )
            continue
        cuts.append(
            _extend_deck(deck, i, landing, (k, j, path, width, end), (audit, ground))
        )
    _open_rails(deck, shared, ground)
    return cuts


def approach(ground, surface, deck, i):
    """Find a bare-earth anchor along a continuous outward surface run."""
    origin = deck.points[i]
    direction = origin - deck.points[1 if i == 0 else -2]
    direction /= np.linalg.norm(direction)
    points = origin + np.arange(17)[:, None] * direction
    h = deck.heights[i]
    for distance, p in enumerate(points):
        if (p < 0).any() or (p >= ground.shape[::-1]).any():
            break
        x, z = p.astype(int)
        measured = surface[z, x]
        if not np.isfinite(measured) or abs(measured - h) > 0.25 + 0.10 * distance:
            break
        if distance >= 3 and abs(ground[z, x] - measured) < 0.2:
            return direction, distance, ground[z, x]
    return None


def extend_lower(line, width, index, ways):
    """Extend a split road only through a unique, nearly straight, equal-width continuation."""
    point = sh.get_point(line, -1)
    hits = index.query(point, predicate="intersects")
    if len(hits) != 2:
        return line
    for k in hits:
        other, w = ways[k]
        if w != width or other.equals(line) or other.is_closed:
            continue
        if other.coords[-1] == line.coords[-1]:
            other = sh.reverse(other)
        if other.coords[0] != line.coords[-1]:
            continue
        a = np.array(point.coords[0]) - line.interpolate(-min(line.length, 4)).coords[0]
        b = (
            np.array(other.interpolate(min(other.length, 4)).coords[0])
            - point.coords[0]
        )
        if a @ b > 0.96 * np.linalg.norm(a) * np.linalg.norm(b):
            return sh.LineString([*line.coords, *other.coords[1:]])
    return line


def _deck_shadows(decks, index, ways):
    """Collect crossing intervals in lower-road station order."""

    shadows = {}
    for deck in decks:
        span = sh.LineString(deck.points)
        footprint = span.buffer(deck.width / 2, cap_style="flat")
        for k in index.query(span, predicate="crosses"):
            line, _ = ways[k]
            for part in sh.get_parts(line & footprint):
                if part.length == 0 or not part.intersects(span):
                    continue
                a, b = sorted(
                    line.project(sh.Point(p)) for p in (part.coords[0], part.coords[-1])
                )
                shadows.setdefault(k, []).append((a, b, min(deck.heights), deck.source))

    return shadows


def _merge_shadows(spans):
    """Merge adjacent shadows before selecting approach anchors."""

    # Four metres beyond each portal keeps the anchors off the bank.
    merged = []
    for start, end, height, source in sorted(spans):
        if merged and start <= merged[-1][1] + 8:
            a, b, h, label = merged.pop()
            start, end, height, source = a, max(b, end), min(h, height), label
        merged.append((start, end, height, source))

    return merged


def _anchors(line, interval, terrain, context, audit):
    """Require stable, unblocked approaches on both sides."""
    ground, blocked = terrain
    a, b = interval
    mid, height, source = context
    if a < 1 or b > line.length - 1 or b - a > 50:
        audit.record(
            "review",
            "bridge.underpass",
            mid.coords[0],
            "Check lower road beyond both deck edges.",
            source=source,
        )
        return None
    stations = np.array([a, b])[:, None] + [-1, 0, 1]
    points = sh.line_interpolate_point(line, stations)
    x, z = np.floor(sh.get_coordinates(points)).astype(int).T
    if (
        (x < 0).any()
        or (z < 0).any()
        or (x >= ground.shape[1]).any()
        or (z >= len(ground)).any()
    ):
        audit.record(
            "review",
            "bridge.underpass",
            mid.coords[0],
            "Check lower approach beyond the survey boundary.",
            source=source,
        )
        return None
    samples = ground[z, x].reshape(2, 3)
    anchors = np.median(samples, axis=1)
    if (
        blocked[z, x].any()
        or height - max(anchors) < 2
        or np.ptp(anchors) > 0.25 * (b - a)
        or np.ptp(samples, axis=1).max() > 0.6
    ):
        audit.record(
            "review",
            "bridge.underpass",
            mid.coords[0],
            "Check deck separation and lower approach heights.",
            source=source,
        )
        return None

    return anchors


def _restore_lower(road, interval, terrain, context, audit):
    """Project the lower centreline, blending over two metres near the anchors."""
    line, width, original_length = road
    a, b, mid = interval
    ground, blocked = terrain
    anchors, section, source = context
    radius = width / 2 + 1.5
    reach = int(np.ceil((b - a) / 2 + radius))
    z, x = np.mgrid[
        max(0, int(mid.y) - reach) : min(len(ground), int(mid.y) + reach + 1),
        max(0, int(mid.x) - reach) : min(ground.shape[1], int(mid.x) + reach + 1),
    ]
    points = sh.points(x + 0.5, z + 0.5)
    along = sh.line_locate_point(line, points)
    across = sh.distance(line, points)
    inside = (along > a) & (along < b) & (across < radius) & ~blocked[z, x]
    cells = z[inside], x[inside]
    target = np.interp(along[inside], [a, b], anchors)
    # Give these samples exclusively to the lower road. Otherwise the
    # upper approach grading radius reaches into skew crossings.
    if section is not None:
        target -= section.profile.camber * np.minimum(across[inside], width / 2)
    if line.length > original_length:
        # A missing approach on a split way need not indicate damage.
        # Keep normal grading if the surveyed carriageway already fits.
        core = across[inside] <= width * 0.4
        if core.any() and np.max(abs(target - ground[cells])[core]) <= 0.25:
            audit.record(
                "confirmed",
                "bridge.underpass",
                mid.coords[0],
                "Verified the lower road against both approaches across a way split.",
                source=source,
            )
            return
        audit.record(
            "repaired",
            "bridge.underpass",
            mid.coords[0],
            "Recovered lower road anchors across a way split.",
            source=source,
        )
    fade = np.clip(np.minimum(along[inside] - a, b - along[inside]) / 2, 0, 1)
    ground[cells] += fade * (target - ground[cells])
    blocked[cells] = True


def fit_underpasses(audit, terrain, ways, decks, sections):
    """Restore skew crossings from the lower road outside adjacent deck shadows."""
    index = sh.STRtree([line for line, _ in ways])
    shadows = _deck_shadows(decks, index, ways)

    runs = 0
    for k, spans in shadows.items():
        line, width = ways[k]
        merged = _merge_shadows(spans)
        for start, end, height, source in merged:
            line = ways[k][0]
            if start < 5:
                extended = sh.reverse(
                    extend_lower(sh.reverse(line), width, index, ways)
                )
                extra = extended.length - line.length
                line = extended
                start, end = start + extra, end + extra
            if end > line.length - 5:
                line = extend_lower(line, width, index, ways)
            mid = line.interpolate((start + end) / 2)
            a, b = start - 4, end + 4
            # Avoid extrapolating past a junction or through a long tunnel.
            anchors = _anchors(line, (a, b), terrain, (mid, height, source), audit)
            if anchors is None:
                continue
            section = sections[k] if sections is not None else None
            _restore_lower(
                (line, width, ways[k][0].length),
                (a, b, mid),
                terrain,
                (anchors, section, source),
                audit,
            )
            runs += 1
    audit.metrics["underpass_runs"] = runs


def _deck_connections(deck, ways, index, footprint, margin):
    """Distinguish connected road ends from roads below the span."""

    ends = sh.points(deck.points[[0, -1]])
    linked = np.zeros(2, bool)
    lower = []
    for k in index.query(footprint.buffer(margin)):
        line, width = ways[k]
        connected = (
            sh.distance(ends, sh.get_point(line, [0, -1])[:, None]).min(axis=0) < 0.01
        )
        if connected.any():
            linked |= connected
        else:
            lower.append(line.buffer(width / 2))

    return linked, lower


def _grade_join(deck, i, terrain, window, joins):
    """Grade the measured approach inside the unblocked mask."""
    ground, surface, blocked = terrain
    z, x, below, reserve = window
    radius = deck.width / 2
    origin, h = deck.points[i], deck.heights[i]
    joins.append((deck, i))
    anchor = approach(ground, surface, deck, i)
    if anchor is None:
        return
    axis, run, height = anchor
    dx, dz = x + 0.5 - origin[0], z + 0.5 - origin[1]
    along = dx * axis[0] + dz * axis[1]
    across = abs(dx * axis[1] - dz * axis[0])
    join = (
        (along >= -2)
        & (along <= run)
        & (across <= radius + 1.5)
        & ~below
        & ~blocked[z, x]
    )
    target = h + (height - h) * np.maximum(0, along) / run
    join &= abs(target - ground[z, x]) < 5
    cells = z[join], x[join]
    ground[cells] += np.minimum(1, radius + 1.5 - across[join]) * (
        target[join] - ground[cells]
    )
    reserve &= ~join


def bridge_masks(survey, ways, blocked, mask, decks):
    """Reserve deck interiors except crossing routes and survey-backed joins."""
    ground, surface = survey.ground, survey.surface
    blocked, mask = blocked.copy(), mask.copy()
    lines = [line for line, _ in ways]
    index = sh.STRtree(lines)
    joins = []
    margin = max((width for _, width in ways), default=0) / 2
    for deck in decks:
        span = sh.LineString(deck.points)
        radius = deck.width / 2
        footprint = span.buffer(radius, cap_style="flat")
        linked, lower = _deck_connections(deck, ways, index, footprint, margin)
        left, top, right, bottom = footprint.bounds
        z, x = np.mgrid[
            max(0, int(top) - 20) : min(len(mask), int(bottom) + 21),
            max(0, int(left) - 20) : min(mask.shape[1], int(right) + 21),
        ]
        inside = sh.contains_xy(footprint, x + 0.5, z + 0.5)
        crossing = sh.union_all(lower)
        below = sh.intersects_xy(crossing, x + 0.5, z + 0.5)
        mask[z, x] &= ~inside | below
        reserve = inside & ~sh.intersects_xy(crossing.buffer(1.5), x + 0.5, z + 0.5)
        for i, connected in zip((0, -1), linked):
            if not connected:
                continue
            _grade_join(
                deck, i, (ground, surface, blocked), (z, x, below, reserve), joins
            )
        # Keep the survey samples supporting a new landing when a nearby
        # road grades its verge. Never reserve the lower carriageway.
        for i in deck.landings:
            end = deck.points[i]
            near = np.hypot(x + 0.5 - end[0], z + 0.5 - end[1]) <= radius + 1.5
            reserve |= near & ~below & (abs(ground[z, x] - deck.heights[i]) < 0.25)
        blocked[z, x] |= reserve
    return blocked, mask, joins


def _seat_rows(deck, i, lift):
    """Build interpolation weights for seam and interior clearance samples."""

    step = 1 if i == 0 else -1
    pts, levels = deck.points[::step], deck.heights[::step]
    # A metre cell depends on nine survey samples. Each of the four
    # vertices averages the four samples surrounding that vertex.
    rows = []

    def constrain(p, target, seam):
        x, z = np.floor(p).astype(int)
        u, v = p - [x, z]
        weights = np.zeros((3, 3))
        weights[:2, :2] += 1 - max(u, v)
        weights[:2, 1:] += max(u - v, 0)
        weights[1:, :2] += max(v - u, 0)
        weights[1:, 1:] += min(u, v)
        rows.append((z, x, weights / 4, target, seam))

    for k in range(min(3, (len(pts) - 1) // 2)):
        a, b = pts[k : k + 2]
        axis = b - a
        side = axis[::-1] * [1, -1] * deck.width / (2 * np.linalg.norm(axis))
        if k == 0:
            for p in knots(sh.LineString([a - side, a + side])):
                constrain(p, levels[0] - lift, True)
        for p in terrain_vertices(sh.Polygon([a - side, a + side, b + side, b - side])):
            t = (p - a) @ axis / (axis @ axis)
            constrain(p, levels[k] + t * (levels[k + 1] - levels[k]), False)

    return rows


def _seat_trial(start, constraints, error, locked):
    """Project editable cells within the displacement budget and round to centimetres."""
    w, ids, target, seam = constraints
    values = start.copy()
    # Project each contact onto the approach surface. Inside the span
    # impose only an upper bound so that the lower road stays below.
    free = w * (~locked.ravel()[ids])
    norm = np.sum(free**2, axis=1)
    for _ in range(80):
        for j in np.flatnonzero(norm > 1e-8):
            delta = target[j] - (0.001 if seam[j] else 0.012) - values[ids[j]] @ w[j]
            if seam[j] or delta < 0:
                values[ids[j]] += 0.6 * free[j] * (delta / norm[j])
        values = np.clip(values, start - 0.25, start + 0.25)
        if error(values) < 0.005:
            break
    rounded = values.round(2)

    return rounded


def seat_road(deck, i, terrain, limit, lift):
    """Fit the bank to a flat-cut road end. Return worst errors before and after in metres."""
    ground, fixed, mask = terrain
    rows = _seat_rows(deck, i, lift)
    if not rows:
        return 0.0, 0.0
    z, x, w, target, seam = map(np.asarray, zip(*rows))
    if (
        min(x.min(), z.min()) < 2
        or x.max() + 2 >= ground.shape[1]
        or z.max() + 2 >= len(ground)
    ):
        return None
    area = np.s_[z.min() - 2 : z.max() + 3, x.min() - 2 : x.max() + 3]
    patch = ground[area]
    dz, dx = np.indices((3, 3))
    ids = (
        ((z - z.min() + 1)[:, None, None] + dz) * patch.shape[1]
        + (x - x.min() + 1)[:, None, None]
        + dx
    )
    ids, w = ids.reshape(-1, 9), w.reshape(-1, 9)
    start = np.rint(patch.ravel().astype(float) * 100) / 100

    def error(values):
        diff = np.sum(values[ids] * w, axis=1) - target
        return float(max(abs(diff[seam]).max(), diff[~seam].max() + 0.012))

    before = error(start)
    if before <= 0.01 or before > 0.25:
        return before, before
    rounded = _seat_trial(start, (w, ids, target, seam), error, fixed[area])
    after = error(rounded)
    separation = target[~seam] - np.sum(rounded[ids[~seam]] * w[~seam], axis=1)
    if after > 0.020 or after >= before or separation.min() < 0.005:
        return before, before
    trial = rounded.reshape(patch.shape)
    old = road_slopes(patch, mask[area])[2]
    new = road_slopes(trial, mask[area])[2]
    if (new > np.maximum(old, limit)).any():
        return before, before
    changed = trial != start.reshape(patch.shape)
    patch[changed] = trial[changed]
    return before, after


def fit_road_ends(audit, joins, ground, masks, limit):
    """Check flat-cut abutments on the final centimetre grid, keeping unsafe fits for review."""
    for deck, i in joins:
        if deck.road_lift is None:
            continue
        result = seat_road(deck, i, (ground, *masks), limit, deck.road_lift)
        if result is None:
            audit.record(
                "review",
                "bridge.abutment",
                deck.points[i],
                "Check incomplete survey at bridge edge.",
                source=deck.source,
            )
            continue
        before, after = result
        if before > 0.01:
            repaired = after < before
            audit.record(
                "repaired" if repaired else "review",
                "bridge.abutment",
                deck.points[i],
                (
                    "Matched the full approach width and cleared the deck."
                    if repaired
                    else "Check road edge support and terrain below the deck."
                ),
                source=deck.source,
                before=before,
                after=after,
            )


def check_joins(audit, joins, original, ground):
    """Compare deck ends to the stored terrain triangles at connected roads."""
    audit.metrics["connected_deck_ends"] = audit.metrics.get(
        "connected_deck_ends", 0
    ) + len(joins)
    for deck, i in joins:
        p = deck.points[i]
        gaps = [
            float(abs(deck.heights[i] - elevation(grid, p)))
            for grid in (original, ground)
        ]
        if max(gaps) > 0.30:
            review = gaps[1] > 0.30
            audit.record(
                "review" if review else "repaired",
                "bridge.join",
                p,
                (
                    "Check deck step against approach survey."
                    if review
                    else "Restored surveyed approach."
                ),
                source=deck.source,
                before=gaps[0],
                after=gaps[1],
                gap_m=gaps[1],
            )
