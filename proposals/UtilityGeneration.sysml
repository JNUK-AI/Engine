package UtilityGeneration {
    private import VanguardNormative::*;
    doc /* Planned Phases 7–12. Phase 6 is active in OrionDesign R88–R96. Allocation indicates intended responsibility only.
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

    // Phase 7 — Demand and routing
    requirement <U06> uniqueConsumers {
        subject system : GenerationSystem;
        doc /* Resolve aliases to a single consumer key before aggregating demand. Reject
               ambiguous assignments and report unconnected consumers separately from connected
               consumers requesting zero. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U06";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate uniqueConsumers to offline;
    verification def UniqueConsumers {
        subject sut : GenerationSystem;
        doc /* Duplicate an alias and compare totals. Disconnect another consumer and retain its
               demand record. */
        objective { verify uniqueConsumers; }
        @VerificationTrace {
            requirementId = "U06";
            subsystem = "uniqueConsumers";
            status = "planned";
            targetPhase = "Phase 7";
            proofScope = "Deduplicating a repeated consumer preserves its single request.";
            smtProof = "verification/proposals/U06.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U07> periodicLoads {
        subject system : GenerationSystem;
        doc /* Evaluate nonnegative periodic usage profiles against simulation ticks. Carry
               fractional microlitres between ticks and conserve the configured integer volume
               over a full cycle. Freeze phase and residual during pause. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U07";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate periodicLoads to editorPlay;
    allocate periodicLoads to standalone;
    verification def PeriodicLoads {
        subject sut : GenerationSystem;
        doc /* Run two cycles with fractional shares, pause at the wrap and restart. Reject a
               zero weight sum. */
        objective { verify periodicLoads; }
        @VerificationTrace {
            requirementId = "U07";
            subsystem = "periodicLoads";
            status = "planned";
            targetPhase = "Phase 7";
            proofScope = "The final residual completes a two-slot integer budget.";
            smtProof = "verification/proposals/U07.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U08> corridorTopology {
        subject system : GenerationSystem;
        doc /* Construct corridor edges only between compatible levels and explicit or validated
               junctions. Preserve disconnected crossings, barriers and independent parallel
               routes. Record every inserted junction as generated. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U08";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate corridorTopology to offline;
    verification def CorridorTopology {
        subject sut : GenerationSystem;
        doc /* Cross two paths on different levels and add a valid same-level branch. Check only
               the branch connects. */
        objective { verify corridorTopology; }
        @VerificationTrace {
            requirementId = "U08";
            subsystem = "corridorTopology";
            status = "planned";
            targetPhase = "Phase 7";
            proofScope = "An explicit crossing on different levels cannot form a junction.";
            smtProof = "verification/proposals/U08.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U09> constrainedPaths {
        subject system : GenerationSystem;
        doc /* Select the least total nonnegative cost among feasible routes using length, grade
               and project penalties. Exclude forbidden footprints and crossings, break ties by
               canonical route key and return no route when infeasible. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U09";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate constrainedPaths to offline;
    verification def ConstrainedPaths {
        subject sut : GenerationSystem;
        doc /* Compare two feasible detours, a cheaper forbidden shortcut and an isolated
               endpoint against a small enumerated graph. */
        objective { verify constrainedPaths; }
        @VerificationTrace {
            requirementId = "U09";
            subsystem = "constrainedPaths";
            status = "planned";
            targetPhase = "Phase 7";
            proofScope = "A cheaper blocked route cannot displace an eligible detour.";
            smtProof = "verification/proposals/U09.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U10> catchmentPartition {
        subject system : GenerationSystem;
        doc /* Assign each reachable load to one eligible destination by feasible path cost and
               capacity policy. Preserve unmatched loads with reasons. Conserve aggregate
               assigned and unmatched load across partitions. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U10";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate catchmentPartition to offline;
    verification def CatchmentPartition {
        subject sut : GenerationSystem;
        doc /* Compare equal-cost sinks, a full sink and a barrier. Account for every load
               exactly once. */
        objective { verify catchmentPartition; }
        @VerificationTrace {
            requirementId = "U10";
            subsystem = "catchmentPartition";
            status = "planned";
            targetPhase = "Phase 7";
            proofScope = "Assigned and unmatched volumes partition total demand.";
            smtProof = "verification/proposals/U10.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 8 — Potable supply
    requirement <U11> supplyBoundaries {
        subject system : GenerationSystem;
        doc /* Represent project-authorised imports and abstractions as distinct bounded
               boundaries. Limit admitted volume by the per-step offer, availability and opening
               space. Keep rejected supply outside the graph. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U11";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate supplyBoundaries to offline;
    allocate supplyBoundaries to editorPlay;
    allocate supplyBoundaries to standalone;
    verification def SupplyBoundaries {
        subject sut : GenerationSystem;
        doc /* Fill a nearly full boundary, disable its feed and restore it without accruing
               missed input. */
        objective { verify supplyBoundaries; }
        @VerificationTrace {
            requirementId = "U11";
            subsystem = "supplyBoundaries";
            status = "planned";
            targetPhase = "Phase 8";
            proofScope = "Insufficient opening space caps admission.";
            smtProof = "verification/proposals/U11.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U12> pressureDistricts {
        subject system : GenerationSystem;
        doc /* Partition consumers by reachable supply head, elevation, route loss and project
               minimum and maximum pressure heads. Report underpressure and overpressure
               separately even inside a connected district. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U12";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate pressureDistricts to offline;
    verification def PressureDistricts {
        subject sut : GenerationSystem;
        doc /* Evaluate equal-elevation branches with differing losses at both inclusive pressure
               limits. */
        objective { verify pressureDistricts; }
        @VerificationTrace {
            requirementId = "U12";
            subsystem = "pressureDistricts";
            status = "planned";
            targetPhase = "Phase 8";
            proofScope = "Greater route loss reduces residual pressure head.";
            smtProof = "verification/proposals/U12.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U13> storageSizing {
        subject system : GenerationSystem;
        doc /* Size usable storage from a specified demand series, refill series and reserve.
               Cover the maximum cumulative deficit over the design interval. Report infeasible
               repeated cycles when average refill falls short. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U13";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate storageSizing to offline;
    verification def StorageSizing {
        subject sut : GenerationSystem;
        doc /* Exercise a peak preceding refill and a persistent deficit. Ensure reserve is
               preserved in the feasible case. */
        objective { verify storageSizing; }
        @VerificationTrace {
            requirementId = "U13";
            subsystem = "storageSizing";
            status = "planned";
            targetPhase = "Phase 8";
            proofScope = "A reserve and an initial deficit both contribute to required stock.";
            smtProof = "verification/proposals/U13.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U14> catalogueSizing {
        subject system : GenerationSystem;
        doc /* Select the smallest permitted diameter meeting design flow, velocity and head-loss
               limits using a declared resistance model and units. Keep observed dimensions fixed
               and report inadequacy or an exhausted catalogue. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U14";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate catalogueSizing to offline;
    verification def CatalogueSizing {
        subject sut : GenerationSystem;
        doc /* Compare boundary flow with a larger load, an undersized observed pipe and an
               infeasible catalogue. */
        objective { verify catalogueSizing; }
        @VerificationTrace {
            requirementId = "U14";
            subsystem = "catalogueSizing";
            status = "planned";
            targetPhase = "Phase 8";
            proofScope = "At fixed positive flow a larger area lowers mean velocity.";
            smtProof = "verification/proposals/U14.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U15> boostSelection {
        subject system : GenerationSystem;
        doc /* Propose a directed booster only for a positive head deficit on a feasible route.
               Enforce a specified gain range and report unresolved pressure constraints. Keep
               pumped edges irreversible. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U15";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate boostSelection to offline;
    verification def BoostSelection {
        subject sut : GenerationSystem;
        doc /* Check passive supply, exact gain, insufficient maximum gain and reversed gradient
               with the pump off. */
        objective { verify boostSelection; }
        @VerificationTrace {
            requirementId = "U15";
            subsystem = "boostSelection";
            status = "planned";
            targetPhase = "Phase 8";
            proofScope = "Gain equal to the deficit reaches the target head.";
            smtProof = "verification/proposals/U15.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U16> isolationDesign {
        subject system : GenerationSystem;
        doc /* Evaluate candidate loops and isolation valves by removing each specified link in
               turn. Report affected consumer keys for each outage. Only count paths from an
               eligible active source. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U16";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate isolationDesign to offline;
    verification def IsolationDesign {
        subject sut : GenerationSystem;
        doc /* Close a single feed then repeat with a disjoint backup and a disabled source. */
        objective { verify isolationDesign; }
        @VerificationTrace {
            requirementId = "U16";
            subsystem = "isolationDesign";
            status = "planned";
            targetPhase = "Phase 8";
            proofScope = "An active backup retains connectivity after a primary closure.";
            smtProof = "verification/proposals/U16.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 9 — Foul conveyance
    requirement <U17> gravityProfiles {
        subject system : GenerationSystem;
        doc /* Resolve invert elevations from terrain samples and cover bounds. Require positive
               length and minimum downstream fall on every gravity span including bends. Report
               infeasible spans without silently changing observed inverts. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U17";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate gravityProfiles to offline;
    verification def GravityProfiles {
        subject sut : GenerationSystem;
        doc /* Test a midspan hump, a fixed invert and exact minimum fall. Reject a flat span
               when fall is required. */
        objective { verify gravityProfiles; }
        @VerificationTrace {
            requirementId = "U17";
            subsystem = "gravityProfiles";
            status = "planned";
            targetPhase = "Phase 9";
            proofScope = "An exact positive minimum grade implies downhill flow.";
            smtProof = "verification/proposals/U17.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U18> collectorLoads {
        subject system : GenerationSystem;
        doc /* Accumulate upstream design flows along directed collector branches without
               counting a service twice. Detect unsupported gravity cycles and retain unmatched
               flow when capacity is exceeded. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U18";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate collectorLoads to offline;
    verification def CollectorLoads {
        subject sut : GenerationSystem;
        doc /* Merge two branches with a repeated service key and reject a directed cycle. Report
               excess separately. */
        objective { verify collectorLoads; }
        @VerificationTrace {
            requirementId = "U18";
            subsystem = "collectorLoads";
            status = "planned";
            targetPhase = "Phase 9";
            proofScope = "Two distinct positive contributions exceed either branch alone.";
            smtProof = "verification/proposals/U18.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U19> liftControl {
        subject system : GenerationSystem;
        doc /* Drive a wet well pump with separate start and stop levels, retaining the prior
               command between thresholds. Require eligible power and available stock. Reject
               unordered thresholds. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U19";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate liftControl to editorPlay;
    allocate liftControl to standalone;
    verification def LiftControl {
        subject sut : GenerationSystem;
        doc /* Cross both thresholds in both directions, lose power inside the band and restore
               power. Verify no chatter. */
        objective { verify liftControl; }
        @VerificationTrace {
            requirementId = "U19";
            subsystem = "liftControl";
            status = "planned";
            targetPhase = "Phase 9";
            proofScope = "Inside the hysteresis band the prior running command persists.";
            smtProof = "verification/proposals/U19.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U20> risingMains {
        subject system : GenerationSystem;
        doc /* Allow explicit directed pumped wastewater links between compatible stores. Require
               sufficient gain for static lift and loss, cap by rating and space and block
               reverse flow and unpowered transfers. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U20";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate risingMains to offline;
    allocate risingMains to editorPlay;
    allocate risingMains to standalone;
    verification def RisingMains {
        subject sut : GenerationSystem;
        doc /* Lift to a higher store, then disable supply and reverse the gradient. Keep a
               neighbouring gravity branch independent. */
        objective { verify risingMains; }
        @VerificationTrace {
            requirementId = "U20";
            subsystem = "risingMains";
            status = "planned";
            targetPhase = "Phase 9";
            proofScope = "Positive static lift consumes part of the available gain.";
            smtProof = "verification/proposals/U20.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U21> sewerSeparation {
        subject system : GenerationSystem;
        doc /* Keep foul, combined and surface networks distinct. Permit transfers between
               classes only at declared compatible devices. Report geometric conflicts and
               enforce project separation distances in three dimensions. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U21";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate sewerSeparation to offline;
    verification def SewerSeparation {
        subject sut : GenerationSystem;
        doc /* Cross foul and surface pipes at safe and unsafe clearances. Verify neither
               crossing authorises transfer. */
        objective { verify sewerSeparation; }
        @VerificationTrace {
            requirementId = "U21";
            subsystem = "sewerSeparation";
            status = "planned";
            targetPhase = "Phase 9";
            proofScope = "A plan crossing with sufficient vertical clearance meets separation.";
            smtProof = "verification/proposals/U21.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 10 — Surface drainage
    requirement <U22> surfacePartition {
        subject system : GenerationSystem;
        doc /* Assign each contributing cell to a reachable inlet, an explicit exit or retained
               surface storage using terrain and barriers. Resolve flats deterministically and
               preserve closed depressions. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U22";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate surfacePartition to offline;
    verification def SurfacePartition {
        subject sut : GenerationSystem;
        doc /* Route a sloped grid with a wall, a flat and a trapped hollow. Compare a hand-
               labelled catchment. */
        objective { verify surfacePartition; }
        @VerificationTrace {
            requirementId = "U22";
            subsystem = "surfacePartition";
            status = "planned";
            targetPhase = "Phase 10";
            proofScope = "A closed depression retains all input when its exit is blocked.";
            smtProof = "verification/proposals/U22.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U23> runoffYield {
        subject system : GenerationSystem;
        doc /* Convert precipitation depth and contributing area to whole microlitres with
               bounded runoff fractions. Partition infiltration, retained water and mobile runoff
               once. Preserve fractional carry between updates. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U23";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate runoffYield to editorPlay;
    allocate runoffYield to standalone;
    verification def RunoffYield {
        subject sut : GenerationSystem;
        doc /* Compare a one-square-metre millimetre pulse on permeable and sealed surfaces.
               Reject fractions outside zero to one. */
        objective { verify runoffYield; }
        @VerificationTrace {
            requirementId = "U23";
            subsystem = "runoffYield";
            status = "planned";
            targetPhase = "Phase 10";
            proofScope = "One millimetre over one square metre gives one million microlitres.";
            smtProof = "verification/proposals/U23.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U24> inletAllocation {
        subject system : GenerationSystem;
        doc /* Share cell water and receiver space across competing inlets in stable ID order.
               Respect blockage and rating. Debit only captured volume and prevent simultaneous
               duplicate capture through overlapping tiles. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U24";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate inletAllocation to editorPlay;
    allocate inletAllocation to standalone;
    verification def InletAllocation {
        subject sut : GenerationSystem;
        doc /* Overlay two inlets on a limited cell, repeat at a tile seam and block the first
               inlet. */
        objective { verify inletAllocation; }
        @VerificationTrace {
            requirementId = "U24";
            subsystem = "inletAllocation";
            status = "planned";
            targetPhase = "Phase 10";
            proofScope = "Two bounded captures cannot overdraw the cell.";
            smtProof = "verification/proposals/U24.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U25> surchargeExchange {
        subject system : GenerationSystem;
        doc /* Return eligible surcharged stock to a declared surface cell subject to opening
               stock and receiver limits. Keep rejected volume in its store and prevent recapture
               in the same tick. Retain fluid identity. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U25";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate surchargeExchange to editorPlay;
    allocate surchargeExchange to standalone;
    verification def SurchargeExchange {
        subject sut : GenerationSystem;
        doc /* Fill a surface cell, reopen space and attempt same-step recapture. Reconcile stock
               and surface deltas. */
        objective { verify surchargeExchange; }
        @VerificationTrace {
            requirementId = "U25";
            subsystem = "surchargeExchange";
            status = "planned";
            targetPhase = "Phase 10";
            proofScope = "A return to the surface cancels the corresponding storage debit.";
            smtProof = "verification/proposals/U25.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U26> floodContinuity {
        subject system : GenerationSystem;
        doc /* Carry retained surface volumes across grid streaming by stable cell identity.
               Account separately for explicit boundary exits. Reject a failed remap without
               losing the prior field. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U26";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate floodContinuity to editorPlay;
    allocate floodContinuity to standalone;
    verification def FloodContinuity {
        subject sut : GenerationSystem;
        doc /* Stream a flooded patch out and back, including a partial overlap and failed remap.
               Compare conserved volumes. */
        objective { verify floodContinuity; }
        @VerificationTrace {
            requirementId = "U26";
            subsystem = "floodContinuity";
            status = "planned";
            targetPhase = "Phase 10";
            proofScope = "Retained and exported water equal the pre-stream volume.";
            smtProof = "verification/proposals/U26.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    // Phase 11 — Continuous operation
    requirement <U27> processChains {
        subject system : GenerationSystem;
        doc /* Order explicitly typed treatment stages by declared device identity. Cap each by
               available feed, throughput and product space. Prevent reuse of newly processed
               stock until the next tick. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U27";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate processChains to offline;
    allocate processChains to editorPlay;
    allocate processChains to standalone;
    verification def ProcessChains {
        subject sut : GenerationSystem;
        doc /* Run two serial conversions with an empty intermediate store, then stop the
               downstream stage and fill the store. */
        objective { verify processChains; }
        @VerificationTrace {
            requirementId = "U27";
            subsystem = "processChains";
            status = "planned";
            targetPhase = "Phase 11";
            proofScope = "An empty intermediate store supplies no same-step feed.";
            smtProof = "verification/proposals/U27.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U28> outletBudgets {
        subject system : GenerationSystem;
        doc /* Reserve ordinary discharges before overflow. Track accepted releases by outlet,
               fluid and receiving boundary. Count each diversion once and retain any unaccepted
               volume with its sender. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U28";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate outletBudgets to editorPlay;
    allocate outletBudgets to standalone;
    verification def OutletBudgets {
        subject sut : GenerationSystem;
        doc /* Compete two outlets for one residual budget and compare signed offers with
               released totals. */
        objective { verify outletBudgets; }
        @VerificationTrace {
            requirementId = "U28";
            subsystem = "outletBudgets";
            status = "planned";
            targetPhase = "Phase 11";
            proofScope = "A diverted volume already credited to an outlet cannot increase its total again.";
            smtProof = "verification/proposals/U28.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U29> dutySchedules {
        subject system : GenerationSystem;
        doc /* Resolve repeating source, pump and stage schedules on successful tick numbers.
               Intersect permissions with supply, damage and operator overrides. A rejected tick
               consumes no schedule transition. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U29";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate dutySchedules to editorPlay;
    allocate dutySchedules to standalone;
    verification def DutySchedules {
        subject sut : GenerationSystem;
        doc /* Cross a cycle boundary with a failed powered device, reject and retry the boundary
               tick. */
        objective { verify dutySchedules; }
        @VerificationTrace {
            requirementId = "U29";
            subsystem = "dutySchedules";
            status = "planned";
            targetPhase = "Phase 11";
            proofScope = "A scheduled permission cannot override a failed device.";
            smtProof = "verification/proposals/U29.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U30> delayedReturns {
        subject system : GenerationSystem;
        doc /* Partition delivered volume into consumed and queued shares by explicit bounded
               fractions. Offer queued returns once on the next committed tick. Record rejection
               and prevent duplication on retry. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U30";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate delayedReturns to editorPlay;
    allocate delayedReturns to standalone;
    verification def DelayedReturns {
        subject sut : GenerationSystem;
        doc /* Reject a tick with pending returns, retry with a full receiver and then restore
               capacity. Check the old offer expires. */
        objective { verify delayedReturns; }
        @VerificationTrace {
            requirementId = "U30";
            subsystem = "delayedReturns";
            status = "planned";
            targetPhase = "Phase 11";
            proofScope = "A consumed share and its pending remainder exhaust delivery.";
            smtProof = "verification/proposals/U30.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U31> systemLedger {
        subject system : GenerationSystem;
        doc /* Reconcile opening and closing stores, pending returns and retained surface volume
               with imports, rain, net use, losses, exports and rejected returns in whole
               microlitres. Cancel internal transfers once. Reject arithmetic overflow before
               commit. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U31";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate systemLedger to editorPlay;
    allocate systemLedger to standalone;
    verification def SystemLedger {
        subject sut : GenerationSystem;
        doc /* Run a multi-day fixture with a leak, outage and storm. Compare each tick with an
               independent ledger and force overflow. */
        objective { verify systemLedger; }
        @VerificationTrace {
            requirementId = "U31";
            subsystem = "systemLedger";
            status = "planned";
            targetPhase = "Phase 11";
            proofScope = "An internal transfer cancels from a two-store ledger with an import.";
            smtProof = "verification/proposals/U31.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

    requirement <U32> restartContinuity {
        subject system : GenerationSystem;
        doc /* Keep balances, clock, residuals, queues and diagnostics in the Play copy. Pause
               preserves them, manual stepping advances once and restart reconstructs the same
               initial state. Leave authored data untouched. */
        @NormativeRef {
            'standard' = "Orion Architecture";
            volume = "Planned utility generation";
            clause = "U32";
            normType = "shall";
            uri = "ARCHITECTURE.md";
        }
    }
    allocate restartContinuity to editorPlay;
    allocate restartContinuity to standalone;
    verification def RestartContinuity {
        subject sut : GenerationSystem;
        doc /* Run independent copies with different controls and compare a restarted trace with
               a clean replay. */
        objective { verify restartContinuity; }
        @VerificationTrace {
            requirementId = "U32";
            subsystem = "restartContinuity";
            status = "planned";
            targetPhase = "Phase 11";
            proofScope = "A paused manual step advances exactly one successful tick.";
            smtProof = "verification/proposals/U32.py";
            component = "proposals/UtilityGeneration.sysml";
        }
    }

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
