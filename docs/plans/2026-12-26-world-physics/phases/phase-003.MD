# Phase 003 · Conservation and atomic publication

[Master plan](../PLAN.md) · Previous [Phase 002](./phase-002.MD) · Next [Phase 004](./phase-004.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 2, 8**

Requires 002 · Add `O.R339–358`, `O.R522–526` · Amend — · No retirements

Give coupled updates a single commit decision. Keep exact counters where they already exist.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R132` `RunoffCarry`, `O.R315` `WaterSecond`, `O.R317` `WaterRollback`.
- **Primary risk** — A system publishing early leaks partial results. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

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
| `ADD` | `O.R522` | 8 | Orion shall detect accumulated conservation drift across successive committed updates. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorDrift` | `PhysicsMonitorDrift` | 003 |
| `ADD` | `O.R523` | 8 | Orion shall expose conservation accounts for each participating physical system. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorAccounts` | `PhysicsMonitorAccounts` | 003 |
| `ADD` | `O.R524` | 8 | Orion shall identify the originating transfer when a conservation imbalance permits attribution. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorAttribution` | `PhysicsMonitorAttribution` | 003 |
| `ADD` | `O.R525` | 8 | Orion shall retain diagnostic evidence for rejected physical updates. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorRejectedTrace` | `PhysicsMonitorRejectedTrace` | 003 |
| `ADD` | `O.R526` | 8 | Orion shall preserve the last valid coupled state following a failed physical transaction. | `src/orion/PhysicsMonitor.cpp` | `physicsMonitorAtomicity` | `PhysicsMonitorAtomicity` | 003 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics003Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Stage all participants against one revision. Pair transfers by identity, retain in-flight stock and check balances plus accumulated drift before publication. Record signed vector components about one inertial origin. Emit rejection data outside the transaction.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Inject a duplicate debit, lost shipment, unbalanced torque, radiation export and a late worker failure. Retry once. Verify one commit and unchanged queues on rejection. Balance 100000 J plus 5000 J less 2000 J against 103000 J.

**Formal boundary.** Opposite entries cancel. A failed participant preserves the entire opening vector. Model prepare, abort, retry and commit in TLA+.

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
./build/dev/core_tests --gtest_filter='ConservationMass.*:ConservationEnergy.*:ConservationMomentum.*:ConservationAngularBalance.*:ConservationCharge.*:ConservationRadiation.*:ConservationStores.*:ConservationConversion.*:ConservationDissipation.*:ConservationSharedEnergy.*:PhysicalTransferBoundary.*:PhysicalTransferExternal.*:PhysicalTransferInternal.*:PhysicalTransferTransit.*:PhysicalTransferResidency.*:PhysicalTransferLimits.*:PhysicalTransferResidual.*:PhysicalTransferViolation.*:PhysicalTransferNonFinite.*:PhysicalTransferRetry.*:PhysicsMonitorDrift.*:PhysicsMonitorAccounts.*:PhysicsMonitorAttribution.*:PhysicsMonitorRejectedTrace.*:PhysicsMonitorAtomicity.*'
ctest --preset headless -R '^(RunoffCarry|WaterSecond|WaterRollback)[.]'
```

## Rollback and exit

Discard candidates, drain workers and resume the previous committed revision. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
