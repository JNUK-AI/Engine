package UtilityGeneration {
    private import VanguardNormative::*;
    doc /* U01–U43 are active in OrionDesign R88–R172. U44–U73 describe planned
           composition of those capabilities. Allocations identify intended users.
           Rates are L/s, lengths metres and tick volumes whole microlitres at 60 Hz. */
    part def GenerationSystem {
        item staged : OrionDesign::OperatingCandidate[0..1];
        item installed : OrionDesign::OperatingCandidate[0..1];
        item sessions : OrionDesign::WaterOperation[0..*];
        item diagnostics : OrionDesign::FieldInspection[0..*];
        item evaluations : OrionDesign::ScenarioReport[0..*];
        item benchmarks : OrionDesign::WorkloadReport[0..*];
    }
    part offline : GenerationSystem;
    part editorPlay : GenerationSystem;
    part standalone : GenerationSystem;

    // Phase 14 — Potable distribution

    requirement <U44> supplyFrontiers {
        subject system : GenerationSystem;
        doc /* Represent external potable imports and raw abstractions as distinct bounded offers.
               Require declared eligibility and availability. Block raw bypasses and prevent
               consumer ports from supplying the network. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U44";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate supplyFrontiers to offline;
    allocate supplyFrontiers to editorPlay;
    allocate supplyFrontiers to standalone;
    verification def SupplyFrontiers {
        subject sut : GenerationSystem;
        doc /* Disable a permitted source, offer raw fluid directly to a potable receiver and
               retry through a conversion stage. */
        objective { verify supplyFrontiers; }
        @VerificationTrace {
            requirementId = "U44";
            subsystem = "supplyFrontiers";
            status = "planned";
            targetPhase = "Phase 14";
            proofScope = "An unavailable supply boundary cannot grant an offer.";
            smtProof = "verification/proposals/U44.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U45> sharedTrunks {
        subject system : GenerationSystem;
        doc /* Reconcile overlapping district designs by explicit physical edge identity and
               class. Size each shared main from the simultaneous sum of unique downstream loads
               per slot. Reject conflicting measured constraints. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U45";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate sharedTrunks to offline;
    verification def SharedTrunks {
        subject sut : GenerationSystem;
        doc /* Share one reach between districts with disjoint peaks and a repeated site. Compare
               the slot sums with independent totals. */
        objective { verify sharedTrunks; }
        @VerificationTrace {
            requirementId = "U45";
            subsystem = "sharedTrunks";
            status = "planned";
            targetPhase = "Phase 14";
            proofScope = "A duplicated consumer contributes once to the combined slot.";
            smtProof = "verification/proposals/U45.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U46> storageContinuity {
        subject system : GenerationSystem;
        doc /* Size and replay stores against ordered inflow, demand and reserve profiles. Reject
               an infeasible repeated cycle. Limit admissions by opening space and record
               shortfall without creating stock. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U46";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate storageContinuity to offline;
    allocate storageContinuity to editorPlay;
    allocate storageContinuity to standalone;
    verification def StorageContinuity {
        subject sut : GenerationSystem;
        doc /* Replay two cycles with a delayed refill and one chronic deficit. Include exact
               reserve equality. */
        objective { verify storageContinuity; }
        @VerificationTrace {
            requirementId = "U46";
            subsystem = "storageContinuity";
            status = "planned";
            targetPhase = "Phase 14";
            proofScope = "An accepted refill fits the opening space.";
            smtProof = "verification/proposals/U46.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U47> jointPressure {
        subject system : GenerationSystem;
        doc /* Recompute coupled pressure, capacity and delivered demand after district joins or
               directed boost changes. Report unsolved components and both lower and upper
               pressure breaches independently from connectivity. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U47";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate jointPressure to offline;
    verification def JointPressure {
        subject sut : GenerationSystem;
        doc /* Join two branches where boosting the upper branch overpressurizes the lower. Keep
               an unsolved branch unevaluated. */
        objective { verify jointPressure; }
        @VerificationTrace {
            requirementId = "U47";
            subsystem = "jointPressure";
            status = "planned";
            targetPhase = "Phase 14";
            proofScope = "Delivery at excessive pressure cannot pass the joint check.";
            smtProof = "verification/proposals/U47.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U48> supplyContingency {
        subject system : GenerationSystem;
        doc /* Recompute directed reachability and spare capacity after valve isolation, source
               loss or pump outage. Report disconnected and partially served consumers separately.
               Restore baseline controls for independent replays. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U48";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate supplyContingency to offline;
    allocate supplyContingency to editorPlay;
    allocate supplyContingency to standalone;
    verification def SupplyContingency {
        subject sut : GenerationSystem;
        doc /* Close a trunk with a reachable undersized alternative and reopen it. Compare
               delivery and interruption sets. */
        objective { verify supplyContingency; }
        @VerificationTrace {
            requirementId = "U48";
            subsystem = "supplyContingency";
            status = "planned";
            targetPhase = "Phase 14";
            proofScope = "An alternate feed cannot deliver beyond spare capacity.";
            smtProof = "verification/proposals/U48.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 15 — Sewer collection and transfer

    requirement <U49> collectorContinuation {
        subject system : GenerationSystem;
        doc /* Search permitted downstream extensions for disconnected sanitary branches using
               stable tie breaking, finite costs and bounded search. Reject cycles, class changes
               and paths without an eligible terminal. Retain exhaustion reasons. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U49";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate collectorContinuation to offline;
    verification def CollectorContinuation {
        subject sut : GenerationSystem;
        doc /* Offer a cheap cycle, a valid detour and an isolated branch. Reverse enumeration and
               lower the search bound. */
        objective { verify collectorContinuation; }
        @VerificationTrace {
            requirementId = "U49";
            subsystem = "collectorContinuation";
            status = "planned";
            targetPhase = "Phase 15";
            proofScope = "A cyclic extension cannot complete a collector.";
            smtProof = "verification/proposals/U49.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U50> profileCompatibility {
        subject system : GenerationSystem;
        doc /* Join adjacent gravity reaches at consistent inverts. Check cover, fall, bore and
               clearance along each span and at junctions. Preserve observed dimensions and report
               unknown clearance separately. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U50";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate profileCompatibility to offline;
    verification def ProfileCompatibility {
        subject sut : GenerationSystem;
        doc /* Test a valid downhill chain, a discontinuous joint and a crossing of unknown depth. */
        objective { verify profileCompatibility; }
        @VerificationTrace {
            requirementId = "U50";
            subsystem = "profileCompatibility";
            status = "planned";
            targetPhase = "Phase 15";
            proofScope = "Unknown clearance prevents a confirmed gravity profile.";
            smtProof = "verification/proposals/U50.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U51> transferStations {
        subject system : GenerationSystem;
        doc /* Admit a wet well and directed rising main only with a feasible site, adequate head
               and an eligible downstream connection. Gate dispatch by levels, duty and power.
               Preserve standing liquid during outages. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U51";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate transferStations to offline;
    allocate transferStations to editorPlay;
    allocate transferStations to standalone;
    verification def TransferStations {
        subject sut : GenerationSystem;
        doc /* Compare marginal gain with required head. Cut power above the start threshold and
               restore it below the stop threshold. */
        objective { verify transferStations; }
        @VerificationTrace {
            requirementId = "U51";
            subsystem = "transferStations";
            status = "planned";
            targetPhase = "Phase 15";
            proofScope = "A level request cannot energize an unpowered transfer.";
            smtProof = "verification/proposals/U51.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U52> terminalReservations {
        subject system : GenerationSystem;
        doc /* Allocate shared downstream capacity once per time slot across gravity and pumped
               inputs in deterministic order. Report admitted, blocked and excess flows by origin
               without duplicating terminal receipts. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U52";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate terminalReservations to offline;
    verification def TerminalReservations {
        subject sut : GenerationSystem;
        doc /* Compete two upstream branches for the final available unit and reconcile unused
               capacity. */
        objective { verify terminalReservations; }
        @VerificationTrace {
            requirementId = "U52";
            subsystem = "terminalReservations";
            status = "planned";
            targetPhase = "Phase 15";
            proofScope = "Reserved and remaining capacity sum to the terminal limit.";
            smtProof = "verification/proposals/U52.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U53> collectionPersistence {
        subject system : GenerationSystem;
        doc /* Carry unprocessed sewage through outages subject to finite storage. Reject or
               explicitly surcharge excess through configured routes only. Preserve class, source
               and pending volumes on a rejected step. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U53";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate collectionPersistence to editorPlay;
    allocate collectionPersistence to standalone;
    verification def CollectionPersistence {
        subject sut : GenerationSystem;
        doc /* Stop a lift at a full well with no overflow path. Restore power and reconcile the
               retained balance. */
        objective { verify collectionPersistence; }
        @VerificationTrace {
            requirementId = "U53";
            subsystem = "collectionPersistence";
            status = "planned";
            targetPhase = "Phase 15";
            proofScope = "A failed collection tick retains opening stock.";
            smtProof = "verification/proposals/U53.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 16 — Surface drainage

    requirement <U54> surfaceOwnership {
        subject system : GenerationSystem;
        doc /* Partition contributing surfaces into non-overlapping effective areas. Respect
               barriers, vertical levels and explicit exit masks. Resolve flats deterministically
               or retain a closed depression. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U54";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate surfaceOwnership to offline;
    verification def SurfaceOwnership {
        subject sut : GenerationSystem;
        doc /* Overlay a roof above ground and a flat enclosed yard. Verify unique rainfall
               ownership per exposed patch. */
        objective { verify surfaceOwnership; }
        @VerificationTrace {
            requirementId = "U54";
            subsystem = "surfaceOwnership";
            status = "planned";
            targetPhase = "Phase 16";
            proofScope = "Roof and remaining exposed area partition the footprint.";
            smtProof = "verification/proposals/U54.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U55> rainSourceSelection {
        subject system : GenerationSystem;
        doc /* Choose exactly one precipitation source per contributing patch and interval.
               Preserve fractional carry through dry ticks and remapping. Reject simultaneous
               scenario and live inputs. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U55";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate rainSourceSelection to offline;
    allocate rainSourceSelection to editorPlay;
    allocate rainSourceSelection to standalone;
    verification def RainSourceSelection {
        subject sut : GenerationSystem;
        doc /* Apply identical pulses separately and together. Compare carry after a sequence of
               sub-unit inputs. */
        objective { verify rainSourceSelection; }
        @VerificationTrace {
            requirementId = "U55";
            subsystem = "rainSourceSelection";
            status = "planned";
            targetPhase = "Phase 16";
            proofScope = "A patch cannot accept two simultaneous rain sources.";
            smtProof = "verification/proposals/U55.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U56> inletCommissioning {
        subject system : GenerationSystem;
        doc /* Bind eligible inlets to one active surface cell and a compatible runoff or combined
               port. Share opening volume and receiving room across competing devices. Keep
               indicative lines passive. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U56";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate inletCommissioning to offline;
    allocate inletCommissioning to editorPlay;
    allocate inletCommissioning to standalone;
    verification def InletCommissioning {
        subject sut : GenerationSystem;
        doc /* Compete two inlets for one cell with less receiving room than standing water.
               Reject a foul-only receiver. */
        objective { verify inletCommissioning; }
        @VerificationTrace {
            requirementId = "U56";
            subsystem = "inletCommissioning";
            status = "planned";
            targetPhase = "Phase 16";
            proofScope = "Captured volume fits both standing water and receiver space.";
            smtProof = "verification/proposals/U56.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U57> surchargeRouting {
        subject system : GenerationSystem;
        doc /* Return excess to the declared surface cell only after network acceptance. Prevent
               same-tick recapture and preserve stock if the return cell is full or unavailable. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U57";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate surchargeRouting to editorPlay;
    allocate surchargeRouting to standalone;
    verification def SurchargeRouting {
        subject sut : GenerationSystem;
        doc /* Surcharge an active cell containing a working inlet, then remap it and check the
               next capture. */
        objective { verify surchargeRouting; }
        @VerificationTrace {
            requirementId = "U57";
            subsystem = "surchargeRouting";
            status = "planned";
            targetPhase = "Phase 16";
            proofScope = "A same-tick return is unavailable to the opening inlet.";
            smtProof = "verification/proposals/U57.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U58> stormReconciliation {
        subject system : GenerationSystem;
        doc /* Balance precipitation, storage changes, infiltration, capture, returns and named
               exports in whole units. Cancel paired internal transfers and preserve sealed
               depressions across interval rollover. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U58";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate stormReconciliation to offline;
    allocate stormReconciliation to editorPlay;
    allocate stormReconciliation to standalone;
    verification def StormReconciliation {
        subject sut : GenerationSystem;
        doc /* Reconcile a storm across two reporting periods with one internal transfer and one
               open boundary. */
        objective { verify stormReconciliation; }
        @VerificationTrace {
            requirementId = "U58";
            subsystem = "stormReconciliation";
            status = "planned";
            targetPhase = "Phase 16";
            proofScope = "A paired capture cancels across surface and pipe stocks.";
            smtProof = "verification/proposals/U58.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 17 — Treatment and return flows

    requirement <U59> stageCommissioning {
        subject system : GenerationSystem;
        doc /* Compile explicitly typed treatment chains with independent feed and product stores.
               Require an enabled recipe, duty window and any assigned power. Never derive an
               operating permission from a mapped facility. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U59";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate stageCommissioning to offline;
    allocate stageCommissioning to editorPlay;
    allocate stageCommissioning to standalone;
    verification def StageCommissioning {
        subject sut : GenerationSystem;
        doc /* Try an incompatible product and a disabled process beside an eligible stage. Retry
               after restoring power. */
        objective { verify stageCommissioning; }
        @VerificationTrace {
            requirementId = "U59";
            subsystem = "stageCommissioning";
            status = "planned";
            targetPhase = "Phase 17";
            proofScope = "A treatment stage needs an explicit recipe.";
            smtProof = "verification/proposals/U59.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U60> productStorage {
        subject system : GenerationSystem;
        doc /* Limit processing to opening feed, active rating and unreserved product space. Carry
               unprocessed feed through maintenance. Do not offer new product to downstream
               devices until the next tick. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U60";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate productStorage to offline;
    allocate productStorage to editorPlay;
    allocate productStorage to standalone;
    verification def ProductStorage {
        subject sut : GenerationSystem;
        doc /* Fill a product store while withdrawing from it. Check deferred processing and
               maintenance backlog. */
        objective { verify productStorage; }
        @VerificationTrace {
            requirementId = "U60";
            subsystem = "productStorage";
            status = "planned";
            targetPhase = "Phase 17";
            proofScope = "Product reservation cannot exceed opening headroom.";
            smtProof = "verification/proposals/U60.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U61> consumptionSettlement {
        subject system : GenerationSystem;
        doc /* Compute returns from actual delivery per service with integer fractional carry.
               Route each delayed offer once to its declared receiver. Classify consumption,
               disconnection and rejection separately. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U61";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate consumptionSettlement to editorPlay;
    allocate consumptionSettlement to standalone;
    verification def ConsumptionSettlement {
        subject sut : GenerationSystem;
        doc /* Deliver less than requested, split fractional returns across two steps and reject
               the second offer. */
        objective { verify consumptionSettlement; }
        @VerificationTrace {
            requirementId = "U61";
            subsystem = "consumptionSettlement";
            status = "planned";
            targetPhase = "Phase 17";
            proofScope = "Returned and consumed volumes partition committed delivery.";
            smtProof = "verification/proposals/U61.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U62> releaseAuthority {
        subject system : GenerationSystem;
        doc /* Require an explicit simulated release route and a named receiving limit for each
               outlet. Share capacity across treated releases and untreated spills while
               preserving class and reason. Default to no release. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U62";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate releaseAuthority to offline;
    allocate releaseAuthority to editorPlay;
    allocate releaseAuthority to standalone;
    verification def ReleaseAuthority {
        subject sut : GenerationSystem;
        doc /* Disable an outlet with an observed location, then enable two competing routes and
               check the joint grant. */
        objective { verify releaseAuthority; }
        @VerificationTrace {
            requirementId = "U62";
            subsystem = "releaseAuthority";
            status = "planned";
            targetPhase = "Phase 17";
            proofScope = "A mapped route with capacity still requires release permission.";
            smtProof = "verification/proposals/U62.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U63> coupledSettlement {
        subject system : GenerationSystem;
        doc /* Commit hydraulic, surface, treatment, return and receiver ledgers atomically.
               Include queues in closing stock and cancel internal conversions once. Preserve
               clocks, carries and prior reports on failure. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U63";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate coupledSettlement to editorPlay;
    allocate coupledSettlement to standalone;
    verification def CoupledSettlement {
        subject sut : GenerationSystem;
        doc /* Force a late ledger overflow after trial dispatch. Compare retry with an untouched
               session. */
        objective { verify coupledSettlement; }
        @VerificationTrace {
            requirementId = "U63";
            subsystem = "coupledSettlement";
            status = "planned";
            targetPhase = "Phase 17";
            proofScope = "An unbalanced trial cannot replace the previous ledger.";
            smtProof = "verification/proposals/U63.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 18 — Operational publication

    requirement <U64> bundleClosure {
        subject system : GenerationSystem;
        doc /* Encode a versioned operating bundle with topology, units, typed bindings, profiles,
               evidence, policy, seed and parent digests. Reject missing references, incompatible
               versions and stale hashes before installing. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U64";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate bundleClosure to offline;
    allocate bundleClosure to editorPlay;
    allocate bundleClosure to standalone;
    verification def BundleClosure {
        subject sut : GenerationSystem;
        doc /* Round-trip a valid bundle and independently corrupt a parent hash, profile key and
               schema version. */
        objective { verify bundleClosure; }
        @VerificationTrace {
            requirementId = "U64";
            subsystem = "bundleClosure";
            status = "planned";
            targetPhase = "Phase 18";
            proofScope = "Stale content cannot pass bundle validation.";
            smtProof = "verification/proposals/U64.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U65> atomicInstallation {
        subject system : GenerationSystem;
        doc /* Stage optional bundles independently of the authored world. Reject collisions with
               reserved graph or scene identities. On failure preserve the prior graph, readers
               and selection keys. Support removal back to the base. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U65";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate atomicInstallation to editorPlay;
    allocate atomicInstallation to standalone;
    verification def AtomicInstallation {
        subject sut : GenerationSystem;
        doc /* Load a valid candidate, collide a generated ID, restore it and detach the optional
               graph. */
        objective { verify atomicInstallation; }
        @VerificationTrace {
            requirementId = "U65";
            subsystem = "atomicInstallation";
            status = "planned";
            targetPhase = "Phase 18";
            proofScope = "A rejected installation preserves the installed identity.";
            smtProof = "verification/proposals/U65.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U66> playInstances {
        subject system : GenerationSystem;
        doc /* Instantiate independent Play copies from the accepted opening state. Pause without
               advancing water. Restart without retaining prior controls, queue entries or elapsed
               ticks. Never write live balances into the authored bundle. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U66";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate playInstances to editorPlay;
    allocate playInstances to standalone;
    verification def PlayInstances {
        subject sut : GenerationSystem;
        doc /* Run two sessions out of phase, stop one and restart it. Compare the other session
               with its control. */
        objective { verify playInstances; }
        @VerificationTrace {
            requirementId = "U66";
            subsystem = "playInstances";
            status = "planned";
            targetPhase = "Phase 18";
            proofScope = "A paused session does not advance its water clock.";
            smtProof = "verification/proposals/U66.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U67> runBoundInspection {
        subject system : GenerationSystem;
        doc /* Resolve generated and original picks independently by typed identity and field.
               Retain parent methods, observations and review flags. Bind readings only to the
               active generation, session and completed tick. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U67";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate runBoundInspection to editorPlay;
    allocate runBoundInspection to standalone;
    verification def RunBoundInspection {
        subject sut : GenerationSystem;
        doc /* Replace a run while retaining an old reading and a coincident surveyed asset.
               Confirm the old reading is suppressed. */
        objective { verify runBoundInspection; }
        @VerificationTrace {
            requirementId = "U67";
            subsystem = "runBoundInspection";
            status = "planned";
            targetPhase = "Phase 18";
            proofScope = "Matching session and tick cannot revive a replaced run.";
            smtProof = "verification/proposals/U67.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U68> distributionClosure {
        subject system : GenerationSystem;
        doc /* Track redistribution decisions through all source ancestors. Omit restricted
               payloads and dependent products from shared exports. Preserve permitted retrieval
               metadata and reject incomplete reconstruction. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned operational networks";
            clause = "U68";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate distributionClosure to offline;
    allocate distributionClosure to editorPlay;
    allocate distributionClosure to standalone;
    verification def DistributionClosure {
        subject sut : GenerationSystem;
        doc /* Export a public graph with a private grandparent on one branch. Rebuild from
               eligible inputs alone. */
        objective { verify distributionClosure; }
        @VerificationTrace {
            requirementId = "U68";
            subsystem = "distributionClosure";
            status = "planned";
            targetPhase = "Phase 18";
            proofScope = "An excluded ancestor prevents sharing its dependent product.";
            smtProof = "verification/proposals/U68.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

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
