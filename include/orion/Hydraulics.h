#pragma once
#include <optional>
#include <orion/Drainage.h>
#include <orion/Sewer.h>
#include <orion/Utility.h>
#include <set>

namespace orion {
struct OperationPlan;
struct OperationReport;
/// @brief Distinguish origins of external supply.
/// @details Neither origin implies permission or treatment.
enum class SupplyKind {
    Import, ///< External connection.
    Abstraction, ///< Withdrawal from an environmental source.
};

/// @brief Offer one authorised class of water for a single tick.
/// @details No permission is implied by a port, origin, previous grant or source flag.
struct SupplyOffer {
    SupplyKind kind = SupplyKind::Import; ///< Origin of the offer.
    std::string fluid; ///< Required receiving class.
    Microlitres offered = 0; ///< Offered volume this tick.
    Microlitres limit   = 0; ///< Per-step project ceiling.
    bool authorised     = false; ///< Explicit project permission.
    bool available      = true; ///< Current feed state.
};

/// @brief Declare admissible source routes for a consumer.
/// @details Heads and elevation use the same vertical datum. Omitted routes cannot supply this site.
struct PressureSite {
    std::optional<double> elevation; ///< Terrain metres, absent when unknown.
    double minimum; ///< Inclusive lower pressure head in metres.
    double maximum; ///< Inclusive upper pressure head in metres.
    std::map<Id, double> losses; ///< Nonnegative design loss in metres per source ID.
};

/// @brief Classify one design pressure.
/// @details Missing terrain takes precedence over network isolation.
enum class PressureBand {
    UnknownElevation, ///< No pressure can be calculated.
    Isolated, ///< No eligible route.
    Low, ///< Below minimum.
    Within, ///< Inside inclusive limits.
    High, ///< Above maximum.
};

/// @brief Report the best reachable supply for a consumer.
/// @details Missing routes or terrain leave source, residual and loss absent.
struct DistrictReading {
    PressureBand band              = PressureBand::Isolated; ///< Compliance status.
    double minimum                 = 0; ///< Required head in metres.
    double maximum                 = 0; ///< Maximum head in metres.
    std::optional<Id> source       = { }; ///< Selected eligible source.
    std::optional<double> residual = { }; ///< Pressure head in metres.
    std::optional<double> loss     = { }; ///< Selected route loss in metres.
};

/// @brief Compare single-link outages with current reachability.
/// @details All sets contain marked consumer node IDs, independent of demand or stock.
struct IsolationReport {
    std::set<Id> initial; ///< Consumers isolated before any outage.
    std::map<Id, std::set<Id>> affected; ///< Additional losses by independent pipe closure.
};

/// @brief Define a prescribed head or a constant-area tank.
/// @details For a tank the base head is the empty surface elevation. Pressure uses the port elevation.
struct HeadProfile {
    double base; ///< Prescribed hydraulic head in metres.
    double minimum             = 0; ///< Minimum pressure head in metres for external delivery.
    std::optional<double> area = { }; ///< Positive water surface area in square metres, if modelled.
    std::optional<bool> source = { }; ///< Present for service sources, true when eligible.
    bool consumer              = false; ///< Require source connectivity for delivery.
};

/// @brief Set a pump's two independent operating permissions.
/// @details Both must hold for the device to pass water.
struct PumpState {
    bool enabled   = true; ///< Requested operation.
    bool available = true; ///< External availability.
};

/// @brief Specify persistent pipe damage.
/// @details Leakage draws from the declared from-port even when through-flow stops.
struct PipeCondition {
    double leakRate = 0; ///< Nonnegative loss in litres per second.
    bool failed     = false; ///< Block both directions until repaired.
};

/// @brief Configure a linear head-loss law, valve and optional inline pump.
/// @details Directed pipes without pumps are gravity links. Reversible pipes are passive.
struct PipeProfile {
    double resistance; ///< Positive head loss in metres per litre per second.
    double rated; ///< Maximum litres per second when fully open.
    double opening                   = 1; ///< Fraction of rated flow available in [0,1].
    std::optional<double> gain       = { }; ///< Nonnegative pump head in metres, only on directed links.
    PumpState pump                   = { }; ///< Initial permissions when a pump is installed.
    PipeCondition condition          = { }; ///< Initial damage.
    std::optional<Id> power          = { }; ///< Required signal for through-flow, if any.
    std::optional<RisingMain> rising = { }; ///< Optional wet-well control for a directed wastewater pump.
};

/// @brief Convert stock between two distinct ports.
/// @details Only the processed volume takes the destination class.
struct TreatmentStage {
    Id from; ///< Source node.
    Id to; ///< Destination node.
    std::string feed; ///< Expected input class.
    std::string product; ///< Output class accepted by the destination.
    double rated; ///< Processing limit in litres per second.
    bool enabled            = true; ///< Initial operating state.
    std::optional<Id> power = { }; ///< Required signal for operation, if any.
};

/// @brief Connect a moving rain grid to one receiving port.
/// @details The site remains fixed in world space when the catchment moves.
struct SurfaceInlet {
    glm::dvec2 site; ///< World XZ in metres.
    Id to; ///< Receiving node.
    std::string fluid; ///< Project runoff class.
    double rated; ///< Capture limit in litres per second.
    bool enabled            = true; ///< Initial operating state.
    std::optional<Id> power = { }; ///< Required signal for operation, if any.
    std::optional<Id> cell  = { }; ///< Use this stable flood cell instead of R08 when set.
};

/// @brief Declare a permitted return path for surcharged water.
/// @details Project logic requests a volume only when the store is eligible.
struct SurfaceReturn {
    Id from; ///< Source node.
    Id cell; ///< Receiving stable cell.
    std::string fluid; ///< Required source class retained on the surface.
};

/// @brief Bind a release route to one node and class.
/// @details Overflow routes share excess offers. Ordinary outlets need an explicit release request.
struct DischargeOutlet {
    Id node; ///< Store or full receiving port.
    std::string fluid; ///< Permitted discharge class.
    double rated; ///< Outlet capacity in litres per second.
    bool overflow           = false; ///< Divert unaccepted inflow instead of drawing stock.
    bool enabled            = true; ///< Initial operating state.
    std::optional<Id> power = { }; ///< Required signal for operation, if any.
};

/// @brief Supply optional project devices keyed by stable IDs.
/// @details Each device kind has its own identifier space and ascending allocation order.
struct WaterProcesses {
    std::map<Id, TreatmentStage> stages; ///< Explicit conversions.
    std::map<Id, SurfaceInlet> inlets; ///< Runoff connections.
    std::map<Id, DischargeOutlet> outlets; ///< Discharge permissions.
    std::map<Id, SurfaceReturn> returns; ///< Permitted surcharge devices.
};

/// @brief Supply one fixed step of hydraulic controls.
/// @details Head and device changes persist after a successful step. Volumes apply only to this tick.
struct HydraulicCommands {
    std::map<Id, double> heads; ///< New base heads by node in metres.
    std::map<Id, double> openings; ///< Valve fractions by link.
    std::map<Id, PumpState> pumps; ///< Pump permissions by link.
    std::map<Id, Microlitres> input; ///< Offered external inflow by node.
    std::map<Id, Microlitres> demand; ///< External withdrawal requests by node.
    std::map<Id, std::string> inputClasses; ///< Class of each explicitly typed external offer.
    std::map<Id, bool> stages; ///< Persistent stage enable changes.
    std::map<Id, bool> inlets; ///< Persistent inlet enable changes.
    std::map<Id, bool> outlets; ///< Persistent outlet enable changes.
    std::map<Id, Microlitres> releases; ///< Ordinary outlet requests this step.
    std::map<Id, PipeCondition> conditions; ///< Replace persistent damage by link.
    std::map<Id, bool> power; ///< Current supply signals. Missing signals are off.
    std::map<Id, bool> sources; ///< Persistent eligibility changes for declared sources.
    std::map<Id, SupplyOffer> boundaries; ///< Optional bounded offers, mutually exclusive with input at the same node.
    std::map<Id, Microlitres> returns; ///< Eligible surcharge requests by device this tick.
};

/// @brief Identify the first limiting condition during dispatch.
/// @details Space limits refer to the receiving port, stock limits to the sending port.
enum class UtilityBlock {
    None, ///< No limiting condition.
    Failed, ///< Broken link.
    Closed, ///< Shut valve.
    Disabled, ///< Device disabled or pump unavailable.
    Power, ///< Required supply missing or off.
    Isolated, ///< No eligible source route.
    Pressure, ///< Insufficient pressure or driving head.
    Stock, ///< Insufficient unreserved stock.
    Capacity, ///< Rating, step resolution or receiving space limit.
};

/// @brief Compare requested and granted step volumes.
/// @details Negative values denote reverse pipe flow. External volumes are nonnegative.
struct VolumeGrant {
    Microlitres requested; ///< Command or rated step volume before stock and space limits.
    Microlitres accepted; ///< Volume committed to the network.
    Microlitres diverted = 0; ///< Signed excess sent directly to eligible outlets.
    UtilityBlock block   = UtilityBlock::None; ///< Delivery or pipe acceptance limit.

    /// @brief Measure the signed shortfall.
    /// @details Rejected volume remains at the sender.
    /// @return Unaccepted microlitres in the same direction as the request.
    Microlitres rejected() const
    {
        return requested - accepted - diverted;
    }
};

/// @brief Report one outlet's total release for one tick.
/// @details Includes one fluid class and counts each grant once.
struct OutletRelease {
    std::string fluid; ///< Original discharge class.
    Microlitres volume    = 0; ///< Volume released outside the network.
    Microlitres requested = 0; ///< Ordinary release request.
    UtilityBlock block    = UtilityBlock::None; ///< Outlet permission or ordinary grant limit.
};

/// @brief Report the last committed hydraulic step.
/// @details Includes every pipe and only explicitly requested external exchanges.
struct HydraulicResult {
    std::map<Id, double> rates; ///< Signed pipe requests in litres per second before storage constraints.
    std::map<Id, VolumeGrant> flow; ///< Signed transfer grants by link.
    std::map<Id, VolumeGrant> input; ///< External admission by node.
    std::map<Id, VolumeGrant> delivery; ///< Service grants by node.
    std::map<Id, VolumeGrant> treatment; ///< Rated and processed volume by stage.
    std::map<Id, VolumeGrant> capture; ///< Available runoff up to rating and actual capture by inlet.
    std::map<Id, OutletRelease> discharge; ///< Actual volume and class by outlet.
    std::map<Id, VolumeGrant> loss; ///< Requested and actual leakage by link.
    std::map<Id, Microlitres> totalLoss; ///< Cumulative leakage by link since initialisation.
    std::map<Id, bool> connected; ///< Eligible path to each marked consumer before demand.
    std::map<Id, SupplyKind> origins; ///< Bounded input origins. Grants appear exactly once in input.
    std::map<Id, bool> liftRunning; ///< Committed level commands by rising main, before equipment gates.
    std::map<Id, VolumeGrant> returns; ///< Surcharge to surface by device, separate from outlet releases.
};

/// @brief Inspect one service port after a successful step.
/// @details Demand and delivery exclude leakage and treatment transfers.
struct NodeReading {
    std::string fluid; ///< Stored class.
    double pressure; ///< Closing pressure head in metres.
    double requested; ///< External demand in litres.
    double delivered; ///< Actual withdrawal in litres.
    UtilityBlock block; ///< Demand limit.
    std::optional<bool> connected; ///< Route status for marked consumers.
};

/// @brief Inspect one link at its authored orientation.
/// @details Reverse flow is negative. Leakage always uses the declared from-port.
struct LinkReading {
    std::string fluid; ///< Conveyed class.
    double requested; ///< Signed request in litres.
    double delivered; ///< Signed receipt in litres.
    double diverted; ///< Signed volume diverted to overflow in litres.
    double lost; ///< Actual step loss in litres.
    double totalLost; ///< Cumulative loss in litres.
    UtilityBlock block; ///< Through-flow limit before diversion.
};

/// @brief Inspect one permitted release point.
/// @details Overflow has no ordinary request and reports only actual discharge.
struct OutletReading {
    std::string fluid; ///< Discharged class.
    double requested; ///< Ordinary request in litres.
    double discharged; ///< Total actual release in litres.
    UtilityBlock block; ///< Device or ordinary release limit.
};

/// @brief Record one completed hydraulic step.
/// @details Each identifier space is independent. Use at() to reject missing IDs.
struct HydraulicDiagnostics {
    std::uint64_t step; ///< One-based successful step count.
    std::map<Id, NodeReading> nodes; ///< Service by node.
    std::map<Id, LinkReading> links; ///< Flow and leakage by link.
    std::map<Id, OutletReading> outlets; ///< Discharge by outlet.
};

/// @brief Keep an immutable report beyond the lifetime of a Play session.
/// @details Snapshots own their data independently of later changes.
using HydraulicSnapshot = std::shared_ptr<const HydraulicDiagnostics>;

/// @brief Evolve a utility graph from opening heads and bounded volumes.
/// @details The model uses prescribed boundary heads or tank levels. It does not solve junction pressures.
class HydraulicNetwork {
public:
    /// @brief Validate the graph and its hydraulic profiles.
    /// @details Throw std::invalid_argument on invalid settings or profile coverage.
    /// @param graph Authored graph copied into session state.
    /// @param heads One profile per node ID.
    /// @param pipes One profile per link ID.
    /// @param processes Optional treatment, runoff and discharge devices.
    HydraulicNetwork(const UtilityGraph& graph, std::map<Id, HeadProfile> heads, std::map<Id, PipeProfile> pipes,
        WaterProcesses processes = { });

    /// @brief Read a store's single fluid class.
    /// @details Unknown nodes throw std::out_of_range.
    /// @param id Node identity.
    /// @return Reference owned by the network.
    const std::string& fluidClass(Id id) const
    {
        return m_network.node(id).fluidClass();
    }

    /// @brief Rank declared supply routes against current hydraulic connectivity.
    /// @details Does not dispatch. Invalid roles, limits or losses throw invalid_argument,
    /// missing IDs throw out_of_range and unrepresentable pressures throw overflow_error.
    /// @param sites Marked consumer IDs with their limits and losses.
    /// @param power Current power signals. Missing required signals are off.
    /// @return Selected source and pressure classification per requested site.
    std::map<Id, DistrictReading> districts(
        const std::map<Id, PressureSite>& sites, const std::map<Id, bool>& power = { }) const;

    /// @brief Evaluate single closures against the current controls.
    /// @details Unknown link IDs throw out_of_range. The session remains unchanged.
    /// @param closures Pipe IDs to remove independently.
    /// @param power Current power signals. Missing required signals are off.
    /// @return Baseline isolation and newly affected consumer IDs per pipe.
    IsolationReport isolation(const std::set<Id>& closures, const std::map<Id, bool>& power = { }) const;

    /// @brief Read pressure head relative to the node elevation.
    /// @details Uses the current tank volume. Unknown nodes throw std::out_of_range.
    /// @param id Node identity.
    /// @return Pressure head in metres.
    double pressure(Id id) const;

    /// @brief Read current stored volume.
    /// @details Unknown IDs throw std::out_of_range.
    /// @param id Node identity.
    /// @return Committed microlitres.
    Microlitres stock(Id id) const
    {
        return m_network.stock(id);
    }

    /// @brief Inspect the most recent completed step.
    /// @details Throws logic_error before the first successful step. No dispatch occurs.
    /// @return Detached immutable readings keyed by stable ID.
    HydraulicSnapshot snapshot() const;

    /// @brief Read the latest flow and delivery report.
    /// @details Empty until the first successful step.
    /// @return Borrowed report updated on successful steps.
    const HydraulicResult& last() const
    {
        return m_last;
    }

    /// @brief Plan and commit one 60 Hz step.
    /// @details Reserve leaks, then external requests, then pipes in ID order. Reject invalid
    /// settings with std::invalid_argument, missing IDs with std::out_of_range and arithmetic
    /// overflow with std::overflow_error. Failed steps preserve all state.
    /// @param commands Optional changes and this step's volumes.
    /// @return Borrowed report updated on successful steps.
    const HydraulicResult& step(const HydraulicCommands& commands = { });

    /// @brief Advance with a published `R08` surface snapshot.
    /// @details Replace the snapshot only after a successful capture. Same errors as step without rain.
    /// @param commands Settings and requests for one step.
    /// @param rain Current field, possibly null. Prior snapshots remain immutable.
    /// @return Borrowed report updated on successful steps.
    const HydraulicResult& step(const HydraulicCommands& commands, std::shared_ptr<const RainField>& rain);

    /// @brief Advance with a persistent typed flood field.
    /// @details Stable inlets capture before returns. An exception preserves both sessions.
    /// @param commands Current hydraulic controls and permitted return requests.
    /// @param field Session surface stock, updated only after successful dispatch.
    /// @return Borrowed report updated on successful steps.
    const HydraulicResult& step(const HydraulicCommands& commands, FloodField& field);

    /// @brief Dispatch a tick with optional independent surface sources.
    /// @details Stable bindings never sample `R08`. Missing fields disable those
    /// captures. Return requests require a field. Same failure rules as step.
    /// @param commands Current controls.
    /// @param rain Optional `R08` snapshot for unbound inlets.
    /// @param field Optional flood session for stable inlets and returns.
    /// @return Borrowed report updated on successful steps.
    const HydraulicResult& step(
        const HydraulicCommands& commands, std::shared_ptr<const RainField>& rain, FloodField* field);

private:
    friend class WaterOperation;
    friend struct BalanceSolver;
    friend class WaterWorkers;
    /// @brief Run dispatch with optional scheduled operation budgets.
    /// @details Plan and report must both be present or both absent. Only an
    /// unpublished operating candidate receives pending return grants.
    /// @param commands Inputs after applying duty permissions.
    /// @param rain Legacy rain snapshot.
    /// @param field Optional persistent surface.
    /// @param plan Validated operation policy or null for standalone dispatch.
    /// @param operation Mutable candidate accounting or null.
    /// @return Hydraulic grants borrowed until the next successful step.
    const HydraulicResult& dispatch(const HydraulicCommands& commands, std::shared_ptr<const RainField>& rain,
        FloodField* field, const OperationPlan* plan, OperationReport* operation);

    /// @brief Reserve against one opening network state.
    /// @details Borrows transaction-local balances only during step.
    struct ProcessStep;
    WaterProcesses m_processes; ///< Active conversion, collection and release settings.
    UtilityNetwork m_network; ///< Validated graph and committed volumes.
    std::map<Id, HeadProfile> m_heads; ///< Active boundary settings.
    std::map<Id, PipeProfile> m_pipes; ///< Active link settings.
    std::uint64_t m_completed = 0; ///< Successful steps in this session.
    HydraulicResult m_last; ///< Latest successful step.
};

/// @brief Read one opening state and supply device commands.
/// @details References are valid only for the callback invocation.
using HydraulicPlanner = std::function<HydraulicCommands(const HydraulicNetwork&, const Step&)>;

/// @brief Create a copyable `R04` system prototype.
/// @details Each Play copy advances once per tick. Planner and step exceptions propagate.
/// @param initial Network state to copy at Play start.
/// @param planner Optional controls, captured by value.
/// @param rainEntity Optional entity publishing a surface rain field, read after earlier systems.
/// @param observer Optional post-commit callback. Exceptions propagate after commit.
/// @return System suitable for Registry::addSystem.
System hydraulicSystem(HydraulicNetwork initial, HydraulicPlanner planner = { }, std::optional<Id> rainEntity = { },
    std::function<void(HydraulicSnapshot)> observer = { });
}
