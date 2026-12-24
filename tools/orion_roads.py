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
                    # On a clean surveyed hill only undo grading artifacts.
                    target = original[p] - ground[p]
                    change = np.clip(change, min(0, target), max(0, target))
                delta[p] = np.clip(change, -0.20, 0.20)
    return delta


def edge_allowance(ground, region, original, limit, caps):
    """Share the original metre-edge budget between all refinement passes."""
    x, z, slopes = road_slopes(ground, region)
    bounds = np.minimum(
        np.maximum(slopes + 0.05, road_slopes(original, region)[2]),
        np.maximum(limit, slopes),
    )
    for i, cell in enumerate(zip(z, x)):
        bounds[i] = min(bounds[i], caps.setdefault(cell, bounds[i]))
    return x, z, bounds


def _survey_supports(survey, metric, k, value, bound):
    """Retain coherent curvature or a plane across opposite shoulders."""
    nearby = slice(max(0, k - 1), k + 2)
    side = survey[metric, nearby]
    consistent = side * np.sign(value) > 0.75 * bound
    if metric == 1:
        return np.all(consistent)
    opposite = survey[5 - metric, nearby]
    return np.all(consistent & (opposite * np.sign(value) < -0.75 * bound)) and np.all(
        abs(side + opposite) < 0.04
    )


def _residual_goal(weights, free, metric, value, bound):
    """Reject corrections beyond the displacement budget or with negligible gain."""
    margin = 0.01 * sum(abs(w) for w in weights.values())
    if abs(value) - bound > sum(abs(w) * 0.20 for w in weights.values()):
        return None
    response = spread(weights, free, crossfall=metric >= 2)
    gain = sum(w * response[p] for p, w in weights.items())
    if gain > 1e-10:
        return value, max(0.85 * bound, bound - margin), weights, response, gain
    return None


def _new_samples(weights, previous):
    """Only revisit constraints that gain an editable sample in this pass."""
    return bool(weights) and (previous is None or any(not previous[p] for p in weights))


def residual_targets(fit, measured, selection):
    """Select attainable bends and banks without targeting the longitudinal grade."""
    goals = []
    free, focus, previous = selection.free, selection.focus, selection.previous
    for s, values in zip(fit.stretches, measured):
        if not (abs(values[1:]) > s.limits[1:] + 1e-6).any():
            continue
        survey = s.measure(fit.terrain.original)
        for metric, k in np.argwhere(abs(values) > s.limits + 1e-6):
            if metric == 0 or (focus and metric not in focus):
                continue
            value = values[metric, k]
            bound = s.limits[metric, 0]
            if _survey_supports(survey, metric, k, value, bound):
                continue
            weights = {
                p: w
                for p, w in s.weights(metric, k, free.shape).items()
                if free[p] and abs(w) > 1e-8
            }
            if not _new_samples(weights, previous):
                continue
            goal = _residual_goal(weights, free, metric, value, bound)
            if goal is not None:
                goals.append(goal)
    return goals


def neighbouring_limits(profiles, region, cells, focus):
    """Protect overlapping roads and limit incidental changes in grade."""
    guards = []
    grade_budget = 0.024 if focus else 0.023
    # Track other measurements sharing any sample of the correction.
    for s, values, base in profiles:
        x, z = np.floor(s.points).astype(int).T
        near = region[z.clip(0, len(region) - 1), x.clip(0, region.shape[1] - 1)].any(
            axis=0
        )
        for metric, k in np.argwhere(s.valid & near):
            weights = {
                p: w
                for p, w in s.weights(metric, k, region.shape).items()
                if p in cells and abs(w) > 1e-8
            }
            if not weights:
                continue
            value = values[metric, k]
            bound = max(
                abs(value),
                s.limits[metric, 0] - 0.005 * sum(abs(w) for w in weights.values()),
            )
            square = sum(w * w for w in weights.values())
            if metric == 0:
                guards.append(
                    (
                        value - base[0, k],
                        0.006 if abs(base[0, k]) >= s.limits[0, 0] else grade_budget,
                        weights,
                        weights,
                        square,
                    )
                )
            guards.append((value, bound, weights, weights, square))
    return guards


def _move_samples(fit, constraints, moves, step):
    """Update the shared proposal while respecting the initial 20 cm budget."""
    ground, prior = fit.terrain.ground, fit.prior
    for value, bound, weights, response, gain in constraints:
        score = value + sum(w * moves.get(p, 0) for p, w in weights.items())
        excess = score - max(-bound, min(score, bound))
        if abs(excess) < 1e-7:
            continue
        if step >= 4:
            response = weights
            gain = sum(w * w for w in weights.values())
        for p, w in response.items():
            offset = float(prior.get(p, ground[p]) - ground[p])
            moves[p] = min(
                offset + 0.2, max(offset - 0.2, moves.get(p, 0) - w * excess / gain)
            )


def retry_profiles(fit, measured, baseline, selection):
    """Alternate profile and edge projections, then let the rounded checks decide."""
    free, focus = selection.free, selection.focus
    ground, mask = fit.terrain.ground, fit.terrain.mask
    prior = fit.prior
    goals = residual_targets(fit, measured, selection)
    if not goals:
        return {}
    cells = {p for _, _, _, response, _ in goals for p in response}
    # For residuals let a second ring of road samples absorb edge constraints.
    if focus:
        cells = set(spread(dict.fromkeys(cells, 1), free))
    region = np.zeros_like(mask)
    for z, x in cells:
        region[max(0, z - 1) : z + 2, max(0, x - 1) : x + 2] = True
    constraints = goals + neighbouring_limits(
        zip(fit.stretches, measured, baseline), region, cells, focus
    )
    # The compact edge stencil needs a full neighbourhood. Clamped boundary
    # cells are still checked by apply_corrections before accepting changes.
    region &= mask
    region[[0, -1], :] = False
    region[:, [0, -1]] = False
    x, z, allowance = edge_allowance(
        ground, region, fit.terrain.original, fit.terrain.limit, fit.caps
    )
    ids, edges = edge_stencil(z * ground.shape[1] + x, ground.shape[1])
    points = list(zip(*np.divmod(ids, ground.shape[1])))
    values = np.array([ground[p] for p in points], float)
    start = np.array([prior.get(p, ground[p]) for p in points])
    active = [i for i, p in enumerate(points) if p in cells]
    lower, upper = values.copy(), values.copy()
    lower[active] = start[active] - 0.20
    upper[active] = start[active] + 0.20
    moves = {}
    # Start with smooth corrections, then project directly onto each
    # constraint to resolve conflicts where the smoothing kernels overlap.
    # The final check always uses the original edge limits on stored samples.
    # A rounded corner has 2.5 mm increments. Recover one increment
    # for a three-station bend and two for a two-point crossfall.
    reserve = 0.0025 * len(focus)
    edge_bounds = np.tile(allowance + reserve, 4)
    for step in range(120 if focus else 48):
        _move_samples(fit, constraints, moves, step)
        for i in active:
            values[i] = ground[points[i]] + moves.get(points[i], 0)
        project_edges(values, edges, (lower, upper), edge_bounds, 4)
        for i in active:
            moves[points[i]] = values[i] - ground[points[i]]
    return {p: [d] for p, d in moves.items() if abs(d) > 0.0001}


def _editable_masks(terrain, stretches):
    """Protect junctions and distinguish hard exclusions from wall contacts."""
    mask, blocked, wall_only = terrain.mask, terrain.blocked, terrain.wall_only
    free = mask & ~blocked
    # Anchors at street endpoints are shared with approaches and junctions.
    for s in stretches:
        for x, z in np.floor([s.points[0, 0], s.points[-1, 2]]).astype(int):
            free[max(0, z - 1) : z + 2, max(0, x - 1) : x + 2] = False
    # Keep the first fits clear of every protected cell. For the final
    # crossfall pass allow road samples beside buildings, never inside
    # them. A hard exclusion takes precedence even at a shared corner.
    shared = np.argwhere(mask & blocked)
    for z, x in shared:
        if wall_only is None or not wall_only[z, x]:
            free[max(0, z - 1) : z + 2, max(0, x - 1) : x + 2] = False
    shoulders = free
    if wall_only is not None:
        free = free.copy()
        for z, x in np.argwhere(wall_only):
            free[max(0, z - 1) : z + 2, max(0, x - 1) : x + 2] = False
    return free, shoulders


def _refine_profiles(fit, initial):
    """Fit jointly first, then separate bends from competing shoulder targets."""
    free, shoulders = _editable_masks(fit.terrain, fit.stretches)
    proposals = {}
    for stretch, values in zip(fit.stretches, initial):
        if (abs(values) > stretch.limits + 1e-6).any():
            delta = refine_stretch(stretch, values, fit.terrain, free)
            for point, change in delta.items():
                proposals.setdefault(point, []).append(change)
    fit.prior.update({p: fit.terrain.ground[p] for p in proposals})
    baseline = apply_corrections(fit, initial, proposals) if proposals else initial
    measured = baseline
    passes = [_Pass(free, ()), _Pass(free, (1,)), _Pass(free, (2, 3))]
    if shoulders is not free:
        passes.append(_Pass(shoulders, (2, 3), free))
    for selection in passes:
        retry = retry_profiles(fit, measured, baseline, selection)
        if retry:
            for p in retry:
                fit.prior.setdefault(p, fit.terrain.ground[p])
            measured = apply_corrections(fit, measured, retry, grade_baseline=baseline)
    return measured


def _report_profile(audit, terrain, through, s, readings):
    """Report the worst change for each profile metric, keeping original station order."""
    original, blocked = terrain.original, terrain.blocked
    old, new = readings
    for metric, issue in enumerate(("grade", "curvature", "crossfall")):
        before, after = [
            abs(m[metric:]).max(axis=0) if metric == 2 else abs(m[metric])
            for m in (old, new)
        ]
        threshold = s.limits[metric, 0]
        if max(before.max(), after.max()) <= threshold + 1e-6:
            continue
        status = "review"
        action = (
            "Compare the measured " + issue + " with the survey and junction geometry."
        )
        k = int(after.argmax())
        if after[k] <= threshold + 1e-6:
            status = "repaired"
            k = int(before.argmax())
            action = "Refined the road profile and rechecked adjacent cells."
        elif metric == 0 and terrain.can_refine:
            if supported_grade(s, new, original, blocked):
                status = "confirmed"
                action = (
                    "Retained sustained grade corroborated by the bare-earth survey."
                )
        elif metric == 2 and through and _junction_bank(s, new, terrain, through):
            status = "confirmed"
            action = "Retained terminal crossfall supported by both shoulders and the intersecting road grade."
        audit.record(
            status,
            "road." + issue,
            s.points[k, 1],
            action,
            source=s.section.source,
            before=round(float(before.max()), 5),
            after=round(float(after.max()), 5),
            threshold=threshold,
            width_m=s.section.width,
            lanes=len(s.section.widths),
        )


def validate_sections(audit, terrain, ways, sections):
    """Check final rounded terrain and retain only non-regressing local fits."""
    stretches = list(sample_stretches(ways, sections, terrain.mask))
    initial = [s.measure(terrain.ground) for s in stretches]
    measured = initial
    through = {}
    if terrain.can_refine:
        measured = _refine_profiles(ProfileFit(terrain, stretches), initial)
        for stretch, values in zip(stretches, measured):
            for node in stretch.vertices:
                through.setdefault(node, []).append((stretch, values))
    for stretch, old, new in zip(stretches, initial, measured):
        _report_profile(audit, terrain, through, stretch, (old, new))
    audit.metrics.update(
        profiled_roads=len(sections),
        profile_stations=sum(int(s.valid[0].sum()) for s in stretches),
    )


def terminal_slope(fitted, survey, step, limit):
    """Compare the last four signed slopes from the interior towards an end."""
    if len(fitted) != 4 or len(survey) != 4:
        return False
    direction = np.sign(fitted[-1])
    a, b = direction * fitted, direction * survey
    # One noisy interval is acceptable only if both profiles climb throughout
    # and their accumulated rises stay within the two-end fitting budget.
    drift = np.cumsum((a - b) * step)
    return bool(
        b[-1] >= a[-1] >= limit
        and np.min(a) >= 0.7 * limit
        and np.min(b) >= 0.3 * limit
        and np.mean(a) >= 0.8 * limit
        and np.mean(b) >= 0.8 * limit
        and np.max(abs(a - b)) <= 0.1
        and abs(drift[-1]) <= 0.1
        and np.ptp(np.r_[0, drift]) <= 0.4
    )


def _supports_bank(other, measured, terrain, crossing, bank):
    """Compare the side-road bank with three projected through-road grades."""
    node, direction = crossing
    value, surveyed_bank = bank
    blocked, original = terrain.blocked, terrain.original
    i = np.linalg.norm(other.points[:, 1] - node, axis=1).argmin()
    if (
        i == 0
        or i == len(other.points) - 1
        or np.linalg.norm(other.points[i, 1] - node) > other.step
    ):
        return False
    nearby = slice(i - 1, i + 2)
    x, z = other.points[nearby, 1].astype(int).T
    if not other.valid[0, nearby].all() or blocked[z, x].any():
        return False
    tangent = (other.points[i, 2] - other.points[i, 0]) / (2 * other.step)
    projection = tangent @ direction
    if abs(projection) < 0.9:
        return False
    slopes = (
        np.array([other.measure(original)[0, nearby], measured[0, nearby]]) * projection
    )
    if (
        np.min(slopes * np.sign(value)) >= abs(value)
        and np.max(abs(slopes - value)) <= 0.07
        and abs(slopes[0, 1] - surveyed_bank) <= 0.04
    ):
        return True
    return False


def _junction_bank(side, values, terrain, through):
    """A terminal crossfall can follow the longitudinal slope of a through road."""
    original, blocked = terrain.original, terrain.blocked
    limit = side.limits[2, 0]
    survey = side.measure(original)
    for m, k in np.argwhere(abs(values[2:]) > limit + 1e-6):
        if k not in (0, len(side.points) - 1) or len(side.points) < 2:
            return False
        m += 2
        points = side.points[k]
        node = tuple(points[0 if k == 0 else 2])
        centre = points[1]
        if not side.valid[2:, k].all():
            return False
        x, z = points[[1, 3, 4]].astype(int).T
        if blocked[z, x].any():
            return False
        # Both surveyed shoulders must form a plane, not a single high return.
        value = values[m, k]
        if abs(value - survey[m, k]) > 0.025 or abs(sum(survey[2:, k])) > 0.04:
            return False
        direction = (points[m + 1] - centre) / side.reach
        for other, measured in through.get(node, ()):
            if other.section.source == side.section.source:
                continue
            if _supports_bank(
                other, measured, terrain, (node, direction), (value, survey[m, k])
            ):
                break
        else:
            return False
    return True


def _sustained_runs(stretch, values, surveyed, excessive, limit):
    """Identify sustained climbs where integrated height drift stays within budget."""
    supported_runs = set()
    for run in np.split(excessive, np.flatnonzero(np.diff(excessive) > 1) + 1):
        if len(run) < 3:
            continue
        # Compare accumulated rise between station centres by trapezoidal
        # integration. Each end can differ by the 20 cm fitting budget.
        sign = np.sign(values[0, run[0]])
        fitted = values[0, run] * sign
        survey = surveyed[run] * sign
        error = fitted - survey
        drift = np.cumsum((error[1:] + error[:-1]) * stretch.step / 2)
        if (
            np.all(survey >= limit)
            and np.all(fitted >= limit)
            and np.all(abs(error) <= survey / 3)
            and np.ptp(np.r_[0, drift]) <= 0.40
        ):
            supported_runs.update(run)
    return supported_runs


def _supported_terminal(stretch, values, surveyed, blocked, k):
    """Check the four unblocked samples leading into a terminal slope."""
    limit = stretch.limits[0, 0]
    if k in (0, len(surveyed) - 1) and len(surveyed) >= 4:
        window = slice(3, None, -1) if k == 0 else slice(-4, None)
        x, z = stretch.points[window, 1].astype(int).T
        if (
            stretch.valid[0, window].all()
            and not blocked[z, x].any()
            and terminal_slope(values[0, window], surveyed[window], stretch.step, limit)
        ):
            return True
    return False


def _steady_grade(measured, fitted, supported, limit):
    """Require a five-station climb with consistent slope and direction."""
    return (
        len(measured) == 5
        and supported.all()
        and measured.mean() >= limit - 0.005
        and abs(measured.mean() - fitted.mean()) <= 0.015
        and abs(measured - fitted).max() <= 0.05
    )


def _local_grade(grades, surveyed, k, limit):
    """Corroborate station grades against three- and five-station survey windows."""
    same = np.sign(grades[k])
    nearby = slice(max(0, k - 2), k + 3)
    measured = surveyed[nearby] * same
    fitted = grades[nearby] * same
    # A longer baseline can corroborate a steady hill despite noisy
    # individual returns. Require a full window with no sign reversal.
    supported = np.minimum(fitted, measured) >= limit * 0.65
    if _steady_grade(measured, fitted, supported, limit):
        return True
    for i in range(len(supported) - 2):
        window = slice(i, i + 3)
        if not supported[window].all():
            continue
        if (
            abs(grades[k] - surveyed[k]) <= 0.025
            and surveyed[k] * same >= limit - 0.005
        ):
            return True
        trend = measured[window]
        if (
            trend.mean() >= limit
            and abs(trend.mean() - fitted[window].mean()) <= 0.015
            and abs(trend - fitted[window]).max() <= 0.05
        ):
            return True
    return False


def supported_grade(stretch, values, original, blocked):
    """Require sustained matching slopes at every excessive station."""
    surveyed = stretch.measure(original)[0]
    limit = stretch.limits[0, 0]
    excessive = np.flatnonzero(abs(values[0]) > limit + 1e-6)
    supported_runs = _sustained_runs(stretch, values, surveyed, excessive, limit)
    for k in excessive:
        x, z = np.floor(stretch.points[k, 1]).astype(int)
        if blocked[z, x]:
            return False
        if k in supported_runs:
            continue
        if _supported_terminal(stretch, values, surveyed, blocked, k):
            continue
        if not _local_grade(values[0], surveyed, k, limit):
            return False
    return True


def apply_corrections(fit, initial, proposals, *, grade_baseline=None):
    """Roll back edits that introduce or worsen a violation on any overlapping way."""
    terrain = fit.terrain
    ground, mask, original = terrain.ground, terrain.mask, terrain.original
    stretches = fit.stretches
    before = {cell: ground[cell] for cell in proposals}
    region = np.zeros_like(mask)
    for z, x in proposals:
        region[max(0, z - 1) : z + 2, max(0, x - 1) : x + 2] = True
    region &= mask
    x, z, allowance = edge_allowance(ground, region, original, terrain.limit, fit.caps)
    for cell, changes in proposals.items():
        ground[cell] += np.mean(changes)
    while True:
        measured = [s.measure(ground) for s in stretches]
        bad = road_slopes(ground, region)[2] > allowance + 1e-6
        revert = set()
        for i, j in zip(x[bad], z[bad]):
            revert.update((j + dz, i + dx) for dz in (-1, 0, 1) for dx in (-1, 0, 1))
        for index, (s, old, new) in enumerate(zip(stretches, initial, measured)):
            worse = abs(new) > np.maximum(abs(old), s.limits) + 1e-6
            # On an existing steep climb allow a return toward the surveyed
            # gradient, without overshooting it or creating a fresh excess.
            if worse[0].any() and abs(new[0]).max() <= abs(old[0]).max() + 1e-6:
                raw = s.measure(original)[0]
                worse[0] &= ~(
                    (abs(old[0]) > s.limits[0, 0] + 1e-6)
                    & ((raw - new[0]) * (new[0] - old[0]) >= 0)
                )
            if grade_baseline is not None:
                reference = grade_baseline[index][0]
                # Allow for rounding after the solver’s grade constraints.
                tolerance = np.where(abs(reference) >= s.limits[0, 0], 0.01, 0.025)
                worse[0] |= abs(new[0] - reference) > tolerance
            for metric, k in np.argwhere(worse):
                revert.update(s.weights(metric, k, ground.shape))
        affected = revert.intersection(proposals)
        if not affected:
            return measured
        _rollback_halo(ground, proposals, before, affected)


def _rollback_halo(ground, proposals, before, affected):
    """Undo rejected cells together with the one-cell smoothing halo."""
    # Include the one-cell smoothing halo so a rejected correction
    # does not leave its outer samples behind.
    affected.update(
        proposals.keys()
        & {
            (z + dz, x + dx)
            for z, x in affected
            for dz in (-1, 0, 1)
            for dx in (-1, 0, 1)
        }
    )
    for cell in affected:
        ground[cell] = before[cell]
        del proposals[cell]


def yield_setbacks(controls, clearance):
    """Measure upstream holding distances to the edge of each priority corridor.

    Supply incoming Approach and polygon pairs. Key the result by the directed
    final axis edge so a two-way street's departing traffic stays unaffected.
    """
    if not 0 < clearance < np.inf:
        raise ValueError("Invalid junction clearance")
    result = {}
    for arm, corridor in controls:
        vertices = list(arm.line.coords)
        joint = arm.line.interpolate(arm.station)
        index = min(
            range(len(vertices)), key=lambda i: joint.distance(sh.Point(vertices[i]))
        )
        end = vertices[index]
        start = vertices[index - arm.direction]
        edge = sh.LineString([start, end])
        if not corridor.covers(sh.Point(end)):
            continue
        # Use the connected overlap at the mouth even when another bend of
        # the same road also intersects the upstream lane.
        for part in sh.get_parts(edge & corridor):
            if part.distance(sh.Point(end)) < 1e-6:
                result[start, end] = part.length + clearance
    return result


def deck_lane(deck, position, heading, width, offset):
    """Project a running station onto a compatible straight deck lane in metres.

    Supply a span on the same carriageway. Ignore crossing traffic and stations
    beyond the seats or farther than half a deck width from the target lane.
    """
    a, b = np.asarray(deck.coords)
    length = np.linalg.norm(b - a)
    if not length or not 0 < width or abs(offset) >= width / 2:
        raise ValueError("Invalid deck lane")
    axis = (b - a) / length
    alignment = heading @ axis
    if abs(alignment) <= 0.8 * np.linalg.norm(heading):
        return None
    along = (position - a) @ axis
    if not 0 <= along <= length:
        return None
    target = a + along * axis + np.sign(alignment) * offset * axis[::-1] * [-1, 1]
    return target if np.linalg.norm(position - target) <= width / 2 else None


def lane_centres(widths, *, reverse=False):
    """Return signed lane offsets in metres, ordered from negative to positive.

    Supply widths from left to right along the mapped east/south axis.
    For reverse travel return offsets in the driver's reversed frame.
    """
    if not len(widths) or not np.isfinite(widths).all() or min(widths) <= 0:
        raise ValueError("Expected positive finite lane widths")
    if reverse:
        widths = widths[::-1]
    total = sum(widths)
    return [sum(widths[:i]) + width / 2 - total / 2 for i, width in enumerate(widths)]


def _connect_corridor(edge, groups, shared, neighbours, group):
    """Assign one resource to opposing lanes through degree-two continuations."""
    pending = [edge]
    while pending:
        a, b = pending.pop()
        if (a, b) in groups:
            continue
        groups[a, b] = groups[b, a] = group
        for p in (a, b):
            if len(neighbours[p]) == 2:
                pending.extend((p, q) for q in neighbours[p] if (p, q) in shared)


def _shared_groups(sections, shared, rings, neighbours):
    """Validate opposing travel and number distinct single-track corridors."""
    # Both directions and all degree-two continuations share a resource.
    # An ordinary branch splits the corridor into separate encounters.
    groups = {}
    if shared:
        available = {(a, b) for _, _, a, b in sections}
        if any(
            (b, a) not in shared or (a, b) not in available or (a, b) in rings
            for a, b in shared
        ):
            raise ValueError("Expected opposing shared lanes outside rings")
        group = 0
        for edge in sorted(shared):
            if edge in groups:
                continue
            group += 1
            _connect_corridor(edge, groups, shared, neighbours, group)
    return groups


def lane_features(sections, rings, shared=frozenset()):
    """Index circulating segments, junctions and available exits by station range.

    Ring membership uses directed axis endpoints. Count distinct physical arms,
    so a second lane or the reverse direction alone never creates a junction.
    """
    neighbours = {}
    departures = set()
    for _, _, a, b in sections:
        neighbours.setdefault(a, set()).add(b)
        neighbours.setdefault(b, set()).add(a)
        if (a, b) not in rings:
            departures.add(a)
    groups = _shared_groups(sections, shared, rings, neighbours)
    result = []
    for first, last, a, b in sections:
        ring = (a, b) in rings
        flags = (
            int(ring) + 2 * (len(neighbours[b]) >= 3) + 4 * (ring and b in departures)
        )
        flags |= groups.get((a, b), 0) << 3
        if flags:
            result.append((first, last, flags))
    return result


def _join_segments(segments, starts, nodes, branches):
    """Rank outgoing lanes and record the best continuation and alternate turns."""
    for last, joint, tangent, offset in segments:
        choices = {}
        for first, heading, side, end in starts.get(joint, ()):
            delta = np.subtract(nodes[first][:2], nodes[last][:2])
            alignment = tangent @ heading
            if alignment < -0.15 or delta @ (tangent + heading) <= 0.05:
                continue
            candidate = (1 - alignment + 0.15 * abs(side - offset), first)
            if end not in choices or candidate < choices[end]:
                choices[end] = candidate
        ranked = sorted(choices.values())
        nodes[last][3] = ranked[0][1] if ranked else last
        if branches is not None:
            branches.extend((last, first) for _, first in ranked[1:])


def lane_links(lanes, setbacks=None, branches=None, sections=None):
    """Join directed offset lanes at shared survey nodes, favouring through travel.

    Inputs are axis endpoints, signed left-normal offset and speed, in SI units.
    Return X, Z, speed, next index and upstream yield distance. Self-links end a route.
    If supplied, append alternate (source, target) indices to branches, selecting
    the closest compatible lane on each distinct outgoing axis. Optional sections
    receive the first and last station indices and both directed axis endpoints.
    """
    starts = {}
    segments = []
    nodes = []
    for a, b, offset, speed in lanes:
        axis = np.subtract(b, a)
        length = np.linalg.norm(axis)
        if not (0.1 <= length < np.inf and 0 < speed < np.inf and np.isfinite(offset)):
            raise ValueError("Invalid directed lane")
        tangent = axis / length
        lateral = tangent[::-1] * [-offset, offset]
        # Leave room on both sides of a junction to join offset centre lines.
        trim = min(2.5, length / 3)
        start = a + lateral + trim * tangent
        end = b + lateral - trim * tangent
        count = max(1, int(np.ceil((length - 2 * trim) / 4)))
        first = len(nodes)
        starts.setdefault(a, []).append((first, tangent, offset, b))
        for x, z in np.linspace(start, end, count + 1):
            nodes.append([float(x), float(z), speed, len(nodes) + 1, 0.0])
        if setbacks and (a, b) in setbacks:
            nodes[-1][4] = max(0.0, setbacks[a, b] - trim)
        if sections is not None:
            sections.append((first, len(nodes) - 1, a, b))
        segments.append((len(nodes) - 1, b, tangent, offset))
    _join_segments(segments, starts, nodes, branches)
    return nodes
