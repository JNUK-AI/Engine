"""Separate measured deck profiles, connected approaches and lower roads."""

from dataclasses import dataclass

import numpy as np
import shapely as sh

from engine_geography import corners


@dataclass
class Deck:
    """Ordered local XZ stations and surface elevations in metres."""

    points: np.ndarray
    heights: np.ndarray
    width: float
    source: str


def fit_deck(line, width, ground, surface, source, audit, limit):
    """Sample the deck every two metres and reject unsupported terrain ties."""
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
    h = np.array(
        [np.median(raw[max(0, i - 2) : i + 3]) for i in range(len(raw))], float
    )
    # Truncated four-sample windows put the median half a station
    # inwards. Use a centred window on locally linear end runs.
    for i in (1, count - 1):
        if abs(raw[i - 1] - 2 * raw[i] + raw[i + 1]) < 0.08:
            h[i] = np.median(raw[i - 1 : i + 2])
    filtered = h.copy()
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
        # Tree returns can contaminate a short tail. Require the continuation
        # of two interior stations to independently predict the ground tie.
        end = h[::step]
        distance = np.r_[0, np.cumsum(lengths[::step])]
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
    # Only bridge short reversals between compatible shoulders. Leave
    # sustained steep runs for review, including stairs and ramps.
    for i in range(1, count):
        left, right = np.diff(h[i - 1 : i + 2]) / lengths[i - 1 : i + 1]
        if left * right < 0 and max(abs(left), abs(right)) > limit:
            run = lengths[i - 1] + lengths[i]
            if abs(h[i + 1] - h[i - 1]) <= limit * run:
                h[i] = h[i - 1] + (h[i + 1] - h[i - 1]) * lengths[i - 1] / run
    points, h = points.round(3), h.round(3)
    grades = abs(np.diff(h)) / np.linalg.norm(np.diff(points, axis=0), axis=1)
    initial = abs(np.diff(filtered)) / lengths
    for i in np.flatnonzero((initial > limit + 1e-9) & (grades <= limit + 1e-9)):
        audit.record(
            "repaired",
            "bridge.steep",
            points[i],
            "Reconstructed short outlier from adjacent stations.",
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


def fit_underpasses(audit, ground, ways, blocked, decks, sections):
    """Restore skew crossings from the lower road outside adjacent deck shadows."""
    index = sh.STRtree([line for line, _ in ways])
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

    runs = 0
    for k, spans in shadows.items():
        line, width = ways[k]
        # Four metres beyond each portal keeps the anchors off the bank.
        merged = []
        for start, end, height, source in sorted(spans):
            if merged and start <= merged[-1][1] + 8:
                a, b, h, label = merged.pop()
                start, end, height, source = a, max(b, end), min(h, height), label
            merged.append((start, end, height, source))
        for start, end, height, source in merged:
            mid = line.interpolate((start + end) / 2)
            a, b = start - 4, end + 4
            # Avoid extrapolating past a junction or through a long tunnel.
            if a < 1 or b > line.length - 1 or b - a > 50:
                audit.record(
                    "review",
                    "bridge.underpass",
                    mid.coords[0],
                    "Check lower road beyond both deck edges.",
                    source=source,
                )
                continue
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
                continue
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
                continue
            radius = width / 2 + 1.5
            reach = int(np.ceil((b - a) / 2 + radius))
            z, x = np.mgrid[
                max(0, int(mid.y) - reach) : min(len(ground), int(mid.y) + reach + 1),
                max(0, int(mid.x) - reach) : min(
                    ground.shape[1], int(mid.x) + reach + 1
                ),
            ]
            points = sh.points(x + 0.5, z + 0.5)
            along = sh.line_locate_point(line, points)
            across = sh.distance(line, points)
            inside = (along > a) & (along < b) & (across < radius) & ~blocked[z, x]
            cells = z[inside], x[inside]
            target = np.interp(along[inside], [a, b], anchors)
            # Give these samples exclusively to the lower road. Otherwise the
            # upper approach grading radius reaches into skew crossings.
            if sections is not None:
                target -= sections[k].profile.camber * np.minimum(
                    across[inside], width / 2
                )
            fade = np.clip(np.minimum(along[inside] - a, b - along[inside]) / 2, 0, 1)
            ground[cells] += fade * (target - ground[cells])
            blocked[cells] = True
            runs += 1
    audit.metrics["underpass_runs"] = runs


def bridge_masks(ground, surface, ways, blocked, mask, decks):
    """Reserve deck interiors except crossing routes and survey-backed joins."""
    blocked, mask = blocked.copy(), mask.copy()
    lines = [line for line, _ in ways]
    index = sh.STRtree(lines)
    joins = []
    margin = max((width for _, width in ways), default=0) / 2
    for deck in decks:
        span = sh.LineString(deck.points)
        radius = deck.width / 2
        footprint = span.buffer(radius, cap_style="flat")
        ends = sh.points(deck.points[[0, -1]])
        linked = np.zeros(2, bool)
        lower = []
        for k in index.query(footprint.buffer(margin)):
            line, width = ways[k]
            connected = (
                sh.distance(ends, sh.get_point(line, [0, -1])[:, None]).min(axis=0)
                < 0.01
            )
            if connected.any():
                linked |= connected
            else:
                lower.append(line.buffer(width / 2))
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
            origin, h = deck.points[i], deck.heights[i]
            joins.append((deck, i))
            anchor = approach(ground, surface, deck, i)
            if anchor is None:
                continue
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
        blocked[z, x] |= reserve
    return blocked, mask, joins


def check_joins(audit, joins, original, ground):
    """Compare deck ends to the stored terrain triangles at connected roads."""
    audit.metrics["connected_deck_ends"] = len(joins)
    for deck, i in joins:
        p = deck.points[i]
        x, z = p.astype(int)
        u, v = p - [x, z]
        gaps = []
        for grid in (original, ground):
            a, b, c, d = corners(grid, x, z)
            height = a + (b - a) * u + (d - a) * v + (a + c - b - d) * min(u, v)
            gaps.append(float(abs(deck.heights[i] - height)))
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
