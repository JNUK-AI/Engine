# Phase 013 · Circuits and conversion

[Master plan](../PLAN.md) · Previous [Phase 012](./phase-012.MD) · Next [Phase 014](./phase-014.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 6**

Requires 012 · Add `O.R471–480` · Amend — · No retirements

Solve explicit networks together with thermal and mechanical loads.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R65` `PowerDistribution`, `O.R83` `UtilityPower`.
- **Primary risk** — A singular circuit can leave a stale supply signal. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R471` | 6 | Orion shall represent electrical networks through explicitly connected nodes and components. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkTopology` | `CircuitNetworkTopology` | 013 |
| `ADD` | `O.R472` | 6 | Circuit solvers shall enforce current conservation at electrical junctions. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkJunction` | `CircuitNetworkJunction` | 013 |
| `ADD` | `O.R473` | 6 | Circuit solvers shall enforce voltage relationships consistent with applied sources and electromagnetic induction. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkVoltage` | `CircuitNetworkVoltage` | 013 |
| `ADD` | `O.R474` | 6 | Orion shall support resistors, capacitors, inductors and controlled switching components. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkDevices` | `CircuitNetworkDevices` | 013 |
| `ADD` | `O.R475` | 6 | Orion shall support direct-current and alternating-current electrical networks. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkSupply` | `CircuitNetworkSupply` | 013 |
| `ADD` | `O.R476` | 6 | Orion shall support single-phase and three-phase alternating-current systems. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkPhases` | `CircuitNetworkPhases` | 013 |
| `ADD` | `O.R477` | 6 | Orion shall account for real, reactive and apparent power in applicable alternating-current models. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkPower` | `CircuitNetworkPower` | 013 |
| `ADD` | `O.R478` | 6 | Orion shall convert resistive electrical losses into thermal energy. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkHeating` | `CircuitNetworkHeating` | 013 |
| `ADD` | `O.R479` | 6 | Orion shall model electrical energy conversion in supported generators, transformers and motors. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkConversion` | `CircuitNetworkConversion` | 013 |
| `ADD` | `O.R480` | 6 | Orion shall support electrical protection devices with explicit operating characteristics. | `src/orion/CircuitNetwork.cpp` | `circuitNetworkProtection` | `CircuitNetworkProtection` | 013 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics013Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Validate junctions, references and component ratings. Support resistors, capacitors, inductors, switches, sources, transformers, generators, motors and protection curves. Distinguish instantaneous power from phase averages. Bind losses to thermal receivers.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Charge a capacitor, switch an inductor, check a balanced three-phase load and trip a protection device. Compare an ideal transformer and a resistive heater. Reject a singular network without energising it.

**Formal boundary.** Junction currents sum to zero. Stored energy plus work and losses matches supplied energy over the same interval. Derive a separate local property per row in `verification/smt/Rnn.py`.

Record domain, claim, witness and mutant. Require an unsatisfiable counterexample query. Require satisfiable witness, mutation and feasibility queries.

Use bounded C++ checks with an explicit loop bound and state-machine checks for transitions as described in the master gates.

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
./build/dev/core_tests --gtest_filter='CircuitNetworkTopology.*:CircuitNetworkJunction.*:CircuitNetworkVoltage.*:CircuitNetworkDevices.*:CircuitNetworkSupply.*:CircuitNetworkPhases.*:CircuitNetworkPower.*:CircuitNetworkHeating.*:CircuitNetworkConversion.*:CircuitNetworkProtection.*'
ctest --preset headless -R '^(PowerDistribution|UtilityPower)[.]'
```

## Rollback and exit

Invalidate candidate outputs and retain only the previous committed frame. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
