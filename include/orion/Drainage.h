#pragma once
#include <array>
#include <optional>
#include <orion/Utility.h>
#include <set>

namespace orion {
/// @brief Declare the role of a terrain sample.
/// @details Only an explicit exit removes mobile runoff from the field.
enum class DrainTarget {
    None, ///< Contributing terrain or local ponding.
    Inlet, ///< Store mobile water for device capture.
    Exit, ///< Export routed runoff at the boundary.
};

/// @brief Configure one contributing patch.
/// @details Area is in square millimetres. Both fractions are in basis points.
struct DrainageCell {
    double elevation; ///< Terrain height in metres.
    DrainTarget target      = DrainTarget::None; ///< Fixed terminal or contributing cell.
    std::int64_t area       = 1000000; ///< Positive area through UINT32_MAX.
    int infiltration        = 0; ///< Share removed before retention.
    int retention           = 0; ///< Immobile share of remaining water.
    Microlitres returnLimit = 0; ///< Maximum combined surface stock for accepting surcharge.
};

/// @brief Report a precipitation pulse in whole microlitres.
/// @details Stored mobile gain equals precipitation less infiltration, retention and exports.
struct RunoffReport {
    Microlitres precipitation = 0; ///< Whole input including released carry.
    Microlitres infiltrated   = 0; ///< Removed from the field.
    Microlitres retained      = 0; ///< Added to immobile storage.
    std::map<Id, Microlitres> exports; ///< Mobile volume by boundary terminal.
};

/// @brief Keep a session's catchments and typed surface volumes.
/// @details Stable IDs span all tiles. Copies are independent. Hydraulic steps
/// stage only affected balances and publish them after the network accepts the batch.
class FloodField {
public:
    /// @brief Partition a dry field with all cells initially active.
    /// @details Invalid cells, self edges or empty fluid throw invalid_argument.
    /// Unknown endpoints throw out_of_range. Omit connections across barriers.
    /// @param cells Terrain and surface policy keyed by stable ID.
    /// @param edges Undirected neighbouring pairs. Water never climbs an edge.
    /// @param fluid Project class of mobile rain.
    FloodField(std::map<Id, DrainageCell> cells, const std::vector<std::pair<Id, Id>>& edges, std::string fluid);

    /// @brief Locate the nearest reachable terminal by hop count then ID.
    /// @details Unknown cells throw out_of_range.
    /// @param id Source cell.
    /// @return Terminal ID or no value for local ponding.
    std::optional<Id> destination(Id id) const;

    /// @brief Change the active window without discarding stock or carry.
    /// @details Unknown IDs throw out_of_range before replacement.
    /// @param ids Active cells, including any repeated seam IDs.
    void remap(const std::vector<Id>& ids);

    /// @brief Apply effective rainfall once per active source.
    /// @details Invalid or inactive inputs throw invalid_argument, missing IDs
    /// out_of_range and unrepresentable totals overflow_error. Failure is atomic.
    /// @param depths Nanometres per source in the range zero through UINT32_MAX.
    /// @return Whole-volume partition of this pulse.
    RunoffReport rain(const std::map<Id, std::int64_t>& depths);

    /// @brief Inspect local mobile water including inactive cells.
    /// @details Unknown cells throw out_of_range.
    /// @param id Stable cell.
    /// @param fluid Required class.
    /// @return Available microlitres of that class.
    Microlitres stock(Id id, const std::string& fluid) const;

    /// @brief Sum all persistent surface water.
    /// @details Includes mobile and retained volumes in inactive cells.
    /// Throws overflow_error if their sum exceeds the volume range.
    /// @return Total whole microlitres.
    Microlitres volume() const;

    /// @brief Inspect immobile water.
    /// @details Unknown cells throw out_of_range.
    /// @param id Stable cell.
    /// @return Accumulated retained microlitres.
    Microlitres retained(Id id) const;
    /// @brief Read exact fractional rainfall and loss residuals.
    /// @details Unknown cells throw out_of_range.
    /// @param id Stable cell key.
    /// @return Millionths for depth, then ten-thousandths for infiltration and retention.
    std::array<uint64_t, 3> fractions(Id id) const;

private:
    friend class HydraulicNetwork;
    friend class StormSession;
    /// @brief Account for all classes at one cell.
    /// @details Total includes immobile water. Carries stay with the contributing patch.
    struct Balance {
        std::map<std::string, Microlitres> mobile; ///< Stock by fluid.
        Microlitres total               = 0; ///< Occupied volume.
        Microlitres held                = 0; ///< Immobile volume.
        std::uint64_t depthCarry        = 0; ///< Millionths of one microlitre.
        std::uint64_t infiltrationCarry = 0; ///< Ten-thousandths of one microlitre.
        std::uint64_t retentionCarry    = 0; ///< Ten-thousandths of one microlitre.
    };
    /// @brief Stage a pulse without publishing stocks or fractional carries.
    /// @details Uses the validation and units of rain. Discard the batch on error.
    /// @param depths Nanometres per active source.
    /// @param pending Transaction-local balances.
    /// @return Pulse ledger in microlitres.
    RunoffReport stageRain(const std::map<Id, std::int64_t>& depths, std::map<Id, Balance>& pending) const;

    /// @brief Open one cell for a transaction.
    /// @details Unknown IDs throw out_of_range. Existing reservations are reused.
    /// @param pending Local changes by stable cell ID.
    /// @param id Cell to reserve.
    /// @return Mutable balance valid until commit or transaction destruction.
    Balance& stage(std::map<Id, Balance>& pending, Id id) const;

    /// @brief Publish all changed balances.
    /// @details Every staged ID already exists. Moves require no allocation.
    /// @param pending Successful transaction consumed by the field.
    void commit(std::map<Id, Balance>& pending) noexcept;

    std::map<Id, DrainageCell> m_cells; ///< Complete terrain catalogue.
    std::string m_fluid; ///< Rain class.
    std::map<Id, Id> m_routes; ///< Reachable terminal by cell.
    std::set<Id> m_active; ///< Mounted source and device cells.
    std::map<Id, Balance> m_balances; ///< Session volumes.
};
}
