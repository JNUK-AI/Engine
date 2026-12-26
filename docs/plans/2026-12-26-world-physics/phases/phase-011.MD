# Phase 011 · Acoustic transport

[Master plan](../PLAN.md) · Previous [Phase 010](./phase-010.MD) · Next [Phase 012](./phase-012.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 5**

Requires 010 · Add `O.R449–453` · Amend — · No retirements

Propagate acoustic energy before the host renders sound.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R21` `PayloadMotion`.
- **Primary risk** — Playback gain changes simulated energy. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R449` | 5 | Orion shall calculate acoustic propagation speed from the participating medium's physical properties. | `src/orion/AcousticField.cpp` | `acousticFieldSpeed` | `AcousticFieldSpeed` | 011 |
| `ADD` | `O.R450` | 5 | Orion shall account for acoustic propagation delay between sources and receivers. | `src/orion/AcousticField.cpp` | `acousticFieldDelay` | `AcousticFieldDelay` | 011 |
| `ADD` | `O.R451` | 5 | Orion shall support acoustic reflection, absorption, transmission and diffraction. | `src/orion/AcousticField.cpp` | `acousticFieldPaths` | `AcousticFieldPaths` | 011 |
| `ADD` | `O.R452` | 5 | Orion shall calculate Doppler shifts from relative motion through the propagation medium. | `src/orion/AcousticField.cpp` | `acousticFieldDoppler` | `AcousticFieldDoppler` | 011 |
| `ADD` | `O.R453` | 5 | Orion shall account for acoustic energy generation, transport and dissipation. | `src/orion/AcousticField.cpp` | `acousticFieldEnergy` | `AcousticFieldEnergy` | 011 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics011Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Publish timestamped source events and paths through material media. Split reflected, absorbed, transmitted and diffracted energy. Apply medium-relative motion. Keep audio device gain outside physics.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Check a 340 m path in a synthetic 340 m/s medium, an occluded receiver, a moving source and a vacuum gap. Mute audio and compare physical accounts.

**Formal boundary.** Arrival cannot precede emission. Passive path fractions sum to at most one. Record unresolved outgoing energy.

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
./build/dev/core_tests --gtest_filter='AcousticFieldSpeed.*:AcousticFieldDelay.*:AcousticFieldPaths.*:AcousticFieldDoppler.*:AcousticFieldEnergy.*'
ctest --preset headless -R '^(PayloadMotion)[.]'
```

## Rollback and exit

Detach the physical audio consumer and retain the event stream. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
