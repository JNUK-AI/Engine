#pragma once
#include <orion/Storm.h>

namespace orion {
/// @brief Register a square grid shared by the entire mask.
/// @details Coordinates use millimetres. Positive axes follow the two flags.
struct SurfaceGrid {
    int64_t originX; ///< Global X at the local grid corner.
    int64_t originZ; ///< Global Z at the local grid corner.
    uint32_t pitch; ///< Square side from 1 through 65535 millimetres.
    bool east; ///< Columns grow eastward if true, westward otherwise.
    bool south; ///< Rows grow southward if true, northward otherwise.
    /// @brief Compare complete registration.
    /// @details Exact integer equality.
    /// @param other Candidate grid.
    /// @return Whether samples can share addresses.
    bool operator==(const SurfaceGrid& other) const
    {
        return (originX == other.originX) && (originZ == other.originZ) && (pitch == other.pitch)
            && (east == other.east) && (south == other.south);
    }
};
/// @brief Address one square in the project mask.
/// @details Its stable cell ID is independent of mounting and terrain availability.
struct SurfaceSquare {
    Id tile; ///< Owning tile.
    int32_t column; ///< Signed grid coordinate along X.
    int32_t row; ///< Signed grid coordinate along Z.
};
/// @brief Order conflicting cover classes.
/// @details Earlier classes own overlapping area first.
enum class CoverKind {
    Roof, ///< Projected roof.
    Hard, ///< Hard ground.
    Permeable ///< Permeable ground.
};
/// @brief Supply a projected rectangle for exact overlay.
/// @details Coordinates are local millimetres along grid axes. Bounds are half-open.
struct CoverClaim {
    std::string key; ///< Unique claim identity, also the within-class tie breaker.
    CoverKind kind; ///< Project classification.
    int64_t x0; ///< Inclusive left coordinate.
    int64_t z0; ///< Inclusive top coordinate.
    int64_t x1; ///< Exclusive right coordinate.
    int64_t z1; ///< Exclusive bottom coordinate.
};
/// @brief Declare a registered runoff domain.
/// @details One independent storm footprint per sampled square. Omit unsampled patches.
struct SurfacePlan {
    SurfaceGrid grid; ///< Common frame.
    std::map<Id, SurfaceGrid> tiles; ///< Tile registrations in the common frame.
    std::map<Id, SurfaceSquare> mask; ///< Every square, including gaps.
    std::vector<CoverClaim> claims; ///< Projected cover inputs.
    StormPlan storm; ///< Supplied terrain policies, explicit edges, exits and devices.
    std::set<Id> combined; ///< Exact set of authorised combined port IDs.
};
/// @brief Inspect the active partition and routing.
/// @details Areas use square millimetres. Edge identities are sorted endpoint pairs.
struct SurfaceReport {
    uint64_t total      = 0; ///< Entire declared mask.
    uint64_t roof       = 0; ///< Roof union.
    uint64_t hard       = 0; ///< Hard area after roofs.
    uint64_t permeable  = 0; ///< Remaining identified permeable surface.
    uint64_t unresolved = 0; ///< Sampled area without a claim.
    uint64_t unsampled  = 0; ///< Missing or unmounted area.
    std::map<std::string, uint64_t> owned; ///< Exclusive area per input identity.
    std::set<std::pair<Id, Id>> missing; ///< Declared joins missing an active endpoint.
    std::set<std::pair<Id, Id>> blocked; ///< Active barriers and level changes.
    std::set<Id> ponds; ///< Cells with no operating destination.
    std::map<Id, Id> destinations; ///< Terminal cell by routed cell.
    std::map<Id, Id> capture; ///< Unique commissioned device by contributing cell.
};
/// @brief Supply one source of rainfall and current device controls.
/// @details Provide a depth even for a dry active sampled tile.
struct WeatherPulse {
    uint64_t tick; ///< Absolute consecutive 60 Hz tick starting at one.
    std::string source; ///< Measurement source or scenario identity.
    std::string revision; ///< Explicit source revision.
    EvidenceClass basis; ///< Surveyed measurement or assumed scenario.
    std::map<Id, int64_t> depths; ///< Nonnegative nanometres per sampled tile.
    std::set<Id> closed               = { }; ///< Inlets suspended for this step.
    std::map<Id, Microlitres> returns = { }; ///< Requested surcharge by return device.
};
/// @brief Inspect the most recent completed tick.
/// @details The ledger is cumulative since the previous accounting closure.
struct WeatherFrame {
    WeatherPulse weather = { }; ///< Detached source data, tick zero before first success.
    uint64_t daySlot     = 0; ///< Zero-based index in a 5,184,000-tick day.
    StormLedger ledger; ///< Whole microlitre accounts.
};
/// @brief Own a tiled weather and storm session.
/// @details Remounting changes connectivity without replacing stores or fractional balances.
class SurfaceSession {
public:
    /// @brief Validate a project and mount all registered tiles.
    /// @details Invalid declarations throw invalid_argument. Area overflow throws overflow_error.
    /// @param plan Independent input copy.
    /// @param elapsed Absolute ticks before the first pulse.
    explicit SurfaceSession(SurfacePlan plan, uint64_t elapsed = 0);
    /// @brief Replace the active routing graph.
    /// @details Unknown tiles or exits throw invalid_argument without changing state.
    /// @param tiles Active tile IDs.
    /// @param closedExits Registered boundary cells temporarily acting as ground.
    void mount(const std::set<Id>& tiles, const std::set<Id>& closedExits = { });
    /// @brief Inspect the partition and graph.
    /// @details No hydraulic state is advanced.
    /// @return Borrowed report until remount or destruction.
    const SurfaceReport& report() const
    {
        return m_report;
    }
    /// @brief Inspect the original inlet declarations.
    /// @details Includes uncommissioned features.
    /// @return Borrowed register for the life of this session.
    const std::map<Id, StormInlet>& inlets() const
    {
        return m_plan.storm.inlets;
    }
    /// @brief Read a network inventory.
    /// @details Unknown ports throw out_of_range.
    /// @param port Stable port key.
    /// @return Closing microlitres.
    Microlitres stock(Id port) const
    {
        return m_storm.stock(port);
    }
    /// @brief Inspect the persistent surface field.
    /// @details Includes unmounted cells.
    /// @return Borrowed field until session destruction.
    const FloodField& field() const
    {
        return m_storm.field();
    }
    /// @brief Dispatch a consecutive weather tick.
    /// @details Reject invalid inputs and overflow before commit.
    /// @param pulse Weather and device requests for this tick.
    /// @return Frame borrowed until the next successful tick or destruction.
    const WeatherFrame& step(const WeatherPulse& pulse);
    /// @brief Inspect the last successful pulse.
    /// @details Closing an interval does not erase this record.
    /// @return Frame borrowed until the next successful tick or destruction.
    const WeatherFrame& last() const
    {
        return m_last;
    }
    /// @brief Close the current accounting interval.
    /// @details Retain physical balances, weather time and fractional carries.
    /// @return Detached completed interval.
    StormLedger close()
    {
        return m_storm.close();
    }

private:
    SurfacePlan m_plan; ///< Original project declarations.
    StormSession m_storm; ///< Shared storm accounting and inventories.
    uint64_t m_elapsed; ///< Last absolute tick.
    SurfaceReport m_report; ///< Current coverage.
    std::map<Id, std::vector<Id>> m_sources; ///< Active cells per tile.
    WeatherFrame m_last; ///< Most recent successful pulse.
};
}
