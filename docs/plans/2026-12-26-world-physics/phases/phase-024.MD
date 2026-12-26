# Phase 024 · Inspection and diagnostics

[Master plan](../PLAN.md) · Previous [Phase 023](./phase-023.MD) · Next [Phase 025](./phase-025.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Resolution · Areas 8**

Requires 023 · Add `R.R403–407` · Amend — · No retirements

Expose committed readings and failures without mutating the run.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `R.R08` `Minimap`, `R.R09` `AtlasView`, `R.R104` `WaterInspection`, `R.R331` `TownInspection`.
- **Primary risk** — An inspector mixes two revisions or steals controls. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `R.R403` | 8 | Resolution shall expose participating physical object properties through an optional inspection interface. | `PhysicsView.cpp` | `physicsViewInspect` | `PhysicsViewInspect` | 024 |
| `ADD` | `R.R404` | 8 | Resolution shall provide selectable spatial visualisations of supported physical quantities. | `PhysicsView.cpp` | `physicsViewLayers` | `PhysicsViewLayers` | 024 |
| `ADD` | `R.R405` | 8 | Resolution shall display physical quantities with their applicable units and evidence classifications. | `PhysicsView.cpp` | `physicsViewLabels` | `PhysicsViewLabels` | 024 |
| `ADD` | `R.R406` | 8 | Resolution shall expose conservation violations and rejected physical transactions. | `PhysicsView.cpp` | `physicsViewViolations` | `PhysicsViewViolations` | 024 |
| `ADD` | `R.R407` | 8 | Resolution shall preserve simulation behaviour when diagnostic visualisations are enabled or disabled. | `PhysicsView.cpp` | `physicsViewIsolation` | `PhysicsViewIsolation` | 024 |

## Model and implementation order

1. Edit `model/Resolution.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Game`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `Physics024Test.cpp` in `walk_test` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Use an immutable physics view in both hosts. Leave diagnostics off initially.

   Include identity, model, units, evidence, forces, velocity, temperature, pressure, stress and depth. Add wind, power, magnetic field, sound, radiation, residuals and solver detail. Supply text equivalents, keyboard selection and explicit unavailable states.
5. Integrate with the Resolution project module through the Orion registry and existing Play lifecycle. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Toggle overlays during replay, inspect different heights, test focus, contrast and keyboard-only navigation. Compare digests with diagnostics off. Check the full map and minimap manually in the standalone host and inspect editor Play.

**Formal boundary.** Selecting a reading cannot change any conserved quantity. Label rejected candidates separately from committed values. Human readability needs a manual check.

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
./build/dev/walk_test --gtest_filter='PhysicsViewInspect.*:PhysicsViewLayers.*:PhysicsViewLabels.*:PhysicsViewViolations.*:PhysicsViewIsolation.*'
ctest --preset headless -R '^(Minimap|AtlasView|WaterInspection|TownInspection)[.]'
```

## Rollback and exit

Disable the optional inspector and retain the read-only diagnostic log. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
