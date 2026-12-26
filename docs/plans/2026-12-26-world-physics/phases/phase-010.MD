# Phase 010 · Atmosphere and water cycle

[Master plan](../PLAN.md) · Previous [Phase 009](./phase-009.MD) · Next [Phase 011](./phase-011.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 5**

Requires 008, 009 · Add `O.R435–448`, `O.R454–458` · Amend — · No retirements

Carry water and sediment through a rotating planetary frame.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R132` `RunoffCarry`, `O.R271` `WeatherSeries`, `O.R272` `WeatherContinuity`, `O.R315` `WaterSecond`, `O.R318` `DryRecession`.
- **Primary risk** — Two layers can apply the same rainfall. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R435` | 5 | Orion shall represent spatially varying atmospheric pressure, density, temperature and humidity. | `src/orion/Atmosphere.cpp` | `atmosphereAirState` | `AtmosphereAirState` | 010 |
| `ADD` | `O.R436` | 5 | Orion shall calculate atmospheric motion from pressure gradients, gravity and applicable external forces. | `src/orion/Atmosphere.cpp` | `atmosphereWind` | `AtmosphereWind` | 010 |
| `ADD` | `O.R437` | 5 | Orion shall account for atmospheric buoyancy arising from density differences. | `src/orion/Atmosphere.cpp` | `atmosphereConvection` | `AtmosphereConvection` | 010 |
| `ADD` | `O.R438` | 5 | Orion shall calculate wind interaction with terrain, vegetation, structures and dynamic bodies. | `src/orion/Atmosphere.cpp` | `atmosphereShelter` | `AtmosphereShelter` | 010 |
| `ADD` | `O.R439` | 5 | Orion shall transport atmospheric heat, moisture and participating chemical species. | `src/orion/Atmosphere.cpp` | `atmosphereTransport` | `AtmosphereTransport` | 010 |
| `ADD` | `O.R440` | 5 | Orion shall support atmospheric boundary conditions supplied by environmental profiles or time-dependent observations. | `src/orion/Atmosphere.cpp` | `atmosphereForcing` | `AtmosphereForcing` | 010 |
| `ADD` | `O.R441` | 5 | Orion shall transfer evaporated water and associated energy into the atmosphere. | `src/orion/WaterCycle.cpp` | `waterCycleEvaporation` | `WaterCycleEvaporation` | 010 |
| `ADD` | `O.R442` | 5 | Orion shall calculate condensation using local thermodynamic conditions and available water vapour. | `src/orion/WaterCycle.cpp` | `waterCycleCondensation` | `WaterCycleCondensation` | 010 |
| `ADD` | `O.R443` | 5 | Orion shall support precipitation as liquid water, snow and hail. | `src/orion/WaterCycle.cpp` | `waterCyclePrecipitation` | `WaterCyclePrecipitation` | 010 |
| `ADD` | `O.R444` | 5 | Orion shall calculate infiltration and subsurface water movement using applicable ground properties. | `src/orion/WaterCycle.cpp` | `waterCycleInfiltration` | `WaterCycleInfiltration` | 010 |
| `ADD` | `O.R445` | 5 | Orion shall account for vegetation interception, uptake and transpiration. | `src/orion/WaterCycle.cpp` | `waterCycleVegetation` | `WaterCycleVegetation` | 010 |
| `ADD` | `O.R446` | 5 | Orion shall preserve water mass across atmospheric, surface, subsurface and infrastructure transfers. | `src/orion/WaterCycle.cpp` | `waterCycleBalance` | `WaterCycleBalance` | 010 |
| `ADD` | `O.R447` | 5 | Orion shall calculate sediment entrainment, transport and deposition using local flow conditions and material properties. | `src/orion/WaterCycle.cpp` | `waterCycleSediment` | `WaterCycleSediment` | 010 |
| `ADD` | `O.R448` | 5 | Terrain erosion and deposition shall preserve participating material mass across geometry changes. | `src/orion/WaterCycle.cpp` | `waterCycleBedChange` | `WaterCycleBedChange` | 010 |
| `ADD` | `O.R454` | 5 | Orion shall represent planetary rotation using a configurable angular velocity and rotation axis. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameSpin` | `PlanetaryFrameSpin` | 010 |
| `ADD` | `O.R455` | 5 | Orion shall calculate Coriolis acceleration within rotating reference frames. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameCoriolis` | `PlanetaryFrameCoriolis` | 010 |
| `ADD` | `O.R456` | 5 | Orion shall account for centrifugal acceleration without duplicating effective gravitational contributions. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameCentrifugal` | `PlanetaryFrameCentrifugal` | 010 |
| `ADD` | `O.R457` | 5 | Orion shall calculate solar exposure from geographical position, planetary orientation and simulation time. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameSun` | `PlanetaryFrameSun` | 010 |
| `ADD` | `O.R458` | 5 | Orion shall support seasonal and large-scale atmospheric circulation boundary conditions. | `src/orion/PlanetaryFrame.cpp` | `planetaryFrameSeasons` | `PlanetaryFrameSeasons` | 010 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics010Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Choose either effective gravity or gravity plus centrifugal acceleration. Apply Coriolis acceleration to relative motion. Supply seasonal forcing, wind loads and heat. Transfer vapour, droplets, snow, hail, vegetation stores, soil water and sediment by named routes.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Use an isothermal column, a sheltered obstacle, reversed latitude, closed condensation, sediment deposition and a missed observation. Compare a dry interval with 60 explicit ticks. Reconcile elemental products from phase 008.

**Formal boundary.** Coriolis force does no work. Water and bed mass include all in-flight stores. Assume prescribed boundary fluxes.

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
./build/dev/core_tests --gtest_filter='AtmosphereAirState.*:AtmosphereWind.*:AtmosphereConvection.*:AtmosphereShelter.*:AtmosphereTransport.*:AtmosphereForcing.*:WaterCycleEvaporation.*:WaterCycleCondensation.*:WaterCyclePrecipitation.*:WaterCycleInfiltration.*:WaterCycleVegetation.*:WaterCycleBalance.*:WaterCycleSediment.*:WaterCycleBedChange.*:PlanetaryFrameSpin.*:PlanetaryFrameCoriolis.*:PlanetaryFrameCentrifugal.*:PlanetaryFrameSun.*:PlanetaryFrameSeasons.*'
ctest --preset headless -R '^(RunoffCarry|WeatherSeries|WeatherContinuity|WaterSecond|DryRecession)[.]'
```

## Rollback and exit

Disable coupled forcing and restore opening weather and soil stocks together. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
