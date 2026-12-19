"""Project-supplied road cross sections and metre-scale geometry checks."""

from dataclasses import dataclass, replace
import numpy as np
import shapely as sh
from engine_geography import corners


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


def road_surface(line, width, ends):
    """Stop asphalt at crossing decks without clipping ordinary junctions."""
    joined = [line.coords[i] in ends for i in (0, -1)]
    if not any(joined):
        return line.buffer(width / 2)
    surface = line.buffer(width / 2, cap_style="flat")
    for index, connected in zip((0, -1), joined):
        if not connected:
            surface |= sh.Point(line.coords[index]).buffer(width / 2)
    return surface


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


def shared_profile(profile, tags, points, ends, single_width, walkway):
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
        width = single_width + sides * walkway
    else:
        width = max(single_width, profile.lanes * profile.lane_width)
    return replace(profile, lane_width=width, lanes=1, retain_camber=True)


def resolve_section(profile, tags, source, audit=None, point=None):
    """Prefer measured dimensions over lane counts and project defaults."""
    errors = []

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

    def metres(value):
        try:
            width = float(str(value).strip().removesuffix("m"))
            if 0 < width < 100:
                return width
        except ValueError:
            pass
        errors.append("width")
        return None

    lanes = count("lanes")
    forward, backward = count("lanes:forward"), count("lanes:backward")
    if forward and backward:
        total = forward + backward + (count("lanes:both_ways") or 0)
        if total > 16 or (lanes and lanes != total):
            errors.append("directional counts")
        else:
            lanes = total
    widths = ()
    if "width:lanes" in tags:
        widths = tuple(metres(w) for w in tags["width:lanes"].split("|"))
        if None in widths or len(widths) > 16 or (lanes and lanes != len(widths)):
            widths = ()
            errors.append("width:lanes")
    width = metres(tags["width"]) if "width" in tags else None
    if widths and width and abs(sum(widths) - width) > 0.01:
        errors.append("conflicting widths")
        widths = ()
    if not widths:
        lanes = lanes or profile.lanes
        widths = (width / lanes if width else profile.lane_width,) * lanes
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


def validate_sections(audit, ground, ways, sections, mask):
    """Measure final rounded terrain along and across each clipped road."""

    def height(points):
        x, z = points.T
        i, j = np.floor(points).astype(int).T
        u, v = x - i, z - j
        a, b, c, d = corners(ground, i, j)
        return a + (b - a) * u + (d - a) * v + (a + c - b - d) * np.minimum(u, v)

    def inside(points):
        x, z = np.floor(points).astype(int).T
        return (
            (x >= 0)
            & (z >= 0)
            & (x < mask.shape[1])
            & (z < mask.shape[0])
            & mask[z.clip(0, mask.shape[0] - 1), x.clip(0, mask.shape[1] - 1)]
        )

    bounds = sh.box(0, 0, *ground.shape[::-1])
    checked = 0
    for (way, width), section in zip(ways, sections):
        policy = section.profile
        for line in sh.get_parts(way & bounds):
            if line.length < 6:
                continue
            stations = np.linspace(0, line.length, int(line.length / 3) + 1)
            step = stations[1]
            points = sh.get_coordinates(sh.line_interpolate_point(line, stations))
            valid = inside(points)
            heights = height(points)
            along = valid[2:] & valid[1:-1] & valid[:-2]
            grade = abs(heights[2:] - heights[:-2]) / (2 * step)
            curve = abs(np.diff(heights, 2)) / step**2
            centre = points[1:-1]
            tangent = points[2:] - points[:-2]
            lengths = np.linalg.norm(tangent, axis=1)
            normal = tangent[:, ::-1] * [-1, 1] / np.maximum(lengths[:, None], 0.001)
            reach = 0.4 * width
            cross = np.zeros(len(centre))
            for side in (-1, 1):
                edge = centre + side * reach * normal
                ok = inside(edge) & valid[1:-1] & (lengths > step)
                cross = np.maximum(
                    cross, np.where(ok, abs(height(edge) - heights[1:-1]) / reach, 0)
                )
            checked += int(along.sum())
            for issue, values, limit in (
                ("grade", np.where(along, grade, 0), policy.grade),
                ("curvature", np.where(along, curve, 0), policy.curvature),
                ("crossfall", cross, policy.crossfall),
            ):
                k = int(np.argmax(values))
                if values[k] > limit + 1e-6:
                    audit.record(
                        "review",
                        "road." + issue,
                        centre[k],
                        "Compare the measured "
                        + issue
                        + " with the survey and junction geometry.",
                        source=section.source,
                        after=round(float(values[k]), 5),
                        threshold=limit,
                        width_m=width,
                        lanes=len(section.widths),
                    )
    audit.metrics.update(profiled_roads=len(sections), profile_stations=checked)
