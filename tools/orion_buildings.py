"""Reconcile projected outlines and fit buildings to local metre grids."""

from __future__ import annotations

from dataclasses import dataclass

import numpy as np
import shapely as sh

from orion_roofs import layout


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


def additional_outlines(
    mapped, secondary, bounds, *, min_area, overlap_fraction, setback
):
    """Clip secondary polygons against higher priority footprints in input order."""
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


def fit_building(
    poly,
    passage,
    ground,
    surface,
    *,
    shape,
    percentile,
    fallback_height,
    clearance,
    style,
):
    """Fit roof and walls in metres, returning None without interior samples.

    Ground and surface grids share the same north-west origin. Raise eaves
    above covered passages while preserving the upper outline and lower cut.
    """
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
        poly, shape, np.column_stack((cols + 0.5, rows + 0.5)), heights, roof, level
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
