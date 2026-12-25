"""Passing fork geometry, separator layout, deck strokes and edge markers."""


import math
from collections import defaultdict
from dataclasses import dataclass
import numpy as np
import shapely as sh
from shapely.ops import substring
from orion_roadside import (
    approaches,
    frame,
    stations,
    turn,
)


@dataclass(frozen=True)
class ForkArm:
    """Outward axis, outer traffic lane and join station on the original arm."""

    axis: sh.LineString
    running: sh.LineString
    station: float


@dataclass(frozen=True)
class PassingFork:
    """Full pavement, opposing divider and both arms up to a splitter tip."""

    surface: sh.Polygon
    separator: sh.LineString
    arms: tuple


def _fork_stem(roads, arms):
    """Find the two-way arm facing a pair of diverging one-way approaches."""
    flow = [roads[a.road][3] for a in arms]
    if len(arms) != 3 or flow.count(0) != 1 or None in flow:
        return None
    stem = arms[flow.index(0)]
    tangent = stem.at(0)[1]
    if all(tangent @ arm.at(0)[1] < -0.78 for arm in arms if arm is not stem):
        return stem
    return None


def _fit_branches(roads, arms, stem, node, audit):
    """Fit a complete fork or report the first unsupported condition for review."""
    branches = {
        -arm.direction * roads[arm.road][3]: arm for arm in arms if arm is not stem
    }
    _, width, count, _ = roads[stem.road]
    if set(branches) != {-1, 1} or len({a.road for a in arms}) != 3:
        audit.record(
            "review",
            "lane.direction",
            node,
            "Check branch directions and connectivity",
        )
        return
    ordered = [branches[1], branches[-1]]
    counts = [roads[a.road][2] for a in ordered]
    if sum(counts) != count or count not in (2, 3) or min(counts) < 1:
        audit.record(
            "review",
            "lane.allocation",
            node,
            "Check lane gain or loss at fork",
            lanes=[count, *counts],
        )
        return
    fit = None
    if all(a.length == a.line.length for a in arms):
        axis = stem.line if stem.direction > 0 else stem.line.reverse()
        offset = width * (counts[0] / count - 0.5)
        fit = passing_fork(
            axis,
            width,
            offset,
            [
                (
                    a.line if a.direction < 0 else a.line.reverse(),
                    roads[a.road][1],
                )
                for a in ordered
            ],
        )
    if fit is None:
        audit.record(
            "review",
            "lane.geometry",
            node,
            "Check branch curvature and splitter tip",
        )
    else:
        yield stem, ordered, fit
    return


def _check_transitions(roads, arms, node, audit):
    """Count through pairs and report abrupt changes of lane allocation or width."""
    directions = [a.at(0)[1] for a in arms]
    flow = [roads[a.road][3] for a in arms]
    through = 0
    # Only compare near-straight continuations with compatible travel.
    # Turning movements and side roads need not have the same capacity.
    for i, a in enumerate(arms):
        for j in range(i + 1, len(arms)):
            b = arms[j]
            if a.road == b.road or directions[i] @ directions[j] > -0.95:
                continue
            if (
                None in (flow[i], flow[j])
                or flow[i] * a.direction * flow[j] * b.direction > 0
            ):
                continue
            through += 1
            _, w, n, _ = roads[a.road]
            _, v, m, _ = roads[b.road]
            gap = abs(w - v) / 2
            if n != m or gap > 0.5:
                audit.record(
                    "review",
                    "lane.transition",
                    node,
                    "Check through lane allocation and edge taper",
                    lanes=[n, m],
                    gap_m=round(gap, 3),
                )
    return through


def junction_forks(roads, audit, bounds=None):
    """Screen all shared road vertices, yielding supported left-driving forks.

    Inputs are axis, width in metres, lane count and flow (0, +/-1, or None
    when protected). Yield the stem approach, ordered arms and proposed fit.
    A geometric crossing without a common vertex never establishes a join.
    """
    junctions = joins = through = 0
    for node, arms in approaches(r[0] for r in roads).items():
        if len(arms) < 2 or (bounds is not None and not bounds.covers(sh.Point(node))):
            continue
        if len(arms) == 2:
            if arms[0].road == arms[1].road:
                continue
            joins += 1
        else:
            junctions += 1
        stem = _fork_stem(roads, arms)
        if stem is not None:
            yield from _fit_branches(roads, arms, stem, node, audit)
        else:
            through += _check_transitions(roads, arms, node, audit)
    audit.metrics.update(junctions=junctions, way_joins=joins, through_pairs=through)


def check_lane_links(nodes, sections, branches, audit):
    """Measure lateral jumps across near-straight links at traffic junctions.

    Count every connected movement, including alternative turns. Compare the
    final stations against the local heading bisector so a normal bend alone
    does not look like a sideways step. Keep ambiguous transitions for review.
    """
    neighbours = defaultdict(set)
    exits = defaultdict(list)
    for first, last, a, b in sections:
        neighbours[a].add(b)
        neighbours[b].add(a)
        if nodes[last][3] != last:
            exits[last].append(nodes[last][3])
    for last, first in branches:
        exits[last].append(first)
    movements = through = 0
    for _, last, _, node in sections:
        if len(neighbours[node]) < 3:
            continue
        for first in exits[last]:
            movements += 1
            before = np.subtract(nodes[last][:2], nodes[last - 1][:2])
            after = np.subtract(nodes[first + 1][:2], nodes[first][:2])
            if min(np.linalg.norm(before), np.linalg.norm(after)) < 0.001:
                audit.record(
                    "review", "lane.station", node, "Check coincident traffic stations"
                )
                continue
            before /= np.linalg.norm(before)
            after /= np.linalg.norm(after)
            if before @ after < 0.9:
                continue
            through += 1
            along = before + after
            along /= np.linalg.norm(along)
            delta = np.subtract(nodes[first][:2], nodes[last][:2])
            lateral = abs(delta @ (along[::-1] * [-1, 1]))
            if lateral > 0.75 and lateral > 0.2 * np.linalg.norm(delta):
                audit.record(
                    "review",
                    "lane.link",
                    node,
                    "Check sideways movement between lane centres",
                    gap_m=round(float(lateral), 3),
                    source=last,
                    target=first,
                )
    audit.metrics.update(junction_movements=movements, through_movements=through)


def align_fork_lanes(nodes, sections, running):
    """Move only stations on the fitted arms, retaining links and setbacks."""
    for first, last, a, b in sections:
        if (a, b) not in running:
            continue
        for row in nodes[first : last + 1]:
            for road, branch in running[a, b]:
                station = road.project(sh.Point(row[:2]))
                if station >= branch.station:
                    continue
                path = branch.running
                # A second directed lane lies on the other side of the axis.
                direction = np.subtract(b, a)
                if np.subtract(row[:2], a) @ (direction[::-1] * [-1, 1]) > 0:
                    path = sh.LineString(
                        2 * np.asarray(branch.axis.coords) - np.asarray(path.coords)
                    )
                row[:2] = path.interpolate(
                    station / branch.station, normalized=True
                ).coords[0]
                break


def _splitter_tip(stem, width, offset, arms):
    """Find the first shared nose on both compatible branch offsets."""
    edges = []
    for (line, size), side in zip(arms, (-1, 1)):
        if line.coords[0] != stem.coords[-1] or not 0 < size < math.inf:
            return None
        start = width / 2 - side * offset
        if not 0.8 * start <= size <= 1.5 * start:
            return None
        edges.append(sh.offset_curve(line, -side * size / 2))
    tip = edges[0] & edges[1]
    # A bounded island can have a second nose where the same arms rejoin.
    # Each mouth owns only the first intersection along both outward axes.
    if (
        isinstance(tip, sh.MultiPoint)
        and len(tip.geoms) == 2
        and arms[0][0].coords[-1] == arms[1][0].coords[-1]
    ):
        a, b = sorted(tip.geoms, key=arms[0][0].project)
        if all(line.project(a) < line.project(b) for line, _ in arms):
            tip = a
    if tip.is_empty or not isinstance(tip, sh.Point):
        return None
    return tip


def passing_fork(stem, width, offset, arms):
    """Fit a symmetric 1+1 or 2+1 section to two outward ways ordered left to right.

    The stem ends at the common node. Offset is the signed opposing divider
    in the stem frame. Each arm supplies its axis and paved width in metres.
    Return None for ambiguous or unsupported geometry, leaving inputs intact.
    """
    if (
        len(arms) != 2
        or not 0 < width < math.inf
        or (offset != 0 and not math.isclose(abs(offset) * 6, width))
    ):
        return None
    origin, along, _ = frame(stem, stem.length)
    right = along[::-1] * [-1, 1]
    tip = _splitter_tip(stem, width, offset, arms)
    if tip is None:
        return None
    end = np.array(tip.coords[0])
    reach = (end - origin) @ along
    if (
        not 0.65 * width <= reach <= 6 * width
        or abs((end - origin) @ right - offset) > width / 4
    ):
        return None

    return _fork_surface((origin, along, right), width, offset, arms, tip)


def _fork_surface(axes, width, offset, arms, tip):
    """Interpolate the divider and both outer edges in the same stem frame."""
    origin, along, right = axes
    end = np.array(tip.coords[0])
    reach = (end - origin) @ along
    # Match the incoming tangent and the surveyed branch tangents. Use
    # corresponding samples across the section for paint and wheel paths.
    t = np.linspace(0, 1, math.ceil(reach) + 1)[:, None]

    def curve(start, finish, direction):
        a = origin + start * right
        b = a + along * reach / 3
        c = finish - direction * reach / 8
        return (
            (1 - t) ** 3 * a
            + 3 * (1 - t) ** 2 * t * b
            + 3 * (1 - t) * t**2 * c
            + t**3 * finish
        )

    middle = curve(offset, end, along)
    fitted, outer = [], []
    for (line, size), side in zip(arms, (-1, 1)):
        station = line.project(tip)
        if not 0 < station < line.length or not math.isclose(
            line.distance(tip), size / 2, abs_tol=0.001
        ):
            return None
        centre = np.array(line.interpolate(station).coords[0])
        normal = (centre - end) / (size / 2)
        tangent = normal[::-1] * [side, -side]
        if tangent @ along < 0.8 or (centre - origin) @ right * side <= 0:
            return None
        edge = curve(side * width / 2, 2 * centre - end, tangent)
        gap = (edge - middle) @ right * side
        # The tangent control can pull the outer edge inwards. Preserve
        # the narrower of the two projected carriageway widths throughout.
        minimum = min(width / 2 - side * offset, size * (tangent @ along))
        if min(gap) < 0.9 * minimum:
            return None
        edge += np.maximum(0, minimum - gap)[:, None] * side * right
        outer.append(edge)
        axis = (middle + edge) / 2
        running = (axis + edge) / 2 if side * offset < 0 else axis
        fitted.append(ForkArm(sh.LineString(axis), sh.LineString(running), station))
    surface = sh.Polygon(np.vstack([outer[0], end, outer[1][::-1]]))
    if not surface.is_valid or not surface.buffer(0.001).covers(sh.LineString(middle)):
        return None
    return PassingFork(surface, sh.LineString(middle), tuple(fitted))


def fork_separators(roads):
    """Join existing solid axes to island tips on fitted split carriageways.

    Each record supplies a centreline, width, split_edges output and optional
    solid axis. Only the two immediate branch segments can establish the tip.
    """
    arms = defaultdict(list)
    anchors = defaultdict(list)
    for line, width, splits, solid in roads:
        if solid is not None:
            for k in (0, -1):
                anchors[line.coords[k]].append(solid.coords[k])
        for side, edge, flare in splits:
            # The apex of the fitted triangle is the common centreline node.
            node = flare.exterior.coords[0]
            if node == line.coords[0]:
                segment = sh.LineString(line.coords[:2])
                outside = edge.coords[0]
            else:
                segment = sh.LineString(line.coords[-2:])
                outside = edge.coords[-1]
            inner = sh.offset_curve(segment, -side * width / 2)
            arms[node].append((inner, outside, width))

    for node, pair in arms.items():
        if len(pair) != 2 or len(anchors[node]) != 1:
            continue
        anchor = anchors[node][0]
        # The directional allocation must agree with both branch widths.
        if any(
            abs(math.dist(anchor, outside) - width) > 0.001
            for _, outside, width in pair
        ):
            continue
        tip = pair[0][0] & pair[1][0]
        if isinstance(tip, sh.Point) and not tip.is_empty:
            yield sh.LineString([anchor, tip.coords[0]])


def deck_strokes(deck, axis, width):
    """Split an elevated paint axis at deck stations and interpolate surveyed heights."""
    if not 0 < width < deck.width or not 0 < axis.length < math.inf:
        raise ValueError("Invalid deck stroke")
    centre = sh.LineString(deck.points)
    if not centre.buffer((deck.width - width) / 2).covers(axis):
        raise ValueError("Stroke outside deck")
    samples = sh.points(deck.points)
    stations = sh.line_locate_point(centre, samples)
    cuts = sh.line_locate_point(axis, samples)
    vertices = sh.line_locate_point(axis, sh.points(axis.coords))
    distances = np.unique(np.r_[vertices, cuts])
    points = sh.line_interpolate_point(axis, distances)
    levels = np.interp(sh.line_locate_point(centre, points), stations, deck.heights)
    for k in range(len(points) - 1):
        if distances[k + 1] - distances[k] > 0.002:
            yield (
                *points[k].coords[0],
                levels[k],
                *points[k + 1].coords[0],
                levels[k + 1],
                width,
            )


def paired_strokes(axis, width, gap):
    """Offset two stroke centrelines by half the summed width and clear gap."""
    if not all(0 < value < math.inf for value in (width, gap, axis.length)):
        raise ValueError("Invalid paired stroke dimensions")
    return tuple(sh.offset_curve(axis, side * (width + gap) / 2) for side in (-1, 1))


def marker_row(axes, minimum, maximum):
    """Yield positions and unit tangents at uniform pitch across connected spans."""
    if not 0 < minimum <= maximum < math.inf:
        raise ValueError("Invalid marker pitch")
    for line in sh.get_parts(sh.line_merge(sh.MultiLineString(axes))):
        count = math.ceil(line.length / maximum)
        pitch = max(minimum, line.length / count)
        if (count - 1) * pitch >= line.length:
            count -= 1
        for i in range(count):
            station = line.length / 2 + (i - (count - 1) / 2) * pitch
            point, along, _ = frame(line, station)
            yield point, along


def edge_markers(line, offset, direction, pitch, bend_radius):
    """Yield travel-oriented nearside markers, halving pitch on tight bends."""
    if not all(0 < v < math.inf for v in (offset, pitch, bend_radius)):
        raise ValueError("Invalid edge marker dimensions")
    station = pitch / 2
    while station < line.length:
        point, along, left = frame(line, station, direction)
        yield point + left * offset, along
        a = max(0, station - pitch / 2)
        b = min(line.length, station + pitch / 2)
        turn = np.linalg.norm(frame(line, a)[1] - frame(line, b)[1])
        station += pitch / 2 if turn * bend_radius > b - a else pitch
