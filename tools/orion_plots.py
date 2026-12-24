"""Fit supplementary dividers and open entrances in a local metre grid."""

from collections import Counter, defaultdict
from dataclasses import dataclass
import math

import numpy as np
import shapely as sh

from orion_roadside import frame


@dataclass(frozen=True)
class Profile:
    """Project material key, plot area limits in m², height in m and support rule."""

    kind: int
    minimum: float
    maximum: float
    height: float
    built: bool


def _shared_edges(sites, profile):
    """Yield usable common edges once per adjacent pair."""

    tree = sh.STRtree(sites)
    for i, site in enumerate(sites):
        for j in sorted(tree.query(site, predicate="touches")):
            if j <= i:
                continue
            common = sh.intersection(site.boundary, sites[j].boundary, grid_size=0.001)
            if common.length < 3:
                continue
            for part in sh.get_parts(sh.line_merge(common)):
                if part.length >= 3:
                    yield part, profile


def shared(plots, zones, buildings, audit):
    """Keep matching neighbours, never an isolated title perimeter or crop edge."""
    land = sh.STRtree([poly for poly, _ in zones])
    houses = sh.STRtree(buildings)
    groups = defaultdict(list)
    for plot in plots:
        if not plot.is_valid or plot.area <= 0:
            continue
        candidates = set()
        for i in land.query(plot):
            zone, profile = zones[i]
            if (
                profile.minimum <= plot.area <= profile.maximum
                and zone.intersection(plot).area >= plot.area * 0.75
            ):
                candidates.add(profile)
        if len(candidates) != 1:
            continue
        profile = candidates.pop()
        if profile.built and not any(
            plot.intersection(houses.geometries[i]).area >= 20
            for i in houses.query(plot)
        ):
            continue
        groups[profile].append(plot)
    audit.metrics["context_plots"] = sum(map(len, groups.values()))
    for profile, sites in groups.items():
        yield from _shared_edges(sites, profile)


def leaf_end(a, b):
    """Return the open leaf tip, perpendicular to the clear entrance span."""
    x, z = np.subtract(b, a)
    return np.add(a, np.array([-z, x]) * min(0.45, 1.55 / math.hypot(x, z)))


def _fit_gate(point, axis, span, leaf, clearance):
    """Try both hinges, then posts alone. Never span the access path."""
    obstacles, bounds = clearance
    length = math.hypot(*axis)
    if not 0 < length < math.inf or not 1.2 <= span <= 8:
        raise ValueError("Invalid entrance axis or span")
    across = np.asarray(axis) / length

    def free(shape):
        return bounds.covers(shape) and not len(
            obstacles.query(shape, predicate="dwithin", distance=0.23)
        )

    fallback = None
    offsets = (0, 0.25, 0.5, 0.75, 1.0)
    for left, right in sorted(
        ((a, b) for a in offsets for b in offsets),
        key=lambda pair: (sum(pair), abs(pair[0] - pair[1])),
    ):
        if span + left + right > 8:
            continue
        a = tuple(np.round(point - across * (span / 2 + left), 3))
        b = tuple(np.round(point + across * (span / 2 + right), 3))
        if not free(sh.MultiPoint([a, b])):
            continue
        if not leaf:
            return a, b, False
        for hinge, latch in ((a, b), (b, a)):
            if free(sh.LineString([hinge, leaf_end(hinge, latch)])):
                return hinge, latch, True
        if fallback is None:
            fallback = a, b, False
    return fallback


def _built_opening(point, axis, span, buildings):
    """Require two distinct building faces with an unobstructed gap between them."""
    faces = []
    for side in (-1, 1):
        ray = sh.LineString([point, point + axis * side * (span / 2 + 0.1)])
        hits = [
            (sh.Point(point).distance(ray.intersection(buildings.geometries[i])), i)
            for i in buildings.query(ray, predicate="intersects")
        ]
        if not hits:
            return False
        distance, index = min(hits)
        if distance < span / 2 - 0.10:
            return False
        faces.append(index)
    return faces[0] != faces[1]


def _mouth_offsets(point, route, width, paths, routes):
    """Only leave a wider intersecting road along the narrower access."""
    centre = sh.Point(point)
    station = route.project(centre)
    if route.distance(centre) > 0.01 or width <= 0 or route.length < 4 * width:
        return ()
    direction = 1 if station < route.length / 2 else -1
    end = sh.Point(route.coords[0 if direction == 1 else -1])
    if centre.distance(end) > width:
        return ()
    for i in paths.query(end, predicate="intersects"):
        main, size = routes[i]
        if size <= width or main.distance(centre) >= size / 2:
            continue
        junction = main.project(end)
        if min(junction, main.length - junction) < size / 2:
            continue
        _, along, _ = frame(route, station)
        if abs(along @ frame(main, junction)[1]) > 0.5:
            continue
        # The first metre is already tried by the normal gate search.
        return tuple(
            direction * d
            for d in np.arange(1.25, min(width, size / 2 + 0.5) + 0.001, 0.25)
        )
    return ()


@dataclass(frozen=True)
class GateSite:
    """Local obstacle index, map extent and optional access alignment."""

    obstacles: sh.STRtree
    bounds: sh.Geometry
    route: sh.Geometry | None = None
    buildings: sh.STRtree | None = None
    mouth: tuple = ()


@dataclass(frozen=True)
class EntranceSurvey:
    """Mapped barriers, inferred boundaries and fixed footprints within the map."""

    mapped: list
    edges: list
    obstacles: list
    bounds: sh.Geometry
    buildings: tuple | list = ()


def _setback(point, axis, opening, site, audit):
    """Try nearby stations without leaving the mapped route."""
    span, leaf = opening
    route = site.route
    centre = sh.Point(point)
    station = route.project(centre)
    for delta in (0.25, -0.25, 0.5, -0.5, 0.75, -0.75, 1.0, -1.0, *site.mouth):
        if not 0 <= station + delta <= route.length:
            continue
        p, _, normal = frame(route, station + delta)
        if (
            normal @ axis < 0.95
            or centre.distance(sh.Point(p)) > max(1, abs(delta)) + 0.001
        ):
            continue
        result = _fit_gate(p, normal, span, leaf, (site.obstacles, site.bounds))
        if result:
            audit.record(
                "repaired",
                "boundary.gate",
                point,
                "Set back entrance along its mapped route.",
                offset_m=float(delta),
                leaf=result[2],
            )
            return result


def gate(point, axis, opening, site: GateSite, audit):
    """Prefer the mapped station, then a nearby clear section on the same route."""
    span, leaf = opening
    route, buildings = site.route, site.buildings
    fallback = _fit_gate(point, axis, span, leaf, (site.obstacles, site.bounds))
    if fallback and (fallback[2] or not leaf):
        return fallback
    if fallback is None and route is not None:
        if (
            not leaf
            and buildings is not None
            and _built_opening(point, axis, span, buildings)
        ):
            audit.record(
                "confirmed",
                "boundary.gate",
                point,
                "Retained paired building faces framing the mapped opening.",
            )
            return None
        result = _setback(point, axis, opening, site, audit)
        if result:
            return result
    if fallback:
        audit.record(
            "repaired",
            "boundary.gate",
            point,
            "Kept entrance posts without an obstructed leaf.",
        )
    else:
        audit.record(
            "review",
            "boundary.gate",
            point,
            "Left the opening clear. Check jamb positions.",
        )
    return fallback


def _alignment(point, width, routes, paths, surveys):
    """Find a transverse route normal or the nearest divider axis."""

    centre = sh.Point(point)
    index = paths.nearest(centre)
    axis = route = size = None
    if index is not None and paths.geometries[index].distance(centre) < 1.5:
        route, size = routes[index]
        _, _, axis = frame(route, route.project(centre))
        width = max(width, size + 0.56)
    else:
        for tree in surveys:
            index = tree.nearest(centre)
            if index is not None and tree.geometries[index].distance(centre) < 1.5:
                line = tree.geometries[index]
                _, axis, _ = frame(line, line.project(centre))
                break

    return axis, route, size, width


def entrances(requests, routes, survey: EntranceSurvey, audit):
    """Orient entrance posts across the access route, falling back to nearby dividers."""
    paths = sh.STRtree([line for line, _ in routes])
    surveys = [sh.STRtree(lines) for lines in (survey.mapped, survey.edges)]
    fixed = sh.STRtree(survey.obstacles)
    structures = sh.STRtree(survey.buildings)
    reserved = []
    counts = Counter()
    for point, width, leaf in requests:
        axis, route, size, width = _alignment(point, width, routes, paths, surveys)
        if axis is None or width > 8:
            audit.record(
                "review",
                "boundary.direction",
                point,
                "Check entrance alignment or width. Retained open gap.",
            )
            continue
        mouth = (
            _mouth_offsets(point, route, size, paths, routes)
            if route is not None
            else ()
        )
        site = GateSite(fixed, survey.bounds, route, structures, mouth)
        result = gate(point, axis, (width, leaf), site, audit)
        if result is None:
            continue
        a, b, folded = result
        span = sh.LineString([a, b])
        sweep = span.union(sh.LineString([a, leaf_end(a, b)])) if folded else span
        if any(sweep.distance(other) < 0.5 for other in reserved):
            audit.record(
                "repaired", "boundary.duplicate", point, "Kept earlier entrance clear."
            )
            continue
        reserved.append(sweep)
        counts["gates" if folded else "entrances"] += 1
        yield a, b, folded, sweep
    audit.metrics["boundary_access"] = dict(counts)


def obstacle_index(shapes):
    """Subdivide large connected footprints to keep clearance queries local."""
    small = []
    for shape, size in zip(shapes, sh.get_num_coordinates(shapes)):
        if size <= 300:
            small.append(shape)
            continue
        x, z, u, v = shape.bounds
        # A network spanning the whole crop can have tens of thousands of vertices.
        for left in np.arange(x - 1, u + 1, 80):
            for top in np.arange(z - 1, v + 1, 80):
                part = sh.clip_by_rect(
                    shape, left - 0.01, top - 0.01, left + 80.01, top + 80.01
                )
                if not part.is_empty:
                    small.extend(sh.get_parts(part))
    return sh.STRtree(small)


def _clear_runs(lines, fixed):
    """Remove short sections in conflict with fixed features."""

    # Node shared corners and collapse repeated candidates before clipping.
    merged = sh.union_all(lines, grid_size=0.001)
    parts = sh.get_parts(merged)
    points, ids = sh.get_coordinates(sh.segmentize(parts, 0.5), return_index=True)
    starts = np.flatnonzero(ids[1:] == ids[:-1])
    pieces = sh.linestrings(np.stack([points[starts], points[starts + 1]], axis=1))
    good = np.ones(len(pieces), bool)
    good[fixed.query(pieces, predicate="dwithin", distance=0.35)[0]] = False
    clear = sh.line_merge(sh.multilinestrings(pieces[good]))

    return merged, clear


def _panel_heights(run, profile, end_height):
    """Interpolate endpoint transitions in metres along the run."""

    run = run.simplify(0.015)
    coords = sh.get_coordinates(sh.segmentize(run, 2)).round(3)
    # Limit the rate of height change independently of survey vertex density.
    stations = np.r_[0.0, np.cumsum(np.linalg.norm(np.diff(coords, axis=0), axis=1))]
    base = profile.height
    heights = base + (end_height(sh.Point(coords[0]), base) - base) * np.maximum(
        0, 1 - stations / 1.5
    )
    heights += (end_height(sh.Point(coords[-1]), base) - base) * np.maximum(
        0, 1 - (stations[-1] - stations) / 1.5
    )

    return coords, heights


def _panels(coords, heights, fixed, audit):
    """Recheck each panel after rounding and report any conflict."""

    for a, b, h, k in zip(coords, coords[1:], heights, heights[1:]):
        panel = sh.LineString([a, b])
        if panel.length < 0.01:
            continue
        if panel.length > 2.002 or len(
            fixed.query(panel, predicate="dwithin", distance=0.3)
        ):
            audit.record(
                "repaired",
                "boundary.rounding",
                a,
                "Dropped conflicting rounded panel.",
            )
            continue
        yield panel, h, k


def fences(candidates, obstacles, transitions, audit, *, openings=()):
    """Trim provisional runs, then recheck millimetre-rounded panels against obstacles."""
    grouped = defaultdict(list)
    for line, profile in candidates:
        if not 0.4 <= profile.height <= 3 or not line.is_valid:
            raise ValueError("Invalid context profile or alignment")
        grouped[profile].append(line)
    fixed = obstacle_index(obstacles)
    joins = sh.STRtree([point for point, _ in transitions])

    def end_height(point, default):
        index = joins.nearest(point)
        if index is None or point.distance(joins.geometries[index]) > 1.6:
            return default
        return float(
            np.clip(
                transitions[index][1], max(0.4, default - 0.45), min(3, default + 0.45)
            )
        )

    clipped = 0
    counts = Counter()
    retained = []
    for profile, lines in grouped.items():
        merged, clear = _clear_runs(lines, fixed)
        length = 0
        for run in sh.get_parts(clear):
            if run.length < 3 or run.is_closed:
                continue
            coords, heights = _panel_heights(run, profile, end_height)
            for panel, h, k in _panels(coords, heights, fixed, audit):
                length += panel.length
                counts[str(profile.kind)] += 1
                counts["transitions"] += int(h != k)
                retained.append((panel, profile.kind, h, k))
        clipped += merged.length - length
    audit.metrics.update(
        context_panels=dict(counts), context_clipped_m=round(clipped, 2)
    )
    yield from verify(retained, openings, audit)


def _open_loops(lines, tree, blocked, remove):
    """Leave a gap where closed boundaries would prevent access."""

    for ring in sh.get_parts(sh.polygonize(lines)):
        nearby = tree.query(ring.boundary, predicate="covers")
        if len(nearby) and blocked.isdisjoint(nearby):
            i = max(nearby, key=lambda k: lines[k].length)
            for j in tree.query(lines[i].centroid, predicate="dwithin", distance=0.85):
                remove(j, "Left an access gap in a closed inferred boundary.")


def verify(records, openings, audit):
    """Reject residual overlap and preserve an opening in any new closed loop."""
    if not records:
        return
    lines = np.array([r[0] for r in records], dtype=object)
    blocked = set()

    def remove(i, reason):
        if i not in blocked:
            audit.record(
                "repaired", "boundary.final", lines[i].centroid.coords[0], reason
            )
            blocked.add(i)

    if len(openings):
        for i in sh.STRtree(openings).query(lines, predicate="dwithin", distance=0.3)[
            0
        ]:
            remove(i, "Cleared a protected entrance.")
    tree = sh.STRtree(lines)
    first, second = tree.query(lines, predicate="intersects")
    different = first < second
    for i, j in zip(first[different], second[different]):
        if i in blocked or j in blocked:
            continue
        if lines[i].crosses(lines[j]) or lines[i].intersection(lines[j]).length > 0.001:
            remove(j, "Removed crossing or repeated inferred geometry.")
    # A closed inferred divider must not turn an open plot into an enclosure.
    _open_loops(lines, tree, blocked, remove)
    audit.metrics["verified_context_panels"] = len(records) - len(blocked)
    for i, record in enumerate(records):
        if i not in blocked:
            yield record
