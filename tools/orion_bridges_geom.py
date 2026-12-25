"""Bridge approach connection, underpass fitting, masking and join checks."""


from dataclasses import dataclass, field
from typing import Optional

import numpy as np
import shapely as sh
from shapely.ops import substring

from orion_geography import elevation, terrain_vertices, edge_points, road_slopes
from orion_bridges import (
    _extend_deck,
    _open_rails,
    _record_shared,
    path_landing,
    shared_landing,
    traced_landing,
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
            for p in edge_points(sh.LineString([a - side, a + side])):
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
