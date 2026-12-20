"""Offline geometry checks using local X east, Z south and elevations in metres."""

from collections import Counter
import csv
import json
from pathlib import Path

import numpy as np
import shapely as sh

from orion_roads import validate_sections
from orion_buildings import Building, polygons
from orion_bridges import (
    fit_road_ends,
    fit_deck,
    bridge_masks,
    check_joins,
    fit_underpasses,
)
from orion_geography import corners, grade_roads, road_slopes, reconcile_walls


def wall_contacts(roads, buildings, fixed, decks):
    """Identify road/building overlaps clear of water and bridge reservations."""
    contacts = roads & buildings & ~fixed
    if decks and contacts.any():
        spans = [sh.LineString(d.points) for d in decks]
        z, x = np.nonzero(contacts)
        points = sh.points(x + 0.5, z + 0.5)
        _, near = sh.STRtree(points).query(
            spans, predicate="dwithin", distance=[d.width / 2 + 2 for d in decks]
        )
        contacts[z[near], x[near]] = False
    return contacts


def connected_crown(x, z, ground, surface, blocked):
    """Check a canopy edge without mixing returns from opposite sides of a cliff."""
    if not (5 <= x < ground.shape[1] - 5 and 5 <= z < len(ground) - 5):
        return False
    patch = np.s_[z - 5 : z + 6, x - 5 : x + 6]
    terrain = ground[patch]
    canopy = surface[patch]
    top = canopy[5, 5]
    base = terrain[5, 5]
    same_level = (abs(terrain - base) <= 3) & (abs(canopy - top) <= 6)
    eligible = same_level & ~blocked[patch] & (canopy - terrain >= (top - base) * 0.8)
    summit = eligible & (abs(canopy - top) <= 3)
    # Require a two-by-two patch containing the peak, not a thin rail or pole.
    if not any(summit[j : j + 2, i : i + 2].all() for j in (4, 5) for i in (4, 5)):
        return False
    connected = {(5, 5)}
    todo = [(5, 5)]
    while todo:
        j, i = todo.pop()
        for cell in ((j - 1, i), (j + 1, i), (j, i - 1), (j, i + 1)):
            if (
                0 <= cell[0] < 11
                and 0 <= cell[1] < 11
                and eligible[cell]
                and cell not in connected
            ):
                connected.add(cell)
                todo.append(cell)
    if len(connected) < 20:
        return False
    # A flat roof with a single spike has little variation away from the extremes.
    low, high = np.percentile([canopy[p] for p in connected], [10, 90])
    return bool(high - low >= 1)


class GeometryAudit:
    """Collect repairs, confirmations, review items and errors for one survey import."""

    def __init__(self, path=None):
        self.path = Path(path) if path is not None else None
        self.findings = []
        self.metrics = {}
        self.trunks = set()

    def __enter__(self):
        return self

    def __exit__(self, kind, error, traceback):
        """Publish a complete report on both successful and rejected imports."""
        if self.path is None:
            return
        counts = Counter(f["status"] for f in self.findings)
        report = dict(
            status="failed" if kind else "complete",
            coordinates="metres from north-west, X east and Z south",
            counts=dict(counts),
            metrics=self.metrics,
            findings=self.findings,
        )
        if kind:
            report["failure"] = str(error)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        temp = self.path.with_suffix(".json.part")
        temp.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
        temp.replace(self.path)
        self.write_review(self.path.with_suffix(".csv"))
        print(
            f"Geometry {report['status']} | {counts['repaired']} repaired | "
            f"{counts['confirmed']} confirmed | {counts['review']} for review | {counts['error']} errors | {self.path}"
        )

    def write_review(self, path):
        """Export only outstanding findings, largest measurement first per issue."""
        fields = [
            "status",
            "issue",
            "x",
            "z",
            "source",
            "cells",
            "before",
            "after",
            "newly_steep",
            "touching_protected",
            "area_m2",
            "height_m",
            "gap_m",
            "threshold",
            "width_m",
            "lanes",
            "action",
        ]
        outstanding = [f for f in self.findings if f["status"] in ("review", "error")]

        def priority(f):
            magnitude = max(
                f.get(k, 0) for k in ("after", "area_m2", "gap_m", "height_m")
            )
            return f["status"], f["issue"], -magnitude

        temp = path.with_suffix(".csv.part")
        with temp.open("w", newline="") as stream:
            writer = csv.DictWriter(stream, fields, extrasaction="ignore")
            writer.writeheader()
            for f in sorted(outstanding, key=priority):
                row = dict(f)
                if "sources" in row:
                    row["source"] = " / ".join(row["sources"])
                writer.writerow(row)
        temp.replace(path)

    def record(self, status, issue, point, action, **details):
        """Attach a local position and concrete action to each decision."""
        x, z = point
        self.findings.append(
            dict(
                status=status,
                issue=issue,
                x=round(float(x), 3),
                z=round(float(z), 3),
                action=action,
                **details,
            )
        )

    def outline(self, polygon, source):
        """Repair invalid rings while retaining all polygon components."""
        if polygon.is_valid and not polygon.is_empty:
            return polygon
        if polygon.is_empty:
            raise ValueError(f"Empty building outline {source}")
        repaired = sh.make_valid(polygon)
        point = polygon.representative_point().coords[0]
        if repaired.is_empty or not repaired.is_valid or repaired.area == 0:
            self.record(
                "error",
                "building.invalid",
                point,
                "Check collapsed source outline.",
                source=source,
            )
            raise ValueError(f"Unusable building outline {source}")
        self.record(
            "repaired",
            "building.invalid",
            point,
            "Rebuilt polygon topology.",
            source=source,
            reason=sh.is_valid_reason(polygon),
        )
        return repaired

    def reconcile_buildings(self, fitted, *, tolerance=0.25):
        """Partition fitted (source, building, derived strip) records in metres.

        Return source and building pairs in input order. Keep joined or pitched
        roofs intact, then prefer explicit outlines over buffered strips and
        higher flat caps over lower ones. Audit the returned solids separately.
        """
        records = list(fitted)
        shapes = [building.lower for _, building, _ in records]
        index = sh.STRtree(shapes)

        def priority(i):
            source, building, strip = records[i]
            fit = building.parts[0][1]
            flat = len(building.parts) == 1 and fit[3] == 0
            return flat, strip, -fit[-1], source, shapes[i].bounds

        result = [(source, building) for source, building, _ in records]
        accepted = set()
        for i in sorted(range(len(records)), key=priority):
            source, building, strip = records[i]
            accepted.add(i)
            if building.portal is not None or len(building.parts) != 1:
                continue
            poly, fit, shared, bottom, style = building.parts[0]
            if fit[3] or shared:
                continue
            cuts = []
            for j in sorted(index.query(poly, predicate="intersects")):
                if j == i or j not in accepted:
                    continue
                owner, other = result[j]
                if other.portal is not None:
                    continue
                overlap = poly & other.lower
                if overlap.area <= tolerance:
                    continue
                if not strip and (
                    overlap.area > 0.05 * min(poly.area, other.lower.area)
                    or not overlap.buffer(-0.3).is_empty
                ):
                    continue
                # Only cut a common wall volume. A nearby wing may sit
                # at a different level from the part touching this cap.
                if any(
                    (base >= fit[-1] or roof[-1] <= bottom)
                    and (part & overlap).area > 0
                    for part, roof, _, base, _ in other.parts
                ):
                    continue
                cuts.append((owner, other.lower, overlap))
            if not cuts:
                continue
            remainder = poly - sh.union_all([shape for _, shape, _ in cuts])
            if remainder.area < 0.1 * poly.area:
                continue
            # The geometry pipeline drops fragments below 0.01 square
            # metres. Bound the total loss even at complex intersections.
            pieces = list(polygons(remainder))
            if not pieces or remainder.area - sum(p.area for p in pieces) > 0.01:
                continue
            lower = pieces[0] if len(pieces) == 1 else sh.MultiPolygon(pieces)
            if not lower.is_valid:
                continue
            result[i] = (
                source,
                Building(
                    [(lower, fit, shared, bottom, style)],
                    lower,
                    None,
                    building.measured,
                ),
            )
            for owner, _, overlap in cuts:
                self.record(
                    "repaired",
                    "building.overlap",
                    overlap.representative_point().coords[0],
                    "Trimmed the flat cap and lower walls to the adjoining outline.",
                    sources=[source, owner],
                    area_m2=round(overlap.area, 3),
                )
        return result

    def buildings(self, solids, *, tolerance=0.25):
        """Check intersecting lower solids, ignoring shared walls and tiny slivers."""
        shapes = [shape for _, shape in solids]
        index = sh.STRtree(shapes)
        self.metrics["building_solids"] = len(shapes)
        for i, (source, shape) in enumerate(solids):
            for j in sorted(index.query(shape, predicate="intersects")):
                if j <= i:
                    continue
                overlap = shape & shapes[j]
                if overlap.area > tolerance:
                    self.record(
                        "review",
                        "building.overlap",
                        overlap.representative_point().coords[0],
                        "Check the two footprints and vertical separation before trimming.",
                        sources=[source, solids[j][0]],
                        area_m2=round(overlap.area, 3),
                    )

    def foundations(self, walls, ground, *, tolerance=0.10):
        """Compare lower wall bases with the final terrain triangles every half metre."""
        if not walls:
            return
        boundaries = [shape.boundary for _, shape, _ in walls]
        points, owners = sh.get_coordinates(
            sh.segmentize(boundaries, 0.5), return_index=True
        )
        x, z = points.T
        i, j = np.floor(points).astype(int).T
        u, v = x - i, z - j
        a, b, c, d = corners(ground, i, j)
        elevation = np.where(
            u > v, (1 - u) * a + (u - v) * b + v * c, (1 - v) * a + (v - u) * d + u * c
        )
        gaps = np.array([bottom for _, _, bottom in walls])[owners] - elevation
        worst = {}
        for idx in np.flatnonzero(gaps > tolerance + 1e-6):
            owner = owners[idx]
            if owner not in worst or gaps[idx] > gaps[worst[owner]]:
                worst[owner] = idx
        for owner, idx in worst.items():
            self.record(
                "review",
                "building.unsupported",
                points[idx],
                "Verify foundation depth or an intentional opening.",
                source=walls[owner][0],
                gap_m=round(float(gaps[idx]), 3),
            )

    def routes(self, clearance, obstacles):
        """Reject remaining wall conflicts before replacing project files."""
        count, hits = clearance.obstructions(obstacles)
        self.metrics["route_samples"] = count
        if len(hits):
            for x, z in dict.fromkeys((int(x), int(z)) for x, z in hits):
                self.record(
                    "error",
                    "road.obstructed",
                    (x + 0.5, z + 0.5),
                    "Verify the passage or cut the blocking wall.",
                )
            raise ValueError(f"Building blocks {len(hits)} route samples")
        return count

    def trees(
        self, candidates, ground, surface, blocked, *, max_height=34, evidence_at=None
    ):
        """Discard impossible inferred trunks and flag unusually tall returns."""
        if (
            blocked.shape != ground.shape
            or surface.shape != ground.shape
            or blocked.dtype != np.bool_
        ):
            raise ValueError(
                "Expected matching elevations and boolean trunk exclusions"
            )
        for x, z in candidates:
            point = x + 0.5, z + 0.5
            if not (0 <= x < ground.shape[1] and 0 <= z < ground.shape[0]):
                self.record(
                    "repaired",
                    "tree.outside",
                    point,
                    "Removed out-of-bounds candidate.",
                )
                continue
            height = float(surface[z, x] - ground[z, x])
            if blocked[z, x]:
                self.record(
                    "repaired",
                    "tree.obstructed",
                    point,
                    "Removed trunk on excluded ground.",
                )
            elif not np.isfinite(height) or height <= 0:
                self.record(
                    "repaired", "tree.invalid", point, "Removed invalid height return."
                )
            elif (x, z) in self.trunks:
                self.record(
                    "repaired", "tree.duplicate", point, "Removed duplicate trunk."
                )
            else:
                self.trunks.add((x, z))
                if height > max_height:
                    # A vegetation pixel alone may include cliffs or buildings.
                    # Require a broad canopy and a locally supported summit.
                    confirmed = False
                    if (
                        evidence_at is not None
                        and 3 <= x < ground.shape[1] - 3
                        and 3 <= z < len(ground) - 3
                    ):
                        patch = np.s_[z - 3 : z + 4, x - 3 : x + 4]
                        terrain = ground[patch]
                        canopy = surface[patch]
                        supported = bool(
                            np.ptp(terrain) < 10
                            and np.ptp(canopy[2:5, 2:5]) >= 0.5
                            and abs(surface[z, x] - np.median(canopy[2:5, 2:5])) <= 3
                            and np.count_nonzero(
                                (canopy - terrain >= height * 0.8) & ~blocked[patch]
                            )
                            >= 20
                        )
                        confirmed = bool(
                            (
                                supported
                                or connected_crown(x, z, ground, surface, blocked)
                            )
                            and evidence_at(np.array([x]), np.array([z]))[0]
                        )
                    self.record(
                        "confirmed" if confirmed else "review",
                        "tree.tall",
                        point,
                        (
                            "Retained broad canopy with independent vegetation evidence."
                            if confirmed
                            else "Check for canopy, roof or mast returns."
                        ),
                        height_m=round(height, 3),
                    )
                yield x, z
        self.metrics["retained_trees"] = len(self.trunks)

    def deck(self, line, width, ground, surface, source, *, limit=0.30):
        """Fit and audit an elevated surface independently of lower roads."""
        return fit_deck(line, width, ground, surface, source, self, limit)

    def grade(
        self,
        ground,
        ways,
        blocked,
        road_mask,
        *,
        limit=0.30,
        references=(),
        sections=None,
        building_mask=None,
        walls=(),
        decks=(),
        surface=None,
    ):
        """Grade once and classify corrected and persistent slopes in ten-metre groups."""
        if (
            road_mask.shape != ground.shape
            or road_mask.dtype != np.bool_
            or not np.isfinite(ground).all()
        ):
            raise ValueError("Expected finite terrain and a matching road mask")
        original = None
        if sections is not None:
            ways = list(ways)
            original = ground.copy()
        references = list(references)
        if references:
            index = sh.STRtree([line for line, _ in references])
        if building_mask is not None:
            if (
                building_mask.shape != ground.shape
                or building_mask.dtype != np.bool_
                or blocked.shape != ground.shape
                or blocked.dtype != np.bool_
            ):
                raise ValueError("Expected matching building and exclusion masks")
            fixed = blocked
            blocked = blocked | building_mask
            ways = list(ways)
            if original is None:
                original = ground.copy()
        if decks:
            if (
                surface is None
                or surface.shape != ground.shape
                or blocked.shape != ground.shape
                or blocked.dtype != np.bool_
            ):
                raise ValueError("Expected matching survey and protection grids")
            if (
                ground.ndim != 2
                or ground.dtype.kind != "f"
                or not np.isfinite(limit)
                or limit <= 0
            ):
                raise ValueError(
                    "Expected floating-point ground and a positive slope limit"
                )
            if original is None:
                original = ground.copy()
            ways = list(ways)
            surveyed = road_mask.sum()
            if sections is not None and len(sections) != len(ways):
                raise ValueError("Expected one matching road section per way")
            blocked = blocked.copy()
            fit_underpasses(self, ground, ways, blocked, decks, sections)
            protected = blocked
            blocked, road_mask, joins = bridge_masks(
                ground, surface, ways, blocked, road_mask, decks
            )
            self.metrics["deck_only_cells"] = int(surveyed - road_mask.sum())
        x, z, before, initial = grade_roads(
            ground,
            ways,
            blocked,
            road_mask=road_mask,
            limit=limit,
            original=original,
            sections=sections,
        )
        if building_mask is not None:
            self.metrics["wall_cells_resolved"] = reconcile_walls(
                ground,
                original,
                road_mask,
                fixed,
                building_mask,
                walls,
                ways,
                limit,
                decks,
            )
        if sections is not None:
            wall_only = None
            if building_mask is not None and walls:
                wall_only = wall_contacts(road_mask, building_mask, fixed, decks)
            validate_sections(
                self,
                ground,
                ways,
                sections,
                road_mask,
                original=original,
                blocked=blocked,
                limit=limit,
                wall_only=wall_only,
            )
        if decks:
            fit_road_ends(self, joins, ground, protected, road_mask, limit)
            check_joins(self, joins, original, ground)
        _, _, after = road_slopes(ground, road_mask)
        self.metrics.update(
            road_cells=len(x),
            slope_limit=limit,
            steep_before=int((before > limit).sum()),
            steep_initial_fit=int((initial > limit).sum()),
            newly_steep_initial_fit=int(((before <= limit) & (initial > limit)).sum()),
            steep_resolved_by_refinement=int(
                ((initial > limit) & (after <= limit)).sum()
            ),
            steep_after=int((after > limit).sum()),
            newly_steep=int(((before <= limit) & (after > limit)).sum()),
        )
        # Each metre triangle pair depends on the surrounding 3 by 3 samples.
        review = np.flatnonzero(after > limit)
        touches = np.zeros(len(x), bool)
        for dz in (-1, 0, 1):
            for dx in (-1, 0, 1):
                rows = (z[review] + dz).clip(0, ground.shape[0] - 1)
                cols = (x[review] + dx).clip(0, ground.shape[1] - 1)
                touches[review] |= blocked[rows, cols]
        self.metrics["steep_touching_protected"] = int(touches.sum())
        for status, selection, values, action in (
            (
                "repaired",
                (before > limit) & (after <= limit),
                before,
                "Applied centreline grading with terrain edge checks.",
            ),
            (
                "review",
                after > limit,
                after,
                "Check slope, retaining walls and separate levels against the survey.",
            ),
        ):
            groups = {}
            for i in np.flatnonzero(selection):
                groups.setdefault((x[i] // 10, z[i] // 10), []).append(i)
            for indices in groups.values():
                i = max(indices, key=values.__getitem__)
                point = (x[i] + 0.5, z[i] + 0.5)
                source = "terrain"
                if references:
                    nearest = index.query_nearest(sh.Point(point))
                    source = references[min(nearest)][1]
                self.record(
                    status,
                    "road.steep",
                    point,
                    source=source,
                    newly_steep=int(
                        ((before[indices] <= limit) & (after[indices] > limit)).sum()
                    ),
                    action=(
                        "Check the road width and protected terrain at the road edge."
                        if touches[indices].any()
                        else action
                    ),
                    touching_protected=(
                        int(touches[indices].sum()) if status == "review" else None
                    ),
                    cells=len(indices),
                    before=round(float(before[i]), 4),
                    after=round(float(after[i]), 4),
                )
