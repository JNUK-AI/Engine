# Phase 001 · SI quantities and world profiles

[Master plan](../PLAN.md) · Next [Phase 002](./phase-002.MD) · [Release gates](../PLAN.md#delivery-rules)

**Implemented · Orion · Area 1**

[Engineering report and verification results](../../../reports/commits/2026-12-26-world-physics-001.md)

Requires Baseline · Add `O.R319–328` · Amend — · No retirements

Make units part of the type system. Pin the `BIPM` defining constants and the `CODATA` 2022 release separately from local conditions.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R04` `SimulationChecks`, `O.R06` `Persistence`, `O.R11` `WorldSystems`.
- **Primary risk** — Profile leakage between sessions. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R319` | 1 | Quantities shall represent all seven SI base dimensions with signed integer exponents. | `include/orion/Quantity.h` | `quantityDimensions` | `QuantityDimensions` | 001 |
| `ADD` | `O.R320` | 1 | Arithmetic shall reject addition or subtraction across incompatible dimensions at compile time. | `include/orion/Quantity.h` | `quantityAddition` | `QuantityAddition` | 001 |
| `ADD` | `O.R321` | 1 | Multiplication and division shall derive result dimensions by adding or subtracting corresponding exponents. | `include/orion/Quantity.h` | `quantityProducts` | `QuantityProducts` | 001 |
| `ADD` | `O.R322` | 1 | Temperature conversions shall distinguish absolute temperatures from temperature differences. | `include/orion/Quantity.h` | `quantityTemperatureOffsets` | `QuantityTemperatureOffsets` | 001 |
| `ADD` | `O.R323` | 1 | The constants catalogue shall record each value, SI unit, source edition and uncertainty or exact status. | `src/orion/PhysicalConstants.cpp` | `physicalConstantsCatalogue` | `PhysicalConstantsCatalogue` | 001 |
| `ADD` | `O.R324` | 1 | Each Play session shall use one immutable set of universal constants and one validated environment profile. | `src/orion/PhysicalProfile.cpp` | `physicalProfileSessionConstants` | `PhysicalProfileSessionConstants` | 001 |
| `ADD` | `O.R325` | 1 | The Earth profile shall default to gravitational acceleration of 9.81 m/s² along negative Y. | `src/orion/PhysicalProfile.cpp` | `physicalProfileDefaultGravity` | `PhysicalProfileDefaultGravity` | 001 |
| `ADD` | `O.R326` | 1 | Profile validation shall reject non-finite values, incompatible units and invalid physical ranges before replacing session state. | `src/orion/PhysicalProfile.cpp` | `physicalProfileProfileValidation` | `PhysicalProfileProfileValidation` | 001 |
| `ADD` | `O.R327` | 1 | Solvers shall synchronise internal time with each 60 Hz tick boundary without rounding event times to whole ticks. | `src/orion/PhysicalClock.cpp` | `physicalClockSubtick` | `PhysicalClockSubtick` | 001 |
| `ADD` | `O.R328` | 1 | Orion shall apply Earth defaults to worlds that lack profiles without changing saved data. | `src/orion/PhysicalProfile.cpp` | `physicalProfileLegacyLoad` | `PhysicalProfileLegacyLoad` | 001 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics001Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Use seven integer exponents and separate temperature points from differences. Freeze the validated profile on Play.

   Keep tick plus bounded fractional time for events. Default to Earth. Reject constant overrides.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Compile an invalid length plus time separately. Convert 0 °C and a 1 °C interval. Open an old project, reject a non-finite override, then open a valid profile in another session.

**Formal boundary.** Dimension products add exponents. A rejected profile leaves the prior identity intact. Derive a separate local property per row in `verification/smt/Rnn.py`.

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
./build/dev/core_tests --gtest_filter='QuantityDimensions.*:QuantityAddition.*:QuantityProducts.*:QuantityTemperatureOffsets.*:PhysicalConstantsCatalogue.*:PhysicalProfileSessionConstants.*:PhysicalProfileDefaultGravity.*:PhysicalProfileProfileValidation.*:PhysicalClockSubtick.*:PhysicalProfileLegacyLoad.*'
ctest --preset headless -R '^(SimulationChecks|Persistence|WorldSystems)[.]'
```

## Rollback and exit

Use the original loader without a profile. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [x] Validate the model and proof boundary before source changes.
- [x] Confirm test failure then success for each row. Check binding counts and rollback.
- [x] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [x] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
