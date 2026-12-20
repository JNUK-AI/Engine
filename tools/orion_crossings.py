"""Resolve pedestrian signal purpose and fit metric crossings in the east/south grid."""

from dataclasses import dataclass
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


def resolve(point, arms, road_width, explicit, paths, competing, audit):
    """Prefer mapped crossings. Infer only across a supported two-way corridor."""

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
    if not explicit:
        # Parallel footways alone cannot explain the signal. Look for walking
        # links approaching the kerb or a continuous mapped path across it.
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
                for sign in (-1, 1):
                    t = np.clip(
                        (sign * radius - start @ across) / (delta @ across), 0, 1
                    )
                    offset = start + delta * t
                    if (
                        abs(offset @ along) <= 2
                        and abs(offset @ across - sign * radius) <= 1.5
                        and sign * (offset @ across) > 0
                    ):
                        sides.add(sign)
        if len(sides) < 2:
            return uncertain("No paired walking links. Check signal purpose.")
    return Site(point, along, across, radius, explicit)


def layout(site, asphalt, blocked, audit, *, width, depth, pitch, stud):
    """Fit complete edge markers and flat approaches, rejecting obstructed sites."""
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


def generate(
    roads,
    signals,
    explicit,
    paths,
    asphalt,
    obstacles,
    conflicts,
    bounds,
    audit,
    *,
    width,
    depth,
    pitch,
    stud
):
    """Resolve controls and yield clear layouts, with any merged stop positions.

    Roads contain centreline, width and a flag excluding opposing traffic.
    Signals map positions to travel directions. Explicit positions take priority
    over inferred sites. Project policies supply hazards and marking dimensions.
    """
    from orion_roadside import approaches

    lines = [road[0] for road in roads]
    network = approaches(lines)
    junctions = [sh.Point(p) for p, arms in network.items() if len(arms) > 2]
    exclusions = sh.STRtree([*conflicts, *junctions])
    fixed = sh.STRtree(obstacles)
    walking = sh.STRtree(paths)
    used = []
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
        site = resolve(
            p, arms, size, marked, walking.geometries[adjacent], competing, audit
        )
        if site is None:
            continue
        nearby = fixed.query(
            point, predicate="dwithin", distance=math.hypot(size / 2 + depth, width / 2)
        )
        blocked = sh.union_all(fixed.geometries[nearby])
        plan = layout(
            site,
            asphalt,
            blocked,
            audit,
            width=width,
            depth=depth,
            pitch=pitch,
            stud=stud,
        )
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
