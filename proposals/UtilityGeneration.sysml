package UtilityGeneration {
    private import VanguardNormative::*;
    doc /* Planned Phase 12. Phases 6–11 are active in OrionDesign R88–R150. Allocation indicates intended responsibility only.
           Lengths use metres, rates use litres per second and step volumes use whole
           microlitres at 60 Hz. A rejected operation leaves the prior result intact. */
    part def GenerationSystem {
        doc /* Reusable offline generation, optional Play systems and inspection
               services. Project extensions supply data, policy and selections. */
        item candidate : OrionDesign::GenerationRun[0..1];
    }
    part offline : GenerationSystem;
    part editorPlay : GenerationSystem;
    part standalone : GenerationSystem;

    // Phase 12 — Balancing and inspection
    requirement <U33> networkBalance {
        subject system : GenerationSystem;
        doc /* Offer an opt-in coupled head and flow solution for branched and looped networks.
               Evaluate signed continuity at junctions including storage changes and head
               residuals per link against declared tolerances. Preserve prescribed-head operation
               by default. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U33";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate networkBalance to offline;
    allocate networkBalance to editorPlay;
    allocate networkBalance to standalone;
    verification def NetworkBalance {
        subject sut : GenerationSystem;
        doc /* Compare symmetric parallel paths and a branched network with an independent
               analytic solution. Check the legacy mode unchanged. */
        objective { verify networkBalance; }
        @VerificationTrace {
            requirementId = "U33";
            subsystem = "networkBalance";
            status = "planned";
            targetPhase = "Phase 12";
            proofScope = "Equal parallel branches each carry half the imposed demand.";
            smtProof = "verification/proposals/U33.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U34> solverLimits {
        subject system : GenerationSystem;
        doc /* Validate finite nonnegative tolerances and a positive iteration cap. On
               divergence, singular boundaries or exhaustion publish a diagnostic with residuals
               and affected IDs. Commit no partial stock, controls or readings. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U34";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate solverLimits to offline;
    allocate solverLimits to editorPlay;
    allocate solverLimits to standalone;
    verification def SolverLimits {
        subject sut : GenerationSystem;
        doc /* Force an unanchored component, exhaustion and a nonfinite input. Correct each and
               retry the same tick. */
        objective { verify solverLimits; }
        @VerificationTrace {
            requirementId = "U34";
            subsystem = "solverLimits";
            status = "planned";
            targetPhase = "Phase 12";
            proofScope = "A residual above tolerance cannot authorise a solve commit.";
            smtProof = "verification/proposals/U34.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U35> scenarioValidation {
        subject system : GenerationSystem;
        doc /* Report coverage, unreachable loads, capacity violations, unserved volume, pressure
               extrema and conservation residuals by scenario and stable ID. Apply explicit
               acceptance limits and distinguish missing measurements from passes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U35";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate scenarioValidation to offline;
    verification def ScenarioValidation {
        subject sut : GenerationSystem;
        doc /* Inject one violation of each kind into a passing graph. Check exact IDs, threshold
               equality and absent evidence. */
        objective { verify scenarioValidation; }
        @VerificationTrace {
            requirementId = "U35";
            subsystem = "scenarioValidation";
            status = "planned";
            targetPhase = "Phase 12";
            proofScope = "Positive unmet volume breaches a zero shortfall allowance.";
            smtProof = "verification/proposals/U35.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U36> generationBudgets {
        subject system : GenerationSystem;
        doc /* Measure generation time, peak memory and fixed-step latency distribution for a
               versioned workload, hardware description and sample count. Compare with declared
               limits. Report missing samples as unevaluated. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U36";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate generationBudgets to offline;
    allocate generationBudgets to editorPlay;
    allocate generationBudgets to standalone;
    verification def GenerationBudgets {
        subject sut : GenerationSystem;
        doc /* Run sparse and dense workloads and exceed each limit independently. Compare
               outputs with profiling disabled. */
        objective { verify generationBudgets; }
        @VerificationTrace {
            requirementId = "U36";
            subsystem = "generationBudgets";
            status = "planned";
            targetPhase = "Phase 12";
            proofScope = "Exceeding memory alone prevents a joint performance pass.";
            smtProof = "verification/proposals/U36.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U37> evidenceSelection {
        subject system : GenerationSystem;
        doc /* Expose independent class and service filters by selected attribute. Preserve mixed
               evidence and an explicit unknown state. Filtering changes only inspection
               visibility and leaves simulation, terrain and other picks untouched. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U37";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate evidenceSelection to editorPlay;
    allocate evidenceSelection to standalone;
    verification def EvidenceSelection {
        subject sut : GenerationSystem;
        doc /* Filter inferred route and surveyed diameter independently on one asset. Toggle
               unknown fields and compare step state. */
        objective { verify evidenceSelection; }
        @VerificationTrace {
            requirementId = "U37";
            subsystem = "evidenceSelection";
            status = "planned";
            targetPhase = "Phase 12";
            proofScope = "A hidden class remains invisible when its service is enabled.";
            smtProof = "verification/proposals/U37.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U38> diagnosticTrace {
        subject system : GenerationSystem;
        doc /* Resolve each pick to its stable feature, field lineage, generation run, review
               status and optional completed-step reading. Retain signed flow and explicit units.
               Distinguish simulation output from source data. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U38";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate diagnosticTrace to editorPlay;
    allocate diagnosticTrace to standalone;
    verification def DiagnosticTrace {
        subject sut : GenerationSystem;
        doc /* Pick coincident assets, a disconnected observation and a reversed link. Retain an
               old snapshot through restart without presenting it as live. */
        objective { verify diagnosticTrace; }
        @VerificationTrace {
            requirementId = "U38";
            subsystem = "diagnosticTrace";
            status = "planned";
            targetPhase = "Phase 12";
            proofScope = "A retained report from another session cannot be current.";
            smtProof = "verification/proposals/U38.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }
}
