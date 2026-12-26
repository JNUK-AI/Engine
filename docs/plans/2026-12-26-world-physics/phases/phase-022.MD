# Phase 022 · Power and dependent equipment

[Master plan](../PLAN.md) · Previous [Phase 021](./phase-021.MD) · Next [Phase 023](./phase-023.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Resolution · Areas 7**

Requires 019, 021 · Add `R.R382–385` · Amend — · No retirements

Supply only explicitly modelled consumers with committed power.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `R.R42` `TrafficLights`, `R.R55` `ElectricitySurvey`, `R.R91` `PumpPower`, `R.R137` `BoosterPower`.
- **Primary risk** — An outage bypasses a valve or double-counts pump work. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `R.R382` | 7 | Resolution shall connect participating electrical equipment through explicitly declared network relationships. | `ChepstowPower.cpp` | `chepstowPowerTopology` | `ChepstowPowerTopology` | 022 |
| `ADD` | `R.R383` | 7 | Resolution shall distinguish mapped electrical infrastructure from operational electrical network models. | `ChepstowPower.cpp` | `chepstowPowerEvidence` | `ChepstowPowerEvidence` | 022 |
| `ADD` | `R.R384` | 7 | Resolution shall supply participating equipment with electrical availability and delivered power from the selected electrical model. | `ChepstowPower.cpp` | `chepstowPowerSupply` | `ChepstowPowerSupply` | 022 |
| `ADD` | `R.R385` | 7 | Resolution shall propagate electrical availability changes to explicitly dependent physical systems. | `ChepstowPower.cpp` | `chepstowPowerOutage` | `ChepstowPowerOutage` | 022 |

## Model and implementation order

1. Edit `model/Resolution.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Game`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `Physics022Test.cpp` in `walk_test` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Map circuit terminals to authorised project dependencies. Preserve existing keys and manual inhibits.

   Keep passive links independent. Apply delivered power to pump work, lamps and selected loads. Reconcile heat and flow.

   Do not infer connectivity from scenery.
5. Integrate with the Resolution project module through the Orion registry and existing Play lifecycle. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Compare an unconnected surveyed pole, a powered pump and an independent passive main. Drop supply, restore under manual stop, then release. Verify no replay of missed work. Repeat across tile changes.

**Formal boundary.** Missing supply permits zero powered throughput. Pump work stays within available energy. Exclude equipment ratings inferred from appearance.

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
./build/dev/walk_test --gtest_filter='ChepstowPowerTopology.*:ChepstowPowerEvidence.*:ChepstowPowerSupply.*:ChepstowPowerOutage.*'
ctest --preset headless -R '^(TrafficLights|ElectricitySurvey|PumpPower|BoosterPower)[.]'
```

## Rollback and exit

Detach the circuit adapter and restore the configured signal path at restart. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
