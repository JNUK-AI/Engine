# Phase 009 · Fluids and immersion

[Master plan](../PLAN.md) · Previous [Phase 008](./phase-008.MD) · Next [Phase 010](./phase-010.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 5**

Requires 006, 007 · Add `O.R419–434` · Amend — · No retirements

Exchange fluid and body loads on connected volumes.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R74` `GravityFlow`, `O.R132` `RunoffCarry`.
- **Primary risk** — Dry cells can create negative stock. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R419` | 5 | Orion shall represent fluid density, pressure, velocity, temperature and composition. | `src/orion/FluidState.cpp` | `fluidStateVariables` | `FluidStateVariables` | 009 |
| `ADD` | `O.R420` | 5 | Fluid solvers shall conserve mass across participating control volumes. | `src/orion/FluidState.cpp` | `fluidStateContinuity` | `FluidStateContinuity` | 009 |
| `ADD` | `O.R421` | 5 | Fluid solvers shall account for momentum transfers through pressure, viscosity and external forces. | `src/orion/FluidState.cpp` | `fluidStateMomentum` | `FluidStateMomentum` | 009 |
| `ADD` | `O.R422` | 5 | Fluid solvers shall account for internal, kinetic and gravitational energy transfers. | `src/orion/FluidState.cpp` | `fluidStateEnergy` | `FluidStateEnergy` | 009 |
| `ADD` | `O.R423` | 5 | Orion shall support compressible and incompressible fluid models. | `src/orion/FluidState.cpp` | `fluidStateCompressibility` | `FluidStateCompressibility` | 009 |
| `ADD` | `O.R424` | 5 | Orion shall determine fluid properties from applicable equations of state and material definitions. | `src/orion/FluidState.cpp` | `fluidStateStateLaw` | `FluidStateStateLaw` | 009 |
| `ADD` | `O.R425` | 5 | Orion shall calculate hydrostatic pressure from fluid density, elevation and gravitational acceleration. | `src/orion/Immersion.cpp` | `immersionHead` | `ImmersionHead` | 009 |
| `ADD` | `O.R426` | 5 | Orion shall calculate buoyancy from displaced fluid weight. | `src/orion/Immersion.cpp` | `immersionBuoyancy` | `ImmersionBuoyancy` | 009 |
| `ADD` | `O.R427` | 5 | Orion shall apply buoyancy forces through the centre of buoyancy. | `src/orion/Immersion.cpp` | `immersionFloatMoment` | `ImmersionFloatMoment` | 009 |
| `ADD` | `O.R428` | 5 | Orion shall account for fluid displacement caused by immersed physical bodies. | `src/orion/Immersion.cpp` | `immersionDisplacement` | `ImmersionDisplacement` | 009 |
| `ADD` | `O.R429` | 5 | Orion shall calculate free-surface water movement across connected terrain and channel volumes. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowFreeSurface` | `SurfaceFlowFreeSurface` | 009 |
| `ADD` | `O.R430` | 5 | Orion shall support wetting and drying of initially dry or submerged terrain. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowShoreline` | `SurfaceFlowShoreline` | 009 |
| `ADD` | `O.R431` | 5 | Orion shall calculate fluid resistance using relative motion and applicable material properties. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowDrag` | `SurfaceFlowDrag` | 009 |
| `ADD` | `O.R432` | 5 | Orion shall represent surface waves and their interactions with supported boundaries. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowWaves` | `SurfaceFlowWaves` | 009 |
| `ADD` | `O.R433` | 5 | Orion shall model unresolved turbulent momentum and energy transfers through declared approximations. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowTurbulence` | `SurfaceFlowTurbulence` | 009 |
| `ADD` | `O.R434` | 5 | Orion shall exchange equal and opposite interaction forces between fluids and dynamic solid bodies. | `src/orion/SurfaceFlow.cpp` | `surfaceFlowCoupling` | `SurfaceFlowCoupling` | 009 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics009Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Start with a hydrostatic column. Add pressure and viscous fluxes, a declared turbulence closure and compressible equations of state. Couple 1D channels, 2D free surfaces and local 3D volumes through signed face fluxes. Reserve multiphase refinement for resolved boundaries.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Check pressure at two depths, laminar pipe flow, a floating block, off-centre immersion, sinking and dry-bed advance. Send a wave across a resolution boundary and reflect it from a wall.

**Formal boundary.** Shared face fluxes cancel. Displaced water and supported weight balance at equilibrium. Bound dry-cell withdrawals.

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
./build/dev/core_tests --gtest_filter='FluidStateVariables.*:FluidStateContinuity.*:FluidStateMomentum.*:FluidStateEnergy.*:FluidStateCompressibility.*:FluidStateStateLaw.*:ImmersionHead.*:ImmersionBuoyancy.*:ImmersionFloatMoment.*:ImmersionDisplacement.*:SurfaceFlowFreeSurface.*:SurfaceFlowShoreline.*:SurfaceFlowDrag.*:SurfaceFlowWaves.*:SurfaceFlowTurbulence.*:SurfaceFlowCoupling.*'
ctest --preset headless -R '^(GravityFlow|RunoffCarry)[.]'
```

## Rollback and exit

Return to a verified coarse representation only after a balanced transfer. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
