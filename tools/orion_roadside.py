"""Metric road paint and roadside layout, independent of regional policy."""

import math
from collections import defaultdict
from dataclasses import dataclass
import numpy as np
import shapely as sh
from shapely.ops import substring


def dashes(line, mark, gap, width, inset=0):
    """Yield complete flat-ended marks in metres, following the actual bends."""
    if not all(math.isfinite(x) and x > 0 for x in (width, mark, gap)) or not (
        math.isfinite(inset) and inset >= 0
    ):
        raise ValueError("Invalid broken line dimensions")
    for start in np.arange(inset, line.length - inset - mark + 1e-9, mark + gap):
        yield substring(line, start, start + mark).buffer(width / 2, cap_style="flat")


def frame(line, distance, direction=1):
    """Return station, travel and left vectors in east/south coordinates."""
    if direction not in (-1, 1) or not 0 <= distance <= line.length:
        raise ValueError("Invalid approach station")
    a = line.interpolate(max(0, distance - 1))
    b = line.interpolate(distance + 1)
    delta = np.subtract(b.coords[0], a.coords[0])
    length = np.linalg.norm(delta)
    if not length:
        raise ValueError("Undefined road tangent")
    along = direction * delta / length
    return np.array(line.interpolate(distance).coords[0]), along, along[::-1] * [1, -1]


def stations(line, spacing, setback):
    """Distribute posts symmetrically with a minimum clearance from both ends."""
    if not (0 < spacing < math.inf and 0 <= setback < math.inf):
        raise ValueError("Invalid post spacing")
    if line.length < 2 * setback or not line.length:
        return
    count = max(1, round(line.length / spacing))
    for i in range(count):
        distance = line.length * (i + 0.5) / count
        if setback <= distance <= line.length - setback:
            yield distance


class PostIndex:
    """Reserve clear locations against fixed obstacles, junctions and earlier posts."""

    def __init__(self, obstacles, junctions):
        self.obstacles = sh.STRtree(list(obstacles))
        self.junctions = sh.STRtree(list(junctions))
        self.positions = {}

    def accept(self, point, clearance, setback, separation):
        """Reserve a post if all three minimum metric distances hold."""
        if not all(
            math.isfinite(x) and x >= 0 for x in (clearance, setback, separation)
        ):
            raise ValueError("Invalid post clearance")
        p = sh.Point(point)
        if not np.isfinite(p.coords[0]).all():
            return False
        for tree, distance in ((self.obstacles, clearance), (self.junctions, setback)):
            if len(tree.query(p, predicate="dwithin", distance=distance)):
                return False
        # Search neighbouring grid buckets even when two roads share a verge.
        x, z = (math.floor(v / 10) for v in point)
        reach = math.ceil(separation / 10)
        for i in range(x - reach, x + reach + 1):
            for j in range(z - reach, z + reach + 1):
                if any(
                    math.dist(point, q) <= separation
                    for q in self.positions.get((i, j), ())
                ):
                    return False
        self.positions.setdefault((x, z), []).append(tuple(point))
        return True


def rail_panels(line, excluded, pitch):
    """Clip a mapped rail before subdividing its bends into bounded straight panels."""
    if not 0 < pitch < math.inf:
        raise ValueError("Invalid rail pitch")
    for part in sh.get_parts(line - excluded):
        if part.geom_type != "LineString":
            continue
        points = sh.segmentize(part, pitch).coords
        for a, b in zip(points, points[1:]):
            if math.dist(a, b) >= 0.01:
                yield sh.LineString([a, b])


@dataclass(frozen=True)
class Approach:
    """One arm arriving at a vertex, indexed by input road and traversal sign."""

    road: int
    line: sh.LineString
    station: float
    direction: int

    @property
    def length(self):
        """Available distance upstream on the source way."""
        return self.station if self.direction > 0 else self.line.length - self.station

    def at(self, setback):
        """Return an incoming travel frame at a nonnegative upstream distance."""
        if not 0 <= setback <= self.length:
            raise ValueError("Approach too short")
        return frame(self.line, self.station - self.direction * setback, self.direction)


def approaches(lines):
    """Index arms on either side of each exact vertex without joining overpasses."""
    result = defaultdict(list)
    for i, line in enumerate(lines):
        points = list(line.coords)
        station = 0
        total = line.length
        for a, b in zip(points, points[1:]):
            length = math.dist(a, b)
            if length:
                result[a].append(Approach(i, line, station, -1))
                # Segment sums can exceed GEOS length by a few floating-point units.
                station = min(total, station + length)
                result[b].append(Approach(i, line, station, 1))
    return result


def turn(incoming, outgoing):
    """Classify a left, straight or right exit from the approach in the XZ plane."""
    _, _, left = incoming.at(min(5, incoming.length / 2))
    _, reverse, _ = outgoing.at(min(5, outgoing.length / 2))
    side = float(left @ reverse)
    return 0 if abs(side) < 0.5 else (1 if side > 0 else -1)


def bands(width, minimum, maximum):
    """Fit centred alternating strips with unpainted edges and equal pitch."""
    if not 0 < minimum <= maximum < math.inf or not 0 < width < math.inf:
        raise ValueError("Invalid crossing dimensions")
    count = int(width / minimum)
    if count % 2 == 0:
        count -= 1
    if count < 3 or width / count > maximum:
        return []
    pitch = width / count
    return [
        ((i - count / 2) * pitch, (i + 1 - count / 2) * pitch)
        for i in range(1, count, 2)
    ]
