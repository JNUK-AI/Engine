# Phase 025 · Integrated verification and release

[Master plan](../PLAN.md) · Previous [Phase 024](./phase-024.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Resolution · Areas 8**

Requires 024 · Add `R.R408–410` · Amend — · No retirements

Measure complete Chepstow scenarios against accuracy and resource budgets in both hosts.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `R.R329` `TownClock`, `R.R330` `TownRetry`, `R.R335` `TownSessions`, `R.R348` `TownCadence`, `R.R349` `TownEquivalence`, `R.R350` `TownDeadline`.
- **Primary risk** — Performance tuning silently relaxes tolerances. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `R.R408` | 8 | Resolution shall measure physical simulation performance across representative Chepstow workloads. | `PhysicsWorkload.cpp` | `physicsWorkloadScenarios` | `PhysicsWorkloadScenarios` | 025 |
| `ADD` | `R.R409` | 8 | Resolution shall report computational cost, memory use and missed physical deadlines by subsystem. | `PhysicsWorkload.cpp` | `physicsWorkloadCost` | `PhysicsWorkloadCost` | 025 |
| `ADD` | `R.R410` | 8 | Resolution shall preserve physical correctness when computational demand exceeds available real-time capacity. | `PhysicsWorkload.cpp` | `physicsWorkloadOverrun` | `PhysicsWorkloadOverrun` | 025 |

## Model and implementation order

1. Edit `model/Resolution.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Game`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `Physics025Test.cpp` in `walk_test` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Instrument costs per subsystem, peak memory, queue depth, missed deadlines and simulated time per wall second. Compare serial and concurrent runs with diagnostics on and off. Preserve 60 Hz coordination and the legacy 1 Hz publication target. Profile release hardware before fixing platform budgets.
5. Integrate with the Resolution project module through the Orion registry and existing Play lifecycle. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Run freezing rain and braking, a bridge impact, floating debris, sunrise, street wind and lightning. Test a supply interruption, prolonged rain, long travel and pause with retry. Measure ten consecutive town seconds under `R350` separately. Force overload and verify no dropped transfers.

**Formal boundary.** Each accepted interval has one predecessor. Overrun slows progression or selects a verified approximation. Hardware throughput and commissioning need separate evidence.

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
./build/dev/walk_test --gtest_filter='PhysicsWorkloadScenarios.*:PhysicsWorkloadCost.*:PhysicsWorkloadOverrun.*'
ctest --preset headless -R '^(TownClock|TownRetry|TownSessions|TownCadence|TownEquivalence|TownDeadline)[.]'
```

## Rollback and exit

Disable the coupled profile, preserve replay data and verify both legacy hosts. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
