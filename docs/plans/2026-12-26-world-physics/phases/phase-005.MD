# Phase 005 · Material catalogue

[Master plan](../PLAN.md) · Previous [Phase 004](./phase-004.MD) · Next [Phase 006](./phase-006.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 4**

Requires 001 · Add `O.R389–393` · Amend — · No retirements

Identify a physical substance independently of its texture or rendering detail.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R05` `Assets`, `O.R08` `Raster`.
- **Primary risk** — A visual label can imply unsupported strength. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R389` | 4 | Orion shall maintain reusable physical material definitions independently of visual materials. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialDefinitions` | `PhysicalMaterialDefinitions` | 005 |
| `ADD` | `O.R390` | 4 | Material definitions shall express physical properties using dimensionally validated SI quantities. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialUnits` | `PhysicalMaterialUnits` | 005 |
| `ADD` | `O.R391` | 4 | Orion shall evaluate material properties against their declared environmental dependencies. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialDependencies` | `PhysicalMaterialDependencies` | 005 |
| `ADD` | `O.R392` | 4 | Material definitions shall record property provenance, applicable ranges and uncertainty where available. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialProvenance` | `PhysicalMaterialProvenance` | 005 |
| `ADD` | `O.R393` | 4 | Orion shall reject invalid material properties and unsupported extrapolation before simulation. | `src/orion/PhysicalMaterial.cpp` | `physicalMaterialExtrapolation` | `PhysicalMaterialExtrapolation` | 005 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics005Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Version the property evidence, validity intervals and uncertainty. Support density, elastic moduli, strength, toughness, friction, heat capacity, conductivity, expansion, latent heat, viscosity, emissivity, permittivity and permeability. Index laws by phase, moisture, deformation, pressure and temperature.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Give two finishes the same steel definition. Exercise an endpoint, an incompatible unit, a negative density and a temperature outside the data range. Reject unsupported evaluation and recover in range.

**Formal boundary.** Accepted values lie inside the declared domain. Unknown properties cannot supply a fabricated zero. Derive a separate local property per row in `verification/smt/Rnn.py`.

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
./build/dev/core_tests --gtest_filter='PhysicalMaterialDefinitions.*:PhysicalMaterialUnits.*:PhysicalMaterialDependencies.*:PhysicalMaterialProvenance.*:PhysicalMaterialExtrapolation.*'
ctest --preset headless -R '^(Assets|Raster)[.]'
```

## Rollback and exit

Detach physical assignments and preserve the visual catalogue. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
