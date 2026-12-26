# Phase 002 · Independent references and solver limits

[Master plan](../PLAN.md) · Previous [Phase 001](./phase-001.MD) · Next [Phase 003](./phase-003.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 8**

Requires 001 · Add `O.R511–521` · Amend — · No retirements

Make the evidence harness available before the first numerical solver.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R19` `SourceChecks`.
- **Primary risk** — A solver compared with itself can always pass. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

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

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics002Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Add a reference library for diagnostics independent of production integrators. Register a table of domains, absolute floors, relative limits and refinement sequences. Check proof paths against active suites.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Use a constant solution, an exact-zero reference and a biased approximation. Halve the step twice. Fail a missing reference, unstable step, absent proof or deliberately wrong unit.

**Formal boundary.** Equality at the combined threshold passes. An error above it fails. Treat reference data as an independent assumption.

Derive a separate local property per row in `verification/smt/Rnn.py`. Record domain, claim, witness and mutant. Require an unsatisfiable counterexample query.

Require satisfiable witness, mutation and feasibility queries. Use bounded C++ checks with an explicit loop bound and state-machine checks for transitions as described in the master gates.

| Disciplines | Pass condition for every work package |
|---|---|
| Unit and coverage | Run `core_tests` with the listed suite names. Require positive counts and zero failures. Apply configured floors for the measured scope. |
| Smoke, integration and system | Run both hosts, the listed controls and the independent cases above. Verify default and opted-in behaviour. |
| Fuzz, security and resilience | Exercise malformed, oversized and non-finite inputs where applicable. Check bounds with sanitisers and verify recovery without partial publication. |
| Performance | Compare release time and peak memory with the same baseline workload. Report the active budget, worker count and any missed deadlines. |
| Usability and accessibility | Provide readable failure text with IDs and units. Test keyboard access and non-colour cues on exposed controls. |

Run the [master commands](../PLAN.md#delivery-rules) in the owning repository. Require non-zero C++ and Python coverage in the Orion standards scan. Record any inapplicable gate and its reason. Distinguish model results, CPU behaviour, software rendering, hardware rendering and sanitiser evidence.

### Focused run after registration

From the Orion root, build the target below. Confirm that each expected suite appears in the listing before running the filter. Existing control suites can live in separate executables. Exercise those through the headless preset.

```sh
cmake --build --preset dev --target core_tests
./build/dev/core_tests --gtest_list_tests
./build/dev/core_tests --gtest_filter='PhysicsEvidenceObjective.*:PhysicsEvidenceTypeSafety.*:PhysicsEvidenceTransferProof.*:PhysicsEvidenceAssumptions.*:PhysicsReferenceOracle.*:PhysicsReferenceError.*:PhysicsReferenceRefinement.*:PhysicsReferenceThreshold.*:SolverLimitsTolerances.*:SolverLimitsFiniteState.*:SolverLimitsStability.*'
ctest --preset headless -R '^(SourceChecks)[.]'
```

## Rollback and exit

Keep all new solvers disabled until the independent checks pass. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
