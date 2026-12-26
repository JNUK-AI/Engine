# Python selection for the Orion pre-push hook

## Executive Summary

The shell selected a Python environment without Shapely. The hook stopped the push when the feature tests failed to import Shapely.
The Orion hook now starts Vanguard with the Python interpreter that CMake selected for the development build.

## Hook design

The `install-hooks` target installs the Vanguard hooks and copies the Orion pre-push launcher.
CMake writes the interpreter and Vanguard paths each time it configures the development build.

```mermaid
flowchart LR
    A[Configure dev] --> B[pre-push.paths]
    B --> C[Orion pre-push hook]
    C --> D[Vanguard verification]
    D --> E[Feature tests]
```

If the paths are missing, the hook stops and gives the configuration command.
The selected interpreter needs NumPy and Shapely.
The hook returns the verification result to Git.

## Quantitative results and analysis

The original hook returned 42 when the fixture put a substitute interpreter first on the search path.
The new hook used the configured interpreter and preserved the simulated gate failure code of 17.
The fixture also checked recovery after it restored the paths file.

![Checks passed by test group](figures/2026-12-26-pre-push-python.svg)

The installed hook ran all 14 feature tests with the conflicting environment active.
The separate CTest run passed all nine selected checks.

$$
N_{\mathrm{failed}} = (14 - 14) + (9 - 9) = 0
$$

## Verification evidence

- `Design.PrePush` passed in a disposable repository.
- `git hook run pre-push` passed the full Vanguard gate, including the sanitiser and fuzz checks.
- `cmake --build --preset dev --target verify_all` passed.
