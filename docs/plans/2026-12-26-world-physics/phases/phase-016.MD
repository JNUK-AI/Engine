# Phase 016 · Replay and worker equivalence

[Master plan](../PLAN.md) · Previous [Phase 015](./phase-015.MD) · Next [Phase 017](./phase-017.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 8**

Requires 015 · Add `O.R527–530` · Amend — · No retirements

Reproduce coupled outcomes and localise divergence before geographic integration.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R04` `SimulationChecks`, `O.R11` `WorldSystems`, `O.R316` `WaterWorkers`, `O.R317` `WaterRollback`.
- **Primary risk** — Parallel reductions reorder transfers. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R527` | 8 | Orion shall support reproducible physical replay from recorded initial conditions and external inputs. | `src/orion/PhysicalReplay.cpp` | `physicalReplayInput` | `PhysicalReplayInput` | 016 |
| `ADD` | `O.R528` | 8 | Orion shall record solver versions, configuration identities and random seeds required for replay. | `src/orion/PhysicalReplay.cpp` | `physicalReplayManifest` | `PhysicalReplayManifest` | 016 |
| `ADD` | `O.R529` | 8 | Orion shall verify equivalent physical results across supported worker configurations within declared tolerances. | `src/orion/PhysicalReplay.cpp` | `physicalReplayWorkers` | `PhysicalReplayWorkers` | 016 |
| `ADD` | `O.R530` | 8 | Orion shall detect and report the earliest divergent committed state during replay comparison. | `src/orion/PhysicalReplay.cpp` | `physicalReplayDivergence` | `PhysicalReplayDivergence` | 016 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics016Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Record epoch, seeds, observations, external actions, solver versions, execution backend and stable ordering. Compare committed digests where bitwise replay applies. Otherwise compare quantities with approved tolerances and report the first differing tick.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Replay a hot impact during a storm with one and multiple workers. Inject one altered observation, a cancelled batch and a retry. Check that diagnostics identify the first divergent commit.

**Formal boundary.** Equal deterministic transitions preserve equal prefixes. Model retry and ordered publication in TLA+. Exclude unspecified floating-point equivalence.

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
./build/dev/core_tests --gtest_filter='PhysicalReplayInput.*:PhysicalReplayManifest.*:PhysicalReplayWorkers.*:PhysicalReplayDivergence.*'
ctest --preset headless -R '^(SimulationChecks|WorldSystems|WaterWorkers|WaterRollback)[.]'
```

## Rollback and exit

Select the validated serial path and retain both replay manifests. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
