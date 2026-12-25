#pragma once
#include <orion/Treatment.h>
namespace orion {
/// @brief Identify the basis of a simulated asset.
/// @details A role document never certifies modelled dimensions or geometry.
struct TransferEvidence {
    std::string document; ///< Optional source key for the role.
    std::string rule; ///< Required simulation assumption key.
};
/// @brief Size one delayed trunk.
/// @details The collector terminal owns the in-flight stock.
struct TransferMain {
    Id receiver; ///< Next well or wastewater feed.
    Microlitres capacity; ///< Positive storage limit.
    uint64_t delay; ///< Positive ticks to earliest admission.
};
/// @brief Bind a regional network or select direct treatment with an empty plan.
/// @details Every well has one inlet and every terminal has one onward destination.
struct TransferPlan {
    CollectionPlan stations; ///< Lift paths and shared links.
    std::map<Id, Id> handoffs; ///< Local terminal to wet well.
    std::set<Id> external; ///< Wells accepting external observations.
    std::map<Id, TransferMain> mains; ///< Trunks by station terminal.
    std::map<Id, TransferEvidence> evidence; ///< Role and simulation basis per well and trunk.
};
/// @brief Group pipeline batches by destination trunk.
/// @details Inner keys are earliest release ticks with whole microlitre amounts.
using TransferQueue = std::map<Id, std::map<uint64_t, Microlitres>>;
/// @brief Publish one settled transfer.
/// @details Absent import entries remain unknown.
struct TransferFrame {
    CollectionSlot stations; ///< Pump balances and grants.
    TransferQueue transit; ///< Undelivered batches.
    std::map<Id, Microlitres> stock; ///< Total in each trunk.
    std::map<Id, Microlitres> imports; ///< Observations by external well.
    TreatmentFrame treatment; ///< Actual settlement.
};
/// @brief Route reconciled sewage through powered stages into treatment.
/// @details Work on private state until all downstream checks succeed.
class TransferSession {
public:
    /// @brief Validate terminal coverage and ownership.
    /// @details Throws invalid_argument on unbound or cyclic routes.
    /// @param plan Direct or regional route.
    /// @param treatment Downstream plant definition.
    TransferSession(TransferPlan plan, TreatmentPlan treatment);
    /// @brief Limit regional handoffs to opening room.
    /// @details Does not credit anticipated pumping.
    /// @param local Upstream collection budgets.
    /// @return Adjusted controls.
    CollectionInput bound(CollectionInput local) const;
    /// @brief Commit a complete transfer tick.
    /// @details Rejects incompatible receipts, controls or insufficient storage without advancing.
    /// @param local Confirmed local collection.
    /// @param controls Well imports, power and reach and terminal limits per tick.
    /// @param treatment Same tick without caller receipts.
    /// @return Borrowed frame until next commit.
    const TransferFrame& step(const CollectionSlot& local, CollectionInput controls, TreatmentInput treatment);
    /// @brief Inspect the latest settlement.
    /// @details Tick zero precedes all grants.
    /// @return Session-owned snapshot.
    const TransferFrame& last() const
    {
        return m_last;
    }

private:
    /// @brief Measure free wet well storage.
    /// @details Uses initial state before tick one.
    /// @param id Registered station.
    /// @return Available microlitres.
    Microlitres room(Id id) const;
    TransferPlan m_plan; ///< Validated routes.
    std::optional<CollectionSession> m_pumps; ///< Latches and retained stock.
    TreatmentSession m_plant; ///< Receiver state.
    std::map<Id, Microlitres> m_limits; ///< Treatment capacities.
    TransferFrame m_last; ///< Committed pipeline and receiver ledger.
};
}
