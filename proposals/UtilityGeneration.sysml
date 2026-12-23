package UtilityGeneration {
    private import VanguardNormative::*;
    doc /* U01–U98 are active in OrionDesign R88–R282. U99–U108 describe planned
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
        item benchmarks : OrionDesign::WorkloadReport[0..*];
    }
    part offline : GenerationSystem;
    part editorPlay : GenerationSystem;
    part standalone : GenerationSystem;

    // Phase 25 — Continuous publication

    requirement <U99> integratedCandidate {
        subject system : GenerationSystem;
        doc /* Join accepted supply, foul, storm and process revisions by typed ports and
               common clocks. Reject stale dependencies, conflicting identities and
               duplicate stock ownership before constructing an opening. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U99";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate integratedCandidate to offline;
    verification def IntegratedCandidate {
        subject sut : GenerationSystem;
        doc /* Swap a subsystem revision, alias a tank to two owners and restore a
               consistent candidate. Compare shuffled bundle identities. */
        objective { verify integratedCandidate; }
        @VerificationTrace {
            requirementId = "U99";
            subsystem = "integratedCandidate";
            status = "planned";
            targetPhase = "Phase 25";
            proofScope = "A revision mismatch prevents a consistent join.";
            smtProof = "verification/proposals/U99.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U100> rebuildManifest {
        subject system : GenerationSystem;
        doc /* Pin source bytes, retrieval instructions, licences, transformations, policies
               and derived dependencies transitively. Withhold restricted payloads and
               descendants from export. Permit an independently cleared retrieval-only
               recipe. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U100";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate rebuildManifest to offline;
    verification def RebuildManifest {
        subject sut : GenerationSystem;
        doc /* Rebuild offline from pinned inputs. Remove a licence and change one ancestor.
               Verify stale content is refused and separately cleared instructions survive. */
        objective { verify rebuildManifest; }
        @VerificationTrace {
            requirementId = "U100";
            subsystem = "rebuildManifest";
            status = "planned";
            targetPhase = "Phase 25";
            proofScope = "One uncleared ancestor prevents complete redistribution clearance.";
            smtProof = "verification/proposals/U100.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U101> atomicDispatch {
        subject system : GenerationSystem;
        doc /* Execute a deterministic 60 Hz transaction for weather, controls, prior
               queues, supply, collection, conversion and exits. Publish clocks, carry and
               ledgers together. Reject duplicate writers before advancing. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U101";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate atomicDispatch to offline;
    allocate atomicDispatch to editorPlay;
    allocate atomicDispatch to standalone;
    verification def AtomicDispatch {
        subject sut : GenerationSystem;
        doc /* Fail the final receipt after provisional transfers. Verify all opening
               balances and clocks unchanged, then retry and compare the clean tick. */
        objective { verify atomicDispatch; }
        @VerificationTrace {
            requirementId = "U101";
            subsystem = "atomicDispatch";
            status = "planned";
            targetPhase = "Phase 25";
            proofScope = "A rejected step leaves the committed clock unchanged.";
            smtProof = "verification/proposals/U101.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U102> fieldInspection {
        subject system : GenerationSystem;
        doc /* Expose each selected field with immutable evidence, source ancestry,
               inference alternatives and assumption revision. Key readings by installation,
               session and committed tick. Clear stale readings without hiding observations. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U102";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate fieldInspection to standalone;
    verification def FieldInspection {
        subject sut : GenerationSystem;
        doc /* Select collocated observed and inferred features, replace the installation
               and switch sessions. Verify stale readings disappear and geometry survives. */
        objective { verify fieldInspection; }
        @VerificationTrace {
            requirementId = "U102";
            subsystem = "fieldInspection";
            status = "planned";
            targetPhase = "Phase 25";
            proofScope = "Equal tick numbers cannot bridge different sessions.";
            smtProof = "verification/proposals/U102.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U103> sessionPublication {
        subject system : GenerationSystem;
        doc /* Publish only verified opt-in installations. Preserve prior readers on
               failure. Isolate authored state from concurrent disposable sessions and
               restart each from the same immutable opening. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U103";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate sessionPublication to offline;
    allocate sessionPublication to editorPlay;
    allocate sessionPublication to standalone;
    verification def SessionPublication {
        subject sut : GenerationSystem;
        doc /* Reject a malformed replacement during two sessions, pause one and restart the
               other. Compare authored bytes and opening digests. */
        objective { verify sessionPublication; }
        @VerificationTrace {
            requirementId = "U103";
            subsystem = "sessionPublication";
            status = "planned";
            targetPhase = "Phase 25";
            proofScope = "A rejected replacement preserves the installed revision.";
            smtProof = "verification/proposals/U103.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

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
