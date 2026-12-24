"""Resolve pedestrian signal purpose and fit metric crossings in the east/south grid."""

from dataclasses import dataclass
from typing import NamedTuple
from collections.abc import Collection, Mapping, Sequence
import math
import numpy as np
import shapely as sh


@dataclass(frozen=True)
class Site:
    """A through road with two opposing approaches at the crossing centre."""

    point: tuple
    along: np.ndarray
    across: np.ndarray
    radius: float
    explicit: bool


@dataclass(frozen=True)
class Layout:
    """Geometry shared by the paint, kerb, clearance and control passes."""

    site: Site
    studs: sh.Geometry
    landings: sh.Geometry
    corridor: sh.Geometry
    refuge: bool = False


class Signals(NamedTuple):
    """Directions by stop position and independently marked crossing points."""

    directions: Mapping
    explicit: Collection


class CrossingMap(NamedTuple):
    """Source geometries in the same metric grid as the road network."""

    paths: Sequence
    asphalt: sh.Geometry
    obstacles: Sequence
    conflicts: Sequence
    bounds: sh.Geometry


class CrossingEvidence(NamedTuple):
    """Local evidence for a mapped or inferred crossing."""

    explicit: bool
    paths: Sequence
    competing: bool


class Markers(NamedTuple):
    """Crossing width, landing depth, stud pitch and stud size in metres."""

    width: float
    depth: float
    pitch: float
    stud: float


class RefugeSize(NamedTuple):
    """Clear lane width, island width, opening and nose length in metres."""

    lane: float
    island: float
    gap: float
    nose: float

    @property
    def extent(self):
        """Return the distance from the centre to the nose tip in metres."""
        return self.gap / 2 + self.nose


class RefugeMap(NamedTuple):
    """Road surface, existing paint and spatial index of fixed obstacles."""

    asphalt: sh.Geometry
    paint: sh.Geometry
    obstacles: sh.STRtree


def resolve(point, arms, road_width, evidence: CrossingEvidence, audit):
    """Prefer mapped crossings. Infer only across a supported two-way corridor."""

    explicit, paths, competing = evidence

    def uncertain(reason):
        audit.record("review", "crossing.unresolved", point, reason)

    if competing or len(arms) > 2:
        if explicit:
            uncertain("Resolve crossing against another signal purpose.")
        return None
    if (
        len(arms) != 2
        or min(a.length for a in arms) < 3
        or not 0 < road_width < math.inf
    ):
        return uncertain("Check signal approaches and available road width.")
    a, b = (arm.at(1)[1] for arm in arms)
    if a @ b > -0.85:
        return uncertain("Check signal on a sharp bend.")
    along = (a - b) / np.linalg.norm(a - b)
    across = along[::-1] * [1, -1]
    radius = road_width / 2
    site = Site(point, along, across, radius, explicit)
    if not explicit and not _paired_links(site, paths):
        return uncertain("No paired walking links. Check signal purpose.")
    return site


def _paired_links(site, paths):
    """Count links reaching opposite kerbs, excluding parallel footways."""
    point, radius, along, across = site.point, site.radius, site.along, site.across
    sides = set()
    for path in paths:
        if path.distance(sh.Point(point)) > radius + 3:
            continue
        coords = np.asarray(path.coords) - point
        for start, end in zip(coords, coords[1:]):
            delta = end - start
            if (
                abs(delta @ across) < 0.75 * np.linalg.norm(delta)
                or abs(delta @ across) < 0.01
            ):
                continue
            sides.update(_kerbs(site, start, delta))
    return len(sides) == 2


def _kerbs(site, start, delta):
    """Yield the kerbs reached within the crossing approach tolerance."""
    radius, along, across = site.radius, site.along, site.across
    for sign in (-1, 1):
        t = np.clip((sign * radius - start @ across) / (delta @ across), 0, 1)
        offset = start + delta * t
        if (
            abs(offset @ along) <= 2
            and abs(offset @ across - sign * radius) <= 1.5
            and sign * (offset @ across) > 0
        ):
            yield sign


def layout(site, asphalt, blocked, audit, markers: Markers):
    """Fit complete edge markers and flat approaches, rejecting obstructed sites."""
    width, depth, pitch, stud = markers
    if not all(
        math.isfinite(v) and v > 0 for v in (width, depth, pitch, stud)
    ) or stud >= min(width, pitch):
        raise ValueError("Invalid crossing dimensions")
    p = np.asarray(site.point)
    r = site.radius

    def strip(length):
        axis = site.across * length
        return sh.LineString([p - axis, p + axis]).buffer(width / 2, cap_style="flat")

    corridor = strip(r + depth)
    landings = corridor - asphalt

    def reject(reason):
        audit.record("review", "crossing.geometry", site.point, reason)

    if (
        r <= pitch
        or not asphalt.covers(strip(r - 0.25))
        or not corridor.disjoint(blocked)
    ):
        return reject("Check carriageway continuity and blocked landings.")
    if not all(
        landings.covers(sh.Point(p + side * site.across * (r + depth * 0.75)))
        for side in (-1, 1)
    ):
        return reject("Check landing on each side of the road.")
    dots = []
    for sign in (-1, 1):
        centre = p + sign * site.along * width / 2
        for i in range(
            -math.floor((r - 0.2) / pitch), math.floor((r - 0.2) / pitch) + 1
        ):
            q = centre + i * pitch * site.across
            dots.append(
                sh.LineString(
                    [q - site.along * stud / 2, q + site.along * stud / 2]
                ).buffer(stud / 2, cap_style="flat")
            )
    studs = sh.union_all(dots)
    if not asphalt.covers(studs):
        return reject("Check crossing studs outside the carriageway.")
    return Layout(site, studs, landings, corridor)


def validate(site, heads, indicators, audit):
    """Account for missing hardware independently of the layout decision."""
    complete = heads == 2 and indicators == 2
    if not complete:
        audit.record(
            "review",
            "crossing.controls",
            site.point,
            "Check missing signal hardware.",
            heads=heads,
            indicators=indicators,
        )
    else:
        key = "mapped_crossings" if site.explicit else "inferred_crossings"
        audit.metrics[key] = audit.metrics.get(key, 0) + 1
        if not site.explicit:
            audit.record(
                "confirmed",
                "crossing.inferred",
                site.point,
                "Opposing signals and walking links support a crossing.",
            )
    return complete


def paired(lines, network, directions):
    """Pair adjacent stop positions along an uninterrupted road.

    Direction signs follow the line coordinates, zero means unspecified.
    Return the midway vertex, upstream approaches and original positions.
    A junction, intermediate control or ambiguous partner precludes merging.
    """
    from orion_roadside import Approach
    from collections import Counter

    candidates = []
    for i, line in enumerate(lines):
        previous = None
        for p in line.coords:
            if len(network[p]) != 2:
                previous = None
                continue
            if p not in directions:
                continue
            if (
                previous is not None
                and directions[previous] >= 0
                and directions[p] <= 0
            ):
                a, b = (line.project(sh.Point(q)) for q in (previous, p))
                if 4 <= b - a <= 18:
                    station = (a + b) / 2
                    centre = line.interpolate(station).coords[0]
                    arms = [Approach(i, line, station, d) for d in (1, -1)]
                    candidates.append((centre, arms, (previous, p)))
            previous = p
    degree = Counter(p for _, _, ends in candidates for p in ends)
    for centre, arms, ends in candidates:
        if all(degree[p] == 1 for p in ends):
            yield centre, arms, ends


def _candidates(lines, network, controls):
    """Visit mapped sites before isolated signals and paired stops."""
    signals, explicit = controls
    pairs = {
        p: (arms, ends)
        for p, arms, ends in paired(lines, network, signals)
        if p not in explicit
    }
    members = {q for _, ends in pairs.values() for q in ends}
    candidates = dict.fromkeys(
        [*explicit, *(p for p in signals if p not in members), *pairs]
    )
    for p in candidates:
        arms, ends = pairs[p] if p in pairs else (network.get(p, []), ())
        yield p, arms, ends


def _fit(site, fixed, asphalt, audit, markers):
    """Limit obstacle checks to the full diagonal reach of the crossing."""
    nearby = fixed.query(
        sh.Point(site.point),
        predicate="dwithin",
        distance=math.hypot(site.radius + markers.depth, markers.width / 2),
    )
    blocked = sh.union_all(fixed.geometries[nearby])
    return layout(site, asphalt, blocked, audit, markers)


def generate(roads, controls: Signals, survey: CrossingMap, audit, markers: Markers):
    """Resolve controls and yield clear layouts, with any merged stop positions.

    Roads contain centreline, width and a flag excluding opposing traffic.
    Signals map positions to travel directions. Explicit positions take priority
    over inferred sites. Project policies supply hazards and marking dimensions.
    """
    from orion_roadside import approaches

    signals, explicit = controls
    paths, asphalt, obstacles, conflicts, bounds = survey
    lines = [road[0] for road in roads]
    network = approaches(lines)
    junctions = [sh.Point(p) for p, arms in network.items() if len(arms) > 2]
    exclusions = sh.STRtree([*conflicts, *junctions])
    fixed = sh.STRtree(obstacles)
    walking = sh.STRtree(paths)
    used = []
    for p, arms, ends in _candidates(lines, network, controls):
        point = sh.Point(p)
        marked = p in explicit
        if not marked and (
            len(arms) > 2
            or len(exclusions.query(point, predicate="dwithin", distance=10))
        ):
            continue
        if not marked and signals.get(p):
            audit.record(
                "review", "crossing.direction", p, "Check isolated directional signal."
            )
            continue
        size = min((roads[a.road][1] for a in arms), default=0)
        competing = any(roads[a.road][2] for a in arms)
        adjacent = walking.query(point, predicate="dwithin", distance=size / 2 + 3)
        evidence = CrossingEvidence(marked, walking.geometries[adjacent], competing)
        site = resolve(p, arms, size, evidence, audit)
        if site is None:
            continue
        plan = _fit(site, fixed, asphalt, audit, markers)
        if plan is None:
            continue
        if not bounds.covers(plan.corridor) or any(
            plan.corridor.intersects(other) for other in used
        ):
            audit.record(
                "review",
                "crossing.overlap",
                p,
                "Check overlapping or truncated crossing.",
            )
            continue
        used.append(plan.corridor)
        yield plan, arms[0].road, ends


def _island(p, along, size: RefugeSize, clear, audit):
    """Round both noses and the flush gap together before publishing either."""
    gap, extent, island = size.gap, size.extent, size.island
    middle = sh.LineString([p - gap / 2 * along, p + gap / 2 * along]).buffer(
        island / 2, cap_style="flat"
    )
    ends = (
        sh.union_all(
            [
                sh.LineString(
                    [p + s * gap / 2 * along, p + s * (extent - island / 2) * along]
                ).buffer(island / 2)
                & clear
                for s in (-1, 1)
            ]
        )
        - middle
    )
    ends = sh.set_precision(ends, 0.001)
    middle = sh.set_precision(middle, 0.001)
    if len(sh.get_parts(ends)) != 2 or middle.is_empty or ends.overlaps(middle):
        audit.record(
            "review",
            "crossing.refuge",
            tuple(p),
            "Check rounded refuge and opening geometry.",
        )
        return None
    return ends, middle


def _validate_refuge(size):
    """Reject invalid dimensions before processing any sites."""
    lane, island, gap, nose = size
    if (
        not all(0 < v < math.inf for v in (lane, island, gap, nose))
        or nose <= island / 2
    ):
        raise ValueError("Invalid refuge dimensions")


def _signal_axis(site, size, asphalt, blocked):
    """Search for a centreline within the spare lane width on a bend."""
    lane, island, gap, nose = size
    p = np.asarray(site.point)
    extent = gap / 2 + nose
    # At a bend the chord can lie off centre. Spend only the spare lane width.
    slack = min(island / 4, site.radius - lane - island / 2)
    for shift in [
        0,
        *(sign * slack * k / 10 for k in range(1, 11) for sign in (1, -1)),
    ]:
        if not site.explicit or slack < -1e-8:
            break
        candidate = p + shift * site.across
        axis = sh.LineString(
            [candidate - extent * site.along, candidate + extent * site.along]
        )
        lanes = axis.buffer(lane + island / 2, cap_style="flat")
        if asphalt.covers(lanes) and blocked.disjoint(lanes):
            return candidate, axis
    return None, None


def signal_refuge(plan, asphalt, blocked, audit, size: RefugeSize):
    """Fit raised noses outside an explicit signal crossing, preserving its landings."""
    _validate_refuge(size)
    site = plan.site
    centre, axis = _signal_axis(site, size, asphalt, blocked)
    if centre is None:
        audit.record(
            "review",
            "crossing.refuge",
            site.point,
            "Verify lane width and signal island clearance.",
        )
        return None
    clear = axis.buffer(size.island / 2, cap_style="flat")
    shapes = _island(centre, site.along, size, clear, audit)
    if shapes is None:
        return None
    ends, middle = shapes
    studs = sh.union_all(
        [dot for dot in sh.get_parts(plan.studs) if dot.disjoint(clear.buffer(0.01))]
    )
    if (
        ends.intersects(plan.corridor.buffer(-0.001))
        or studs.is_empty
        or not asphalt.covers(studs)
    ):
        audit.record(
            "review",
            "crossing.refuge",
            site.point,
            "Check stud rows and clear pedestrian passage.",
        )
        return None
    audit.metrics["signal_refuges"] = audit.metrics.get("signal_refuges", 0) + 1
    return ends, middle, studs


def _refuge_site(point, arms, roads, size, report):
    """Check through traffic and lane widths, reporting rejected mapped sites."""
    lane, island, gap, nose = size
    extent = gap / 2 + nose
    if len(arms) != 2 or any(not roads[a.road][2] or a.length < extent for a in arms):
        if report is not None:
            report.record(
                "review",
                "crossing.refuge",
                point,
                "Check road continuity and lane directions.",
            )
        return None
    radius = min(roads[a.road][1] for a in arms) / 2
    a, b = (arm.at(extent / 2)[1] for arm in arms)
    if a @ b > -0.95 or radius < lane + island / 2:
        if report is not None:
            report.record(
                "review",
                "crossing.refuge",
                point,
                "Check bend and clear lane widths.",
            )
        return None
    along = (a - b) / np.linalg.norm(a - b)
    across = along[::-1] * [1, -1]
    return Site(point, along, across, radius, report is not None)


def _connected(site, links, gap):
    """Check for genuine walking connections beyond both kerbs."""
    point = site.point
    p = np.asarray(point)
    along, across, radius = site.along, site.across, site.radius
    # Require two actual connections continuing beyond the carriageway.
    # Parallel paths and geometrically intersecting overpasses do not count.
    sides = set()
    for arm in links.get(point, []):
        reach = radius + 1.5
        if arm.length >= reach:
            delta = arm.at(reach)[0] - p
            if abs(delta @ across) > radius and abs(delta @ along) < gap * 0.75:
                sides.add(np.sign(delta @ across))
    return len(sides) == 2


def _available(site, survey, footprints, reserved):
    """Keep running lanes clear and preserve paint at inferred sites."""
    lanes, crossing, clear = footprints
    return (
        survey.asphalt.covers(lanes)
        and not len(survey.obstacles.query(lanes | crossing, predicate="intersects"))
        and not any(lanes.intersects(other) for other in reserved)
        and (site.explicit or not survey.paint.intersects(clear))
    )


def refuges(network_data, mapped, survey: RefugeMap, audit, size: RefugeSize):
    """Yield raised ends, flush waiting space and transverse clearance at shared nodes."""
    from orion_roadside import approaches

    _validate_refuge(size)
    roads, paths = network_data
    lane, island, gap = size.lane, size.island, size.gap
    network = approaches(line for line, _, _ in roads)
    links = approaches(paths)
    reserved = []
    for point in sorted((network.keys() & links.keys()) | mapped):
        explicit = point in mapped
        arms = network.get(point, [])
        site = _refuge_site(point, arms, roads, size, audit if explicit else None)
        if site is None:
            continue
        p = np.asarray(point)
        along, across, radius = site.along, site.across, site.radius
        extent = size.extent
        axis = sh.LineString([p - extent * along, p + extent * along])
        clear = axis.buffer(island / 2, cap_style="flat")
        lanes = axis.buffer(lane + island / 2, cap_style="flat")
        crossing = sh.LineString(
            [p - (radius + 1.5) * across, p + (radius + 1.5) * across]
        ).buffer(gap / 2, cap_style="flat")
        if not _connected(site, links, gap) or not _available(
            site, survey, (lanes, crossing, clear), reserved
        ):
            if explicit:
                audit.record(
                    "review",
                    "crossing.refuge",
                    point,
                    "Check path access, obstructions and running width.",
                )
            continue
        shapes = _island(p, along, size, clear, audit)
        if shapes is None:
            continue
        ends, middle = shapes
        reserved.append(lanes)
        key = "mapped_refuges" if explicit else "inferred_refuges"
        audit.metrics[key] = audit.metrics.get(key, 0) + 1
        yield ends, middle, clear.buffer(0.01), crossing


def _split_links(roads, paths, network):
    """Yield links between two opposing arms at a common split."""
    for path in paths:
        coords = list(path.coords)
        for p, q in zip(coords[1:-2], coords[2:-1]):
            if len(network.get(p, ())) != 2 or len(network.get(q, ())) != 2:
                continue
            i, j = network[p][0].road, network[q][0].road
            first, a = roads[i]
            second, b = roads[j]
            if (
                i == j
                or not a
                or not b
                or any(arm.road != i for arm in network[p])
                or any(arm.road != j for arm in network[q])
            ):
                continue
            # Both one-way links must meet at a common split, one arriving
            # and one departing. Do not treat a pair of parallel roads as an island.
            start, end = (first.coords[0], first.coords[-1])[::a]
            other_start, other_end = (second.coords[0], second.coords[-1])[::b]
            if end != other_start and other_end != start:
                continue
            yield sh.LineString([p, q])


def splitters(network_data, asphalt, obstacles, audit, dimensions):
    """Find transverse links across an enclosed gap between diverging one-way arms."""
    from orion_roadside import approaches

    roads, paths = network_data
    gap, nose = dimensions
    if not all(0 < v < math.inf for v in (gap, nose)):
        raise ValueError("Invalid splitter dimensions")
    network = approaches(line for line, _ in roads)
    holes = sh.STRtree(
        [
            sh.Polygon(ring)
            for part in sh.get_parts(asphalt)
            if part.geom_type == "Polygon"
            for ring in part.interiors
        ]
    )
    used = set()
    for link in _split_links(roads, paths, network):
        centre = link.centroid
        hits = holes.query(centre, predicate="within")
        if len(hits) != 1 or hits[0] in used:
            continue
        area = holes.geometries[hits[0]]
        opening = link.buffer(gap / 2, cap_style="flat")
        # Follow the existing kerblines, retaining the planted core beyond
        # the two raised ends. Leave both traffic surfaces untouched.
        waiting = area & opening
        raised = (area & link.buffer(gap / 2 + nose, cap_style="flat")) - opening
        if (
            waiting.geom_type != "Polygon"
            or not waiting.covers(centre.buffer(0.5))
            or len(sh.get_parts(raised)) != 2
            or len(obstacles.query(opening | raised, predicate="intersects"))
        ):
            audit.record(
                "review",
                "crossing.splitter",
                centre.coords[0],
                "Check island clearance and both approaches.",
            )
            continue
        used.add(hits[0])
        audit.metrics["splitter_refuges"] = len(used)
        yield raised, waiting
