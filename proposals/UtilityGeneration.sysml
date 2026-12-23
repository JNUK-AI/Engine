package UtilityGeneration {
    private import VanguardNormative::*;
    doc /* U01–U78 are active in OrionDesign R88–R242. U79–U108 describe planned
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

    // Phase 21 — Potable network balancing

    requirement <U79> boundaryPortfolio {
        subject system : GenerationSystem;
        doc /* Distinguish observed source ports, inferred feeds and assumed external
               imports. Require class, availability, maximum rate and finite volume budget
               per boundary. Never infer a feed from a nearby observation. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U79";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate boundaryPortfolio to offline;
    verification def BoundaryPortfolio {
        subject sut : GenerationSystem;
        doc /* Place a marker beside an unbound port. Admit a bounded import, exhaust it and
               reject a second claim. */
        objective { verify boundaryPortfolio; }
        @VerificationTrace {
            requirementId = "U79";
            subsystem = "boundaryPortfolio";
            status = "planned";
            targetPhase = "Phase 21";
            proofScope = "The smaller stock caps a source grant despite a larger rating.";
            smtProof = "verification/proposals/U79.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U80> networkCompletion {
        subject system : GenerationSystem;
        doc /* Extend eligible supply frontiers along admissible corridors. Require a
               directed class-compatible source path per connected request. Preserve
               exclusions and rank equal-cost options by stable identity with unresolved
               reasons. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U80";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate networkCompletion to offline;
    verification def NetworkCompletion {
        subject sut : GenerationSystem;
        doc /* Shuffle a loop with a forbidden shortcut and an isolated branch. Open a valid
               corridor and compare route identities. */
        objective { verify networkCompletion; }
        @VerificationTrace {
            requirementId = "U80";
            subsystem = "networkCompletion";
            status = "planned";
            targetPhase = "Phase 21";
            proofScope = "A cheaper forbidden route cannot lower an eligible route cost.";
            smtProof = "verification/proposals/U80.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U81> coincidentCapacity {
        subject system : GenerationSystem;
        doc /* Size shared segments once against simultaneous downstream grants and reserve
               refill. Recompute after rerouting. Preserve observed diameters, report
               overloads and withhold unsized branches. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U81";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate coincidentCapacity to offline;
    verification def CoincidentCapacity {
        subject sut : GenerationSystem;
        doc /* Share a trunk between two peaks and shift one peak. Check the exact capacity
               boundary and an undersized recorded bore. */
        objective { verify coincidentCapacity; }
        @VerificationTrace {
            requirementId = "U81";
            subsystem = "coincidentCapacity";
            status = "planned";
            targetPhase = "Phase 21";
            proofScope = "Two positive simultaneous grants exceed either grant alone.";
            smtProof = "verification/proposals/U81.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U82> boundedBalancing {
        subject system : GenerationSystem;
        doc /* Iterate pressure, storage, valve and boost choices against supplied limits
               with finite iteration and residual bounds. Hold nonconvergence separately
               from infeasibility. Publish no partial iterate. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U82";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate boundedBalancing to offline;
    verification def BoundedBalancing {
        subject sut : GenerationSystem;
        doc /* Force a cyclic choice and a pressure violation, then restore a feasible
               equality case and confirm prior state survived. */
        objective { verify boundedBalancing; }
        @VerificationTrace {
            requirementId = "U82";
            subsystem = "boundedBalancing";
            status = "planned";
            targetPhase = "Phase 21";
            proofScope = "A small residual cannot excuse an iteration overrun.";
            smtProof = "verification/proposals/U82.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U83> supplyResilience {
        subject system : GenerationSystem;
        doc /* Dispatch outages and recovery with bounded source and storage grants. Retain
               actual delivery, pressure, isolated requests and reserve deficit by interval.
               Prevent reverse contamination across closed sections. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U83";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate supplyResilience to offline;
    allocate supplyResilience to editorPlay;
    allocate supplyResilience to standalone;
    verification def SupplyResilience {
        subject sut : GenerationSystem;
        doc /* Close the only feed, exhaust reserve and reopen. Compare deliveries and
               residuals against a second unaffected zone. */
        objective { verify supplyResilience; }
        @VerificationTrace {
            requirementId = "U83";
            subsystem = "supplyResilience";
            status = "planned";
            targetPhase = "Phase 21";
            proofScope = "A depleted reserve leaves positive demand unmet.";
            smtProof = "verification/proposals/U83.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 22 — Foul network completion

    requirement <U84> returnEntitlement {
        subject system : GenerationSystem;
        doc /* Generate delayed class-specific wastewater only from committed potable
               delivery. Account for consumption, fractional carry and disconnected returns
               exactly once even after replay. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U84";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate returnEntitlement to offline;
    verification def ReturnEntitlement {
        subject sut : GenerationSystem;
        doc /* Request twice the available stock and replay the tick. Check zero delivery
               and a non-integral share. */
        objective { verify returnEntitlement; }
        @VerificationTrace {
            requirementId = "U84";
            subsystem = "returnEntitlement";
            status = "planned";
            targetPhase = "Phase 22";
            proofScope = "A partial delivery cannot authorize returns on the full request.";
            smtProof = "verification/proposals/U84.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U85> gravityContinuation {
        subject system : GenerationSystem;
        doc /* Extend incomplete foul paths to a compatible terminal with continuous invert,
               cover, gradient and clearance constraints. Respect fixed observations and
               report the first failed reach and alternatives. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U85";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate gravityContinuation to offline;
    verification def GravityContinuation {
        subject sut : GenerationSystem;
        doc /* Cross a fixed obstacle and vary cover by one unit. Restore a valid detour
               without moving the obstacle. */
        objective { verify gravityContinuation; }
        @VerificationTrace {
            requirementId = "U85";
            subsystem = "gravityContinuation";
            status = "planned";
            targetPhase = "Phase 22";
            proofScope = "A fixed invert above the cover limit is infeasible.";
            smtProof = "verification/proposals/U85.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U86> liftAlternatives {
        subject system : GenerationSystem;
        doc /* Consider a lift only after admissible gravity alternatives fail. Require a
               feasible wet well, directional rising main, head, power binding and operating
               permission. Keep mapped pump geometry independent. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U86";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate liftAlternatives to offline;
    verification def LiftAlternatives {
        subject sut : GenerationSystem;
        doc /* Offer a feasible downhill route beside an unbound pump. Remove the route,
               bind power and test exact head and reverse flow. */
        objective { verify liftAlternatives; }
        @VerificationTrace {
            requirementId = "U86";
            subsystem = "liftAlternatives";
            status = "planned";
            targetPhase = "Phase 22";
            proofScope = "Head below required lift cannot authorize a powered transfer.";
            smtProof = "verification/proposals/U86.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U87> terminalArbitration {
        subject system : GenerationSystem;
        doc /* Reserve shared terminal intake once per interval across branches. Allocate
               competing offers deterministically. Reconcile committed receipts, retained
               stock and declared rejections without duplicate debits. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U87";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate terminalArbitration to offline;
    verification def TerminalArbitration {
        subject sut : GenerationSystem;
        doc /* Reverse two branch submissions to a saturated terminal. Remove a receipt and
               retry from the last opening. */
        objective { verify terminalArbitration; }
        @VerificationTrace {
            requirementId = "U87";
            subsystem = "terminalArbitration";
            status = "planned";
            targetPhase = "Phase 22";
            proofScope = "Shared intake cannot grant two claims each equal to the full capacity.";
            smtProof = "verification/proposals/U87.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U88> foulContinuity {
        subject system : GenerationSystem;
        doc /* Carry pending returns, wet well contents and surcharge through pump trips,
               high downstream levels and recovery. Permit surface exchange only over typed
               links with an explicit receiving store. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U88";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate foulContinuity to offline;
    allocate foulContinuity to editorPlay;
    allocate foulContinuity to standalone;
    verification def FoulContinuity {
        subject sut : GenerationSystem;
        doc /* Block the terminal while power fails, restore each independently and compare
               the next opening to the previous closing. */
        objective { verify foulContinuity; }
        @VerificationTrace {
            requirementId = "U88";
            subsystem = "foulContinuity";
            status = "planned";
            targetPhase = "Phase 22";
            proofScope = "An unpumped inflow increases stored sewage when no exit is available.";
            smtProof = "verification/proposals/U88.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 23 — Surface integration

    requirement <U89> surfaceCoverage {
        subject system : GenerationSystem;
        doc /* Partition a supplied mask into uniquely owned roof, hard surface, permeable
               and unresolved area. Count overlaps once in deterministic priority order.
               Report unsampled area separately. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U89";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate surfaceCoverage to offline;
    verification def SurfaceCoverage {
        subject sut : GenerationSystem;
        doc /* Reorder overlapping partial footprints across a tile edge, withhold a tile
               and restore it. Compare areas exactly. */
        objective { verify surfaceCoverage; }
        @VerificationTrace {
            requirementId = "U89";
            subsystem = "surfaceCoverage";
            status = "planned";
            targetPhase = "Phase 23";
            proofScope = "An unresolved patch prevents full sampled coverage.";
            smtProof = "verification/proposals/U89.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U90> seamRouting {
        subject system : GenerationSystem;
        doc /* Join neighbouring surface tiles with compatible scale, origin, axes and
               outlet identities. Resolve flats deterministically. Keep barriers,
               depressions and missing neighbours explicit without implicit drainage. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U90";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate seamRouting to offline;
    verification def SeamRouting {
        subject sut : GenerationSystem;
        doc /* Route a flat crossing a shared edge. Flip an axis, remove the neighbour and
               restore the valid join. */
        objective { verify seamRouting; }
        @VerificationTrace {
            requirementId = "U90";
            subsystem = "seamRouting";
            status = "planned";
            targetPhase = "Phase 23";
            proofScope = "A retained edge volume cannot also be counted as an exit.";
            smtProof = "verification/proposals/U90.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U91> captureOwnership {
        subject system : GenerationSystem;
        doc /* Bind contributing areas once to eligible inlet capacities. Preserve observed
               drain geometry independently of inferred connectivity. Reject duplicate inlet
               claims and incompatible sewer classes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U91";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate captureOwnership to offline;
    verification def CaptureOwnership {
        subject sut : GenerationSystem;
        doc /* Make two inlets claim one patch. Remove one claim, block the other and
               account for uncaptured volume. */
        objective { verify captureOwnership; }
        @VerificationTrace {
            requirementId = "U91";
            subsystem = "captureOwnership";
            status = "planned";
            targetPhase = "Phase 23";
            proofScope = "Capture and retained runoff partition the original offer.";
            smtProof = "verification/proposals/U91.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U92> stormExchange {
        subject system : GenerationSystem;
        doc /* Reserve queue and surface capacity before each exchange. Prevent same-tick
               recapture of returned surcharge, honour backpressure and allow combined flow
               only through declared interfaces. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U92";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate stormExchange to offline;
    allocate stormExchange to editorPlay;
    allocate stormExchange to standalone;
    verification def StormExchange {
        subject sut : GenerationSystem;
        doc /* Force surcharge into a full receiver, clear room on the next tick and verify
               single admission and no untyped foul mixing. */
        objective { verify stormExchange; }
        @VerificationTrace {
            requirementId = "U92";
            subsystem = "stormExchange";
            status = "planned";
            targetPhase = "Phase 23";
            proofScope = "A full receiving store admits no positive surcharge.";
            smtProof = "verification/proposals/U92.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U93> weatherContinuity {
        subject system : GenerationSystem;
        doc /* Drive consecutive dry, wet and recession intervals from versioned weather
               inputs. Preserve fractional rainfall, infiltration, ponding and declared
               boundary losses across tile and day changes. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U93";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate weatherContinuity to offline;
    allocate weatherContinuity to editorPlay;
    allocate weatherContinuity to standalone;
    verification def WeatherContinuity {
        subject sut : GenerationSystem;
        doc /* Compare a split pulse with an uninterrupted run across midnight, then replay
               a blocked exit and subsequent reopening. */
        objective { verify weatherContinuity; }
        @VerificationTrace {
            requirementId = "U93";
            subsystem = "weatherContinuity";
            status = "planned";
            targetPhase = "Phase 23";
            proofScope = "A recession without new rain retains the unexported balance.";
            smtProof = "verification/proposals/U93.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 24 — Treatment and outlet sizing

    requirement <U94> facilityEligibility {
        subject system : GenerationSystem;
        doc /* Screen candidate process sites against access, usable pad area, compatible
               interfaces and supplied exclusions. Preserve observed footprints
               independently of inferred site selection and assumed capacity. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U94";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate facilityEligibility to offline;
    verification def FacilityEligibility {
        subject sut : GenerationSystem;
        doc /* Offer a recorded boundary with no access and a feasible inferred site.
               Restore access and compare tie ordering. */
        objective { verify facilityEligibility; }
        @VerificationTrace {
            requirementId = "U94";
            subsystem = "facilityEligibility";
            status = "planned";
            targetPhase = "Phase 24";
            proofScope = "A pad smaller than the required area cannot qualify by footprint alone.";
            smtProof = "verification/proposals/U94.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U95> dutySizing {
        subject system : GenerationSystem;
        doc /* Size process throughput from coincident accepted loads, duty windows and
               outages. Bound catalogue selection and retain impossible schedules. Keep
               potable and wastewater recipes distinct. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U95";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate dutySizing to offline;
    verification def DutySizing {
        subject sut : GenerationSystem;
        doc /* Delete every duty interval, restore a partial day and compare rounded
               capacity against the next smaller rating. */
        objective { verify dutySizing; }
        @VerificationTrace {
            requirementId = "U95";
            subsystem = "dutySizing";
            status = "planned";
            targetPhase = "Phase 24";
            proofScope = "Rounding up a non-divisible load covers the required duty.";
            smtProof = "verification/proposals/U95.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U96> bufferEnvelope {
        subject system : GenerationSystem;
        doc /* Compute minimum feed and product storage from ordered peak cumulative
               deficits including carry-in and downstream closure. Report first overflow and
               end-of-cycle drift separately. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U96";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate bufferEnvelope to offline;
    verification def BufferEnvelope {
        subject sut : GenerationSystem;
        doc /* Shift a maintenance window while holding daily totals fixed. Compare peak
               stocks and fail a recurrent positive backlog. */
        objective { verify bufferEnvelope; }
        @VerificationTrace {
            requirementId = "U96";
            subsystem = "bufferEnvelope";
            status = "planned";
            targetPhase = "Phase 24";
            proofScope = "A positive cycle surplus raises the next opening stock.";
            smtProof = "verification/proposals/U96.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U97> outletAuthority {
        subject system : GenerationSystem;
        doc /* Require an explicit typed receiver, time window, policy revision and
               remaining budget for every release. Default to no discharge. Separate
               simulated permissions from source rights and real authority. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U97";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate outletAuthority to offline;
    allocate outletAuthority to editorPlay;
    allocate outletAuthority to standalone;
    verification def OutletAuthority {
        subject sut : GenerationSystem;
        doc /* Omit the receiver and exhaust a shared quota. Reopen within the next
               authorized interval and verify retained product. */
        objective { verify outletAuthority; }
        @VerificationTrace {
            requirementId = "U97";
            subsystem = "outletAuthority";
            status = "planned";
            targetPhase = "Phase 24";
            proofScope = "A zero outlet budget blocks positive product discharge.";
            smtProof = "verification/proposals/U97.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U98> processSettlement {
        subject system : GenerationSystem;
        doc /* Settle conversion only against granted feed and actual product headroom. Post
               losses and secondary streams by fluid, keep unprocessed feed and roll back
               all stage postings on invalid receipt. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U98";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate processSettlement to offline;
    allocate processSettlement to editorPlay;
    allocate processSettlement to standalone;
    verification def ProcessSettlement {
        subject sut : GenerationSystem;
        doc /* Constrain product room below rated input, inject a duplicate receipt, correct
               it and replay the same opening. */
        objective { verify processSettlement; }
        @VerificationTrace {
            requirementId = "U98";
            subsystem = "processSettlement";
            status = "planned";
            targetPhase = "Phase 24";
            proofScope = "Product and declared loss account for the full converted volume.";
            smtProof = "verification/proposals/U98.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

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
