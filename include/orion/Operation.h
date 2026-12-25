#pragma once
#include <orion/Hydraulics.h>

namespace orion {
/// @brief Declare a delayed conversion of consumed service water.
/// @details Key routes by delivery node. Partial microlitres carry to its next delivery.
struct ReturnRoute {
    Id receiver; ///< Next-tick receiving port.
    std::string fluid; ///< Required receiving class.
    int fraction; ///< Return share in basis points from zero through 10000.
};

/// @brief Authorise one declared conversion independently of mapped facilities.
/// @details Classes must match the stage and both hydraulic stores.
struct WorksRecipe {
    std::string feed; ///< Opening fluid key.
    std::string product; ///< Output fluid key.
    bool enabled = false; ///< Explicit simulation permission.
};

/// @brief Commission treatment and simulated releases under an explicit policy.
/// @details Every stage also needs a nonempty duty in OperationPlan. Return routes
/// and disconnected shares are mutually exclusive per delivery node.
struct WorksPolicy {
    std::map<Id, WorksRecipe> recipes; ///< Exactly one recipe per stage.
    std::map<Id, int> disconnected; ///< Unconnected return fractions in basis points.
    std::set<Id> authorised; ///< Simulated outlet IDs, empty denies all.
};

/// @brief Read one stage in the latest successful tick.
/// @details Volumes are whole microlitres. Shared stock snapshots repeat across devices.
struct StageSettlement {
    Microlitres openingFeed    = 0; ///< Upstream stock before dispatch.
    Microlitres closingFeed    = 0; ///< Upstream stock after all grants.
    Microlitres openingProduct = 0; ///< Downstream stock before dispatch.
    Microlitres closingProduct = 0; ///< Downstream stock after all grants.
    Microlitres processed      = 0; ///< Converted once by this stage.
    bool onDuty                = false; ///< Schedule slot allows operation.
    bool powered               = false; ///< Required power present or unnecessary.
    bool manualEnabled         = false; ///< Operator setting before policy masks.
    bool recipeEnabled         = false; ///< Simulation permission.
};

/// @brief Partition one service's delivery and previous return offer.
/// @details Whole microlitres except for the residual in ten-thousandths of a microlitre.
struct ServiceSettlement {
    Microlitres delivered     = 0; ///< Accepted delivery only.
    Microlitres consumed      = 0; ///< Share with no return obligation.
    Microlitres disconnected  = 0; ///< Return share lacking a connected receiver.
    Microlitres queued        = 0; ///< Next tick's offer.
    Microlitres offered       = 0; ///< Previous queue due now.
    Microlitres accepted      = 0; ///< Offer admitted to its receiver.
    Microlitres rejected      = 0; ///< Expired portion of this offer.
    Microlitres fractionCarry = 0; ///< Remainder from zero to 9999.
};

/// @brief Convert a committed grant into consumption and returns.
/// @details Split before scaling to avoid overflow. Invalid amounts throw invalid_argument.
/// @param delivered Actual whole microlitres.
/// @param fraction Return share in basis points.
/// @param carry Prior residual in ten-thousandths of a microlitre.
/// @param connected Whether the share has an explicit route.
/// @return Partition and new carry before prior queue settlement.
ServiceSettlement settleDelivery(Microlitres delivered, int fraction, Microlitres carry, bool connected);

/// @brief Record a simulated outlet grant.
/// @details The operator and power controls can further restrict an authorised route.
struct ReleaseSettlement {
    Id receiver; ///< Named receiving budget.
    std::string fluid; ///< Original fluid class.
    bool overflow; ///< Excess inflow diversion instead of ordinary release.
    bool authorised; ///< Explicit simulated permission only.
    Microlitres volume; ///< Actual released microlitres.
};

/// @brief Inspect one committed works tick.
/// @details Empty before dispatch and for operations without a works policy.
struct WorksReport {
    std::map<Id, StageSettlement> stages; ///< By treatment stage.
    std::map<Id, ServiceSettlement> services; ///< By delivery node.
    std::map<Id, ReleaseSettlement> releases; ///< By outlet.
    std::map<Id, Microlitres> remainingLimits; ///< Unused boundary allowances in microlitres.
};

/// @brief Configure repeating operation on the successful hydraulic clock.
/// @details Empty maps leave devices under manual control. Each listed duty
/// repeats independently from slot zero. Every outlet requires a receiving budget.
struct OperationPlan {
    std::map<Id, std::vector<bool>> sources; ///< Source eligibility and external admission by node.
    std::map<Id, std::vector<bool>> pumps; ///< Pump permission by link.
    std::map<Id, std::vector<bool>> stages; ///< Treatment permission by device.
    std::map<Id, ReturnRoute> routes; ///< Delayed returns by delivery node.
    std::map<Id, Id> receivers; ///< Outlet ID to receiving boundary ID.
    std::map<Id, Microlitres> limits; ///< Shared release ceiling per boundary per tick.
    std::uint64_t period             = 5184000; ///< Reporting interval in ticks, one day by default.
    std::optional<WorksPolicy> works = { }; ///< Opt into explicit recipes and release permissions.
};

/// @brief Supply one operating tick.
/// @details Remap before applying effective rain and dispatching devices.
struct OperationInput {
    HydraulicCommands commands; ///< Operator changes, power signals and requests.
    std::optional<std::vector<Id>> active = { }; ///< Replacement active window, if specified.
    std::map<Id, std::int64_t> depths; ///< Effective rain by contributing cell in nanometres.
};

/// @brief Reconcile an interval in whole microlitres.
/// @details Opening and closing include every node, persistent surface and pending queue.
/// All fluxes are unsigned quantities represented within the signed volume range.
struct OperationLedger {
    Microlitres opening      = 0; ///< Initial stock.
    Microlitres closing      = 0; ///< Final stock.
    Microlitres imported     = 0; ///< Admitted external supply including directly diverted inputs.
    Microlitres rainfall     = 0; ///< Whole rain released from the depth accumulator.
    Microlitres captured     = 0; ///< Legacy R08 inflow from outside the persistent field.
    Microlitres consumed     = 0; ///< Delivery less queued and disconnected shares.
    Microlitres leaked       = 0; ///< Pipe loss.
    Microlitres infiltrated  = 0; ///< Water removed by infiltration.
    Microlitres exported     = 0; ///< Explicit surface boundary exits.
    Microlitres released     = 0; ///< Ordinary discharge and overflow.
    Microlitres rejected     = 0; ///< Expired delayed returns.
    Microlitres disconnected = 0; ///< Unconnected return share leaving the model.
};

/// @brief Inspect one successful operation and its reporting intervals.
/// @details The network retains individual treatment, flow and outlet grants.
struct OperationReport {
    std::uint64_t ticks = 0; ///< Number of successful steps.
    OperationLedger tick; ///< Most recent tick.
    OperationLedger period; ///< Current interval through this tick.
    OperationLedger total; ///< Entire session.
    RunoffReport runoff; ///< Latest effective precipitation breakdown.
    std::map<Id, Microlitres> pending; ///< Next-tick queue by delivery node.
    std::map<Id, VolumeGrant> offers; ///< This tick's delayed offers by delivery node.
    std::map<Id, std::map<std::string, Microlitres>> received; ///< Actual release by boundary then fluid.
    WorksReport works; ///< Optional policy diagnostics.
};

/// @brief Own a copyable 60 Hz water session.
/// @details Copies keep independent controls, stocks, clocks, queues and diagnostics.
class WaterOperation {
public:
    /// @brief Validate all bindings before starting operation.
    /// @details Invalid plans or an already stepped network throw invalid_argument.
    /// Missing source, pump or return receiver lookups can throw out_of_range.
    /// Excess aggregate volume throws overflow_error.
    /// @param network Unstepped network copied into this session.
    /// @param plan Immutable duties, return policies and outlet budgets.
    /// @param field Optional surface state with project geometry and classes.
    explicit WaterOperation(HydraulicNetwork network, OperationPlan plan = { }, std::optional<FloodField> field = { });

    /// @brief Read the current hydraulic state.
    /// @details Borrowed until session destruction or replacement.
    /// @return Network with last committed grants.
    const HydraulicNetwork& network() const
    {
        return m_network;
    }

    /// @brief Read persistent floodwater.
    /// @details Throws bad_optional_access when no field was supplied.
    /// @return Field borrowed until the next update.
    const FloodField& field() const
    {
        return m_field.value();
    }

    /// @brief Inspect committed diagnostics.
    /// @details Before the first tick the ledgers contain opening stock and zero flows.
    /// @return Report borrowed until the next update.
    const OperationReport& last() const
    {
        return m_last;
    }

    /// @brief Attempt a single tick without a legacy rain snapshot.
    /// @details Same transaction and exceptions as the rain overload.
    /// @param input Current requests and weather.
    /// @return Report borrowed until the next update.
    const OperationReport& step(const OperationInput& input = { });

    /// @brief Attempt one atomic 60 Hz update.
    /// @details Hydraulic or field errors propagate. Overflow or failed reconciliation
    /// throws overflow_error or logic_error before replacing either state.
    /// @param input Current requests and weather.
    /// @param rain Optional legacy `R08` source replaced only on successful capture.
    /// @return Report borrowed until the next update.
    const OperationReport& step(const OperationInput& input, std::shared_ptr<const RainField>& rain);

private:
    /// @brief Post exchanges.
    /// @details Account for accepted inputs, losses, captures and discharges.
    /// @param grants Input grants.
    /// @param tick Current simulation tick.
    void postExchanges(const HydraulicResult& grants, OperationLedger& tick);

    /// @brief Settle services.
    /// @details Apply fractional returns to delivered volumes before recording consumption.
    /// @param grants Input grants.
    /// @param tick Current simulation tick.
    void settleServices(const HydraulicResult& grants, OperationLedger& tick);

    /// @brief Apply duties.
    /// @details Mask disabled devices and preserve manual settings for restoration.
    /// @param commands Control requests for this tick.
    /// @return Operator settings hidden for this interval.
    HydraulicCommands applyDuties(HydraulicCommands& commands);

    /// @brief Apply rain.
    /// @details Remap active cells before posting rainfall and exports.
    /// @param input Values supplied for the current operation.
    /// @param tick Current simulation tick.
    void applyRain(const OperationInput& input, OperationLedger& tick);

    /// @brief Initialise returns.
    /// @details Check receiving boundaries and initialise fractional balances.
    void initialiseReturns();

    /// @brief Validate duties.
    /// @details Check source, pump and stage schedules against installed devices.
    void validateDuties() const;

    /// @brief Compile policy bindings for a new session.
    /// @details Reject mismatched stages, permissions or disconnected services with invalid_argument.
    void validateWorks();

    /// @brief Record opening stores and mask unauthorised simulated releases.
    /// @details Runs before repeating duties are applied to the unpublished candidate.
    /// @param commands Candidate operator settings and signals.
    void prepareWorks(HydraulicCommands& commands);

    /// @brief Complete the device and service ledger on the candidate.
    /// @details Record closing stocks, expired offers and remaining limits. Reject an overdrawn budget with
    /// logic_error.
    void finishWorks();

    /// @brief Total the stores, flood field and pending offers.
    /// @details Checked summation rejects unrepresentable volume.
    /// @return Whole microlitres in the session.
    Microlitres stock() const;

    /// @brief Advance an unpublished copy.
    /// @details Any exception discards the candidate at the caller.
    /// @param input Proposed operation.
    /// @param rain Candidate rain snapshot.
    void advance(const OperationInput& input, std::shared_ptr<const RainField>& rain);

    HydraulicNetwork m_network; ///< Working network.
    OperationPlan m_plan; ///< Validated policy.
    std::optional<FloodField> m_field; ///< Optional persistent surface.
    std::map<Id, Microlitres> m_carry; ///< Return residuals in ten-thousandths.
    OperationReport m_last; ///< Published accounting.
};

/// @brief Create a copyable registry system for either Play host.
/// @details Planner and observer references last only for the call. Exceptions
/// propagate. Observers run after commit and cannot veto a completed step.
/// @param initial Session copied for each Play start.
/// @param planner Optional request provider.
/// @param rainEntity Optional owner of the legacy rain field.
/// @param observer Optional post-commit diagnostics consumer.
/// @return Stateful system prototype.
System operationSystem(WaterOperation initial,
    std::function<OperationInput(const WaterOperation&, const Step&)> planner = { }, std::optional<Id> rainEntity = { },
    std::function<void(const WaterOperation&)> observer = { });
}
