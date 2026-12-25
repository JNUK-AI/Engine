"""Path grading, repair patches and road metric measurements on terrain grids."""


import math
from typing import NamedTuple
import numpy as np
import rasterio
from rasterio.windows import Window
import shapely as sh
from shapely.ops import substring
from orion_geography import (
    GridSampling,
    _grid_triangles,
    _road_summary,
    corners,
)


def _path_groups(rows, targets, limits):
    """Combine repeated triangle corners before projecting path gradients."""

    # Merge coincident corners before distributing corrections. The two
    # sides of a narrow path often fall in the very same triangle.
    groups = []
    for width in sorted({ix.shape[1] for ix, _, _ in rows}):
        parts = [r for r in rows if r[0].shape[1] == width]
        ix = np.vstack([r[0] for r in parts])
        weights = np.vstack([r[1] for r in parts])
        bounds = np.concatenate([np.full(len(i), targets[k]) for i, _, k in parts])
        checks = np.concatenate([np.full(len(i), limits[k]) for i, _, k in parts])
        for i in range(1, width):
            for j in range(i):
                same = ix[:, i] == ix[:, j]
                weights[same, j] += weights[same, i]
                weights[same, i] = 0
        groups.append((ix, weights, bounds, checks))

    return groups


def _neighbour_range(cm, ids):
    """Return per-vertex bounds in metres from the surrounding samples."""

    z, x = np.unravel_index(ids, cm.shape)
    neighbours = np.array(
        [
            cm[(z + j).clip(0, cm.shape[0] - 1), (x + i).clip(0, cm.shape[1] - 1)]
            for j in (-1, 0, 1)
            for i in (-1, 0, 1)
        ]
    )
    low = neighbours.min(axis=0) * 0.01
    high = neighbours.max(axis=0) * 0.01

    return low, high


def _path_kernels(fixed, ids, initial, groups):
    """Separate free vertex influence from rounded audit limits."""

    free = ~fixed.flat[ids]
    kernels = []
    guards = []
    for ix, w, bounds, checks in groups:
        index = np.searchsorted(ids, ix)
        ceiling = np.maximum(abs((initial[index] * w).sum(axis=1)), checks * 100)
        guards.append((index, w, ceiling))
        influence = w * free[index]
        mass = abs(influence).sum(axis=1)
        use = mass > 1e-8
        kernels.append((index[use], w[use], influence[use], mass[use], bounds[use]))

    return kernels, guards


def _relax_paths(values, kernels, low, high):
    """Spread excess slope over free neighbouring vertices."""

    for _ in range(160):
        total = np.zeros_like(values)
        count = np.zeros_like(values)
        for index, w, influence, mass, bounds in kernels:
            rise = (values[index] * w).sum(axis=1)
            excess = rise - np.clip(rise, -bounds, bounds)
            active = abs(excess) > 1e-6
            if not active.any():
                continue
            corners = index[active].ravel()
            weight = influence[active]
            change = weight * (excess[active] / mass[active])[:, None]
            total += np.bincount(corners, weights=change.ravel(), minlength=len(values))
            count += np.bincount(
                corners, weights=abs(weight).ravel(), minlength=len(values)
            )
        delta = 0.65 * total / np.maximum(count, 0.01)
        if abs(delta).max() < 0.0001:
            break
        values = np.clip(values - delta, low, high)

    return values


def _guard_paths(rounded, initial, guards):
    """Revert rounded regressions towards the original centimetre grid."""

    # Back off only the corners involved in a regression. Each iteration
    # removes at least a centimetre of displacement, including at joins.
    while True:
        revert = np.zeros(len(initial), dtype=bool)
        for index, w, ceiling in guards:
            worse = abs((rounded[index] * w).sum(axis=1)) > ceiling + 1e-7
            revert[index[worse][w[worse] != 0]] = True
        if not revert.any():
            break
        rounded[revert] = initial[revert] + np.trunc(
            (rounded[revert] - initial[revert]) * 0.75
        )


def grade_paths(cm, fixed, paths, sampling: GridSampling, *, targets=None):
    """Fit path grades on a signed centimetre grid, retaining fixed road corners.

    Use the audit's measured triangle weights to spread excess tilt and
    curvature among free samples. Keep each corner inside the neighbouring
    terrain range. Targets guide the fit, limits reject rounded regressions.
    Return the number of adjusted vertices. Conflicts remain for review.
    """
    limits, tyres = sampling.limits, sampling.tyres
    if (
        cm.dtype.kind != "i"
        or fixed.shape != cm.shape
        or fixed.dtype != bool
        or tyres is not None
    ):
        raise ValueError("Invalid path support grid")
    if targets is None:
        targets = limits
    if targets.keys() != limits.keys() or any(
        not 0 < targets[k] <= limits[k] for k in targets
    ):
        raise ValueError("Invalid path fitting targets")
    rows = []
    _grid_measurements(None, cm * 0.01, paths, sampling, rows)
    groups = _path_groups(rows, targets, limits)
    ids = np.unique(np.concatenate([ix.ravel() for ix, _, _, _ in groups]))
    initial = cm.flat[ids].astype(float)
    original = initial * 0.01
    # Do not create a new local summit or hollow at a path edge.
    low, high = _neighbour_range(cm, ids)
    values = original.copy()
    kernels, guards = _path_kernels(fixed, ids, initial, groups)
    values = _relax_paths(values, kernels, low, high)
    rounded = np.rint(values * 100)
    _guard_paths(rounded, initial, guards)
    info = np.iinfo(cm.dtype)
    if (rounded < info.min).any() or (rounded > info.max).any():
        raise ValueError("Path correction outside height range")
    cm.flat[ids] = rounded
    return int(np.count_nonzero(rounded != initial))


def _fit_grid_patch(matrix, initial, limits, budget):
    """Project a local set of linear measurements onto their permitted ranges.

    Matrix columns measure the effect of one centimetre of vertex movement.
    Check each rounded candidate against the original individual measurements.
    """
    bad = abs(initial) > limits + 1e-9
    ceiling = np.maximum(limits, abs(initial)) + 1e-9
    # Aim 4% inside the limit for variation between sampled stations,
    # plus half a centimetre per participating vertex for rounding.
    target = np.maximum(0, limits * 0.96 - 0.5 * abs(matrix).sum(axis=1))
    norm = (matrix**2).sum(axis=1)
    movement = np.zeros(matrix.shape[1])
    best = np.zeros_like(movement, dtype=int)
    score = (int(bad.sum()), 0)
    for _ in range(100):
        before = movement.copy()
        values = initial + matrix @ movement
        for i in np.flatnonzero((abs(values) > target + 1e-9) & (norm > 0)):
            value = initial[i] + matrix[i] @ movement
            excess = value - np.clip(value, -target[i], target[i])
            movement -= matrix[i] * (excess / norm[i])
            np.clip(movement, -budget, budget, out=movement)
        rounded = np.rint(movement).astype(int)
        measured = abs(initial + matrix @ rounded)
        rank = (int((measured > limits + 1e-9).sum()), int(rounded @ rounded))
        if rank < score and (measured <= ceiling).all():
            score, best = rank, rounded
            if not score[0]:
                break
        if abs(before - movement).max() < 1e-5:
            break
    return best


def _check_repair(cm, cells, fixed, budget_cm):
    """Reject invalid grid shapes and non-integral budgets."""

    if (
        cm.ndim != 2
        or cm.dtype.kind != "i"
        or fixed.shape != cm.shape
        or cells.shape != tuple(n - 1 for n in cm.shape)
        or fixed.dtype != bool
        or cells.dtype != bool
        or not isinstance(budget_cm, int)
        or budget_cm < 0
    ):
        raise ValueError("Invalid road repair grid or budget")


def _free_corners(cells, fixed, spacing, limits, constraints):
    """Append axial edge constraints and select free road corners."""
    cols = fixed.shape[1]
    z, x = np.nonzero(cells)
    base = z * cols + x
    free = np.zeros_like(fixed)
    for stride, indices in (
        (1, np.union1d(base, base + cols)),
        (cols, np.union1d(base, base + 1)),
    ):
        ids = np.column_stack((indices, indices + stride))
        free.flat[ids] = True
        weights = np.broadcast_to(np.array([-1.0, 1.0]) / spacing, ids.shape)
        constraints.append((ids, weights, limits["grade"]))
    free &= ~fixed

    return free


def _repair_candidates(free, constraints, heights):
    """Grow patches around failing vertices to include nearly active constraints."""

    candidates = np.zeros_like(free)
    for ids, weights, limit in constraints:
        values = (heights.flat[ids] * weights).sum(axis=1)
        bad = abs(values) > limit + 1e-9
        candidates.flat[ids[bad][weights[bad] != 0]] = True
    candidates &= free
    if not candidates.any():
        return candidates
    # Include two rings of shared support where adjacent measurements
    # already consume at least 85% of their allowance. This spreads a
    # correction across the shoulder without following an entire road.
    for _ in range(2):
        expanded = candidates.copy()
        for ids, weights, limit in constraints:
            active = (candidates.flat[ids] & (weights != 0)).any(axis=1)
            values = (heights.flat[ids] * weights).sum(axis=1)
            close = active & (abs(values) > 0.85 * limit)
            expanded.flat[ids[close][weights[close] != 0]] = True
        candidates = expanded & free

    return candidates


def _repair_rows(candidates, constraints, heights):
    """Collect the signed influence of each free vertex in centimetres."""

    rows = []
    for ids, weights, limit in constraints:
        active = (candidates.flat[ids] & (weights != 0)).any(axis=1)
        for i in np.flatnonzero(active):
            influence = {}
            for index, weight in zip(ids[i], weights[i]):
                if weight and candidates.flat[index]:
                    influence[index] = influence.get(index, 0.0) + weight * 0.01
            rows.append((influence, heights.flat[ids[i]] @ weights[i], limit))

    return rows


def _patch_changes(cm, candidates, rows, budget_cm):
    """Solve each connected patch independently before applying changes."""

    # Solve independent sites separately. A tyre or triangle spanning
    # multiple candidates joins them into the same local problem.
    pending = set(np.flatnonzero(candidates))
    changed = []
    while pending:
        patch = {min(pending)}
        pending -= patch
        related = []
        while True:
            linked = [entry for entry in rows if not patch.isdisjoint(entry[0])]
            if not linked:
                break
            rows = [entry for entry in rows if patch.isdisjoint(entry[0])]
            related.extend(linked)
            patch.update(key for row, _, _ in linked for key in row if key in pending)
            pending -= patch
        ids = sorted(patch)
        matrix = np.array([[row.get(key, 0.0) for key in ids] for row, _, _ in related])
        initial = np.array([v for _, v, _ in related])
        bounds = np.array([limit for _, _, limit in related])
        delta = _fit_grid_patch(matrix, initial, bounds, budget_cm)
        for index, amount in zip(ids, delta):
            if amount:
                prior = int(cm.flat[index])
                changed.append((index, prior, prior + int(amount)))

    return changed


def repair_grid_roads(cm, masks, roads, sampling: GridSampling, *, budget_cm):
    """Correct free road vertices in a signed centimetre grid after grading.

    Use the audit's exact triangle coefficients for all tyre, section and grade
    checks. Preserve protected samples. Return the changed XZ points and their
    before/after elevations in metres. Infeasible patches stay unchanged.
    """
    cells, fixed = masks
    spacing, origin, limits = sampling.spacing, sampling.origin, sampling.limits
    _check_repair(cm, cells, fixed, budget_cm)
    heights = cm * 0.01
    constraints = []
    _grid_measurements(None, heights, roads, sampling, constraints)
    constraints = [(ix, w, limits[name]) for ix, w, name in constraints]
    cols = cm.shape[1]
    free = _free_corners(cells, fixed, spacing, limits, constraints)
    # Start with free corners of failed measurements.
    candidates = _repair_candidates(free, constraints, heights)
    if not candidates.any():
        return []
    # Include all measurements that could change, even compliant ones.
    rows = _repair_rows(candidates, constraints, heights)
    changed = _patch_changes(cm, candidates, rows, budget_cm)
    info = np.iinfo(cm.dtype)
    if any(not info.min <= new <= info.max for _, _, new in changed):
        raise ValueError("Road repair outside height range")
    result = []
    for index, prior, new in changed:
        cm.flat[index] = new
        z, x = divmod(index, cols)
        result.append((np.array([x, z]) * spacing + origin, prior * 0.01, new * 0.01))
    return result


def _measurement_names(sampling, heights):
    """Validate dimensions and require exactly the applicable measurement limits."""
    spacing, _, step, span, limits, tyres = sampling
    names = ("grade", "crossfall", "grade_change")
    if tyres is not None:
        names += ("tyre_step",)
    if (
        set(limits) != set(names)
        or (tyres is not None and len(tyres) != 2)
        or any(
            not np.isfinite(x) or x <= 0
            for x in (
                spacing,
                step,
                span,
                *(tyres if tyres is not None else ()),
                *limits.values(),
            )
        )
    ):
        raise ValueError("Invalid grid audit profile")
    if heights.ndim != 2 or min(heights.shape) < 2:
        raise ValueError("Invalid grid audit terrain")

    return names


def _stations(line, width, step, span):
    """Construct centreline, lateral directions and adjoining sample locations."""

    if not (line.length > 0 and width > 0 and np.isfinite(line.length + width)):
        raise ValueError("Invalid road dimensions")

    def at(distance):
        return sh.get_coordinates(sh.line_interpolate_point(line, distance))

    # Include a midpoint even on short pieces. Follow the mapped bends
    # rather than extrapolating a tangent into a neighbouring bank.
    run = min(span, line.length / 2)
    stations = np.unique(
        np.r_[np.arange(0, line.length, step), line.length / 2, line.length]
    )
    centre = at(stations)
    before = np.maximum(0, stations - run)
    after = np.minimum(line.length, stations + run)
    axis = at(np.minimum(line.length, stations + step / 2)) - at(
        np.maximum(0, stations - step / 2)
    )
    length = np.linalg.norm(axis, axis=1)
    if (length == 0).any():
        raise ValueError("Undefined road direction")
    axis /= length[:, None]
    right = axis[:, ::-1] * [-1, 1]
    side = right * width * 0.4
    prev, following = at(before), at(after)

    return stations, centre, axis, right, side, prev, following, before, after


def _road_metrics(frame, width, measure):
    """Measure forward and backward grades, grade change and crossfall."""
    stations, centre, _, _, side, prev, following, before, after = frame
    ahead = np.divide(
        1.0, after - stations, out=np.zeros_like(after), where=after > stations
    )
    behind = np.divide(
        1.0, stations - before, out=np.zeros_like(before), where=stations > before
    )
    up = measure(
        "grade",
        np.stack((centre, following), axis=1),
        np.column_stack((-ahead, ahead)),
    )
    down = measure(
        "grade",
        np.stack((prev, centre), axis=1),
        np.column_stack((-behind, behind)),
    )
    coefficients = np.column_stack((behind, -behind - ahead, ahead))
    coefficients[[0, -1]] = 0
    change = measure(
        "grade_change", np.stack((prev, centre, following), axis=1), coefficients
    )
    crossfall = measure(
        "crossfall",
        np.stack((centre + side, centre - side), axis=1),
        np.array([1.0, -1.0]) / (0.8 * width),
    )
    measured = dict(
        grade=np.maximum(up, down),
        crossfall=crossfall,
        grade_change=change,
    )

    return measured


def _tyre_metrics(tyres, frame, measure):
    """Compare the tyre heights at each lateral vehicle pose."""
    _, centre, axis, right, side = frame[:5]
    half_base, half_track = tyres
    offsets = np.array(
        [[a, b] for a in (-half_base, half_base) for b in (-half_track, half_track)]
    )
    wheels = (
        axis[:, None, :] * offsets[None, :, 0, None]
        + right[:, None, :] * offsets[None, :, 1, None]
    )
    poses = centre[:, None, :] + side[:, None, :] * np.array([-1, 0, 1])[None, :, None]
    contacts = poses[:, :, None, :] + wheels[:, None, :, :]
    steps = measure(
        "tyre_step",
        np.stack(
            (contacts, np.broadcast_to(poses[:, :, None, :], contacts.shape)),
            axis=-2,
        ),
        [1.0, -1.0],
    )

    return poses, steps


def _report_breaches(audit, measurement, route, frame, contact):
    """Report the worst station in each contiguous group of violations."""
    name, values, limit = measurement
    number, width, tyres = route
    stations, centre, axis = frame[:3]
    poses, steps = contact
    bad = np.flatnonzero(values > limit + 1e-9)
    if not len(bad):
        return
    for group in np.split(bad, np.flatnonzero(np.diff(bad) > 1) + 1):
        peak = group[np.argmax(values[group])]
        point = centre[peak]
        if name == "tyre_step":
            point = poses[peak, steps[peak].max(axis=1).argmax()]
        audit.record(
            "review",
            ("path." if tyres is None else "road.") + name,
            point,
            "Inspect the supporting terrain triangles.",
            source=(f"Path {number}" if tyres is None else f"Ground road {number}"),
            width_m=float(width),
            after=float(values[peak]),
            threshold=limit,
            stations=len(group),
            distance_m=float(stations[peak]),
            bearing_deg=float(
                np.degrees(np.arctan2(axis[peak, 0], -axis[peak, 1])) % 360
            ),
        )


def _grid_measurements(audit, heights, roads, sampling, constraints=None):
    """Share the exact linear measurements between inspection and correction."""
    names = _measurement_names(sampling, heights)
    spacing, origin, step, span, limits, tyres = sampling

    def measure(name, points, coefficients):
        corners, weights = _grid_triangles((points - origin) / spacing, heights.shape)
        weights = weights * np.asarray(coefficients)[..., None]
        levels = (heights.flat[corners] * weights).sum(axis=(-2, -1))
        if not np.isfinite(levels).all():
            raise ValueError("Missing road height")
        if constraints is not None:
            constraints.append(
                (
                    corners.reshape(levels.size, -1),
                    weights.reshape(levels.size, -1),
                    name,
                )
            )
        return abs(levels)

    samples = {name: [] for name in names}
    for number, (line, width) in enumerate(roads, 1):
        frame = _stations(line, width, step, span)
        measured = _road_metrics(frame, width, measure)
        poses = steps = None
        if tyres is not None:
            poses, steps = _tyre_metrics(tyres, frame, measure)
            measured["tyre_step"] = steps.max(axis=(1, 2))
        for name, values in measured.items():
            # Endpoints have only a one-sided grade, so they cannot
            # contribute a change-of-grade measurement.
            samples[name].append(values[1:-1] if name == "grade_change" else values)
            if audit is None:
                continue
            _report_breaches(
                audit,
                (name, values, limits[name]),
                (number, width, tyres),
                frame,
                (poses, steps),
            )
    if not samples["grade"]:
        raise ValueError("No ground routes to audit")
    if audit is None:
        return
    for name, arrays in samples.items():
        values = np.concatenate(arrays)
        audit.metrics[name] = _road_summary(values, limits[name])
