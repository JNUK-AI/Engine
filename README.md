<p align="center">
  <img src="docs/images/Orion.webp" width="360" alt="Illustration of a battleship underway in a blue and silver frame">
</p>

# Orion

Orion is a C++23 3D engine for Linux. Build a scene in the editor, add custom behaviour in C++ and run the same `.world` file in the standalone player.

You can also [embed the simulation and OpenGL renderer](docs/Extensions.md#embed-the-libraries) in your own application with CMake.

- **Edit** scene hierarchies, transforms, lights and linked OBJ meshes. Preview changes on a disposable copy of the world.
- **Render** procedural materials, dynamic shadows, reflections and baked interior lighting with OpenGL. Reversed floating-point depth keeps closely spaced surfaces distinct at long viewing distances.
- **Build** interactive scenes with reusable cameras, character movement, stairs, doors and lifts.
- **Automate** editing, simulation and image capture through an optional [local MCP server](docs/ModelControl.md).

[![Orion editor showing HMS Courageous from the port quarter, sailors on the flight deck and a Swordfish with wings spread on the aft lift](docs/images/editor.png)](projects/Courageous/README.md)

[Explore HMS Courageous](projects/Courageous/README.md) · Optional walkthrough with working aircraft lifts and two hangar decks.

## Optional utility networks

Phase 6 adds [evidence and reproducible bundles](ARCHITECTURE.md#utility-generation) to Orion::Core. Use [Generation.h](include/orion/Generation.h) to validate a project candidate and retain a graph for simulation. A project provides a `GenerationPlan` and an independent `GenerationPolicy`. The [synthetic tests](tests/GenerationTests.cpp) include a complete two-port example.

```cpp
Orion::GenerationStore store;
store.publish(plan, policy, "network.og");
Orion::GenerationSnapshot snapshot = store.current();
Orion::UtilityNetwork network(snapshot->graph);
```

Omit the path for in-memory use. Call `store.load("network.og", policy)` to verify a saved bundle. Catch invalid input and file errors before replacing an active simulation. A failed load preserves the previous snapshot. Use `snapshot->review` for unresolved alternatives and `snapshot->ancestors(key)` for supporting fields.

Phase 7 adds [demand and routing](ARCHITECTURE.md#demand-and-routing). Use [Routing.h](include/orion/Routing.h) to deduplicate aliases, distribute requests over simulation ticks and assign sites to reachable destinations. For example, a project can supply two junctions and a candidate corridor.

```cpp
Orion::CorridorNetwork corridors(
    { { "site", { 0, 0, 0 } }, { "main", { 8, 0, 0 } } },
    { { "lateral", "site", "main" } });
Orion::CatchmentReport report = corridors.partition(
    { { "home", "door", "site", 5000 } }, { { "supply", "main", 6000 } });
```

Here `report.assigned.at("supply")` is 5,000 microlitres for the cycle. The inferred path in `report.decisions.at("home")` uses the eight-metre lateral. If capacity falls below 5,000, the entire request stays unmatched with reason `Unmatched::Capacity`. Keep the project’s evidence and operating rules with any generated graph.

Phase 8 adds [supply design](ARCHITECTURE.md#supply-design). Use [Hydraulics.h](include/orion/Hydraulics.h) to bound imports and abstractions and inspect pressure districts or individual pipe outages. Use [Supply.h](include/orion/Supply.h) to size storage and bores and evaluate directed boosters.

```cpp
Orion::StorageDesign tank = Orion::sizeStorage({ 4, 0, 3 }, { 0, 7, 0 }, 2);
```

In this small example the first interval needs 6 microlitres including reserve. Repeating the cycle needs 9 because the last withdrawal and the next cycle’s first withdrawal both precede refill. If total refill falls below demand, `tank.repeated` is empty and `tank.interval` still describes one pass from full storage.

Phase 9 adds [sewer design](ARCHITECTURE.md#sewer-design). Use [Sewer.h](include/orion/Sewer.h) to fit gravity profiles, check collector capacities and inspect three-dimensional clearances. Attach an optional `RisingMain` to a directed pump profile for automatic wet-well control.

```cpp
Orion::GravityDesign sewer = Orion::fitGravity(
    { { { 0, 10, 0 }, 8 }, { { 3, 10, 4 } } }, 0.5, 1, 3, 0.1);
```

In this example the recorded inlet invert stays at 8 metres. The five-metre span needs half a metre of fall, so the derived outlet invert is 7.5 metres and the centreline is at 7.75 metres. Inspect `failedSample` and `failedSpan` before using a profile.

Phase 10 adds [surface drainage](ARCHITECTURE.md#surface-drainage). Include [Drainage.h](include/orion/Drainage.h) and supply terrain neighbours that water can cross. This pulse deposits one litre of mobile runoff at inlet 2.

```cpp
Orion::FloodField field({ { 1, { 5 } }, { 2, { 4, Orion::DrainTarget::Inlet } } },
    { { 1, 2 } }, "runoff");
field.rain({ { 1, 1000000 } });
```

Bind an inlet to cell 2 and pass the field to the hydraulic step to capture available water.

Phase 11 adds [continuous water operation](ARCHITECTURE.md#continuous-water-operation). Use [Operation.h](include/orion/Operation.h) for scheduled equipment, shared discharge budgets, next-tick returns and checked water balances.

Phase 12 adds [water validation and inspection](ARCHITECTURE.md#water-validation-and-inspection). Use [Validation.h](include/orion/Validation.h) to balance selected junctions, check scenarios and workload budgets, or inspect evidence per field. For example, given a hydraulic network named `water` with a junction at ID 2 and prescribed boundaries, request zero net storage change there.

```cpp
Orion::BalanceProfile profile { { { 2, 0 } } };
Orion::BalanceReport report = Orion::balanceStep(water, profile);
```

A converged result has already advanced the tick. On failure the opening state remains available for retry. If a correction leaves every effective junction head unchanged while residuals exceed tolerance, the solver returns `SolveStatus::Exhausted` early. Inspect the affected nodes and links before retrying.

Phase 13 adds [unified generation](ARCHITECTURE.md#unified-generation). Pass the decoded studies and service register in an `AssemblyPlan` and pin the expected inputs independently in an `AssemblyPolicy`. With [Assembly.h](include/orion/Assembly.h) included, publish and retain a candidate as follows.

```cpp
Orion::AssemblyStore store;
store.publish(plan, policy);
Orion::AssemblySnapshot candidate = store.current();
```

Inspect `candidate->evidence` for direct observations, inferred routes and unresolved conflicts. Use `candidate->decisions` for individual service assignments and `candidate->totals` for the known volume and unknown count per service and disposition. A failed replacement preserves the last accepted snapshot. See the [two-study example](tests/AssemblyTests.cpp) for input preparation.

Phase 14 adds [potable distribution](ARCHITECTURE.md#potable-distribution). Use [Distribution.h](include/orion/Distribution.h) to size shared mains, replay reserves and compare independent supply outages. For example, a two-slot store with delayed replenishment needs 10 microlitres for one pass and 13 for repeated operation.

```cpp
std::vector<Orion::ReserveDemand> cycle { { 4, 8, 1 }, { 4, 0, 2 } };
Orion::StorageDesign sizes = Orion::sizeReserve(cycle);
```

For an outage study, pass a `DistributionPlan`, a `DistributionOutage` and a positive tick count to `reviewDistribution`. Each call starts from the plan’s opening stock. Compare [final-tick results](ARCHITECTURE.md#interpreting-a-distribution-trial) over equal durations. Keep the trial results separate from survey evidence.

Phase 15 adds [sewer collection and transfer](ARCHITECTURE.md#sewer-collection-and-transfer). Use [Collection.h](include/orion/Collection.h) to search disconnected branches, check gravity joints and clearances, and replay wet wells against shared downstream limits. A successful route is an inferred proposal. Keep direct survey observations and simulated receipts separate. See the [two-branch example](tests/CollectionTests.cpp) for a lift and a gravity branch sharing a trunk.

For a gravity-only trial, include `<orion/Collection.h>`. All volumes below are in microlitres for one simulation tick.

```cpp
Orion::CollectionPlan plan;
plan.network = { { "foul", "combined", "runoff" }, { { 7, 1, 2, "foul", 1 } }, { { 2, "foul" } } };
plan.origins[42] = { { 1, { 0, 0, 0 }, "foul", 60, 100 }, { 7 } };
Orion::CollectionSession session(plan);
Orion::CollectionInput input;
input.links[7] = 50;
input.terminals[2] = 40;
input.incoming[42] = { "foul", 10 };
const Orion::CollectionSlot& slot = session.step(input);
```

Terminal 2 receives 40 of the opening 60. Reach 7 has 10 of its budget left. Origin 42 retains 20 and takes 10 new arrivals, so the next tick opens with 30. Copy the slot to keep a snapshot across calls. The reference follows the session’s latest successful step.

Phase 16 adds [surface drainage trials](ARCHITECTURE.md#surface-drainage-trials). Use [Storm.h](include/orion/Storm.h) for one catchment at a time. Supply live or scripted increments for each exposed patch. In this sealed square metre, a millimetre of rain leaves one litre of mobile water.

```cpp
Orion::StormPlan plan;
plan.classes = { "foul", "combined", "runoff" };
plan.patches[1] = { 10, 1, { 0, Orion::DrainTarget::None, 1000000 } };
Orion::StormSession storm(plan);
Orion::StormInput input;
input.scenario[1] = 1000000;
storm.step(input);
const Orion::StormLedger interval = storm.close();
```

Here `interval.mobile` and the next `storm.ledger().openingSurface` both equal 1,000,000 µL. To continue the example, unload the patch for a tick and restore it in dry weather.

```cpp
storm.remap({});
storm.step({});
storm.remap({ 1 });
Orion::StormInput dry;
dry.live[1] = 0;
storm.step(dry);
const Orion::StormLedger next = storm.close();
```

The second interval has two ticks, zero precipitation and the same litre of mobile water. An empty input is valid while no exposed patch is mounted. After remapping, every mounted owner needs one explicit depth, even on a dry tick. See the [device tests](tests/StormTests.cpp) for competing inlets and delayed returns. An inferred gully retains its inferred status throughout a trial.

Phase 17 adds [treatment and return flows](ARCHITECTURE.md#treatment-and-return-flows) to [WaterOperation](include/orion/Operation.h). This synthetic example commissions one stage and routes four fifths of actual delivery to a separate wastewater store. Volumes are in microlitres and the stage rating is in litres per second.

```cpp
Orion::UtilityGraph graph { {
    { 1, { 0, 0, 0 }, "raw", 10, 10 },
    { 2, { 1, 0, 0 }, "product", 0, 10 },
    { 3, { 2, 0, 0 }, "waste", 0, 10 }
}, { } };
Orion::WaterProcesses devices;
devices.stages[7] = { 1, 2, "raw", "product", 1 };
Orion::OperationPlan plan;
plan.works.emplace();
plan.works->recipes[7] = { "raw", "product", true };
plan.stages[7] = { true, false };
plan.routes[2] = { 3, "waste", 8000 };
Orion::WaterOperation run(Orion::HydraulicNetwork(graph,
    { { 1, { 1 } }, { 2, { 1 } }, { 3, { 1 } } }, { }, devices), plan);
run.step();
Orion::OperationInput draw;
draw.commands.demand[2] = 5;
run.step(draw);
const Orion::ServiceSettlement service = run.last().works.services.at(2);
run.step();
```

The first tick processes 10. The second delivers 5, consumes 1 and queues 4. The third admits the 4 to store 3. The copied `service` retains the second tick’s figures. To compare a disconnected service with the same return fraction, continue the example with a fresh session.

```cpp
plan.routes.erase(2);
plan.works->disconnected[2] = 8000;
Orion::WaterOperation isolated(Orion::HydraulicNetwork(graph,
    { { 1, { 1 } }, { 2, { 1 } }, { 3, { 1 } } }, { }, devices), plan);
isolated.step();
const Orion::OperationReport& report = isolated.step(draw);
```

Now `report.tick.disconnected` is 4, consumption is still 1 and the queue is empty. Declaring both policies for node 2 would reject the plan. The original session keeps its own copy of the connected route.

An explicit works policy requires permission for every outlet. Leaving `authorised` empty denies all releases. Omitting the works policy entirely preserves existing manual controls.

Phase 18 adds [operating publication](ARCHITECTURE.md#operational-publication). Use [OperatingStore](include/orion/OperatingBundle.h) with a separately validated assembly and pinned project profile. The project supplies the settings decoder and reserves authored graph and scene IDs. Start one `OperatingPlay` per session from `store.current()` after successful installation. Detaching leaves existing readers intact.

Use `original` for survey records and `generated` for a bound asset’s field and ancestry. Call `store.reading(trace, play)` before displaying simulated values. Shared exports require explicit grants across every ancestor. Retrieval instructions have separate permission and can accompany a withheld source. See the [publication tests](tests/OperatingBundleTests.cpp) for a complete synthetic example.

[Phase 19](ARCHITECTURE.md#regional-acceptance) adds [regional acceptance checks](include/orion/Acceptance.h). Replay scenarios from a common opening, assess the full service register and compare at least two complete periods with a restart. A single-threaded offline harness can measure generation, loading and coupled ticks in fresh child processes. Check the exact policy, candidate and report digests before accepting a result. Projects supply the scenarios, budgets and measured evidence. A passing simulation does not turn inferred infrastructure into survey evidence.

[Orion R68–R87](model/Orion.sysml) cover optional utility simulation and inspection. Projects supply topology, operating profiles, data sources and controls. The default editor starts empty. The examples assume a project registry named `registry`.

Register a [utility system](include/orion/Utility.h) from a project extension in either host. This example starts with a litre and moves up to one millilitre per fixed step. The endpoints share the same service key. Intermediate points describe the pipe in world metres.

```cpp
Orion::UtilityGraph graph {
    { { 1, { 0, 4, 0 }, "water", 1000000 }, { 2, { 3, 0, 0 }, "water" } },
    { { 10, 1, 2, {} } }
};
registry.addSystem("water", Orion::utilitySystem(graph,
    [](const Orion::UtilityNetwork& network, const Orion::Step&) {
        Orion::UtilityBatch batch;
        batch.transfers[10] = std::min<Orion::Microlitres>(network.stock(1), 1000);
        return batch;
    }));
```

Include `<algorithm>` and `<orion/Utility.h>`. The project requests transfers explicitly. See [validation, accounting and restart behaviour](ARCHITECTURE.md#utility-networks).

For head-driven flow, include `<orion/Hydraulics.h>` and use the following registration instead of the manual batch above. On the same graph a four-metre drop and resistance of two would request 2 L/s. The 0.6 L/s rating and half-open valve limit flow to 0.3 L/s.

```cpp
Orion::HydraulicNetwork pipes(graph,
    { { 1, { 4 } }, { 2, { 0 } } },
    { { 10, { 2, 0.6, 0.5 } } });
registry.addSystem("water", Orion::hydraulicSystem(pipes));
```

Pass a planner as the second argument to `hydraulicSystem` to read the previous report via `last()` and return `HydraulicCommands` each tick. Set node capacities and initial stock in microlitres. See [hydraulic steps](ARCHITECTURE.md#hydraulic-steps) for the units, priority rules and limitations.

### Treatment and runoff

A project can give each store a fluid class and route stock through an explicit conversion. In this example, a 30 L/s stage processes 500,000 microlitres per tick until it runs out of feed or product space.

```cpp
Orion::UtilityGraph stores {
    { { 1, { 0, 0, 0 }, "water", 1000000, 1000000, "raw" },
        { 2, { 1, 0, 0 }, "water", 0, 1000000, "treated" } },
    {}
};
Orion::WaterProcesses devices;
devices.stages[1] = { 1, 2, "raw", "treated", 30 };
Orion::HydraulicNetwork works(stores, { { 1, { 0 } }, { 2, { 0 } } }, {}, devices);
registry.addSystem("works", Orion::hydraulicSystem(works));
```

For typed inflow set both `commands.input[id]` and `commands.inputClasses[id]`. To collect runoff, configure `devices.inlets` before constructing the network and pass the sky entity ID as the third argument to `hydraulicSystem`. Register it after the system publishing the rain field. Ordinary outlets use `commands.releases`. Overflow outlets take only qualifying excess. Read the [processing order and limits](ARCHITECTURE.md#treatment-drainage-and-discharge) before configuring outlets.

### Failures and inspection

To model interruptions, set the supply node’s `HeadProfile::source` to true and each served node’s `consumer` to true. Assign an optional `power` key to each dependent pipe or process and send `commands.power[key] = true` on every supplied tick. For a break leaking 0.3 L/s use `commands.conditions[link] = { 0.3, true }`. Send `commands.conditions[link] = {}` once to repair it. Read `last().connected`, `last().loss` and `last().totalLoss` after a successful tick. See [failures, power and isolation](ARCHITECTURE.md#failures-power-and-isolation).

For inspection include `<orion/UtilityView.h>`. Build the layer once from the first example’s graph. In a custom host, set `frame.inspection` after extraction and before rendering each frame. The host supplies the `inspecting` toggle. Here link 10 has a 0.25 m diameter and node 1 has a one-metre equipment envelope. Reserve pick IDs 101 and 102 in the host.

```cpp
Orion::UtilityNetwork network(graph);
Orion::InspectionLayer layer = Orion::utilityView(network,
    { { 10, { 101, .25f } } }, { { 1, { 102, { 1, 1, 1 } } } });
frame.inspection = inspecting ? layer : nullptr;
```

For a directly stepped network, call `pipes.snapshot()` after `pipes.step()`. For registered systems, pass a callback accepting `Orion::HydraulicSnapshot` as the fourth argument to `hydraulicSystem` to receive the Play copy’s completed steps. Use `snapshot->nodes.at(id)`, `snapshot->links.at(id)` or `snapshot->outlets.at(id)`. See [utility inspection](ARCHITECTURE.md#utility-inspection) for units and limits.

### Demand completion

Phase 20 adds [daily service demand](include/orion/Demand.h). Build a `DemandStudy` from independently pinned observations, service keys and optional versioned assumptions. Use `demandCensus` to inspect measurements, estimates, disputed observations and unresolved services. Use `allocateDemand` to share one load without rounding loss. [The field and timing rules](ARCHITECTURE.md#demand-completion) describe source contexts, units and eligibility.

```cpp
// study and policy come from the project adapter.
Orion::DemandRegister census = Orion::demandCensus(study, policy);
std::map<Orion::ServiceKey, Orion::LoadCycle> loads =
    Orion::dailyPulses(census, Orion::DemandCase::Central, { 1, 2, 3, 2 });
```

The four weights represent six hours each. Advance a cursor once per committed 60 Hz tick. For a registered service, a missing cursor means unknown demand. A measured zero has its own cursor. Check `census.evidence->review` for conflicting meter fields before interpreting missing amounts. A service with no known quantities has no entry in `census.totals`.

[DemandTests.cpp](tests/DemandTests.cpp) shows how to declare a surveyed outline, derive its area and infer a use category. The profile supplies the estimated volume. The original geometry remains available for inspection.

### Potable supply

Phase 21 adds [potable network balancing](ARCHITECTURE.md#potable-network-balancing). Start with `completeMains` for one pressure zone and inspect each path and its capacity holds. A surveyed bore describes only the measured pipe field. Routes selected by the algorithm remain inferred.

Inspect `MainPath::hold` before using a route. `NoFeed` means no eligible import was available in the zone. `NoPath` means no permitted directed path reached the site. `Capacity` retains the candidate route and lists inadequate reaches. For each used reach, `MainDesign::peakSlot` gives the earliest zero-based slot with the highest combined demand and refill.

For [a working example](tests/PotableTests.cpp), see `district()` and `PotableSearch.Limit`. Supply a validated distribution graph with `network.offers` empty. Declare the feeds and internal reserves on `PotablePlan`. Call `balancePotable` with named settings, a schedule and a trial limit. Only a feasible result includes an accepted choice and replay frames. To dispatch a configured plan directly, keep one `PotableSession` across calls to `step`. A missing request override uses the configured demand. An explicit `std::nullopt` records unknown demand.

For a rejected alternative, inspect `PotableAttempt::interval` and the associated site IDs and balance report. The first failing interval is numbered from one. Zero indicates success. In direct dispatch, `PotableFrame::tick` uses zero for a failed solve. Retry from that same opening without advancing the project demand schedule.

### Foul network completion

Phase 22 adds [foul route review and dispatch](include/orion/Foul.h). Call `completeFoul` with a finite set of candidate chains. Inspect each review before commissioning the selected origin. A mapped pump or measured invert only supports the recorded field. The project supplies evidence and permissions separately.

`FoulDecision::reviews` keeps one result per candidate key. Check `selected` and `origin` together. A `Feasible` review can lose on cost or key. A `Deferred` lift was skipped because a gravity route passed. If no route passes, inspect `failedReach` and the gravity review where available.

For a commissioned `FoulPlan`, bind every consumer to a foul or combined origin. Receiver zero records a disconnected share. Start one `FoulSession` alongside the supply session. At each tick use `preview(water, input)` to reserve intake against the committed potable frame. Obtain confirmation from the receiving system, then call `step(water, input, receipts)` with the same inputs. Retry a rejected receipt against that same frame. Keep `input.incoming` for independent inflows and leave `input.outletRoom` empty. The session derives the available space from each relief store.

For example, a site receiving 4 µL against a 10 µL request at an 80% return fraction queues 3 µL with 0.2 µL carried into the next calculation. The 3 µL enters the collection queue on the next tick even if that tick’s demand is unknown. Check `collection.received` for confirmed terminal intake after a successful step.

The [examples](tests/FoulTests.cpp) exercise detours, a power trip, shared terminal contention and a synthetic district driven by `PotableSession`. See the [accounting rules](ARCHITECTURE.md#foul-network-completion) for the distinction between queued returns and confirmed intake.

### Surface integration

Phase 23 adds [tiled runoff and weather](include/orion/Surface.h). Give each tile the same grid registration. A square at column 2 and row 3 on a 1,000 mm grid starts at local (2,000, 3,000) mm. Use a pitch of 1 to 65,535 mm and set each sampled patch’s area to the pitch squared in mm². Supply rectangular cover claims in those local coordinates. Split complex outlines before submission. Keep cells without terrain in the mask and omit their storm patches. The [coverage report](ARCHITECTURE.md#surface-integration) separates unsampled area from sampled ground with unresolved cover.

Construct `SurfaceSession` with the registered plan. All tiles start mounted. Call `mount` with the full set of desired tile IDs and temporarily closed exit IDs. Each call replaces both sets. Provide one `WeatherPulse` per tick, beginning at one unless an elapsed clock offset was supplied. Provide a source, revision and either `EvidenceClass::Surveyed` or `EvidenceClass::Assumed`. Include one depth in nanometres per mounted tile with terrain samples, including zero for a dry tile. Use `step` to inspect the source and cumulative ledger, and `close` to start a new accounting interval without resetting the simulation.

For example, 1 mm of rain is 1,000,000 nm. On a 1 m² square this adds 1,000,000 µL before losses. Inspect `report().capture` for the device assigned to a contributing cell and `last().ledger.captures` for actual cumulative intake by device. Temporarily closing a device preserves its assignment.

The [surface tests](tests/SurfaceTests.cpp) show how to withhold a tile, restore a blocked outlet and compare split rainfall across midnight. Surveyed drain locations remain evidence of the feature alone. Projects declare the simulated connections and combined interfaces separately.

### Treatment and outlet sizing

Phase 24 adds [Treatment.h](include/orion/Treatment.h). Use `screenFacilities` with a survey reference or a versioned inference rule per site. A surveyed boundary provides no evidence about installed equipment. Use `sizeTreatment` with simultaneous accepted loads and a compatible catalogue. For example, 4,464 L over 20 available hours needs at least 223.2 L per available hour before reserve. Use `sizeBuffers` to check the order of arrivals, outages and withdrawals across multiple cycles. Express volumes in whole microlitres on a common time grid within each study.

Check `ProcessRating::status` before using the selected key. Only `Sized` selects equipment. `Idle` means no volume is due, `NoDuty` means there is no operating time and `Exhausted` means the catalogue lacks a suitable option. Inspect each buffer’s peak, first overflow and signed change per cycle. A positive change can signal a growing backlog even when the first cycle fits.

A study rating applies to one study slot. Convert it to microlitres per operating tick before configuring a live stage. For example, 223.344 L per hour corresponds to 1,034 µL per tick at 60 Hz. Provide storage for secondary output in the live plan when the recipe diverts any volume.

For dispatch, construct a `TreatmentSession` from typed stores, stages and optional receiver windows. Submit consecutive ticks from one with a receipt for each feed, even when zero. Use `terminalReceipts` for a [collection slot](include/orion/Collection.h) with one or more contributing paths per reported terminal. Keep the input for retry if a step fails. See the [accounting rules](ARCHITECTURE.md#treatment-and-outlet-sizing) and [examples](tests/TreatmentTests.cpp). Projects still own scheduling across sessions.

For regional pumping use [TransferSession](include/orion/Transfer.h). Call `bound` before local collection, then `step` with the confirmed slot, station controls and receipt-free treatment input. An empty plan connects collection directly to treatment. For a pumped route, specify well and main evidence, positive storage and delay, station power, link limits and admission limits. Declare external wells in the plan. In each tick omit unknown contributions and submit an explicit zero for a known zero. Record documentary support for an asset’s role separately from the rule used to simulate it. A station name alone establishes no surveyed position.

Read local admissions from `foul.collection.received` on the continuous frame. Read pumped grants from `stations.received`, pipeline inventory from `stock`, earliest delivery ticks from `transit` and actual plant intake from `treatment.receipts`. For example, an arrival at an empty well on tick 1 can pump on tick 2. With a one-tick delay and enough downstream space, the plant receives it on tick 3 and can process it on tick 4. See [regional accounting](ARCHITECTURE.md#regional-wastewater-transfers).

### Continuous publication

Phase 25 adds [Continuity.h](include/orion/Continuity.h). A project supplies a complete local manifest, exact payloads, an independently approved manifest digest and a deterministic reader for its formats. Use `ContinuousStore::install` only after the user selects this candidate. Keep the private manifest local. Use `shareRebuild` to obtain eligible bytes and separately cleared retrieval text, then include the required licences and credits when packaging. Orion does no downloading.

Start each Play context with `store.start()`. Prepare one `ContinuousInput` per logical 1/60 s interval starting with tick one. Set matching weather and treatment ticks and leave treatment receipts empty. Give collection explicit link and intake limits even when closed. Pin a `transfer` payload for regional operation. Omit `confirmations` to use the local collection receipts alone. If you supply a separate check, include every terminal ID and its admitted volume in microlitres, including zeros. The [joint transaction](ARCHITECTURE.md#continuous-publication) returns a retained frame. Correct rejected input and retry the same tick. Use `pause(true)` to hold state and `restart()` to resume from the original opening.

Use `play.step(input)` for synchronous studies. Interactive systems can call `play.submit(input)` once, then call `play.poll()` on later host ticks. Keep the last committed frame visible until the poll returns true. Advance project demand cursors only after publication. If the worker throws, the poll reports the error once and the same interval can be retried. One session accepts one outstanding interval. Water time can fall behind wall time.

For a single-tick [manual host step](include/orion/Simulation.h) with `Step::manual` set, use `play.poll(true)` to finish a pending interval or `play.step(input)` if idle. Keep the water session unpaused for that call. A paused water session rejects submissions and retains pending work on either poll. Restart and destruction wait for outstanding work and discard the result.

For 1 Hz publication, call `play.submitSecond(prepare, workers)` once per second of simulation. The owner supplies the pacing. Call `play.poll()` when publication is due. If work is still pending, poll again on later host ticks before submitting more work. For a manual water second, submit only if idle and use `play.poll(true)` to complete the pending second. The factory runs asynchronously and must return exactly 60 successive `ContinuousInput` records. Capture its inputs by value or retain them until completion. Choose one to eight workers. A failed batch leaves the previous frame intact. Retry all 60 inputs from the same committed state. The last successful frame remains visible until publication. A closing frame with `span == 60` reports the final internal tick and its grants. Use ordinary steps for individual audit records. [Execution details](ARCHITECTURE.md#one-second-water-publication) describe parallelism and fallback.

Call `store.inspect(key, play, play.current())` to see evidence and a separately scoped stock reading. Refresh this view after each tick, replacement or session change. A retained view describes the frame at selection time. Pass an empty frame for evidence alone. Its source pins include private acquisition metadata. Keep inspection results local. See the [synthetic project](tests/ContinuityTests.cpp) for the input register, controls and rollback tests.

### Regional commissioning

[Phase 26](ARCHITECTURE.md#regional-commissioning) adds [Commissioning.h](include/orion/Commissioning.h). Use `replayIncident` with an approved opening and explicit control sites. For a regional outage, select `IncidentKind::Station` and the powered well ID. Recovery also checks well inventory, pending batches and treatment stocks against the reference. Use `calibrate` with disjoint fitting and validation observations. Keep assumptions, model predictions and survey observations separate.

Run `auditContinuous` for two full simulated days at 60 Hz. Short checks can expose failures but cannot qualify the horizon. From a single-threaded process, use `measureContinuous` at least twice each for the candidate and independent stress workload, then `qualifyWorkloads`. Supply pinned incident, district, endurance and workload reports to `commission`. A passing review leaves installation to the project. The bundled synthetic tests do not commission a town.

## Optional offline geography tools

[Building façades](tools/orion_buildings.py) match labelled points and outlines to fitted footprints. Supply class names, bay widths in metres, directed walls and ground access lines. The planner returns bay counts, candidate door positions and unresolved matches for review. Projects choose their own materials and details. Use `facade_names` to select a source name for a classified footprint. [MeshBuilder](include/orion/MeshBuilder.h) offers `lettering` to centre and fit vector text on an upright panel.

For a measured or artist-authored wall, construct [Elevation](include/orion/MeshBuilder.h) with the ground-level origin and a horizontal reading direction. Use `grid` for framed lights, `panel` for raised trim, `bow` for a curved wall with optional lettering and `cover` for a pitched slab. Compose these in metres and call `release()` to obtain the mesh. The project owns placement, reference data, clearance and collisions.

For buildings with several tenants, `tenant_frontages` fits disjoint spans to approach-facing walls. [StorefrontStyle](include/orion/MeshBuilder.h) controls the display, sill, glazing, colours and awning. Call `storefront` with an entrance position, reading direction, span and name. Set `StorefrontStyle::display` to a `StorefrontDisplay` value such as `salon`, `pharmacy`, `parcels`, `garments` or `flowers` to fit merchandise or fittings to each pane. Use its sign-only option to retain existing doors and windows.

[Priority junctions](tools/orion_junctions.py) resolve incoming minor arms at T-junctions and crossroads. Supply route ranks, permitted travel, protected nodes, driving side and paint dimensions. Unclear priority and missing space appear in the geometry report.

[Procedural facilities](docs/Environment.md) fit playgrounds, skate bowls, sports pitches and mapped amenities to surveyed ground. The importer records placement evidence, repairs and review items.

[Roundabout controls](tools/orion_roundabouts.py) use road connectivity, travel directions and project-supplied dimensions to fit entry markings and island signs. The import audit checks the resulting geometry.

For shared roads, pass both directed centreline edges to [lane_features](tools/orion_roads.py). Carry the upper bits of each returned mask into [LaneNode::shared](include/orion/Vehicle.h) with `flags >> 3`. Call `SharedTraffic::admit` once per tick after drivers have checked signals and hazards. Use `LaneNetwork::sharedRoutes` for repeatable traffic near an observer. The [stop placement helper](tools/orion_roadside.py) traces a signal approach to its first separated lane.

[Traffic calming](tools/orion_calming.py) fits mapped single-lane narrowings, resolves directional priority and checks inferred pedestrian openings. Supply local road policy, controls and walking evidence from the host project.

Projects can import [orion_geography](tools/orion_geography.py) from the tools directory to assemble one-metre elevation rasters and grade road corridors. See [the input conventions](ARCHITECTURE.md#offline-terrain-preparation) and [synthetic examples](tests/test_terrain.py). [Building, roof and vegetation tools](ARCHITECTURE.md#offline-feature-preparation) share those coordinate conventions. [Feature fixtures](tests/test_features.py) show how to supply outlines, roof hints and vegetation masks. The editor and player have no geographic package dependencies. [Geometry validation](ARCHITECTURE.md#geometry-validation) records repairs, survey confirmations and unresolved issues in JSON. The companion CSV lists just the outstanding issues. The TerrainImport, FeatureImport and Geometry-prefixed integration tests skip when their optional dependencies are absent. To run them after a dev build using the same Python interpreter as CMake, run

```sh
python3 -m pip install --target build/geo numpy rasterio "shapely>=2.1"
PYTHONPATH="$PWD/build/geo" ctest --preset headless -R '^(TerrainImport|FeatureImport|Geometry[A-Za-z]+)[.]'
```

## Dependencies

Top-level builds use the sibling Vanguard checkout. Embedded library builds skip these gates.

- **Tools** — C++23 compiler, CMake 3.25+, Ninja, Python 3.11+ and Doxygen. The release preset uses `/usr/bin/g++`.
- **Development libraries** — OpenGL 3.3+, SDL2, yaml-cpp, OpenSSL Crypto, zlib and GoogleTest. To skip GoogleTest, add `-DBUILD_TESTING=OFF` to the configure command.

The first configure downloads and verifies pinned versions of GLM, Dear ImGui, ImGuizmo and nlohmann/json.

Vanguard checks one [model property](model/Orion.sysml) for each of the 161 active requirements. R02 also has transition checks for edit history. See the [verification boundary](verification/TCB.md) for assumptions and limits. See [formal verification](CONTRIBUTING.md#formal-verification) for the pinned tools required by the `sysml_verify` test and `verify_all` target.

## Quick start

Run these commands from the repository root.

```sh
cmake --preset release
cmake --build --preset release --target editor player
./build/release/editor
```

1. Click **Create → Cube** and press **F** to frame it.
2. Choose **Add component → Spin**. Press **F5** to play and **F5** again to return to editing.
3. Press **Ctrl+S**, save as `Test.world` and open it in the player.

```sh
./build/release/player Test.world
```

[Controls](docs/Editor.md) · [C++ extensions](docs/Extensions.md) · [Architecture](ARCHITECTURE.md) · [Contributing and tests](CONTRIBUTING.md) · [MIT license](LICENSE)

## Why Orion?

Orion takes its name from [HMS *Orion*](https://www.rmg.co.uk/collections/objects/rmgc-object-12836), the Royal Navy battleship launched in 1910. Look up at Orion’s Belt and you see three stars as part of a human figure. That act of perception inspired the name. Orion gives shape to data as a virtual world people can see, hear, move through and change.
