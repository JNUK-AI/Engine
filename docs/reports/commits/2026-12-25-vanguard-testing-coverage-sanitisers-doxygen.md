# Engineering Report: Vanguard Testing, Coverage, Sanitisers and Doxygen Gates

## Executive Summary

This commit configures the four remaining Vanguard `v1.3.0` sections in `vanguard.toml`: `[doxygen]`, `[coverage]`, `[sanitisers]` and `[testing]`. It adds a header umbrella translation unit, a `libFuzzer` harness for `orion::Underpass` and a dedicated `Doxyfile.vanguard.in` template. It also registers matching CTest targets and fixes the sole missing field comment in `include/orion/Continuity.h`. All 12 testing-matrix gates pass across all 11 canonical categories with zero waivers and zero C++23 exemptions.

## Architecture and Gate Integration

The configured gates connect CMake targets, `model/Orion.sysml` and `vanguard.toml` into one repeatable verification pipeline. Two `EXCLUDE_FROM_ALL` object targets (`orion_doxygen_umbrella` and `orion_fuzz_underpass`) supply exact compile commands without altering runtime binaries. `ModuleDagSpec` declares `doxygenDeps` and `fuzzDeps` so `ARCH-001` and `MISRA-M23-022` stay green.

```mermaid
flowchart TD
    A["vanguard.toml"] --> B["[doxygen]: Doxyfile.vanguard + IncludeUmbrella.cpp"]
    A --> C["[coverage]: gcov on Core*Tests.cpp"]
    A --> D["[sanitisers]: libFuzzer + ASan/UBSan suites"]
    A --> E["[testing]: 12 gates across 11 categories"]
    B --> F["CTest: doxygen_coverage_check"]
    C --> G["CTest: host_coverage_check"]
    D --> H["CTest: host_sanitisers_and_fuzz_check"]
    E --> I["CTest: test_matrix_check"]
    I --> J["sysml-verify (pre-push gate)"]
```

In `tests/fuzz/FuzzUnderpass.cpp`, the payload writer uses byte-by-byte output inside `namespace fuzz` to avoid `reinterpret_cast` (`MISRA-M23-002`). In `include/orion/Continuity.h`, the `confirmations` comment now precedes the field declaration so Clang attaches a `FullComment`.

## Mathematical and Threshold Analysis

The `[coverage]` gate evaluates exact rational counts from `gcov` against configured decimal floors across `include/`:

$$
\frac{L_{\text{cov}}}{L_{\text{tot}}} = \frac{101}{108} \approx 93.5\% \ge 90.0\%
$$

$$
\frac{F_{\text{cov}}}{F_{\text{tot}}} = \frac{24}{25} = 96.0\% \ge 95.0\%
$$

$$
\frac{B_{\text{cov}}}{B_{\text{tot}}} = \frac{85}{152} \approx 55.9\% \ge 50.0\%
$$

Every measured header file also satisfies the per-file line floor of 90.0%. The `[doxygen]` gate verifies complete AST documentation coverage across all 48 public headers in `include/`:

$$
\frac{D_{\text{doc}}}{D_{\text{tot}}} = \frac{2603}{2603} = 100.0\%
$$

The `[testing]` gate uses `profile = "application"` with `require_explicit_waivers = true` and achieves full taxonomy closure without waivers:

$$
|C_{\text{passed}}| = 11, \qquad |C_{\text{canonical}}| = 11, \qquad |W| = 0
$$

## Quantitative Findings and Visualisations

The chart below compares measured `gcov` coverage against configured floors and plots wall-clock durations for all 9 Vanguard CTest targets.

![Orion Vanguard Coverage and CTest Gate Metrics Chart](figures/2026-12-25-vanguard-gates-summary.svg)

| Matrix Gate | Category | Driver | Checks | Wall Time (s) | Peak RSS (kB) |
| --- | --- | --- | --- | --- | --- |
| `unit_core` | `unit` | `ctest` | 432 | 3.616 | 20,816 |
| `unit_python_features` | `unit` | `python_unittest` | 14 | 0.168 | 49,370 |
| `smoke_control` | `smoke` | `ctest` | 12 | 0.147 | 19,633 |
| `integration_host` | `integration` | `command` | 27 | 1.462 | 237,077 |
| `system_e2e` | `system` | `command` | 10 | 8.775 | 385,692 |
| `coverage_core` | `coverage` | `cpp_coverage` | 4 | 14.597 | 546,669 |
| `fuzz_sanitisers` | `fuzz` | `cpp_sanitisers` | 2 | 60.617 | 440,542 |
| `performance_core` | `performance` | `command` | 432 | 1.750 | 20,915 |
| `security_static` | `security` | `static_security` | 154 | 0.230 | 0 |
| `resilience_core` | `resilience` | `command` | 18 | 0.055 | 16,987 |
| `usability_cli` | `usability` | `command` | 1 | 0.025 | 13,108 |
| `accessibility_cli` | `accessibility` | `command` | 1 | 0.028 | 13,038 |

## Verification and Evidence

All checks below ran on the `dev` build using Mesa software rendering for headless host and graphics tests:

- `cmake --preset dev && cmake --build --preset dev`: passed with `check-source` green.
- `python3 tools/vanguard/vanguard.py format .`: passed (210 files).
- `python3 tools/vanguard/vanguard.py dag .`: passed.
- `python3 tools/vanguard/vanguard.py ste100 . build/dev`: passed (498 files, 11,629 sentences).
- `python3 tools/vanguard/vanguard.py code-standards . build/dev`: passed (`python=355`, `cpp=210`, `cpp23_exemptions=0`, `findings=0`).
- `python3 tools/vanguard/vanguard.py doxygen . build/dev`: passed (1,359 HTML, 769 XML, 2,603 declarations documented).
- `python3 tools/vanguard/vanguard.py coverage . build/dev`: passed (lines 93.5%, functions 96.0%, branches 55.9%).
- `python3 tools/vanguard/vanguard.py sanitisers . build/dev`: passed (5/5 completeness, 2,000 `libFuzzer` runs, `ASan`/`UBSan`).
- `python3 tools/vanguard/vanguard.py test-matrix . build/dev`: passed (`gates=12`, `categories=11/11`, `waivers=0`).
- `/usr/bin/python3 tools/vanguard/vanguard.py sysml-verify . build/dev`: passed (formal proofs, `test-matrix`, `code-standards` and `commit-report`).
- `ctest --preset headless -R '^(doxygen_coverage_check|host_coverage_check|host_sanitisers_and_fuzz_check|test_matrix_check|webkit_format_check|module_dag_check|code_standards_check|ste100_style_check|commit_report_check)$'`: 9 of 9 passed (289.83 s).

### Environment Notes

Outside the sandbox, `/home/jon/.venv/bin/python3` precedes `/usr/bin/python3` and lacks `shapely`. Use `/usr/bin/python3` (matching CMake and CTest) when invoking `sysml-verify`. Physical GPU runs were not re-executed in this commit.
