# Orion verification with Vanguard

## Executive Summary

The project now uses Vanguard `ef3c1d3` in place of `2291316`. The updated checker rejected 172 existing mutation controls.
Each corrected obligation retains its original claim and covers every previously admitted input.

## Verification design

The fourth query requires a passing example for the fault model. The earlier counterexample test accepted faults that always failed.
The manifest also requires temporal progress checks and rejects unreferenced proof scripts.

```mermaid
flowchart LR
    Model[Model scope] --> Proof[Original claim]
    Proof --> Sound[No counterexample]
    Proof --> Witness[Valid example]
    Proof --> Fault[Fault model]
    Fault --> Reject[Failing example]
    Fault --> Accept[Passing example]
```

The test matrix now reads the two host counts from CTest output. The fuzz gate checks the complete target inventory.
The underpass harness checks finite support, stable cuts and non-empty rejection messages.
The original harness failed the new assertion requirement.
The history model checks eventual exhaustion under fair undo without further commits or redos.

## Quantitative analysis

The checker found 145 controls that already met the new condition.
For 142 obligations the new control admits a boundary or removes a specific assumption.
The other 30 changes exercise a calculation fault or add a limiting case.

![Proof controls by category](figures/2026-12-26-vanguard-proof-controls.svg)

$$
N = 145 + 142 + 30 = 317
$$

## Test evidence

The pinned driver passed all 317 individual obligations. A separate comparison checked original domain inclusion, claim equivalence and witness overlap.
The temporal checker visited 2209 distinct states. Its fairness assumptions appear in the verification boundary.

The design, formatting, module dependency and prose checks passed.
The sandbox prevented LeakSanitizer from inspecting traced processes.
The full run outside the sandbox passed all 11 testing disciplines, including the sanitiser and fuzz checks.
The standards scan found no violations across 356 Python and 210 C++ files.

These checks cover the stated model properties. They do not establish every runtime behaviour.
