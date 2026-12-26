# World physics for Orion and Chepstow

**Capture locked · 26 December 2026 · Phase 001 implemented**

Feature `world-physics` · 8 areas · 25 phases · 262 additions · 8 scope amendments · 0 retirements

[Phase 001](./phases/phase-001.MD) supplies quantities and session profiles. See the [engineering report](../../reports/commits/2026-12-26-world-physics-001.md).

 The first usable physics check is a free fall under the selected gravity in phase 004. Chepstow first selects the shared clock in phase 017. Phase 025 decides release readiness.

[Phase index](#phase-index) · [Audit](#consolidated-audit) · [Limits](#acceptance-and-limits) · [Delivery rules](#delivery-rules) · [Registry](#master-requirements-delta-registry)

## Purpose and ownership

Give participating objects one set of physical laws. Let a car transfer energy to a road, a hot surface transfer heat to air and rainfall reach a drain exactly once. Keep a complete account when the camera moves away. A rejected transfer leaves every participant at the previous revision.

| Repository | Baseline | Responsibility |
|---|---|---|
| Orion (O) | `f96349b8076451c1f35b70516be3ff7b85dfc84e` | Shared quantities, solvers, simulation services, measurements and replay |
| Resolution (R) | `85c898040b510c0dc0d0999eb49fe7b4b05ce871` | Earth profile, survey evidence, controls, participants and host presentation |

Paths start at the named checkout root. Use sibling checkouts, never copy Orion into Resolution. O.R identifies Orion and R.R identifies Resolution.

Short references such as `O04` and `R01` in the impact table use the same repository initials. Use the R number alone in each real model. The [Orion contract](../../../model/Orion.sysml) and its [verification boundary](../../../verification/TCB.md) remain the current product until each phase lands.

Keep all proposed contracts here until then.

## Phase index

A row points to one implementation increment. Read dependencies as minimum prerequisites. Run independent increments in numeric order for the simplest rollout. The final gate includes all previous phases.

| Phase | Areas | Additions | Amendments | Requires |
|---|---|---|---|---|
| [001 · SI quantities and world profiles](./phases/phase-001.MD) | 1 | `O.R319–328` | — | Baseline |
| [002 · Independent references and solver limits](./phases/phase-002.MD) | 8 | `O.R511–521` | — | 001 |
| [003 · Conservation and atomic publication](./phases/phase-003.MD) | 2, 8 | `O.R339–358`, `O.R522–526` | — | 002 |
| [004 · Bodies and gravity](./phases/phase-004.MD) | 3 | `O.R359–375` | `O.R27` | 003 |
| [005 · Material catalogue](./phases/phase-005.MD) | 4 | `O.R389–393` | — | 001 |
| [006 · Contact and mechanical constraints](./phases/phase-006.MD) | 3 | `O.R376–388` | — | 004, 005 |
| [007 · Heat and phase changes](./phases/phase-007.MD) | 4 | `O.R399–408` | — | 003, 005 |
| [008 · Solid damage and chemistry](./phases/phase-008.MD) | 4 | `O.R394–398`, `O.R409–418` | — | 006, 007 |
| [009 · Fluids and immersion](./phases/phase-009.MD) | 5 | `O.R419–434` | — | 006, 007 |
| [010 · Atmosphere and water cycle](./phases/phase-010.MD) | 5 | `O.R435–448`, `O.R454–458` | — | 008, 009 |
| [011 · Acoustic transport](./phases/phase-011.MD) | 5 | `O.R449–453` | — | 010 |
| [012 · Fields and mechanical exchange](./phases/phase-012.MD) | 6 | `O.R459–470`, `O.R496–498` | — | 004, 007 |
| [013 · Circuits and conversion](./phases/phase-013.MD) | 6 | `O.R471–480` | — | 012 |
| [014 · Waves and optical transport](./phases/phase-014.MD) | 6 | `O.R481–495` | — | 012 |
| [015 · Magnetism, storms and electronics](./phases/phase-015.MD) | 6 | `O.R499–510` | — | 010, 011, 013, 014 |
| [016 · Replay and worker equivalence](./phases/phase-016.MD) | 8 | `O.R527–530` | — | 015 |
| [017 · Chepstow frame and time](./phases/phase-017.MD) | 7 | `R.R351–361` | `R.R53` | 010, 016 |
| [018 · Physical survey and residency](./phases/phase-018.MD) | 7 | `R.R362–371`, `R.R386–390` | — | 017 |
| [019 · Travel and moving objects](./phases/phase-019.MD) | 7 | `R.R372–376` | `R.R28` | 018 |
| [020 · Observations and weather selection](./phases/phase-020.MD) | 7 | `R.R395–398` | `R.R21` | 017 |
| [021 · Wye and drainage coupling](./phases/phase-021.MD) | 7 | `R.R377–381` | `R.R25–26`, `R.R335`, `R.R348` | 018, 020 |
| [022 · Power and dependent equipment](./phases/phase-022.MD) | 7 | `R.R382–385` | — | 019, 021 |
| [023 · Snapshots and accelerated time](./phases/phase-023.MD) | 7 | `R.R391–394`, `R.R399–402` | — | 022 |
| [024 · Inspection and diagnostics](./phases/phase-024.MD) | 8 | `R.R403–407` | — | 023 |
| [025 · Integrated verification and release](./phases/phase-025.MD) | 8 | `R.R408–410` | — | 024 |

### Dependency graph

Arrows go from prerequisite to consumer. The branch for physical materials can proceed after quantities. Feedback between solvers uses staged state, without reverse include edges.

```mermaid
flowchart LR
    P1["001 SI quantities and world profiles"]
    P2["002 Independent references and solver limits"]
    P1 --> P2
    P3["003 Conservation and atomic publication"]
    P2 --> P3
    P4["004 Bodies and gravity"]
    P3 --> P4
    P5["005 Material catalogue"]
    P1 --> P5
    P6["006 Contact and mechanical constraints"]
    P4 --> P6
    P5 --> P6
    P7["007 Heat and phase changes"]
    P3 --> P7
    P5 --> P7
    P8["008 Solid damage and chemistry"]
    P6 --> P8
    P7 --> P8
    P9["009 Fluids and immersion"]
    P6 --> P9
    P7 --> P9
    P10["010 Atmosphere and water cycle"]
    P8 --> P10
    P9 --> P10
    P11["011 Acoustic transport"]
    P10 --> P11
    P12["012 Fields and mechanical exchange"]
    P4 --> P12
    P7 --> P12
    P13["013 Circuits and conversion"]
    P12 --> P13
    P14["014 Waves and optical transport"]
    P12 --> P14
    P15["015 Magnetism, storms and electronics"]
    P10 --> P15
    P11 --> P15
    P13 --> P15
    P14 --> P15
    P16["016 Replay and worker equivalence"]
    P15 --> P16
    P17["017 Chepstow frame and time"]
    P10 --> P17
    P16 --> P17
    P18["018 Physical survey and residency"]
    P17 --> P18
    P19["019 Travel and moving objects"]
    P18 --> P19
    P20["020 Observations and weather selection"]
    P17 --> P20
    P21["021 Wye and drainage coupling"]
    P18 --> P21
    P20 --> P21
    P22["022 Power and dependent equipment"]
    P19 --> P22
    P21 --> P22
    P23["023 Snapshots and accelerated time"]
    P22 --> P23
    P24["024 Inspection and diagnostics"]
    P23 --> P24
    P25["025 Integrated verification and release"]
    P24 --> P25
```

## Consolidated audit

| Area | New IDs | Count | Amend | Existing interfaces and controls | Work packages |
|---|---|---|---|---|---|
| 1 · Quantities and constants | `O.R319–328` | 10 | — | `O04`, `O06`, `O11` | 001 |
| 2 · Conservation | `O.R339–358` | 20 | — | `O132`, `O315–317` | 003 |
| 3 · Mechanics | `O.R359–388` | 30 | `O.R27` | `O21`, `O26–31`, `O35` | 004, 006 |
| 4 · Materials and heat | `O.R389–418` | 30 | — | `O05`, `O08`, `O31` | 005, 007, 008 |
| 5 · Fluids and atmosphere | `O.R419–458` | 40 | — | `O74`, `O132`, `O271–272`, `O315–318` | 009, 010, 011 |
| 6 · Electromagnetism | `O.R459–510` | 52 | — | `O08`, `O65–66`, `O83` | 012, 013, 014, 015 |
| 7 · Chepstow integration | `R.R351–402` | 52 | `R.R21`, `R.R25–26`, `R.R28`, `R.R53`, `R.R335`, `R.R348` | `R01–03`, `R06`, `R11–15`, `R21`, `R25–32`, `R52–55`, `R70`, `R91–94`, `R137`, `R174`, `R300–301`, `R329–335`, `R348–349` | 017, 018, 019, 020, 021, 022, 023 |
| 8 · Evidence and diagnostics | `O.R511–530`, `R.R403–410` | 28 | — | `O04`, `O11`, `O19`, `O316–317`, `R08–09`, `R104`, `R331`, `R348–350` | 002, 003, 016, 024, 025 |

### Findings and resolutions

- **Identity.** Orion has 317 active requirements through `R318`. `R17` stays retired. Leave `R329–338` unassigned. Resolution has 350 through `R350`.

  Add 202 Orion and 60 Resolution leaves. One Orion amendment and seven Resolution amendments change the applicability of existing text. Keep existing IDs, allocations, tests and unchanged clauses.

  No deprecations or schema removals.
- **Granularity.** All 262 new leaves stand alone. The eight areas are organisational headings. Each row owns one file and one planned binding.

  Each active sentence uses one normative verb, at most 25 words and at most two conjunctions. `R328` now names Orion as the loader. Compare prior wording below with the live model before editing. If either baseline moves, recheck IDs, names and paths before each phase.
- **Modes.** Without an explicit selection, legacy Play retains the 90 s presets, key 7, 240 s tide, existing vehicle controls and optional town worker. Physical mode couples enabled systems. Historical mode uses validated recorded forcing.

  Experimental mode accepts declared environmental changes with identical universal constants. Select on a fresh session. Do not change project data on load.

  Keep the default editor empty. A late or invalid requested profile cannot silently select another mode.
- **Clock conflict.** `R335` and `R348` both cover manual publication. Choose the synchronous water path at session creation in coupled mode. One paused step advances one 1/60 s tick, including one grant and one observation.

  Legacy town Play completes a pending or fresh second. Never switch with outstanding work. Keep `R70`, `R94` and `R329` tick semantics.

  Accelerate by scheduling more validated ticks or equivalent verified batches, subject to Orion `R04`. Use an offline driver beyond the interactive eight-tick limit.
- **Authority.** One writer owns each field and transfer. `R354–358` govern conservation checks. `R519–526` provide the common tolerance and diagnostic service.

  `R372–376` bind contact inputs to gameplay. `R386–390` preserve balances across residency. `R360` defines clock consistency, `R399–402` expose rate controls. Optics, full waves and heat use one absorption record per exchange. Preserve exact integer water and fractional carries through any change of units.
- **Survey limits.** The terrain cannot establish submerged bed levels. The reconstructed water network has incomplete coverage and a separate failed commissioning review. Do not infer a live circuit, plant rating, structural capacity or channel depth from appearance.

  Resolve missing data through explicit assumptions, rejection or a marked fallback. Retain observation quality and attribution. Keep active water study and public atlas paths available independently.
- **Scope limits.** No mandatory live feeds, universal town-scale full-wave grid, structural certification or quantum radiation transport. Use classical models within declared bands. Keep ionising interactions outside the validated band unless an appropriate model is separately reviewed.

  Saving is opt-in. Restart always has a clean path. No write-back into source surveys.
- **Migration.** No new namespace directory is required. Reuse `orion` core and existing host boundaries. Public interfaces keep their current defaults.

  New references point from host adapters to Orion, from domain solvers to the ledger and from the ledger to quantities. Carry coupling data via immutable inputs and proposed outputs. Do not import any project layer into Orion.

  The graph above orders delivery, independent of these include directions.
- **Trace evidence.** Baseline model objectives resolve for the listed regression suites. Existing dev GoogleTest listings plus CTest discovery identify the controls. The Orion `R27` trace currently names `tests/CoreTests.cpp` while the active `WalkerJump` test is in `tests/CoreVehicleTests.cpp`.

  Reconcile that path in 004. Existing scope targets have no matching numbered `@satisfies` tags. Recount actual symbols at implementation.

  The plan creates no live allocations, passing proof records or test claims.

### Scope amendments

Apply each sentence as a scoped qualification to the relevant behaviour. Retain all other obligations and the complete original behaviour in legacy mode. The original column reproduces the SysML documentation with whitespace folded.

In `R21` only the weather source, scheduling and preset-specific conditions vary. In `R25–26` keep stage and current presentation separate from the physical flux. In `R335–348` apply changes only to cadence and publication.

| ID | Original SysML documentation | Proposed change to scope |
|---|---|---|
| `O.R27` | Accept one positive finite launch speed per grounded interval. Integrate ascent and descent at 9.81 metres per second squared. Stop ascent at a supplied clearance limit, reject airborne relaunch and restore grounded state on contact with support. | Walker ascent and descent shall use profile gravity in physical sessions and 9.81 m/s² in legacy sessions. |
| `R.R21` | Start both hosts dry and overcast. During play advance every 90 simulated seconds through rain, broken cloud, clear, night and overcast. Key 7 advances immediately and restarts the timer. Blend from current conditions over 8 seconds. Wet asphalt accumulates in 12 seconds of steady rain and dries over 60 dry seconds. Enable puddles and splash impacts on asphalt. Play one shared 48 kHz mono rain loop with gain following rain intensity and silence when dry. Preserve weather on travel, freeze on pause and restore dry overcast on restart. Within a 64 m square following the explorer, use surveyed ground, street lifts, roofs and bridge decks for runoff and rain interception. Retain overlapping cells on travel and attenuate rain sound beneath cover. Blend rain gain and brightness using nearby shelter and surrounding openings. At full rain under the Old Wye Bridge centre retain at least 70 percent of outdoor gain and 65 percent brightness. Deep roof cover shall retain the muffled mix. At steady rainfall limit each control change to 0.04 per fixed tick and settle within 0.01 of a stable target within two seconds. | Legacy sessions shall retain the preset cycle while coupled sessions use the selected weather source for surface and shelter effects. |
| `R.R25` | In Play, animate the Wye from minus 3 to plus 5 metres relative to survey datum over a 240 second cycle. Follow the mapped river bends, flow upstream on flood and downstream on ebb. Render reflections, moving ripples and blended shores. Reveal textured silt on exposed near banks. Freeze motion on pause, retain phase on travel and reset on restart. Keep ponds, bridge heights and navigation independent. | The Wye shall follow boundary forcing in coupled sessions and the illustrative 240 s cycle in legacy sessions. |
| `R.R26` | In Play, animate foam and turbulent eddies at shallow Wye banks and the four Old Wye Bridge piers. Cap visible current at 0.24 metres per second. Reverse wakes with the current and reduce turbulence at slack tide. Mix the river independently from rain. Increase the sound near active piers, soften it at slack tide and silence it at 24 metres from submerged river samples. Limit gain to 0.04, attenuate bass below 300 Hz and preserve normal playback speed and loop identity on travel. | Coupled effects shall use resolved currents while legacy effects retain the 0.24 m/s visual limit. |
| `R.R28` | Accelerate and brake at 30 m/s² on the ground. On a fresh E press while supported, jump at 3.6 m/s. Preserve momentum without input in air and limit steering to 5 m/s². Respect walls, passage ceilings and decks. Holding E or pressing again in air shall not relaunch. Clear momentum on travel, flight transitions and restart. E still climbs in flight. | Ground movement shall limit the 30 m/s² acceleration and braking demand by available traction in physical sessions. |
| `R.R53` | Assign stable identities and choose distinct homes and jobs from the property register after applying local evidence. Respect separate residential and employment limits, allowing shared homes and workplaces. Exclude unknown, approximate and disputed uses. Travel on connected directed roads, spend time at destinations and return home each day. Include school and shopping visits where reachable. Continue journeys and scheduled activities beyond 190 m and across map travel. Use current `UK` local time on startup and after pauses, preserving assignments on restart. Keep home and workplace anchors inside the rendered survey. Use matching OpenStreetMap address fields when available and distinguish approximate locations. Keep detailed nearby cars linked to the same residents as their distant journeys. | Residents shall use simulated `UK` civil time in coupled sessions and current `UK` civil time on legacy startup or resume. |
| `R.R335` | Start each copy from the verified opening. Pause without consuming demand or rainfall and restart without a live snapshot. In interactive Play poll at most one outstanding town interval without blocking host ticks. Publish a single closing after sixty consecutive 1/60 s intervals in normal Play. Keep diagnostic steps individual. Treat the integrated inlet buffers as finite stores with prescribed heads. Limit transfers by opening stock and capacity. Keep free-junction balancing in the separate pressure study. Version the integrated supply transformation. Each successful manual paused host step must finish exactly one publication. Complete an outstanding interval first if present. | Each successful paused step shall publish one synchronous coupled tick or one legacy town interval, completing pending legacy work first. |
| `R.R348` | Default opted-in player and editor Play to one complete water second per sixty active host ticks. Prepare on the first tick, never publish early, poll without waiting when due and carry at most one second of lateness. Hold on pause. An explicit manual step completes one pending or fresh second and resets phase. | Town water shall retain legacy batching by default and advance synchronously by 1/60 s per coupled physics tick. |

### Interfaces between phases

| Producer | Payload at the handoff | Consumer and rejection rule |
|---|---|---|
| 001 | Session identity, immutable constants, profile and integer tick with event offset | 003 refuses mixed sessions or revisions. Use 001–002 test fixtures before the ledger exists. |
| 003 | Proposed changes, internal transfer pairs, external flows and residuals | 004–015 publish only through the common commit. Use explicit external reservoirs until the receiving discipline joins. |
| 006–010 | Body pose, contact work, heat, constituent amounts and displaced volumes | 018–021 bind stable survey layers. Reject unlabelled sinks and double ownership of rain. |
| 011–015 | Timed signal paths, field impulses, spectral flux and delivered circuit work | 022 keeps mapped assets passive unless a project binding selects a consumer. Charge the emitter only once. |
| 016–017 | Ordered inputs, epoch, solver identities and commit digest | 020 and 023 reject missing revisions and snapshots with incompatible identities. |
| 018–023 | Stable object keys, solver state, queues, ledger and provenance | 024 reads a single revision. 025 compares runs with identical inputs and reports missing evidence. |

Keep reusable serialisation, transfer validation and diagnostics interfaces in Orion. Resolution owns sidecar selection, survey compatibility and display. Do not introduce hidden state in a renderer or use a camera position as a source of physical truth.

## Acceptance and limits

For each checkpoint compute `closing − opening − imports + exports` after all internal entries cancel. Compare absolute residual with `absolute floor + relative limit × reference magnitude`. Use SI units, a documented vector norm and a fixed inertial origin.

For near-zero references use a declared dimensional floor. Reject non-finite candidates and any failed account before publication. Inspect the cumulative residual independently.

Never rebalance by silently adding missing stock.

| Controlled fixture | Provisional limit or expected result | Owner phase |
|---|---|---|
| Uniform free fall from rest for 1 s | 4.905 m ± 1 mm | 004 |
| Constant force of 10 N on 2 kg | 5 m/s² within 0.01% | 004 |
| Isolated collision pair | Momentum within 0.001% with absolute floor | 006 |
| Insulated thermal exchange | Energy residual at most 0.001% plus floor | 007 |
| Stationary column | Pressure difference within 0.1% | 009 |
| Acoustic path in a uniform medium | Arrival within 0.1% | 011 |
| Resistive circuit | Current within 0.01% | 013 |
| Resolved vacuum pulse | Speed within 0.1% of 299792458 m/s | 014 |
| Closed integer water transfers | Exact including fractional carry | 021 |

Freeze each benchmark domain, duration, norm, resolution, floor and refinement trend before using it as a release test. Keep exact constants distinct from measured values. Use the [SI definitions](https://www.bipm.org/en/measurement-units/si-defining-constants) and a pinned [`CODATA` release](https://physics.nist.gov/cuu/Constants/).

For observations reserve independent controls outside calibration, align dates, coordinates and units, report bias, maximum error and uncertainty by regime. Record insufficient evidence explicitly. Synthetic success does not validate Chepstow predictions.

At 60 Hz one tick spans about 16.67 ms of simulated time. Track actual duration, peak resident memory, queue growth, missed deadlines and speed ratio separately. No measured hardware ceiling exists in this capture.

Baseline a named release machine, scene, worker count, sample duration and warm-up before setting budgets. Halt or slow on overload. Only change resolution via a verified conservative transfer.

## Delivery rules

1. Update the owning SysML v2 model first. Allocate to the relevant hosts.

   Keep one subject, measurable documentation, `@NormativeRef`, `assert satisfy`, distinct verification objective and matching `@VerificationTrace` per ID. Wire new definitions to usages. Preserve normative imports, strict hygiene, CLI contracts and acyclic module checks.

   Add the architecture clause and evidence boundary in the same change.
2. Write the failing test in the named suite. Confirm the intended failure.

   Register phase test sources in CMake, CTest discovery and the trace source list. Keep `core_tests` in Orion and `walk_test` in Resolution. Use a new executable only with both registrations.

   Use independent off-site synthetic cases, unchanged controls and rejection followed by recovery. Keep geographic controls in Resolution. Never condition correction on a location or a feature identity.
3. Implement the smallest passing change in C++23 with extensions off. Use WebKit formatting, explicit types, RAII and complete Doxygen.

   Limit bodies to 50 lines, five parameters, four nesting levels and complexity 12. Limit files to 800 lines. Keep a maximum of ten bound symbols per requirement in one file.

   Follow the owning MISRA rules. Put SDL, ImGui and OpenGL in hosts. Reacquire entity references after structural changes.

   Update source lists, evidence and user documentation. Register data, licences and notices before using any new assets.
4. Record one `verification/smt/Rnn.py` obligation per local ID. Match its docstring and `proofScope`.

   Require an unsatisfiable counterexample query, a satisfiable witness and a satisfiable mutant counterexample and a feasible mutant control. Record proof assumptions and uncovered floating-point, survey and empirical behaviour in `verification/TCB.md`. Use TLA+ with TLC for state transitions.

   Use ESBMC for bounded code paths with explicit unwind, memory limit and failing vacuity probe. Do not claim the solver verified implementation behaviour from a hand-written equation.
5. Run the following gates at the owning root. Check installed targets against the local project profile.

   Preserve every test discipline. Record any waiver, reason, owner and follow-up. Save a focused engineering report with executive summary, Mermaid and SVG figures and LaTeX maths before a substantive commit.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset headless
cmake --build --preset dev --target check-format api trace check-source verify_all
ctest --preset headless -R '^(Design[.]|sysml_verify$|webkit_format_check$|module_dag_check$)'
python3 tools/vanguard/vanguard.py ste100 .
python3 tools/vanguard/vanguard.py code-standards .
python3 tools/vanguard/vanguard.py test-matrix . build/dev
python3 tools/vanguard/vanguard.py sysml-verify . build/dev
```

Check the project-specific Vanguard configuration before interpreting a missing gate. Use the Orion test matrix for engine thresholds. For a staged substantive commit use `python3 tools/vanguard/vanguard.py commit-report . --init --staged --slug world-physics-NNN` with the phase number.

Write `docs/reports/commits/YYYY-MM-DD-world-physics-NNN.md`. Do not stage unrelated work.

Run both final release hosts at the Resolution root even after a documentation change. Confirm the optional Design.Syntax and Design.Requirements tests appear. Check `sha256sum -c data/runtime.sha256` for runtime changes and run the asset target. Exercise the real map and minimap for presentation work. Always use a fresh editor smoke path.

```sh
(
    set -e
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 4 --target player editor
    export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1
    ./build/orion/player --smoke Chepstow.world
    ./build/orion/editor --mcp-headless Chepstow.world </dev/null
    smoke_dir=$(mktemp -d build/editor-smoke.XXXXXXXX)
    ./build/orion/editor --smoke "$smoke_dir/smoke.world"
)
```

## Master requirements delta registry

Every row is a standalone leaf with no parent. `ADD` means a new file within the named component package. `MODIFY` means the existing file receives a scoped change. The symbol names are proposed bindings, not existing implementation claims. The suite name identifies the proposed GoogleTest suite and SysML verification definition.

Each phase specifies its verification fixture and applies all eleven test disciplines to its rows. Prefixes distinguish local IDs and never change the model syntax.

### 1 · Quantities and constants

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R319` | 1 | Quantities shall represent all seven SI base dimensions with signed integer exponents. | `include/orion/Quantity.h` | `quantityDimensions` | `QuantityDimensions` | 001 |
| `ADD` | `O.R320` | 1 | Arithmetic shall reject addition or subtraction across incompatible dimensions at compile time. | `include/orion/Quantity.h` | `quantityAddition` | `QuantityAddition` | 001 |
| `ADD` | `O.R321` | 1 | Multiplication and division shall derive result dimensions by adding or subtracting corresponding exponents. | `include/orion/Quantity.h` | `quantityProducts` | `QuantityProducts` | 001 |
| `ADD` | `O.R322` | 1 | Temperature conversions shall distinguish absolute temperatures from temperature differences. | `include/orion/Quantity.h` | `quantityTemperatureOffsets` | `QuantityTemperatureOffsets` | 001 |
| `ADD` | `O.R323` | 1 | The constants catalogue shall record each value, SI unit, source edition and uncertainty or exact status. | `src/orion/PhysicalConstants.cpp` | `physicalConstantsCatalogue` | `PhysicalConstantsCatalogue` | 001 |
| `ADD` | `O.R324` | 1 | Each Play session shall use one immutable set of universal constants and one validated environment profile. | `src/orion/PhysicalProfile.cpp` | `physicalProfileSessionConstants` | `PhysicalProfileSessionConstants` | 001 |
| `ADD` | `O.R325` | 1 | The Earth profile shall default to gravitational acceleration of 9.81 m/s² along negative Y. | `src/orion/PhysicalProfile.cpp` | `physicalProfileDefaultGravity` | `PhysicalProfileDefaultGravity` | 001 |
| `ADD` | `O.R326` | 1 | Profile validation shall reject non-finite values, incompatible units and invalid physical ranges before replacing session state. | `src/orion/PhysicalProfile.cpp` | `physicalProfileProfileValidation` | `PhysicalProfileProfileValidation` | 001 |
| `ADD` | `O.R327` | 1 | Solvers shall synchronise internal time with each 60 Hz tick boundary without rounding event times to whole ticks. | `src/orion/PhysicalClock.cpp` | `physicalClockSubtick` | `PhysicalClockSubtick` | 001 |
| `ADD` | `O.R328` | 1 | Orion shall apply Earth defaults to worlds that lack profiles without changing saved data. | `src/orion/PhysicalProfile.cpp` | `physicalProfileLegacyLoad` | `PhysicalProfileLegacyLoad` | 001 |

### 2 · Conservation

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R339` | 2 | Orion shall conserve total mass within closed classical physical systems. | `src/orion/Conservation.cpp` | `conservationMass` | `ConservationMass` | 003 |
| `ADD` | `O.R340` | 2 | Orion shall conserve total energy within isolated physical systems. | `src/orion/Conservation.cpp` | `conservationEnergy` | `ConservationEnergy` | 003 |
| `ADD` | `O.R341` | 2 | Orion shall conserve linear momentum in the absence of external impulses. | `src/orion/Conservation.cpp` | `conservationMomentum` | `ConservationMomentum` | 003 |
| `ADD` | `O.R342` | 2 | Orion shall conserve angular momentum about a fixed inertial origin in the absence of external torque. | `src/orion/Conservation.cpp` | `conservationAngularBalance` | `ConservationAngularBalance` | 003 |
| `ADD` | `O.R343` | 2 | Orion shall conserve total electric charge within electrically isolated systems. | `src/orion/Conservation.cpp` | `conservationCharge` | `ConservationCharge` | 003 |
| `ADD` | `O.R344` | 2 | Orion shall account for energy and momentum carried by electromagnetic fields and propagating radiation. | `src/orion/Conservation.cpp` | `conservationRadiation` | `ConservationRadiation` | 003 |
| `ADD` | `O.R345` | 2 | Each physical system shall declare its supported energy stores. | `src/orion/Conservation.cpp` | `conservationStores` | `ConservationStores` | 003 |
| `ADD` | `O.R346` | 2 | Energy conversions shall debit the source and credit the destination by equal total amounts. | `src/orion/Conservation.cpp` | `conservationConversion` | `ConservationConversion` | 003 |
| `ADD` | `O.R347` | 2 | Dissipative processes shall account for transferred energy through declared physical mechanisms. | `src/orion/Conservation.cpp` | `conservationDissipation` | `ConservationDissipation` | 003 |
| `ADD` | `O.R348` | 2 | Orion shall prevent duplicate accounting of energy shared between interacting systems. | `src/orion/Conservation.cpp` | `conservationSharedEnergy` | `ConservationSharedEnergy` | 003 |
| `ADD` | `O.R349` | 2 | Each physical system shall declare its conservation boundary. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferBoundary` | `PhysicalTransferBoundary` | 003 |
| `ADD` | `O.R350` | 2 | Orion shall record imports and exports across each declared boundary. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferExternal` | `PhysicalTransferExternal` | 003 |
| `ADD` | `O.R351` | 2 | Internal transfers shall produce equal and opposite accounting entries. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferInternal` | `PhysicalTransferInternal` | 003 |
| `ADD` | `O.R352` | 2 | Orion shall preserve conserved quantities in transit until delivery or explicit boundary export. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferTransit` | `PhysicalTransferTransit` | 003 |
| `ADD` | `O.R353` | 2 | Loading or unloading scenery shall preserve the associated physical state. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferResidency` | `PhysicalTransferResidency` | 003 |
| `ADD` | `O.R354` | 2 | Each solver shall declare absolute and relative conservation tolerances in applicable SI units. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferLimits` | `PhysicalTransferLimits` | 003 |
| `ADD` | `O.R355` | 2 | Orion shall calculate conservation residuals at every committed physical update. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferResidual` | `PhysicalTransferResidual` | 003 |
| `ADD` | `O.R356` | 2 | Orion shall report conservation violations with the affected quantity, system, interval and residual. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferViolation` | `PhysicalTransferViolation` | 003 |
| `ADD` | `O.R357` | 2 | Orion shall reject non-finite physical results before publication. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferNonFinite` | `PhysicalTransferNonFinite` | 003 |
| `ADD` | `O.R358` | 2 | Orion shall retain the last valid physical state after a rejected update and permit recovery. | `src/orion/PhysicalTransfer.cpp` | `physicalTransferRetry` | `PhysicalTransferRetry` | 003 |

### 3 · Mechanics

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `MODIFY` | `O.R27` | 3 | Walker ascent and descent shall use profile gravity in physical sessions and 9.81 m/s² in legacy sessions. | `src/orion/Navigation.cpp` | `WalkerFall::advance` | `WalkerJump` | 004 |
| `ADD` | `O.R359` | 3 | Orion shall support static, kinematic and dynamic physical bodies. | `src/orion/RigidBody.cpp` | `rigidBodyModes` | `RigidBodyModes` | 004 |
| `ADD` | `O.R360` | 3 | Dynamic bodies shall possess positive finite mass. | `src/orion/RigidBody.cpp` | `rigidBodyPositiveMass` | `RigidBodyPositiveMass` | 004 |
| `ADD` | `O.R361` | 3 | Orion shall represent each rigid body's centre of mass and inertia tensor. | `src/orion/RigidBody.cpp` | `rigidBodyInertia` | `RigidBodyInertia` | 004 |
| `ADD` | `O.R362` | 3 | Orion shall support six degrees of freedom for unconstrained dynamic rigid bodies. | `src/orion/RigidBody.cpp` | `rigidBodyFreedom` | `RigidBodyFreedom` | 004 |
| `ADD` | `O.R363` | 3 | Orion shall reject physically invalid body properties before simulation. | `src/orion/RigidBody.cpp` | `rigidBodyBodyValidation` | `RigidBodyBodyValidation` | 004 |
| `ADD` | `O.R364` | 3 | Unconstrained bodies shall retain constant linear velocity when net force equals zero. | `src/orion/RigidBody.cpp` | `rigidBodyTranslation` | `RigidBodyTranslation` | 004 |
| `ADD` | `O.R365` | 3 | Orion shall calculate linear acceleration from resultant force and mass. | `src/orion/RigidBody.cpp` | `rigidBodyAcceleration` | `RigidBodyAcceleration` | 004 |
| `ADD` | `O.R366` | 3 | Orion shall calculate rotational motion from resultant torque and the inertia tensor. | `src/orion/RigidBody.cpp` | `rigidBodyRotation` | `RigidBodyRotation` | 004 |
| `ADD` | `O.R367` | 3 | Internal mechanical interactions shall apply equal and opposite forces. | `src/orion/RigidBody.cpp` | `rigidBodyReaction` | `RigidBodyReaction` | 004 |
| `ADD` | `O.R368` | 3 | Forces applied away from the centre of mass shall contribute torque. | `src/orion/RigidBody.cpp` | `rigidBodyMoment` | `RigidBodyMoment` | 004 |
| `ADD` | `O.R369` | 3 | Orion shall apply impulses as instantaneous changes in momentum. | `src/orion/RigidBody.cpp` | `rigidBodyImpulse` | `RigidBodyImpulse` | 004 |
| `ADD` | `O.R370` | 3 | Orion shall accumulate simultaneous forces before integrating each physical substep. | `src/orion/RigidBody.cpp` | `rigidBodySuperposition` | `RigidBodySuperposition` | 004 |
| `ADD` | `O.R371` | 3 | Orion shall support configurable uniform gravitational fields. | `src/orion/GravityField.cpp` | `gravityFieldUniform` | `GravityFieldUniform` | 004 |
| `ADD` | `O.R372` | 3 | Orion shall support Newtonian gravitational attraction between participating massive bodies. | `src/orion/GravityField.cpp` | `gravityFieldAttraction` | `GravityFieldAttraction` | 004 |
| `ADD` | `O.R373` | 3 | Gravitational calculations shall use the shared universal gravitational constant. | `src/orion/GravityField.cpp` | `gravityFieldUniversalG` | `GravityFieldUniversalG` | 004 |
| `ADD` | `O.R374` | 3 | Orion shall prevent duplicate gravitational contributions from equivalent sources. | `src/orion/GravityField.cpp` | `gravityFieldDuplicateGravity` | `GravityFieldDuplicateGravity` | 004 |
| `ADD` | `O.R375` | 3 | Orion shall account for gravitational potential energy consistently with the selected gravitational model. | `src/orion/GravityField.cpp` | `gravityFieldPotential` | `GravityFieldPotential` | 004 |
| `ADD` | `O.R376` | 3 | Orion shall detect contacts between supported three-dimensional collision geometries. | `src/orion/ContactSolver.cpp` | `contactSolverOverlap` | `ContactSolverOverlap` | 006 |
| `ADD` | `O.R377` | 3 | Orion shall detect intervening impacts during motion within a simulation step. | `src/orion/ContactSolver.cpp` | `contactSolverSweep` | `ContactSolverSweep` | 006 |
| `ADD` | `O.R378` | 3 | Orion shall resolve collision impulses using relative contact velocity and effective mass. | `src/orion/ContactSolver.cpp` | `contactSolverEffectiveMass` | `ContactSolverEffectiveMass` | 006 |
| `ADD` | `O.R379` | 3 | Orion shall apply material-dependent restitution during normal collision response. | `src/orion/ContactSolver.cpp` | `contactSolverRestitution` | `ContactSolverRestitution` | 006 |
| `ADD` | `O.R380` | 3 | Orion shall distinguish static friction from kinetic friction. | `src/orion/ContactSolver.cpp` | `contactSolverFrictionModes` | `ContactSolverFrictionModes` | 006 |
| `ADD` | `O.R381` | 3 | Tangential contact forces shall respect the applicable Coulomb friction limit. | `src/orion/ContactSolver.cpp` | `contactSolverCoulomb` | `ContactSolverCoulomb` | 006 |
| `ADD` | `O.R382` | 3 | Orion shall support stable resting contacts within declared numerical tolerances. | `src/orion/ContactSolver.cpp` | `contactSolverRest` | `ContactSolverRest` | 006 |
| `ADD` | `O.R383` | 3 | Collision resolution shall account for dissipated mechanical energy through declared transfers. | `src/orion/ContactSolver.cpp` | `contactSolverImpactLoss` | `ContactSolverImpactLoss` | 006 |
| `ADD` | `O.R384` | 3 | Orion shall support fixed, hinged, sliding and ball-and-socket constraints. | `src/orion/JointSolver.cpp` | `jointSolverJoints` | `JointSolverJoints` | 006 |
| `ADD` | `O.R385` | 3 | Orion shall calculate elastic restoring forces from displacement and stiffness. | `src/orion/JointSolver.cpp` | `jointSolverSpring` | `JointSolverSpring` | 006 |
| `ADD` | `O.R386` | 3 | Orion shall calculate damping forces from relative motion and damping coefficients. | `src/orion/JointSolver.cpp` | `jointSolverDamper` | `JointSolverDamper` | 006 |
| `ADD` | `O.R387` | 3 | Orion shall account for mechanical work performed by externally driven constraints. | `src/orion/JointSolver.cpp` | `jointSolverActuator` | `JointSolverActuator` | 006 |
| `ADD` | `O.R388` | 3 | Orion shall reject unresolved constraint updates that exceed declared physical tolerances. | `src/orion/JointSolver.cpp` | `jointSolverJointFailure` | `JointSolverJointFailure` | 006 |

### 4 · Materials and heat

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R389` | 4 | Orion shall maintain reusable physical material definitions independently of visual materials. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialDefinitions` | `PhysicalMaterialDefinitions` | 005 |
| `ADD` | `O.R390` | 4 | Material definitions shall express physical properties using dimensionally validated SI quantities. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialUnits` | `PhysicalMaterialUnits` | 005 |
| `ADD` | `O.R391` | 4 | Orion shall evaluate material properties against their declared environmental dependencies. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialDependencies` | `PhysicalMaterialDependencies` | 005 |
| `ADD` | `O.R392` | 4 | Material definitions shall record property provenance, applicable ranges and uncertainty where available. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialProvenance` | `PhysicalMaterialProvenance` | 005 |
| `ADD` | `O.R393` | 4 | Orion shall reject invalid material properties and unsupported extrapolation before simulation. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialExtrapolation` | `PhysicalMaterialExtrapolation` | 005 |
| `ADD` | `O.R394` | 4 | Orion shall calculate elastic deformation from applied loads, geometry and material properties. | `src/orion/SolidResponse.cpp` | `solidResponseElastic` | `SolidResponseElastic` | 008 |
| `ADD` | `O.R395` | 4 | Orion shall retain permanent deformation when the applicable material yield criterion is exceeded. | `src/orion/SolidResponse.cpp` | `solidResponseYield` | `SolidResponseYield` | 008 |
| `ADD` | `O.R396` | 4 | Orion shall support material-dependent fracture criteria and structural separation. | `src/orion/SolidResponse.cpp` | `solidResponseFracture` | `SolidResponseFracture` | 008 |
| `ADD` | `O.R397` | 4 | Fracture events shall preserve mass, momentum and total energy within declared tolerances. | `src/orion/SolidResponse.cpp` | `solidResponseFragments` | `SolidResponseFragments` | 008 |
| `ADD` | `O.R398` | 4 | Orion shall accumulate material fatigue from repeated loading using the selected fatigue model. | `src/orion/SolidResponse.cpp` | `solidResponseFatigue` | `SolidResponseFatigue` | 008 |
| `ADD` | `O.R399` | 4 | Orion shall represent absolute temperature in kelvin. | `src/orion/ThermalState.cpp` | `thermalStateKelvin` | `ThermalStateKelvin` | 007 |
| `ADD` | `O.R400` | 4 | Orion shall calculate internal energy changes from heat transfer, mechanical work and material exchange. | `src/orion/ThermalState.cpp` | `thermalStateFirstLaw` | `ThermalStateFirstLaw` | 007 |
| `ADD` | `O.R401` | 4 | Orion shall enforce non-decreasing total entropy within isolated thermodynamic systems, subject to declared numerical tolerances. | `src/orion/ThermalState.cpp` | `thermalStateEntropy` | `ThermalStateEntropy` | 007 |
| `ADD` | `O.R402` | 4 | Orion shall calculate thermal expansion and contraction using material-specific properties. | `src/orion/ThermalState.cpp` | `thermalStateExpansion` | `ThermalStateExpansion` | 007 |
| `ADD` | `O.R403` | 4 | Orion shall calculate conductive heat transfer from thermal conductivity and spatial temperature gradients. | `src/orion/ThermalState.cpp` | `thermalStateConduction` | `ThermalStateConduction` | 007 |
| `ADD` | `O.R404` | 4 | Orion shall calculate convective heat transfer between surfaces and surrounding fluids. | `src/orion/ThermalState.cpp` | `thermalStateConvection` | `ThermalStateConvection` | 007 |
| `ADD` | `O.R405` | 4 | Orion shall calculate thermal radiation exchanges using absolute temperatures and radiative material properties. | `src/orion/ThermalState.cpp` | `thermalStateEmission` | `ThermalStateEmission` | 007 |
| `ADD` | `O.R406` | 4 | Orion shall determine supported equilibrium phases from material composition, pressure and thermodynamic state. | `src/orion/ThermalState.cpp` | `thermalStatePhaseEquilibrium` | `ThermalStatePhaseEquilibrium` | 007 |
| `ADD` | `O.R407` | 4 | Orion shall account for latent heat during physical phase transitions. | `src/orion/ThermalState.cpp` | `thermalStateLatentHeat` | `ThermalStateLatentHeat` | 007 |
| `ADD` | `O.R408` | 4 | Phase transitions shall preserve mass and total energy within declared tolerances. | `src/orion/ThermalState.cpp` | `thermalStatePhaseBalance` | `ThermalStatePhaseBalance` | 007 |
| `ADD` | `O.R409` | 4 | Orion shall represent chemical substances using defined compositions and physical properties. | `src/orion/ChemicalState.cpp` | `chemicalStateSpecies` | `ChemicalStateSpecies` | 008 |
| `ADD` | `O.R410` | 4 | Chemical reactions shall conserve elemental composition and electric charge. | `src/orion/ChemicalState.cpp` | `chemicalStateStoichiometry` | `ChemicalStateStoichiometry` | 008 |
| `ADD` | `O.R411` | 4 | Orion shall account for energy absorbed or released during chemical reactions. | `src/orion/ChemicalState.cpp` | `chemicalStateEnthalpy` | `ChemicalStateEnthalpy` | 008 |
| `ADD` | `O.R412` | 4 | Orion shall calculate reaction rates using the applicable environmental conditions and reaction model. | `src/orion/ChemicalState.cpp` | `chemicalStateRates` | `ChemicalStateRates` | 008 |
| `ADD` | `O.R413` | 4 | Combustion shall consume available fuel and oxidiser according to the selected reaction model. | `src/orion/ChemicalState.cpp` | `chemicalStateCombustion` | `ChemicalStateCombustion` | 008 |
| `ADD` | `O.R414` | 4 | Combustion shall transfer reaction products and released energy into participating physical systems. | `src/orion/ChemicalState.cpp` | `chemicalStateProducts` | `ChemicalStateProducts` | 008 |
| `ADD` | `O.R415` | 4 | Orion shall calculate corrosion using material susceptibility and environmental exposure. | `src/orion/MaterialAgeing.cpp` | `materialAgeingCorrosion` | `MaterialAgeingCorrosion` | 008 |
| `ADD` | `O.R416` | 4 | Orion shall model moisture absorption and release by applicable materials. | `src/orion/MaterialAgeing.cpp` | `materialAgeingSorption` | `MaterialAgeingSorption` | 008 |
| `ADD` | `O.R417` | 4 | Orion shall accumulate weathering, erosion and freeze-thaw damage using material-specific models. | `src/orion/MaterialAgeing.cpp` | `materialAgeingWeathering` | `MaterialAgeingWeathering` | 008 |
| `ADD` | `O.R418` | 4 | Material degradation shall update affected physical properties while preserving conservation balances. | `src/orion/MaterialAgeing.cpp` | `materialAgeingAgeingBalance` | `MaterialAgeingAgeingBalance` | 008 |

### 5 · Fluids and atmosphere

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R419` | 5 | Orion shall represent fluid density, pressure, velocity, temperature and composition. | `src/orion/FluidState.cpp` | `fluidStateVariables` | `FluidStateVariables` | 009 |
| `ADD` | `O.R420` | 5 | Fluid solvers shall conserve mass across participating control volumes. | `src/orion/FluidState.cpp` | `fluidStateContinuity` | `FluidStateContinuity` | 009 |
| `ADD` | `O.R421` | 5 | Fluid solvers shall account for momentum transfers through pressure, viscosity and external forces. | `src/orion/FluidState.cpp` | `fluidStateMomentum` | `FluidStateMomentum` | 009 |
| `ADD` | `O.R422` | 5 | Fluid solvers shall account for internal, kinetic and gravitational energy transfers. | `src/orion/FluidState.cpp` | `fluidStateEnergy` | `FluidStateEnergy` | 009 |
| `ADD` | `O.R423` | 5 | Orion shall support compressible and incompressible fluid models. | `src/orion/FluidState.cpp` | `fluidStateCompressibility` | `FluidStateCompressibility` | 009 |
| `ADD` | `O.R424` | 5 | Orion shall determine fluid properties from applicable equations of state and material definitions. | `src/orion/FluidState.cpp` | `fluidStateStateLaw` | `FluidStateStateLaw` | 009 |
| `ADD` | `O.R425` | 5 | Orion shall calculate hydrostatic pressure from fluid density, elevation and gravitational acceleration. | `src/orion/Immersion.cpp` | `immersionHead` | `ImmersionHead` | 009 |
| `ADD` | `O.R426` | 5 | Orion shall calculate buoyancy from displaced fluid weight. | `src/orion/Immersion.cpp` | `immersionBuoyancy` | `ImmersionBuoyancy` | 009 |
| `ADD` | `O.R427` | 5 | Orion shall apply buoyancy forces through the centre of buoyancy. | `src/orion/Immersion.cpp` | `immersionFloatMoment` | `ImmersionFloatMoment` | 009 |
| `ADD` | `O.R428` | 5 | Orion shall account for fluid displacement caused by immersed physical bodies. | `src/orion/Immersion.cpp` | `immersionDisplacement` | `ImmersionDisplacement` | 009 |
| `ADD` | `O.R429` | 5 | Orion shall calculate free-surface water movement across connected terrain and channel volumes. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowFreeSurface` | `SurfaceFlowFreeSurface` | 009 |
| `ADD` | `O.R430` | 5 | Orion shall support wetting and drying of initially dry or submerged terrain. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowShoreline` | `SurfaceFlowShoreline` | 009 |
| `ADD` | `O.R431` | 5 | Orion shall calculate fluid resistance using relative motion and applicable material properties. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowDrag` | `SurfaceFlowDrag` | 009 |
| `ADD` | `O.R432` | 5 | Orion shall represent surface waves and their interactions with supported boundaries. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowWaves` | `SurfaceFlowWaves` | 009 |
| `ADD` | `O.R433` | 5 | Orion shall model unresolved turbulent momentum and energy transfers through declared approximations. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowTurbulence` | `SurfaceFlowTurbulence` | 009 |
| `ADD` | `O.R434` | 5 | Orion shall exchange equal and opposite interaction forces between fluids and dynamic solid bodies. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowCoupling` | `SurfaceFlowCoupling` | 009 |
| `ADD` | `O.R435` | 5 | Orion shall represent spatially varying atmospheric pressure, density, temperature and humidity. | `src/orion/Atmosphere.cpp` | `atmosphereAirState` | `AtmosphereAirState` | 010 |
| `ADD` | `O.R436` | 5 | Orion shall calculate atmospheric motion from pressure gradients, gravity and applicable external forces. | `src/orion/Atmosphere.cpp` | `atmosphereWind` | `AtmosphereWind` | 010 |
| `ADD` | `O.R437` | 5 | Orion shall account for atmospheric buoyancy arising from density differences. | `src/orion/Atmosphere.cpp` | `atmosphereConvection` | `AtmosphereConvection` | 010 |
| `ADD` | `O.R438` | 5 | Orion shall calculate wind interaction with terrain, vegetation, structures and dynamic bodies. | `src/orion/Atmosphere.cpp` | `atmosphereShelter` | `AtmosphereShelter` | 010 |
| `ADD` | `O.R439` | 5 | Orion shall transport atmospheric heat, moisture and participating chemical species. | `src/orion/Atmosphere.cpp` | `atmosphereTransport` | `AtmosphereTransport` | 010 |
| `ADD` | `O.R440` | 5 | Orion shall support atmospheric boundary conditions supplied by environmental profiles or time-dependent observations. | `src/orion/Atmosphere.cpp` | `atmosphereForcing` | `AtmosphereForcing` | 010 |
| `ADD` | `O.R441` | 5 | Orion shall transfer evaporated water and associated energy into the atmosphere. | `src/orion/WaterCycle.cpp` | `waterCycleEvaporation` | `WaterCycleEvaporation` | 010 |
| `ADD` | `O.R442` | 5 | Orion shall calculate condensation using local thermodynamic conditions and available water vapour. | `src/orion/WaterCycle.cpp` | `waterCycleCondensation` | `WaterCycleCondensation` | 010 |
| `ADD` | `O.R443` | 5 | Orion shall support precipitation as liquid water, snow and hail. | `src/orion/WaterCycle.cpp` | `waterCyclePrecipitation` | `WaterCyclePrecipitation` | 010 |
| `ADD` | `O.R444` | 5 | Orion shall calculate infiltration and subsurface water movement using applicable ground properties. | `src/orion/WaterCycle.cpp` | `waterCycleInfiltration` | `WaterCycleInfiltration` | 010 |
| `ADD` | `O.R445` | 5 | Orion shall account for vegetation interception, uptake and transpiration. | `src/orion/WaterCycle.cpp` | `waterCycleVegetation` | `WaterCycleVegetation` | 010 |
| `ADD` | `O.R446` | 5 | Orion shall preserve water mass across atmospheric, surface, subsurface and infrastructure transfers. | `src/orion/WaterCycle.cpp` | `waterCycleBalance` | `WaterCycleBalance` | 010 |
| `ADD` | `O.R447` | 5 | Orion shall calculate sediment entrainment, transport and deposition using local flow conditions and material properties. | `src/orion/WaterCycle.cpp` | `waterCycleSediment` | `WaterCycleSediment` | 010 |
| `ADD` | `O.R448` | 5 | Terrain erosion and deposition shall preserve participating material mass across geometry changes. | `src/orion/WaterCycle.cpp` | `waterCycleBedChange` | `WaterCycleBedChange` | 010 |
| `ADD` | `O.R449` | 5 | Orion shall calculate acoustic propagation speed from the participating medium's physical properties. | `src/orion/AcousticField.cpp` | `acousticFieldSpeed` | `AcousticFieldSpeed` | 011 |
| `ADD` | `O.R450` | 5 | Orion shall account for acoustic propagation delay between sources and receivers. | `src/orion/AcousticField.cpp` | `acousticFieldDelay` | `AcousticFieldDelay` | 011 |
| `ADD` | `O.R451` | 5 | Orion shall support acoustic reflection, absorption, transmission and diffraction. | `src/orion/AcousticField.cpp` | `acousticFieldPaths` | `AcousticFieldPaths` | 011 |
| `ADD` | `O.R452` | 5 | Orion shall calculate Doppler shifts from relative motion through the propagation medium. | `src/orion/AcousticField.cpp` | `acousticFieldDoppler` | `AcousticFieldDoppler` | 011 |
| `ADD` | `O.R453` | 5 | Orion shall account for acoustic energy generation, transport and dissipation. | `src/orion/AcousticField.cpp` | `acousticFieldEnergy` | `AcousticFieldEnergy` | 011 |
| `ADD` | `O.R454` | 5 | Orion shall represent planetary rotation using a configurable angular velocity and rotation axis. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameSpin` | `PlanetaryFrameSpin` | 010 |
| `ADD` | `O.R455` | 5 | Orion shall calculate Coriolis acceleration within rotating reference frames. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameCoriolis` | `PlanetaryFrameCoriolis` | 010 |
| `ADD` | `O.R456` | 5 | Orion shall account for centrifugal acceleration without duplicating effective gravitational contributions. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameCentrifugal` | `PlanetaryFrameCentrifugal` | 010 |
| `ADD` | `O.R457` | 5 | Orion shall calculate solar exposure from geographical position, planetary orientation and simulation time. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameSun` | `PlanetaryFrameSun` | 010 |
| `ADD` | `O.R458` | 5 | Orion shall support seasonal and large-scale atmospheric circulation boundary conditions. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameSeasons` | `PlanetaryFrameSeasons` | 010 |

### 6 · Electromagnetism

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R459` | 6 | Orion shall represent electric and magnetic fields using dimensionally validated SI quantities. | `src/orion/MaxwellField.cpp` | `maxwellFieldComponents` | `MaxwellFieldComponents` | 012 |
| `ADD` | `O.R460` | 6 | Orion shall represent free electric charge and current density. | `src/orion/MaxwellField.cpp` | `maxwellFieldSources` | `MaxwellFieldSources` | 012 |
| `ADD` | `O.R461` | 6 | Electromagnetic solvers shall enforce charge continuity within declared numerical tolerances. | `src/orion/MaxwellField.cpp` | `maxwellFieldContinuity` | `MaxwellFieldContinuity` | 012 |
| `ADD` | `O.R462` | 6 | Orion shall calculate electric fields generated by supported charge distributions. | `src/orion/MaxwellField.cpp` | `maxwellFieldElectric` | `MaxwellFieldElectric` | 012 |
| `ADD` | `O.R463` | 6 | Orion shall calculate magnetic fields generated by supported current distributions. | `src/orion/MaxwellField.cpp` | `maxwellFieldMagnetic` | `MaxwellFieldMagnetic` | 012 |
| `ADD` | `O.R464` | 6 | Orion shall enforce magnetic flux continuity within declared numerical tolerances. | `src/orion/MaxwellField.cpp` | `maxwellFieldFlux` | `MaxwellFieldFlux` | 012 |
| `ADD` | `O.R465` | 6 | Orion shall calculate electromagnetic induction from time-varying magnetic flux. | `src/orion/MaxwellField.cpp` | `maxwellFieldInduction` | `MaxwellFieldInduction` | 012 |
| `ADD` | `O.R466` | 6 | Full-wave solvers shall include displacement current in electromagnetic field evolution. | `src/orion/MaxwellField.cpp` | `maxwellFieldDisplacement` | `MaxwellFieldDisplacement` | 012 |
| `ADD` | `O.R467` | 6 | Orion shall calculate Lorentz forces on participating moving charges. | `src/orion/FieldExchange.cpp` | `fieldExchangeLorentz` | `FieldExchangeLorentz` | 012 |
| `ADD` | `O.R468` | 6 | Orion shall calculate electromagnetic forces and torques on supported material bodies. | `src/orion/FieldExchange.cpp` | `fieldExchangeTorque` | `FieldExchangeTorque` | 012 |
| `ADD` | `O.R469` | 6 | Orion shall account for mechanical work exchanged between electromagnetic fields and physical bodies. | `src/orion/FieldExchange.cpp` | `fieldExchangeWork` | `FieldExchangeWork` | 012 |
| `ADD` | `O.R470` | 6 | Orion shall account for electromagnetic field momentum during interactions with matter. | `src/orion/FieldExchange.cpp` | `fieldExchangeMomentum` | `FieldExchangeMomentum` | 012 |
| `ADD` | `O.R471` | 6 | Orion shall represent electrical networks through explicitly connected nodes and components. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkTopology` | `CircuitNetworkTopology` | 013 |
| `ADD` | `O.R472` | 6 | Circuit solvers shall enforce current conservation at electrical junctions. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkJunction` | `CircuitNetworkJunction` | 013 |
| `ADD` | `O.R473` | 6 | Circuit solvers shall enforce voltage relationships consistent with applied sources and electromagnetic induction. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkVoltage` | `CircuitNetworkVoltage` | 013 |
| `ADD` | `O.R474` | 6 | Orion shall support resistors, capacitors, inductors and controlled switching components. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkDevices` | `CircuitNetworkDevices` | 013 |
| `ADD` | `O.R475` | 6 | Orion shall support direct-current and alternating-current electrical networks. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkSupply` | `CircuitNetworkSupply` | 013 |
| `ADD` | `O.R476` | 6 | Orion shall support single-phase and three-phase alternating-current systems. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkPhases` | `CircuitNetworkPhases` | 013 |
| `ADD` | `O.R477` | 6 | Orion shall account for real, reactive and apparent power in applicable alternating-current models. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkPower` | `CircuitNetworkPower` | 013 |
| `ADD` | `O.R478` | 6 | Orion shall convert resistive electrical losses into thermal energy. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkHeating` | `CircuitNetworkHeating` | 013 |
| `ADD` | `O.R479` | 6 | Orion shall model electrical energy conversion in supported generators, transformers and motors. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkConversion` | `CircuitNetworkConversion` | 013 |
| `ADD` | `O.R480` | 6 | Orion shall support electrical protection devices with explicit operating characteristics. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkProtection` | `CircuitNetworkProtection` | 013 |
| `ADD` | `O.R481` | 6 | Orion shall support propagating electromagnetic waves with finite propagation speed. | `src/orion/WavePropagation.cpp` | `wavePropagationPropagation` | `WavePropagationPropagation` | 014 |
| `ADD` | `O.R482` | 6 | Orion shall calculate propagation delay through supported media. | `src/orion/WavePropagation.cpp` | `wavePropagationDelay` | `WavePropagationDelay` | 014 |
| `ADD` | `O.R483` | 6 | Orion shall represent electromagnetic wave amplitude, frequency, phase and polarisation. | `src/orion/WavePropagation.cpp` | `wavePropagationPolarisation` | `WavePropagationPolarisation` | 014 |
| `ADD` | `O.R484` | 6 | Orion shall calculate electromagnetic reflection and transmission across supported material boundaries. | `src/orion/WavePropagation.cpp` | `wavePropagationInterface` | `WavePropagationInterface` | 014 |
| `ADD` | `O.R485` | 6 | Orion shall calculate refraction using applicable frequency-dependent material properties. | `src/orion/WavePropagation.cpp` | `wavePropagationRefraction` | `WavePropagationRefraction` | 014 |
| `ADD` | `O.R486` | 6 | Orion shall support electromagnetic diffraction around obstacles and apertures. | `src/orion/WavePropagation.cpp` | `wavePropagationDiffraction` | `WavePropagationDiffraction` | 014 |
| `ADD` | `O.R487` | 6 | Orion shall support constructive and destructive interference between coherent waves. | `src/orion/WavePropagation.cpp` | `wavePropagationInterference` | `WavePropagationInterference` | 014 |
| `ADD` | `O.R488` | 6 | Orion shall calculate electromagnetic absorption and associated material energy transfers. | `src/orion/WavePropagation.cpp` | `wavePropagationAbsorption` | `WavePropagationAbsorption` | 014 |
| `ADD` | `O.R489` | 6 | Orion shall calculate electromagnetic Doppler shifts using the selected propagation model. | `src/orion/WavePropagation.cpp` | `wavePropagationDoppler` | `WavePropagationDoppler` | 014 |
| `ADD` | `O.R490` | 6 | Orion shall support frequency-dependent dispersion and attenuation within declared material ranges. | `src/orion/WavePropagation.cpp` | `wavePropagationDispersion` | `WavePropagationDispersion` | 014 |
| `ADD` | `O.R491` | 6 | Orion shall represent optical radiation using spectral or documented spectral approximation models. | `src/orion/SpectralTransport.cpp` | `spectralTransportSpectrum` | `SpectralTransportSpectrum` | 014 |
| `ADD` | `O.R492` | 6 | Orion shall account for optical energy during reflection, transmission and absorption. | `src/orion/SpectralTransport.cpp` | `spectralTransportBalance` | `SpectralTransportBalance` | 014 |
| `ADD` | `O.R493` | 6 | Orion shall calculate supported atmospheric scattering from participating material properties. | `src/orion/SpectralTransport.cpp` | `spectralTransportScattering` | `SpectralTransportScattering` | 014 |
| `ADD` | `O.R494` | 6 | Orion shall couple absorbed optical radiation to the thermodynamic energy balance. | `src/orion/SpectralTransport.cpp` | `spectralTransportHeating` | `SpectralTransportHeating` | 014 |
| `ADD` | `O.R495` | 6 | Orion shall prevent duplicate energy accounting between optical, electromagnetic and thermal radiation models. | `src/orion/SpectralTransport.cpp` | `spectralTransportOwnership` | `SpectralTransportOwnership` | 014 |
| `ADD` | `O.R496` | 6 | Orion shall account for electromagnetic energy stored in supported fields and materials. | `src/orion/FieldExchange.cpp` | `fieldExchangeStorage` | `FieldExchangeStorage` | 012 |
| `ADD` | `O.R497` | 6 | Orion shall account for electromagnetic energy crossing simulation boundaries. | `src/orion/FieldExchange.cpp` | `fieldExchangeBoundary` | `FieldExchangeBoundary` | 012 |
| `ADD` | `O.R498` | 6 | Orion shall reject electromagnetic updates that violate applicable conservation tolerances. | `src/orion/FieldExchange.cpp` | `fieldExchangeRejection` | `FieldExchangeRejection` | 012 |
| `ADD` | `O.R499` | 6 | Orion shall support geographically and temporally varying planetary magnetic fields. | `src/orion/Geomagnetism.cpp` | `geomagnetismPlanet` | `GeomagnetismPlanet` | 015 |
| `ADD` | `O.R500` | 6 | Orion shall calculate magnetic declination and inclination from the selected geomagnetic model. | `src/orion/Geomagnetism.cpp` | `geomagnetismDeclination` | `GeomagnetismDeclination` | 015 |
| `ADD` | `O.R501` | 6 | Orion shall calculate magnetic compass orientation from the local resultant magnetic field. | `src/orion/Geomagnetism.cpp` | `geomagnetismCompass` | `GeomagnetismCompass` | 015 |
| `ADD` | `O.R502` | 6 | Orion shall account for local magnetic disturbances from participating materials and electrical equipment. | `src/orion/Geomagnetism.cpp` | `geomagnetismDisturbance` | `GeomagnetismDisturbance` | 015 |
| `ADD` | `O.R503` | 6 | Orion shall represent atmospheric charge separation and associated electric fields. | `src/orion/AtmosphericCharge.cpp` | `atmosphericChargeSeparation` | `AtmosphericChargeSeparation` | 015 |
| `ADD` | `O.R504` | 6 | Orion shall support electrical discharge through applicable atmospheric breakdown models. | `src/orion/AtmosphericCharge.cpp` | `atmosphericChargeBreakdown` | `AtmosphericChargeBreakdown` | 015 |
| `ADD` | `O.R505` | 6 | Electrical discharges shall account for energy transferred into heating, radiation and mechanical disturbances. | `src/orion/AtmosphericCharge.cpp` | `atmosphericChargeEnergy` | `AtmosphericChargeEnergy` | 015 |
| `ADD` | `O.R506` | 6 | Lightning events shall generate corresponding optical and acoustic signals with independent propagation delays. | `src/orion/AtmosphericCharge.cpp` | `atmosphericChargeThunder` | `AtmosphericChargeThunder` | 015 |
| `ADD` | `O.R507` | 6 | Orion shall support temperature-dependent semiconductor device models. | `src/orion/Semiconductor.cpp` | `semiconductorTemperature` | `SemiconductorTemperature` | 015 |
| `ADD` | `O.R508` | 6 | Orion shall support diode and transistor behaviour within declared operating ranges. | `src/orion/Semiconductor.cpp` | `semiconductorJunction` | `SemiconductorJunction` | 015 |
| `ADD` | `O.R509` | 6 | Orion shall calculate photovoltaic energy conversion from incident radiation and device characteristics. | `src/orion/Semiconductor.cpp` | `semiconductorPhotovoltaic` | `SemiconductorPhotovoltaic` | 015 |
| `ADD` | `O.R510` | 6 | Semiconductor devices shall account for electrical losses and associated thermal transfers. | `src/orion/Semiconductor.cpp` | `semiconductorLoss` | `SemiconductorLoss` | 015 |

### 7 · Chepstow integration

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `MODIFY` | `R.R21` | 7 | Legacy sessions shall retain the preset cycle while coupled sessions use the selected weather source for surface and shelter effects. | `Chepstow.cpp` | `WeatherCycle` | `LocalWeather` | 020 |
| `MODIFY` | `R.R25` | 7 | The Wye shall follow boundary forcing in coupled sessions and the illustrative 240 s cycle in legacy sessions. | `Wye.cpp` | `surfaceStage` | `TidalWye` | 021 |
| `MODIFY` | `R.R26` | 7 | Coupled effects shall use resolved currents while legacy effects retain the 0.24 m/s visual limit. | `Wye.cpp` | `currentSample` | `RiverActivity` | 021 |
| `MODIFY` | `R.R28` | 7 | Ground movement shall limit the 30 m/s² acceleration and braking demand by available traction in physical sessions. | `Chepstow.cpp` | `groundAcceleration` | `PlayerMovement` | 019 |
| `MODIFY` | `R.R53` | 7 | Residents shall use simulated `UK` civil time in coupled sessions and current `UK` civil time on legacy startup or resume. | `Chepstow.cpp` | `Traffic::update` | `Residents` | 017 |
| `MODIFY` | `R.R335` | 7 | Each successful paused step shall publish one synchronous coupled tick or one legacy town interval, completing pending legacy work first. | `WaterTown.cpp` | `publishInterval` | `TownSessions` | 021 |
| `MODIFY` | `R.R348` | 7 | Town water shall retain legacy batching by default and advance synchronously by 1/60 s per coupled physics tick. | `WaterTown.cpp` | `TownPlay::advance` | `TownCadence` | 021 |
| `ADD` | `R.R351` | 7 | Resolution shall initialise Orion with an Earth environmental profile for Chepstow. | `ChepstowEarth.cpp` | `chepstowEarthEarth` | `ChepstowEarthEarth` | 017 |
| `ADD` | `R.R352` | 7 | Resolution shall preserve the existing metre-scale geographical coordinate system throughout physical calculations. | `ChepstowEarth.cpp` | `chepstowEarthScale` | `ChepstowEarthScale` | 017 |
| `ADD` | `R.R353` | 7 | Resolution shall derive geographical positions from the established survey projection. | `ChepstowEarth.cpp` | `chepstowEarthProjection` | `ChepstowEarthProjection` | 017 |
| `ADD` | `R.R354` | 7 | Resolution shall transform planetary field vectors into the local world coordinate system. | `ChepstowEarth.cpp` | `chepstowEarthVectors` | `ChepstowEarthVectors` | 017 |
| `ADD` | `R.R355` | 7 | Resolution shall preserve the declared elevation datum across participating physical systems. | `ChepstowEarth.cpp` | `chepstowEarthDatum` | `ChepstowEarthDatum` | 017 |
| `ADD` | `R.R356` | 7 | Resolution shall maintain a shared physical epoch for participating world systems. | `ChepstowClock.cpp` | `chepstowClockEpoch` | `ChepstowClockEpoch` | 017 |
| `ADD` | `R.R357` | 7 | Resolution shall synchronise participating simulation systems at Orion's fixed tick boundaries. | `ChepstowClock.cpp` | `chepstowClockSync` | `ChepstowClockSync` | 017 |
| `ADD` | `R.R358` | 7 | Pausing shall suspend physical progression without accumulating deferred physical changes. | `ChepstowClock.cpp` | `chepstowClockPause` | `ChepstowClockPause` | 017 |
| `ADD` | `R.R359` | 7 | Manual stepping shall advance participating systems by one coordinated physical tick. | `ChepstowClock.cpp` | `chepstowClockManual` | `ChepstowClockManual` | 017 |
| `ADD` | `R.R360` | 7 | Time acceleration shall advance participating physical processes consistently with elapsed physical time. | `ChepstowClock.cpp` | `chepstowClockRate` | `ChepstowClockRate` | 017 |
| `ADD` | `R.R361` | 7 | Resolution shall preserve the selected environmental epoch during geographical travel. | `ChepstowClock.cpp` | `chepstowClockTravel` | `ChepstowClockTravel` | 017 |
| `ADD` | `R.R362` | 7 | Resolution shall associate participating survey features with Orion physical material definitions. | `SurveySubstance.cpp` | `surveySubstanceAssignment` | `SurveySubstanceAssignment` | 018 |
| `ADD` | `R.R363` | 7 | Resolution shall prioritise documented material evidence over inferred material assignments. | `SurveySubstance.cpp` | `surveySubstanceEvidence` | `SurveySubstanceEvidence` | 018 |
| `ADD` | `R.R364` | 7 | Resolution shall identify estimated material properties and their supporting assumptions. | `SurveySubstance.cpp` | `surveySubstanceEstimates` | `SurveySubstanceEstimates` | 018 |
| `ADD` | `R.R365` | 7 | Resolution shall preserve physical material identity across rendering detail changes. | `SurveySubstance.cpp` | `surveySubstanceIdentity` | `SurveySubstanceIdentity` | 018 |
| `ADD` | `R.R366` | 7 | Resolution shall retain simulation-induced material changes independently of authored survey assets. | `SurveySubstance.cpp` | `surveySubstanceSeparation` | `SurveySubstanceSeparation` | 018 |
| `ADD` | `R.R367` | 7 | Resolution shall construct physical boundaries from validated survey geometry and declared reconstruction assumptions. | `PhysicalSurvey.cpp` | `physicalSurveyBoundary` | `PhysicalSurveyBoundary` | 018 |
| `ADD` | `R.R368` | 7 | Resolution shall preserve distinct physical levels for bridges, tunnels, underpasses and surrounding terrain. | `PhysicalSurvey.cpp` | `physicalSurveyLevels` | `PhysicalSurveyLevels` | 018 |
| `ADD` | `R.R369` | 7 | Resolution shall maintain physical interaction with terrain independently of visible mesh resolution. | `PhysicalSurvey.cpp` | `physicalSurveySupport` | `PhysicalSurveySupport` | 018 |
| `ADD` | `R.R370` | 7 | Resolution shall apply supported environmental loads to participating structures. | `PhysicalSurvey.cpp` | `physicalSurveyLoad` | `PhysicalSurveyLoad` | 018 |
| `ADD` | `R.R371` | 7 | Resolution shall activate structural deformation only for features with sufficient physical model information. | `PhysicalSurvey.cpp` | `physicalSurveyDeformation` | `PhysicalSurveyDeformation` | 018 |
| `ADD` | `R.R372` | 7 | Resolution shall supply shared environmental and material properties to participating pedestrian and vehicle models. | `PhysicalTravel.cpp` | `physicalTravelInputs` | `PhysicalTravelInputs` | 019 |
| `ADD` | `R.R373` | 7 | Resolution shall calculate available surface traction from participating contact materials and environmental conditions. | `PhysicalTravel.cpp` | `physicalTravelGrip` | `PhysicalTravelGrip` | 019 |
| `ADD` | `R.R374` | 7 | Resolution shall exchange mechanical and thermal energy between participating vehicles and their surroundings. | `PhysicalTravel.cpp` | `physicalTravelHeat` | `PhysicalTravelHeat` | 019 |
| `ADD` | `R.R375` | 7 | Resolution shall support movable physical objects using Orion's dynamic body capabilities. | `PhysicalTravel.cpp` | `physicalTravelObjects` | `PhysicalTravelObjects` | 019 |
| `ADD` | `R.R376` | 7 | Resolution shall apply equivalent physical interaction rules to player-controlled and autonomous vehicles. | `PhysicalTravel.cpp` | `physicalTravelParity` | `PhysicalTravelParity` | 019 |
| `ADD` | `R.R377` | 7 | Resolution shall support physically driven Wye flow using declared upstream and downstream boundary conditions. | `WyePhysics.cpp` | `wyePhysicsFlow` | `WyePhysicsFlow` | 021 |
| `ADD` | `R.R378` | 7 | Resolution shall distinguish surveyed river geometry from estimated underwater geometry. | `WyePhysics.cpp` | `wyePhysicsDepth` | `WyePhysicsDepth` | 021 |
| `ADD` | `R.R379` | 7 | Resolution shall reconcile atmospheric precipitation with participating surface and drainage water accounts. | `CatchmentExchange.cpp` | `catchmentExchangeRain` | `CatchmentExchangeRain` | 021 |
| `ADD` | `R.R380` | 7 | Resolution shall exchange water between participating terrain, river, groundwater and infrastructure systems without duplicate transfers. | `CatchmentExchange.cpp` | `catchmentExchangeRoutes` | `CatchmentExchangeRoutes` | 021 |
| `ADD` | `R.R381` | 7 | Resolution shall preserve existing water balances during integration with the shared physical simulation. | `CatchmentExchange.cpp` | `catchmentExchangeBalances` | `CatchmentExchangeBalances` | 021 |
| `ADD` | `R.R382` | 7 | Resolution shall connect participating electrical equipment through explicitly declared network relationships. | `ChepstowPower.cpp` | `chepstowPowerTopology` | `ChepstowPowerTopology` | 022 |
| `ADD` | `R.R383` | 7 | Resolution shall distinguish mapped electrical infrastructure from operational electrical network models. | `ChepstowPower.cpp` | `chepstowPowerEvidence` | `ChepstowPowerEvidence` | 022 |
| `ADD` | `R.R384` | 7 | Resolution shall supply participating equipment with electrical availability and delivered power from the selected electrical model. | `ChepstowPower.cpp` | `chepstowPowerSupply` | `ChepstowPowerSupply` | 022 |
| `ADD` | `R.R385` | 7 | Resolution shall propagate electrical availability changes to explicitly dependent physical systems. | `ChepstowPower.cpp` | `chepstowPowerOutage` | `ChepstowPowerOutage` | 022 |
| `ADD` | `R.R386` | 7 | Resolution shall preserve physical state independently of visual tile residency. | `PhysicalResidency.cpp` | `physicalResidencyState` | `PhysicalResidencyState` | 018 |
| `ADD` | `R.R387` | 7 | Resolution shall maintain conservation balances when changing physical simulation fidelity. | `PhysicalResidency.cpp` | `physicalResidencyTransfer` | `PhysicalResidencyTransfer` | 018 |
| `ADD` | `R.R388` | 7 | Resolution shall prevent geographical travel from resetting unrelated physical processes. | `PhysicalResidency.cpp` | `physicalResidencyTravel` | `PhysicalResidencyTravel` | 018 |
| `ADD` | `R.R389` | 7 | Resolution shall preserve equivalent physical behaviour in editor Play and the standalone player. | `PhysicalResidency.cpp` | `physicalResidencyHosts` | `PhysicalResidencyHosts` | 018 |
| `ADD` | `R.R390` | 7 | Resolution shall discard disposable physical state on restart without modifying authored survey assets. | `PhysicalResidency.cpp` | `physicalResidencyRestart` | `PhysicalResidencyRestart` | 018 |
| `ADD` | `R.R391` | 7 | Resolution shall support optional persistence of committed physical simulation state. | `PhysicalSave.cpp` | `physicalSaveSnapshot` | `PhysicalSaveSnapshot` | 023 |
| `ADD` | `R.R392` | 7 | Resolution shall preserve physical quantities, material changes and environmental conditions across restoration. | `PhysicalSave.cpp` | `physicalSaveRestore` | `PhysicalSaveRestore` | 023 |
| `ADD` | `R.R393` | 7 | Resolution shall associate saved physical state with compatible survey, configuration and solver versions. | `PhysicalSave.cpp` | `physicalSaveVersions` | `PhysicalSaveVersions` | 023 |
| `ADD` | `R.R394` | 7 | Resolution shall reject incompatible or corrupted physical state without modifying the current world. | `PhysicalSave.cpp` | `physicalSaveCorruption` | `PhysicalSaveCorruption` | 023 |
| `ADD` | `R.R395` | 7 | Resolution shall accept recorded environmental observations through validated project adapters. | `ObservationInput.cpp` | `observationInputAdapter` | `ObservationInputAdapter` | 020 |
| `ADD` | `R.R396` | 7 | Resolution shall retain observation timestamps, units, geographical coverage, provenance and quality indicators. | `ObservationInput.cpp` | `observationInputMetadata` | `ObservationInputMetadata` | 020 |
| `ADD` | `R.R397` | 7 | Resolution shall distinguish measured observations from interpolated, inferred and simulated values. | `ObservationInput.cpp` | `observationInputClassification` | `ObservationInputClassification` | 020 |
| `ADD` | `R.R398` | 7 | Resolution shall apply declared fallback policies when required environmental observations become unavailable. | `ObservationInput.cpp` | `observationInputGaps` | `ObservationInputGaps` | 020 |
| `ADD` | `R.R399` | 7 | Resolution shall support configurable physical simulation rates independently of rendering frequency. | `PhysicalTime.cpp` | `physicalTimeRate` | `PhysicalTimeRate` | 023 |
| `ADD` | `R.R400` | 7 | Resolution shall support controlled progression towards a specified future simulation time. | `PhysicalTime.cpp` | `physicalTimeTarget` | `PhysicalTimeTarget` | 023 |
| `ADD` | `R.R401` | 7 | Resolution shall retain solver accuracy and conservation requirements during accelerated progression. | `PhysicalTime.cpp` | `physicalTimeAccuracy` | `PhysicalTimeAccuracy` | 023 |
| `ADD` | `R.R402` | 7 | Resolution shall preserve the last committed physical state when accelerated progression fails or stops. | `PhysicalTime.cpp` | `physicalTimeInterruption` | `PhysicalTimeInterruption` | 023 |

### 8 · Evidence and diagnostics

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R511` | 8 | Orion shall associate each physical requirement with a distinct machine-checkable verification objective. | `src/orion/PhysicsEvidence.cpp` | `physicsEvidenceObjective` | `PhysicsEvidenceObjective` | 002 |
| `ADD` | `O.R512` | 8 | Orion shall verify dimensional compatibility for supported physical operations. | `src/orion/PhysicsEvidence.cpp` | `physicsEvidenceTypeSafety` | `PhysicsEvidenceTypeSafety` | 002 |
| `ADD` | `O.R513` | 8 | Orion shall establish formal conservation obligations for participating physical transfers. | `src/orion/PhysicsEvidence.cpp` | `physicsEvidenceTransferProof` | `PhysicsEvidenceTransferProof` | 002 |
| `ADD` | `O.R514` | 8 | Orion shall document mathematical assumptions, numerical approximations and proof boundaries for each physical solver. | `src/orion/PhysicsEvidence.cpp` | `physicsEvidenceAssumptions` | `PhysicsEvidenceAssumptions` | 002 |
| `ADD` | `O.R515` | 8 | Orion shall provide independent reference solutions for supported physical solver benchmarks. | `src/orion/PhysicsReference.cpp` | `physicsReferenceOracle` | `PhysicsReferenceOracle` | 002 |
| `ADD` | `O.R516` | 8 | Orion shall measure numerical errors against declared reference solutions. | `src/orion/PhysicsReference.cpp` | `physicsReferenceError` | `PhysicsReferenceError` | 002 |
| `ADD` | `O.R517` | 8 | Orion shall demonstrate convergence under supported temporal and spatial refinement. | `src/orion/PhysicsReference.cpp` | `physicsReferenceRefinement` | `PhysicsReferenceRefinement` | 002 |
| `ADD` | `O.R518` | 8 | Orion shall reject benchmark results exceeding their approved accuracy thresholds. | `src/orion/PhysicsReference.cpp` | `physicsReferenceThreshold` | `PhysicsReferenceThreshold` | 002 |
| `ADD` | `O.R519` | 8 | Each physical solver shall declare applicable absolute and relative numerical tolerances. | `src/orion/SolverLimits.cpp` | `solverLimitsTolerances` | `SolverLimitsTolerances` | 002 |
| `ADD` | `O.R520` | 8 | Orion shall detect non-finite physical values before committing candidate state. | `src/orion/SolverLimits.cpp` | `solverLimitsFiniteState` | `SolverLimitsFiniteState` | 002 |
| `ADD` | `O.R521` | 8 | Orion shall enforce declared numerical stability limits during physical integration. | `src/orion/SolverLimits.cpp` | `solverLimitsStability` | `SolverLimitsStability` | 002 |
| `ADD` | `O.R522` | 8 | Orion shall detect accumulated conservation drift across successive committed updates. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorDrift` | `PhysicsMonitorDrift` | 003 |
| `ADD` | `O.R523` | 8 | Orion shall expose conservation accounts for each participating physical system. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorAccounts` | `PhysicsMonitorAccounts` | 003 |
| `ADD` | `O.R524` | 8 | Orion shall identify the originating transfer when a conservation imbalance permits attribution. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorAttribution` | `PhysicsMonitorAttribution` | 003 |
| `ADD` | `O.R525` | 8 | Orion shall retain diagnostic evidence for rejected physical updates. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorRejectedTrace` | `PhysicsMonitorRejectedTrace` | 003 |
| `ADD` | `O.R526` | 8 | Orion shall preserve the last valid coupled state following a failed physical transaction. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorAtomicity` | `PhysicsMonitorAtomicity` | 003 |
| `ADD` | `O.R527` | 8 | Orion shall support reproducible physical replay from recorded initial conditions and external inputs. | `src/orion/PhysicalReplay.cpp` | `physicalReplayInput` | `PhysicalReplayInput` | 016 |
| `ADD` | `O.R528` | 8 | Orion shall record solver versions, configuration identities and random seeds required for replay. | `src/orion/PhysicalReplay.cpp` | `physicalReplayManifest` | `PhysicalReplayManifest` | 016 |
| `ADD` | `O.R529` | 8 | Orion shall verify equivalent physical results across supported worker configurations within declared tolerances. | `src/orion/PhysicalReplay.cpp` | `physicalReplayWorkers` | `PhysicalReplayWorkers` | 016 |
| `ADD` | `O.R530` | 8 | Orion shall detect and report the earliest divergent committed state during replay comparison. | `src/orion/PhysicalReplay.cpp` | `physicalReplayDivergence` | `PhysicalReplayDivergence` | 016 |
| `ADD` | `R.R403` | 8 | Resolution shall expose participating physical object properties through an optional inspection interface. | `PhysicsView.cpp` | `physicsViewInspect` | `PhysicsViewInspect` | 024 |
| `ADD` | `R.R404` | 8 | Resolution shall provide selectable spatial visualisations of supported physical quantities. | `PhysicsView.cpp` | `physicsViewLayers` | `PhysicsViewLayers` | 024 |
| `ADD` | `R.R405` | 8 | Resolution shall display physical quantities with their applicable units and evidence classifications. | `PhysicsView.cpp` | `physicsViewLabels` | `PhysicsViewLabels` | 024 |
| `ADD` | `R.R406` | 8 | Resolution shall expose conservation violations and rejected physical transactions. | `PhysicsView.cpp` | `physicsViewViolations` | `PhysicsViewViolations` | 024 |
| `ADD` | `R.R407` | 8 | Resolution shall preserve simulation behaviour when diagnostic visualisations are enabled or disabled. | `PhysicsView.cpp` | `physicsViewIsolation` | `PhysicsViewIsolation` | 024 |
| `ADD` | `R.R408` | 8 | Resolution shall measure physical simulation performance across representative Chepstow workloads. | `PhysicsWorkload.cpp` | `physicsWorkloadScenarios` | `PhysicsWorkloadScenarios` | 025 |
| `ADD` | `R.R409` | 8 | Resolution shall report computational cost, memory use and missed physical deadlines by subsystem. | `PhysicsWorkload.cpp` | `physicsWorkloadCost` | `PhysicsWorkloadCost` | 025 |
| `ADD` | `R.R410` | 8 | Resolution shall preserve physical correctness when computational demand exceeds available real-time capacity. | `PhysicsWorkload.cpp` | `physicsWorkloadOverrun` | `PhysicsWorkloadOverrun` | 025 |
