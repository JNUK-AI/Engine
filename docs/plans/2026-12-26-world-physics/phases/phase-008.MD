# Phase 008 · Solid damage and chemistry

[Master plan](../PLAN.md) · Previous [Phase 007](./phase-007.MD) · Next [Phase 009](./phase-009.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 4**

Requires 006, 007 · Add `O.R394–398`, `O.R409–418` · Amend — · No retirements

Support irreversible material changes without editing survey geometry.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R31` `MechanicalDamage`.
- **Primary risk** — A failed split duplicates mass. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R394` | 4 | Orion shall calculate elastic deformation from applied loads, geometry and material properties. | `src/orion/SolidResponse.cpp` | `solidResponseElastic` | `SolidResponseElastic` | 008 |
| `ADD` | `O.R395` | 4 | Orion shall retain permanent deformation when the applicable material yield criterion is exceeded. | `src/orion/SolidResponse.cpp` | `solidResponseYield` | `SolidResponseYield` | 008 |
| `ADD` | `O.R396` | 4 | Orion shall support material-dependent fracture criteria and structural separation. | `src/orion/SolidResponse.cpp` | `solidResponseFracture` | `SolidResponseFracture` | 008 |
| `ADD` | `O.R397` | 4 | Fracture events shall preserve mass, momentum and total energy within declared tolerances. | `src/orion/SolidResponse.cpp` | `solidResponseFragments` | `SolidResponseFragments` | 008 |
| `ADD` | `O.R398` | 4 | Orion shall accumulate material fatigue from repeated loading using the selected fatigue model. | `src/orion/SolidResponse.cpp` | `solidResponseFatigue` | `SolidResponseFatigue` | 008 |
| `ADD` | `O.R409` | 4 | Orion shall represent chemical substances using defined compositions and physical properties. | `src/orion/ChemicalState.cpp` | `chemicalStateSpecies` | `ChemicalStateSpecies` | 008 |
| `ADD` | `O.R410` | 4 | Chemical reactions shall conserve elemental composition and electric charge. | `src/orion/ChemicalState.cpp` | `chemicalStateStoichiometry` | `ChemicalStateStoichiometry` | 008 |
| `ADD` | `O.R411` | 4 | Orion shall account for energy absorbed or released during chemical reactions. | `src/orion/ChemicalState.cpp` | `chemicalStateEnthalpy` | `ChemicalStateEnthalpy` | 008 |
| `ADD` | `O.R412` | 4 | Orion shall calculate reaction rates using the applicable environmental conditions and reaction model. | `src/orion/ChemicalState.cpp` | `chemicalStateRates` | `ChemicalStateRates` | 008 |
| `ADD` | `O.R413` | 4 | Combustion shall consume available fuel and oxidiser according to the selected reaction model. | `src/orion/ChemicalState.cpp` | `chemicalStateCombustion` | `ChemicalStateCombustion` | 008 |
| `ADD` | `O.R414` | 4 | Combustion shall transfer reaction products and released energy into participating physical systems. | `src/orion/ChemicalState.cpp` | `chemicalStateProducts` | `ChemicalStateProducts` | 008 |
| `ADD` | `O.R415` | 4 | Orion shall calculate corrosion using material susceptibility and environmental exposure. | `src/orion/MaterialAgeing.cpp` | `materialAgeingCorrosion` | `MaterialAgeingCorrosion` | 008 |
| `ADD` | `O.R416` | 4 | Orion shall model moisture absorption and release by applicable materials. | `src/orion/MaterialAgeing.cpp` | `materialAgeingSorption` | `MaterialAgeingSorption` | 008 |
| `ADD` | `O.R417` | 4 | Orion shall accumulate weathering, erosion and freeze-thaw damage using material-specific models. | `src/orion/MaterialAgeing.cpp` | `materialAgeingWeathering` | `MaterialAgeingWeathering` | 008 |
| `ADD` | `O.R418` | 4 | Material degradation shall update affected physical properties while preserving conservation balances. | `src/orion/MaterialAgeing.cpp` | `materialAgeingAgeingBalance` | `MaterialAgeingAgeingBalance` | 008 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics008Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Separate recoverable strain from plastic strain. Track fatigue, fracture energy and fragment mass.

   Balance species using elemental counts and charge before rate integration. Limit reaction extent by available reactants. Transfer products to explicit receivers.

   Apply moisture, corrosion and freeze-thaw laws.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Unload below and above yield. Break a synthetic bar. Compare dry and wet cycles, zero oxidiser and a limiting reactant. Reject an unbalanced reaction and check fragment momentum about the same origin.

**Formal boundary.** Element counts and charge remain invariant. No stock becomes negative. Assume a validated constitutive domain.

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
./build/dev/core_tests --gtest_filter='SolidResponseElastic.*:SolidResponseYield.*:SolidResponseFracture.*:SolidResponseFragments.*:SolidResponseFatigue.*:ChemicalStateSpecies.*:ChemicalStateStoichiometry.*:ChemicalStateEnthalpy.*:ChemicalStateRates.*:ChemicalStateCombustion.*:ChemicalStateProducts.*:MaterialAgeingCorrosion.*:MaterialAgeingSorption.*:MaterialAgeingWeathering.*:MaterialAgeingAgeingBalance.*'
ctest --preset headless -R '^(MechanicalDamage)[.]'
```

## Rollback and exit

Restore the intact parent and remove staged fragments before retry. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
