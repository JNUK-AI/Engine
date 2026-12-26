# Verification boundary

## Proof controls

The SMT driver checks soundness, a concrete witness, a discriminating mutation and mutation feasibility.
A relaxed guard tests the boundary of an assumption. It does not prove behaviour outside the original domain.
For an unconditional identity, include a valid limiting case or use a faulty calculation that agrees on some inputs.
Reject unknown results, orphan proofs and vacuous controls.

TLC must visit at least two distinct states. History exhaustion assumes that only undo and stuttering remain, with weak fairness for undo. It does not assume that users always undo.

## What the matrix establishes

Each requirement has one machine-checked property in its SysML `proofScope`. The [Z3 modules](smt/) encode those properties manually. A verified row applies to that scope. The solver checks the model under the listed `domain` assumptions. It does not derive the equations from the implementation or verify every clause of the natural-language requirement.

Unless explicit, integers have no overflow and real arithmetic has no floating-point error. Check the source and the runtime suite when modifying a rule or its assumptions.

`R01` assumes decreasing ranks on existing parent paths. `R04` treats time as exact real seconds. Callback tests check the manual flag separately. `R08` covers distinct depths and abstract visibility. `R10` assumes two real inputs in the signed unit interval and checks saturation of their sum.

[Device tests](../tests/GraphicsTests.cpp) check byte alignment, block boundaries and recovery after an incomplete sample. `R19` models documentation sets with 32 bits. `R40` checks continuity at eight symbolic sample stations. `R65` assumes a valid interior span sample. Other geometry proofs use local intervals, sections or samples.

They do not certify a complete survey. Runtime tests check actual parsing, mesh construction, callbacks, host behaviour and rendering.

## Additional transition checks

`R02` checks depth limits and redo invalidation after a changed commit.
ESBMC calls the production eviction predicate. Z3 and TLC check abstract history counters.
The negative run must violate `VANGUARD_VACUITY_PROBE` when a commit reaches depth 64. A failure elsewhere cannot satisfy this check.
Gesture grouping, snapshot contents, saved state and container operations depend on runtime tests.

## File audit

The file audit covers engine, hosts, extensions, examples and tools.
Tests and the separate Courageous demonstration remain outside engine implementation scope.

- TCB_FILE: `tools/SdlControl.cpp` is an independent SDL driver diagnostic.

## Utility simulation and inspection

Vanguard compares the nine `UtilityBlockCodes` ordinals in the model with `UtilityBlock` in [Hydraulics.h](../include/orion/Hydraulics.h). This checks the numeric mapping. Behavioural tests check which condition is reported during a step.

`R68` and `R69` model explicit identities and unresolved ports. `R70` checks the sign of endpoint rise. `R71` checks cancellation of a single internal transfer with external input, delivery, leakage and discharge using bounded integer volumes. Runtime tests cover integer limits, staged rejection, topology and geometric measurement. `R87` checks restoration of initial stock. Tests use two `R04` sessions with equal inputs, without a graphical host or real utility data.

`R72`–`R77` use exact scalar heads, rates and per-step volumes. `R72` checks threshold equality, and `R73` doubles positive resistance at fixed head and effective rating. `R74` checks the nonpositive gradient gate, `R75` a single fill, `R76` pump bounds and `R77` invalid openings. These checks assume valid input profiles. The runtime tests cover signed transfers, grant ordering, finite precision and session isolation. They do not establish a steady-state solution or physical accuracy.

`R78` assumes remaining feed, product space and an integral per-step limit. `R79` checks one source, conversion and receiving class. `R80` checks two ordered inlets sharing one half-metre square and a common receiving budget with exact depth and integral grants. The runtime guard limits snapshot rounding to half a microlitre per changed cell. `R81` checks a full-receiver predicate and two sequential outlet capacities.

Tests cover the actual scheduling order, reverse transfers, snapshot isolation and moving grid. The proofs do not establish aggregate floating-point accuracy over time, source data quality, chemistry or the suitability of any project profile.

`R82` checks one capped debit and repair with no subsequent input using unbounded integers. `R83` checks a single rated device with manual and current supply permissions after missed ticks. `R84` checks a direct route and a two-edge bypass with one source. These proofs assume the supplied control values. Runtime tests cover cumulative counter overflow, rollback, shared port budgets, power restoration and directed traversal. The proofs do not establish arbitrary graph traversal or electrical network behaviour.

`R85` compares two exact centreline elevations at a common surface. It assumes positive depths and leaves floating-point projection, picking, collision independence and renderer state to the graphics tests. `R86` checks that a read without a commit preserves the step counter. It assumes an integer step and does not prove C++ ownership, units or the classification of constraints. Runtime tests exercise retained snapshots, invalid reads, rejected controls, pressure, discharge, loss and Play restart.

## Utility generation

`R88` assumes evidence flags, `R89` a two-level ancestor and `R90` positive unit scaling. `R91` checks exact inclusive bounds. `R92` checks a reserved key and `R93` a deterministic tie. `R94` assumes an independently evaluated digest mismatch. `R95` checks a missing endpoint and `R96` a failed publication.

[Generation tests](../tests/GenerationTests.cpp) exercise the actual traversal, files and graph. The proofs do not establish source accuracy, licensing, numerical calibration, library digest correctness or crash durability.

## Demand and routing

`R97` assumes repeated identical demand. `R98` bounds a connected and a disconnected amount. `R99` uses two equal weights with odd demand. `R100` assumes a paused nonzero slot and carry. `R101` checks different levels and `R102` a forbidden footprint alone.

`R103` compares two costs with one exclusion. `R104` compares two integer key ranks at equal cost. `R105` assumes a reachable fallback and `R106` a nonempty served subset. These symbolic cases do not prove general shortest paths, arbitrary cycle lengths, numerical accuracy or geographic validity. [Routing tests](../tests/RoutingTests.cpp) exercise the C++ arithmetic, graph search and greedy capacity decisions.

## Supply design

`R107` assumes an unauthorised positive offer and `R108` a binding space limit. `R109` compares two prescribed route losses and `R110` checks the upper endpoint. `R111` uses a single deficit and reserve. `R112` checks endpoint deficits separated by sufficient refill. `R113` compares two positive areas at fixed flow and `R114` assumes a fixed measurement.

`R115` uses exact gain and `R116` excludes disabled reverse traversal. `R117` assumes an active backup and `R118` an already isolated consumer. These local checks leave full graph reachability, numerical representation, overflow, cyclic sizing and command rollback to [behavioural tests](../tests/SupplyTests.cpp). They establish neither source authority nor the accuracy of real hydraulic predictions.

## Sewer design

`R119` assumes a constant positive diameter and crown cover. `R120` uses one positive run and grade. `R121` compares two distinct tributaries and `R122` two binding capacities. `R123` assumes a running pump inside the hysteresis band. `R124` checks a power interruption with available stock.

`R125` uses positive static lift below gain and `R126` a receiving space limit. `R127` assumes different classes without a converter. `R128` treats an ideal plan crossing with a prescribed vertical gap. These local properties leave rounding, traversal, arbitrary geometry, session rollback and device interaction to the [sewer tests](../tests/SewerTests.cpp). They cannot establish actual pipe locations, suitability of project criteria or full hydraulic performance.

## Surface drainage

`R129` assumes a blocked exit. `R130` orders two reachable terminals with ordered IDs. `R131` checks a unit pulse and `R132` checks two positive fixed-point contributions. `R133` bounds two grants and `R134` uses a shared stock after the first debit. `R135` equates a store debit with a surface credit.

`R136` bounds capture by opening stock before a positive return. `R137` updates a different array index and `R138` balances one export. These ideal integer, array and real properties do not prove graph search, finite arithmetic, device sequencing, survey interpretation or flood prediction. [Drainage tests](../tests/DrainageTests.cpp) exercise the implementation and rollback paths.

## Continuous water operation

`R139`–`R140` assume empty or full buffers. `R141`–`R142` bound a shared release and count one diversion. `R143`–`R144` model a repeating slot and a failed device. `R145`–`R146` partition one delivery and reject a full receiver. `R147`–`R148` check transfer cancellation and one signed limit.

`R149`–`R150` model a paused step and rollback. These local properties do not prove session composition, runtime cost, project policy or physical accuracy. [Operation tests](../tests/OperationTests.cpp) exercise the integrated dispatcher.

## Water validation and inspection

`R151`–`R152` assume ideal parallel paths and one signed storage change. `R153`–`R154` check a breached tolerance, repeated residuals and rollback of one failed trial. `R153` represents the complete effective head vector by one symbolic key and assumes fixed controls, opening stock and deterministic dispatch. It makes no claim about convergence. `R155`–`R156` check one positive shortfall and an absent limit.

`R157`–`R158` check a memory breach and the nearest-rank percentile bound. `R159`–`R160` check independent visibility and distinct picks. `R161`–`R162` assume a known parent identity and distinct session keys. These local obligations do not prove convergence, graph connectivity, source truth, benchmark repeatability or display correctness. [Validation tests](../tests/ValidationTests.cpp) exercise the implementation.

`R163`–`R170` assume the parent, permission, reservation, publication, field identity, lineage, connection and fluid predicates supplied to their respective gates. `R171` checks a count partition and `R172` the signed upper boundary. [Assembly tests](../tests/AssemblyTests.cpp) exercise concrete payloads, graph construction and rollback. Project adapters are trusted to interpret pinned bytes faithfully, declare the interval and supply independent policies. These proofs establish neither adapter correctness nor hydraulic feasibility.

`R173`–`R174` assume boundary eligibility and an explicit conversion gate. `R175`–`R176` check one duplicate load and a two-slot peak bound. `R177`–`R178` cover opening space and a strict cycle deficit. `R179`–`R180` check the upper limit and equality at the lower bound. `R181`–`R182` cover a capped alternate feed and restoration of opening stock.

These local claims leave graph identity, input authority, pressure convergence and physical feasibility to separate checks. [Distribution tests](../tests/DistributionTests.cpp) exercise the implementation.

`R183`–`R184` check an acyclicity gate and a settlement limit. `R185`–`R186` cover incompatible fixed inverts and unresolved clearance. `R187`–`R188` check exact gain and a missing power signal. `R189`–`R190` check reservation and dispatch partitions. `R191`–`R192` check retention on rejection and a bounded overflow split.

The [collection tests](../tests/CollectionTests.cpp) exercise search, wall geometry, controls, shared capacity and rollback. The obligations assume exact integer arithmetic and supplied predicates. They establish neither corridor suitability nor hydraulic travel times, source accuracy or authority to discharge.

`R193`–`R194` check a two-layer area partition and a barrier predicate on a declared edge. They assume disjoint footprint pieces, valid levels and correct project masks. `R195`–`R196` check exclusive source selection and exact fixed-point splitting. `R197`–`R198` cover receiver eligibility and two grants sharing finite budgets. `R199`–`R200` check delayed return accounting and the full or inactive case.

`R201`–`R202` cancel a paired capture and the storage boundary between two intervals. These integer abstractions assume valid nonnegative quantities. The [storm tests](../tests/StormTests.cpp) exercise actual device order, class separation, remapping, checked arithmetic and transaction rollback. The proofs do not establish the accuracy of geographic clipping, observed depths, pipe capacity or inferred connections.

`R203`–`R204` check recipe permission and the intersection of three equipment interlocks. `R205`–`R206` bound a grant by opening space and prevent spending new product. `R207` partitions a scaled delivery into consumption and one return destination, with a remainder in ten-thousandths. `R208` covers expiry. `R209`–`R210` require permission and bound two competing outlet grants.

`R211` cancels one internal conversion and one accepted return with the queue in stock. `R212` holds carry and clock fixed on rejection. `R145` describes the connected case. `R147` covers one transfer. The integer models assume nonnegative valid stock and shares.

The [works tests](../tests/WorksTests.cpp) exercise class matching, real dispatch order, signed limits and rollback of weather, service and receiver state. These checks establish no site eligibility, treatment efficacy or legal discharge permission.

`R213`–`R214` assume independent hash and binding predicates. `R215`–`R216` model failed replacement and detachment with retained identities. `R217`–`R218` cover a paused clock and resetting stock, ticks and pending water. `R219` excludes original observations from simulated readings. `R220` guards a reading by run, session and tick.

`R221`–`R222` require ancestor eligibility and unchanged content. These abstractions assume complete parent declarations, accurate grants, trusted profile decoders, unique session keys and correct digest comparisons. The [publication tests](../tests/OperatingBundleTests.cpp) exercise actual byte boundaries, device references, reader lifetimes and graph traversal. They cannot certify a project's redistribution rights.

## Regional acceptance

`R223`–`R224` model conflict exclusion and committed horizon equality. `R225`–`R226` cover failure precedence and inclusive pressure boundaries. `R227` rejects cancellation of opposite class errors. `R228` requires continuous inventory across complete periods. `R229`–`R230` check distinct process identities and the integer nearest-rank rule.

`R231`–`R232` check candidate identity and mandatory completeness. The [promotion map](../ARCHITECTURE.md#verification-map) covers `U01`–`U73`.

These scoped obligations assume a complete service register, independent stock measurements, accurate trial metadata and trusted report pins. They cannot establish the accuracy of a source, reproducibility of project callbacks, process isolation or field performance. The [runtime tests](../tests/AcceptanceTests.cpp) exercise actual replay, child processes, stale evidence and exact integer reconciliation on synthetic inputs. Regional commissioning requires project measurements.

## Demand completion

`R233`–`R242` assume canonical identities, nonnegative integer volumes, correct source declarations and stated weight bounds. The Z3 checks cover omitted unknowns, excess totals, missing direct observation, missing ancestry and ordered bounds. They also check profile mismatch, odd remainders, zero weights, quotient-remainder reconstruction and paused carry. [Demand tests](../tests/DemandTests.cpp) exercise actual selection, conflicts, checked arithmetic, tie ordering and daily playback. Neither the symbolic examples nor synthetic tests establish survey accuracy, realistic demand estimates or project coverage.

## Potable network balancing

`R243`–`R252` assume explicit permissions, integer volumes and costs, positive loop costs, declared observation classes and supplied limits. The obligations check denial of an unauthorised grant, retained budget, cost comparisons, coincident loads, capacity, iteration and pressure bounds, depleted storage and closed reverse flow. Graph traversal, stock conservation across retries, hydraulic convergence and the completeness of a project’s candidate list require separate evidence. [Synthetic tests](../tests/PotableTests.cpp) exercise these interfaces without certifying a real supply.

## Foul network completion

`R253`–`R262` assume valid units, declared sanitary classes, stable identities, measured constraints and externally supplied permissions and intake limits. The scalar obligations cover partial grants, integer remainder, cover, wall gaps, lift gain, well thresholds, shared capacity, receipts, blocked flow and finite surface room. They do not prove the submitted route set complete, validate external acknowledgements or certify a real sewer. [Behavioural tests](../tests/FoulTests.cpp) exercise topology, the potable interface, replay and atomic retries. Callers must supply consecutive committed frames from one trusted supply session and coordinate external transactions.

## Surface integration

`R263`–`R272` assume registered integer coordinates, explicit classes, stable device IDs, trusted source revisions and supplied nonnegative depths. The scalar obligations check coverage gaps, overlap subtraction, retained or blocked flow, capture shares, combined permission, full store rejection, return ordering, recession and fractional carry. [Synthetic tests](../tests/SurfaceTests.cpp) separately exercise directed routing over flats, tile changes, shared reservations and closed exits. These proofs and tests do not establish real tile survey accuracy or project footprint approximations. They also omit physical flood travel times and town-scale performance.

## Treatment and outlet sizing

`R273`–`R282` cover scalar examples for minimum area, equal-cost ordering, duty rounding, insufficient ratings and inventory growth. They also check two-cycle accumulation, denied releases, shared quotas, conversion conservation and duplicate rejection. They assume validated identities, aligned intervals, nonnegative volumes and supplied policies. [Tests](../tests/TreatmentTests.cpp) exercise finite arithmetic, receipt reconciliation, stock limits, fractional carries and retry. Neither the proofs nor the tests establish real plant suitability, discharge authority, indefinite feasibility or atomic publication across sessions.

## Continuous publication

`R283`–`R292` cover scalar examples of revision disagreement, exclusive ownership, ancestor clearance, stale parent pins and rollback. They also check single intake posting, session separation, replacement failure and restart isolation. `R292` models a serialised poll or restart with one pending slot and distinct session keys. Worker readiness and success are inputs. The [integration tests](../tests/ContinuityTests.cpp) exercise actual sessions, byte validation, deferred publication and restart during pending work. The model assumes independent trusted pins, a deterministic project decoder for the declared revisions, complete dependency declarations, correct permissions and serialised access per writer.

The digest identifies the inputs and declared processing versions. These checks do not prove decoder correctness, legal rights, thread safety, hydraulic fidelity or regional performance.

## Regional commissioning

`R293`–`R302` check scalar intervention, recovery, split, ranking, horizon, conservation, identity, threshold, completeness and verdict properties. Each [obligation](smt/) uses counterexample, witness and mutant queries under its stated integer assumptions. [Synthetic tests](../tests/CommissioningTests.cpp) exercise actual sessions, short paired dispatch and isolated child trials. Trust the project decoder, observation identity and units, measured predictions, complete service inventory, independent report pins, benchmark callbacks and host counters. A pinned report establishes byte identity only. These checks establish neither regional endurance nor hydraulic calibration, real-world accuracy, machine capacity or redistribution rights.

## Regional wastewater transfer

`R303`–`R314` check bounded scalar examples for inlet exclusivity, documentary separation, opening dispatch, priority, deadlines, space, imports, settlement, pin count, rollback, conservation and outage retention. They assume typed integer volumes, a common tick and validated references. Graph traversal, real equipment behaviour, evidence quality, complete transaction safety and replay remain outside the symbolic proofs. The [transfer tests](../tests/TransferTests.cpp) exercise those code paths, including the `R299` workload count for wells, main inventories, arcs and deliveries. They use fictional inputs. They provide no evidence of real station locations, pumping rates, travel times or regional endurance.

`R315`–`R318` model exact integer timing, independent component sums, rollback after partial progress and a dry store with no outgoing flow. The [runtime tests](../tests/ContinuityTests.cpp) exercise actual dispatch and worker failures. The obligations assume correct service bindings and serialised owner calls. They cannot establish scheduling latency, race freedom or equivalence for all hydraulic graphs.

## Physical quantities and session profiles

- **`R319`** Each signed exponent survives a seven-axis projection and replacement of its own coordinate.
- **`R320`** An accepted sum has the same exponent on every input axis.
- **`R321`** Division by the second factor recovers the first exponent after multiplication.
- **`R322`** The difference of two Celsius points equals their difference in kelvins.
- **`R323`** Only the measured entry has positive uncertainty in the eight-entry catalogue.
- **`R324`** A fresh session keeps the selected value when the next selection changes.
- **`R325`** Downward Earth acceleration reduces vertical speed by 981 centimetres per second in one second.
- **`R326`** An invalid humidity or unit leaves the selected profile identifier unchanged.
- **`R327`** Every interior event lies strictly between consecutive tick boundaries.
- **`R328`** A missing selection returns the Earth identity independent of the previous session.

The arithmetic proofs use integers and rational numbers. Products use an arbitrary coordinate.
The catalogue proof assumes the order of the eight entries. Runtime tests check numerical values and the sources.

The session model assumes a fair stop for active sessions. It distinguishes Earth and one custom selection.
The bounded harness checks duplicate field detection for four fields and every valid mask.
These checks do not prove floating point precision, compiler behaviour or the accuracy of a local climate.
