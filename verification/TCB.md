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
