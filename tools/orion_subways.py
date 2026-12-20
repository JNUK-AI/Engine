"""Fit two-level pedestrian crossings to a triangulated metre heightfield."""

from dataclasses import dataclass
import math
import numpy as np
import shapely as sh
from orion_geography import corners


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


def elevation(grid, p):
    """Sample the same diagonal and rounded corners as the rendered terrain."""
    x, z = np.floor(p).astype(int)
    u, v = p - [x, z]
    a, b, c, d = corners(grid, x, z)
    return float(a + (b - a) * u + (d - a) * v + (a + c - b - d) * min(u, v))


def knots(edge):
    """Split a rim wherever it crosses a grid edge or terrain diagonal."""
    coords = sh.get_coordinates(edge)
    yield coords[0]
    for p, q in zip(coords, coords[1:]):
        cuts = {1.0}
        for a, b in zip((*p, p[0] - p[1]), (*q, q[0] - q[1])):
            for k in range(math.floor(min(a, b)) + 1, math.ceil(max(a, b))):
                cuts.add((k - a) / (b - a))
        for t in sorted(cuts):
            yield p + t * (q - p)


def underside(roof, grid, slab):
    """The lowest point of each clipped terrain triangle is at a vertex."""
    points = list(knots(roof.exterior))
    x0, z0, x1, z1 = roof.bounds
    points.extend(
        np.array([x, z])
        for x in range(math.ceil(x0), math.ceil(x1))
        for z in range(math.ceil(z0), math.ceil(z1))
        if roof.contains(sh.Point(x, z))
    )
    return min(elevation(grid, p) for p in points) - slab


def rectangle(a, b, normal):
    return sh.Polygon([a - normal, a + normal, b + normal, b - normal])


def approach(point, inward, access, blocked, grid, floor, profile):
    """Fit a straight leg within one path width of the mapped alignment."""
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
    # A path alongside the road may share its estimated verge. Move outwards
    # only enough to keep the entire running width clear of the upper street.
    for run in np.arange(length, 4, -0.5):
        for offset in np.arange(0, access.width + 0.001, 0.25):
            origin = point + offset * normal
            start = origin + along * 2
            end = origin + along * run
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
            if access.stairs and (count < 1 or count * profile.going > run - 2):
                continue
            return start, end, half, height, count
    raise ValueError("No clear route from landing to surface")


def fit(line, ends, grid, blocked, profile, paths=()):
    """Return a cut mask and local faces. Never change the upper road heights."""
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
    # Reserve the roadway slab and a flat ceiling between the two portals.
    mouths = [a + axis * 2.5, b - axis * 2.5]
    roof = rectangle(*mouths, half)
    ceiling = underside(roof, grid, profile.slab)
    floor = ceiling - profile.clearance
    faces = []
    openings = []
    links = []
    alignments = []
    grades = []
    steps = []

    def face(kind, *points):
        xyz = np.round(np.array(points), 4)
        if np.linalg.norm(np.cross(xyz[1] - xyz[0], xyz[2] - xyz[0])) > 1e-6:
            faces.append((kind, xyz))

    def fill(kind, poly, height):
        for tri in sh.get_parts(sh.constrained_delaunay_triangles(poly)):
            points = np.asarray(tri.exterior.coords)[:3]
            face(kind, *[(x, height(p), z) for p, (x, z) in zip(points, points)])

    def wall(kind, p, q, low, high):
        x, z = p
        u, v = q
        l, r = low
        h, k = high
        if (h - l) * (k - r) < 0:
            # Split where the two edges swap order instead of folding a quad.
            t = (h - l) / (h - l + r - k)
            middle = p + t * (q - p)
            y = l + t * (r - l)
            wall(kind, p, middle, (l, y), (h, y))
            wall(kind, middle, q, (y, r), (y, k))
            return
        face(kind, (x, l, z), (u, r, v), (x, h, z))
        face(kind, (x, h, z), (u, r, v), (u, k, v))

    def rail(kind, p, q, a, b, height):
        # One triangle encodes both feet and the top of the first post.
        face(kind, (p[0], a, p[1]), (q[0], b, q[1]), (p[0], a + height, p[1]))

    def rim(poly, level, gaps):
        # Follow the edges of the opening, leaving all connecting sections clear.
        for edge in sh.get_parts(poly.boundary - gaps):
            if edge.geom_type != "LineString":
                continue
            coords = list(knots(edge))
            for p, q in zip(coords, coords[1:]):
                retaining(p, q, level)

    def retaining(p, q, level):
        a, b = elevation(grid, p), elevation(grid, q)
        low = level(p), level(q)
        if max(a - low[0], b - low[1]) >= profile.drop:
            rail("B", p, q, a, b, profile.parapet)
        wall("W", p, q, low, (a, b))

    fill("T", roof, lambda p: floor)
    fill("C", roof, lambda p: ceiling)
    for side in (-1, 1):
        wall(
            "W",
            mouths[0] + side * half,
            mouths[1] + side * half,
            (floor, floor),
            (ceiling, ceiling),
        )
    for point, inward, mouth, arms in zip((a, b), (axis, -axis), mouths, ends):
        landing = rectangle(point - inward, mouth, half)
        legs = []
        gaps = [sh.LineString([mouth - half, mouth + half])]
        for arm in arms:
            if not np.allclose(arm.line.coords[0], point, atol=0.001, rtol=0):
                raise ValueError("Detached access")
            start, end, width, height, count = approach(
                point, inward, arm, blocked, grid, floor, profile
            )
            # Continue the fitted width across the unexcavated strip to
            # the mapped path. Clip its paint against each terrain triangle.
            mapped = np.array(arm.line.coords[1])
            alignments.append(sh.LineString([point, mapped]).buffer(arm.width / 2))
            # Bridge a lateral shift as well as a shortened access.
            links.append(
                sh.LineString([end - width, end + width])
                .union(sh.Point(mapped).buffer(arm.width / 2))
                .convex_hull
            )
            if len(arm.line.coords) > 2:
                links.append(
                    sh.LineString(list(arm.line.coords)[1:]).buffer(arm.width / 2)
                )
            entry = sh.LineString([start - width, start + width])
            gaps.append(entry)
            landing = landing.union(entry).convex_hull
            legs.append((start, end, width, height, count, arm.stairs))
        if blocked.intersects(landing) or landing.intersection(roof).area > 0.001:
            raise ValueError("Portal obstructed by surface geometry")
        openings.append(landing)
        fill("F", landing, lambda p: floor)
        rim(landing, lambda p: floor, sh.union_all(gaps).buffer(0.001))
        # Concrete lintel closes the exposed terrain section over the passage.
        lintel = list(knots(gaps[0]))
        for p, q in zip(lintel, lintel[1:]):
            rail("B", p, q, elevation(grid, p), elevation(grid, q), profile.parapet)
            wall(
                "L", p, q, (ceiling, ceiling), (elevation(grid, p), elevation(grid, q))
            )
        for start, end, width, height, count, stairs in legs:
            poly = rectangle(start, end, width)
            if any(
                poly.intersection(other).area > 0.001 for other in [roof, *openings]
            ):
                raise ValueError("Access corridors overlap")
            openings.append(poly)
            if stairs:
                steps.append(count)
            else:
                grades.append(abs(height - floor) / np.linalg.norm(end - start))
            length = np.linalg.norm(end - start)
            direction = (end - start) / length
            # Reserve a flush apron. Retain the minimum going on short flights.
            apron = min(1.0, length - count * profile.going) if stairs else 0.0
            run = length - apron
            flight = start + run * direction
            inset = width * (1 - 0.06 / np.linalg.norm(width))
            for sign in (-1, 1):
                rail(
                    "H",
                    start + sign * inset,
                    flight + sign * inset,
                    floor,
                    height,
                    profile.handrail,
                )
            for i in range(count):
                p = start + direction * (run * i / count)
                q = start + direction * (run * (i + 1) / count)
                low = floor + (height - floor) * i / count
                high = floor + (height - floor) * (i + 1) / count
                if stairs:
                    wall("R", p - width, p + width, (low, low), (high, high))
                    low = high

                def level(v):
                    return low + (high - low) * ((v - p) @ direction) / np.linalg.norm(
                        q - p
                    )

                if i + 1 < count:
                    part = rectangle(p, q, width)
                    fill("F", part, level)
                    rim(
                        part,
                        level,
                        sh.union_all(
                            [sh.LineString([v - width, v + width]) for v in (p, q)]
                        ).buffer(0.001),
                    )
                    continue
                # Fit each point on the far edge to the original triangulation.
                # Keep crossfall local to the final metre of a ramp.
                seam = q - direction * min(1.0, length * 0.5) if not stairs else p
                if not stairs:
                    fill("F", rectangle(p, seam, width), level)
                lip = list(knots(sh.LineString([end - width, end + width])))
                join = sh.Polygon([seam - width, *lip, seam + width])

                def transition(v):
                    if (end - v) @ direction < 1.0e-6:
                        return elevation(grid, v)
                    return level(v)

                fill("F", join, transition)
                for sign in (-1, 1):
                    offset = sign * width
                    outer = level(seam)
                    slope = (elevation(grid, end + offset) - outer) / np.linalg.norm(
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
                    coords = list(knots(edge))
                    for u, v in zip(coords, coords[1:]):
                        retaining(u, v, edge_level)
    # Cut only open-air access. Restore the remainder of each metre triangle
    # on its original plane, preserving the entire carriageway above the tube.
    cut = sh.union_all(openings, grid_size=0.00001)
    # Replace stale rasterised fragments of the original approaches. Repaint
    # independent map ways only inside affected cells, including branches.
    affected = sh.union_all([cut, *alignments], grid_size=0.00001)
    nearby = affected.buffer(2)
    links.extend(r.buffer(w / 2) for r, w in paths if r.intersects(nearby))
    paint = (sh.union_all(links).intersection(nearby) - blocked).buffer(0)
    cells = set()
    for poly in sh.get_parts(affected):
        x0, z0, x1, z1 = poly.bounds
        for x in range(math.floor(x0), math.ceil(x1)):
            for z in range(math.floor(z0), math.ceil(z1)):
                if (x, z) in cells or not poly.intersects(sh.box(x, z, x + 1, z + 1)):
                    continue
                cells.add((x, z))
                for corner in [(x + 1, z), (x, z + 1)]:
                    tri = sh.Polygon([(x, z), corner, (x + 1, z + 1)])
                    rem = (tri - cut).buffer(0)
                    if rem.is_empty:
                        continue
                    fill("G", rem - paint, lambda p: elevation(grid, p))
                    fill("P", rem & paint, lambda p: elevation(grid, p))
    return sorted(cells), faces, grades, steps
