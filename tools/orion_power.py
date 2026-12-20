"""Fit surveyed distribution equipment in local east/south metres."""

from collections import Counter, defaultdict

import numpy as np
import shapely as sh
from shapely.ops import nearest_points

from orion_environment import Record, SIZES, frame, terrain_levels


def _arm(directions):
    """Use the dominant unoriented route direction even at a bend."""
    if not directions:
        return np.array([1.0, 0.0])
    matrix = np.asarray(directions)
    along = np.linalg.eigh(matrix.T @ matrix)[1][:, -1]
    return np.array([-along[1], along[0]])


def _height(point, surface, ground, fallback):
    """Accept isolated metre-grid peaks, excluding broad canopy and roofs."""
    x, z = map(int, point)
    if min(x, z, ground.shape[1] - x, ground.shape[0] - z) < 4:
        return fallback
    window = np.s_[z - 3 : z + 4, x - 3 : x + 4]
    above = surface[window] - ground[window]
    peak = above[2:5, 2:5].max()
    if 8 <= peak <= 15 and (above > peak - 2).sum() <= 4:
        return float(peak)
    return fallback


def _stations_along_wire(first, last):
    """Include each grid and diagonal crossing of the triangular terrain mesh."""
    stations = [np.linspace(0, 1, int(np.ceil(np.linalg.norm(last - first))) + 1)]
    for axis in ((1, 0), (0, 1), (1, -1)):
        start, end = first @ axis, last @ axis
        if start == end:
            continue
        low, high = sorted((start, end))
        crossings = np.arange(np.floor(low) + 1, high)
        stations.append((crossings - start) / (end - start))
    return np.unique(np.concatenate(stations))


def distribution(
    poles, routes, sites, ground, surface, blocked, audit, *, default_height, roads=None
):
    """Build a deduplicated support graph and fit visible utility sites.

    Poles map source keys to (XZ, mounted transformer). Routes contain ordered
    source keys. Never bridge missing poles or connect by spatial proximity.
    """
    if (
        ground.ndim != 2
        or surface.shape != ground.shape
        or not 6 <= default_height <= 18
    ):
        raise ValueError("Invalid power survey")
    depth, width = ground.shape
    limits = sh.box(1, 1, width - 1.01, depth - 1.01)
    exclusions = sh.STRtree(blocked)
    rows = []
    occupied = []

    def clear(shape):
        return (
            limits.covers(shape)
            and not exclusions.query(shape, predicate="intersects").size
            and not any(shape.intersects(other) for other in occupied)
        )

    def review(source, point, reason):
        audit.record("review", "power.equipment", point, reason, source=source)

    directions = defaultdict(list)
    spans = {}
    for source, refs in routes:
        for a, b in zip(refs, refs[1:]):
            if a not in poles or b not in poles or a == b:
                continue
            key = tuple(sorted((a, b)))
            if key in spans:
                continue
            delta = np.subtract(poles[b][0], poles[a][0])
            length = np.linalg.norm(delta)
            if not 2 <= length <= 300:
                if limits.contains(sh.Point(poles[a][0])):
                    review(source, poles[a][0], "Unsupported span length.")
                continue
            directions[a].append(delta / length)
            directions[b].append(delta / length)
            spans[key] = source, a, b

    supports = {}
    for source, (point, mounted) in poles.items():
        if not limits.contains(sh.Point(point)):
            continue
        arm = _arm(directions[source])
        height = _height(point, surface, ground, default_height)
        kind = "pole_transformer" if mounted else "pole"
        record = Record(kind, (*point, *arm, 2.4, height), "mapped", source)
        if not clear(record.shape) or not limits.covers(sh.Point(point).buffer(1.21)):
            review(source, point, "Pole conflicts with reserved ground or map edge.")
            continue
        occupied.append(record.shape)
        supports[source] = record
        rows.append(record)

    for source, a, b in spans.values():
        if a not in supports or b not in supports:
            continue
        start, end = supports[a], supports[b]
        heights = (start.values[-1], end.values[-1])
        ends = np.array([start.centre, end.centre])
        length = np.linalg.norm(ends[1] - ends[0])
        levels = terrain_levels(ground, ends) + heights
        sag = min(length * 0.025, 3)
        arms = np.array([start.values[2:4], end.values[2:4]])
        if arms[0] @ arms[1] < 0:
            arms[1] *= -1
        for offset in (-1, 0, 1):
            first, last = ends + offset * arms
            t = _stations_along_wire(first, last)
            chord = levels[0] * (1 - t) + levels[1] * t
            points = first + t[:, None] * (last - first)
            # Leave a few centimetres for quantised ground in the host.
            margin = chord - terrain_levels(ground, points) - 4.55
            if margin.min() <= 0:
                sag = 0
                break
            interior = t[1:-1]
            sag = min(sag, np.min(margin[1:-1] / (4 * interior * (1 - interior))))
        if sag < 0.03:
            review(source, ends.mean(axis=0), "Low span omitted over rising terrain.")
            continue
        rows.append(
            Record("conductor", (*start.centre, *end.centre, sag, 3), "mapped", source)
        )

    _stations(sites, roads, clear, occupied, rows, review, limits)
    audit.metrics["electricity"] = dict(Counter(row.kind for row in rows))
    return rows


def _stations(sites, roads, clear, occupied, rows, review, limits):
    """Share mapped yards with their transformer, respecting existing enclosures."""
    yards = []
    units = []
    for source, kind, shape in sites:
        if not limits.intersects(shape):
            continue
        if shape.geom_type == "Polygon":
            if not shape.is_valid or not limits.covers(shape) or shape.area < 4:
                review(source, shape.centroid.coords[0], "Unusable station outline.")
                continue
            yards.append((source, shape))
        else:
            units.append((source, kind, shape))
    for source, yard in yards:
        if not any(yard.covers(point) for _, _, point in units):
            units.append((source, "substation", yard.representative_point()))
    for source, kind, point in units:
        owners = [yard for _, yard in yards if yard.covers(point)]
        centre = point.coords[0]
        if len(owners) > 1:
            review(source, centre, "Ambiguous station ownership.")
            continue
        axis = (1, 0)
        if owners:
            (x, z), _, _ = frame(owners[0])
            axis = (-z, x)
        elif roads is not None and not roads.is_empty:
            delta = np.subtract(nearest_points(point, roads)[1].coords[0], centre)
            if np.linalg.norm(delta) > 0.1:
                axis = np.array([delta[1], -delta[0]]) / np.linalg.norm(delta)
        row = Record(kind, (*centre, *axis, *SIZES[kind]), "mapped", source)
        if not clear(row.shape) or (owners and not owners[0].covers(row.shape)):
            review(
                source,
                centre,
                "Equipment enclosed by existing geometry or insufficient space.",
            )
            continue
        occupied.append(row.shape)
        rows.append(row)

    for source, yard in yards:
        ring = list(yard.exterior.coords)
        edges = []
        for a, b in zip(ring, ring[1:]):
            line = sh.LineString([a, b])
            if line.length < 0.3 or not clear(line.buffer(0.08, cap_style="flat")):
                review(
                    source,
                    line.centroid.coords[0],
                    "Reserved or short station edge left open.",
                )
                continue
            edges.append(line)
        eligible = [edge for edge in edges if edge.length >= 2]
        gate = min(
            eligible,
            key=lambda e: (
                e.centroid.distance(roads) if roads is not None else -e.length
            ),
            default=None,
        )
        for edge in edges:
            a, b = edge.coords
            axis = np.subtract(b, a) / edge.length

            def panel(kind, start, end):
                centre = np.add(a, axis * ((start + end) / 2))
                rows.append(
                    Record(
                        kind, (*centre, *axis, end - start, 0.15), "inferred", source
                    )
                )

            if edge is gate:
                side = max(0, (edge.length - 3) / 2)
                if side < 0.3:
                    side = 0
                panel("service_gate", side, edge.length - side)
                if side:
                    panel("palisade", 0, side)
                    panel("palisade", edge.length - side, edge.length)
            else:
                panel("palisade", 0, edge.length)


def _equipment_samples(rows, ground, clearance):
    """Cover the rendered equipment with overlapping spheres in east/south/up."""
    supports = {}
    samples = []

    def segment(a, b, radius):
        # Each centreline point is within 10 cm of a sample. Include another
        # centimetre for file precision and the host's centimetre terrain.
        count = max(1, int(np.ceil(np.linalg.norm(b - a) / 0.2)))
        samples.extend(
            (*point, radius + 0.11) for point in np.linspace(a, b, count + 1)
        )

    for row in rows:
        if row.kind not in ("pole", "pole_transformer", "transformer", "substation"):
            continue
        point = np.array(row.centre)
        arm = np.array(row.values[2:4])
        front = np.array([-arm[1], arm[0]])
        base = terrain_levels(ground, point[None])[0]
        if row.kind in ("pole", "pole_transformer"):
            level = base + row.values[-1]
            supports[row.centre] = arm, level
            segment(np.r_[point, base], np.r_[point, level], 0.14)
            segment(
                np.r_[point - arm, level - 0.34],
                np.r_[point + arm, level - 0.34],
                clearance + 0.085,
            )
            if row.kind == "pole":
                continue
            point = point + front * 0.54
            base = level - 3.2
            for side in (-1, 0, 1):
                segment(
                    np.r_[point + side * 0.38 * arm, base + 1.36],
                    np.r_[point + side * arm - front * 0.54, level],
                    clearance + 0.02,
                )
        elif row.kind == "substation":
            # Enclosed switchgear has no exposed terminals.
            segment(np.r_[point, base], np.r_[point, base + 1.94], 1.45)
            continue
        else:
            base += 0.18
        segment(np.r_[point, base - 0.1], np.r_[point, base + 1.02], 1.0)
        segment(
            np.r_[point - 0.38 * arm, base + 1.02],
            np.r_[point + 0.38 * arm, base + 1.02],
            clearance + 0.085,
        )

    for row in rows:
        if row.kind != "conductor":
            continue
        start, end = row.centre, row.values[2:4]
        first, low = supports[start]
        last, high = supports[end]
        if first @ last < 0:
            last = -last
        # Match Facility::mesh, including chord interpolation between bends.
        steps = 2 * max(3, int(np.ceil(np.linalg.norm(np.subtract(start, end)) / 10)))
        t = np.linspace(0, 1, steps + 1)
        levels = low + (high - low) * t - 4 * row.values[4] * t * (1 - t)
        for side in (-1, 0, 1):
            path = np.column_stack(
                (
                    np.linspace(start + side * first, end + side * last, steps + 1),
                    levels,
                )
            )
            for a, b in zip(path, path[1:]):
                segment(a, b, clearance + 0.018)
    return np.asarray(samples)


def clear_crowns(crowns, rows, ground, audit, *, clearance, reach):
    """Limit inferred tree tops in metres using a monotone swept-radius function.

    Each input is east, south, ground and top. Preserve clear heights exactly.
    Return None and a review item when even a 1.5 m crown cannot fit.
    """
    if not np.isfinite(clearance) or clearance <= 0:
        raise ValueError("Expected a positive equipment clearance")
    samples = _equipment_samples(rows, ground, clearance)
    if not len(samples) or not len(crowns):
        return [top for _, _, _, top in crowns]
    index = sh.STRtree(sh.points(samples[:, :2]))
    search = max(reach(top - base) for _, _, base, top in crowns) + samples[:, 3].max()
    candidates = defaultdict(list)
    tree, sample = index.query(
        sh.points(np.asarray(crowns)[:, :2]), predicate="dwithin", distance=search
    )
    for i, j in zip(tree, sample):
        candidates[i].append(j)

    result = []
    for i, (x, z, base, top) in enumerate(crowns):
        if i not in candidates:
            result.append(top)
            continue
        nearby = samples[candidates[i]]
        distances = np.linalg.norm(nearby[:, :2] - (x, z), axis=1)

        def fits(height):
            horizontal = np.maximum(0, distances - reach(height))
            vertical = np.maximum(
                0, np.maximum(base - 1 - nearby[:, 2], nearby[:, 2] - base - height)
            )
            return np.all(horizontal**2 + vertical**2 >= nearby[:, 3] ** 2)

        if fits(top - base):
            result.append(top)
        elif top - base < 1.5 or not fits(1.5):
            result.append(None)
            audit.record(
                "review",
                "tree.power",
                (x, z),
                "No viable inferred crown at electrical equipment. Check surface return.",
                height_m=top - base,
            )
        else:
            low, high = 1.5, top - base
            for _ in range(16):
                mid = (low + high) / 2
                if fits(mid):
                    low = mid
                else:
                    high = mid
            limit = np.floor((base + low) * 1000) / 1000
            result.append(float(limit))
            audit.record(
                "repaired",
                "tree.power",
                (x, z),
                "Limited inferred crown for electrical clearance.",
                before=float(top),
                after=float(limit),
            )
    audit.metrics["power_crowns"] = dict(
        checked=len(crowns),
        omitted=result.count(None),
        trimmed=sum(
            int(level is not None and level < row[3])
            for level, row in zip(result, crowns)
        ),
    )
    return result


def transmission(towers, routes, profiles, bounds):
    """Keep consecutive surveyed tower pairs whose span intersects the scene.

    Profiles map kV to estimated (height, arm reach) in metres. Preserve full
    endpoints for sag and clip the finished conductors in the mesh builder.
    """
    area = sh.box(*bounds)
    supports, spans = {}, {}
    for source, refs, voltage, strands in routes:
        height, reach = profiles[voltage]
        for a, b in zip(refs, refs[1:]):
            if a == b or a not in towers or b not in towers:
                continue
            line = sh.LineString([towers[a][:2], towers[b][:2]])
            if not line.intersects(area):
                continue
            key = tuple(sorted((a, b)))
            if key in spans:
                if spans[key][4:6] != (voltage, strands):
                    raise ValueError(f"Conflicting transmission span {key}")
                continue
            for ref in (a, b):
                x, z, measured = towers[ref]
                if ref not in supports or supports[ref][-1] < reach:
                    supports[ref] = ("T", ref, x, z, measured or height, reach)
            # Estimate a midspan drop, bounded by the lower tower's headroom.
            lower = min(supports[a][-2], supports[b][-2])
            sag = min(.035 * line.length, lower * .24)
            spans[key] = ("S", source, a, b, voltage, strands, round(sag, 3))
    return [*supports.values(), *spans.values()]
