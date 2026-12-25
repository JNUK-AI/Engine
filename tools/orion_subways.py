"""Fit two-level pedestrian crossings to a triangulated metre heightfield."""

from dataclasses import dataclass
import math
import numpy as np
import shapely as sh
from shapely.ops import substring
from orion_geography import elevation, edge_points, terrain_vertices


@dataclass(frozen=True)
class Access:
    """Centreline directed away from the tunnel, clear width and stair flag."""

    line: sh.LineString
    width: float
    stairs: bool


@dataclass(frozen=True)
class Profile:
    """Reconstruction dimensions and ramp screening limit in metres and rise/run."""

    width: float
    clearance: float
    slab: float
    rise: float
    going: float
    grade: float
    parapet: float
    handrail: float
    drop: float


def underside(roof, grid, slab):
    """The lowest point of each clipped terrain triangle is at a vertex."""
    return min(elevation(grid, p) for p in terrain_vertices(roof)) - slab


def rectangle(a, b, normal):
    return sh.Polygon([a - normal, a + normal, b + normal, b - normal])


@dataclass(frozen=True)
class SubwaySite:
    """Borrow the terrain grid, surface exclusions and adjacent path widths in metres."""

    grid: np.ndarray
    blocked: sh.Geometry
    paths: tuple | list = ()


@dataclass(frozen=True)
class _Tunnel:
    """Opposite portal centres, longitudinal axis and transverse half-width vector."""

    a: np.ndarray
    b: np.ndarray
    axis: np.ndarray
    half: np.ndarray


def _branches(paths, coords, along):
    """Locate transverse paths attached to the access tip."""

    # A lateral shift can take the ramp through its own connecting path.
    # End the cut before a transverse branch at the mapped surface node.
    branches = []
    for route, _ in paths:
        if route.distance(sh.Point(coords[1])) > 0.001:
            continue
        for a, b in zip(route.coords, list(route.coords)[1:]):
            delta = np.subtract(b, a)
            if coords[1] in (a, b) and abs(delta @ along) < 0.5 * np.linalg.norm(delta):
                branches.append(sh.LineString([a, b]))

    return branches


def _access_frame(point, inward, access):
    """Validate the mapped approach and orient its offset toward open ground."""

    coords = list(access.line.coords)
    delta = np.subtract(coords[1], point)
    length = np.linalg.norm(delta)
    if not 4 < length <= 75 or not 1 <= access.width <= 4:
        raise ValueError("Insufficient access length or width")
    along = delta / length
    normal = along[::-1] * [-1, 1]
    if normal @ inward > 0:
        normal = -normal
    half = normal * access.width / 2

    return coords, length, along, normal, half


def _blocks_branch(offset, access, branches, end):
    """Keep offset ramps away from transverse branches."""

    if (
        offset
        and not access.stairs
        and any(r.distance(sh.Point(end)) < access.width / 2 for r in branches)
    ):
        return True

    return False


def approach(point, inward, access, site, levels):
    """Fit a straight leg within one path width of the mapped alignment."""
    blocked, grid, paths = site.blocked, site.grid, site.paths
    floor, profile = levels
    coords, length, along, normal, half = _access_frame(point, inward, access)
    branches = _branches(paths, coords, along)
    # A path alongside the road may share its estimated verge. Move outwards
    # only enough to keep the entire running width clear of the upper street.
    for run in np.arange(length, 4, -0.5):
        for offset in np.arange(0, access.width + 0.001, 0.25):
            origin = point + offset * normal
            start = origin + along * 2
            end = origin + along * run
            if _blocks_branch(offset, access, branches, end):
                continue
            surface = rectangle(start, end, half)
            if blocked.intersects(surface):
                continue
            height = elevation(grid, end)
            if height < floor or any(
                abs(elevation(grid, end + side * half) - height) > 0.30
                for side in (-1, 1)
            ):
                continue
            count = (
                math.ceil(abs(height - floor) / profile.rise) if access.stairs else 1
            )
            if access.stairs:
                available = run - count * profile.going
                if count < 1 or available < 1.25:
                    continue
                start = origin + along * min(2.0, available)
            return start, end, half, height, count
    raise ValueError("No clear route from landing to surface")


def _portals(tunnel, site, profile):
    """Collect candidate depths and headroom at each portal."""
    a, b, axis, half = tunnel.a, tunnel.b, tunnel.axis, tunnel.half
    blocked, grid = site.blocked, site.grid
    middle = (a + b) / 2
    limit = min(4.5, np.linalg.norm(b - a) / 2 - 2)
    portals = []
    for point, inward in ((a, axis), (b, -axis)):
        choices = []
        for depth in np.arange(1.25, limit + 0.001, 0.125):
            mouth = point + depth * inward
            if blocked.intersects(rectangle(point - inward, mouth, half)):
                break
            ceiling = underside(rectangle(mouth, middle, half), grid, profile.slab)
            choices.append((depth, mouth, ceiling))
        if not choices:
            raise ValueError("Portal obstructed by surface geometry")
        portals.append(choices)

    return portals


def _landings(tunnel, ends, fitted, pair, constraints):
    """Reject conflicts between landings, access legs and reserved surfaces."""
    a, b, axis, half = tunnel.a, tunnel.b, tunnel.axis, tunnel.half
    blocked, floor = constraints
    layout = []
    corridors = []
    peak = 0
    for point, inward, arms, legs, (_, mouth, _) in zip(
        (a, b), (axis, -axis), ends, fitted, pair
    ):
        gate = sh.LineString([mouth - half, mouth + half])
        landing = rectangle(point - inward, mouth, half)
        if any(np.linalg.norm(leg[0] - point) < 1.99 for leg in legs):
            # A short stair flight can use the unused corner of a
            # rectangular landing. Keep a clear centre and all gates.
            landing = gate.union(sh.Point(point).buffer(0.8)).convex_hull
        gaps = [gate]
        for arm, (start, end, width, height, count) in zip(arms, legs):
            entry = sh.LineString([start - width, start + width])
            landing = landing.union(entry).convex_hull
            gaps.append(entry)
            corridors.append(rectangle(start, end, width))
            if not arm.stairs:
                peak = max(peak, abs(height - floor) / np.linalg.norm(end - start))
        layout.append((landing, gaps, legs))
    roof = rectangle(pair[0][1], pair[1][1], half)
    surfaces = [roof, *corridors, *(item[0] for item in layout)]
    if any(blocked.intersects(p) for p in surfaces[1:]):
        return None
    if any(
        p.intersection(q).area > 0.001
        for i, p in enumerate(surfaces)
        for q in surfaces[:i]
    ):
        return None

    return layout, peak


def choose_layout(tunnel, ends, site, profile):
    """Search the two ends independently. The lowest roof vertex governs both."""
    a, b, axis = tunnel.a, tunnel.b, tunnel.axis
    portals = _portals(tunnel, site, profile)
    # Retain the nominal layout wherever it works. Cache attempts because
    # moving the higher mouth alone cannot change the available headroom.
    candidates = sorted(
        ((left, right) for left in portals[0] for right in portals[1]),
        key=lambda pair: sum(abs(option[0] - 2.5) for option in pair),
    )
    attempts = {}
    best = None
    for pair in candidates:
        ceiling = min(opt[2] for opt in pair)
        floor = ceiling - profile.clearance
        if floor not in attempts:
            try:
                attempts[floor] = [
                    [approach(p, d, arm, site, (floor, profile)) for arm in arms]
                    for p, d, arms in zip((a, b), (axis, -axis), ends)
                ]
            except ValueError:
                attempts[floor] = None
        fitted = attempts[floor]
        if not fitted or (best is not None and best[1] == ceiling):
            continue
        result = _landings(tunnel, ends, fitted, pair, (site.blocked, floor))
        if result is None:
            continue
        layout, peak = result
        # Keep the closest feasible layout if no candidate meets the grade.
        if best is None or peak <= profile.grade:
            best = peak, ceiling, [opt[1] for opt in pair], layout
        if peak <= profile.grade:
            break
    if best is None:
        raise ValueError(
            "No unobstructed layout with sufficient stair run and headroom"
        )
    return best[1:]


def rim_paths(landing, gate, paths, exclusions, anchors):
    """Connect the exposed ends of an upper path around the covered lip."""
    cut, blocked = exclusions
    for route, width in paths:
        if not route.crosses(landing):
            continue
        radius = width / 2
        # Follow the outside of the retaining wall, keeping the centreline
        # clear of the rail. Only the arc passing above the lintel is valid.
        ring = landing.buffer(radius + 0.05).exterior
        points = sh.get_parts(route.intersection(ring))
        if len(points) != 2 or not all(isinstance(p, sh.Point) for p in points):
            raise ValueError("Ambiguous surface path at portal")
        # A tight turn back to the nearest cut edge can descend straight
        # down the bank. Join tangentially from either side, stopping at
        # the first shared node so no mapped junction is bypassed.
        low, high = sorted(route.project(p) for p in points)
        stations = [route.project(sh.Point(p)) for p in route.coords if p in anchors]
        if any(low < s < high for s in stations):
            raise ValueError("Surface junction inside pedestrian opening")
        lo = max([0, low - 3 * width] + [s for s in stations if s <= low])
        hi = min([route.length, high + 3 * width] + [s for s in stations if s >= high])

        # Approach paths may run beside the uppermost steps. Keep both
        # tangents outside all the excavated arms as well as the landing.
        def tie(station, limit):
            for s in np.linspace(station, limit, 13):
                point = route.interpolate(s)
                if point.distance(cut) >= radius and point.distance(blocked) >= radius:
                    return float(s)
            return limit

        lo, hi = tie(lo, low), tie(hi, high)
        points = [route.interpolate(s) for s in (lo, hi)]
        ring = sh.union_all([ring, *points]).convex_hull.exterior
        start, end = sorted(ring.project(p) for p in points)
        top = ring.project(gate.centroid)
        if start < top < end:
            arc = substring(ring, start, end)
        else:
            arc = sh.union_all(
                [substring(ring, 0, start), substring(ring, end, ring.length)]
            )
        if arc.distance(cut) < 0.36 or arc.distance(blocked) < 0.36:
            raise ValueError("No clear surface path around portal")
        yield route, width, lo, hi, arc.buffer(radius)


def _entries(branches, node, side):
    """Collect nearby connected footways and their clearance radii."""

    entries = []
    for route, width in branches:
        for p, q in zip(route.coords, list(route.coords)[1:]):
            if node not in (p, q):
                continue
            branch = sh.LineString([p, q])
            # Allow for the post radius and survey rounding. A continuation
            # straight ahead does not require an opening along the side.
            if branch.distance(side) > 0.42:
                continue
            entries.append((branch, width / 2 + 0.08))

    return entries


def path_opening(arm, paths, edge, levels, terrain):
    """Find the shallow terminal strip shared with a connected footway."""
    start, end, offset = edge
    floor, height = levels
    grid, profile = terrain
    if arm.stairs:
        return 0.0
    node = arm.line.coords[1]
    branches = list(paths)
    if len(arm.line.coords) > 2:
        branches.append((sh.LineString(list(arm.line.coords)[1:]), arm.width))
    side = sh.LineString([start + offset, end + offset])
    entries = _entries(branches, node, side)
    if not entries:
        return 0.0
    normal = offset / np.linalg.norm(offset)
    tip = end + normal * arm.width / 2
    direction = (end - start) / side.length
    # Prefer the whole mapped width. If it reaches an exposed bank,
    # try a narrower opening with clearance for the walker and post.
    for maximum in (math.inf, 0.60, 0.45, 0.36):
        trim = 0.0
        for branch, radius in entries:
            shared = side.intersection(branch.buffer(min(radius, maximum)))
            for v in sh.get_coordinates(shared):
                trim = max(trim, side.length - side.project(sh.Point(v)))
        if not 0 < trim <= side.length / 2:
            continue
        # Both profiles are linear between grid/diagonal intersections.
        for v in edge_points(sh.LineString([tip - direction * trim, tip])):
            level = height - (height - floor) * ((tip - v) @ direction) / side.length
            if abs(elevation(grid, v) - level) >= profile.drop:
                break
        else:
            return trim
    return 0.0


def _validate_profile(line, ends, profile):
    """Reject unsupported dimensions before sampling terrain."""

    if (
        len(line.coords) != 2
        or not 9 <= line.length <= 60
        or not 1 <= profile.width <= 6
        or profile.clearance < 2
        or len(ends) != 2
        or any(not arms for arms in ends)
        or not all(0 < v < math.inf for v in vars(profile).values())
    ):
        raise ValueError("Unsupported tunnel geometry or profile")


def _tunnel(line, ends, grid, profile):
    """Check the survey bounds and access connections."""

    _validate_profile(line, ends, profile)
    depth, width = grid.shape
    interior = sh.box(7, 7, width - 7, depth - 7)
    if not interior.covers(line) or any(
        not interior.covers(sh.LineString(list(arm.line.coords)[:2]))
        for arms in ends
        for arm in arms
    ):
        raise ValueError("Access outside survey")
    a, b = np.asarray(line.coords)
    axis = (b - a) / line.length
    half = axis[::-1] * [-1, 1] * profile.width / 2
    for p, arms in zip((a, b), ends):
        if any(
            not np.allclose(arm.line.coords[0], p, atol=0.001, rtol=0) for arm in arms
        ):
            raise ValueError("Detached access")

    return _Tunnel(a, b, axis, half)


def _surface_links(ends, layout, paths, exclusions, connections):
    """Reconnect affected upper paths after fitting both portals."""
    cut, blocked = exclusions
    alignments, links = connections
    anchors = {tuple(arm.line.coords[1]) for arms in ends for arm in arms}
    anchors.update(p for r, _ in paths for p in (r.coords[0], r.coords[-1]))
    continuations = []
    for landing, gaps, _ in layout:
        for route, width, lo, hi, strip in list(
            rim_paths(landing, gaps[0], paths, (cut, blocked), anchors)
        ):
            alignments.append(substring(route, lo, hi).buffer(width / 2))
            continuations.append(strip)
            paths.remove((route, width))
            if lo > 0:
                paths.append((substring(route, 0, lo), width))
            if hi < route.length:
                paths.append((substring(route, hi, route.length), width))
    links.extend(continuations)
    affected = sh.union_all([cut, *alignments, *continuations], grid_size=0.00001)
    nearby = affected.buffer(2)
    links.extend(r.buffer(w / 2) for r, w in paths if r.intersects(nearby))
    paint = (sh.union_all(links).intersection(nearby) - blocked).buffer(0)

    return affected, paint, continuations


def _affected_cells(affected):
    """Visit each touched metre cell once in survey order."""
    cells = set()
    for poly in sh.get_parts(affected):
        x0, z0, x1, z1 = poly.bounds
        for x in range(math.floor(x0), math.ceil(x1)):
            for z in range(math.floor(z0), math.ceil(z1)):
                if (x, z) in cells or not poly.intersects(sh.box(x, z, x + 1, z + 1)):
                    continue
                cells.add((x, z))
                yield x, z


class _Mesh:
    """Accumulate tunnel, access and terrain faces for a single resolved layout."""

    def __init__(self, grid, profile, floor, paths):
        self.grid, self.profile, self.floor, self.paths = grid, profile, floor, paths
        self.faces = []
        self.openings = []
        self.links = []
        self.alignments = []
        self.grades = []
        self.steps = []

    def face(self, kind, *points):
        xyz = np.round(np.array(points), 4)
        if np.linalg.norm(np.cross(xyz[1] - xyz[0], xyz[2] - xyz[0])) > 1e-6:
            self.faces.append((kind, xyz))

    def fill(self, kind, poly, height):
        for tri in sh.get_parts(sh.constrained_delaunay_triangles(poly)):
            points = np.asarray(tri.exterior.coords)[:3]
            self.face(kind, *[(x, height(p), z) for p, (x, z) in zip(points, points)])

    def wall(self, kind, p, q, low, high):
        x, z = p
        u, v = q
        l, r = low
        h, k = high
        if (h - l) * (k - r) < 0:
            # Split where the two edges swap order instead of folding a quad.
            t = (h - l) / (h - l + r - k)
            middle = p + t * (q - p)
            y = l + t * (r - l)
            self.wall(kind, p, middle, (l, y), (h, y))
            self.wall(kind, middle, q, (y, r), (y, k))
            return
        self.face(kind, (x, l, z), (u, r, v), (x, h, z))
        self.face(kind, (x, h, z), (u, r, v), (u, k, v))

    def rail(self, kind, p, q, levels, height):
        # One triangle encodes both bottom corners and the top of the first post.
        a, b = levels
        self.face(kind, (p[0], a, p[1]), (q[0], b, q[1]), (p[0], a + height, p[1]))

    def rim(self, poly, level, gaps):
        # Follow the edges of the opening, leaving all connecting sections clear.
        for edge in sh.get_parts(poly.boundary - gaps):
            if edge.geom_type != "LineString":
                continue
            coords = list(edge_points(edge))
            for p, q in zip(coords, coords[1:]):
                self.retaining(p, q, level)

    def retaining(self, p, q, level):
        a, b = elevation(self.grid, p), elevation(self.grid, q)
        low = level(p), level(q)
        if max(a - low[0], b - low[1]) >= self.profile.drop:
            self.rail("B", p, q, (a, b), self.profile.parapet)
        self.wall("W", p, q, low, (a, b))

    def roof(self, roof, mouths, half, ceiling):
        """Build the floor, ceiling and side walls between portals."""

        self.fill("T", roof, lambda p: self.floor)
        self.fill("C", roof, lambda p: ceiling)
        for side in (-1, 1):
            self.wall(
                "W",
                mouths[0] + side * half,
                mouths[1] + side * half,
                (self.floor, self.floor),
                (ceiling, ceiling),
            )

    def landing(self, point, arms, layout, ceiling):
        """Connect one landing to surface paths and form the lintel."""
        landing, gaps, legs = layout
        for arm, (_, end, width, _, _) in zip(arms, legs):
            # Continue the fitted width across the unexcavated strip to
            # the mapped path. Clip its paint against each terrain triangle.
            mapped = np.array(arm.line.coords[1])
            self.alignments.append(sh.LineString([point, mapped]).buffer(arm.width / 2))
            # Bridge a lateral shift as well as a shortened access.
            self.links.append(
                sh.LineString([end - width, end + width])
                .union(sh.Point(mapped).buffer(arm.width / 2))
                .convex_hull
            )
            if len(arm.line.coords) > 2:
                self.links.append(
                    sh.LineString(list(arm.line.coords)[1:]).buffer(arm.width / 2)
                )
        self.openings.append(landing)
        self.fill("F", landing, lambda p: self.floor)
        self.rim(landing, lambda p: self.floor, sh.union_all(gaps).buffer(0.001))
        # Concrete lintel closes the exposed terrain section over the passage.
        lintel = list(edge_points(gaps[0]))
        for p, q in zip(lintel, lintel[1:]):
            self.rail(
                "B",
                p,
                q,
                (elevation(self.grid, p), elevation(self.grid, q)),
                self.profile.parapet,
            )
            self.wall(
                "L",
                p,
                q,
                (ceiling, ceiling),
                (elevation(self.grid, p), elevation(self.grid, q)),
            )

        for arm, leg in zip(arms, legs):
            self.access(arm, leg)

    def access(self, arm, leg):
        """Fit a stair flight or ramp with individually trimmed handrails."""
        start, end, width, height, count = leg
        stairs = arm.stairs
        poly = rectangle(start, end, width)
        self.openings.append(poly)
        if stairs:
            self.steps.append(count)
        else:
            self.grades.append(abs(height - self.floor) / np.linalg.norm(end - start))
        length = np.linalg.norm(end - start)
        direction = (end - start) / length
        # Reserve a flush apron. Retain the minimum going on short flights.
        apron = min(1.0, length - count * self.profile.going) if stairs else 0.0
        run = length - apron
        flight = start + run * direction
        inset = width * (1 - 0.06 / np.linalg.norm(width))
        trims = {}
        for sign in (-1, 1):
            trim = path_opening(
                arm,
                self.paths,
                (start, end, sign * inset),
                (self.floor, height),
                (self.grid, self.profile),
            )
            trims[sign] = trim
            self.rail(
                "H",
                start + sign * inset,
                flight + sign * inset - direction * trim,
                (self.floor, height - (height - self.floor) * trim / run),
                self.profile.handrail,
            )

        self.flight(leg, stairs, direction, run, trims)

    def open_join(self, geometry, direction, trims, level):
        """Blend each edge independently where a side path opens onto the ramp."""
        p, end, width = geometry
        # Split at the centreline so a side entrance changes only
        # the crossfall. End each wall at its own handrail post.
        seam = end - direction * (max(trims.values()) + 1.0)
        self.fill("F", rectangle(p, seam, width), level)
        for sign, trim in trims.items():
            offset = sign * width
            toe = end - direction * trim + offset
            top = level(seam)
            slope = (elevation(self.grid, toe) - top) / np.linalg.norm(
                toe - offset - seam
            )

            def side_level(v):
                d = (v - seam) @ direction
                return level(v) if d < 0 else top + slope * d

            edge = list(edge_points(sh.LineString([p + offset, seam + offset, toe])))
            for u, v in zip(edge, edge[1:]):
                self.retaining(u, v, side_level)
            boundary = [toe, end + offset, end] if trim else [toe, end]
            lip = list(edge_points(sh.LineString(boundary)))
            self.fill(
                "F",
                sh.Polygon([seam, seam + offset, *lip]),
                lambda v: (
                    top if (v - seam) @ direction < 1.0e-6 else elevation(self.grid, v)
                ),
            )

    def closed_join(self, geometry, direction, stairs, level):
        """Blend the top apron to unmodified survey triangles."""
        p, q, end, width = geometry
        length = np.linalg.norm(end - p)
        # Fit each point on the far edge to the original triangulation.
        # Keep crossfall local to the final metre of a ramp.
        seam = q - direction * min(1.0, length * 0.5) if not stairs else p
        if not stairs:
            self.fill("F", rectangle(p, seam, width), level)
        lip = list(edge_points(sh.LineString([end - width, end + width])))
        join = sh.Polygon([seam - width, *lip, seam + width])

        def transition(v):
            if (end - v) @ direction < 1.0e-6:
                return elevation(self.grid, v)
            return level(v)

        self.fill("F", join, transition)
        for sign in (-1, 1):
            offset = sign * width
            outer = level(seam)
            slope = (elevation(self.grid, end + offset) - outer) / np.linalg.norm(
                end - seam
            )

            def edge_level(v):
                d = (v - seam) @ direction
                return level(v) if d < 0 else outer + slope * d

            edge = sh.LineString(
                [p + offset, end + offset]
                if stairs
                else [p + offset, seam + offset, end + offset]
            )
            coords = list(edge_points(edge))
            for u, v in zip(coords, coords[1:]):
                self.retaining(u, v, edge_level)

    def flight(self, leg, stairs, direction, run, trims):
        """Emit each riser and walking surface and finish the terminal seam."""
        start, end, width, height, count = leg
        for i in range(count):
            p = start + direction * (run * i / count)
            q = start + direction * (run * (i + 1) / count)
            low = self.floor + (height - self.floor) * i / count
            high = self.floor + (height - self.floor) * (i + 1) / count
            if stairs:
                self.wall("R", p - width, p + width, (low, low), (high, high))
                low = high

            def level(v):
                return low + (high - low) * ((v - p) @ direction) / np.linalg.norm(
                    q - p
                )

            if i + 1 < count:
                part = rectangle(p, q, width)
                self.fill("F", part, level)
                self.rim(
                    part,
                    level,
                    sh.union_all(
                        [sh.LineString([v - width, v + width]) for v in (p, q)]
                    ).buffer(0.001),
                )
                continue
            if any(trims.values()):
                self.open_join((p, end, width), direction, trims, level)
            else:
                self.closed_join((p, q, end, width), direction, stairs, level)


def fit(line, ends, site: SubwaySite, profile, *, diagnostics=None):
    """Return a cut mask and local faces. Never change the upper road heights."""
    grid, blocked, paths = site.grid, site.blocked, site.paths
    tunnel = _tunnel(line, ends, grid, profile)
    a, b, half = tunnel.a, tunnel.b, tunnel.half
    paths = [(r, w) for r, w in paths if r.distance(line) < 80]
    ceiling, mouths, layout = choose_layout(
        tunnel, ends, SubwaySite(grid, blocked, paths), profile
    )
    roof = rectangle(*mouths, half)
    floor = ceiling - profile.clearance
    mesh = _Mesh(grid, profile, floor, paths)
    mesh.roof(roof, mouths, half, ceiling)
    for point, arms, landing in zip((a, b), ends, layout):
        mesh.landing(point, arms, landing, ceiling)
    cut = sh.union_all(mesh.openings, grid_size=0.00001)
    # Replace stale rasterised fragments of the original approaches. Repaint
    # independent map ways only inside affected cells, including branches.
    affected, paint, continuations = _surface_links(
        ends, layout, paths, (cut, blocked), (mesh.alignments, mesh.links)
    )
    cells = list(_affected_cells(affected))
    for x, z in cells:
        for corner in [(x + 1, z), (x, z + 1)]:
            tri = sh.Polygon([(x, z), corner, (x + 1, z + 1)])
            rem = (tri - cut).buffer(0)
            if rem.is_empty:
                continue
            mesh.fill("G", rem - paint, lambda p: elevation(grid, p))
            mesh.fill("P", rem & paint, lambda p: elevation(grid, p))
    if diagnostics is not None:
        diagnostics.update(
            adjusted=any(
                abs(np.linalg.norm(m - p) - 2.5) > 0.001 for m, p in zip(mouths, (a, b))
            ),
            portal_setbacks=[
                round(float(np.linalg.norm(m - p)), 3) for m, p in zip(mouths, (a, b))
            ],
            floor_level=round(float(floor), 4),
            surface_connections=len(continuations),
        )
    return sorted(cells), mesh.faces, mesh.grades, mesh.steps
