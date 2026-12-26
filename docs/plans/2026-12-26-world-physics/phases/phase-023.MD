# Phase 023 · Snapshots and accelerated time

[Master plan](../PLAN.md) · Previous [Phase 022](./phase-022.MD) · Next [Phase 024](./phase-024.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Resolution · Areas 7**

Requires 022 · Add `R.R391–394`, `R.R399–402` · Amend — · No retirements

Restore an explicitly selected committed world independently of authoring and restart.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `R.R11` `Streaming`, `R.R70` `WaterSession`, `R.R94` `OperationSession`, `R.R102` `WaterPublication`, `R.R334` `TownInstallation`, `R.R348` `TownCadence`.
- **Primary risk** — A corrupt sidecar overwrites authored data. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `R.R391` | 7 | Resolution shall support optional persistence of committed physical simulation state. | `PhysicalSave.cpp` | `physicalSaveSnapshot` | `PhysicalSaveSnapshot` | 023 |
| `ADD` | `R.R392` | 7 | Resolution shall preserve physical quantities, material changes and environmental conditions across restoration. | `PhysicalSave.cpp` | `physicalSaveRestore` | `PhysicalSaveRestore` | 023 |
| `ADD` | `R.R393` | 7 | Resolution shall associate saved physical state with compatible survey, configuration and solver versions. | `PhysicalSave.cpp` | `physicalSaveVersions` | `PhysicalSaveVersions` | 023 |
| `ADD` | `R.R394` | 7 | Resolution shall reject incompatible or corrupted physical state without modifying the current world. | `PhysicalSave.cpp` | `physicalSaveCorruption` | `PhysicalSaveCorruption` | 023 |
| `ADD` | `R.R399` | 7 | Resolution shall support configurable physical simulation rates independently of rendering frequency. | `PhysicalTime.cpp` | `physicalTimeRate` | `PhysicalTimeRate` | 023 |
| `ADD` | `R.R400` | 7 | Resolution shall support controlled progression towards a specified future simulation time. | `PhysicalTime.cpp` | `physicalTimeTarget` | `PhysicalTimeTarget` | 023 |
| `ADD` | `R.R401` | 7 | Resolution shall retain solver accuracy and conservation requirements during accelerated progression. | `PhysicalTime.cpp` | `physicalTimeAccuracy` | `PhysicalTimeAccuracy` | 023 |
| `ADD` | `R.R402` | 7 | Resolution shall preserve the last committed physical state when accelerated progression fails or stops. | `PhysicalTime.cpp` | `physicalTimeInterruption` | `PhysicalTimeInterruption` | 023 |

## Model and implementation order

1. Edit `model/Resolution.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Game`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `Physics023Test.cpp` in `walk_test` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Use a versioned sidecar with survey, profile, configuration and solver identities. Capture poses, temperatures, damage, balances, queues, observation cursors, clocks and seeds. Validate a staged candidate before atomic replacement. Run to a target in bounded batches with cancellation between commits.
5. Integrate with the Resolution project module through the Orion registry and existing Play lifecycle. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Save mid-storm, restore into both hosts and compare against continuous replay. Reject truncation, invalid counts, incompatible versions and a changed survey. Cancel accelerated progression. Compare one hour at two rates and exercise a long-duration soak.

**Formal boundary.** Rejection leaves the previous session and snapshot readable. Model save, restore, interrupt and retry. Assume durable atomic replacement only where supported.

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
./build/dev/walk_test --gtest_filter='PhysicalSaveSnapshot.*:PhysicalSaveRestore.*:PhysicalSaveVersions.*:PhysicalSaveCorruption.*:PhysicalTimeRate.*:PhysicalTimeTarget.*:PhysicalTimeAccuracy.*:PhysicalTimeInterruption.*'
ctest --preset headless -R '^(Streaming|WaterSession|OperationSession|WaterPublication|TownInstallation|TownCadence)[.]'
```

## Rollback and exit

Leave the prior sidecar intact and start a fresh disposable Play session. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
