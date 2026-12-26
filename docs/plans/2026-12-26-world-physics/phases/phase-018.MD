# Phase 018 · Physical survey and residency

[Master plan](../PLAN.md) · Previous [Phase 017](./phase-017.MD) · Next [Phase 019](./phase-019.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Resolution · Areas 7**

Requires 017 · Add `R.R362–371`, `R.R386–390` · Amend — · No retirements

Keep physical layers available across the complete 13 km × 9 km region.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `R.R01` `SurveyGrid`, `R.R11` `Streaming`, `R.R12` `TerrainDetail`, `R.R14` `SurveyMaterials`, `R.R15` `StreetGeometry`, `R.R27` `WalkerPhysics`, `R.R36` `BridgeSurvey`, `R.R37` `UnderpassSurvey`, `R.R58` `SevernCrossing`.
- **Primary risk** — Eviction erases heat or duplicates a body. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `R.R362` | 7 | Resolution shall associate participating survey features with Orion physical material definitions. | `SurveySubstance.cpp` | `surveySubstanceAssignment` | `SurveySubstanceAssignment` | 018 |
| `ADD` | `R.R363` | 7 | Resolution shall prioritise documented material evidence over inferred material assignments. | `SurveySubstance.cpp` | `surveySubstanceEvidence` | `SurveySubstanceEvidence` | 018 |
| `ADD` | `R.R364` | 7 | Resolution shall identify estimated material properties and their supporting assumptions. | `SurveySubstance.cpp` | `surveySubstanceEstimates` | `SurveySubstanceEstimates` | 018 |
| `ADD` | `R.R365` | 7 | Resolution shall preserve physical material identity across rendering detail changes. | `SurveySubstance.cpp` | `surveySubstanceIdentity` | `SurveySubstanceIdentity` | 018 |
| `ADD` | `R.R366` | 7 | Resolution shall retain simulation-induced material changes independently of authored survey assets. | `SurveySubstance.cpp` | `surveySubstanceSeparation` | `SurveySubstanceSeparation` | 018 |
| `ADD` | `R.R367` | 7 | Resolution shall construct physical boundaries from validated survey geometry and declared reconstruction assumptions. | `PhysicalSurvey.cpp` | `physicalSurveyBoundary` | `PhysicalSurveyBoundary` | 018 |
| `ADD` | `R.R368` | 7 | Resolution shall preserve distinct physical levels for bridges, tunnels, underpasses and surrounding terrain. | `PhysicalSurvey.cpp` | `physicalSurveyLevels` | `PhysicalSurveyLevels` | 018 |
| `ADD` | `R.R369` | 7 | Resolution shall maintain physical interaction with terrain independently of visible mesh resolution. | `PhysicalSurvey.cpp` | `physicalSurveySupport` | `PhysicalSurveySupport` | 018 |
| `ADD` | `R.R370` | 7 | Resolution shall apply supported environmental loads to participating structures. | `PhysicalSurvey.cpp` | `physicalSurveyLoad` | `PhysicalSurveyLoad` | 018 |
| `ADD` | `R.R371` | 7 | Resolution shall activate structural deformation only for features with sufficient physical model information. | `PhysicalSurvey.cpp` | `physicalSurveyDeformation` | `PhysicalSurveyDeformation` | 018 |
| `ADD` | `R.R386` | 7 | Resolution shall preserve physical state independently of visual tile residency. | `PhysicalResidency.cpp` | `physicalResidencyState` | `PhysicalResidencyState` | 018 |
| `ADD` | `R.R387` | 7 | Resolution shall maintain conservation balances when changing physical simulation fidelity. | `PhysicalResidency.cpp` | `physicalResidencyTransfer` | `PhysicalResidencyTransfer` | 018 |
| `ADD` | `R.R388` | 7 | Resolution shall prevent geographical travel from resetting unrelated physical processes. | `PhysicalResidency.cpp` | `physicalResidencyTravel` | `PhysicalResidencyTravel` | 018 |
| `ADD` | `R.R389` | 7 | Resolution shall preserve equivalent physical behaviour in editor Play and the standalone player. | `PhysicalResidency.cpp` | `physicalResidencyHosts` | `PhysicalResidencyHosts` | 018 |
| `ADD` | `R.R390` | 7 | Resolution shall discard disposable physical state on restart without modifying authored survey assets. | `PhysicalResidency.cpp` | `physicalResidencyRestart` | `PhysicalResidencyRestart` | 018 |

## Model and implementation order

1. Edit `model/Resolution.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Game`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `Physics018Test.cpp` in `walk_test` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Map documented materials before estimates. Include stone, brick, concrete, asphalt, soil, water, vegetation, glass, metals and rubber where supported.

   Key disposable state by stable identity. Transfer between active, reduced and dormant representations with signed balances. Gate deformation on structural evidence.
5. Integrate with the Resolution project module through the Orion registry and existing Play lifecycle. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Cross the Old Wye Bridge at deck and ground levels, a subway and the regional seam. Heat a body, travel to Aust and return. Check both hosts, restart, changed visual detail and a building without structural data.

**Formal boundary.** A representation switch preserves the complete account. Geometry, source IDs and authoring state survive Play. Assume survey alignment only at identity.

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
./build/dev/walk_test --gtest_filter='SurveySubstanceAssignment.*:SurveySubstanceEvidence.*:SurveySubstanceEstimates.*:SurveySubstanceIdentity.*:SurveySubstanceSeparation.*:PhysicalSurveyBoundary.*:PhysicalSurveyLevels.*:PhysicalSurveySupport.*:PhysicalSurveyLoad.*:PhysicalSurveyDeformation.*:PhysicalResidencyState.*:PhysicalResidencyTransfer.*:PhysicalResidencyTravel.*:PhysicalResidencyHosts.*:PhysicalResidencyRestart.*'
ctest --preset headless -R '^(SurveyGrid|Streaming|TerrainDetail|SurveyMaterials|StreetGeometry|WalkerPhysics|BridgeSurvey|UnderpassSurvey|SevernCrossing)[.]'
```

## Rollback and exit

Cancel transfer, retain the prior owner and use the static survey after restart. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
