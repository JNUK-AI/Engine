# Verification boundary

## What the matrix establishes

Each requirement has one machine-checked property in its SysML `proofScope`.
The [Z3 modules](smt/) encode those properties manually. A verified row applies to that scope.
The solver checks the model under the listed `domain` assumptions. It does not derive
the equations from the implementation or verify every clause of the natural-language requirement.
Unless explicit, integers have no overflow and real arithmetic has no floating-point error.
Check the source and the runtime suite when modifying a rule or its assumptions.

R01 assumes decreasing ranks on existing parent paths. R04 treats time as exact real seconds.
R08 covers distinct depths and abstract visibility. R19 models documentation sets with 32 bits.
R40 checks continuity at eight symbolic sample stations. R65 assumes a valid interior span sample.
Other geometry proofs use local intervals, sections or samples. They do not certify a complete survey.
Runtime tests check actual parsing, mesh construction, callbacks, host behaviour and rendering.

## Additional transition checks

R02 checks depth limits and redo invalidation after a changed commit.
ESBMC calls the production eviction predicate. Z3 and TLC check abstract history counters.
Gesture grouping, snapshot contents, saved state and container operations depend on runtime tests.

## File audit

The file audit covers engine, hosts, extensions, examples and tools.
Tests and the separate Courageous demonstration remain outside engine implementation scope.

- TCB_FILE: `tools/SdlControl.cpp` is an independent SDL driver diagnostic.

## Utility simulation and inspection

Vanguard compares the nine `UtilityBlockCodes` ordinals in the model with `UtilityBlock` in [Hydraulics.h](../include/orion/Hydraulics.h). This checks the numeric mapping. Behavioural tests check which condition is reported during a step.

R68 and R69 model explicit identities and unresolved ports. R70 checks the sign of endpoint rise. R71 checks cancellation of a single internal transfer with external input, delivery, leakage and discharge using bounded integer volumes. Runtime tests cover integer limits, staged rejection, topology and geometric measurement. R87 checks restoration of initial stock. Tests use two R04 sessions with equal inputs, without a graphical host or real utility data.

R72–R77 use exact scalar heads, rates and per-step volumes. R72 checks threshold equality, R73 doubling positive resistance at fixed head and effective rating, R74 the nonpositive gradient gate, R75 a single fill, R76 pump bounds and R77 rejection of invalid openings. These checks assume valid input profiles. The runtime tests cover signed transfers, grant ordering, finite precision and session isolation. They do not establish a steady-state solution or physical accuracy.

R78 assumes remaining feed, product space and an integral per-step limit. R79 checks one source, conversion and receiving class. R80 checks two ordered inlets sharing one half-metre square and a common receiving budget with exact depth and integral grants. The runtime guard limits snapshot rounding to half a microlitre per changed cell. R81 checks a full-receiver predicate and two sequential outlet capacities. Tests cover the actual scheduling order, reverse transfers, snapshot isolation and moving grid. The proofs do not establish aggregate floating-point accuracy over time, source data quality, chemistry or the suitability of any project profile.

R82 checks one capped debit and repair with no subsequent input using unbounded integers. R83 checks a single rated device with manual and current supply permissions after missed ticks. R84 checks a direct route and a two-edge bypass with one source. These proofs assume the supplied control values. Runtime tests cover cumulative counter overflow, rollback, shared port budgets, power restoration and directed traversal. The proofs do not establish arbitrary graph traversal or electrical network behaviour.

R85 compares two exact centreline elevations at a common surface. It assumes positive depths and leaves floating-point projection, picking, collision independence and renderer state to the graphics tests. R86 checks that a read without a commit preserves the step counter. It assumes an integer step and does not prove C++ ownership, units or the classification of constraints. Runtime tests exercise retained snapshots, invalid reads, rejected controls, pressure, discharge, loss and Play restart.
