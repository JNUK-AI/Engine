"""Fit mapped two-way narrowings and assess informal pedestrian access in metres."""

from collections.abc import Iterable, Sequence
from dataclasses import dataclass
import numpy as np
import shapely as sh
from shapely.ops import substring
from orion_roadside import approaches, frame


@dataclass
class Narrowing:
    """Approaches keyed by travel direction relative to the narrow way."""

    line: sh.LineString
    width: float
    priority: int
    ends: dict
    widths: dict
    surface: sh.Polygon
    taper: float

    def yielding(self):
        """Return the arm obliged to wait, if priority is known."""
        return self.ends.get(-self.priority)


@dataclass
class Opening:
    """Unpainted transverse passage and its two landing footprints."""

    centre: np.ndarray
    along: np.ndarray
    across: np.ndarray
    corridor: sh.Polygon
    landings: sh.Geometry
    width: float
    tactile: bool = True


@dataclass
class Drop:
    """Lip endpoints, rear midpoint and planar paving subdivisions."""

    frame: np.ndarray
    panels: list
    warning: sh.Geometry


@dataclass(frozen=True)
class RampProfile:
    """Ramp run, tactile strip width and front margin in metres."""

    run: float
    warning: float
    margin: float


def dropped_kerbs(site, access, surfaces, audit, profile):
    """Fit two opposing ramps. Lateral flares rise at the same rate as the centre."""
    if access is None:
        return []
    paving, paint = surfaces
    run, warning, margin = profile.run, profile.warning, profile.margin
    if not 0 < warning + margin <= run < np.inf or margin < 0 or warning <= 0:
        raise ValueError("Invalid dropped kerb profile")
    result = []
    for side in (-1, 1):
        n = side * access.across
        lip = access.centre + n * (site.width / 2)
        half = access.along * (access.width / 2)
        a, b = lip - half, lip + half
        back = run * n
        # The line from each lip end to its outer rear corner separates
        # the forward slope from the triangular side taper.
        u, v = a - run * access.along, b + run * access.along
        panels = [
            sh.Polygon([a, b, v + back, u + back]),
            sh.Polygon([a, u, u + back]),
            sh.Polygon([b, v, v + back]),
        ]
        core = sh.Polygon([a, b, b + back, a + back])
        if not paving.covers(core.buffer(-0.005)) or paint.intersects(
            access.corridor.buffer(-0.005)
        ):
            audit.record(
                "error",
                "calming.finish",
                lip,
                "Check ramp support and clear crossing paint",
            )
            raise ValueError("Obstructed or unsupported dropped kerb")
        pad = (
            sh.Polygon(
                [
                    a + margin * n,
                    b + margin * n,
                    b + (margin + warning) * n,
                    a + (margin + warning) * n,
                ]
            )
            if access.tactile
            else sh.Polygon()
        )
        result.append(Drop(np.array([a, b, lip + back]), panels, pad))
    audit.metrics["dropped_kerbs"] = audit.metrics.get("dropped_kerbs", 0) + len(result)
    return result


def _throat_ends(roads, index, network, skip):
    """Require a single aligned wider continuation at each throat end."""
    line, width = roads[index]
    ends = {}
    widths = {}
    for node in line.coords:
        arms = [arm for arm in network[node] if arm.road != index]
        if node not in (line.coords[0], line.coords[-1]):
            if arms:
                return skip("Resolve junction inside narrowing")
            continue
        direction = 1 if node == line.coords[0] else -1
        if len(arms) != 1 or arms[0].length < 8:
            return skip("Check missing, short or branching approach")
        arm = arms[0]
        _, incoming, _ = arm.at(0)
        _, travel, _ = frame(line, 0 if direction == 1 else line.length, direction)
        broad = roads[arm.road][1]
        if incoming @ travel < 0.94 or not width + 0.6 <= broad <= width * 2.5:
            return skip("Check approach alignment or width")
        ends[direction] = arm
        widths[direction] = broad
    return ends, widths


def _taper(line, width, ends, widths, taper):
    """Interpolate both kerbs while matching the approach direction at each end."""
    edges = [[], []]
    stations = np.linspace(0, line.length, int(np.ceil(line.length / 0.4)) + 1)
    for s in stations:
        p, _, left = frame(line, s)
        direction = 1 if s < line.length / 2 else -1
        t = max(0, 1 - min(s, line.length - s) / taper)
        radius = (width + (widths[direction] - width) * t * t * (3 - 2 * t)) / 2
        if s == 0 or s == line.length:
            left = direction * ends[direction].at(0)[2]
        edges[0].append(p + left * radius)
        edges[1].append(p - left * radius)
    return sh.Polygon(edges[0] + edges[1][::-1])


def plan(roads, index, priority, audit, *, network=None):
    """Connect one short, simple throat to wider aligned roads using cubic tapers."""
    line, width = roads[index]

    def skip(reason):
        audit.record(
            "review",
            "calming.layout",
            line.interpolate(0.5, normalized=True).coords[0],
            reason,
        )

    if not (
        8 <= line.length <= 35
        and 2.7 <= width <= 4.5
        and line.is_simple
        and not line.is_closed
    ):
        return skip("Check single-lane dimensions and centreline")
    if network is None:
        network = approaches(l for l, _ in roads)
    approaches_at_ends = _throat_ends(roads, index, network, skip)
    if approaches_at_ends is None:
        return None
    ends, widths = approaches_at_ends
    if priority not in (-1, 1):
        priority = 0
        skip("Verify priority before generating controls")
    taper = min(5, (line.length - 5) / 2)
    surface = _taper(line, width, ends, widths, taper)
    if not surface.is_valid or not surface.buffer(0.01).covers(
        substring(line, 0.5, line.length - 0.5).buffer(
            width / 2 - 0.08, cap_style="flat"
        )
    ):
        return skip("Check steep bends before tapering")
    return Narrowing(line, width, priority, ends, widths, surface, taper)


def opposite_frontage(site, asphalt, indices, *, reach):
    """Look across the throat for a walking route opposite a building footprint.

    The three spatial indices hold eligible paths, footprints and obstructions.
    Measure reach out from each kerb and ignore evidence behind other surfaces.
    """
    paths, buildings, barriers = indices
    if not 0 < reach < np.inf:
        raise ValueError("Invalid frontage reach")
    centre, _, normal = frame(site.line, site.line.length / 2)
    routes, fronts = [], []
    for side in (-1, 1):
        edge = centre + normal * side * site.width / 2
        ray = sh.LineString([edge, edge + normal * side * reach])
        origin = sh.Point(edge)

        def first(index):
            return min(
                (
                    origin.distance(ray.intersection(index.geometries[i]))
                    for i in index.query(ray, predicate="intersects")
                ),
                default=np.inf,
            )

        path, front = first(paths), first(buildings)
        limit = first(barriers)
        # Allow for rounding of the fitted carriageway edge.
        if asphalt.intersects(ray):
            for part in sh.get_parts(asphalt.intersection(ray)):
                if part.length > 0.05:
                    limit = min(limit, origin.distance(part))
        routes.append(path < min(front, limit))
        fronts.append(front < limit)
    return (routes[0] and fronts[1]) or (routes[1] and fronts[0])


def _transverse_links(line, links):
    """Locate cross-street intersections and reject near-parallel paths."""
    candidates = []
    for link in links:
        for point in sh.get_parts(line.intersection(link)):
            if point.geom_type == "Point":
                s = line.project(point)
                if abs(frame(line, s)[1] @ frame(link, link.project(point))[1]) < 0.5:
                    candidates.append(s)
    return candidates


@dataclass(frozen=True)
class AccessEvidence:
    """Candidate links and independent evidence for an unpainted crossing."""

    links: Iterable
    context: bool
    prohibited: bool
    opposed: bool = False
    mapped: Iterable = ()


def _fit_opening(site, surfaces, s, width, audit):
    """Require clear paving on both sides of the chosen station."""
    asphalt, paving, blocked = surfaces
    line = site.line
    p, along, across = frame(line, s)
    radius = site.width / 2
    reach = radius + max(site.widths.values()) / 2 + 1
    corridor = sh.LineString([p - across * reach, p + across * reach]).buffer(
        width / 2, cap_style="flat"
    )
    pads = [
        sh.LineString([p + side * across * (radius + d) for d in (0.1, 1.3)]).buffer(
            width / 2, cap_style="flat"
        )
        for side in (-1, 1)
    ]
    if (
        min(s, line.length - s) < site.taper + width / 2
        or not asphalt.covers(
            sh.LineString(
                [p - across * (radius - 0.05), p + across * (radius - 0.05)]
            ).buffer(width / 2, cap_style="flat")
        )
        or blocked.intersects(corridor)
        or not all(paving.covers(pad) for pad in pads)
    ):
        audit.record(
            "review",
            "calming.access",
            p,
            "Verify bilateral clear landings and link alignment",
        )
        return None
    landings = sh.union_all(
        [
            part
            for part in sh.get_parts(paving & corridor)
            if any(part.contains(pad.centroid) for pad in pads)
        ]
    )
    # Intersections may snap to the paving grid. Verify the interior on
    # both sides without requiring coincident floating-point boundaries.
    if not all(landings.covers(pad.buffer(-0.005)) for pad in pads):
        audit.record("review", "calming.access", p, "Check clipped landing geometry")
        return None
    return Opening(p, along, across, corridor, landings, width)


def _record_access(audit, p, stations, candidates, context):
    """Keep mapped and inferred evidence distinct in the audit."""
    metric = "mapped_unmarked_crossings" if stations else "inferred_unmarked_crossings"
    audit.metrics[metric] = audit.metrics.get(metric, 0) + 1
    audit.record(
        "confirmed",
        "calming.access",
        p,
        (
            "Fitted mapped unmarked crossing"
            if stations
            else "Inferred unmarked crossing from clear footways"
        ),
        evidence=(
            "mapped"
            if stations
            else "link" if candidates else "context" if context else "opposite_frontage"
        ),
    )


def opening(site, surfaces, evidence, audit, *, width):
    """Prefer transverse links. Context alone requires two usable footways."""
    links, context, prohibited = evidence.links, evidence.context, evidence.prohibited
    opposed, mapped = evidence.opposed, evidence.mapped
    if not 0 < width < np.inf:
        raise ValueError("Invalid pedestrian opening width")
    if prohibited:
        return None
    line = site.line
    mid = line.length / 2
    stations = [line.project(point) for point in mapped if line.distance(point) < 0.25]
    if len(stations) > 1:
        audit.record(
            "review",
            "calming.access",
            line.interpolate(mid).coords[0],
            "Resolve multiple mapped crossings",
        )
        return None
    candidates = _transverse_links(line, links)
    if stations:
        candidates = stations
    if not candidates and not (context or opposed):
        return None
    s = min(candidates, key=lambda v: abs(v - mid)) if candidates else mid
    access = _fit_opening(site, surfaces, s, width, audit)
    if access is None:
        return None
    _record_access(audit, access.centre, stations, candidates, context)
    return access


@dataclass(frozen=True)
class CrossingPosts:
    """Candidate bollards and optional maximum kerb distance in metres."""

    access: Opening | None
    bollards: Sequence
    max_kerb: float | None = None


def _check_posts(posts, asphalt, centre, audit):
    """Check both sides and every required corner without obstructing passage."""
    access, bollards, max_kerb = posts.access, posts.bollards, posts.max_kerb
    sides = set()
    corners = set()
    for p in bollards:
        if max_kerb is not None:
            point = np.round(p, 3)
            if sh.Point(point).distance(asphalt) > max_kerb + 0.001:
                audit.record(
                    "error",
                    "calming.bollard",
                    point,
                    "Keep protective bollard near the kerb",
                )
                raise ValueError("Protective bollard too far from kerb")
            delta = point - access.centre
            corners.add((np.sign(delta @ access.across), np.sign(delta @ access.along)))
        if asphalt.intersects(sh.Point(p).buffer(0.2)) or access.corridor.intersects(
            sh.Point(p).buffer(0.2)
        ):
            audit.record("error", "calming.bollard", p, "Remove obstructing bollard")
            raise ValueError("Obstructed crossing")
        sides.add(np.sign((p - access.centre) @ access.across))
    if max_kerb is not None:
        audit.metrics["validated_kerb_bollards"] = audit.metrics.get(
            "validated_kerb_bollards", 0
        ) + len(corners)
    if sides != {-1, 1} or (max_kerb is not None and len(corners) != 4):
        audit.record(
            "review", "calming.posts", centre, "Check missing crossing bollards"
        )
        return False
    return True


def validate(site, asphalt, priority, posts, audit):
    """Reject blocked travel and report incomplete or inconsistent furniture."""
    signs, giveway_direction = priority
    centre = site.line.interpolate(0.5, normalized=True).coords[0]
    lane = substring(site.line, 0.5, site.line.length - 0.5).buffer(
        site.width / 2 - 0.1, cap_style="flat"
    )
    if not asphalt.covers(lane):
        audit.record(
            "error", "calming.travel", centre, "Restore unobstructed carriageway"
        )
        raise ValueError("Blocked narrowing")
    expected = {1, -1} if site.priority else set()
    valid = (
        giveway_direction == -site.priority
        and len(signs) == len(expected)
        and {d for d, _, _ in signs} == expected
        and all(
            role == (d == site.priority) and site.ends[d].at(0)[1] @ facing < -0.95
            for d, facing, role in signs
        )
    )
    if not valid:
        audit.record(
            "review",
            "calming.priority",
            centre,
            "Check paired sign faces and yielding road paint",
        )
    if posts.access and not _check_posts(posts, asphalt, centre, audit):
        valid = False
    if valid:
        audit.metrics["validated_narrowings"] = (
            audit.metrics.get("validated_narrowings", 0) + 1
        )
    return valid


def check_finish(access, flush, raised, paint, audit):
    """Verify the assembled surfaces after other controls and paint are applied."""
    interior = access.landings.buffer(-0.005)
    if (
        interior.is_empty
        or not flush.covers(interior)
        or raised.intersects(interior)
        or paint.intersects(access.corridor.buffer(-0.005))
    ):
        audit.record(
            "error",
            "calming.finish",
            access.centre,
            "Clear paint and lower both landings",
        )
        raise ValueError("Obstructed unmarked crossing")


@dataclass(frozen=True)
class PostSpacing:
    """Preferred kerb offsets, end setback and footprint radius in metres."""

    offsets: Sequence[float]
    setback: float
    clearance: float


def post_positions(site, access, paving, spacing, reserve):
    """Try each corner in order of increasing offset, keeping the opening clear."""
    offsets, setback, clearance = spacing.offsets, spacing.setback, spacing.clearance
    for side in (-1, 1):
        for end in (-1, 1):
            for offset in offsets:
                p = np.round(
                    (
                        access.centre
                        + access.across * side * (site.width / 2 + offset)
                        + access.along * end * (access.width / 2 + setback)
                    ),
                    3,
                )
                footprint = sh.Point(p).buffer(clearance)
                if (
                    paving.covers(footprint)
                    and not access.corridor.intersects(footprint)
                    and reserve(p)
                ):
                    yield p
                    break
