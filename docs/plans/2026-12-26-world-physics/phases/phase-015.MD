# Phase 015 · Magnetism, storms and electronics

[Master plan](../PLAN.md) · Previous [Phase 014](./phase-014.MD) · Next [Phase 016](./phase-016.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 6**

Requires 010, 011, 013, 014 · Add `O.R499–510` · Amend — · No retirements

Connect local magnetic variation, electrical discharges and semiconductor loads.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R65` `PowerDistribution`, `O.R83` `UtilityPower`.
- **Primary risk** — A second lightning effect creates duplicate energy. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R499` | 6 | Orion shall support geographically and temporally varying planetary magnetic fields. | `src/orion/Geomagnetism.cpp` | `geomagnetismPlanet` | `GeomagnetismPlanet` | 015 |
| `ADD` | `O.R500` | 6 | Orion shall calculate magnetic declination and inclination from the selected geomagnetic model. | `src/orion/Geomagnetism.cpp` | `geomagnetismDeclination` | `GeomagnetismDeclination` | 015 |
| `ADD` | `O.R501` | 6 | Orion shall calculate magnetic compass orientation from the local resultant magnetic field. | `src/orion/Geomagnetism.cpp` | `geomagnetismCompass` | `GeomagnetismCompass` | 015 |
| `ADD` | `O.R502` | 6 | Orion shall account for local magnetic disturbances from participating materials and electrical equipment. | `src/orion/Geomagnetism.cpp` | `geomagnetismDisturbance` | `GeomagnetismDisturbance` | 015 |
| `ADD` | `O.R503` | 6 | Orion shall represent atmospheric charge separation and associated electric fields. | `src/orion/AtmosphericCharge.cpp` | `atmosphericChargeSeparation` | `AtmosphericChargeSeparation` | 015 |
| `ADD` | `O.R504` | 6 | Orion shall support electrical discharge through applicable atmospheric breakdown models. | `src/orion/AtmosphericCharge.cpp` | `atmosphericChargeBreakdown` | `AtmosphericChargeBreakdown` | 015 |
| `ADD` | `O.R505` | 6 | Electrical discharges shall account for energy transferred into heating, radiation and mechanical disturbances. | `src/orion/AtmosphericCharge.cpp` | `atmosphericChargeEnergy` | `AtmosphericChargeEnergy` | 015 |
| `ADD` | `O.R506` | 6 | Lightning events shall generate corresponding optical and acoustic signals with independent propagation delays. | `src/orion/AtmosphericCharge.cpp` | `atmosphericChargeThunder` | `AtmosphericChargeThunder` | 015 |
| `ADD` | `O.R507` | 6 | Orion shall support temperature-dependent semiconductor device models. | `src/orion/Semiconductor.cpp` | `semiconductorTemperature` | `SemiconductorTemperature` | 015 |
| `ADD` | `O.R508` | 6 | Orion shall support diode and transistor behaviour within declared operating ranges. | `src/orion/Semiconductor.cpp` | `semiconductorJunction` | `SemiconductorJunction` | 015 |
| `ADD` | `O.R509` | 6 | Orion shall calculate photovoltaic energy conversion from incident radiation and device characteristics. | `src/orion/Semiconductor.cpp` | `semiconductorPhotovoltaic` | `SemiconductorPhotovoltaic` | 015 |
| `ADD` | `O.R510` | 6 | Semiconductor devices shall account for electrical losses and associated thermal transfers. | `src/orion/Semiconductor.cpp` | `semiconductorLoss` | `SemiconductorLoss` | 015 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics015Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Transform the epoch-specific field into local axes. Separate geographic and magnetic bearings. Dispatch light, heating and acoustic events from one discharge budget. Check device temperature domains and photovoltaic irradiance before energy conversion.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Reverse a local coil, test zero horizontal field, compare flash and thunder arrivals. Sweep a diode and transistor across valid temperatures and shade a photovoltaic cell. Reject unsupported device states.

**Formal boundary.** Discharge partitions cannot exceed released energy. Electrical output plus losses cannot exceed absorbed light absent another source. Derive a separate local property per row in `verification/smt/Rnn.py`.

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
./build/dev/core_tests --gtest_filter='GeomagnetismPlanet.*:GeomagnetismDeclination.*:GeomagnetismCompass.*:GeomagnetismDisturbance.*:AtmosphericChargeSeparation.*:AtmosphericChargeBreakdown.*:AtmosphericChargeEnergy.*:AtmosphericChargeThunder.*:SemiconductorTemperature.*:SemiconductorJunction.*:SemiconductorPhotovoltaic.*:SemiconductorLoss.*'
ctest --preset headless -R '^(PowerDistribution|UtilityPower)[.]'
```

## Rollback and exit

Withdraw event candidates and preserve the previous charge and device state. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
