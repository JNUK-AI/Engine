# Phase 021 · Wye and drainage coupling

[Master plan](../PLAN.md) · Previous [Phase 020](./phase-020.MD) · Next [Phase 022](./phase-022.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Resolution · Areas 7**

Requires 018, 020 · Add `R.R377–381` · Amend `R.R25–26`, `R.R335`, `R.R348` · No retirements

Connect atmospheric, river and utility balances without changing the default four-minute tide.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `R.R25` `TidalWye`, `R.R26` `RiverActivity`, `R.R70` `WaterSession`, `R.R102` `WaterPublication`, `R.R174` `OperationRain`, `R.R300` `WeatherPlayback`, `R.R329` `TownClock`, `R.R330` `TownRetry`, `R.R335` `TownSessions`, `R.R348` `TownCadence`, `R.R349` `TownEquivalence`.
- **Primary risk** — Weather and town inputs both add rain. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `MODIFY` | `R.R25` | 7 | The Wye shall follow boundary forcing in coupled sessions and the illustrative 240 s cycle in legacy sessions. | `Wye.cpp` | `surfaceStage` | `TidalWye` | 021 |
| `MODIFY` | `R.R26` | 7 | Coupled effects shall use resolved currents while legacy effects retain the 0.24 m/s visual limit. | `Wye.cpp` | `currentSample` | `RiverActivity` | 021 |
| `MODIFY` | `R.R335` | 7 | Each successful paused step shall publish one synchronous coupled tick or one legacy town interval, completing pending legacy work first. | `WaterTown.cpp` | `publishInterval` | `TownSessions` | 021 |
| `MODIFY` | `R.R348` | 7 | Town water shall retain legacy batching by default and advance synchronously by 1/60 s per coupled physics tick. | `WaterTown.cpp` | `TownPlay::advance` | `TownCadence` | 021 |
| `ADD` | `R.R377` | 7 | Resolution shall support physically driven Wye flow using declared upstream and downstream boundary conditions. | `WyePhysics.cpp` | `wyePhysicsFlow` | `WyePhysicsFlow` | 021 |
| `ADD` | `R.R378` | 7 | Resolution shall distinguish surveyed river geometry from estimated underwater geometry. | `WyePhysics.cpp` | `wyePhysicsDepth` | `WyePhysicsDepth` | 021 |
| `ADD` | `R.R379` | 7 | Resolution shall reconcile atmospheric precipitation with participating surface and drainage water accounts. | `CatchmentExchange.cpp` | `catchmentExchangeRain` | `CatchmentExchangeRain` | 021 |
| `ADD` | `R.R380` | 7 | Resolution shall exchange water between participating terrain, river, groundwater and infrastructure systems without duplicate transfers. | `CatchmentExchange.cpp` | `catchmentExchangeRoutes` | `CatchmentExchangeRoutes` | 021 |
| `ADD` | `R.R381` | 7 | Resolution shall preserve existing water balances during integration with the shared physical simulation. | `CatchmentExchange.cpp` | `catchmentExchangeBalances` | `CatchmentExchangeBalances` | 021 |

### Applicability changes

Preserve all unaffected clauses and run the original tests unchanged in legacy mode.

| ID | Original SysML documentation | Proposed change to scope |
|---|---|---|
| `R.R25` | In Play, animate the Wye from minus 3 to plus 5 metres relative to survey datum over a 240 second cycle. Follow the mapped river bends, flow upstream on flood and downstream on ebb. Render reflections, moving ripples and blended shores. Reveal textured silt on exposed near banks. Freeze motion on pause, retain phase on travel and reset on restart. Keep ponds, bridge heights and navigation independent. | The Wye shall follow boundary forcing in coupled sessions and the illustrative 240 s cycle in legacy sessions. |
| `R.R26` | In Play, animate foam and turbulent eddies at shallow Wye banks and the four Old Wye Bridge piers. Cap visible current at 0.24 metres per second. Reverse wakes with the current and reduce turbulence at slack tide. Mix the river independently from rain. Increase the sound near active piers, soften it at slack tide and silence it at 24 metres from submerged river samples. Limit gain to 0.04, attenuate bass below 300 Hz and preserve normal playback speed and loop identity on travel. | Coupled effects shall use resolved currents while legacy effects retain the 0.24 m/s visual limit. |
| `R.R335` | Start each copy from the verified opening. Pause without consuming demand or rainfall and restart without a live snapshot. In interactive Play poll at most one outstanding town interval without blocking host ticks. Publish a single closing after sixty consecutive 1/60 s intervals in normal Play. Keep diagnostic steps individual. Treat the integrated inlet buffers as finite stores with prescribed heads. Limit transfers by opening stock and capacity. Keep free-junction balancing in the separate pressure study. Version the integrated supply transformation. Each successful manual paused host step must finish exactly one publication. Complete an outstanding interval first if present. | Each successful paused step shall publish one synchronous coupled tick or one legacy town interval, completing pending legacy work first. |
| `R.R348` | Default opted-in player and editor Play to one complete water second per sixty active host ticks. Prepare on the first tick, never publish early, poll without waiting when due and carry at most one second of lateness. Hold on pause. An explicit manual step completes one pending or fresh second and resets phase. | Town water shall retain legacy batching by default and advance synchronously by 1/60 s per coupled physics tick. |

## Model and implementation order

1. Edit `model/Resolution.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Game`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `Physics021Test.cpp` in `walk_test` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Register upstream flux and downstream stage at a common datum. Mark estimated beds.

   Send rain once to receiving surfaces. Transfer captured water into network stock and reconcile integer carries. In coupled mode use the synchronous tick path.

   Keep the existing 60-step town publisher for legacy runs.
5. Integrate with the Resolution project module through the Orion registry and existing Play lifecycle. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Exercise ebb, slack, flood, piers, a flooded bank and dry recession. Cross midnight with one rejected inlet. Compare 60 successful manual ticks with one continuous second. Verify legacy manual publication separately.

**Formal boundary.** Opening stock plus imports equals closing stock plus exports including queues and residuals. Model failed worker retry. The survey does not establish channel depth.

Derive a separate local property per row in `verification/smt/Rnn.py`. Record domain, claim, witness and mutant. Require an unsatisfiable counterexample query.

Require satisfiable witness, mutation and feasibility queries. Use bounded C++ checks with an explicit loop bound and state-machine checks for transitions as described in the master gates.

| Disciplines | Pass condition for every work package |
|---|---|
| Unit and coverage | Run `walk_test` with the listed suite names. Require positive counts and zero failures. Apply configured floors for the measured scope. |
| Smoke, integration and system | Run both hosts, the listed controls and the independent cases above. Verify default and opted-in behaviour. |
| Fuzz, security and resilience | Exercise malformed, oversized and non-finite inputs where applicable. Check bounds with sanitisers and verify recovery without partial publication. |
| Performance | Compare release time and peak memory with the same baseline workload. Report the active budget, worker count and any missed deadlines. |
| Usability and accessibility | Provide readable failure text with IDs and units. Test keyboard access and non-colour cues on exposed controls. |

Run the [master commands](../PLAN.md#delivery-rules) in the owning repository. Require non-zero C++ and Python coverage in the Orion standards scan. Record any inapplicable gate and its reason. Distinguish model results, CPU behaviour, software rendering, hardware rendering and sanitiser evidence.

### Focused run after registration

From the Resolution root, build the target below. Confirm that each expected suite appears in the listing before running the filter. Existing control suites can live in separate executables. Exercise those through the headless preset.

```sh
cmake --build --preset dev --target walk_test
./build/dev/walk_test --gtest_list_tests
./build/dev/walk_test --gtest_filter='WyePhysicsFlow.*:WyePhysicsDepth.*:CatchmentExchangeRain.*:CatchmentExchangeRoutes.*:CatchmentExchangeBalances.*:TidalWye.*:RiverActivity.*:TownSessions.*:TownCadence.*'
ctest --preset headless -R '^(TidalWye|RiverActivity|WaterSession|WaterPublication|OperationRain|WeatherPlayback|TownClock|TownRetry|TownSessions|TownCadence|TownEquivalence)[.]'
```

## Rollback and exit

Reject the entire candidate and restore gauges, hydrographs and utility queues. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
