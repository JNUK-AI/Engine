"""Reconcile parcel edges, mapped barriers and measured vegetation in local metres."""

from collections import Counter
import math

import numpy as np
import shapely as sh

from orion_roadside import rail_panels


def network(parcels, bounds, audit):
    """Node original shell and hole boundaries once, without closing clipped plots."""
    rings = []
    for p in parcels:
        if p.geom_type not in ("Polygon", "MultiPolygon") or p.is_empty:
            raise ValueError("Expected nonempty parcel polygons")
        if not p.is_valid:
            audit.record(
                "review",
                "parcel.invalid",
                p.representative_point().coords[0],
                "Omitted invalid parcel.",
                reason=sh.is_valid_reason(p),
            )
            continue
        rings.append(p.boundary)
    # Use the same millimetre precision as the exported local coordinates.
    edges = sh.union_all(sh.intersection(rings, bounds), grid_size=0.001)
    lines = list(sh.get_parts(sh.line_merge(edges)))
    audit.metrics.update(
        parcel_polygons=len(rings),
        parcel_edges=len(lines),
        parcel_metres=round(edges.length, 2),
    )
    return lines


def _supported_runs(possible, ids, points, h):
    """Keep runs of at least five consecutive samples of the same kind and edge."""
    active = np.flatnonzero(possible)
    if not len(active):
        return
    cuts = (
        (np.diff(active) != 1) | (np.diff(ids[active]) != 0) | np.diff(h[active] >= 4)
    )
    for run in np.split(active, np.flatnonzero(cuts) + 1):
        if len(run) < 5:
            continue
        kind = "tree" if h[run[0]] >= 4 else "hedge"
        for i in run:
            yield kind, *points[i], float(h[i])


def evidence(lines, ground, surface, vegetation, mapped):
    """Yield linear green ridges and canopy runs, ignoring explicit alignments.

    Sample at one-metre stations. A run must stand above both flanks and
    have five consecutive supported stations on the same network edge.
    """
    if ground.ndim != 2 or ground.shape != surface.shape:
        raise ValueError("Expected matching metre rasters")
    lines = np.asarray(lines, dtype=object)
    lengths = sh.length(lines)
    count = np.floor(lengths).astype(int)
    count[count < 5] = 0
    if not count.sum():
        return
    ids = np.repeat(np.arange(len(lines)), count)
    stations = np.arange(len(ids)) - np.repeat(np.cumsum(count) - count, count) + 0.5
    paths = lines[ids]

    def sample(offset):
        return sh.get_coordinates(sh.line_interpolate_point(paths, stations + offset))

    points = sample(0)
    tangent = sample(0.5) - sample(-0.5)
    normal = tangent[:, ::-1] * [-1, 1]
    height = surface - ground

    def read(coords):
        x, z = np.floor(coords).astype(int).T
        inside = (x >= 0) & (x < ground.shape[1]) & (z >= 0) & (z < len(ground))
        values = np.full(len(x), np.nan)
        values[inside] = height[z[inside], x[inside]]
        return values

    h = read(points)
    flank = np.where(h >= 4, 4.0, 2.5)[:, None] * normal
    side = np.maximum(read(points - flank), read(points + flank))
    possible = (
        ((h >= 0.8) & (h <= 3) & (side < h - 0.55))
        | ((h >= 4) & (h <= 30) & (side < h * 0.65))
    ) & (np.linalg.norm(normal, axis=1) > 0.9)
    if len(mapped):
        blocked, _ = sh.STRtree(mapped).query(
            sh.points(points), predicate="dwithin", distance=1.5
        )
        possible[blocked] = False
    x, z = np.floor(points[possible]).astype(int).T
    if len(x):
        possible[possible] = vegetation(x, z)
    yield from _supported_runs(possible, ids, points, h)


def _clear_panel(line, fixed):
    """Trim a mapped alignment against nearby obstacle footprints."""
    if line.is_empty:
        return line
    indices = fixed.query(line, predicate="dwithin", distance=0.25)
    clip = line.envelope.buffer(0.6)
    cuts = sh.union_all([fixed.geometries[i] & clip for i in indices]).buffer(0.25)
    return line - cuts


def panels(mapped, bounds, obstacles, audit):
    """Trim mapped panels to clear ground. Earlier surveyed alignments win ties."""
    fixed = sh.STRtree(obstacles)
    reserved = []
    counts = Counter()
    for kind, line, height, source in mapped:
        if kind not in ("wall", "fence") or not math.isfinite(height) or height <= 0:
            raise ValueError("Invalid mapped barrier")
        line = sh.intersection(line, bounds)
        if line.length < 0.01:
            continue
        original = line
        for previous, other, ref in reserved:
            if not line.intersects(other):
                continue
            overlap = line.intersection(other)
            if overlap.length < 0.01:
                continue
            if previous != kind:
                audit.record(
                    "review",
                    "boundary.conflict",
                    overlap.representative_point().coords[0],
                    "Kept first mapped barrier.",
                    source=source,
                    retained=ref,
                )
            line = line - other
        reserved.append((kind, line, source))
        clear = _clear_panel(line, fixed)
        if clear.length < original.length - 0.001:
            audit.record(
                "repaired",
                "boundary.clearance",
                (original - clear).representative_point().coords[0],
                "Trimmed obstructions or duplicate boundaries.",
                source=source,
                removed_m=round(original.length - clear.length, 3),
            )
        for panel in rail_panels(clear, sh.GeometryCollection(), 2):
            counts[kind] += 1
            yield kind, panel, height
    audit.metrics["boundary_panels"] = dict(counts)


def row_sites(rows, ground, surface):
    """Sample mapped tree rows at metre stations for the shared crown filter."""
    depth, width = ground.shape
    for line in rows:
        for part in sh.get_parts(line & sh.box(0, 0, width - 1, depth - 1)):
            if part.geom_type != "LineString":
                continue
            for pt in sh.line_interpolate_point(part, np.arange(0, part.length, 1.0)):
                x, z = int(pt.x), int(pt.y)
                if 4 <= surface[z, x] - ground[z, x] < 34:
                    yield x, z


def _connected_shrubs(retained, counts):
    """Drop isolated fragments and count the retained hedge samples."""
    # Preserve the ends of runs, but discard isolated shrubs and pairs left by cuts.
    if retained:
        points = sh.points(np.asarray(retained)[:, :2])
        ids, neighbours = sh.STRtree(points).query(
            points, predicate="dwithin", distance=1.2
        )
        middle = np.bincount(ids) >= 3  # Two neighbours plus the point itself.
        keep = np.zeros(len(points), dtype=bool)
        keep[neighbours[middle[ids]]] = True
        for valid, site in zip(keep, retained):
            if valid:
                counts["hedge"] += 1
                yield site
            else:
                counts["trimmed_fragments"] += 1


def plantings(candidates, occupied, blocked, eligible, audit):
    """Reserve hedge samples away from existing trunks, masks and earlier samples."""
    depth, width = blocked.shape
    if (
        eligible.shape != (depth * 2, width * 2)
        or eligible.dtype != np.bool_
        or blocked.dtype != np.bool_
    ):
        raise ValueError("Expected metre exclusions and half-metre eligibility")
    counts = Counter()
    locations = {}
    retained = []

    def reserve(x, z, radius):
        locations.setdefault((int(x // 2), int(z // 2)), []).append((x, z, radius))

    for x, z in occupied:
        reserve(x, z, 1.5)
    for x, z, height in candidates:
        x, z = round(float(x), 3), round(float(z), 3)
        if not (1 <= x < width - 1 and 1 <= z < depth - 1 and 0.6 <= height <= 3):
            counts["invalid"] += 1
            continue
        if blocked[int(z), int(x)] or not eligible[int(z * 2), int(x * 2)]:
            counts["blocked"] += 1
            continue
        near = (
            p
            for i in range(int(x // 2) - 1, int(x // 2) + 2)
            for j in range(int(z // 2) - 1, int(z // 2) + 2)
            for p in locations.get((i, j), ())
        )
        if any(math.hypot(x - u, z - v) < radius for u, v, radius in near):
            counts["duplicate_or_close"] += 1
            continue
        reserve(x, z, 0.6)
        retained.append((x, z, height))
    yield from _connected_shrubs(retained, counts)
    audit.metrics["boundary_vegetation"] = dict(counts)
