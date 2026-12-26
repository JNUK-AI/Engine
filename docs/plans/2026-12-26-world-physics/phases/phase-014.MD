# Phase 014 · Waves and optical transport

[Master plan](../PLAN.md) · Previous [Phase 013](./phase-013.MD) · Next [Phase 015](./phase-015.MD) · [Release gates](../PLAN.md#delivery-rules)

**Planned · Orion · Areas 6**

Requires 012 · Add `O.R481–495` · Amend — · No retirements

Resolve causal propagation and optical exchanges at suitable spatial scales.

## Entry and controls

- Confirm the prerequisite exits and the baseline `sysml-verify` result. Run the controls below before edits. Record any baseline failure separately. Recheck proposed IDs and files against the active branch.
- **Existing control suites** — `O.R08` `Raster`.
- **Primary risk** — A 60 Hz field step aliases real wave propagation. Test this failure before enabling the new path.

## Contract and work packages

Each row is one work package and one standalone leaf.

Create the `ADD` targets once per file. Edit `MODIFY` targets in place. Bind one planned symbol per row with `@satisfies` and the local ID.

Preserve existing bindings. Count declarations and helpers before merge. Keep the total within ten symbols per leaf and one implementation file.

| Action | ID | Area | Requirement | Owner | Symbol | Suite | Phase |
|---|---|---|---|---|---|---|---|
| `ADD` | `O.R481` | 6 | Orion shall support propagating electromagnetic waves with finite propagation speed. | `src/orion/WavePropagation.cpp` | `wavePropagationPropagation` | `WavePropagationPropagation` | 014 |
| `ADD` | `O.R482` | 6 | Orion shall calculate propagation delay through supported media. | `src/orion/WavePropagation.cpp` | `wavePropagationDelay` | `WavePropagationDelay` | 014 |
| `ADD` | `O.R483` | 6 | Orion shall represent electromagnetic wave amplitude, frequency, phase and polarisation. | `src/orion/WavePropagation.cpp` | `wavePropagationPolarisation` | `WavePropagationPolarisation` | 014 |
| `ADD` | `O.R484` | 6 | Orion shall calculate electromagnetic reflection and transmission across supported material boundaries. | `src/orion/WavePropagation.cpp` | `wavePropagationInterface` | `WavePropagationInterface` | 014 |
| `ADD` | `O.R485` | 6 | Orion shall calculate refraction using applicable frequency-dependent material properties. | `src/orion/WavePropagation.cpp` | `wavePropagationRefraction` | `WavePropagationRefraction` | 014 |
| `ADD` | `O.R486` | 6 | Orion shall support electromagnetic diffraction around obstacles and apertures. | `src/orion/WavePropagation.cpp` | `wavePropagationDiffraction` | `WavePropagationDiffraction` | 014 |
| `ADD` | `O.R487` | 6 | Orion shall support constructive and destructive interference between coherent waves. | `src/orion/WavePropagation.cpp` | `wavePropagationInterference` | `WavePropagationInterference` | 014 |
| `ADD` | `O.R488` | 6 | Orion shall calculate electromagnetic absorption and associated material energy transfers. | `src/orion/WavePropagation.cpp` | `wavePropagationAbsorption` | `WavePropagationAbsorption` | 014 |
| `ADD` | `O.R489` | 6 | Orion shall calculate electromagnetic Doppler shifts using the selected propagation model. | `src/orion/WavePropagation.cpp` | `wavePropagationDoppler` | `WavePropagationDoppler` | 014 |
| `ADD` | `O.R490` | 6 | Orion shall support frequency-dependent dispersion and attenuation within declared material ranges. | `src/orion/WavePropagation.cpp` | `wavePropagationDispersion` | `WavePropagationDispersion` | 014 |
| `ADD` | `O.R491` | 6 | Orion shall represent optical radiation using spectral or documented spectral approximation models. | `src/orion/SpectralTransport.cpp` | `spectralTransportSpectrum` | `SpectralTransportSpectrum` | 014 |
| `ADD` | `O.R492` | 6 | Orion shall account for optical energy during reflection, transmission and absorption. | `src/orion/SpectralTransport.cpp` | `spectralTransportBalance` | `SpectralTransportBalance` | 014 |
| `ADD` | `O.R493` | 6 | Orion shall calculate supported atmospheric scattering from participating material properties. | `src/orion/SpectralTransport.cpp` | `spectralTransportScattering` | `SpectralTransportScattering` | 014 |
| `ADD` | `O.R494` | 6 | Orion shall couple absorbed optical radiation to the thermodynamic energy balance. | `src/orion/SpectralTransport.cpp` | `spectralTransportHeating` | `SpectralTransportHeating` | 014 |
| `ADD` | `O.R495` | 6 | Orion shall prevent duplicate energy accounting between optical, electromagnetic and thermal radiation models. | `src/orion/SpectralTransport.cpp` | `spectralTransportOwnership` | `SpectralTransportOwnership` | 014 |

## Model and implementation order

1. Edit `model/Orion.sysml` first. Use the suite column for the verification definition.

   For a new requirement use the same name with a lower-case initial for the requirement usage. Keep existing names for amendments. Set the subject to `Orion`.

   Allocate shared behaviour to editor and player. Keep test harness checks in the verification tooling and preserve existing allocations. Wire all ports, parts and actions.

   Use existing module directories.
2. Add each local clause to `ARCHITECTURE.md`. Pair `@NormativeRef` and `@VerificationTrace` with its row, component, test path and proof.

   Update `verification/TCB.md` with the boundary below. Add no trusted file exemption. Keep prior evidence for unaffected behaviour.
3. Register `tests/CorePhysics014Tests.cpp` in `core_tests` and the trace source list. Write an active test per suite.

   For modifications extend the original suite. Confirm a failing case for the intended reason before production edits. Include a negative case, a recovery case and an unchanged control.
4. Declare the band, grid, material dispersion, stable step and boundary conditions. Use bounded full-wave grids for resolved regions, transmission lines, rays or wave approximations elsewhere. Track phase and polarisation. Transfer absorbed energy to phase 007 only once.
5. Integrate with Orion core through the existing registry or the verification harness. Keep host effects separate from solver state. Update CMake, source lists and project documentation.

## Evidence to collect

**Independent checks.** Measure vacuum pulse delay, refraction, polarised reflection, slit diffraction, coherent cancellation, moving-source shift, scattering and absorption. Refine time and space. Reject a grid outside its stability bound.

**Formal boundary.** Passive reflected, transmitted and absorbed energy balances incident energy. A vacuum front cannot arrive before distance divided by light speed within resolution. Derive a separate local property per row in `verification/smt/Rnn.py`.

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
./build/dev/core_tests --gtest_filter='WavePropagationPropagation.*:WavePropagationDelay.*:WavePropagationPolarisation.*:WavePropagationInterface.*:WavePropagationRefraction.*:WavePropagationDiffraction.*:WavePropagationInterference.*:WavePropagationAbsorption.*:WavePropagationDoppler.*:WavePropagationDispersion.*:SpectralTransportSpectrum.*:SpectralTransportBalance.*:SpectralTransportScattering.*:SpectralTransportHeating.*:SpectralTransportOwnership.*'
ctest --preset headless -R '^(Raster)[.]'
```

## Rollback and exit

Stop the unresolved run and report the violated scale bound. Preserve original assets, inputs and failure traces. Re-run the listed controls before re-enabling the phase.

- [ ] Validate the model and proof boundary before source changes.
- [ ] Confirm test failure then success for each row. Check binding counts and rollback.
- [ ] Pass the regression suites, reference checks and applicable Vanguard gates with no unexplained residuals.
- [ ] Record both release launches and remaining limitations. Prepare the engineering report for any substantive commit.
