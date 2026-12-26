# Phase 020 · Observations and weather selection

[Master plan](../PLAN.md) · Previous [Phase 019](./phase-019.MD) · Next [Phase 021](./phase-021.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Resolution · Areas 7**

Requires 017 · Add `R.R395–398` · Amend `R.R21` · No retirements

Select one declared source per field, footprint and interval.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `R.R21` `LocalWeather`, `R.R174` `OperationRain`, `R.R300` `WeatherPlayback`, `R.R301` `WeatherRecovery`.
- **Primary risk** — Missing coverage silently becomes dry weather. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `MODIFY` | `R.R21` | 7 | Legacy sessions shall retain the preset cycle while coupled sessions use the selected weather source for surface and shelter effects. | `Chepstow.cpp` | `WeatherCycle` | `LocalWeather` | 020 |
| `ADD` | `R.R395` | 7 | Resolution shall accept recorded environmental observations through validated project adapters. | `ObservationInput.cpp` | `observationInputAdapter` | `ObservationInputAdapter` | 020 |
| `ADD` | `R.R396` | 7 | Resolution shall retain observation timestamps, units, geographical coverage, provenance and quality indicators. | `ObservationInput.cpp` | `observationInputMetadata` | `ObservationInputMetadata` | 020 |
| `ADD` | `R.R397` | 7 | Resolution shall distinguish measured observations from interpolated, inferred and simulated values. | `ObservationInput.cpp` | `observationInputClassification` | `ObservationInputClassification` | 020 |
| `ADD` | `R.R398` | 7 | Resolution shall apply declared fallback policies when required environmental observations become unavailable. | `ObservationInput.cpp` | `observationInputGaps` | `ObservationInputGaps` | 020 |

### Applicability changes

Preserve all unaffected clauses and run the original tests unchanged in legacy mode.

| ID | Original SysML documentation | Proposed change to scope |
|---|---|---|
| `R.R21` | Start both hosts dry and overcast. During play advance every 90 simulated seconds through rain, broken cloud, clear, night and overcast. Key 7 advances immediately and restarts the timer. Blend from current conditions over 8 seconds. Wet asphalt accumulates in 12 seconds of steady rain and dries over 60 dry seconds. Enable puddles and splash impacts on asphalt. Play one shared 48 kHz mono rain loop with gain following rain intensity and silence when dry. Preserve weather on travel, freeze on pause and restore dry overcast on restart. Within a 64 m square following the explorer, use surveyed ground, street lifts, roofs and bridge decks for runoff and rain interception. Retain overlapping cells on travel and attenuate rain sound beneath cover. Blend rain gain and brightness using nearby shelter and surrounding openings. At full rain under the Old Wye Bridge centre retain at least 70 percent of outdoor gain and 65 percent brightness. Deep roof cover shall retain the muffled mix. At steady rainfall limit each control change to 0.04 per fixed tick and settle within 0.01 of a stable target within two seconds. | Legacy sessions shall retain the preset cycle while coupled sessions use the selected weather source for surface and shelter effects. |

## Model and implementation order

1. Edit `model/Resolution.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Game`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `Physics020Test.cpp` in `walk_test` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Use offline adapters for recorded weather, levels and tides. Retain revision, coverage, units, timestamp and quality.

   Resolve gaps explicitly by rejection, marked interpolation or a declared fallback. Keep key 7 in legacy mode. Record any experimental override as a replay input.
5. Integrate with the Resolution project module through the Orion registry and existing Play lifecycle. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Distinguish missing from zero rain. Exercise midnight, duplicated intervals, invalid units, missing quality and out-of-order frames. Replay a synthetic gap then replace with measured evidence. Check shelter and legacy presets.

**Formal boundary.** One accepted input has one provenance label. A rejected frame does not advance its cursor. Record observation uncertainty outside the numerical proof.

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
./build/dev/walk_test --gtest_filter='ObservationInputAdapter.*:ObservationInputMetadata.*:ObservationInputClassification.*:ObservationInputGaps.*:LocalWeather.*'
ctest --preset headless -R '^(LocalWeather|OperationRain|WeatherPlayback|WeatherRecovery)[.]'
```

## Rollback and exit

Keep the last valid cursor and reject ambiguous overlap. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
