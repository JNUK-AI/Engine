# World physics phase 001

## Executive Summary

Orion now checks the dimensions of scalar calculations at compile time.
Each Play session takes a copy of the selected environmental conditions.
The shared catalogue keeps universal constants fixed.
Existing projects retain their file format and motion rules.

## Session behaviour

Both hosts use the same registry and simulation. A selection starts from the Earth defaults.
A rejected batch preserves the previous selection. A change during Play applies only to the next session.

```mermaid
flowchart LR
    Earth[Earth defaults] --> Draft[Local measurements]
    Draft --> Check{Valid batch?}
    Check -->|Yes| Registry[Next selection]
    Check -->|No| Reject[Report the error]
    Registry -->|Play| Copy[Session snapshot]
    Fixed[Shared constants] --> Tick[System and entity step]
    Copy --> Tick
    Tick -->|Pause and resume| Tick
    Tick -->|Stop| Release[Discard snapshot]
```

## Event time equation

A solver stores an integer tick index and a fraction. Position one advances the index and resets the fraction to zero.
The following expression gives time in seconds. A solver need not add the fraction to a large floating point index.

$$
t = (n + f) / 60, \qquad 0 \leq f < 1
$$

![An event one quarter of the way through a tick](figures/2026-12-26-world-physics-001.svg)

## Verification results

The [phase contract](../../plans/2026-12-26-world-physics/phases/phase-001.MD) covers `R319` to `R328`.
The [proof boundary](../../../verification/TCB.md#physical-quantities-and-session-profiles) distinguishes the mathematical claims from runtime evidence.

Before selection was connected, two tests observed Earth gravity instead of the requested acceleration.
Both passed after the session copied the validated selection.
The compiler rejected a separate attempt to add a length to a duration.
The legacy load test compared the project bytes before and after Play.

No user interface or new asset loader was added. Keyboard navigation and colour cues remain unchanged.
The host smoke tests exercise default Play. The registry tests exercise custom conditions.
This phase supplies physical inputs to future solvers. It does not change free fall or collision responses.

## Evidence and limits

All ten new suites passed. Faults in temporary copies caused the expected
compile failure for the signed axes and a test failure for each of the other nine requirements.
The API pages show one requirement reference for each planned symbol.
All 17 current controls for simulation, persistence and world systems passed.
The Release editor and player opened a temporary world with Mesa software rendering.
No hardware graphics test was performed.

The model check covered 327 requirements. Both state models and both bounded checks passed.
The test matrix passed all 11 categories without a waiver. It included three fuzz targets with sanitisers.

The core performance check completed 442 tests in 3.155 seconds with approximately 22 megabytes peak memory.
The limits are 15 seconds and approximately 524 megabytes. No deadline was missed in that check.
The simulation uses its existing thread. This change adds no worker.

For a separate Release comparison, one process ran the same 15 control cases 40 times.
The earlier executable took 0.35 seconds and used approximately 7.14 megabytes at peak.
Three consecutive runs of the new executable took 0.78 to 0.84 seconds and used approximately 11.0 to 11.4 megabytes.
All 600 invocations passed in each run.

The earlier executable predates two additional controls.
Other builds ran during measurement. The increase warrants a repeat on an idle machine
before attributing it to the profile copy or using it to predict frame times.
