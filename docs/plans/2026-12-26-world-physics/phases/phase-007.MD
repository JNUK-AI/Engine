# Phase 007 · Heat and phase changes

[Master plan](../PLAN.md) · Previous [Phase 006](./phase-006.MD) · Next [Phase 008](./phase-008.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 4**

Requires 003, 005 · Add `O.R399–408` · Amend — · No retirements

Connect stored energy to temperature, surroundings and phase fractions.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R08` `Raster`.
- **Primary risk** — Double counting radiation warms an isolated enclosure. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R399` | 4 | Orion shall represent absolute temperature in kelvin. | `src/orion/ThermalState.cpp` | `thermalStateKelvin` | `ThermalStateKelvin` | 007 |
| `ADD` | `O.R400` | 4 | Orion shall calculate internal energy changes from heat transfer, mechanical work and material exchange. | `src/orion/ThermalState.cpp` | `thermalStateFirstLaw` | `ThermalStateFirstLaw` | 007 |
| `ADD` | `O.R401` | 4 | Orion shall enforce non-decreasing total entropy within isolated thermodynamic systems, subject to declared numerical tolerances. | `src/orion/ThermalState.cpp` | `thermalStateEntropy` | `ThermalStateEntropy` | 007 |
| `ADD` | `O.R402` | 4 | Orion shall calculate thermal expansion and contraction using material-specific properties. | `src/orion/ThermalState.cpp` | `thermalStateExpansion` | `ThermalStateExpansion` | 007 |
| `ADD` | `O.R403` | 4 | Orion shall calculate conductive heat transfer from thermal conductivity and spatial temperature gradients. | `src/orion/ThermalState.cpp` | `thermalStateConduction` | `ThermalStateConduction` | 007 |
| `ADD` | `O.R404` | 4 | Orion shall calculate convective heat transfer between surfaces and surrounding fluids. | `src/orion/ThermalState.cpp` | `thermalStateConvection` | `ThermalStateConvection` | 007 |
| `ADD` | `O.R405` | 4 | Orion shall calculate thermal radiation exchanges using absolute temperatures and radiative material properties. | `src/orion/ThermalState.cpp` | `thermalStateEmission` | `ThermalStateEmission` | 007 |
| `ADD` | `O.R406` | 4 | Orion shall determine supported equilibrium phases from material composition, pressure and thermodynamic state. | `src/orion/ThermalState.cpp` | `thermalStatePhaseEquilibrium` | `ThermalStatePhaseEquilibrium` | 007 |
| `ADD` | `O.R407` | 4 | Orion shall account for latent heat during physical phase transitions. | `src/orion/ThermalState.cpp` | `thermalStateLatentHeat` | `ThermalStateLatentHeat` | 007 |
| `ADD` | `O.R408` | 4 | Phase transitions shall preserve mass and total energy within declared tolerances. | `src/orion/ThermalState.cpp` | `thermalStatePhaseBalance` | `ThermalStatePhaseBalance` | 007 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics007Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Use internal energy as the conserved state. Split sensible and latent contributions.

   Use a boundary for prescribed convection until air participates. Give each radiative exchange one owner. Couple thermal strain to solid response.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Mix two insulated masses, heat a slab and melt ice at fixed pressure. Check equilibrium radiation, expansion and refreezing. Reject an impossible phase fraction. Test passive heat flow in both input orders.

**Formal boundary.** Heat lost equals heat received in isolation. Check entropy production for two positive temperatures. Assume valid material curves.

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
./build/dev/core_tests --gtest_filter='ThermalStateKelvin.*:ThermalStateFirstLaw.*:ThermalStateEntropy.*:ThermalStateExpansion.*:ThermalStateConduction.*:ThermalStateConvection.*:ThermalStateEmission.*:ThermalStatePhaseEquilibrium.*:ThermalStateLatentHeat.*:ThermalStatePhaseBalance.*'
ctest --preset headless -R '^(Raster)[.]'
```

## Rollback and exit

Restore previous energy and phase fractions as one snapshot. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
