"""Reconcile projected outlines and fit buildings to local metre grids."""

from __future__ import annotations

from typing import NamedTuple
from dataclasses import dataclass

import numpy as np
import shapely as sh

from orion_roofs import approach_distance, layout


def polygons(shape):
    """Yield oriented polygon components, dropping slivers."""
    if shape.geom_type == "Polygon":
        if shape.area > 0.01:
            yield sh.orient_polygons(shape)
    elif hasattr(shape, "geoms"):
        for part in shape.geoms:
            yield from polygons(part)


def samples(shape, grid_shape):
    """Return north-first row and column indices inside a footprint."""
    depth, width = grid_shape
    x, z, right, bottom = shape.bounds
    rows, cols = np.mgrid[
        max(0, int(z)) : min(depth, int(bottom) + 1),
        max(0, int(x)) : min(width, int(right) + 1),
    ]
    mask = sh.contains_xy(shape, cols + 0.5, rows + 0.5)
    return rows[mask], cols[mask]


def _directions(line):
    points = list(line.coords)
    for seq in (points, points[::-1]):
        start = seq[0]
        for other in seq[1:]:
            if other != start:
                vector = np.subtract(other, start)
                yield start, vector / np.linalg.norm(vector)
                break


def _tips(end, axis, walks):
    # Flat-ended walk strips leave a triangular spike on the outside
    # of a bend. Match only actual end vertices on the same side.
    for walk in walks:
        if walk.distance(sh.Point(end)) > 1e-6:
            continue
        for vertex in sh.get_coordinates(walk):
            offset = vertex - end
            if abs(offset @ axis) < 1e-6 and np.linalg.norm(offset) > 1e-6:
                yield tuple(vertex)


def _join_edges(end, edges, axis, walks):
    """Connect matching sides of incident strips at one portal."""

    for a in sorted(edges):
        for b in sorted(set(_tips(end, axis, walks))):
            if np.subtract(a, end) @ np.subtract(b, end) > 0:
                join = sh.Polygon([end, a, b])
                if join.area > 1e-6:
                    yield join


def _mouths(line, walks, portals, reach, joins):
    """Reserve open approaches aligned with covered routes."""

    mouths = []
    for end, axis in _directions(line):
        for other, edges in portals.get(end, ()):
            if axis @ other >= -0.866:
                continue
            mouths.append(sh.Point(end).buffer(reach))
            joins.extend(_join_edges(end, edges, axis, walks))

    return mouths


def _road_arms(carriageways):
    """Index distinct neighbouring nodes and widths."""

    arms = {}
    roads = {}
    for line, width in carriageways:
        points = list(line.coords)
        for a, b in zip(points, points[1:]):
            if a != b:
                arms.setdefault(a, set()).add(b)
                arms.setdefault(b, set()).add(a)
        roads[line] = width

    return arms, roads


def _portals(routes):
    """Index covered strip tips at both ends."""
    portals = {}
    for line, covered, walks in routes:
        if covered and walks:
            for end, axis in _directions(line):
                portals.setdefault(end, []).append((axis, set(_tips(end, axis, walks))))

    return portals


class WalkingClearance:
    """Resolve edge conflicts against the actual pedestrian surface polygons.

    Each record supplies a ground axis, whether it runs under a building,
    and the walking strips (including the space back to the axis). Preserve
    roofs over passages. At open streets trust a detailed wall unless the
    measured surface is near ground or the walk continues through a portal.
    """

    def __init__(self, routes, elevations, audit, *, reach=15, carriageways=()):
        ground, surface = elevations
        if ground.ndim != 2 or surface.shape != ground.shape or reach <= 0:
            raise ValueError("Expected aligned metre grids and positive reach")
        self.ground, self.surface, self.audit = ground, surface, audit
        routes = list(routes)

        strips = []
        self.priority = []
        self.joins = []
        self.links = []
        self.covered = sh.union_all(
            [walk for _, covered, walks in routes if covered for walk in walks]
        )

        portals = _portals(routes)
        for line, covered, walks in routes:
            mouths = [] if covered else _mouths(line, walks, portals, reach, self.joins)
            for walk in walks:
                if walk.is_empty:
                    continue
                priority = walk if covered else sh.Polygon()
                for mouth in mouths:
                    priority |= walk & mouth
                strips.append(walk)
                self.priority.append(priority)
        self.priority.extend(self.joins)
        self.strips = sh.STRtree(strips + self.joins)

        self._index_corners(carriageways, routes, reach)

    def _index_corners(self, carriageways, routes, reach):
        """Index lane crossings where three or more road arms meet."""

        # Ground carriageways supply full widths. Require a real shared
        # vertex, including T junctions on an unsplit through road.
        arms, roads = _road_arms(carriageways)
        junctions = {}
        for line, covered, walks in routes:
            if covered or line not in roads:
                continue
            for node in line.coords:
                if len(arms.get(node, ())) >= 3:
                    junctions.setdefault(node, {})[line] = walks
        self.corners = {}
        for node, incident in junctions.items():
            limit = sh.Point(node).buffer(reach)
            for line, walks in incident.items():
                others = [
                    w for axis in incident if axis != line for w in incident[axis]
                ]
                if not others:
                    continue
                lane = line.buffer(roads[line] / 2, cap_style="flat") & limit
                crossing = sh.union_all(others) & limit
                for walk in walks:
                    self.corners.setdefault(walk, []).append((lane, crossing))

    def _walk_cuts(self, lower, source):
        """Identify pedestrian strip conflicts supported by survey evidence."""
        cuts = []
        for i in sorted(self.strips.query(lower, predicate="intersects")):
            walk = self.strips.geometries[i]
            for patch in polygons(lower & walk):
                # A continuous conflict across two meeting pavements that
                # also cuts into a lane is stronger than a width estimate
                # alone. Never propagate the cut to a separate wall patch.
                if any(
                    (patch & lane).area > 0.1 and (patch & crossing).area > 0.1
                    for lane, crossing in self.corners.get(walk, ())
                ):
                    cuts.append(patch)
                    continue
                priority = self.priority[i]
                if not priority.is_empty and priority.intersection(patch).area > 0:
                    cuts.append(priority)
                    patch = patch - priority
                if patch.area < 0.1:
                    continue
                rows, cols = samples(patch, self.ground.shape)
                heights = self.surface[rows, cols] - self.ground[rows, cols]
                if len(heights) >= 2 and np.mean(np.abs(heights) < 1.5) > 0.75:
                    cuts.append(patch)
                else:
                    self.audit.record(
                        "review",
                        "building.walk",
                        patch.centroid.coords[0],
                        "Check walking width against surveyed wall",
                        source=source,
                        area_m2=round(patch.area, 2),
                    )

        return cuts

    def resolve(self, outline, passage, source):
        """Keep ambiguous or destructive edits out of the fitted geometry."""
        lower = outline if passage is None else outline - passage

        cuts = self._walk_cuts(lower, source)
        if not cuts:
            return outline, passage
        cut = sh.union_all(cuts)
        remaining = lower - cut
        if remaining.area < lower.area * (0.25 if passage is not None else 0.7) or (
            passage is None and remaining.geom_type != "Polygon"
        ):
            self.audit.record(
                "review",
                "building.walk_extent",
                lower.centroid.coords[0],
                "Check excessive loss or divided footprint",
                source=source,
                area_m2=round(lower.area - remaining.area, 2),
            )
            return outline, passage
        self.audit.record(
            "repaired",
            "building.walk",
            (lower & cut).centroid.coords[0],
            "Reserved pedestrian width",
            source=source,
            area_m2=round(lower.area - remaining.area, 2),
        )
        if passage is not None:
            return outline, passage | cut
        trimmed = sh.orient_polygons(remaining.simplify(0.01))
        for link in polygons((outline - trimmed) & self.covered):
            rows, cols = samples(link, self.ground.shape)
            heights = self.surface[rows, cols] - self.ground[rows, cols]
            if len(heights) >= 2 and np.mean(heights > 3) > 0.75:
                self.links.append((outline, link))
        return trimmed, None

    def connect(self, outline, passage):
        """Keep measured roof over a walk only at a shared covered wall.

        Run after all outlines have been resolved. Limit the added area to
        the passage cut so that the lower obstacle cannot grow.
        """
        if passage is None:
            return outline
        roof = outline
        for neighbour, link in self.links:
            if (outline.boundary & neighbour.boundary).length <= 0:
                continue
            for patch in polygons(link & passage):
                extended = roof | patch
                if extended.geom_type == "Polygon" and not extended.interiors:
                    roof = sh.orient_polygons(extended)
        return roof


class RouteClearance:
    """Reserve ground corridors before fitting roofs or making obstacle grids."""

    def __init__(self, ways):
        self.lines = []
        self.strips = []
        self.covered = []
        for line, radius, covered in ways:
            self.lines.append(line)
            self.strips.append(line.buffer(radius, quad_segs=4, join_style="mitre"))
            self.covered.append(covered)
        self.index = sh.STRtree(self.strips)

    def verify(self, obstacles):
        """Reject building pixels on any in-bounds route at 20 cm intervals."""
        count, hits = self.obstructions(obstacles)
        if len(hits):
            raise ValueError(f"Building blocks a route at {hits[0]}")
        return count

    def obstructions(self, obstacles):
        """Return the in-bounds sample count and all blocked XZ points."""
        if obstacles.ndim != 2 or obstacles.dtype != np.bool_:
            raise ValueError("Expected a boolean half-metre obstacle mask")
        points = sh.get_coordinates(sh.segmentize(self.lines, 0.20))
        cells = np.floor(points * 2).astype(int)
        x, z = cells.T
        inside = (
            (x >= 0) & (z >= 0) & (x < obstacles.shape[1]) & (z < obstacles.shape[0])
        )
        hits = points[inside][obstacles[z[inside], x[inside]]]
        return int(inside.sum()), hits

    def resolve(self, footprint, generalised):
        """Return upper outline and covered cutouts. Preserve detailed mapped
        facades at edge-only conflicts by narrowing the street there instead.
        """
        cuts, passages = [], []
        for i in self.index.query(footprint, predicate="intersects"):
            if self.covered[i] and self.lines[i].intersects(footprint):
                passages.append(self.strips[i])
            elif generalised or self.lines[i].intersects(footprint):
                cuts.append(self.strips[i])
            elif self.lines[i].distance(footprint) < 0.6:
                # Keep the centreline clear even after snapping to cover pixels.
                cuts.append(self.lines[i].buffer(0.65, quad_segs=4))
        if passages:
            # Approaching segments end at the portal. Do not carve their
            # rounded end caps through the roof of the gate or arcade.
            return footprint, sh.union_all(passages + cuts)
        if cuts:
            footprint = (footprint - sh.union_all(cuts)).simplify(0.025)
        return footprint, None


class OutlinePolicy(NamedTuple):
    """Minimum area in square metres, overlap fraction and setback in metres."""

    min_area: float
    overlap_fraction: float
    setback: float


class BuildingOptions(NamedTuple):
    """Roof form, survey percentile, fallback height and clearance in metres, and style."""

    shape: str | None
    percentile: float
    fallback_height: float
    clearance: float
    style: int


class TenantSpacing(NamedTuple):
    """Street search reach and minimum and maximum frontage widths in metres."""

    reach: float = 24
    minimum: float = 3.2
    maximum: float = 10


def additional_outlines(mapped, secondary, bounds, policy: OutlinePolicy):
    """Clip secondary polygons against higher priority footprints in input order."""
    min_area, overlap_fraction, setback = policy
    index = sh.STRtree(mapped)
    for i, footprint in enumerate(secondary):
        for p in polygons(sh.make_valid(footprint) & bounds):
            if p.area < min_area:
                continue
            nearby = index.query(p, predicate="intersects")
            if len(nearby):
                overlap = sh.union_all([mapped[j] for j in nearby])
                if (p & overlap).area > p.area * overlap_fraction:
                    continue
                p = p - overlap.buffer(setback)
            for part in polygons(p):
                if part.area >= min_area:
                    yield part, i


def clear_bridge_wall(audit, wall, axis, spans, source):
    """Trim only inferred wall thickness beside a deck, preserving the surveyed axis."""
    for span in spans:
        if wall.distance(span) >= 0.60:
            continue
        gap = axis.distance(span)
        trial = wall - span.buffer(0.60)
        safe = (
            gap >= 0.70
            and trial.geom_type == "Polygon"
            and not trial.is_empty
            and trial.covers(axis.intersection(wall))
        )
        audit.record(
            "repaired" if safe else "review",
            "bridge.wall",
            sh.shortest_line(span, wall).coords[0],
            (
                "Trimmed inferred wall thickness beside the deck."
                if safe
                else "Check wall and deck alignment."
            ),
            source=source,
            before=float(wall.distance(span)),
            after=float(trial.distance(span) if safe else wall.distance(span)),
        )
        if safe:
            wall = trial
    return wall


def resolve_outlines(
    buildings, clearance, primary_count, *, primary_area, secondary_area
):
    """Preserve source metadata while cutting walls clear of ground routes."""
    for i, (poly, metadata, ref) in enumerate(buildings):
        generalised = i >= primary_count
        outline, passage = clearance.resolve(poly, generalised)
        for piece in polygons(outline):
            if piece.area >= (secondary_area if generalised else primary_area):
                yield piece, metadata, ref, passage


@dataclass
class Building:
    """Roof sections, lower solid, optional passage and height provenance."""

    parts: list
    lower: object
    portal: tuple | None
    measured: bool


def fit_building(poly, passage, ground, surface, options: BuildingOptions):
    """Fit roof and walls in metres, returning None without interior samples.

    Ground and surface grids share the same north-west origin. Raise eaves
    above covered passages while preserving the upper outline and lower cut.
    """
    shape, percentile, fallback_height, clearance, style = options
    if ground.shape != surface.shape or ground.ndim != 2:
        raise ValueError("Expected matching metre grids")
    rows, cols = samples(poly, ground.shape)
    if not rows.size:
        return None
    base = ground[rows, cols]
    heights = surface[rows, cols]
    level = np.median(base)
    roof = np.percentile(heights, percentile)
    measured = bool(level + 1.8 <= roof <= level + 60)
    if not measured:
        roof = level + fallback_height
    lower = poly if passage is None else poly - passage
    parts = layout(
        poly, shape, (np.column_stack((cols + 0.5, rows + 0.5)), heights), roof, level
    )
    bottom = base.min() - 3
    portal = None
    if passage is not None:
        opening = poly & passage
        floor = ground[samples(opening, ground.shape)]
        soffit = (floor.max() if floor.size else level) + clearance
        lift = max(0, soffit + 0.15 - min(fit[-1] for _, fit, _ in parts))
        parts = [
            (part, (*fit[:-1], fit[-1] + lift), shared) for part, fit, shared in parts
        ]
        portal = lower, opening, bottom, soffit
        bottom = soffit
    return Building(
        [(part, fit, shared, bottom, style) for part, fit, shared in parts],
        lower,
        portal,
        measured,
    )


def wall_edges(poly):
    """Yield exterior and courtyard edges surviving millimetre rounding."""
    if poly.geom_type == "MultiPolygon":
        for part in poly.geoms:
            yield from wall_edges(part)
        return
    for ring in [poly.exterior, *poly.interiors]:
        for a, b in zip(ring.coords, list(ring.coords)[1:]):
            if not np.array_equal(np.round(a, 3), np.round(b, 3)):
                yield a, b


def cap_triangles(poly):
    """Triangulate a cap or soffit without collapsed millimetre edges."""
    for tri in sh.constrained_delaunay_triangles(poly).geoms:
        points = np.round(np.asarray(tri.exterior.coords)[:3], 3)
        if len(set(map(tuple, points))) == 3:
            yield points


def retained_station(original, fraction, candidate, tolerance=0.002):
    """Project a wall-relative anchor onto a retained directed subsegment.

    Both endpoints must lie on the original edge to survey rounding precision.
    Require a strict majority so two non-overlapping fragments cannot qualify.
    """
    edge = sh.LineString(original)
    if not 0 < fraction < 1 or not edge.length:
        return None
    start, end = map(sh.Point, candidate)
    if max(edge.distance(start), edge.distance(end)) > tolerance:
        return None
    a, b = (edge.project(p, normalized=True) for p in (start, end))
    if b - a > 0.5 and a < fraction < b:
        return (fraction - a) / (b - a)
    return None


def _facade_labels(evidence, solids, owners, issues):
    """Assign evidence only to unambiguous owners."""
    labels = {}
    for shape, label in evidence:
        hits = []
        for index in solids.query(shape, predicate="intersects"):
            solid = solids.geometries[index]
            if shape.geom_type == "Point" or (
                shape.intersection(solid).area > 0.5 * max(shape.area, solid.area)
            ):
                hits.append(owners[index])
        if len(hits) != 1:
            issues.append((label, shape.centroid.wkt, "unmatched or ambiguous"))
            continue
        labels.setdefault(hits[0], set()).add(label)

    return labels


def facade_plan(buildings, evidence, approaches, spacing, reach=35):
    """Match labelled points or polygons to owners and fit exterior bays in metres.

    Walls run with the interior to the right in east/south coordinates.
    Return owner -> (class, [(bay count, door index or -1)]) and review items.
    Keep unclassified solids in the access test, including detached outbuildings.
    """
    footprints, walls = buildings
    owners = list(footprints)
    solids = sh.STRtree(list(footprints.values()))
    paths = sh.STRtree(approaches)
    issues, result = [], {}
    labels = _facade_labels(evidence, solids, owners, issues)

    for owner, classes in labels.items():
        if len(classes) != 1 or not walls.get(owner):
            issues.append((owner, sorted(classes), "conflict or no eligible walls"))
            continue
        label = next(iter(classes))
        pitch = spacing[label]
        if not np.isfinite(pitch) or pitch <= 0:
            raise ValueError("Invalid facade spacing")
        layout, candidates = [], []
        for i, (a, b) in enumerate(walls[owner]):
            dx, dz = np.subtract(b, a)
            length = np.hypot(dx, dz)
            count = int(length / pitch)
            layout.append((count, -1))
            if count < 2:
                continue
            # Test the actual bay centre, which is offset on even runs.
            t = (count // 2 + 0.5) / count
            start = np.add(a, np.array([dx, dz]) * t)
            outward = np.array([dz, -dx]) / length
            distance = approach_distance(start, outward, paths, reach, solids)
            if distance < reach:
                candidates.append((distance, i))
        if candidates:
            _, front = min(candidates)
            count, _ = layout[front]
            layout[front] = (count, count // 2)
        result[owner] = label, layout
    return result, issues


def facade_names(footprints, classes, evidence):
    """Resolve (shape, class, name, priority) evidence for classified buildings.

    A point must match exactly one footprint. A site must contain the building
    or cover a majority of its area with mutual majority overlap. Site evidence
    never assigns a class. Higher priorities win, equal-rank conflicts stay blank.
    """
    owners = list(footprints)
    solids = sh.STRtree(list(footprints.values()))
    candidates, names, issues = {}, {}, []
    for shape, label, name, priority in evidence:
        name = " ".join(name.split())
        if not name:
            continue
        hits = solids.query(shape, predicate="intersects")
        point = shape.geom_type == "Point"
        if point and len(hits) != 1:
            issues.append((label, name, "ambiguous or unmatched point"))
            continue
        for index in hits:
            owner = owners[index]
            if classes.get(owner) != label:
                continue
            solid = solids.geometries[index]
            if (
                not point
                and not shape.covers(solid)
                and (
                    shape.intersection(solid).area <= 0.5 * max(shape.area, solid.area)
                )
            ):
                continue
            candidates.setdefault(owner, {}).setdefault(priority, set()).add(name)
    for owner, ranks in candidates.items():
        best = ranks[max(ranks)]
        if len(best) == 1:
            names[owner] = next(iter(best))
        else:
            issues.append((owner, sorted(best), "conflicting names"))
    return names, issues


def _tenant_candidates(shape, footprint, walls, access, spacing):
    """Rank reachable wall stations by walking distance."""
    streets, solids = access
    reach, minimum, _ = spacing
    point = shape.representative_point()
    candidates = []
    for index, (a, b) in enumerate(walls):
        line = sh.LineString([a, b])
        length = line.length
        if length < minimum:
            continue
        station = min(length - minimum / 2, max(minimum / 2, line.project(point)))
        entry = line.interpolate(station)
        dx, dz = np.subtract(b, a)
        normal = np.array([dz, -dx]) / length
        if not footprint.buffer(0.002).covers(sh.LineString([point, entry])):
            continue
        distance = approach_distance(
            np.array(entry.coords[0]), normal, streets, reach, solids
        )
        if distance < reach:
            candidates.append((point.distance(entry) + distance, index, station))
    candidates.sort()

    return candidates


def _frontage_intervals(groups, walls, spacing, issues):
    """Bound each shop by its neighbours and the wall ends."""
    _, minimum, maximum = spacing
    result = {}
    for key, units in groups.items():
        owner, index = key
        length = sh.LineString(walls[owner][index]).length
        units.sort()
        for i, (at, label, name) in enumerate(units):
            # Keep the entrance on its verified ray even beside another unit.
            half = min(at, length - at, maximum / 2)
            if i:
                half = min(half, (at - units[i - 1][0]) / 2)
            if i + 1 < len(units):
                half = min(half, (units[i + 1][0] - at) / 2)
            if 2 * half < minimum - 1e-6:
                issues.append((name, "crowded frontage"))
                continue
            result.setdefault(key, []).append((at - half, at + half, label, name))

    return result


def tenant_frontages(
    footprints, walls, tenants, approaches, spacing: TenantSpacing = TenantSpacing()
):
    """Fit disjoint tenant intervals in directed wall metres.

    Tenants are (point or unit polygon, class, name). A unit needs a single
    covering owner or majority area inside one owner. Rank visible walls by
    walking distance from the interior anchor through a potential entrance.
    Return (owner, wall index) -> [(start, end, class, name)] and review items.
    """
    reach, minimum, maximum = spacing
    if not 0 < minimum <= maximum or not reach > 0:
        raise ValueError("Invalid tenant frontage dimensions")
    owners = list(footprints)
    solids = sh.STRtree(list(footprints.values()))
    streets = sh.STRtree(approaches)
    groups, issues = {}, []
    for shape, label, name in tenants:
        hits = [
            owners[i]
            for i in solids.query(shape, predicate="intersects")
            if shape.geom_type == "Point"
            or shape.intersection(solids.geometries[i]).area > 0.5 * shape.area
        ]
        if len(hits) != 1:
            issues.append((name, "unmatched or ambiguous footprint"))
            continue
        owner = hits[0]
        candidates = _tenant_candidates(
            shape, footprints[owner], walls.get(owner, []), (streets, solids), spacing
        )
        if not candidates or (
            len(candidates) > 1 and candidates[1][0] - candidates[0][0] < 0.05
        ):
            issues.append((name, "no distinct accessible frontage"))
            continue
        _, index, station = candidates[0]
        groups.setdefault((owner, index), []).append((station, label, name))

    result = _frontage_intervals(groups, walls, spacing, issues)
    return result, issues
