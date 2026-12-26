# Phase 004 · Bodies and gravity

[Master plan](../PLAN.md) · Previous [Phase 003](./phase-003.MD) · Next [Phase 005](./phase-005.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 3**

Requires 003 · Add `O.R359–375` · Amend `O.R27` · No retirements

Replace independent acceleration literals at physical entry points with one field sample.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R21` `PayloadMotion`, `O.R26` `WalkerDynamics`, `O.R27` `WalkerJump`, `O.R28` `VehicleMotion`, `O.R29` `FourWheelDynamics`.
- **Primary risk** — Gravity can enter through both grade and body force. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `MODIFY` | `O.R27` | 3 | Walker ascent and descent shall use profile gravity in physical sessions and 9.81 m/s² in legacy sessions. | `src/orion/Navigation.cpp` | `WalkerFall::advance` | `WalkerJump` | 004 |
| `ADD` | `O.R359` | 3 | Orion shall support static, kinematic and dynamic physical bodies. | `src/orion/RigidBody.cpp` | `rigidBodyModes` | `RigidBodyModes` | 004 |
| `ADD` | `O.R360` | 3 | Dynamic bodies shall possess positive finite mass. | `src/orion/RigidBody.cpp` | `rigidBodyPositiveMass` | `RigidBodyPositiveMass` | 004 |
| `ADD` | `O.R361` | 3 | Orion shall represent each rigid body's centre of mass and inertia tensor. | `src/orion/RigidBody.cpp` | `rigidBodyInertia` | `RigidBodyInertia` | 004 |
| `ADD` | `O.R362` | 3 | Orion shall support six degrees of freedom for unconstrained dynamic rigid bodies. | `src/orion/RigidBody.cpp` | `rigidBodyFreedom` | `RigidBodyFreedom` | 004 |
| `ADD` | `O.R363` | 3 | Orion shall reject physically invalid body properties before simulation. | `src/orion/RigidBody.cpp` | `rigidBodyBodyValidation` | `RigidBodyBodyValidation` | 004 |
| `ADD` | `O.R364` | 3 | Unconstrained bodies shall retain constant linear velocity when net force equals zero. | `src/orion/RigidBody.cpp` | `rigidBodyTranslation` | `RigidBodyTranslation` | 004 |
| `ADD` | `O.R365` | 3 | Orion shall calculate linear acceleration from resultant force and mass. | `src/orion/RigidBody.cpp` | `rigidBodyAcceleration` | `RigidBodyAcceleration` | 004 |
| `ADD` | `O.R366` | 3 | Orion shall calculate rotational motion from resultant torque and the inertia tensor. | `src/orion/RigidBody.cpp` | `rigidBodyRotation` | `RigidBodyRotation` | 004 |
| `ADD` | `O.R367` | 3 | Internal mechanical interactions shall apply equal and opposite forces. | `src/orion/RigidBody.cpp` | `rigidBodyReaction` | `RigidBodyReaction` | 004 |
| `ADD` | `O.R368` | 3 | Forces applied away from the centre of mass shall contribute torque. | `src/orion/RigidBody.cpp` | `rigidBodyMoment` | `RigidBodyMoment` | 004 |
| `ADD` | `O.R369` | 3 | Orion shall apply impulses as instantaneous changes in momentum. | `src/orion/RigidBody.cpp` | `rigidBodyImpulse` | `RigidBodyImpulse` | 004 |
| `ADD` | `O.R370` | 3 | Orion shall accumulate simultaneous forces before integrating each physical substep. | `src/orion/RigidBody.cpp` | `rigidBodySuperposition` | `RigidBodySuperposition` | 004 |
| `ADD` | `O.R371` | 3 | Orion shall support configurable uniform gravitational fields. | `src/orion/GravityField.cpp` | `gravityFieldUniform` | `GravityFieldUniform` | 004 |
| `ADD` | `O.R372` | 3 | Orion shall support Newtonian gravitational attraction between participating massive bodies. | `src/orion/GravityField.cpp` | `gravityFieldAttraction` | `GravityFieldAttraction` | 004 |
| `ADD` | `O.R373` | 3 | Gravitational calculations shall use the shared universal gravitational constant. | `src/orion/GravityField.cpp` | `gravityFieldUniversalG` | `GravityFieldUniversalG` | 004 |
| `ADD` | `O.R374` | 3 | Orion shall prevent duplicate gravitational contributions from equivalent sources. | `src/orion/GravityField.cpp` | `gravityFieldDuplicateGravity` | `GravityFieldDuplicateGravity` | 004 |
| `ADD` | `O.R375` | 3 | Orion shall account for gravitational potential energy consistently with the selected gravitational model. | `src/orion/GravityField.cpp` | `gravityFieldPotential` | `GravityFieldPotential` | 004 |

### Applicability changes

Preserve all unaffected clauses and run the original tests unchanged in legacy mode.

| ID | Original SysML documentation | Proposed change to scope |
|---|---|---|
| `O.R27` | Accept one positive finite launch speed per grounded interval. Integrate ascent and descent at 9.81 metres per second squared. Stop ascent at a supplied clearance limit, reject airborne relaunch and restore grounded state on contact with support. | Walker ascent and descent shall use profile gravity in physical sessions and 9.81 m/s² in legacy sessions. |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics004Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Validate positive mass and physically realisable inertia. Integrate net loads about the centre of mass.

   Use a uniform field by default. Opt into pair attraction with explicit sources and reject coincident point singularities. Wire Motion.cpp, Navigation.cpp and VehicleDynamics.cpp through adapters.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Drop from rest for 1 s to obtain 4.905 m. Apply 10 N to 2 kg. Compare a two-body orbit, an off-centre impulse, legacy head contact and a changed gravity profile. Reject duplicate gravity.

**Formal boundary.** Pair impulses sum to zero. Uniform acceleration changes velocity by acceleration times duration. Exclude singular separations.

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
./build/dev/core_tests --gtest_filter='RigidBodyModes.*:RigidBodyPositiveMass.*:RigidBodyInertia.*:RigidBodyFreedom.*:RigidBodyBodyValidation.*:RigidBodyTranslation.*:RigidBodyAcceleration.*:RigidBodyRotation.*:RigidBodyReaction.*:RigidBodyMoment.*:RigidBodyImpulse.*:RigidBodySuperposition.*:GravityFieldUniform.*:GravityFieldAttraction.*:GravityFieldUniversalG.*:GravityFieldDuplicateGravity.*:GravityFieldPotential.*:WalkerJump.*'
ctest --preset headless -R '^(PayloadMotion|WalkerDynamics|WalkerJump|VehicleMotion|FourWheelDynamics)[.]'
```

## Rollback and exit

Restore the default legacy paths for all three consumers. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
