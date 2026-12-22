package UtilityGeneration {
    private import VanguardNormative::*;
    doc /* U01–U68 are active in OrionDesign R88–R222. U69–U73 describe planned
           composition of those capabilities. Allocations identify intended users.
           Rates are L/s, lengths metres and tick volumes whole microlitres at 60 Hz. */
    part def GenerationSystem {
        item staged : OrionDesign::OperatingCandidate[0..1];
        item installed : OrionDesign::OperatingBundle[0..1];
        item sessions : OrionDesign::OperatingPlay[0..*];
        item diagnostics : OrionDesign::FieldInspection[0..*];
        item evaluations : OrionDesign::ScenarioReport[0..*];
        item benchmarks : OrionDesign::WorkloadReport[0..*];
    }
    part offline : GenerationSystem;
    part editorPlay : GenerationSystem;
    part standalone : GenerationSystem;

    // Phase 19 — Regional acceptance

    requirement <U69> scenarioExecution {
        subject system : GenerationSystem;
        doc /* Apply ordered demand, weather, fault and recovery events to independent sessions
               with common initial state. Use stable same-tick precedence. Reject unknown IDs,
               conflicting commands and incomplete runs. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U69";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate scenarioExecution to offline;
    verification def ScenarioExecution {
        subject sut : GenerationSystem;
        doc /* Permute distinct events, collide two writes to one valve, then replay from the same
               seed. */
        objective { verify scenarioExecution; }
        @VerificationTrace {
            requirementId = "U69";
            subsystem = "scenarioExecution";
            status = "planned";
            targetPhase = "Phase 19";
            proofScope = "Conflicting control writes cannot pass scenario execution.";
            smtProof = "verification/proposals/U69.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U70> serviceAcceptance {
        subject system : GenerationSystem;
        doc /* Audit each service and district against the full register over measured intervals.
               Distinguish unknown assignment, isolation, capacity, delivery and pressure. Retain
               known failures when other checks are missing. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U70";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate serviceAcceptance to offline;
    verification def ServiceAcceptance {
        subject sut : GenerationSystem;
        doc /* Include an unmeasured property and a measured overload. Check failed, incomplete
               and complete verdicts. */
        objective { verify serviceAcceptance; }
        @VerificationTrace {
            requirementId = "U70";
            subsystem = "serviceAcceptance";
            status = "planned";
            targetPhase = "Phase 19";
            proofScope = "A known failure dominates missing metrics.";
            smtProof = "verification/proposals/U70.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U71> longRunConservation {
        subject system : GenerationSystem;
        doc /* Check per-class and total conservation across repeated schedules, reporting
               boundaries and restarts. Reject any unexplained unit, double credit, overflow or
               unreported sink. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U71";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate longRunConservation to offline;
    verification def LongRunConservation {
        subject sut : GenerationSystem;
        doc /* Replay at least two full periods and insert a one-unit class error masked by an
               opposite error. */
        objective { verify longRunConservation; }
        @VerificationTrace {
            requirementId = "U71";
            subsystem = "longRunConservation";
            status = "planned";
            targetPhase = "Phase 19";
            proofScope = "Equal opposite class errors cannot satisfy per-class balance.";
            smtProof = "verification/proposals/U71.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U72> workloadIsolation {
        subject system : GenerationSystem;
        doc /* Measure generation, loading and coupled ticks on named workloads in fresh
               processes. Preserve counts, build, machine, renderer, warm-up, raw samples and
               memory. Withhold timing acceptance for incomplete or mixed series. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U72";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate workloadIsolation to offline;
    allocate workloadIsolation to editorPlay;
    allocate workloadIsolation to standalone;
    verification def WorkloadIsolation {
        subject sut : GenerationSystem;
        doc /* Truncate a series, mix renderer labels and compare nearest-rank p95 against an
               inclusive budget. */
        objective { verify workloadIsolation; }
        @VerificationTrace {
            requirementId = "U72";
            subsystem = "workloadIsolation";
            status = "planned";
            targetPhase = "Phase 19";
            proofScope = "A partial latency series cannot pass its budget.";
            smtProof = "verification/proposals/U72.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U73> acceptanceRecord {
        subject system : GenerationSystem;
        doc /* Bind release decisions to versioned policies, exact candidate digests and
               reproducible scenario and benchmark reports. Accept only complete passing mandatory
               checks. Preserve failed and unevaluated evidence for review. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U73";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate acceptanceRecord to offline;
    verification def AcceptanceRecord {
        subject sut : GenerationSystem;
        doc /* Substitute an older passing report for a changed graph and remove one required
               result. Retry with matching reports. */
        objective { verify acceptanceRecord; }
        @VerificationTrace {
            requirementId = "U73";
            subsystem = "acceptanceRecord";
            status = "planned";
            targetPhase = "Phase 19";
            proofScope = "Passing evidence from a different candidate cannot authorize release.";
            smtProof = "verification/proposals/U73.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }
}
