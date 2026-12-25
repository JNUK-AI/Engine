#pragma once
#include <orion/Drainage.h>
#include <orion/Sewer.h>

namespace orion {
/// @brief Describe one layer of a disjoint horizontal footprint.
/// @details Split partial overlaps into atomic footprints before constructing the plan.
struct StormPatch {
    Id footprint; ///< Equal keys project onto exactly the same area.
    Id level; ///< Connected surface layer, independent of height.
    DrainageCell terrain; ///< Local runoff policy and projected area.
};

/// @brief Declare a candidate drainage seam.
/// @details Barriers and different layers prevent passage in both directions.
struct StormEdge {
    Id first; ///< First patch.
    Id second; ///< Second patch.
    bool blocked = false; ///< Barrier across the seam.
};

/// @brief Separate a device observation from its permission to operate.
/// @details Passive features require no usable endpoint or rating.
struct StormInlet {
    Id cell; ///< Stable inlet terminal.
    Id port; ///< Runoff or combined receiving store.
    EvidenceClass basis; ///< Evidence for the feature alone.
    bool commissioned; ///< Explicit project permission.
    Microlitres rating; ///< Whole microlitres per tick.
};

/// @brief Identify an explicit network return path.
/// @details Water retains the source port class.
struct StormReturn {
    Id port; ///< Sending store.
    Id cell; ///< Non-exit receiver.
};

/// @brief Configure a catchment independently of any geographic source.
/// @details All cells begin mounted. Stores are finite network boundaries.
struct StormPlan {
    SewerClasses classes; ///< Distinct service keys.
    std::map<Id, StormPatch> patches; ///< Patch catalogue.
    std::vector<StormEdge> edges; ///< Neighbours.
    std::set<Id> exits; ///< Permitted open boundary cells.
    std::vector<UtilityNode> ports; ///< Initial stock and capacity.
    std::map<Id, StormInlet> inlets; ///< Candidates by device.
    std::map<Id, StormReturn> returns; ///< Permitted surcharge routes.
};

/// @brief Supply one 60 Hz interval.
/// @details Each mounted owner requires one live or scenario depth, including zero.
struct StormInput {
    std::map<Id, std::int64_t> live; ///< Live increments in nanometres.
    std::map<Id, std::int64_t> scenario; ///< Scripted increments in nanometres.
    std::set<Id> closed; ///< Inlets suspended for this tick.
    std::map<Id, Microlitres> returns; ///< Requested surcharge by device.
};

/// @brief Reconcile one reporting interval in microlitres.
/// @details Closing surface stock comprises retained and mobile water across all tiles.
struct StormLedger {
    std::uint64_t ticks        = 0; ///< Completed steps.
    Microlitres openingSurface = 0; ///< Initial surface stock.
    Microlitres openingPorts   = 0; ///< Initial network stock.
    Microlitres precipitation  = 0; ///< Whole rain including released fractions.
    Microlitres infiltrated    = 0; ///< Cumulative loss.
    Microlitres retained       = 0; ///< Closing immobile stock.
    Microlitres mobile         = 0; ///< Closing free water.
    Microlitres closingPorts   = 0; ///< Closing network stock.
    std::map<Id, Microlitres> captures; ///< Accepted volumes by inlet.
    std::map<Id, Microlitres> returned; ///< Accepted volumes by return route.
    std::map<Id, Microlitres> exports; ///< Named exit flows.

    Microlitres combinedCapture = 0; ///< Cumulative separate runoff converted to combined fluid.
    /// @brief Compare cumulative weather postings.
    /// @details Includes all named captures, returns and exits.
    /// @param other Independent session.
    /// @return Whether every ledger entry agrees.
    bool operator==(const StormLedger& other) const
    {
        return (ticks == other.ticks) && (openingSurface == other.openingSurface)
            && (openingPorts == other.openingPorts) && (precipitation == other.precipitation)
            && (infiltrated == other.infiltrated) && (retained == other.retained) && (mobile == other.mobile)
            && (closingPorts == other.closingPorts) && (captures == other.captures) && (returned == other.returned)
            && (exports == other.exports) && (combinedCapture == other.combinedCapture);
    }
    /// @brief Check surface and network conservation separately.
    /// @details Reject negative entries. Unrepresentable sums throw overflow_error.
    /// @return Whether both accounts close.
    bool balanced() const;
};

/// @brief Own one disposable storm trial.
/// @details Patch identities and inferred permissions remain independent of tile changes.
class StormSession {
public:
    /// @brief Validate the plan and prepare a dry surface.
    /// @details Invalid policy throws invalid_argument, missing IDs out_of_range and excessive stock overflow_error.
    /// @param plan Independent catchment definition.
    explicit StormSession(const StormPlan& plan);

    /// @brief Read the exposed patch keys.
    /// @details Includes unloaded owners.
    /// @return Borrowed stable set.
    const std::set<Id>& owners() const
    {
        return m_owners;
    }

    /// @brief Inspect flood stocks and destinations.
    /// @details Carries and inactive stock belong to this session.
    /// @return Borrowed field.
    const FloodField& field() const
    {
        return m_field;
    }

    /// @brief Read a network store.
    /// @details Unknown keys throw out_of_range.
    /// @param port Stable store.
    /// @return Whole microlitres.
    Microlitres stock(Id port) const
    {
        return m_network.stock(port);
    }

    /// @brief Replace the mounted patch window.
    /// @details Unknown keys throw out_of_range without changing state.
    /// @param ids Mounted keys, possibly empty.
    void remap(const std::vector<Id>& ids)
    {
        m_field.remap(ids);
    }

    /// @brief Dispatch rain, captures and eligible returns atomically.
    /// @details Invalid commands throw invalid_argument, unknown devices out_of_range and excessive totals
    /// overflow_error.
    /// @param input One tick of forcing and requests.
    /// @return Borrowed cumulative ledger, updated by step and close.
    const StormLedger& step(const StormInput& input);

    /// @brief Inspect the current interval.
    /// @details Includes only successful ticks.
    /// @return Borrowed cumulative ledger.
    const StormLedger& ledger() const
    {
        return m_ledger;
    }

    /// @brief Begin a fresh interval with unchanged physical state.
    /// @details Carries and mounted cells remain intact.
    /// @return Detached completed ledger.
    StormLedger close();

private:
    /// @brief Return surcharge.
    /// @details Limit returns to the opening stock of each port.
    /// @param input Values supplied for the current operation.
    /// @param batch Updated batch.
    /// @param pending Updated pending.
    /// @param next Updated next.
    void returnSurcharge(
        const StormInput& input, UtilityBatch& batch, std::map<Id, FloodField::Balance>& pending, StormLedger& next);

    /// @brief Capture runoff.
    /// @details Capture surface water first and then combined flow within port capacity.
    /// @param input Values supplied for the current operation.
    /// @param batch Updated batch.
    /// @param pending Updated pending.
    /// @param next Updated next.
    /// @param quiet Updated quiet.
    void captureRunoff(const StormInput& input, UtilityBatch& batch, std::map<Id, FloodField::Balance>& pending,
        StormLedger& next, bool& quiet);

    /// @brief Route recession.
    /// @details Move stored water towards its outlet or downstream patch.
    /// @param pending Updated pending.
    /// @param next Updated next.
    /// @param quiet Updated quiet.
    void routeRecession(std::map<Id, FloodField::Balance>& pending, StormLedger& next, bool& quiet);

    /// @brief Rain depths.
    /// @details Require exactly one provider per active exposed patch.
    /// @param input Values supplied for the current operation.
    /// @return Nonzero depths by patch.
    std::map<Id, std::int64_t> rainDepths(const StormInput& input) const;

    friend class SurfaceSession;
    bool m_quiet = false; ///< Last dry recession moved no water.
    /// @brief Replace routing for an unchanged catalogue.
    /// @details Preserve dormant stocks and all fractional residuals.
    /// @param field Validated replacement with the same IDs and new mounted set.
    void reconnect(FloodField field);
    /// @brief Stage a storm interval with optional recession.
    /// @details Only the tiled session drains previously ponded surface runoff.
    /// @param input Complete device and rain inputs.
    /// @param recession Route opening mobile rain before capture.
    /// @return Borrowed ledger until the next successful dispatch or close.
    const StormLedger& dispatch(const StormInput& input, bool recession);
    std::set<Id> m_owners; ///< Stable rain owners.
    FloodField m_field; ///< Persistent balances.
    UtilityNetwork m_network; ///< Typed store inventory.
    SewerClasses m_classes; ///< Class bindings.
    std::map<Id, StormInlet> m_inlets; ///< Commissioned devices only.
    std::map<Id, StormReturn> m_returns; ///< Authorised return devices.
    StormLedger m_ledger; ///< Current interval.
};
}
