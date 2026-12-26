# Utility promotion table parser

## Executive Summary

The architecture table uses backticks around requirement and proposal identifiers.
The previous parser expected plain text and missed all 231 promotion rows.
The corrected parser accepts either format for each identifier and checks that each opening backtick has a matching closing backtick.

## Architecture table parser behaviour

The parser returns the identifiers, test suite and source path for each row.
The existing checks compare these fields with the model for `R88` through `R318`.

```mermaid
flowchart LR
    A[Architecture table] --> B[Read identifier pairs]
    B --> C[Check suite and source path]
    D[Orion model] --> C
    C --> E[Resolution water checks]
```

## Quantitative results and analysis

The regression test exercises plain, mixed and paired markup.
It rejects three forms of incomplete markup.
The complete table maps 231 active requirements to 116 promoted proposals.

![Water dependencies by phase](figures/2026-12-26-water-dependencies.svg)

Resolution verified all water dependencies across both groups.

$$
N_{\mathrm{links}} = 51 + 512 = 563
$$

## Evidence

- `python3 -B verification/check_utility_proposals.py` passed with no planned contracts.
- `Design.UtilityProposals` passed both parser tests.
- Resolution ran `python3 -B verification/check_water_proposals.py` and verified all 129 rules.
- Orion and Resolution passed `verify_all` and `sysml_verify`. Orion ran the sanitiser checks outside sandbox tracing.
