"""Deterministic facility fitting in a local metric XZ plane."""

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


class _Facilities:
    """Share spatial reservations between explicit objects, stops and inferred facilities."""

    def __init__(self, blocked, terrain, report, context):
        """Build fixed and pedestrian exclusion indexes once."""
        self.ground = terrain
        self.audit = report
        self.roads, self.paths, self.walks = context.roads, context.paths, context.walks
        self.aliases, self.pedestrian = context.aliases, context.pedestrian
        self.occupied = sh.Polygon()
        self.audit.metrics["skate_bowls"] = 0
        self.rows = []
        self.objects = []
        self.sites = []
        self.parks = []
        self.grounds = []
        self.stops = []
        self.stations = []
        self.limits = sh.box(1, 1, self.ground.shape[1] - 2, len(self.ground) - 2)
        hard = [
            g.buffer(0.45, quad_segs=3) if g.geom_type == "Point" else g
            for g in blocked
        ]
        self.index = sh.STRtree(hard + list(self.pedestrian))
        self.edge_index = sh.STRtree(hard) if len(self.pedestrian) else None
        self.passing = {}

        self.entries = []

    def categorize(self, source, shape, tags, kind):
        """Keep public sites and separate stations from individual entries."""

        if kind == "station":
            if shape.geom_type == "Polygon":
                self.stations.append(shape)
        elif kind == "recreation_ground":
            if (
                shape.geom_type == "Polygon"
                and shape.is_valid
                and tags.get("access") not in ("private", "no")
            ):
                self.grounds.append(shape)
        elif kind == "park":
            if tags.get("access") not in ("no", "private"):
                self.parks.append((source, shape, tags))
        elif kind in ("pitch", "playground", "skate_park"):
            self.sites.append((source, kind, shape, tags))
        else:
            self.entries.append((source, kind, shape, tags))

    def classify_sites(self, items):
        """Partition source features in stable identifier order."""

        for source, shape, tags in sorted(items, key=lambda item: item[0]):
            kind = classify(tags)
            if not kind or shape.is_empty or not shape.intersects(self.limits):
                continue
            self.categorize(source, shape, tags, kind)

    def note(self, source, p, reason, status="review"):
        """Record an adjustment or a placement requiring review."""

        self.audit.record(status, "environment.placement", p, reason, source=source)

    def available(self, poly):
        """Check the map margin and fixed exclusions."""

        return self.limits.covers(poly) and not len(
            self.index.query(poly, predicate="intersects")
        )

    def reservation(self, p, axis, size, edge_fit):
        """Keep passing space at an edge or reserve the ordinary footprint."""
        w, d = size
        poly = rectangle(p, axis, w, d)
        if edge_fit:
            a, b = axis
            strip = rectangle((p[0] - b, p[1] + a), axis, w + 0.2, d + 2)
            if (
                not self.limits.covers(strip)
                or not self.paths.covers(strip)
                or len(self.edge_index.query(strip, predicate="intersects"))
                or any(strip.intersects(g) for g in self.objects)
            ):
                return None
        elif not self.available(poly):
            return None
        if any(poly.distance(g) < 0.22 for g in self.objects):
            return None

        return strip if edge_fit else poly

    def supported(self, poly, p, size, on_mesh):
        """Check the terrain range over the entire footprint."""
        w, d = size
        samples = sh.get_coordinates(sh.segmentize(poly, 0.5))
        probes = np.vstack([samples, p])
        if on_mesh:
            levels = terrain_levels(self.ground, probes)
        else:
            x, z = np.rint(probes).astype(int).T
            levels = self.ground[z, x]
        if not np.isfinite(levels).all() or np.ptp(levels) > 0.16 + 0.105 * max(w, d):
            return False

        return True

    def fit(self, kind, points, axis, source, placement=_Placement()):
        """Reserve the first valid candidate and retain its source provenance."""
        area, size = placement.area, placement.size
        mapped, reference = placement.mapped, placement.reference
        on_mesh, edge_fit = placement.on_mesh, placement.edge_fit
        w, d = size or SIZES[kind]
        for i, p in enumerate(points):
            poly = rectangle(p, axis, w, d)
            if area is not None and not area.covers(poly):
                continue
            reservation = self.reservation(p, axis, (w, d), edge_fit)
            if reservation is None or not self.supported(poly, p, (w, d), on_mesh):
                continue
            moved = i if reference is None else reference.distance(sh.Point(p)) > 0.01
            origin = ("adjusted" if moved else "mapped") if mapped else "inferred"
            row = Record(kind, (*p, *axis, w, d), origin, source)
            if origin == "adjusted":
                self.note(
                    source, p, "Moved " + kind + " to nearby clear ground.", "repaired"
                )
            self.rows.append(row)
            if edge_fit:
                self.passing[row.source] = reservation
            self.objects.append(reservation)
            return row
        return None

    def orientation(self, kind, p, station):
        """Face the nearest route and locate a possible boarding edge."""
        q = None
        axis = (1.0, 0.0)
        edge = None
        station = kind == "stop" and any(site.covers(p) for site in self.stations)
        route = self.roads if kind == "stop" else self.paths
        if route is not None and not route.is_empty:
            q = nearest_points(p, route.boundary)[1]
            dist = p.distance(q)
            if 0 < dist < 12:
                sign = -1 if route.contains(p) else 1
                axis = (sign * (q.y - p.y) / dist, sign * (p.x - q.x) / dist)
                if kind == "stop" and self.walks is not None and not station:
                    edge = boarding_edge(
                        p, q, axis, (self.walks, self.paths, self.roads)
                    )

        return axis, edge, q

    def positions(self, p, axis):
        """Search around a mapped position without crossing a road."""

        for pos in nearby((p.x, p.y), (0.65, 1.2, 1.9, 2.6, 3.4), axis):
            if (
                self.roads is None
                or self.roads.contains(p)
                or not sh.LineString([p.coords[0], pos]).crosses(self.roads)
            ):
                yield pos

    def try_outer(self, p, edge, q, alignment, request):
        """Try the outer pedestrian edge when the inner one is blocked."""
        axis, shifts = alignment
        kind, source, owner = request
        row = None
        outer = boarding_edge(p, q, axis, (None, self.paths, self.roads))
        if outer and sh.Point(outer[0]).distance(q) > sh.Point(edge[0]).distance(q):
            row = self.fit(
                kind,
                edge_positions(outer, axis, kind, shifts),
                axis,
                source,
                _Placement(owner, mapped=True, reference=p),
            )
            if row:
                edge = outer

        return row, edge

    def edge_object(self, kind, source, p):
        """Fit a bin or rack behind a pedestrian edge."""
        row = None
        for (edge, _), direction in pedestrian_frontages(
            p.coords[0], self.paths, self.roads
        ):
            a, b = direction
            back = SIZES[kind][1] / 2 + 0.08
            spot = (edge[0] - b * back, edge[1] + a * back)
            if sh.Point(spot).distance(p) > 3.4:
                continue
            row = self.fit(
                kind,
                [spot],
                direction,
                source,
                _Placement(mapped=True, reference=p, on_mesh=True, edge_fit=True),
            )
            if row:
                break

        return row

    def table(self, kind, source, p, axis):
        """Search farther for a table when no path is close."""

        # Search a wider contour around an isolated picnic site, never across a road.
        targets = (
            pos
            for pos in nearby(p.coords[0], (4, 5, 6), axis)
            if not len(
                self.index.query(
                    sh.LineString([p.coords[0], pos]), predicate="intersects"
                )
            )
            and (
                self.roads is None
                or sh.LineString([p.coords[0], pos]).disjoint(self.roads)
            )
        )
        row = self.fit(
            kind,
            targets,
            axis,
            source,
            _Placement(mapped=True, reference=p, on_mesh=True),
        )

        return row

    def retry(self, kind, source, p, axis):
        """Try constrained pedestrian space or a detached table."""
        row = None
        if (
            row is None
            and kind in ("rack", "bin")
            and self.edge_index is not None
            and self.paths is not None
            and self.paths.distance(p) < 1
        ):
            row = self.edge_object(kind, source, p)
        if (
            row is None
            and kind == "table"
            and (self.paths is None or self.paths.distance(p) > 6)
        ):
            row = self.table(kind, source, p, axis)

        return row

    def playground(self, p):
        """Find a mapped playground containing an explicit object."""

        owner = next(
            (
                s
                for _, k, s, _ in self.sites
                if k == "playground" and s.is_valid and s.covers(p)
            ),
            None,
        )

        return owner

    def mapped(self):
        """Place mapped objects before adding inferred furniture."""

        for source, kind, shape, tags in sorted(self.entries, key=lambda e: e[0]):
            p = shape.centroid
            if not self.limits.contains(p):
                continue
            station = kind == "stop" and any(site.covers(p) for site in self.stations)
            axis, edge, q = self.orientation(kind, p, station)
            owner = self.playground(p)

            shifts = (0, 0.5, -0.5, 1, -1, 1.8, -1.8, 2.6, -2.6, 3.4, -3.4)
            candidates = (
                self.positions(p, axis)
                if edge is None
                else edge_positions(edge, axis, kind, shifts)
            )
            row = self.fit(
                kind,
                candidates,
                axis,
                source,
                _Placement(owner, mapped=True, reference=p),
            )
            # A second mapped path can occupy the entire strip behind a raised walk.
            if (
                row is None
                and edge is not None
                and edge[1] is self.walks
                and self.paths is not None
            ):
                row, edge = self.try_outer(
                    p, edge, q, (axis, shifts), (kind, source, owner)
                )
            if row is None:
                row = self.retry(kind, source, p, axis)
            if row is None:
                self.note(
                    source, p.coords[0], "Check obstructed or steep " + kind + "."
                )
                continue
            if kind == "stop":
                self.stops.append((source, row, axis, tags, station, edge))
        self.audit.metrics["stops_at_walk"] = sum(
            edge is not None for *_, edge in self.stops
        )

    def finish_part(self, part, material, source, origin):
        """Triangulate ground surfaces within the retained outline."""

        for tri in sh.get_parts(
            sh.constrained_delaunay_triangles(part.simplify(0.015).intersection(part))
        ):
            if tri.area >= 0.0001:
                self.rows.append(
                    Record(
                        material,
                        tuple(sh.get_coordinates(tri)[:3].flatten()),
                        origin,
                        source,
                    )
                )

    def station_fixture(self, model, source, row):
        """Search nearby pedestrian edges for station fittings."""
        fixture = None
        fronts = list(pedestrian_frontages(row.centre, self.paths, self.roads))
        sizes = [SIZES[model]]
        if model == "shelter":
            sizes.append((3, 0.85))
        for size in sizes:
            for frontage, direction in fronts:
                points = edge_positions(frontage, direction, model, (0,), size)
                fixture = self.fit(
                    model, points, direction, source, _Placement(size=size)
                )
                if fixture:
                    break
            if fixture:
                break

        return fixture

    def stop_fixture(self, model, source, row, axis, edge):
        """Try the standard offsets and then finer increments for benches."""

        x, z = row.centre
        a, b = axis
        offsets = (
            (s * t, back)
            for back in (0.6, 1.5, 2.4)
            for t in (2.1, 3, 4.2)
            for s in (1, -1)
        )
        candidates = ((x + a * u + b * v, z + b * u - a * v) for u, v in offsets)
        if edge is not None:
            delta = (x - edge[0][0]) * a + (z - edge[0][1]) * b
            along = (delta + s * t for t in (2.1, 2.5, 3, 3.5, 4.2, 5) for s in (1, -1))
            candidates = edge_positions(edge, axis, model, along)
        fixture = self.fit(model, candidates, axis, source)
        if not fixture and edge is not None and model == "bench":
            along = (delta + s * i / 10 for i in range(14, 51) for s in (1, -1))
            fixture = self.fit(
                model,
                edge_positions(edge, axis, model, along),
                axis,
                source,
                _Placement(on_mesh=True),
            )

        return fixture

    def apron(self, group, edge, source):
        """Clip stop surfacing around existing reserved areas."""

        # Extend a waiting pad from the walk without painting over the through route.
        apron = (
            sh.union_all(group)
            .convex_hull.buffer(0.36, join_style="mitre")
            .intersection(self.limits)
        )
        masks = self.index.geometries.take(
            self.index.query(apron, predicate="intersects")
        )
        free = apron.difference(sh.union_all(masks)).difference(self.occupied)
        for part in sh.get_parts(free):
            if part.geom_type == "Polygon" and any(
                part.intersects(shape) for shape in group
            ):
                self.finish_part(
                    part,
                    "platform" if edge[1] is self.walks else "concrete",
                    source,
                    "inferred",
                )
                self.occupied = self.occupied.union(part)

    def stop_groups(self):
        """Add requested fixtures before fitting each platform."""

        for source, row, axis, tags, station, edge in self.stops:
            group = [row.shape]
            for tag, model in (("shelter", "shelter"), ("bench", "bench")):
                if any(
                    r.kind == model
                    and (not station or r.origin != "inferred")
                    and hypot(r.centre[0] - row.centre[0], r.centre[1] - row.centre[1])
                    < 4
                    for r in self.rows
                ):
                    continue
                if tags.get(tag) != "yes":
                    continue
                fixture = self.stop_fixture(model, source, row, axis, edge)
                if not fixture and station:
                    fixture = self.station_fixture(model, source, row)
                if fixture:
                    group.append(fixture.shape)
                else:
                    self.note(source, row.centre, "Check space for stop " + model + ".")

            if edge is not None:
                self.apron(group, edge, source)

    def point_playground(self, shape, centre, source):
        """Try a single inferred spinner on an accessible recreation ground."""

        # Require clear space around one compact item. Do not invent a perimeter.
        # Move only within the containing recreation polygon, by at most 1 m.
        interior = sh.union_all(
            [g.buffer(-3.05) for g in self.grounds if g.covers(shape)]
        )
        if not interior.is_empty and shape.distance(interior) <= 1:
            centre = nearest_points(shape, interior)[1].coords[0]
        pad = sh.Point(centre).buffer(3)
        if (
            any(g.covers(pad) for g in self.grounds)
            and self.available(pad)
            and not any(pad.intersects(o) for o in self.objects)
            and not any(
                s.geom_type == "Polygon" and s.intersects(pad)
                for _, _, s, _ in self.sites
            )
        ):
            if self.fit("spinner", [centre], (1, 0), source, _Placement(pad)):
                self.objects.append(pad)
                self.note(
                    source,
                    centre,
                    "Fitted one inferred item inside clear recreation land.",
                    "repaired",
                )
                return True

        return False

    def usable_parts(self, shape, centre, source):
        """Clip the facility and reserve its remaining polygons."""

        if shape.geom_type != "Polygon" or shape.area < 1:
            self.note(
                source, centre, "Survey facility perimeter before inferring equipment."
            )
            return None
        if not shape.is_valid:
            shape = sh.make_valid(shape)
            self.note(source, centre, "Rebuilt facility topology.", "repaired")
        masks = self.index.geometries.take(
            self.index.query(shape, predicate="intersects")
        )
        free = (
            shape.intersection(self.limits)
            .difference(sh.union_all(masks))
            .difference(self.occupied)
        )
        parts = [
            part
            for part in sh.get_parts(free)
            if part.geom_type == "Polygon" and part.area >= 4
        ]
        if not parts:
            self.note(source, centre, "No usable facility area after exclusions.")
            return None
        area = max(parts, key=lambda p: p.area)
        self.occupied = self.occupied.union(sh.union_all(parts))

        return area, parts

    def surface(self, parts, source, centre, tags, uses):
        """Finish each fragment using the mapped or inferred material."""
        play, skate, sport = uses
        finish = tags.get("surface")
        if not finish:
            finish = (
                "rubber"
                if play
                else (
                    "concrete"
                    if skate
                    else "asphalt" if sport in ("court", "basketball") else "turf"
                )
            )
        material = {"grass": "turf", "artificial_turf": "turf", "paved": "asphalt"}.get(
            finish, finish
        )
        if material in FLOORS:
            for part in parts:
                self.finish_part(
                    part,
                    material,
                    source,
                    "mapped" if tags.get("surface") else "inferred",
                )
        else:
            self.note(source, centre, "Review unsupported surface " + finish + ".")

        return material

    def basins(self, area, source):
        """Reserve the surveyed depression and outline its rim."""

        for basin, drop, level in bowls(area, self.ground):
            self.audit.metrics["skate_bowls"] += 1
            self.audit.record(
                "confirmed",
                "environment.bowl",
                basin.centroid.coords[0],
                "Preserved surveyed depression and reserved its rim.",
                source=source,
                height_m=round(drop, 2),
            )
            self.objects.append(basin)
            for edge in lip(area, basin, level, self.ground):
                self.rows.append(Record("coping", edge, "inferred", source))

    def play(self, area, source, centre, play):
        """Fill gaps in existing play or skate equipment."""
        axis, width, depth = frame(area)
        a, b = axis
        x, z = area.centroid.coords[0]

        models = (
            ("swing", "slide", "spinner", "climber")
            if play
            else ("ramp", "rail", "box")
        )
        present = {
            r.kind for r in self.rows if not r.floor and area.covers(sh.Point(r.centre))
        }
        count = 0
        for j, model in enumerate(models):
            if model in present:
                continue
            # Spread equipment over the long and short axes before searching inwards.
            u, v = ((-0.18, -0.21), (0.18, 0.2), (-0.2, 0.24), (0.2, -0.24))[j]
            target = (
                x + a * u * width - b * v * depth,
                z + b * u * width + a * v * depth,
            )
            points = (
                *nearby(target, range(1, 10), axis),
                *nearby((x, z), range(1, 7), axis),
            )
            if self.fit(model, points, axis, source, _Placement(area)):
                count += 1
        if not count and not present:
            self.note(source, centre, "Check equipment layout or terrain.")

    def mark_field(self, source, centre, area, sport):
        """Scale the markings and fit end equipment."""
        axis, width, depth = frame(area)
        a, b = axis
        x, z = area.centroid.coords[0]

        for scale in (0.98, 0.94, 0.9, 0.85, 0.8):
            w, d = width * scale, depth * scale
            field = rectangle((x, z), axis, w, d)
            if w >= 6 and d >= 10 and area.covers(field):
                break
        else:
            self.note(source, centre, "Check non-rectangular or obstructed pitch.")
            return
        self.rows.append(Record(sport, (x, z, a, b, w, d), "inferred", source))
        if sport == "court":
            if not self.fit(
                "net", [(x, z)], axis, source, _Placement(field, (w - 0.2, 0.18))
            ):
                self.note(source, centre, "Check net support.")
        else:
            fixture = {"field": "goal", "basketball": "basket", "rugby_field": "rugby"}[
                sport
            ]
            for end in (-1, 1):
                v = end * ((d - SIZES[fixture][1]) / 2 - 0.1)
                if not self.fit(
                    fixture,
                    [(x - b * v, z + a * v)],
                    (a * end, b * end),
                    source,
                    _Placement(field),
                ):
                    self.note(source, centre, "Check end support for " + fixture + ".")

    def pitch(self, area, source, centre, uses):
        """Fit the playing surface and reserve end supports."""
        sports, sport, material = uses
        if sports == ["bowls"] and material == "turf":
            self.note(
                source,
                centre,
                "Kept the mapped bowls green free of field markings.",
                "confirmed",
            )
            return
        if not sport:
            self.note(source, centre, "Confirm pitch sport before adding markings.")
            return
        if any(area.contains(g.centroid) for g in self.objects):
            self.note(source, centre, "Review equipment inside pitch.")
            return
        self.mark_field(source, centre, area, sport)

    def facilities(self):
        """Reserve small sites first and apply the chosen sport."""

        for source, kind, shape, tags in sorted(
            self.sites, key=lambda e: (e[2].area, e[0])
        ):
            centre = shape.representative_point().coords[0]
            if (
                kind == "playground"
                and shape.geom_type == "Point"
                and tags.get("access") not in ("private", "no")
            ):
                if self.point_playground(shape, centre, source):
                    continue
            result = self.usable_parts(shape, centre, source)
            if result is None:
                continue
            area, parts = result
            sports = [
                (self.aliases or {}).get(s, s) for s in tags.get("sport", "").split(";")
            ]
            play = kind == "playground"
            skate = kind == "skate_park" or "skateboard" in sports
            sport = next((SPORTS[s] for s in sports if s in SPORTS), None)
            material = self.surface(parts, source, centre, tags, (play, skate, sport))
            if skate:
                self.basins(area, source)
            if play or skate:
                self.play(area, source, centre, play)
            else:
                self.pitch(area, source, centre, (sports, sport, material))

    def park_furniture(self, park, source, tags, access):
        """Add missing furnishings near walking links to playgrounds."""
        play_sites, edge = access
        margin = park.difference(self.occupied.buffer(0.6))
        for kind in ("bench", "bin", "table"):
            if tags.get(kind) == "no" or (kind == "table" and park.area < 5000):
                continue
            if any(
                r.kind == kind and park.distance(sh.Point(r.centre)) < 5
                for r in self.rows
            ):
                continue
            target = nearest_points(sh.union_all(play_sites), edge)[1]
            if target.distance(sh.union_all(play_sites)) > 24:
                continue
            for p in nearby(target.coords[0], range(2, 13), (1, 0)):
                q = sh.Point(p)
                if not margin.contains(q) or not (0.8 < q.distance(edge) < 4):
                    continue
                pt = nearest_points(q, edge)[1]
                axis = (
                    (pt.y - q.y) / pt.distance(q),
                    (q.x - pt.x) / pt.distance(q),
                )
                if self.fit(kind, [p], axis, source, _Placement(margin)):
                    break

    def park_links(self):
        """Identify parks with accessible play equipment."""

        if self.paths is not None and not self.paths.is_empty:
            for source, park, tags in sorted(self.parks, key=lambda e: e[0]):
                if not park.is_valid or park.geom_type != "Polygon":
                    continue
                play_sites = [
                    s
                    for _, k, s, _ in self.sites
                    if k == "playground" and park.covers(s.centroid)
                ]
                if not play_sites:
                    continue
                edge = self.paths.boundary.intersection(park)
                if edge.is_empty:
                    continue
                self.park_furniture(park, source, tags, (play_sites, edge))

    def result(self):
        """Validate final clearances and publish the placement totals."""

        validate(
            self.rows,
            self.limits,
            self.index,
            passing=self.passing,
            hard=self.edge_index,
        )
        self.audit.metrics["environment"] = dict(
            Counter(r.kind for r in self.rows if not r.floor)
        )
        self.audit.metrics["environment_sources"] = len({r.source for r in self.rows})
        return self.rows


def layout(items, blocked, ground, audit, context: FacilityContext = FacilityContext()):
    """Reserve explicit objects first. Never move a mapped site to make fittings fit."""
    plan = _Facilities(blocked, ground, audit, context)
    plan.classify_sites(items)
    plan.mapped()
    plan.stop_groups()
    plan.facilities()
    plan.park_links()
    return plan.result()


def _clearance(row, shape, exclusions, passing, hard):
    """Select the reserved strip and applicable exclusion index."""

    checks = exclusions
    if passing and row.source in passing and row.kind in ("rack", "bin"):
        strip = passing[row.source]
        if not strip.buffer(1e-7).covers(shape):
            raise ValueError("Invalid pedestrian edge placement")
        shape = strip
        checks = hard

    return shape, checks


def validate(records, limits, exclusions, *, passing=None, hard=None):
    """Reject overlapping solids, blocked clearances and invalid export footprints."""
    solids = []
    for row in records:
        shape = row.shape
        if not shape.is_valid or not limits.buffer(1e-5).covers(shape):
            raise ValueError(f"Invalid {row.kind} footprint from {row.source}")
        if row.floor or row.kind in LINES or row.kind == "coping":
            continue
        shape, checks = _clearance(row, shape, exclusions, passing, hard)
        if len(checks.query(shape, predicate="intersects")):
            raise ValueError(f"Blocked {row.kind} from {row.source}")
        solids.append(shape)
    if not solids:
        return
    i, j = sh.STRtree(solids).query(solids, predicate="intersects")
    if (i != j).any():
        raise ValueError("Overlapping facility solids")
