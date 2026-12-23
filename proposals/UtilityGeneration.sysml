package UtilityGeneration {
    private import VanguardNormative::*;
    doc /* U01–U103 are active in OrionDesign R88–R292. U104–U108 describe planned
           composition of those capabilities. Allocations identify intended users.
           Rates are L/s, lengths metres and tick volumes whole microlitres at 60 Hz. */
    part def GenerationSystem {
        item inventory : OrionDesign::ConsumerLoad[0..*];
        item observations : OrionDesign::SourceObservation[0..*];
        item fields : OrionDesign::AttributeEvidence[0..*];
        item replays : OrionDesign::RegionalReplay[0..*];
        item balances : OrionDesign::BalanceTick[0..*] ordered;
        item trials : OrionDesign::RegionalTrial[0..*];
        item decisions : OrionDesign::AcceptanceRecord[0..*];
        item staged : OrionDesign::OperatingCandidate[0..1];
        item installed : OrionDesign::OperatingBundle[0..1];
        item sessions : OrionDesign::OperatingPlay[0..*];
        item diagnostics : OrionDesign::FieldInspection[0..*];
        item evaluations : OrionDesign::ScenarioReport[0..*];
        ref item openings : OrionDesign::ContinuousOpening[0..*];
        ref item executions : OrionDesign::ContinuousPlay[0..*];
        ref item frames : OrionDesign::ContinuousFrame[0..*] ordered;
        item benchmarks : OrionDesign::WorkloadReport[0..*];
    }
    part offline : GenerationSystem;
    part editorPlay : GenerationSystem;
    part standalone : GenerationSystem;

    // Phase 26 — Regional commissioning

    requirement <U104> incidentCoverage {
        subject system : GenerationSystem;
        doc /* Require declared incidents on the actual installed devices and weather field.
               Mark substitutes and incomplete controls unevaluated. Compare affected and
               unaffected services through recovery from a common opening. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U104";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate incidentCoverage to offline;
    allocate incidentCoverage to editorPlay;
    allocate incidentCoverage to standalone;
    verification def IncidentCoverage {
        subject sut : GenerationSystem;
        doc /* Remove a powered target, substitute a valve and finally restore the real
               binding. Compare repeated traces and recovery bounds. */
        objective { verify incidentCoverage; }
        @VerificationTrace {
            requirementId = "U104";
            subsystem = "incidentCoverage";
            status = "planned";
            targetPhase = "Phase 26";
            proofScope = "A proxy cannot complete the direct incident count.";
            smtProof = "verification/proposals/U104.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U105> calibrationPartition {
        subject system : GenerationSystem;
        doc /* Keep fitting observations disjoint from independent validation by source
               identity and interval. Pin parameter bounds, units, objective and revision.
               Preserve baselines, report missing observations and forbid evidence upgrades. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U105";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate calibrationPartition to offline;
    verification def CalibrationPartition {
        subject sut : GenerationSystem;
        doc /* Reuse a fitting observation as validation under an alias, then restore
               disjoint samples. Compare bounded candidates and unchanged observations. */
        objective { verify calibrationPartition; }
        @VerificationTrace {
            requirementId = "U105";
            subsystem = "calibrationPartition";
            status = "planned";
            targetPhase = "Phase 26";
            proofScope = "A shared observation reduces independent sample count.";
            smtProof = "verification/proposals/U105.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U106> continuousAudit {
        subject system : GenerationSystem;
        doc /* Compare independent full-dispatch sessions over at least two daily cycles.
               Check each fluid, surface stock, pending return and regional ledger every
               tick. Keep first mismatch and separate reduced calculations. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U106";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate continuousAudit to offline;
    allocate continuousAudit to editorPlay;
    allocate continuousAudit to standalone;
    verification def ContinuousAudit {
        subject sut : GenerationSystem;
        doc /* Inject a carry error at midnight and opposite class errors. Restore the
               opening and repeat the full horizon including maintenance. */
        objective { verify continuousAudit; }
        @VerificationTrace {
            requirementId = "U106";
            subsystem = "continuousAudit";
            status = "planned";
            targetPhase = "Phase 26";
            proofScope = "A shortened run cannot meet two complete daily periods.";
            smtProof = "verification/proposals/U106.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U107> workloadQualification {
        subject system : GenerationSystem;
        doc /* Measure the exact integrated candidate and an independent stress case in
               separate fresh processes. Pin builds, counts, renderers, limits and raw
               timings. Keep proxy and incomplete series ineligible. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U107";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate workloadQualification to offline;
    verification def WorkloadQualification {
        subject sut : GenerationSystem;
        doc /* Mix renderer identities, reuse a PID and truncate a trial. Restore complete
               series and check equality at each budget. */
        objective { verify workloadQualification; }
        @VerificationTrace {
            requirementId = "U107";
            subsystem = "workloadQualification";
            status = "planned";
            targetPhase = "Phase 26";
            proofScope = "A single missing measurement prevents a complete series.";
            smtProof = "verification/proposals/U107.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U108> commissioningDecision {
        subject system : GenerationSystem;
        doc /* Bind independently verified reports to candidate, source and policy hashes.
               Require complete service inventories and all mandatory checks passing.
               Preserve known failures alongside missing results, residual risks and
               optional evidence. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U108";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate commissioningDecision to offline;
    verification def CommissioningDecision {
        subject sut : GenerationSystem;
        doc /* Replace a failing report with a stale pass, remove another report and restore
               both. Verify precedence, deterministic evidence and no automatic
               installation. */
        objective { verify commissioningDecision; }
        @VerificationTrace {
            requirementId = "U108";
            subsystem = "commissioningDecision";
            status = "planned";
            targetPhase = "Phase 26";
            proofScope = "Any mandatory failure prevents unanimous acceptance.";
            smtProof = "verification/proposals/U108.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }
}
