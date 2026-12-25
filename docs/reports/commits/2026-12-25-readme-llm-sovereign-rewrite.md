# Engineering Report: README Rewrite for LLM-First Sovereign Engine

## Executive Summary

This commit rewrites `README.md` to explain Orion's motivation as a sovereign C++23 graphics and simulation engine for VictoriOS. It grounds physics, objects and rules in public datasets, records, specifications and standards. It reframes Orion as an LLM-first engine driven through MCP rather than manual desktop editing. It also adds a capabilities table naming pure pursuit steering, vision-based perception and Dijkstra pathfinding.

## Documentation Structure and Flow

The updated `README.md` preserves every external anchor referenced by repository documentation while guiding readers straight to motivation, capabilities and MCP usage.

```mermaid
flowchart TD
    A["Orion README.md"] --> B["Motivation: VictoriOS + Public Standards"]
    A --> C["Capabilities Table (8 Areas)"]
    A --> D["Quick Start: orion-codex + MCP"]
    C --> E["LLM Authoring & MCP Tools"]
    C --> F["Dijkstra Pathfinding & Pure Pursuit"]
    C --> G["Rendering, Geography, Water & Vanguard"]
    D --> H["Standalone Player (.world)"]
```

The manual graphical interface remains documented as an optional inspection reference via `docs/Editor.md`.

## Mathematical and Formal Summary

The documentation diff adds 41 lines and removes 16 lines, yielding a net change:

$$
\Delta L = 41 - 16 = +25
$$

All 65 relative links and section anchors resolve cleanly with zero broken targets:

$$
|B_{\text{links}}| = 0, \qquad |C_{\text{caps}}| = 8, \qquad |S_{\text{sections}}| = 10
$$

The `DAG` acronym expands on first use as `directed acyclic graph (DAG)` to satisfy `ASD-STE100` checks across all 499 scanned files.

## Quantitative Findings and Visualisations

The figure below summarises the staged line changes and final structural counts for `README.md`.

![README.md Rewrite Diff and Structure Metrics Chart](figures/2026-12-25-readme-structure.svg)

| Metric | Value | Gate | Status |
| --- | --- | --- | --- |
| Insertions / Deletions | `+41` / `-16` | `git diff --cached --numstat` | Verified |
| Final line count | `119` lines | `README.md` | Verified |
| Capability areas | `8` rows | Matches repository headers | Verified |
| Broken links or anchors | `0` | Automated anchor check | PASS |
| Cross-repo anchors kept | `3` of `3` | `#quick-start`, `#optional-utility-networks`, `#dependencies` | PASS |

## Verification and Evidence

The checks below ran on the staged `README.md` update:

- `python3 tools/vanguard/vanguard.py ste100 . build/dev`: passed (499 files, 11,680 sentences checked).
- Python relative link and `#anchor` check: passed (`0` broken links or anchors).
- Verified pure pursuit (`FourWheelCar::pursue` in `src/orion/VehicleDynamics.cpp`) and Dijkstra routing (`LaneNetwork::search`, `CorridorNetwork::route`) directly against source files.
- No C++ or Python implementation files changed in this commit.
