# Verification record

## Vanguard verification

The [manifest](../vanguard.toml) covers `R01`–`R16` and `R18`–`R318`. `R17` is retired. After [tool setup](../CONTRIBUTING.md#formal-verification), run `cmake --build --preset dev --target verify_all` to check compiled suite links and formal evidence. Run `ctest --preset headless` for runtime behaviour.

For [one-second water publication](../ARCHITECTURE.md#one-second-water-publication), all 429 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. All five design and formal checks passed for 317 active requirements. The synthetic comparisons cover two consecutive seconds and a return to individual ticks. Use a project workload to measure timing.

For [background water intervals](../ARCHITECTURE.md#continuous-publication), all 425 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. `R04` checks the manual step flag in both system and entity callbacks. `R153` checks early exhaustion at unchanged heads, preserved stock and a converging retry. `R292` checks deferred publication, paused and overlapping calls, explicit waits, retry after a worker error, frame retirement and restart with work pending. The project dependency check resolved all 508 generation links in Resolution. These tests do not establish a real-time simulation rate or freedom from data races.

The [Phase 24 regional transfer extension](../ARCHITECTURE.md#regional-wastewater-transfers) adds twelve obligations. All 422 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The `R299` regression rejected a regional opening measured with direct-only graph counts and accepted its full dimensions. All five design and formal checks passed with 313 obligations and 939 independent solver queries. The [transfer tests](../tests/TransferTests.cpp) exercise two-stage pumping, full receivers, deadline overflow, outlet recovery, external observations and failed publication. The simulated delay and control budgets are project assumptions.

At [Phase 26](../ARCHITECTURE.md#regional-commissioning), all 409 development Core tests and five design and formal checks passed. Independent replay confirmed all 903 queries for 301 obligations. A fresh AddressSanitizer and UndefinedBehaviorSanitizer build passed all 409 Core tests with leak detection disabled. An earlier incremental build reported a stack lifetime error in `LaneFollowing.SharedLane` that did not reproduce in the fresh build. The [commissioning tests](../tests/CommissioningTests.cpp) cover synthetic interventions, independent validation, reduced dispatch, fresh candidate and stress processes, and review precedence. Full town endurance, measured regional performance and real calibration remain project work.

At [Phase 25](../ARCHITECTURE.md#continuous-publication), all 397 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The [continuous publication tests](../tests/ContinuityTests.cpp) exercise local source verification, transitive permissions, joined dispatch, final receipt failure and retry, field inspection and independent sessions. All five design and formal checks passed. Independent Z3 replay confirmed 873 queries across 291 active requirements. The fixture uses synthetic inputs and does not establish regional performance.

At [Phase 24](../ARCHITECTURE.md#treatment-and-outlet-sizing), all 387 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The [treatment tests](../tests/TreatmentTests.cpp) cover evidence, outages, capacity limits, shared quotas, collection receipts and rollback. All five design and formal checks passed. Independent Z3 replay confirmed 843 queries across 281 active requirements.

At [Phase 23](../ARCHITECTURE.md#surface-integration), all 374 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The [surface tests](../tests/SurfaceTests.cpp) cover clipped overlaps, missing neighbours, shared intake, backpressure and split rainfall across midnight. All five design and formal checks passed. Independent Z3 replay confirmed 813 queries across 271 active requirements.

At [Phase 22](../ARCHITECTURE.md#foul-network-completion), all 362 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The [foul tests](../tests/FoulTests.cpp) use synthetic routes, shared intake and bounded inventory. All five design and formal checks passed and independent Z3 replay confirmed 783 queries across 261 active requirements.

At [Phase 21](../ARCHITECTURE.md#potable-network-balancing), `verify_all` covered 251 active requirements. All five design and formal checks passed and independent Z3 replay confirmed 753 queries. All 350 Core tests passed in development and with AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The [potable tests](../tests/PotableTests.cpp) use synthetic districts, including a failed solve followed by recovery.

At [Phase 20](../ARCHITECTURE.md#demand-completion), `verify_all` covered 241 active requirements. Independent Z3 replay confirmed 723 queries. All five design and formal checks passed. All 339 Core tests passed in development and with AddressSanitizer and UndefinedBehaviorSanitizer, with leak detection disabled. The [demand tests](../tests/DemandTests.cpp) use synthetic records and full 5,184,000-tick daily cycles for three bands. They do not establish project demand or town coverage.

At Phase 19, `verify_all` covered 231 active requirements and independent Z3 replay confirmed 693 queries. All 329 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The Mesa software run with `ctest --preset headless -LE demo -j2` passed all 433 selected tests. No physical GPU was tested.

The eleven [regional acceptance tests](../tests/AcceptanceTests.cpp) cover `R223`–`R232`. They include a four-tick two-period hydraulic replay with a separate rain account. They also check fresh child measurements and a missing loading time that previously counted as zero. Resolution’s `verification/check_water_proposals.py` at `a05442a` confirmed 310 generation dependencies and 51 earlier water links. `W90`–`W94` remain planned. The synthetic tests provide no timings or acceptance decision for a commissioned Chepstow network.

At Phase 18, `verify_all` covered 221 active requirements. Independent Z3 replay checked 663 queries. All 318 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The eleven [publication tests](../tests/OperatingBundleTests.cpp) cover `R213`–`R222`. The auxiliary equipment regression reproduced acceptance of a reserved inlet identity and a missing flood cell before both checks were added.

The headless run with `ctest --preset headless -LE demo -j2` passed all 422 selected tests using software rendering. No hardware GPU was tested.

Resolution’s `verification/check_water_proposals.py` at `eb5e7e1` confirmed 305 generation links and 51 earlier water links. `W85`–`W89` reference `R213`–`R222`. Project-specific decoding and host integration remain planned.

At Phase 17, `verify_all` covered 211 requirements. Independent Z3 replay confirmed all 633 queries. All 307 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The twelve [works tests](../tests/WorksTests.cpp) exercise `R203`–`R212` and the disconnected accounting in `R145` and `R147`. Before enforcement, the denial test released five microlitres without policy permission. The same request now releases zero with a works policy and no authorised outlets.

All 411 cases selected by `ctest --preset headless -LE demo -j2` passed with Mesa software rendering, including the five design and formal checks. No physical GPU was tested. Both [README examples](../README.md) compiled together. For a delivery of five microlitres, the connected case consumed one and admitted four to the receiving store on the next tick. The disconnected case consumed one, recorded four as disconnected and left the queue empty.

Resolution’s `verification/check_water_proposals.py` at `866cd14` confirmed 300 generation dependencies and 51 earlier water dependencies. Its `W80`–`W84` reference Orion `R203`–`R212`. The Chepstow implementation of those five requirements remains planned.

At Phase 16, the audit covered 201 active requirements and independent Z3 replay confirmed 603 queries. All 295 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The twelve [storm tests](../tests/StormTests.cpp) exercise `R193`–`R202`. Both parts of the [README trial](../README.md) compiled together. One litre remained mobile after unloading the patch, restoring it and supplying a dry tick.

A separate synthetic trial applied one millimetre of rain to 49,912 disjoint quarter-square-metre patches and accounted for all 12,478 litres. This check covers units and conservation only. It uses no surveyed geometry.

The Mesa software run with `ctest --preset headless -LE demo -j2` passed 398 of 399 cases on the first attempt. The sole failure was an ESBMC executable checksum mismatch during `sysml_verify`. A fresh read matched the pinned digest. With the lock unchanged, `verify_all` and a full rerun of all 399 non-demo tests passed, including all five design and formal checks. No physical GPU was tested.

Resolution’s `verification/check_water_proposals.py` at `bf9572f` confirmed 295 generation links and 51 earlier water links. Its planned `W75`–`W79` reference Orion `R193`–`R202`. The dependency check establishes model alignment only. The regional adapter remains planned.

At Phase 15, all 191 active requirements passed the scoped audit. A second Z3 run confirmed all 573 exported queries. All 387 tests selected by `ctest --preset headless -LE demo -j2` passed with Mesa software rendering, including all five design and formal checks. All 283 Core tests passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The eleven [collection tests](../tests/CollectionTests.cpp) cover `R183`–`R192`.

An initial regression demonstrated that a second route bypassed the pump controls. It now rejects that path and accepts a connection downstream of the lift.

The [README gravity trial](../README.md) compiled against the development Core library. Assertions checked a terminal receipt of 40 µL and 10 µL of unused reach capacity. They also verified 30 µL carried into the next tick. Resolution’s `verification/check_water_proposals.py` at `ef571bb` checked 290 generation dependencies and 51 water dependencies. This checks contract alignment. Resolution’s Phase 15 integration remains planned.

At Phase 14, all 181 active requirements passed the scoped audit. Independent Z3 replay confirmed all 543 exported queries. All 376 tests selected by `ctest --preset headless -LE demo -j2` passed with Mesa software rendering and geographic dependencies on `PYTHONPATH`, including all five design and formal checks. This run excluded demonstrations and used no physical GPU.

The Phase 14 README example compiled and reproduced the one-pass and repeated capacities of 10 and 13 microlitres. The dependency check against Resolution `f8adfa1` confirmed 285 generation links and 51 earlier water links.

[DistributionTests.cpp](../tests/DistributionTests.cpp) covers `R173`–`R182` with eleven tests. All 272 Core cases passed in development and under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. Reserve sizing was compared with replay for all 729 two-slot profiles using integer amounts from zero through two.

At Phase 13 all 171 scoped properties passed, including `R163`–`R172`. A second Z3 run parsed and confirmed all 513 exported queries. All five design and formal CTest checks passed. `R02` also passed TLC and ESBMC checks for bounded history. The [verification boundary](../verification/TCB.md) describes the limits of these results.

The Phase 13 headless run passed 459 of 461 tests with Mesa software rendering, including all 261 Core cases. No physical GPU was tested. During Courageous setup, `DeckWalk.PortholeWallsStillStopTheWalker` and `DeckWalk.CompanionwayFootfalls` each reported a Swordfish vertex with green 1.0625 outside the allowed range. Each passed three consecutive serial reruns. The intermittent paint failure remains unresolved.

The Phase 12 headless run passed 448 of 451 tests with Mesa software rendering and the geographic dependencies on `PYTHONPATH`. All 251 core tests passed. No physical GPU was tested. The formal audit failed during that run because a documentation edit omitted an SDL diagnostic entry. After restoring it, all five design and formal checks passed.

The Courageous demo failed during setup for `DeckWalk.IslandPaintHasOneSurfaceAtEachEnd` and `DeckWalk.UptakeStopsWalkerButLeavesLobbyOpen`. The Sphere and Swordfish meshes each reported a green component of 1.0625 outside the allowed range. Both tests passed three consecutive isolated reruns each. The intermittent vertex paint failure remains unresolved.

## Utility networks and inspection

The [proposal checker](../verification/check_utility_proposals.py) confirmed promotion of 116 utility proposals into 231 active requirements through [Phase 26](../ARCHITECTURE.md#regional-commissioning) with no outstanding engine proposals. Project-specific network acceptance remains a separate check.

[AssemblyTests.cpp](../tests/AssemblyTests.cpp) covers `R163`–`R172`. All 261 Core tests passed under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. The [README](../README.md) assembly example compiled and ran with the two-study fixture, producing three bindings and three service decisions. The dependency check against Resolution `a70c1e1` validated 280 generation links and 51 earlier water links on retry after a Python bytecode import error.

[ValidationTests.cpp](../tests/ValidationTests.cpp) covers `R151`–`R162`. All 13 cases passed in development and under the sanitiser preset. They include a branched network at a pressure cutoff, rollback on failed balancing, incomplete scenario evidence, workload limits and stale inspection readings. The [README](../README.md) balancing example compiled and ran against a two-port fixture.

[OperationTests.cpp](../tests/OperationTests.cpp) covers `R139`–`R150`. All 12 cases passed in development and under the sanitiser preset. The storm case uses two shortened reporting periods to check every stock total and rollover. The registry case covers pause, manual stepping and restart.

A separate release run extended the storm fixture to 10,368,000 ticks. It used the default 5,184,000-tick reporting day, raised the three tank capacities to one billion microlitres each and retained the four-slot pump cycle. Each tick matched the independent stock calculation. Whole rainfall totalled 414,720,000 microlitres across two days. This synthetic case checks conservation and rollover at a small network size.

[DrainageTests.cpp](../tests/DrainageTests.cpp) covers `R129`–`R138`. All 13 cases passed in development and under the sanitiser preset. Cases include equal-height catchments, fractional pulses, competing capture, typed surcharge, failed transactions, streaming and boundary exports.

[SewerTests.cpp](../tests/SewerTests.cpp) covers `R119`–`R128`. All 15 cases passed in development and under the sanitiser preset. They cover constrained inverts, collector merges and bottlenecks, pump hysteresis, power loss, rejected steps, fluid conversions and wall clearance at skew, parallel and bent spans. A large elevation initially rounded a required 2.5 metre drop to 2 metres. The fit now lowers the admissible bound to a representable level or reports a conflict when an observation prevents the drop. These synthetic controls do not establish local sewer geometry or validate a particular town’s operating parameters.

[SupplyTests.cpp](../tests/SupplyTests.cpp) covers `R107`–`R118`. All 16 cases passed in development and under the sanitiser preset. They include rejected boundary offers beside an overflow, district selection under valve changes and 729 storage schedules checked against enumeration. They also test fixed and exhausted bores and powered equipment cuts.

An extreme head difference initially produced a gain whose rounded sum missed the minimum. The selector checks pressure at every branch. When no representable gain fits, it reports an unresolved design.

[RoutingTests.cpp](../tests/RoutingTests.cpp) covers `R97`–`R106`. All 15 cases passed in development and under the sanitiser preset. The tests include prefix budgets, pause, reset and all 32 exclusion combinations on a five-edge graph. They also check grade limits, canonical route ties, capacity fallback and unmatched reasons. A separate synthetic check created 6,048 playback states sharing a single daily curve. Advancing one state through 5,184,000 ticks emitted its exact 100,006,050 microlitre budget with no remaining carry.

The other states stayed at slot zero. This did not simulate a town or measure throughput for all sites.

[GenerationTests.cpp](../tests/GenerationTests.cpp) covers `R88`–`R96`. All 12 generation cases passed in the development build and under the sanitiser preset. They exercise per-field support, conflicts, ancestry, canonical ordering, stable IDs, manifest checks, graph validation and atomic replacement. These tests use synthetic inputs and temporary files.

`R68`–`R87` have 20 compiled suites. The 37 Core cases cover [graph validation and balance](../tests/UtilityTests.cpp), [hydraulic controls](../tests/HydraulicTests.cpp), [processing and drainage](../tests/ProcessTests.cpp) and [failures and diagnostics](../tests/IncidentTests.cpp). The `R87` comparison uses two simulation sessions with the same registry. It does not test an operational survey network in a graphical host.

The two [`R85` graphics cases](../tests/GraphicsTests.cpp) passed on Mesa llvmpipe with OpenGL 4.6 and the 3.3 fallback. Clearing depth for inspection initially lost scene picks outside the pipes under multisampling. Separate depth ranges restored those picks while retaining nearer-pipe selection at crossings. All 47 graphics tests passed after the fix.

Separate sanitiser runs passed for the 37 Core cases with ASan, UBSan and LeakSanitizer and for both `R85` cases with leak detection disabled. LeakSanitizer required a Core rerun outside the process tracer.

## Registered detail maps and Courageous finishes

The original [surface sampling test](../projects/Courageous/ShadowBenchmark.cpp) failed on the flight deck, island wall and mess table. The [`R03` checks](../tests/CoreTests.cpp) now cover invalid maps, coordinates, layer assignments and changing geometry. The [`R08` tests](../tests/GraphicsTests.cpp) check colour, relief, highlight response, filtering, movement and picking. The [visual comparison](../build/finishes/compare.html) uses 14 matching 1440 × 810 views of the original and updated builds at 4× MSAA. Repeating the Swordfish view after the other cameras produced identical PNGs within each build.

All 99 tests passed in [headless dev](../build/finishes/headless.xml), [Courageous release](../build/finishes/ship.xml) and [Clang ASan, LSan and UBSan](../build/finishes/sanitizers.xml) runs. A pipe test initially assumed a particular vertex order. It now checks the span across all three corners. LeakSanitizer stopped during discovery under the process tracer and passed outside it with the Gallium preload. The [OpenGL 3.3 fallback](../build/finishes/gl33.xml) passed all 15 raster cases and the carrier surface test with GLSL 330 and `GL_ARB_gpu_shader5` disabled.

The [player smoke run](../build/finishes/player.log) and [source, formatting and API checks](../build/finishes/quality.log) passed after completing the new field documentation. All graphics used Mesa llvmpipe 26.2.8. No physical GPU was available.

## Flight deck lighting under MSAA

On Mesa llvmpipe 26.2.8, the 4× slowdown came from shading the scene. At 4× the geometry pass reported 2.28 million fragment shader invocations, fewer than the 2.41 million at 8×. Replacing lighting with flat colour restored the expected order ([148 ms at 4×](../build/flight/simple-4.log) and [161 ms at 8×](../build/flight/simple-8.log)). A [control shader](../build/flight/impossible-4.log) read the incoming sample mask but never skipped lighting. Its median frame took 752 ms at 4×.

[Skipping empty masks](../build/flight/mask-4.log) reduced that to 331 ms with the same invocation and passing sample counts. These probes isolate wasted work on uncovered pixels. They do not establish why this driver penalizes 4× more heavily.

The [`R08` release probe](../build/flight/check.cpp) used the Courageous starting camera at 1440 × 900 with all eight lamps. Each setting had one warm-up and nine timed frames synchronised with `glFinish`, excluding readback and presentation. The [first baseline](../build/flight/before.log) used `d92219b`, followed by the [optimised renderer](../build/flight/after.log). A second run reversed both the sample order and the build order ([optimised](../build/flight/new.log), [baseline](../build/flight/old.log)). These are combined medians over 18 frames per setting on the software renderer. No physical GPU was available.

| MSAA | Before | After | Frame time reduction |
|---|---:|---:|---:|
| 2× | 735.7 ms | 329.9 ms | 55.2% |
| 4× default | 748.4 ms | 357.1 ms | 52.3% |
| 8× | 423.6 ms | 370.5 ms | 12.5% |

At each setting the probe captured the starting view and two further views. Each step shifted the eye by 15 cm and the target by 18 cm along X. Every [RGBA and 32-bit entity ID buffer](../build/flight/results.log) matched byte for byte across builds and repetitions. The [edge regression](../tests/GraphicsTests.cpp) also checks that lighting preserves the first partially covered hit and the exposed background. Only the local diagnostic asserts timing order.

All 94 tests passed in [headless dev](../build/flight/headless.log), [Courageous release](../build/flight/courageous.log) and [Clang ASan, LSan and UBSan](../build/flight/sanitize.xml) runs. All 13 raster tests passed with Mesa restricted to [OpenGL 3.3 and GLSL 330](../build/flight/gl33.log) and again with [`GL_ARB_gpu_shader5` disabled](../build/flight/fallback.log). Source checks, formatting and Doxygen passed.

## Multisample anti-aliasing

The [`R08` edge test](../tests/GraphicsTests.cpp) initially [missed a partially covered foreground](../build/msaa/red.xml) and returned the background object's ID. A [second failure](../build/msaa/opacity-red.xml) exposed an opacity gradient that reached zero at the pixel centre. Centroid interpolation now keeps the sample inside the covered triangle. Tests move an edge across one pixel, switch settings without a resize, resize the target, reverse the drawing order and reject invalid sample counts. They check fractional colours and exact 32-bit IDs, including over the grid.

The [flight deck comparison](../build/msaa/compare.html) uses the starting walking camera in Courageous at 1440 × 900. The [release probe](../build/msaa/deck.cpp) renders a fixed scene, warms the shader and shadow caches, then times nine frames with a GPU completion wait. A second run reverses the order of the settings. Times below are medians across the 18 frames per setting and exclude presentation and image capture. The original renderer is from commit `6bf1ca3`.

| Capture | First run | Reverse order | Combined median | Distant deck mean RGB error |
|---|---:|---:|---:|---:|
| [Original](../build/msaa/deck-1.png) | [132.8 ms](../build/msaa/before.log) | [141.6 ms](../build/msaa/repeat-1.log) | 139.0 ms | 2.29 |
| [2×](../build/msaa/deck-2.png) | [696.0 ms](../build/msaa/2.log) | [739.5 ms](../build/msaa/repeat-2.log) | 717.5 ms | 1.74 |
| [4× default](../build/msaa/deck-4.png) | [746.5 ms](../build/msaa/4.log) | [735.4 ms](../build/msaa/repeat-4.log) | 741.0 ms | 0.93 |
| [8×](../build/msaa/deck-8.png) | [403.5 ms](../build/msaa/8.log) | [423.6 ms](../build/msaa/repeat-8.log) | 417.7 ms | 0.58 |

The [comparison](../build/msaa/errors64.py) averages each 8 × 8 block of an 11,520 × 7,200 single-sample reference. Error is the mean absolute channel difference on a 0–255 scale over the 310 × 60 area starting at (540, 390) from the top left. At 4× it fell by 59.4%. The [measurements](../build/msaa/metrics64.log) also cover the mast, stair rails and aircraft. Repeated captures matched byte for byte. These are still images and do not measure shimmer in motion.

Mesa llvmpipe 26.2.8 [allocated four samples for a request of two](../build/msaa/probe.log). The renderer used two positions for coverage and resolve. Both runs measured lower frame times at 8× than at 4× on this software driver. No physical GPU was available.

The [`R09` and `R10` host tests](../tests/HostTests.cpp) first showed both hosts rejecting valid MSAA arguments. The Courageous player now passes its smoke run at all three settings. [Disposable MCP sessions](../build/msaa/mcp.log) returned distinct 640 × 360 PNGs at each setting and identical default and explicit 4× captures.

All 94 checks passed in [headless dev](../build/msaa/headless.xml), [standard release](../build/msaa/release.xml), [Courageous release](../build/msaa/courageous.xml) and [Clang sanitiser](../build/msaa/sanitize.xml) runs. ASan, LSan and UBSan ran outside the process tracer with the Gallium preload. All [13 raster cases](../build/msaa/gl33.xml) passed with Mesa restricted to OpenGL 3.3 and GLSL 330. Source checks and Doxygen passed. The format check passed after correcting include order.

## Shadow culling and cache reuse

The [`R08` regression](../tests/GraphicsTests.cpp) first [counted 4,368 shadow triangles](../build/shadow-profile.dIGyfG/red.xml) after a small move in a seven-cube scene. It now counts 276, covering the far cascade and one face of each of eight lamps. The test also checks a change of face, removal, mesh replacement, cache eviction and lamp movement. Pixel probes check that moving a blocker across the lamp restores light on the original face and along cube seams.

The [Courageous benchmark](../projects/Courageous/Reference.md#demonstration-checks) alternates seven stationary frames with seven 10 cm moves after warm-up. It uses a 640 × 360 target, a GL primitive query and a wait for frame completion. Subtracting the stationary count isolates the extra shadow draws. The [original release build](../build/shadow-profile.dIGyfG/demo-red.xml) exceeded the budget on all seven moves. The [optimised build](../build/shadow-profile.dIGyfG/benchmark.xml) and [repeat run](../build/shadow-profile.dIGyfG/repeat.xml) passed every move.

| Measure | Original | Optimised |
|---|---:|---:|
| Stationary frame triangles | 866,646 | 866,646 |
| Moving frame triangles | 22,791,354 | 5,679,199 |
| Shadow triangles per move | 21,924,708 | 4,812,553 |
| Median moving frame time | 680.6 ms | 341.4 ms |

Shadow submissions fell 78.05%, exceeding the 75% target. The repeat median was 335.3 ms. Times are specific to Mesa llvmpipe and do not gate the test. No physical GPU was available. In a [separate comparison](../build/shadow-profile.dIGyfG/compare.cpp) of 15 carrier snapshots, all RGBA bytes and 34,560 sampled picking IDs [matched between builds](../build/shadow-profile.dIGyfG/image-comparison.log).

All 92 checks passed in [headless dev](../build/shadow-profile.dIGyfG/headless.xml), [Courageous release](../build/shadow-profile.dIGyfG/release.xml) and [Clang sanitiser](../build/shadow-profile.dIGyfG/sanitize.xml) builds. ASan, LSan and UBSan ran outside the tracer with the Gallium preload. All [12 raster cases](../build/shadow-profile.dIGyfG/gl33.xml) passed with Mesa limited to OpenGL 3.3 and GLSL 330. With desktop hosts disabled, the [23 demo checks](../build/shadow-profile.dIGyfG/no-hosts.xml) passed without the graphics benchmark. The Courageous player smoke test, source checks, format check and Doxygen build passed.

## Orion and demonstration coverage

The [trace check](../vanguard.toml) initially reported an unassigned `DeckWalk` suite when the ship requirement was removed. All 18 remaining requirements now map to independent Orion suites. With a temporary copy of the model, assigning `DeckWalk` to `R08` failed both [Orion traceability](../build/demo-separation/collision-engine.log) and [demo isolation](../build/demo-separation/collision-demo.log). Removing the `R08` allocation also [failed traceability](../build/demo-separation/orphan.log).

A fresh dev build with `-DORION_BUILD_DEMO_TESTS=OFF` compiled no Courageous sources and [passed 67 checks](../build/demo-separation/only.xml). The same [67 Orion checks](../build/demo-separation/engine.xml) passed with `ctest --preset headless -LE demo`. The [demo run](../build/demo-separation/demo.xml) passed all 22 [walkthrough cases](../projects/Courageous/CourageousTests.cpp) and `Demo.SuiteIsolation`.

All 90 checks passed in [headless dev](../build/demo-separation/headless.xml), [Courageous release](../build/demo-separation/release.xml) and [Clang sanitiser](../build/demo-separation/sanitize.xml) runs. The player smoke test, format check and Doxygen build passed. Rendering used Mesa llvmpipe. No physical GPU was available. ASan, LSan and UBSan ran outside the process tracer with the Gallium preload.

## Courageous ceiling lamps

The [DeckWalk fixture test](../projects/Courageous/CourageousTests.cpp) initially failed for all eight sources. It now finds a luminous diffuser below each source and opaque backing on both sides of the face diagonal. It also finds a solid shade in all four horizontal directions. The stair-clearance and crew-sign sightline tests passed.

Each lamp changed its 1440 × 810 room view when switched off and reproduced the original image when restored. In [eight upward views](../build/fixtures/check.log) from 35 cm below the lights, the centre pixel matched the warm white diffuser. Switching the light caused no change in the 321 × 321 image. Compare the [lower hangar before](../build/fixtures/before/lower.png) and [after](../build/fixtures/hd/lower-lamp.png), the [crew passage before](../build/fixtures/before/passage.png) and [after](../build/fixtures/hd/passage-lamp.png), and the [bridge](../build/fixtures/hd/bridge-lamp.png).

All 89 checks passed with [`ctest --preset headless`](../build/fixtures/headless.xml) and [`ctest --test-dir build/courageous`](../build/fixtures/release.xml). The first sanitiser run was interrupted after 84 passes. All 89 passed on rerun with [`ctest --preset sanitize --parallel 3`](../build/fixtures/sanitize.xml), using ASan, LSan and UBSan outside the process tracer with the Gallium preload. The Courageous player smoke test, format check and Doxygen build passed. Rendering used Mesa llvmpipe. No physical GPU was available.

## Interior point shadows

Both new [`R08` raster tests](../tests/GraphicsTests.cpp) initially failed. A lamp behind an opaque blocker still increased red by 55 to 130 levels on an 8-bit scale across eight directions. The corrected renderer matches the lamp-off reference within one level. The second test checks independent lamp colours, moving lights, slot reuse, glass, unlit faces and picking.

In a disposable Courageous frame, each of the eight lamps changed its corresponding 1440 × 810 view when switched off. Restoring its intensity reproduced the original PNG byte for byte. Compare the berths [before](../build/points/before/beds.png) and [after](../build/points/filtered/beds.png). Other captures show the [stair rails](../build/points/final/gallery.png), [mess tables](../build/points/final/tables.png) and [chart table](../build/points/final/chart.png).

An [OpenGL primitive query](../build/points/cache.log) counted 419,673 triangles per depth view. A change in lamp intensity required no depth draws. Moving a single lamp refreshed six cube faces, and translating the camera eight metres refreshed three directional layers. Moving solid geometry refreshed all 52 views.

All 88 checks passed with [`ctest --preset headless`](../build/points/headless.xml), [`ctest --test-dir build/courageous`](../build/points/release.xml) and [`ctest --preset sanitize`](../build/points/sanitize.xml). The Courageous player smoke test and `cmake --build --preset dev --target check-format api` passed. Graphics ran on Mesa llvmpipe, including a separate [11-case raster run](../build/points/gl33.xml) with OpenGL 3.3 and GLSL 330. The Clang ASan, LSan and UBSan run used the Gallium preload outside the process tracer. No physical GPU was available.

## Cascaded shadows and ambient occlusion

The [`R08` pixel tests](../tests/GraphicsTests.cpp) initially measured the same brightness with and without a sunlight blocker or an adjacent wall. They now check moving casters across the cascade splits, camera motion, glass, unlit surfaces, ambient contact shading, direct light and picking. The [DeckWalk mesh test](../projects/Courageous/CourageousTests.cpp) initially found no lit waves and 96 broad artificial shadow triangles under the flight-deck Swordfish. The water now receives light, and we removed those triangles from all seven aircraft.

Compare the flight deck [before](../build/lighting/before/plane.png) and [after](../build/lighting/after/plane.png), or the crew passage [before](../build/lighting/before/mess.png) and [after](../build/lighting/after/mess.png). The [1440 × 810 flight-deck view](../build/lighting/hd/swordfish.png) reproduced byte for byte on a repeated render and again after seven other camera positions.

All 86 checks passed in [dev headless](../build/lighting/headless.xml), [Courageous release](../build/lighting/release.xml) and [Clang sanitiser](../build/lighting/sanitize.xml) runs. The Courageous player smoke test, format check and Doxygen build passed. Graphics used Mesa llvmpipe. All [nine raster cases](../build/lighting/gl33.xml) also passed with Mesa restricted to OpenGL 3.3 and GLSL 330. ASan, LSan and UBSan ran outside the process tracer with the Gallium preload below. No physical GPU was available.

## Build-time source checks

`SourceChecks.VerificationPythonMeetsVanguardLimits` checks all first-party Python roots, including every offline importer with [Vanguard’s focused profile](../tests/VerificationTools.toml). Run `ctest --preset headless -R '^SourceChecks[.]'` for this check and the disposable build fixtures. The [full profile](../vanguard.toml) checks all import tools and C++ sources during `sysml_verify`.

The dev build exports compile commands for the standalone SDL diagnostic and Pulse extension. Clang therefore sees the same SDL and GLM headers as the hosts. Build both and check that the SDL, control and editor headers compile independently with `cmake --build --preset dev --target orion_sdl_control orion_pulse check-host-headers`.

The original two `R19` tests first reproduced a successful build with invalid sources. The [fixtures](../tests/SourceChecks.cmake) now check rejection by the default build, file and line diagnostics, permitted deductions and successful rebuilds after repairs. An unchanged dev build skipped the scan. A separate CMake consumer built and ran with Python discovery disabled.

All 82 tests passed in [dev headless](../build/enforcement/headless.xml), [Courageous release](../build/enforcement/release.xml) and [Clang sanitiser](../build/enforcement/sanitize.xml) runs. The Courageous smoke run, format check and Doxygen build also passed. Graphics used Mesa llvmpipe. ASan, LSan and UBSan ran outside the process tracer with the Gallium preload described below. No physical GPU run was made.

## Deck braces

The [DeckWalk regressions](../projects/Courageous/CourageousTests.cpp) initially found unsupported brace ends, intrusions into stair openings and hangar posts 2 cm above the deck. After fitting the [braces](../projects/Courageous/Decks.h), the checks found structure around both ends of all 88 flight-deck braces and 252 internal braces. The full 2.30 m opening is now checked on all three levels. The walking camera reached the [forward overhang](../build/courageous/views/brace-final-play.png).

Separate [contact checks](../build/braces-mounts.log) found the deck or bulkhead behind all 176 exterior mounting plates. All 1,344 [rays along the hangar braces](../build/braces-clearance.log) cleared the parked wings and pipes. The 852 porthole probes cleared the plating. Two upper-gallery views still include the existing lifeboat supports. These tests cover geometric fit only.

All 20 DeckWalk cases passed in the original combined test executable. All 80 checks passed with [`ctest --preset headless`](../build/courageous-braces-headless.xml), [`ctest --test-dir build/courageous`](../build/courageous-braces-release.xml) and [`ctest --preset sanitize`](../build/courageous-braces-san.xml). Graphics used Mesa llvmpipe. ASan, LSan and UBSan ran with the Gallium preload outside the sandbox tracer. The Courageous player smoke test and `cmake --build --preset dev --target check-format api` passed. No physical GPU run was made.

## Ship lettering

The [DeckWalk test](../projects/Courageous/CourageousTests.cpp) initially measured no horizontal change between successive samples on the C in COURAGEOUS and the A in `AFT`. The new [letter outlines](../include/orion/Lettering.h) passed the curve and slope checks. Two depth probes initially hit pipes 13.3 cm ahead of the nameplate and now hit the lettering surface first. A separate [geometry check](../build/lettering-audit.log) found no gaps or overlaps in 9,350 horizontal slices through all 115 boards. Captures show the [nameplate](../build/courageous/views/type-final-name.png), [direction arrows](../build/courageous/views/type-final-bow.png) and [walking view of a berth](../build/courageous/views/berth-letters-play.png).

All 19 DeckWalk cases passed in the original combined test executable. All 79 checks passed with [`ctest --preset headless`](../build/courageous-lettering-headless.xml), [`ctest --test-dir build/courageous`](../build/courageous-lettering-release.xml) and [`ctest --preset sanitize`](../build/courageous-lettering-san.xml). Graphics used Mesa llvmpipe. The ASan, LSan and UBSan run used the Gallium preload outside the sandbox tracer. The Courageous player smoke test and `cmake --build --preset dev --target check-format api` passed. No physical GPU run was made.

## Crew-deck signs

The [DeckWalk regression](../projects/Courageous/CourageousTests.cpp) found 112 of 144 rays blocked by overhead fittings. Moving the [beams and lamps](../projects/Courageous/Decks.h) between doorways cleared all 144 rays across eight berth and eight mess signs. The test checked head-on views and three metres fore and aft. The walking camera confirmed the [berth](../build/courageous/views/berth-final-play.png) and [mess](../build/courageous/views/berth-final-play-mess.png) views. A wider stair check found a 15 cm beam overhang, now trimmed at both crew-deck openings. The full-width check applies to the crew deck.

An exploratory check also found an existing upper-gallery brace at the edge of the stairwell. The gallery tests retain their 1.6 m central clearance check.

All 18 DeckWalk cases passed in the original combined test executable. All 78 checks passed with [`ctest --preset headless`](../build/courageous-berth-signs-headless.xml), [`ctest --test-dir build/courageous`](../build/courageous-berth-signs-release.xml) and [`ctest --preset sanitize`](../build/courageous-berth-signs-san.xml). Graphics used Mesa llvmpipe. ASan, LSan and UBSan ran with the Gallium preload outside the sandbox tracer. The Courageous player smoke test and `cmake --build --preset dev --target check-format api` passed. No physical GPU run was made.

## Island portholes

The [DeckWalk regression](../projects/Courageous/CourageousTests.cpp) initially hit both the painted discs and the solid island walls. After rebuilding the [island](../projects/Courageous/Exterior.h), level and oblique rays each crossed one translucent pane per opening at all 36 portholes. A separate [assembled ship check](../build/island-ports-sightlines.log) confirmed 90 clear sightlines through the 18 pairs and 54 blocked paths through the rims or surrounding plating. The [walking view](../build/courageous/views/island-final-play.png) shows daylight through the opposite pane.

All 17 DeckWalk cases passed in the original combined test executable. All 77 checks passed with [`ctest --preset headless`](../build/courageous-island-ports-headless.xml), [`ctest --test-dir build/courageous`](../build/courageous-island-ports-release.xml) and [`ctest --preset sanitize`](../build/courageous-island-ports-san.xml). Graphics ran on Mesa llvmpipe. ASan, LSan and UBSan ran with the Gallium preload outside the sandbox tracer. The Courageous player smoke test and `cmake --build --preset dev --target check-format api` passed. No physical GPU run was made.

## Below-deck portholes

The new [DeckWalk sightline test](../projects/Courageous/CourageousTests.cpp) initially found opaque plating instead of glazing. After fitting the [portholes](../projects/Courageous/Portholes.h), it found one pane and no opaque obstruction at the sampled openings. A second test checked that the walker still stops at each wall. A separate check traced three rays through each of 284 portholes. All 852 cleared the plating.

A lifeboat support partly crosses the view from two upper-gallery openings. The editor preview reached all three deck levels and captured the sea from the walking camera.

All 76 checks passed with [`ctest --preset headless`](../build/courageous-ports-headless.xml), [`ctest --test-dir build/courageous`](../build/courageous-ports-release.xml) and [`ctest --preset sanitize`](../build/courageous-ports-san.xml). The runs used Mesa llvmpipe. The sanitiser run used ASan, LSan and UBSan with the Gallium preload outside the sandbox tracer. The extended player smoke test and the dev `check-format` and `api` targets passed. No physical GPU run was made for this change.

## Bridge glazing

All 74 checks passed in each of the [dev headless](../build/courageous-glass-headless.xml), [Courageous release](../build/courageous-glass-release.xml) and [Clang sanitiser](../build/courageous-glass-san.xml) runs. The graphics runs used SDL offscreen and Mesa llvmpipe. The ASan, LSan and UBSan run used the Gallium preload below outside the process tracer. The extended player smoke test, format check and Doxygen build passed. No physical GPU run was made for this change.

The new checks cover mesh opacity validation (`R03`), colour blending, sky reflection, depth and picking (`R08`). They also verify one translucent surface in each of 24 bridge openings and a clear stair entrance. Reversing just the pane triangles in 69 views produced no visible differences at the RGB threshold described below. The renderer approximates sky reflections and sorts translucent triangles by centre depth. This check does not cover intersecting translucent layers.

## Courageous surface depth

The [DeckWalk regression](../projects/Courageous/CourageousTests.cpp) checks the nearest two surfaces at 18 locations across the assembled ship and surrounding water. Each probe failed before its corresponding geometry fix. All [70 headless checks](../build/courageous-depth-headless.xml) passed with Mesa llvmpipe, including DeckWalk and `R08`. The rebuilt Courageous player passed its smoke test. All [13 DeckWalk cases](../build/courageous-depth-san.xml) passed with ASan, LSan and UBSan after repeating the run outside the sandbox tracer.

A separate diagnostic rendered 142 views at 640 × 360 with normal and reversed triangle and assembly order. The count of pixels whose summed absolute RGB difference reached 12 out of 765 fell from 42,965 to 1,307. This comparison includes isolated edge and intersection differences. It does not measure flicker in motion or establish physical GPU behaviour.

## Automatic mouse look

After adding camera capture to the player and editor, [67 dev checks passed](../build/mouse-headless.xml) with `ctest --preset headless` on Mesa llvmpipe. This includes three new checks across DeckWalk and `R18`. The SDL test supplied focus and motion events to a hidden window and checked relative mode and camera rotation. The Courageous hosts rebuilt, the player smoke run passed and the dev format and API checks passed. This run did not exercise a physical pointer or desktop compositor. The sanitiser results below predate automatic capture.

## HMS Courageous and Orion controls

The [carrier project](../projects/Courageous/README.md) added nine [DeckWalk](../projects/Courageous/CourageousTests.cpp) cases and four Orion regressions. All three runs below passed 61 executable cases and three design checks without skips. They used SDL offscreen and Mesa llvmpipe. No physical GPU or interactive desktop input run was made for these changes.

| Build | Local JUnit record |
|---|---|
| GCC Debug, standard hosts | [64 passed](../build/courageous-headless.xml) |
| GCC Release, Courageous hosts | [64 passed](../build/courageous-release.xml) |
| Clang Debug, ASan, LSan and UBSan, standard hosts | [64 passed](../build/courageous-san.xml) |

The first sanitiser attempt stopped during test discovery under the sandbox tracer. The recorded rerun used the Gallium preload described below outside that tracer. Format and Doxygen checks passed. The extended player also presented three frames of the carrier project. A separate hidden editor session stepped the camera down the port stairs and returned PNG captures.

Tests measure the mesh dimensions against the chosen model inputs. Historical accuracy depends on the sources listed in the project guide.

To repeat the extended release check, build the full preset from the Orion root.

```sh
cmake --preset courageous
cmake --build --preset courageous
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  ctest --test-dir build/courageous --output-on-failure --output-junit "$PWD/build/courageous-release.xml"
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  ./build/courageous/player --smoke projects/Courageous/Courageous.world
```

## Earlier baseline

Run on Fedora 44 x86-64 with GCC 16.2.1, Clang 22.1.8 and CMake 4.3.0. Each run includes 48 executable cases and three design checks. All four runs used SDL offscreen and completed with zero skips. The editor test feeds ImGui input events and uses the actual GL viewport, editor commands, file writer and player process. It does not automate the desktop compositor.

| Configuration | Observed renderer | Result and local JUnit record |
|---|---|---|
| GCC Debug | Mesa llvmpipe 26.2.8 | [51 passed](../build/alignment-headless.xml) |
| GCC Release | Radeon `RX` 9060 `XT`, Mesa 26.2.8, OpenGL 4.6 | [51 passed](../build/alignment-mesa.xml) |
| GCC Release | Quadro `K620`, NVIDIA 580.196.07, OpenGL 3.3 | [51 passed](../build/alignment-quadro.xml) |
| Clang Debug, ASan, LSan and UBSan, Mesa kept loaded | Mesa llvmpipe 26.2.8 | [51 passed](../build/alignment-sanitize.xml) |

WebKit clang-format validation and Doxygen with warnings treated as errors passed. Earlier runs also exercised a separate CMake consumer and a player built with the optional Pulse module.

## Evidence by requirement

| ID | Suite | Main evidence |
|---|---|---|
| `R01` | Hierarchy | Nonzero unique IDs, cycle rejection, local scale and XYZ Euler order, inherited visibility, branch copy and deletion |
| `R02` | Edits | Gesture grouping, saved state, redo invalidation and 64 steps in both directions |
| `R03` | Modules | Invalid vertex paint and opacity, duplicate and missing keys, Move under nested scales, Spin in degrees per second and Bob amplitude and frequency |
| `R04` | SimulationChecks | Manual tick flags in systems and entities, look accumulation, pause, step, resume with retained time and callback state, stop, eight-tick cap and 600 ticks over ten seconds at nine frame rates |
| `R05` | Assets | Both windings, relative indices, extreme coordinate scales, unit normals and rejection of malformed, concave, nonplanar and self-crossing faces |
| `R06` | Persistence | Project round trips, invalid input, shared assets, relative paths and file replacement verified using a hard link |
| `R07` | Extraction | Camera choice, fallback, vertical projection angle, local −Z, mesh lifetime, visibility and point lights |
| `R08` | Raster | Vertex tint interpolation, unlit weights, translucency, sky reflection, multisample colour and nearest ID resolve, 8 mm depth separation at 120 m and 350 m in either draw order, grid, resize, light contribution, directional and point-light shadows, per-view culling and reuse, ambient occlusion and top-left coordinates |
| `R09` | Interaction | Start empty, create, undo, redo, play, pause, stop, pick, drag, undo, redo, save, focus, sample selection and invalid launch arguments |
| `R10` | Standalone | Three frames in an independent player, sample selection and rejection of invalid counts and missing projects |
| `R11` | WorldSystems | Registration order, same-tick creation and removal, parameter edits, session reset, seven action edges and aperture updates |
| `R20` | FlightMotion | Cue boundaries, restart, transitions, path tangency, climb rates, banking and tracking offsets |
| `R21` | PayloadMotion | Rejected releases, independent payloads, wave contact, splash drift and expiry |
| `R22` | BipedMotion | Heading, joint angles, footfall events, planted shoes, running cadence, turns, diagonal transitions, stair approaches and single or double tread contacts |
| `R23` | CameraFollow | Headroom, stair sightlines, pitch preservation, bounded yaw, reversal and decay |
| `R24` | SurfaceClearance | Rotated stairs, rail endpoints, lateral exits and convex edges and corners in either winding order |
| `R25` | DoorAndLift | Door hysteresis and obstruction, reversal, unequal lift intervals, intermediate starts, passenger clearance, shaft protection and disconnected legs |
| `R30` | VehicleImpact | Barrier normals, rebound, grazing, separation, angular and linear momentum, energy and invalid inputs |
| `R34` | GeometryValidation | Check report contents after route rejection and successful recovery. |
| `R36` | GeometrySections | Check mapped widths, shared approaches and asphalt extents at crossings. |
| `R37` | GeometryProfiles | Detect all three threshold violations on a protected synthetic hill. |
| `R38` | GeometryGrades | Check climbs, descents, bank support, perimeter rounding and protected cells. |
| `R39` | GeometryWalls | Vary road width, wall height and exclusions beside a sloping road. |
| `R40` | GeometryDecks | Check steps, uncertain joins, malformed spans and sustained deck inclines. |
| `R41` | GeometryUnderpasses | Check skew spans, lower road isolation, insufficient separation and survey edges. |
| `R42` | GeometryBuildings | Check polygon repair, cap coverage, passage protection, overlaps and foundation gaps. |
| `R43` | GeometryTrees | Check blocked, repeated, unsupported and unusually tall crown samples. |
| `R33` | FeatureImport | Optional Python fixtures for secondary outlines, covered passages, roof profiles, rows, vegetation evidence, spacing and hedge exclusions |
| `R32` | TerrainImport | Optional Python fixtures for raster alignment, coverage, road profiles, junctions, masks and invalid widths |
| `R31` | MechanicalDamage | Threshold, progressive wear, bounded losses of power, steering and braking, repair |
| `R29` | FourWheelDynamics | Kerb response, heave and attitude recovery, contact loss, grip limits, braking, split friction and reversing |
| `R28` | VehicleMotion | Forward and reverse limits, braking, steering direction, traction, grade and reset |
| `R27` | WalkerJump | Launch validation, ballistic rise, overhead contact, airborne rejection and touchdown |
| `R26` | WalkerDynamics | Thin wall crossings, sliding, corners, posts, overhead clearance, free fall, landing and reset |
| `R12` | ModelProtocol | Lifecycle, schema discovery, notification handling, malformed, oversized and deep input recovery |
| `R13` | ModelEditing | 64-edit limit, pagination, dry runs, full candidate validation, material and lens limits, undo and rejection of stale or busy requests |
| `R14` | ModelPreview | Camera, look and fast input validation, movement in world metres under a transformed parent, resumption and draft isolation |
| `R15` | ModelHost | Bound save path and a real editor over stdio returning different PNG captures before and after a mesh edit |
| `R16` | ModelLaunch | Session-only settings, sibling resolution, quoted paths, extension checks and rejection of multiple project arguments |
| `R18` | MouseLook | Camera opt-in, relative motion without buttons, focus, pause, resume and stop using synthetic SDL events |
| `R19` | SourceChecks | Doxygen contracts, permitted and ambiguous type deduction, diagnostics and recovery in a disposable build |

[Core tests](../tests/CoreTests.cpp), [data tests](../tests/DataTests.cpp), [graphics tests](../tests/GraphicsTests.cpp), [process tests](../tests/HostTests.cpp), [model tests](../tests/ControlTests.cpp) and [stdio integration](../tests/Mcp.cmake) are the executable specifications.

The [trace check](../vanguard.toml) ignores comments and checks the one-to-one mapping between Orion requirements, allocations, verification objectives and active Orion GoogleTest suites. It also checks the declared quantity types, unit references, history bounds and clock limits against the assumptions exercised above. Changing those assumptions requires reviewing both the declarations and the corresponding behavioural tests. The check is specific to this model's textual conventions.

## Client interoperability

The official Python MCP SDK 1.30.0 connected to the release editor in both MCP modes under SDL offscreen. Its client listed seven tools and used all seven. Draft 2020-12 validation checked the advertised schemas and the sample arguments. The client created a temporary object, captured a PNG and checked displacement after 20 fixed steps.

It then stopped, verified the original transform, undid, redid and saved. The release launcher passed `--check` against the installed Codex CLI. This exercised the protocol and CLI configuration without a hosted inference call.

## Reproduce

Run at the project root after building the presets in the [README](../README.md). The two graphics vendors are selected explicitly here for the dual-GPU Fedora installation. The normal editor uses the desktop default.

```sh
ctest --preset headless --output-junit "$PWD/build/alignment-headless.xml"
SDL_VIDEODRIVER=offscreen MESA_SHADER_CACHE_DISABLE=true \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  ctest --preset release --output-junit "$PWD/build/alignment-mesa.xml"
SDL_VIDEODRIVER=offscreen \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/10_nvidia.json \
  ctest --preset release --output-junit "$PWD/build/alignment-quadro.xml"
cmake --preset sanitize
cmake --build --preset sanitize
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  LD_PRELOAD=/usr/lib64/libgallium-26.2.8.so \
  ctest --preset sanitize --output-junit "$PWD/build/alignment-sanitize.xml"
```

The Gallium filename is specific to the installed Mesa version. This command keeps the driver loaded through leak analysis. It does not disable leak detection or suppress reports. LeakSanitizer required a run outside the process tracer. The renderer string in each JUnit record identifies the selected device.

### Shutdown investigation

With normal offscreen driver unloading, LeakSanitizer reported 128 bytes in one allocation on Mesa and 18,205 bytes in 373 allocations on NVIDIA. The [SDL/OpenGL control](../tools/SdlControl.cpp), which links no engine code, reproduced both totals. The stack traces contained unloaded modules. The observations isolate a driver-stack lifetime effect but cannot establish the ownership of every allocation. No clean NVIDIA leak run is claimed.

```sh
/usr/bin/clang++ -std=c++23 -g -fsanitize=address -I/usr/include/SDL2 \
  tools/SdlControl.cpp -o build/driver-check -lSDL2 -lGL
SDL_VIDEODRIVER=offscreen build/driver-check
SDL_VIDEODRIVER=offscreen \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  build/driver-check
```

### Model checks

Use `.sysml.txt` for modified copies of the model used to test [Vanguard traceability](../vanguard.toml). It reads plain text. `VS` Code's SysML file watcher picked up two `.sysml` copies under `build/` and reported 220 issues against the original model. [Renaming the copies](../build/model-validation/rename.log) cleared all 220 in the same language server session. Both negative fixtures still triggered the expected trace failures.

The [SysML v2 model](../model/Orion.sysml) uses requirement usages and verification objectives following the [Systems Modelling release example](https://github.com/Systems-Modeling/SysML-v2-Release/blob/master/sysml/src/training/34.%20Verification/Verification%20Case%20Definition%20Example.sysml). The local [sysml2 CLI](https://github.com/iancleary/sysml2) checks syntax and a bounded requirements profile. If the CLI is absent, CMake still registers traceability and executable tests. To restore the model checks on a clean checkout, install the tool locally and configure again.

```sh
cargo install sysml2 --version 0.3.1 --locked --root "$PWD/build/model-tools"
build/model-tools/bin/sysml check model tools/vanguard/sysml
build/model-tools/bin/sysml validate --profile sysml-2.0-requirements-structure-v1 model tools/vanguard/sysml
cmake --preset dev
```

### Remaining verification work

The checks sample specific behaviours. There is no formal proof of implementation correctness. They do not establish performance budgets, long-duration stability, exhaustive file validation, all possible transform decompositions or interactive usability across DPI settings. In particular, a rotated child of a non-uniformly scaled parent can exhibit shear that a local translation, rotation and scale cannot represent exactly. Use the local inspector fields for precise editing in that case.
