"""Geometric helpers, record types and context for facility fitting."""


from collections import Counter
from dataclasses import dataclass
from math import cos, sin, hypot, pi, isfinite
import numpy as np
import shapely as sh
from shapely.ops import nearest_points

# Model envelopes in metres, not regulatory dimensions.
SIZES = dict(
    substation=(2.4, 1.6),
    transformer=(1.6, 1.2),
    bench=(1.9, 0.7),
    bin=(0.55, 0.55),
    rack=(2, 1),
    table=(2, 1.8),
    stop=(0.42, 0.42),
    shelter=(3, 1.45),
    swing=(3.6, 2.6),
    slide=(1.6, 3.6),
    spinner=(2, 2),
    climber=(2, 2),
    ramp=(3.2, 3),
    rail=(3, 0.5),
    box=(2, 3),
    goal=(6, 1.4),
    basket=(1.8, 1.3),
    rugby=(5.8, 0.35),
)
FLOORS = {"platform", "rubber", "concrete", "asphalt", "turf"}
LINES = {"field", "court", "basketball", "rugby_field"}
AMENITIES = {"bench": "bench", "waste_basket": "bin", "bicycle_parking": "rack"}
PLAY = {
    "swing": "swing",
    "slide": "slide",
    "roundabout": "spinner",
    "climbingframe": "climber",
}
SPORTS = {
    "tennis": "court",
    "soccer": "field",
    "rugby_union": "rugby_field",
    "basketball": "basketball",
}


def rectangle(centre, axis, width, depth):
    x, z = centre
    a, b = axis
    return sh.Polygon(
        [
            (x + i * a - j * b, z + i * b + j * a)
            for i, j in [
                (-width / 2, -depth / 2),
                (width / 2, -depth / 2),
                (width / 2, depth / 2),
                (-width / 2, depth / 2),
            ]
        ]
    )


@dataclass(frozen=True)
class Record:
    """A floor triangle or a centred oriented envelope with provenance."""

    kind: str
    values: tuple
    origin: str
    source: str

    def _check_equipment(self, w, d):
        """Check the dimensions of poles, enclosures and transformers."""

        if self.kind in ("pole", "pole_transformer") and (w != 2.4 or not 6 <= d <= 18):
            raise ValueError("Invalid pole dimensions")
        if self.kind in ("transformer", "substation") and (w, d) != SIZES[self.kind]:
            raise ValueError("Invalid equipment dimensions")
        if self.kind in ("palisade", "service_gate") and (w < 0.29 or d != 0.15):
            raise ValueError("Invalid enclosure dimensions")

    def _check_frame(self, a, b, w, d):
        """Validate conductor spans, triangles and oriented footprints."""

        if self.kind == "conductor":
            x, z = self.centre
            if not (2 <= hypot(a - x, b - z) <= 300 and 0 < w <= 3 and d == 3):
                raise ValueError("Invalid overhead span")
        elif self.floor:
            if self.shape.area < 0.0001:
                raise ValueError("Degenerate environment triangle")
        elif (
            self.kind not in SIZES
            and self.kind not in LINES
            and self.kind
            not in (
                "net",
                "coping",
                "pole",
                "pole_transformer",
                "palisade",
                "service_gate",
            )
            or abs(hypot(a, b) - 1) > 0.0001
            or min(w, d) <= 0
        ):
            raise ValueError("Invalid environment frame")

    def __post_init__(self):
        if (
            self.origin not in {"mapped", "adjusted", "inferred"}
            or not self.source
            or len(self.source.split()) != 1
            or len(self.values) != 6
            or not all(map(isfinite, self.values))
        ):
            raise ValueError("Invalid environment record")
        _, _, a, b, w, d = self.values
        self._check_equipment(w, d)
        self._check_frame(a, b, w, d)

    @property
    def centre(self):
        return self.values[:2]

    @property
    def floor(self):
        return self.kind in FLOORS

    @property
    def shape(self):
        if self.kind == "conductor":
            return sh.LineString([self.centre, self.values[2:4]])
        if self.kind in ("pole", "pole_transformer"):
            return sh.Point(self.centre).buffer(0.14)
        if self.floor:
            return sh.Polygon(np.reshape(self.values, (3, 2)))
        return rectangle(self.centre, self.values[2:4], *self.values[4:])


def classify(tags):
    if tags.get("indoor") == "yes" or tags.get("location") == "underground":
        return None
    if tags.get("amenity") == "bus_station":
        return "station"
    if tags.get("playground") in PLAY:
        return PLAY[tags["playground"]]
    if tags.get("leisure") == "picnic_table":
        return "table"
    if tags.get("leisure") in ("playground", "pitch", "park", "skate_park"):
        return tags["leisure"]
    if (
        tags.get("highway") == "bus_stop"
        and tags.get("public_transport") != "stop_position"
    ):
        return "stop"
    if (
        tags.get("landuse") == "recreation_ground"
        and "leisure" not in tags
        and "amenity" not in tags
    ):
        return "recreation_ground"
    return AMENITIES.get(tags.get("amenity"))


def frame(area):
    """Short axis and side lengths of the oriented envelope."""
    p = np.array(area.minimum_rotated_rectangle.exterior.coords)
    u, v = sorted(np.diff(p[:3], axis=0), key=np.linalg.norm)
    w, d = map(float, map(np.linalg.norm, (u, v)))
    return tuple(u / w), w, d


def nearby(point, radii, axis):
    yield point
    a, b = axis
    for r in radii:
        for k in (0, 4, 2, 6, 1, 3, 5, 7):
            u, v = cos(k * pi / 4) * r, sin(k * pi / 4) * r
            yield point[0] + u * a - v * b, point[1] + u * b + v * a


def _contour_segment(tri, ground, level, segments):
    """Add a contour segment where the level crosses two distinct edges."""

    cuts = []
    for u, v in zip(tri, tri[1:] + tri[:1]):
        i, j = sorted((u, v))
        m, n = ground[i[1], i[0]], ground[j[1], j[0]]
        if (m < level) != (n < level):
            t = (level - m) / (n - m)
            cuts.append(tuple(0.5 + i[k] + (j[k] - i[k]) * t for k in (0, 1)))
    if len(cuts) == 2 and cuts[0] != cuts[1]:
        segments.append(sh.LineString(cuts))


def lip(area, basin, level, ground):
    """Follow a closed contour through cell-centred elevation samples."""
    segments = []
    left, top, right, bottom = map(int, basin.bounds)
    for z in range(max(0, top - 3), min(len(ground) - 1, bottom + 4)):
        for x in range(max(0, left - 3), min(ground.shape[1] - 1, right + 4)):
            a, b, c, d = (x, z), (x + 1, z), (x + 1, z + 1), (x, z + 1)
            for tri in ((a, b, c), (a, c, d)):
                _contour_segment(tri, ground, level, segments)
    for contour in sh.get_parts(sh.polygonize(segments)):
        if contour.contains(basin.representative_point()) and area.covers(
            contour.buffer(0.08)
        ):
            # Smooth grid quantisation on the inferred lip only.
            coords = np.asarray(contour.exterior.simplify(0.32).coords)[:-1]
            for _ in range(2):
                nxt = np.roll(coords, -1, axis=0)
                coords = np.stack(
                    (0.75 * coords + 0.25 * nxt, 0.25 * coords + 0.75 * nxt), axis=1
                ).reshape(-1, 2)
            ring = sh.segmentize(sh.LinearRing(coords), 0.65)
            if not area.covers(ring.buffer(0.08)):
                continue
            for a, b in zip(ring.coords, list(ring.coords)[1:]):
                x, z = b[0] - a[0], b[1] - a[1]
                length = hypot(x, z)
                if length > 0.01:
                    yield (
                        (a[0] + b[0]) / 2,
                        (a[1] + b[1]) / 2,
                        x / length,
                        z / length,
                        length,
                        0.12,
                    )
            return


def bowls(area, ground):
    """Find closed low cells below the surrounding deck, retaining the actual DEM."""
    left, top, right, bottom = map(int, area.bounds)
    z, x = np.mgrid[top : bottom + 1, left : right + 1]
    inside = sh.contains_xy(area, x + 0.5, z + 0.5)
    if inside.sum() < 12:
        return
    rim = np.percentile(ground[z[inside], x[inside]], 75)
    low = inside & (ground[z, x] < rim - 0.45)
    cells = sh.box(x[low], z[low], x[low] + 1, z[low] + 1)
    for basin in sh.get_parts(sh.union_all(cells)):
        if basin.area < 6 or not area.contains_properly(basin):
            continue
        samples = sh.contains_xy(basin, x + 0.5, z + 0.5)
        drop = rim - np.min(ground[z[samples], x[samples]])
        if drop >= 0.75:
            yield basin.buffer(0.8), float(drop), float(rim - 0.25)


def boarding_edge(p, kerb, axis, surfaces):
    """Trace outwards from the nearest kerb, stopping before another road."""
    walks, paths, roads = surfaces
    a, b = axis
    start = np.array(kerb.coords[0])
    away = np.array((b, -a))
    ray = sh.LineString([start, start + 8 * away])
    for surface in (walks, paths):
        if surface is None or surface.is_empty:
            continue
        runs = []
        for cut in sh.get_parts(surface.intersection(ray)):
            if cut.length < 0.75 or cut.distance(kerb) > 3:
                continue
            rear = max(cut.coords, key=lambda q: ray.project(sh.Point(q)))
            if sh.Point(rear).distance(p) > 7 or ray.project(sh.Point(rear)) >= 7.99:
                continue
            if sh.LineString([start, rear]).intersection(roads).length > 0.02:
                continue
            runs.append((cut.distance(kerb), rear))
        if runs:
            return min(runs)[1], surface
    return None


def edge_positions(edge, axis, kind, offsets, size=None):
    """Keep the entire front edge close to the path, with no solid overhang."""
    (x, z), surface = edge
    a, b = axis
    w, d = size or SIZES[kind]
    for u in offsets:
        for gap in (0.04, 0.12, 0.24):
            back = d / 2 + gap
            p = (x + a * u + b * back, z + b * u - a * back)
            if all(
                sh.Point(x + a * t + b * gap, z + b * t - a * gap).distance(surface)
                < 0.30
                for t in (u - w / 2, u, u + w / 2)
            ) and not surface.intersects(rectangle(p, axis, w, d)):
                yield p


def terrain_levels(ground, points):
    """Sample the rendered triangles of a cell-centred metre grid."""
    xs, zs = points.T
    x, z = xs.astype(int), zs.astype(int)
    u, v = xs - x, zs - z

    def corner(i, j):
        return (
            ground[j, i] + ground[j - 1, i] + ground[j, i - 1] + ground[j - 1, i - 1]
        ) * 0.25

    return (
        (1 - np.maximum(u, v)) * corner(x, z)
        + np.minimum(u, v) * corner(x + 1, z + 1)
        + np.maximum(u - v, 0) * corner(x + 1, z)
        + np.maximum(v - u, 0) * corner(x, z + 1)
    )


def _frontage_positions(anchor_point, paths, roads, point, axis):
    """Yield reachable half-metre stations on the pedestrian side."""
    x, z = point
    a, b = axis
    for i in range(-10, 11):
        u = i * 0.5
        pos = (x + a * u, z + b * u)
        link = sh.LineString([anchor_point, pos])
        if link.length > 6 or not paths.contains(
            sh.Point(pos[0] - b * 0.1, pos[1] + a * 0.1)
        ):
            continue
        if roads is not None and link.intersection(roads).length > 0.02:
            continue
        yield link.length, pos, (a, b)


def pedestrian_frontages(anchor_point, paths, roads):
    """Face the pedestrian route on either edge, independently of bay angle."""
    if paths is None or paths.is_empty:
        return
    anchor = sh.Point(anchor_point)
    options = []
    for line in sh.get_parts(paths.boundary.intersection(anchor.buffer(6))):
        if line.geom_type != "LineString":
            continue
        coords = list(line.simplify(0.04).coords)
        for start, end in zip(coords, coords[1:]):
            segment = sh.LineString([start, end])
            if segment.length < 1:
                continue
            a, b = (np.array(end) - start) / segment.length
            x, z = nearest_points(anchor, segment)[1].coords[0]
            if not paths.contains(
                sh.Point(
                    (start[0] + end[0]) / 2 - b * 0.1, (start[1] + end[1]) / 2 + a * 0.1
                )
            ):
                a, b = -a, -b
            options.extend(
                _frontage_positions(anchor_point, paths, roads, (x, z), (a, b))
            )
    for _, pos, axis in sorted(options):
        yield (pos, paths), axis


@dataclass(frozen=True)
class FacilityContext:
    """Road and path surfaces, sport aliases and pedestrian reservations."""

    roads: sh.Geometry | None = None
    paths: sh.Geometry | None = None
    aliases: dict | None = None
    walks: sh.Geometry | None = None
    pedestrian: tuple | list = ()


@dataclass(frozen=True)
class _Placement:
    """Optional containment, dimensions and surface sampling for a fixture."""

    area: sh.Geometry | None = None
    size: tuple | None = None
    mapped: bool = False
    reference: sh.Geometry | None = None
    on_mesh: bool = False
    edge_fit: bool = False
