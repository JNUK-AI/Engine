"""Fit one roof profile to a projected footprint and its surface returns."""

import numpy as np
import shapely as sh
from shapely.ops import split


def profile(poly, shape, samples, level, ground):
    """Return ridge centre, cross-slope axis, half span, pitch and eave height."""
    corners = np.asarray(poly.oriented_envelope.exterior.coords)
    edges = np.diff(corners, axis=0)
    lengths = np.linalg.norm(edges, axis=1)
    i = lengths.argmin()
    half = lengths[i] / 2
    axis = edges[i] / lengths[i]
    centre = corners[:-1].mean(axis=0)
    flat = centre, axis, half, 0, level

    # A single ridge is a poor model for deep wings and enclosed courtyards.
    if (
        shape == "flat"
        or poly.interiors
        or poly.area < 16
        or half < 1.2
        or half > 12
        or poly.area < 0.62 * lengths[0] * lengths[1]
    ):
        return flat

    low, high = np.percentile(samples, (20, 85))
    # Ignore isolated high returns. Avoid fitting a pitched silhouette
    # to a well sampled, nearly level roof unless explicitly mapped.
    if high - low < 0.65 and len(samples) >= 15 and shape != "gabled":
        return flat
    rise = np.clip((high - low) / 0.65, 0.32 * half, min(4.5, 0.8 * half))
    # The imported level is the 65th percentile or a fallback height.
    eaves = max(ground + 2.2, level - 0.60 * rise)
    if eaves >= level:
        return flat
    return centre, axis, half, rise / half, eaves


def _wing_splits(poly, points):
    """Score two viable wings cut at a reflex corner."""

    for i, point in enumerate(points):
        a = points[i - 1] - point
        b = points[(i + 1) % len(points)] - point
        if a[0] * b[1] - a[1] * b[0] <= 0:
            continue
        for edge in (a, b):
            length = np.linalg.norm(edge)
            if length < 2.5:
                continue
            direction = edge / length
            # Begin just outside the notch. Splitting along the wall itself
            # can coincide with the boundary, so cut from the corner inward.
            cutter = sh.LineString([point, point - direction * (poly.length + 1)])
            parts = split(poly, cutter).geoms
            if len(parts) != 2:
                continue
            boxes = [p.oriented_envelope for p in parts]
            if any(
                p.area < 28 or box.minimum_clearance < 3.2
                for p, box in zip(parts, boxes)
            ):
                continue
            score = (
                sum(p.area**2 / box.area for p, box in zip(parts, boxes)) / poly.area
            )
            # Prefer retaining the longest run of the main ridge on a tie.
            score += 0.005 * max(p.area for p in parts) / poly.area

            yield score, parts


def _bridge_wings(bridge, depth, poly, best):
    """Accept recursive cuts only when the combined fill improves."""

    if bridge:
        pieces = [piece for part in bridge[1] for piece in _wings(part, depth + 1)]
        if sum(p.area**2 / p.oriented_envelope.area for p in pieces) / poly.area > best:
            return pieces

    return None


def _wings(poly, depth=0):
    """Extend walls at reflex corners when two substantially better boxes result."""
    fill = poly.area / poly.oriented_envelope.area
    if depth >= 3 or poly.area < 70 or fill > 0.89:
        return [poly]
    simple = sh.orient_polygons(poly.simplify(0.45))
    points = np.asarray(simple.exterior.coords)[:-1]
    best, pair = fill + 0.08, None
    bridge = None
    for score, parts in _wing_splits(poly, points):
        # A U-shaped footprint may need a second cut before the
        # rectangular fit improves substantially.
        if fill < 0.78 and score > fill + 0.015 and (not bridge or score > bridge[0]):
            bridge = (score, list(parts))
        if score > best:
            best, pair = score, list(parts)
    if pair is None:
        return _bridge_wings(bridge, depth, poly, best) or [poly]
    return [piece for part in pair for piece in _wings(part, depth + 1)]


def _step_cuts(levels):
    """Find separated steps with sustained levels on both sides."""
    bins = len(levels)
    candidates = []
    for i in range(3, bins - 2):
        left, right = levels[i - 3 : i], levels[i : i + 3]
        before, after = np.median(left), np.median(right)
        change = abs(after - before)
        if (
            0.85 <= change <= 4
            and abs(left[-1] - right[0]) >= change * 0.55
            and max(np.ptp(left), np.ptp(right)) < change * 0.8
        ):
            candidates.append((change, i))
    cuts = []
    for _, i in sorted(candidates, reverse=True):
        if all(abs(i - k) >= 3 for k in cuts):
            cuts.append(i)

    return cuts


def _ridge_levels(fit, samples, along, span):
    """Estimate height bands after removing the gable slope."""
    points, heights = samples
    centre, axis, half, slope, _ = fit
    local = points - centre
    x, y = local @ along, abs(local @ axis)
    # Detrend the gable so different numbers of samples near the eaves
    # do not masquerade as steps. Discard the outermost facade returns.
    bins = int(span / 1.5)
    step = span / bins
    ids = np.floor((x + span / 2) / step).astype(int)
    levels = np.full(bins, np.nan)
    for i in range(bins):
        mask = (ids == i) & (y < half * 0.78)
        if mask.sum() >= 3:
            levels[i] = np.median(heights[mask] + y[mask] * slope)

    return levels, bins, step


def _terrace(poly, fit, points, heights):
    """Find sustained roof steps along a row, keeping its common cross-section."""
    centre, axis, half, slope, eave = fit
    along = np.array([-axis[1], axis[0]])
    span = np.ptp(np.asarray(poly.exterior.coords) @ along)
    if (
        not slope
        or span < max(16, 4 * half)
        or half > 8
        or poly.area < 0.80 * span * 2 * half
    ):
        return [(poly, fit)]
    levels, bins, step = _ridge_levels(fit, (points, heights), along, span)
    cuts = _step_cuts(levels)
    if not cuts:
        return [(poly, fit)]
    parts = [poly]
    for i in sorted(cuts):
        mid = centre + along * (i * step - span / 2)
        line = sh.LineString([mid - axis * (half + 1), mid + axis * (half + 1)])
        parts = [piece for part in parts for piece in split(part, line).geoms]
    if len(parts) != len(cuts) + 1:
        return [(poly, fit)]
    result = []
    reference = np.nanmedian(levels)
    for part in parts:
        mid = (np.asarray(part.representative_point().coords)[0] - centre) @ along
        stops = [0, *sorted(cuts), bins]
        pos = np.searchsorted(stops, (mid + span / 2) / step)
        band = levels[stops[pos - 1] : stops[pos]]
        if part.area < 20 or np.isfinite(band).sum() < 3:
            return [(poly, fit)]
        result.append((part, (*fit[:4], eave + np.nanmedian(band) - reference)))
    return result


def _meets_valley(main, wing, seam):
    """Require near-perpendicular pitches meeting on a shared eave."""
    _, (_, axis, _, slope, level) = main
    _, (_, normal, width, pitch, eave) = wing
    if (
        not slope
        or not pitch
        or abs(axis @ normal) > 0.15
        or seam.geom_type != "LineString"
        or seam.length < 1.7 * width
        or abs(eave - level) > 1.2
    ):
        return False

    return True


def _valley(main, wing):
    """Extend a perpendicular wing into the main slope to their ridge intersection."""
    body, (centre, axis, half, slope, level) = main
    end, (_, normal, _, pitch, _) = wing
    seam = body.boundary & end.boundary
    if not _meets_valley(main, wing, seam):
        return main, wing
    a, b = np.asarray(seam.coords)[[0, -1]]
    mid = (a + b) / 2
    normal = (a - b) / np.linalg.norm(a - b)
    if abs(normal @ axis) > 0.06:
        return main, wing
    inward = np.array([-normal[1], normal[0]])
    if inward @ (centre - mid) < 0:
        inward = -inward
    span = np.linalg.norm(a - b) / 2
    offset = abs((mid - centre) @ axis)
    pitch = min(pitch, slope * offset / span)
    if (
        abs(offset - half) > 0.25
        or pitch < 0.3
        or np.max(abs((np.asarray(end.exterior.coords) - mid) @ normal)) > span + 0.15
    ):
        return main, wing
    peak = mid + inward * (span * pitch / (slope * abs(inward @ axis)))
    extension = sh.Polygon([a, b, peak])
    if not body.covers(extension):
        return main, wing
    rest, joined = body - extension, end | extension
    if any(part.geom_type != "Polygon" or part.interiors for part in (rest, joined)):
        return main, wing
    return (rest, main[1]), (joined, (mid, normal, span, pitch, level))


def sections(poly, shape, samples, level, ground):
    """Fit connected roof sections. Preserve the previous profile on weak evidence."""
    points, heights = samples
    original = profile(poly, shape, heights, level, ground)
    fallback = [(poly, original)]
    if (
        poly.interiors
        or shape == "flat"
        or poly.area < 65
        or len(points) < 35
        or np.ptp(np.percentile(heights, (20, 85))) < 0.65
    ):
        return fallback
    parts = _wings(poly)
    if len(parts) == 1:
        return _terrace(poly, original, points, heights)
    result = []
    for part in sorted(parts, key=lambda p: -p.area):
        keep = sh.contains_xy(part, *points.T)
        sample = heights[keep]
        if len(sample) < 15:
            return fallback
        top = np.percentile(sample, 65)
        if abs(top - level) > 5 or top < ground + 1.8:
            return fallback
        fit = profile(part, shape, sample, top, ground)
        result.append((part, fit))
    if len(result) == 2:
        result = list(_valley(*result))
    return result


def layout(poly, shape, samples, level, ground):
    """Node the sections together so every internal edge has two matching sides."""
    _, heights = samples
    fits = sections(poly, shape, samples, level, ground)
    if len(fits) == 1:
        return [(poly, fits[0][1], set())]
    fallback = [(poly, profile(poly, shape, heights, level, ground), set())]
    return _paired_cells(fits, fallback)


def _pitch_estimates(sides, distance, heights, half):
    """Estimate each slope from interior and exterior sample bands."""

    estimates = []
    for mask in sides:
        inner = mask & (distance < 0.4 * half)
        outer = mask & (distance >= 0.4 * half)
        if min(inner.sum(), outer.sum()) < 3 or not np.isfinite(heights[mask]).all():
            return None
        run = np.median(distance[outer]) - np.median(distance[inner])
        if run < 1:
            return None
        estimates.append((np.median(heights[inner]) - np.median(heights[outer])) / run)

    return estimates


def _common_pitch(sides, distance, heights, fit, ground):
    """Refit one cross-section when both slopes improve across the row."""
    half, slope, eave = fit
    original = slope, eave
    estimates = _pitch_estimates(sides, distance, heights, half)
    if not estimates:
        return original
    pitch = np.median(estimates)
    if not 0.25 <= pitch <= 0.8 or half * pitch > 4.5 or np.ptp(estimates) > 0.25:
        return original
    ridge = heights + distance * pitch
    peak = np.median(ridge[np.logical_or.reduce(sides)])
    level = peak - half * pitch
    if level < ground + 2.2 or abs(level - eave) > 1.5:
        return original
    for mask in sides:
        old = heights[mask] + distance[mask] * slope
        new = ridge[mask]
        if (
            np.median(abs(new - np.median(new))) >= np.median(abs(old - np.median(old)))
            or np.median(abs(new - peak)) > 0.55
        ):
            return original
    return pitch, level


def _owners(poly, sites, plots, centre, along):
    """Order unique interior plot matches along the ridge."""

    owners = []
    for site in sites:
        hits = plots.query(site, predicate="intersects")
        if len(hits) != 1 or not poly.contains(site):
            return []
        plot = plots.geometries[hits[0]]
        if not plot.is_valid or not plot.contains(site):
            return []
        owners.append(((np.array(site.coords[0]) - centre) @ along, plot))
    owners.sort(key=lambda item: item[0])

    return owners


def _party_walls(poly, fit, along, owners):
    """Project transverse plot joins into accepted ridge stations."""
    centre, axis, half = fit[:3]
    span = (np.asarray(poly.exterior.coords) - centre) @ along
    stops = [span.min()]
    for (left, a), (right, b) in zip(owners, owners[1:]):
        if right - left < 3 or (a & b & poly).area > 0.01:
            return []
        edge = sh.line_merge(a.boundary & b.boundary & poly)
        if edge.geom_type != "LineString" or edge.is_empty:
            return []
        offsets = np.asarray(edge.coords) - centre
        stations = offsets @ along
        cut = (stations.min() + stations.max()) / 2
        if (
            np.ptp(offsets @ axis) < 1.7 * half
            or np.ptp(stations) > 0.75
            or not left + 1 <= cut <= right - 1
        ):
            return []
        stops.append(cut)
    stops.append(span.max())
    if min(np.diff(stops)) < 3.5 or max(np.diff(stops)) > 14:
        return []

    return stops


def _split_row(poly, fit, along, stops, owners):
    """Check each split cell against its owner."""
    centre, axis, half = fit[:3]
    cells = [poly]
    for cut in stops[1:-1]:
        mid = centre + along * cut
        line = sh.LineString([mid - axis * (half + 1), mid + axis * (half + 1)])
        cells = [piece for cell in cells for piece in split(cell, line).geoms]
    if len(cells) != len(owners):
        return []
    cells.sort(key=lambda cell: np.array(cell.centroid.coords[0]) @ along)
    for cell, (_, plot) in zip(cells, owners):
        if cell.area < 20 or (cell & plot).area < 0.85 * cell.area:
            return []

    return cells


def _row_levels(fit, along, stops, samples, ground):
    """Accept relative level changes supported by both slopes."""
    points, heights = samples
    centre, axis, half, slope, eave = fit
    # Remove the common pitch. Both slopes must independently support the
    # same step across the join. Weak evidence keeps the continuous roof.
    x, y = (points - centre) @ along, (points - centre) @ axis
    sides = []
    for start, end in zip(stops, stops[1:]):
        inside = (x > start + 0.4) & (x < end - 0.4) & (abs(y) < 0.8 * half)
        sides.extend(inside & (y * sign > 0) for sign in (-1, 1))
    slope, eave = _common_pitch(sides, abs(y), heights, (half, slope, eave), ground)
    ridge = heights + abs(y) * slope
    bands = []
    for mask in sides:
        values = ridge[mask]
        if (
            len(values) < 5
            or not np.isfinite(values).all()
            or np.ptp(np.percentile(values, [20, 80])) > 0.8
        ):
            bands = []
            break
        bands.append(np.median(values))
    levels = np.full(len(stops) - 1, float(eave))
    if bands:
        jumps = np.diff(np.reshape(bands, (-1, 2)), axis=0)
        changes = jumps.mean(axis=1)
        supported = (
            (abs(changes) >= 0.85)
            & (abs(changes) <= 4)
            & (np.ptp(jumps, axis=1) <= 0.45)
        )
        offsets = np.r_[0, np.cumsum(np.where(supported, changes, 0))]
        offsets -= np.average(offsets, weights=np.diff(stops))
        if eave + offsets.min() >= ground + 2.2 and np.ptp(offsets) <= 4:
            levels += offsets

    return slope, levels


def property_sections(poly, fit, ownership, samples, ground):
    """Return paired roof cells for a simple row, or [] on ambiguous evidence.

    Sites are independent interior points, plots an STRtree of freehold polygons.
    Project only near-complete transverse joins onto the original ridge. All
    coordinates, surface samples and the ground datum are in local metres.
    """
    sites, plots = ownership
    centre, axis, half, slope, _ = fit
    along = np.array([-axis[1], axis[0]])
    if (
        len(sites) < 2
        or not slope
        or poly.interiors
        or not 2 <= half <= 8
        or poly.area < 0.92 * poly.oriented_envelope.area
    ):
        return []
    owners = _owners(poly, sites, plots, centre, along)
    if not owners:
        return []
    stops = _party_walls(poly, fit, along, owners)
    if not stops:
        return []

    cells = _split_row(poly, fit, along, stops, owners)
    if not cells:
        return []

    slope, levels = _row_levels(fit, along, stops, samples, ground)
    fits = []
    for cell, start, end, level in zip(cells, stops, stops[1:], levels):
        origin = centre + along * ((start + end) / 2)
        fits.append((cell, (origin, axis, half, slope, level)))
    return _paired_cells(fits, [])


def _internal_edges(cell, cells):
    """Collect shared segments in canonical endpoint order."""

    shared = set()
    for other in cells:
        if other is cell:
            continue
        for segment in sh.get_parts(cell.boundary & other.boundary):
            if segment.geom_type == "LineString":
                line = list(segment.coords)
                for a, b in zip(line, line[1:]):
                    shared.add(tuple(sorted((a, b))))

    return shared


def _paired_cells(fits, fallback):
    """Node every section at export precision and pair internal wall runs."""
    lines = sh.union_all([part.boundary for part, _ in fits], grid_size=0.001)
    cells = list(sh.polygonize(sh.get_parts(lines)).geoms)
    if len(cells) != len(fits):
        return fallback
    result = []
    for cell in cells:
        match = [
            fit for part, fit in fits if part.contains(cell.representative_point())
        ]
        if len(match) != 1 or cell.interiors:
            return fallback
        ring = sh.orient_polygons(cell)
        shared = _internal_edges(cell, cells)
        if not shared:
            return fallback
        result.append((ring, match[0], shared))
    return result


def _party_links(buildings):
    """Index long reversed edges between simple roofs."""

    edges = {}
    links = {}
    for index, building in enumerate(buildings):
        if len(building) != 1:
            continue
        poly, fit, _, _, _ = building[0]
        if not fit[3] or not 20 <= poly.area <= 200:
            continue
        coords = list(poly.exterior.coords)
        for a, b in zip(coords, coords[1:]):
            other = edges.get((b, a))
            edges[a, b] = index
            if other is None:
                continue
            delta = np.subtract(b, a)
            length = np.linalg.norm(delta)
            if length < 4:
                continue
            axis = delta / length
            for i, j in ((index, other), (other, index)):
                links.setdefault(i, []).append((j, axis))

    return edges, links


def _row_group(seed, links, seen):
    """Trace connected houses along parallel walls."""

    direction = links[seed][0][1]
    group = set()
    pending = [seed]
    while pending:
        i = pending.pop()
        if i in group or i in seen:
            continue
        group.add(i)
        pending.extend(j for j, axis in links[i] if abs(axis @ direction) > 0.98)

    return group, direction


def _align_row(buildings, group, direction, edges):
    """Fit one cross-section to a coherent run of houses."""

    houses = [buildings[i][0] for i in sorted(group)]
    centres = np.array([fit[0] for _, fit, *_ in houses])
    origin = centres.mean(axis=0)
    # Fit the row through the house centres, keeping the roof cross
    # section parallel to the party walls even on narrow houses.
    _, _, axes = np.linalg.svd(centres - origin, full_matrices=False)
    axis = axes[1]
    if axis @ direction < 0:
        axis = -axis
    if abs(axis @ direction) < 0.96:
        for i in sorted(group):
            yield buildings[i]
        return
    spans = [(np.asarray(p.exterior.coords) - origin) @ axis for p, *_ in houses]
    half = max(np.max(abs(v)) for v in spans)
    if half > 10 or min(np.ptp(v) for v in spans) < half * 1.35:
        for i in sorted(group):
            yield buildings[i]
        return
    ridges = np.array([f[4] + f[2] * f[3] for _, f, *_ in houses])
    rise = min(half * 0.8, 4.5, np.median([f[2] * f[3] for _, f, *_ in houses]))
    if np.ptp(ridges) < 0.6:
        ridges[:] = np.median(ridges)
    row = []
    for (poly, _, _, base, style), ridge in zip(houses, ridges):
        coords = list(poly.exterior.coords)
        shared = {
            tuple(sorted((a, b)))
            for a, b in zip(coords, coords[1:])
            if edges.get((b, a)) in group
        }
        row.append(
            (
                poly,
                (origin, axis, half, rise / half, ridge - rise),
                shared,
                base,
                style,
            )
        )
    yield row


def mapped_rows(buildings):
    """Align runs of separately mapped houses sharing parallel party walls."""
    edges, links = _party_links(buildings)

    seen = set()
    for seed, building in enumerate(buildings):
        if seed in seen:
            continue
        if seed not in links:
            yield building
            continue
        # A terrace continues along one street, never around a corner.
        group, direction = _row_group(seed, links, seen)
        if len(group) < 3:
            seen.add(seed)
            yield building
            continue
        seen.update(group)
        yield from _align_row(buildings, group, direction, edges)


def approach_distance(start, outward, streets, reach, structures=None):
    """Return nearest unobstructed path distance in metres or reach on a miss."""
    nearest = reach
    ray = sh.LineString([start, start + reach * outward])
    for i in streets.query(ray, predicate="intersects"):
        distance = sh.Point(start).distance(ray & streets.geometries[i])
        if 0.1 < distance < nearest:
            if structures is not None:
                path = sh.LineString(
                    [start + 0.05 * outward, start + distance * outward]
                )
                if structures.query(path, predicate="intersects").size:
                    continue
            nearest = distance
    return nearest


def frontage(cell, roof, streets, reach, structures=None):
    """Choose a non-shared eave with a clear outward ray to a street in metres."""
    axis, shared = roof
    best = None
    nearest = reach
    ring = list(sh.orient_polygons(cell).exterior.coords)
    for a, b in zip(ring, ring[1:]):
        edge = tuple(sorted((a, b)))
        direction = np.subtract(b, a)
        length = np.linalg.norm(direction)
        if edge in shared or length < 3.5 or abs(direction @ axis) > 0.25 * length:
            continue
        mid = np.add(a, b) / 2
        outward = np.array([direction[1], -direction[0]]) / length
        distance = approach_distance(mid, outward, streets, nearest, structures)
        if distance < nearest:
            nearest = distance
            best = edge
    return best
