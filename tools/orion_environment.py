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
        if self.kind in ("pole", "pole_transformer") and (w != 2.4 or not 6 <= d <= 18):
            raise ValueError("Invalid pole dimensions")
        if self.kind in ("transformer", "substation") and (w, d) != SIZES[self.kind]:
            raise ValueError("Invalid equipment dimensions")
        if self.kind in ("palisade", "service_gate") and (w < 0.29 or d != 0.15):
            raise ValueError("Invalid enclosure dimensions")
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
            return sh.Point(self.centre).buffer(.14)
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


def lip(area, basin, level, ground):
    """Follow a closed contour through cell-centred elevation samples."""
    segments = []
    left, top, right, bottom = map(int, basin.bounds)
    for z in range(max(0, top - 3), min(len(ground) - 1, bottom + 4)):
        for x in range(max(0, left - 3), min(ground.shape[1] - 1, right + 4)):
            a, b, c, d = (x, z), (x + 1, z), (x + 1, z + 1), (x, z + 1)
            for tri in ((a, b, c), (a, c, d)):
                cuts = []
                for u, v in zip(tri, tri[1:] + tri[:1]):
                    i, j = sorted((u, v))
                    m, n = ground[i[1], i[0]], ground[j[1], j[0]]
                    if (m < level) != (n < level):
                        t = (level - m) / (n - m)
                        cuts.append(
                            tuple(0.5 + i[k] + (j[k] - i[k]) * t for k in (0, 1))
                        )
                if len(cuts) == 2 and cuts[0] != cuts[1]:
                    segments.append(sh.LineString(cuts))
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


def boarding_edge(p, kerb, axis, walks, paths, roads):
    """Trace outwards from the nearest kerb, stopping before another road."""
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
                options.append((link.length, pos, (a, b)))
    for _, pos, axis in sorted(options):
        yield (pos, paths), axis


def layout(
    items,
    blocked,
    ground,
    audit,
    roads=None,
    paths=None,
    aliases=None,
    walks=None,
    pedestrian=(),
):
    """Reserve explicit objects first. Never move a mapped site to make fittings fit."""
    audit.metrics["skate_bowls"] = 0
    rows = []
    objects = []
    sites = []
    parks = []
    grounds = []
    stops = []
    stations = []
    limits = sh.box(1, 1, ground.shape[1] - 2, len(ground) - 2)
    hard = [
        g.buffer(0.45, quad_segs=3) if g.geom_type == "Point" else g for g in blocked
    ]
    index = sh.STRtree(hard + list(pedestrian))
    edge_index = sh.STRtree(hard) if len(pedestrian) else None
    passing = {}

    entries = []
    for source, shape, tags in sorted(items, key=lambda item: item[0]):
        kind = classify(tags)
        if not kind or shape.is_empty or not shape.intersects(limits):
            continue
        if kind == "station":
            if shape.geom_type == "Polygon":
                stations.append(shape)
        elif kind == "recreation_ground":
            if (
                shape.geom_type == "Polygon"
                and shape.is_valid
                and tags.get("access") not in ("private", "no")
            ):
                grounds.append(shape)
        elif kind == "park":
            if tags.get("access") not in ("no", "private"):
                parks.append((source, shape, tags))
        elif kind in ("pitch", "playground", "skate_park"):
            sites.append((source, kind, shape, tags))
        else:
            entries.append((source, kind, shape, tags))

    def note(source, p, reason, status="review"):
        audit.record(status, "environment.placement", p, reason, source=source)

    def available(poly):
        return limits.covers(poly) and not len(
            index.query(poly, predicate="intersects")
        )

    def fit(
        kind,
        points,
        axis,
        source,
        area=None,
        size=None,
        mapped=False,
        reference=None,
        on_mesh=False,
        edge_fit=False,
    ):
        w, d = size or SIZES[kind]
        for i, p in enumerate(points):
            poly = rectangle(p, axis, w, d)
            if area is not None and not area.covers(poly):
                continue
            if edge_fit:
                a, b = axis
                strip = rectangle((p[0] - b, p[1] + a), axis, w + 0.2, d + 2)
                if (
                    not limits.covers(strip)
                    or not paths.covers(strip)
                    or len(edge_index.query(strip, predicate="intersects"))
                    or any(strip.intersects(g) for g in objects)
                ):
                    continue
            elif not available(poly):
                continue
            if any(poly.distance(g) < 0.22 for g in objects):
                continue
            samples = sh.get_coordinates(sh.segmentize(poly, 0.5))
            probes = np.vstack([samples, p])
            if on_mesh:
                levels = terrain_levels(ground, probes)
            else:
                x, z = np.rint(probes).astype(int).T
                levels = ground[z, x]
            if not np.isfinite(levels).all() or np.ptp(levels) > 0.16 + 0.105 * max(
                w, d
            ):
                continue
            moved = i if reference is None else reference.distance(sh.Point(p)) > 0.01
            origin = ("adjusted" if moved else "mapped") if mapped else "inferred"
            row = Record(kind, (*p, *axis, w, d), origin, source)
            if origin == "adjusted":
                note(
                    source, p, "Moved " + kind + " to nearby clear ground.", "repaired"
                )
            rows.append(row)
            if edge_fit:
                passing[row.source] = strip
            objects.append(strip if edge_fit else poly)
            return row
        return None

    # Face the nearest access edge. Preserve the original side of the road.
    for source, kind, shape, tags in sorted(entries, key=lambda e: e[0]):
        p = shape.centroid
        if not limits.contains(p):
            continue
        axis = (1.0, 0.0)
        edge = None
        station = kind == "stop" and any(site.covers(p) for site in stations)
        route = roads if kind == "stop" else paths
        if route is not None and not route.is_empty:
            q = nearest_points(p, route.boundary)[1]
            dist = p.distance(q)
            if 0 < dist < 12:
                sign = -1 if route.contains(p) else 1
                axis = (sign * (q.y - p.y) / dist, sign * (p.x - q.x) / dist)
                if kind == "stop" and walks is not None and not station:
                    edge = boarding_edge(p, q, axis, walks, paths, roads)
        owner = next(
            (
                s
                for _, k, s, _ in sites
                if k == "playground" and s.is_valid and s.covers(p)
            ),
            None,
        )

        def positions():
            for pos in nearby((p.x, p.y), (0.65, 1.2, 1.9, 2.6, 3.4), axis):
                if (
                    roads is None
                    or roads.contains(p)
                    or not sh.LineString([p.coords[0], pos]).crosses(roads)
                ):
                    yield pos

        shifts = (0, 0.5, -0.5, 1, -1, 1.8, -1.8, 2.6, -2.6, 3.4, -3.4)
        candidates = (
            positions() if edge is None else edge_positions(edge, axis, kind, shifts)
        )
        row = fit(kind, candidates, axis, source, owner, mapped=True, reference=p)
        # A second mapped path can occupy the entire strip behind a raised walk.
        if row is None and edge is not None and edge[1] is walks and paths is not None:
            outer = boarding_edge(p, q, axis, None, paths, roads)
            if outer and sh.Point(outer[0]).distance(q) > sh.Point(edge[0]).distance(q):
                row = fit(
                    kind,
                    edge_positions(
                        outer,
                        axis,
                        kind,
                        shifts,
                    ),
                    axis,
                    source,
                    owner,
                    mapped=True,
                    reference=p,
                )
                if row:
                    edge = outer
        if (
            row is None
            and kind in ("rack", "bin")
            and edge_index is not None
            and paths is not None
            and paths.distance(p) < 1
        ):
            # A paved plaza can extend all the way to a building or kerb.
            # Place against its edge only with an uninterrupted passing strip.
            for (edge, _), direction in pedestrian_frontages(p.coords[0], paths, roads):
                a, b = direction
                back = SIZES[kind][1] / 2 + 0.08
                spot = (edge[0] - b * back, edge[1] + a * back)
                if sh.Point(spot).distance(p) > 3.4:
                    continue
                row = fit(
                    kind,
                    [spot],
                    direction,
                    source,
                    mapped=True,
                    reference=p,
                    on_mesh=True,
                    edge_fit=True,
                )
                if row:
                    break
        if row is None and kind == "table" and (paths is None or paths.distance(p) > 6):
            # Search a wider contour around an isolated picnic site, never across a road.
            targets = (
                pos
                for pos in nearby(p.coords[0], (4, 5, 6), axis)
                if not len(
                    index.query(
                        sh.LineString([p.coords[0], pos]), predicate="intersects"
                    )
                )
                and (roads is None or sh.LineString([p.coords[0], pos]).disjoint(roads))
            )
            row = fit(
                kind, targets, axis, source, mapped=True, reference=p, on_mesh=True
            )
        if row is None:
            note(source, p.coords[0], "Check obstructed or steep " + kind + ".")
            continue
        if kind == "stop":
            stops.append((source, row, axis, tags, station, edge))
    audit.metrics["stops_at_walk"] = sum(edge is not None for *_, edge in stops)

    def finish_part(part, material, source, origin):
        for tri in sh.get_parts(
            sh.constrained_delaunay_triangles(part.simplify(0.015).intersection(part))
        ):
            if tri.area >= 0.0001:
                rows.append(
                    Record(
                        material,
                        tuple(sh.get_coordinates(tri)[:3].flatten()),
                        origin,
                        source,
                    )
                )

    occupied = sh.Polygon()
    for source, row, axis, tags, station, edge in stops:
        group = [row.shape]
        for tag, model in (("shelter", "shelter"), ("bench", "bench")):
            if any(
                r.kind == model
                and (not station or r.origin != "inferred")
                and hypot(r.centre[0] - row.centre[0], r.centre[1] - row.centre[1]) < 4
                for r in rows
            ):
                continue
            if tags.get(tag) != "yes":
                continue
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
                along = (
                    delta + s * t for t in (2.1, 2.5, 3, 3.5, 4.2, 5) for s in (1, -1)
                )
                candidates = edge_positions(edge, axis, model, along)
            fixture = fit(model, candidates, axis, source)
            if not fixture and edge is not None and model == "bench":
                along = (delta + s * i / 10 for i in range(14, 51) for s in (1, -1))
                fixture = fit(
                    model,
                    edge_positions(edge, axis, model, along),
                    axis,
                    source,
                    on_mesh=True,
                )
            if not fixture and station:
                fronts = list(pedestrian_frontages(row.centre, paths, roads))
                sizes = [SIZES[model]]
                if model == "shelter":
                    sizes.append((3, 0.85))
                for size in sizes:
                    for frontage, direction in fronts:
                        points = edge_positions(frontage, direction, model, (0,), size)
                        fixture = fit(model, points, direction, source, size=size)
                        if fixture:
                            break
                    if fixture:
                        break
            if fixture:
                group.append(fixture.shape)
            else:
                note(source, row.centre, "Check space for stop " + model + ".")

        if edge is not None:
            # Extend a waiting pad from the walk without painting over the through route.
            apron = (
                sh.union_all(group)
                .convex_hull.buffer(0.36, join_style="mitre")
                .intersection(limits)
            )
            masks = index.geometries.take(index.query(apron, predicate="intersects"))
            free = apron.difference(sh.union_all(masks)).difference(occupied)
            for part in sh.get_parts(free):
                if part.geom_type == "Polygon" and any(
                    part.intersects(shape) for shape in group
                ):
                    finish_part(
                        part,
                        "platform" if edge[1] is walks else "concrete",
                        source,
                        "inferred",
                    )
                    occupied = occupied.union(part)
    for source, kind, shape, tags in sorted(sites, key=lambda e: (e[2].area, e[0])):
        centre = shape.representative_point().coords[0]
        if (
            kind == "playground"
            and shape.geom_type == "Point"
            and tags.get("access") not in ("private", "no")
        ):
            # Require clear space around one compact item. Do not invent a perimeter.
            # Move only within the containing recreation polygon, by at most 1 m.
            interior = sh.union_all(
                [g.buffer(-3.05) for g in grounds if g.covers(shape)]
            )
            if not interior.is_empty and shape.distance(interior) <= 1:
                centre = nearest_points(shape, interior)[1].coords[0]
            pad = sh.Point(centre).buffer(3)
            if (
                any(g.covers(pad) for g in grounds)
                and available(pad)
                and not any(pad.intersects(o) for o in objects)
                and not any(
                    s.geom_type == "Polygon" and s.intersects(pad)
                    for _, _, s, _ in sites
                )
            ):
                if fit("spinner", [centre], (1, 0), source, pad):
                    objects.append(pad)
                    note(
                        source,
                        centre,
                        "Fitted one inferred item inside clear recreation land.",
                        "repaired",
                    )
                    continue
        if shape.geom_type != "Polygon" or shape.area < 1:
            note(
                source, centre, "Survey facility perimeter before inferring equipment."
            )
            continue
        if not shape.is_valid:
            shape = sh.make_valid(shape)
            note(source, centre, "Rebuilt facility topology.", "repaired")
        masks = index.geometries.take(index.query(shape, predicate="intersects"))
        free = (
            shape.intersection(limits)
            .difference(sh.union_all(masks))
            .difference(occupied)
        )
        parts = [
            part
            for part in sh.get_parts(free)
            if part.geom_type == "Polygon" and part.area >= 4
        ]
        if not parts:
            note(source, centre, "No usable facility area after exclusions.")
            continue
        area = max(parts, key=lambda p: p.area)
        occupied = occupied.union(sh.union_all(parts))
        axis, width, depth = frame(area)
        a, b = axis
        x, z = area.centroid.coords[0]
        sports = [(aliases or {}).get(s, s) for s in tags.get("sport", "").split(";")]
        play = kind == "playground"
        skate = kind == "skate_park" or "skateboard" in sports
        sport = next((SPORTS[s] for s in sports if s in SPORTS), None)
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
                finish_part(
                    part,
                    material,
                    source,
                    "mapped" if tags.get("surface") else "inferred",
                )
        else:
            note(source, centre, "Review unsupported surface " + finish + ".")
        if skate:
            for basin, drop, level in bowls(area, ground):
                audit.metrics["skate_bowls"] += 1
                audit.record(
                    "confirmed",
                    "environment.bowl",
                    basin.centroid.coords[0],
                    "Preserved surveyed depression and reserved its rim.",
                    source=source,
                    height_m=round(drop, 2),
                )
                objects.append(basin)
                for edge in lip(area, basin, level, ground):
                    rows.append(Record("coping", edge, "inferred", source))
        if play or skate:
            models = (
                ("swing", "slide", "spinner", "climber")
                if play
                else ("ramp", "rail", "box")
            )
            present = {
                r.kind for r in rows if not r.floor and area.covers(sh.Point(r.centre))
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
                if fit(model, points, axis, source, area):
                    count += 1
            if not count and not present:
                note(source, centre, "Check equipment layout or terrain.")
            continue
        if sports == ["bowls"] and material == "turf":
            note(
                source,
                centre,
                "Kept the mapped bowls green free of field markings.",
                "confirmed",
            )
            continue
        if not sport:
            note(source, centre, "Confirm pitch sport before adding markings.")
            continue
        if any(area.contains(g.centroid) for g in objects):
            note(source, centre, "Review equipment inside pitch.")
            continue
        for scale in (0.98, 0.94, 0.9, 0.85, 0.8):
            w, d = width * scale, depth * scale
            field = rectangle((x, z), axis, w, d)
            if w >= 6 and d >= 10 and area.covers(field):
                break
        else:
            note(source, centre, "Check non-rectangular or obstructed pitch.")
            continue
        rows.append(Record(sport, (x, z, a, b, w, d), "inferred", source))
        if sport == "court":
            if not fit("net", [(x, z)], axis, source, field, (w - 0.2, 0.18)):
                note(source, centre, "Check net support.")
        else:
            fixture = {"field": "goal", "basketball": "basket", "rugby_field": "rugby"}[
                sport
            ]
            for end in (-1, 1):
                v = end * ((d - SIZES[fixture][1]) / 2 - 0.1)
                if not fit(
                    fixture, [(x - b * v, z + a * v)], (a * end, b * end), source, field
                ):
                    note(source, centre, "Check end support for " + fixture + ".")
    # Infer at most one of each near a mapped park play area and an actual path.
    # Never use park size alone as evidence for a playground or a stop.
    if paths is not None and not paths.is_empty:
        for source, park, tags in sorted(parks, key=lambda e: e[0]):
            if not park.is_valid or park.geom_type != "Polygon":
                continue
            play_sites = [
                s
                for _, k, s, _ in sites
                if k == "playground" and park.covers(s.centroid)
            ]
            if not play_sites:
                continue
            edge = paths.boundary.intersection(park)
            if edge.is_empty:
                continue
            margin = park.difference(occupied.buffer(0.6))
            for kind in ("bench", "bin", "table"):
                if tags.get(kind) == "no" or (kind == "table" and park.area < 5000):
                    continue
                if any(
                    r.kind == kind and park.distance(sh.Point(r.centre)) < 5
                    for r in rows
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
                    if fit(kind, [p], axis, source, margin):
                        break
    validate(rows, limits, index, passing=passing, hard=edge_index)
    audit.metrics["environment"] = dict(Counter(r.kind for r in rows if not r.floor))
    audit.metrics["environment_sources"] = len({r.source for r in rows})
    return rows


def validate(records, limits, exclusions, *, passing=None, hard=None):
    """Reject overlapping solids, blocked clearances and invalid export footprints."""
    solids = []
    for row in records:
        shape = row.shape
        if not shape.is_valid or not limits.buffer(1e-5).covers(shape):
            raise ValueError(f"Invalid {row.kind} footprint from {row.source}")
        if row.floor or row.kind in LINES or row.kind == "coping":
            continue
        checks = exclusions
        if passing and row.source in passing and row.kind in ("rack", "bin"):
            strip = passing[row.source]
            if not strip.buffer(1e-7).covers(shape):
                raise ValueError("Invalid pedestrian edge placement")
            shape = strip
            checks = hard
        if len(checks.query(shape, predicate="intersects")):
            raise ValueError(f"Blocked {row.kind} from {row.source}")
        solids.append(shape)
    if not solids:
        return
    i, j = sh.STRtree(solids).query(solids, predicate="intersects")
    if (i != j).any():
        raise ValueError("Overlapping facility solids")
