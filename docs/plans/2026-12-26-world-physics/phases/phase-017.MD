# Phase 017 · Chepstow frame and time

[Master plan](../PLAN.md) · Previous [Phase 016](./phase-016.MD) · Next [Phase 018](./phase-018.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Resolution · Areas 7**

Requires 010, 016 · Add `R.R351–361` · Amend `R.R53` · No retirements

Select the world profile once per Play session. Preserve a clean editor.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `R.R01` `SurveyGrid`, `R.R06` `Flight`, `R.R21` `LocalWeather`, `R.R53` `Residents`, `R.R70` `WaterSession`, `R.R94` `OperationSession`, `R.R329` `TownClock`, `R.R334` `TownInstallation`.
- **Primary risk** — Wall-clock catch-up advances physics twice. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `MODIFY` | `R.R53` | 7 | Residents shall use simulated `UK` civil time in coupled sessions and current `UK` civil time on legacy startup or resume. | `Chepstow.cpp` | `Traffic::update` | `Residents` | 017 |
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

### Applicability changes

Preserve all unaffected clauses and run the original tests unchanged in legacy mode.

| ID | Original SysML documentation | Proposed change to scope |
|---|---|---|
| `R.R53` | Assign stable identities and choose distinct homes and jobs from the property register after applying local evidence. Respect separate residential and employment limits, allowing shared homes and workplaces. Exclude unknown, approximate and disputed uses. Travel on connected directed roads, spend time at destinations and return home each day. Include school and shopping visits where reachable. Continue journeys and scheduled activities beyond 190 m and across map travel. Use current `UK` local time on startup and after pauses, preserving assignments on restart. Keep home and workplace anchors inside the rendered survey. Use matching OpenStreetMap address fields when available and distinguish approximate locations. Keep detailed nearby cars linked to the same residents as their distant journeys. | Residents shall use simulated `UK` civil time in coupled sessions and current `UK` civil time on legacy startup or resume. |

## Model and implementation order

1. Edit `model/Resolution.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Game`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `Physics017Test.cpp` in `walk_test` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Bind the Earth profile in Chepstow.cpp. Convert projected points to local X east, Y elevation and Z south.

   Convert grid to true north before magnetic corrections. Drive resident schedules from simulated `UK` civil time in coupled runs. Count whole ticks from a `UTC` epoch.
5. Integrate with the Resolution project module through the Orion registry and existing Play lifecycle. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Check E 352000 N 195500 maps to the origin and E 352020 N 195470 maps to X 20 Z 30. Use independent survey controls too. Pause across a civil clock change, travel, step and resume with no extra ticks.

**Formal boundary.** Tick indices never regress. Pause retains epoch and queues. Document the projection and datum as external assumptions.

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
./build/dev/walk_test --gtest_filter='ChepstowEarthEarth.*:ChepstowEarthScale.*:ChepstowEarthProjection.*:ChepstowEarthVectors.*:ChepstowEarthDatum.*:ChepstowClockEpoch.*:ChepstowClockSync.*:ChepstowClockPause.*:ChepstowClockManual.*:ChepstowClockRate.*:ChepstowClockTravel.*:Residents.*'
ctest --preset headless -R '^(SurveyGrid|Flight|LocalWeather|Residents|WaterSession|OperationSession|TownClock|TownInstallation)[.]'
```

## Rollback and exit

Restart the legacy session without writing the epoch into Chepstow.world. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
