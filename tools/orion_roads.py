"""Project-supplied road cross sections and metre-scale geometry checks."""

from dataclasses import dataclass, field, replace
import numpy as np
import shapely as sh
from orion_geography import corners, road_slopes, edge_stencil, project_edges



@dataclass(frozen=True)
class RoadProfile:
    """Running lane metres, default count, rise/run ratios and grade change per metre."""

    lane_width: float
    lanes: int
    camber: float
    grade: float
    crossfall: float
    curvature: float
    retain_camber: bool = False

    def __post_init__(self):
        values = [self.lane_width, self.grade, self.crossfall, self.curvature]
        if (
            not np.isfinite(values).all()
            or min(values) <= 0
            or not 0 <= self.camber <= self.crossfall
            or not isinstance(self.lanes, int)
            or not 1 <= self.lanes <= 16
        ):
            raise ValueError("Invalid road profile")


@dataclass(frozen=True)
class RoadSection:
    """Resolved widths ordered across one mapped carriageway, in metres."""

    profile: RoadProfile
    widths: tuple
    source: str

    def __post_init__(self):
        if (
            not self.widths
            or not np.isfinite(self.widths).all()
            or min(self.widths) <= 0
        ):
            raise ValueError("Expected positive finite lane widths")

    def boundaries(self, line):
        """Yield internal lane lines, splitting disconnected offsets at sharp bends."""
        for offset in self.dividers:
            yield from sh.get_parts(sh.offset_curve(line, offset) if offset else line)

    @property
    def width(self):
        """Return total running width."""
        return sum(self.widths)

    @property
    def dividers(self):
        """Offsets from centre, negative on the left in east/south coordinates."""
        return [
            sum(self.widths[:i]) - self.width / 2 for i in range(1, len(self.widths))
        ]


def crossing_ends(roads, spans):
    """Return both abutments of each deck crossing a ground carriageway."""
    index = sh.STRtree(list(roads))
    return frozenset(
        span.coords[i]
        for span in spans
        if len(index.query(span, predicate="crosses"))
        for i in (0, -1)
    )


def roundabout_limits(lines, members):
    """Index simple closed rings and the external approaches that meet them.

    Merge only exact endpoints of designated sections. A nearby road, a road
    through the interior or an incomplete arc cannot establish an island cut.
    The protected polygon ends at the centreline, inside the circulating lane.
    """
    members = set(members)
    rings, cuts = {}, {}
    endpoints = {}
    for i, line in enumerate(lines):
        for node in (line.coords[0], line.coords[-1]):
            endpoints.setdefault(node, set()).add(i)
    arcs = sh.MultiLineString([lines[i] for i in sorted(members)])
    for loop in sh.get_parts(sh.line_merge(arcs)):
        if not loop.is_ring:
            continue
        region = sh.Polygon(loop)
        incident = set().union(*(endpoints.get(p, ()) for p in loop.coords))
        for i in incident:
            if i in members:
                if loop.covers(lines[i]):
                    rings[i] = region
            elif region.relate_pattern(lines[i], "F********"):
                # The approach centreline never enters the island.
                cuts.setdefault(i, []).append(region)
    return rings, {i: sh.union_all(parts) for i, parts in cuts.items()}


def island_paths(roads, rings, paths):
    """Return ring member indices with a mapped path inside the island.

    Supply centre lines and full widths in metres, the closed polygons from
    roundabout_limits and independent same-level path axes. A touch at the
    kerb or an approach ending on the circulating lane is insufficient.
    """
    groups = {}
    for i, region in rings.items():
        groups.setdefault(region, []).append(i)
    tree = sh.STRtree(list(paths))
    supported = set()
    for region, members in groups.items():
        pavement = sh.union_all([roads[i][0].buffer(roads[i][1] / 2) for i in members])
        island = region - pavement
        if any(
            island.relate_pattern(tree.geometries[j], "T********")
            for j in tree.query(island)
        ):
            supported.update(members)
    return supported


def _split_arms(arms, roads):
    """Identify a complete stem and complementary branches of matching width."""
    if len(arms) != 3 or len({a.road for a in arms}) != 3:
        return None
    stems = [a for a in arms if roads[a.road][2] == 0]
    branches = [a for a in arms if roads[a.road][2] in (-1, 1)]
    if len(stems) != 1 or len(branches) != 2:
        return None
    if {a.direction * roads[a.road][2] for a in branches} != {-1, 1}:
        return None
    stem = stems[0]
    width = roads[stem.road][1]
    if abs(width - sum(roads[a.road][1] for a in branches)) > 0.001:
        return None
    if any(a.length != a.line.length for a in arms):
        return None
    return stem, branches, width


def _oriented_edge(arm, side, edge):
    """Align the first-segment extension with the digitised road direction."""
    if arm.direction > 0:
        edge = edge.reverse()
    return arm.road, -side * arm.direction, edge


def split_edges(roads):
    """Meet a two-way road with complementary one-way arms.

    Supply (line, width, flow), with flow 0 for two-way, +/-1 for travel
    along/against the line and None for excluded roads. Return edge extensions
    by arm, signed for single-sided buffers in the original way direction.
    """
    from orion_roadside import approaches

    result = {}
    for node, arms in approaches(line for line, _, _ in roads).items():
        split = _split_arms(arms, roads)
        if split is None:
            continue
        stem, branches, width = split
        origin, forward, _ = stem.at(0)
        normal = forward[::-1] * [-1, 1]
        fitted = {}
        for a in branches:
            # Intersect the extended stem edge with the outer offset of
            # the first segment only. Never cut across a subsequent bend.
            delta = np.subtract(a.line.coords[-2 if a.direction == 1 else 1], origin)
            reach = np.linalg.norm(delta)
            if reach < 1:
                break
            outward = delta / reach
            along = forward @ outward
            across = normal @ outward
            if along < 0.8 or abs(across) < 0.05:
                break
            side = np.sign(across)
            start = side * normal * width / 2
            run = (width * along - roads[a.road][1]) / (2 * abs(across))
            end = start + run * forward
            if run <= 0 or end @ outward > reach:
                break
            edge = sh.LineString([origin + start, origin + end])
            # The walk uses the signed side of the original digitised line.
            fitted[side] = _oriented_edge(a, side, edge)
        if len(fitted) == 2:
            for i, sign, edge in fitted.values():
                result.setdefault(i, []).append(
                    (sign, edge, sh.Polygon([node, *edge.coords]))
                )
    return result


def path_finishes(available, routes, *, precision=0.001):
    """Partition clipped paths by material, independently of carriageway width.

    Each route supplies a footprint, an asphalt preference and whether it was
    surveyed. Explicit non-asphalt wins a tie. Keep unmatched landings intact.
    """
    if not 0 < precision < np.inf:
        raise ValueError("Invalid path precision")
    dark, protected = [], []
    for shape, asphalt, explicit in routes:
        if asphalt:
            dark.append(shape)
        elif explicit:
            protected.append(shape)
    if not dark:
        return available, sh.Polygon()

    def merge(parts):
        return sh.union_all(parts, grid_size=precision)

    # A path touching a clip boundary can leave isolated points or lines.
    # Keep only area before the next fixed-precision overlay.
    def areas(shape):
        parts = sh.get_parts(shape)
        return merge(parts[sh.get_type_id(parts) == 3])

    mask = areas(merge(dark) - merge(protected))
    available = areas(available)
    asphalt = areas(sh.intersection(available, mask, grid_size=precision))
    other = sh.difference(available, mask, grid_size=precision)
    if abs(available.area - other.area - asphalt.area) > precision * available.length:
        raise ValueError("Path finishes do not cover the supplied footprint")
    return other, asphalt


@dataclass(frozen=True)
class FrontagePolicy:
    """Walk width and footprint search radius in metres, and required urban fraction."""

    width: float
    reach: float
    coverage: float


def frontage_walks(roads, districts, buildings, paths, policy):
    """Yield paired verges on project-selected streets with developed frontage.

    Require two nearby footprints and a minimum fraction of mapped urban
    centreline. Keep the verges local to that land and clear of mapped paths.
    """
    width, reach, coverage = policy.width, policy.reach, policy.coverage

    if not (0 < width < np.inf and 0 < reach < np.inf and 0 < coverage <= 1):
        raise ValueError("Invalid frontage dimensions")
    urban = sh.union_all(districts)
    footprints = sh.STRtree(buildings)
    separate = sh.STRtree(paths)
    for line, size in roads:
        inside = line & urban
        if not inside.length or inside.length < coverage * line.length:
            continue
        if len(footprints.query(inside, predicate="dwithin", distance=reach)) < 2:
            continue
        radius = size / 2
        band = line.buffer(radius + width, cap_style="flat") - line.buffer(radius)
        band &= inside.buffer(radius + width)
        conflicts = separate.query(band, predicate="intersects")
        if len(conflicts):
            band -= sh.union_all(separate.geometries.take(conflicts))
        if band.area > 0:
            yield band


def footway_surface(line, offset, *, approach=None, ring=None, explicit=False):
    """Keep approach walks outside rings and allow surveyed inner walks."""
    if ring is not None:
        # Match the source arc to the merged ring even when it runs in
        # reverse. Round caps close wedges where consecutive arcs meet.
        start, end = next(
            (a, b) for a, b in zip(line.coords, list(line.coords)[1:]) if a != b
        )
        boundary = ring.exterior
        points = list(boundary.coords)
        forward = points[points.index(start) + 1] == end
        inside = (offset > 0) == (forward == boundary.is_ccw)
        if inside and not explicit:
            return sh.Polygon()
        band = line.buffer(abs(offset))
        return band & ring if inside else band - ring
    walk = line.buffer(offset, single_sided=True)
    return walk if approach is None else walk - approach


def _incident_arms(roads):
    """Index both directions at each non-degenerate segment endpoint."""
    arms = {}
    for index, (line, width) in enumerate(roads):
        points = list(line.coords)
        for a, b in zip(points, points[1:]):
            if a == b:
                continue
            for node, neighbour in ((a, b), (b, a)):
                delta = np.subtract(neighbour, node)
                length = np.linalg.norm(delta)
                arms.setdefault(node, []).append((index, delta / length, length, width))

    return arms


def _covered_cut(incident, index, tangent, normal, width):
    """Require both corners of the cut to lie inside transverse arms."""
    # A forward continuation means this may be a split through
    # road. Retain its join even if a narrower street crosses it.
    if any(
        direction @ tangent < -abs(direction @ normal)
        for owner, direction, _, _ in incident
        if owner != index
    ):
        return False
    sides = set()
    for owner, direction, reach, other_width in incident:
        if owner == index or other_width >= width:
            continue
        # Project each half of the proposed flat end onto the arm.
        # Its outer corner must fall within the arm's length and
        # half-width. Prefer transverse arms over continuations.
        across = direction @ normal
        along = abs(direction @ tangent)
        if (
            abs(across) > along
            and width * abs(across) / 2 <= reach
            and width * along <= other_width
        ):
            sides.add(np.sign(across))
    return len(sides) == 2


def junction_ends(roads):
    """Return flat ends per ground road where the whole cut lies in a through road.

    Index exact shared vertices, including interior vertices and split ways.
    A geometric crossing on another level supplies no connecting arms.
    """
    roads = list(roads)
    arms = _incident_arms(roads)
    ends = [set() for _ in roads]
    for index, (line, width) in enumerate(roads):
        if line.is_closed:
            continue
        for end, adjacent in ((0, 1), (-1, -2)):
            node = line.coords[end]
            incident = arms.get(node, ())
            if len(incident) < 3:
                continue
            tangent = np.subtract(line.coords[adjacent], node)
            length = np.linalg.norm(tangent)
            if not length:
                continue
            tangent /= length
            normal = tangent[::-1] * [-1, 1]
            if _covered_cut(incident, index, tangent, normal, width):
                ends[index].add(node)
    return ends


def road_surface(line, width, ends, approach=None):
    """Stop asphalt at supported junctions and decks. Round the remaining ends."""
    joined = [line.coords[i] in ends for i in (0, -1)]
    if not any(joined):
        surface = line.buffer(width / 2)
    else:
        surface = line.buffer(width / 2, cap_style="flat")
        for index, connected in zip((0, -1), joined):
            if not connected:
                surface |= sh.Point(line.coords[index]).buffer(width / 2)
    return surface if approach is None else surface - approach


def shared_deck_ends(ways):
    """Index endpoints of two-way single-lane decks with pedestrian access."""
    return {
        (points[i], tags["highway"])
        for points, tags in ways
        if len(points) >= 2
        and "highway" in tags
        and tags.get("bridge", "no") != "no"
        and tags.get("lanes") == "1"
        and tags.get("oneway", "no") in ("no", "0", "false")
        and tags.get("foot") in ("yes", "designated")
        and tags.get("sidewalk") not in ("no", "none", "separate")
        for i in (0, -1)
    }


@dataclass(frozen=True)
class SharedDeckWidths:
    """Running lane and per-side walkway allowances in metres."""

    single_width: float
    walkway: float


def shared_profile(profile, tags, points, ends, widths):
    """Estimate the full shared surface without adding traffic lanes.

    Use the project walkway allowance on a shared deck and the ordinary
    class envelope on its two-way approaches. Explicit dimensions win.
    """
    if (
        not points
        or tags.get("lanes") != "1"
        or tags.get("oneway", "no") not in ("no", "0", "false")
        or "width" in tags
        or "width:lanes" in tags
        or not any((points[i], tags["highway"]) in ends for i in (0, -1))
    ):
        return profile
    if tags.get("bridge", "no") != "no":
        sides = 1 if tags.get("sidewalk") in ("left", "right") else 2
        width = widths.single_width + sides * widths.walkway
    else:
        width = max(widths.single_width, profile.lanes * profile.lane_width)
    return replace(profile, lane_width=width, lanes=1, retain_camber=True)


def _lane_count(tags, errors):
    """Reconcile declared lane counts with directional totals."""

    def count(key):
        value = tags.get(key)
        if value is None:
            return None
        if (
            not str(value).isdecimal()
            or len(str(value)) > 2
            or not 1 <= int(value) <= 16
        ):
            errors.append(key)
            return None
        return int(value)

    lanes = count("lanes")
    forward, backward = count("lanes:forward"), count("lanes:backward")
    if forward and backward:
        total = forward + backward + (count("lanes:both_ways") or 0)
        if total > 16 or (lanes and lanes != total):
            errors.append("directional counts")
        else:
            lanes = total
    return lanes


def _metres(value, errors):
    """Record malformed and out-of-range measurements for review."""
    try:
        width = float(str(value).strip().removesuffix("m"))
        if 0 < width < 100:
            return width
    except ValueError:
        errors.append("width")
        return None
    errors.append("width")
    return None


def _valid_widths(widths, lanes):
    """Check that each lane has a measurement and any explicit count agrees."""
    return (
        None not in widths and len(widths) <= 16 and (not lanes or lanes == len(widths))
    )


def _lane_widths(profile, tags, lanes, errors):
    """Prefer per-lane measurements consistent with the total carriageway width."""
    widths = ()
    if "width:lanes" in tags:
        widths = tuple(_metres(w, errors) for w in tags["width:lanes"].split("|"))
        if not _valid_widths(widths, lanes):
            widths = ()
            errors.append("width:lanes")
    width = _metres(tags["width"], errors) if "width" in tags else None
    if widths and width and abs(sum(widths) - width) > 0.01:
        errors.append("conflicting widths")
        widths = ()
    if not widths:
        lanes = lanes or profile.lanes
        widths = (width / lanes if width else profile.lane_width,) * lanes
    return widths


def resolve_section(profile, tags, source, audit=None, point=None):
    """Prefer measured dimensions over lane counts and project defaults."""
    errors = []

    lanes = _lane_count(tags, errors)
    widths = _lane_widths(profile, tags, lanes, errors)
    if (
        min(widths) < profile.lane_width * 0.65
        or max(widths) > profile.lane_width * 1.6
    ):
        errors.append("implausible lane width")
    if errors and audit is not None:
        audit.record(
            "review",
            "road.width",
            point,
            "Check " + ", ".join(dict.fromkeys(errors)) + ".",
            source=source,
            width_m=sum(widths),
            lanes=len(widths),
        )
    if tags.get("oneway") == "-1":
        widths = widths[::-1]
    return RoadSection(profile, widths, source)


@dataclass
class Stretch:
    """Sample coordinates, visibility and metre spacing for a clipped way."""

    section: RoadSection
    points: np.ndarray
    valid: np.ndarray
    step: float
    vertices: tuple = ()

    def measure(self, grid):
        """Return signed grade, grade change per metre and two crossfalls."""
        i, j = np.floor(self.points).astype(int).T
        u, v = self.points.T - [i, j]
        a, b, c, d = corners(grid, i, j)
        heights = a + (b - a) * u + (d - a) * v + (a + c - b - d) * np.minimum(u, v)
        previous, centre, following, left, right = heights
        values = np.array(
            [
                (following - previous) / (2 * self.step),
                (previous - 2 * centre + following) / self.step**2,
                (left - centre) / self.reach,
                (right - centre) / self.reach,
            ]
        )
        return np.where(self.valid, values, 0)

    @property
    def reach(self):
        return self.section.width * 0.4

    @property
    def limits(self):
        p = self.section.profile
        return np.array([p.grade, p.curvature, p.crossfall, p.crossfall])[:, None]

    def weights(self, metric, k, shape):
        """Differentiate the triangle measurement with respect to metre samples."""
        scales = (
            (-1, 0, 1, 0, 0),
            (1, -2, 1, 0, 0),
            (0, -1, 0, 1, 0),
            (0, -1, 0, 0, 1),
        )
        divisor = (2 * self.step, self.step**2, self.reach, self.reach)[metric]
        result = {}
        for (x, z), scale in zip(self.points[k], scales[metric]):
            if not scale:
                continue
            i, j = int(np.floor(x)), int(np.floor(z))
            u, v = x - i, z - j
            for dx, dz, w in (
                (0, 0, 1 - max(u, v)),
                (1, 0, max(u - v, 0)),
                (1, 1, min(u, v)),
                (0, 1, max(v - u, 0)),
            ):
                if not w:
                    continue
                a, b = max(1, min(i + dx, shape[1] - 1)), max(
                    1, min(j + dz, shape[0] - 1)
                )
                for cell in ((b, a), (b - 1, a), (b, a - 1), (b - 1, a - 1)):
                    result[cell] = result.get(cell, 0) + w * scale / (4 * divisor)
        return result


def sample_stretches(ways, sections, mask):
    """Keep invalid stations out of measurements without shortening baselines."""

    def inside(points):
        x, z = np.floor(points).astype(int).T
        return (
            (x >= 0)
            & (z >= 0)
            & (x < mask.shape[1])
            & (z < mask.shape[0])
            & mask[z.clip(0, mask.shape[0] - 1), x.clip(0, mask.shape[1] - 1)]
        )

    bounds = sh.box(0, 0, *mask.shape[::-1])
    for (way, width), section in zip(ways, sections):
        for line in sh.get_parts(way & bounds):
            if line.length < 6:
                continue
            stations = np.linspace(0, line.length, int(line.length / 3) + 1)
            step = stations[1]
            points = sh.get_coordinates(sh.line_interpolate_point(line, stations))
            valid = inside(points)
            along = valid[2:] & valid[1:-1] & valid[:-2]
            centre = points[1:-1]
            tangent = points[2:] - points[:-2]
            lengths = np.linalg.norm(tangent, axis=1)
            normal = tangent[:, ::-1] * [-1, 1] / np.maximum(lengths[:, None], 0.001)
            edges = [centre + side * 0.4 * width * normal for side in (-1, 1)]
            sides = [inside(edge) & valid[1:-1] & (lengths > step) for edge in edges]
            yield Stretch(
                section,
                np.stack([points[:-2], centre, points[2:], *edges], axis=1),
                np.array([along, along, *sides]),
                step,
                tuple(line.coords[1:-1]),
            )


def spread(weights, free, *, crossfall=False):
    """Distribute one measurement over a triangular kernel on free road samples."""
    response = {}
    for (z, x), weight in weights.items():
        # Crossfall is edge minus centre. Prefer moving the shoulder.
        if crossfall and weight < 0:
            weight *= 0.1
        for dz in (-1, 0, 1):
            for dx in (-1, 0, 1):
                cell = z + dz, x + dx
                if (
                    0 <= cell[0] < len(free)
                    and 0 <= cell[1] < free.shape[1]
                    and free[cell]
                ):
                    response[cell] = response.get(cell, 0) + weight * (2 - abs(dx)) * (
                        2 - abs(dz)
                    )
    return response


@dataclass(frozen=True)
class RoadTerrain:
    """Editable metre grid and road footprint with optional survey and exclusion masks."""

    ground: np.ndarray
    mask: np.ndarray
    original: np.ndarray | None = None
    blocked: np.ndarray | None = None
    limit: float = 0.30
    wall_only: np.ndarray | None = None

    @property
    def can_refine(self):
        """Only edit with both independent survey evidence and a protection mask."""
        return self.original is not None and self.blocked is not None


@dataclass
class ProfileFit:
    """Retain shared edge budgets and pre-edit heights across refinement passes."""

    terrain: RoadTerrain
    stretches: list
    caps: dict = field(default_factory=dict)
    prior: dict = field(default_factory=dict)


@dataclass(frozen=True)
class _Pass:
    """Metric selection and editable cells for one projection pass."""

    free: np.ndarray
    focus: tuple
    previous: np.ndarray | None = None


def refine_stretch(stretch, values, terrain, free):
    """Project short outliers onto the profile limits using bounded corrections."""
    ground = terrain.ground
    survey = stretch.measure(terrain.original)

    constraints = []
    restore = set()
    for metric, k in np.argwhere(abs(values) > stretch.limits + 1e-6):
        bound = stretch.limits[metric, 0]
        # Never cut a climb supported by the original survey. Similarly keep
        # a coherent bank or vertical curve seen at successive stations.
        if metric == 0 and abs(survey[metric, k]) >= bound:
            continue
        nearby = slice(max(0, k - 1), k + 2)
        observed = survey[metric, nearby]
        if (
            metric != 0
            and len(observed) >= 2
            and np.all(observed * np.sign(values[metric, k]) > bound * 0.75)
        ):
            continue
        weights = stretch.weights(metric, k, ground.shape)
        weights = {p: w for p, w in weights.items() if free[p] and abs(w) > 1e-8}
        if weights:
            response = spread(weights, free)
            gain = sum(w * response[p] for p, w in weights.items())
            constraints.append((weights, response, gain, values[metric, k], bound))
            if abs(survey[0, k]) >= stretch.limits[0, 0] and np.all(
                abs(survey[1:, nearby]) <= stretch.limits[1:]
            ):
                restore.update(response)
    return _project_outliers(constraints, restore, terrain)


def _project_outliers(constraints, restore, terrain):
    """Bound survey restoration and local displacement in metres."""
    ground, original = terrain.ground, terrain.original
    delta = {}
    for _ in range(12):
        for weights, response, gain, value, bound in constraints:
            residual = value + sum(w * delta.get(p, 0) for p, w in weights.items())
            # Allow one centimetre of sample rounding, capped at 15% of the limit.
            margin = max(
                0.85 * bound, bound - 0.01 * sum(abs(w) for w in weights.values())
            )
            excess = residual - np.clip(residual, -margin, margin)
            if abs(excess) < 1e-6:
                continue
            correction = excess / gain
            for p, w in response.items():
                change = delta.get(p, 0) - w * correction
                if p in restore:
                    # On a clean surveyed hill only undo grading artefacts.
                    target = original[p] - ground[p]
                    change = np.clip(change, min(0, target), max(0, target))
                delta[p] = np.clip(change, -0.20, 0.20)
    return delta

from orion_roads_mesh import (
    edge_allowance,
    _survey_supports,
    _residual_goal,
    _new_samples,
    residual_targets,
    neighbouring_limits,
    _move_samples,
    retry_profiles,
    _editable_masks,
    _refine_profiles,
    _report_profile,
    validate_sections,
    terminal_slope,
    _supports_bank,
    _junction_bank,
    _sustained_runs,
    _supported_terminal,
    _steady_grade,
    _local_grade,
    supported_grade,
    apply_corrections,
    _rollback_halo,
    yield_setbacks,
    deck_lane,
    lane_centres,
    _connect_corridor,
    _shared_groups,
    lane_features,
    _join_segments,
    lane_links,
)
