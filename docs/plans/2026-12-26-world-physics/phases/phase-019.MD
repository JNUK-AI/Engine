# Phase 019 · Travel and moving objects

[Master plan](../PLAN.md) · Previous [Phase 018](./phase-018.MD) · Next [Phase 020](./phase-020.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Resolution · Areas 7**

Requires 018 · Add `R.R372–376` · Amend `R.R28` · No retirements

Use the same surface conditions for player and autonomous contacts.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `R.R03` `Walking`, `R.R06` `Flight`, `R.R27` `WalkerPhysics`, `R.R28` `PlayerMovement`, `R.R29` `Driving`, `R.R30` `CarSuspension`, `R.R31` `DrivingImpact`, `R.R32` `VehicleCondition`, `R.R52` `AutomaticTraffic`.
- **Primary risk** — A teleport bypasses conservation. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `MODIFY` | `R.R28` | 7 | Ground movement shall limit the 30 m/s² acceleration and braking demand by available traction in physical sessions. | `Chepstow.cpp` | `groundAcceleration` | `PlayerMovement` | 019 |
| `ADD` | `R.R372` | 7 | Resolution shall supply shared environmental and material properties to participating pedestrian and vehicle models. | `PhysicalTravel.cpp` | `physicalTravelInputs` | `PhysicalTravelInputs` | 019 |
| `ADD` | `R.R373` | 7 | Resolution shall calculate available surface traction from participating contact materials and environmental conditions. | `PhysicalTravel.cpp` | `physicalTravelGrip` | `PhysicalTravelGrip` | 019 |
| `ADD` | `R.R374` | 7 | Resolution shall exchange mechanical and thermal energy between participating vehicles and their surroundings. | `PhysicalTravel.cpp` | `physicalTravelHeat` | `PhysicalTravelHeat` | 019 |
| `ADD` | `R.R375` | 7 | Resolution shall support movable physical objects using Orion's dynamic body capabilities. | `PhysicalTravel.cpp` | `physicalTravelObjects` | `PhysicalTravelObjects` | 019 |
| `ADD` | `R.R376` | 7 | Resolution shall apply equivalent physical interaction rules to player-controlled and autonomous vehicles. | `PhysicalTravel.cpp` | `physicalTravelParity` | `PhysicalTravelParity` | 019 |

### Applicability changes

Preserve all unaffected clauses and run the original tests unchanged in legacy mode.

| ID | Original SysML documentation | Proposed change to scope |
|---|---|---|
| `R.R28` | Accelerate and brake at 30 m/s² on the ground. On a fresh E press while supported, jump at 3.6 m/s. Preserve momentum without input in air and limit steering to 5 m/s². Respect walls, passage ceilings and decks. Holding E or pressing again in air shall not relaunch. Clear momentum on travel, flight transitions and restart. E still climbs in flight. | Ground movement shall limit the 30 m/s² acceleration and braking demand by available traction in physical sessions. |

## Model and implementation order

1. Edit `model/Resolution.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Game`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `Physics019Test.cpp` in `walk_test` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Sample support, moisture, phase and friction per contact. Route heat and contact energy to physical receivers.

   Keep WASD, jump, entry, repair and flight controls. Treat repairs, flight and map relocation as explicit external interventions. Register a movable test object in a disposable session.
5. Integrate with the Resolution project module through the Orion registry and existing Play lifecycle. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Compare dry, wet and icy starts on Bridge Street. Repeat braking for a matched autonomous car. Drop a box, collide off-centre and test travel while moving. Keep bridge rails, kerbs, jump reset and landing controls.

**Formal boundary.** Grip limits bound demand. Any momentum reset has a matching external transfer. Assume validated surface coefficients.

Derive a separate local property per row in `verification/smt/Rnn.py`. Record domain, claim, witness and mutant. Require an unsatisfiable counterexample query.

Require satisfiable witness, mutation and feasibility queries. Use bounded C++ checks with an explicit loop bound and state-machine checks for transitions as described in the master gates.

| Disciplines | Pass condition for every work package |
|---|---|
| Unit and coverage | Run `walk_test` with the listed suite names. Require positive counts and zero failures. Apply configured floors for the measured scope. |
| Smoke, integration and system | Run both hosts, the listed controls and the independent cases above. Verify default and opted-in behaviour. |
| Fuzz, security and resilience | Exercise malformed, oversized and non-finite inputs where applicable. Check bounds with sanitisers and verify recovery without partial publication. |
| Performance | Compare release time and peak memory with the same baseline workload. Report the active budget, worker count and any missed deadlines. |
| Usability and accessibility | Provide readable failure text with IDs and units. Test keyboard access and non-colour cues on exposed controls. |

Run the [master commands](../PLAN.md#delivery-rules) in the owning repository. Require non-zero C++ and Python coverage in the Orion standards scan. Record any inapplicable gate and its reason. Distinguish model results, CPU behaviour, software rendering, hardware rendering and sanitiser evidence.

### Focused run after registration

From the Resolution root, build the target below. Confirm that each expected suite appears in the listing before running the filter. Existing control suites can live in separate executables. Exercise those through the headless preset.

```sh
cmake --build --preset dev --target walk_test
./build/dev/walk_test --gtest_list_tests
./build/dev/walk_test --gtest_filter='PhysicalTravelInputs.*:PhysicalTravelGrip.*:PhysicalTravelHeat.*:PhysicalTravelObjects.*:PhysicalTravelParity.*:PlayerMovement.*'
ctest --preset headless -R '^(Walking|Flight|WalkerPhysics|PlayerMovement|Driving|CarSuspension|DrivingImpact|VehicleCondition|AutomaticTraffic)[.]'
```

## Rollback and exit

If relocation fails, restore the previous pose and accounting state. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
