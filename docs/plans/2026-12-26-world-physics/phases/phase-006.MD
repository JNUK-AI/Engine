# Phase 006 · Contact and mechanical constraints

[Master plan](../PLAN.md) · Previous [Phase 005](./phase-005.MD) · Next [Phase 007](./phase-007.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 3**

Requires 004, 005 · Add `O.R376–388` · Amend — · No retirements

Resolve swept contacts and joints with a bounded update.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R24` `SurfaceClearance`, `O.R26` `WalkerDynamics`, `O.R29` `FourWheelDynamics`, `O.R30` `VehicleImpact`, `O.R31` `MechanicalDamage`, `O.R35` `DeckSupport`.
- **Primary risk** — Repeated corrective impulses inject energy. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R376` | 3 | Orion shall detect contacts between supported three-dimensional collision geometries. | `src/orion/ContactSolver.cpp` | `contactSolverOverlap` | `ContactSolverOverlap` | 006 |
| `ADD` | `O.R377` | 3 | Orion shall detect intervening impacts during motion within a simulation step. | `src/orion/ContactSolver.cpp` | `contactSolverSweep` | `ContactSolverSweep` | 006 |
| `ADD` | `O.R378` | 3 | Orion shall resolve collision impulses using relative contact velocity and effective mass. | `src/orion/ContactSolver.cpp` | `contactSolverEffectiveMass` | `ContactSolverEffectiveMass` | 006 |
| `ADD` | `O.R379` | 3 | Orion shall apply material-dependent restitution during normal collision response. | `src/orion/ContactSolver.cpp` | `contactSolverRestitution` | `ContactSolverRestitution` | 006 |
| `ADD` | `O.R380` | 3 | Orion shall distinguish static friction from kinetic friction. | `src/orion/ContactSolver.cpp` | `contactSolverFrictionModes` | `ContactSolverFrictionModes` | 006 |
| `ADD` | `O.R381` | 3 | Tangential contact forces shall respect the applicable Coulomb friction limit. | `src/orion/ContactSolver.cpp` | `contactSolverCoulomb` | `ContactSolverCoulomb` | 006 |
| `ADD` | `O.R382` | 3 | Orion shall support stable resting contacts within declared numerical tolerances. | `src/orion/ContactSolver.cpp` | `contactSolverRest` | `ContactSolverRest` | 006 |
| `ADD` | `O.R383` | 3 | Collision resolution shall account for dissipated mechanical energy through declared transfers. | `src/orion/ContactSolver.cpp` | `contactSolverImpactLoss` | `ContactSolverImpactLoss` | 006 |
| `ADD` | `O.R384` | 3 | Orion shall support fixed, hinged, sliding and ball-and-socket constraints. | `src/orion/JointSolver.cpp` | `jointSolverJoints` | `JointSolverJoints` | 006 |
| `ADD` | `O.R385` | 3 | Orion shall calculate elastic restoring forces from displacement and stiffness. | `src/orion/JointSolver.cpp` | `jointSolverSpring` | `JointSolverSpring` | 006 |
| `ADD` | `O.R386` | 3 | Orion shall calculate damping forces from relative motion and damping coefficients. | `src/orion/JointSolver.cpp` | `jointSolverDamper` | `JointSolverDamper` | 006 |
| `ADD` | `O.R387` | 3 | Orion shall account for mechanical work performed by externally driven constraints. | `src/orion/JointSolver.cpp` | `jointSolverActuator` | `JointSolverActuator` | 006 |
| `ADD` | `O.R388` | 3 | Orion shall reject unresolved constraint updates that exceed declared physical tolerances. | `src/orion/JointSolver.cpp` | `jointSolverJointFailure` | `JointSolverJointFailure` | 006 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics006Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Begin with spheres, boxes and static triangles. Find the first time of impact, solve normal and friction impulses, then account for heat, actuator work and spring energy. Exercise fixed, hinge, sliding and ball joints. Limit retries.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Sweep through a thin wall, separate a pair, slide down an incline and settle a stack. Compare elastic and inelastic pairs. Exercise a damped spring and an impossible joint. Reject rather than publish penetration above tolerance.

**Formal boundary.** Normal impulse is non-negative. Friction stays within the declared cone. Include external work at driven supports.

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
./build/dev/core_tests --gtest_filter='ContactSolverOverlap.*:ContactSolverSweep.*:ContactSolverEffectiveMass.*:ContactSolverRestitution.*:ContactSolverFrictionModes.*:ContactSolverCoulomb.*:ContactSolverRest.*:ContactSolverImpactLoss.*:JointSolverJoints.*:JointSolverSpring.*:JointSolverDamper.*:JointSolverActuator.*:JointSolverJointFailure.*'
ctest --preset headless -R '^(SurfaceClearance|WalkerDynamics|FourWheelDynamics|VehicleImpact|MechanicalDamage|DeckSupport)[.]'
```

## Rollback and exit

Restore pre-contact poses and detach the new contact route. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
