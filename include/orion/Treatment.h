#pragma once
#include <orion/Collection.h>
#include <orion/Generation.h>
#include <orion/Operation.h>

namespace orion {
/// @brief Identify the process service.
/// @details Catalogue and site eligibility require the same service and both classes.
enum class ProcessKind {
    Potable, ///< Raw supply conversion.
    Wastewater ///< Sanitary treatment.
};
/// @brief Specify one directed process interface.
/// @details Class names belong to the project.
struct ProcessType {
    ProcessKind kind; ///< Required service.
    std::string feed; ///< Incoming class.
    std::string product; ///< Primary output class.
    /// @brief Compare complete process identities.
    /// @details All three fields must match.
    /// @param other Alternative process.
    /// @return Exact compatibility.
    bool operator==(const ProcessType& other) const
    {
        return (kind == other.kind) && (feed == other.feed) && (product == other.product);
    }
};
/// @brief Supply an independently attributed footprint.
/// @details Eligibility does not attest to process equipment or throughput.
struct FacilitySite {
    std::string key; ///< Stable candidate identity.
    EvidenceClass basis; ///< Surveyed or inferred footprint only.
    std::string reference; ///< Direct reference or versioned inference rule.
    double area; ///< Usable square metres.
    bool access; ///< Access constraint passed.
    bool excluded; ///< Explicit project exclusion.
    uint64_t cost; ///< Lower is preferred.
    std::vector<ProcessType> interfaces; ///< Supported connections.
};
/// @brief Explain a failed site check.
/// @details Multiple reasons can apply at one site.
enum class FacilityHold {
    Access, ///< No approach.
    Pad, ///< Insufficient usable space.
    Excluded, ///< Explicit exclusion.
    Interface ///< Incompatible process.
};
/// @brief Inspect all site evidence and decisions.
/// @details The first ranked identity is preferred.
struct FacilityReview {
    std::map<std::string, FacilitySite> sites; ///< Unmodified inputs.
    std::map<std::string, std::set<FacilityHold>> holds; ///< Empty for eligible sites.
    std::vector<std::string> ranked; ///< Eligible keys by cost then identity.
};
/// @brief Screen a finite project site register.
/// @details Invalid dimensions, evidence or identities throw invalid_argument.
/// @param type Required process.
/// @param minimumArea Minimum usable square metres.
/// @param sites Project alternatives.
/// @return Detached screening decisions.
FacilityReview screenFacilities(const ProcessType& type, double minimumArea, const std::vector<FacilitySite>& sites);

/// @brief Supply confirmed loading for one terminal.
/// @details All branches share one uniform interval grid.
struct TerminalProfile {
    Id terminal; ///< Unique receiving terminal.
    std::vector<Microlitres> loads; ///< Accepted volume per slot.
};
/// @brief Describe one assumed rating.
/// @details Ratings do not inherit evidence from the facility.
struct ProcessOption {
    std::string key; ///< Stable catalogue identity.
    ProcessType type; ///< Supported service and classes.
    Microlitres rating; ///< Whole microlitres per active slot.
    bool permitted = true; ///< Project eligibility.
};
/// @brief Size a process over one repeating schedule.
/// @details Reserve is applied once to the whole cycle.
struct DutyStudy {
    ProcessType type; ///< Required interface.
    std::vector<TerminalProfile> branches; ///< Coincident accepted loads.
    std::vector<bool> duty; ///< Scheduled slots.
    std::vector<bool> outages; ///< Matching unavailable slots.
    Microlitres reserve; ///< Additional microlitres per cycle.
    std::vector<ProcessOption> catalogue; ///< Finite assumptions.
};
/// @brief Classify a capacity study.
/// @details An idle study needs no equipment.
enum class RatingStatus {
    Idle, ///< No volume due.
    NoDuty, ///< Positive load without operating time.
    Exhausted, ///< No adequate compatible option.
    Sized ///< A compatible option is available.
};
/// @brief Retain the throughput bound and alternatives.
/// @details Timing and storage feasibility require separate replay.
struct ProcessRating {
    ProcessType type; ///< Requested interface.
    std::vector<Microlitres> loads; ///< Totals in time order.
    size_t dutySlots = 0; ///< Available slots.
    std::optional<Microlitres> required; ///< Minimum per active slot if defined.
    std::optional<std::string> selected; ///< Smallest permitted rating, then key.
    RatingStatus status = RatingStatus::Idle; ///< Screening outcome.
    std::map<std::string, ProcessOption> catalogue; ///< All options including rejected ones.
};
/// @brief Compute an integer throughput bound.
/// @details Invalid inputs throw invalid_argument and excessive totals throw overflow_error.
/// @param study One cycle.
/// @return Required capacity and decision.
ProcessRating sizeTreatment(const DutyStudy& study);

/// @brief Partition one conversion into loss, secondary stream and product.
/// @details Basis points apply sequentially with independent fractional carry.
struct TreatmentRecipe {
    ProcessType type; ///< Feed and primary output.
    int lossPoints        = 0; ///< Fraction of processed feed lost.
    int secondaryPoints   = 0; ///< Fraction of surviving volume diverted.
    std::string secondary = { }; ///< Distinct class required for a positive diversion.
};
/// @brief Measure one stage conversion.
/// @details Whole microlitres except residuals in ten-thousandths.
struct ConversionGrant {
    Microlitres processed      = 0; ///< Feed debit.
    Microlitres product        = 0; ///< Main product credit.
    Microlitres loss           = 0; ///< Loss in feed class.
    Microlitres secondary      = 0; ///< Secondary output credit.
    Microlitres lossCarry      = 0; ///< Remaining fraction for loss.
    Microlitres secondaryCarry = 0; ///< Remaining fraction for diversion.
};
/// @brief Define a chronological storage interval.
/// @details Arrivals and newly created product are available from the next interval.
struct BufferSlot {
    Microlitres accepted; ///< Confirmed arrivals.
    Microlitres capacity; ///< Available processing after outages.
    Microlitres withdrawal; ///< Allowed downstream withdrawal from opening product.
};
/// @brief Specify a proposed inventory.
/// @details A shortfall is reported without clipping the study.
struct BufferLimit {
    Microlitres initial; ///< Opening microlitres.
    Microlitres capacity; ///< Proposed storage in microlitres.
};
/// @brief Record a finite storage envelope.
/// @details Drift is signed and local to each cycle.
struct BufferProfile {
    Microlitres peak = 0; ///< Required storage for this dispatch order.
    std::optional<size_t> firstOverflow; ///< Zero at opening, otherwise one-based global slot.
    Microlitres closing = 0; ///< Final stock.
    std::vector<Microlitres> drift; ///< Closing less opening in microlitres per cycle.
};
/// @brief Compare both sides of a process.
/// @details Secondary output leaves this sizing boundary immediately.
struct BufferStudy {
    BufferProfile feed; ///< Unprocessed inventory.
    BufferProfile product; ///< Undelivered product.
};
/// @brief Replay ordered grants with unbounded study tanks.
/// @details Reject malformed inputs with invalid_argument and unrepresentable stocks with overflow_error.
/// @param recipe Conversion fractions.
/// @param slots Nonempty operating cycle.
/// @param cycles Positive repetition count.
/// @param feed Feed opening and proposed limit.
/// @param product Product opening and proposed limit.
/// @return Peak storage, first overflows and drift.
BufferStudy sizeBuffers(const TreatmentRecipe& recipe, const std::vector<BufferSlot>& slots, size_t cycles,
    BufferLimit feed, BufferLimit product);

/// @brief Configure a commissioned stage.
/// @details Its duty repeats from tick one independently of outages.
struct PlantStage {
    TreatmentRecipe recipe; ///< Declared conversion.
    Id feed; ///< Intake store.
    Id product; ///< Main output store.
    std::optional<Id> secondary; ///< Required for a secondary stream.
    Microlitres rating; ///< Installed microlitres per tick.
    std::vector<bool> duty; ///< Scheduled active slots.
    bool enabled = false; ///< Explicit simulation permission.
};
/// @brief Permit a finite shared release.
/// @details Absolute inclusive tick range, no implicit renewal.
struct ReleaseWindow {
    uint64_t first; ///< First eligible tick.
    uint64_t last; ///< Last eligible tick.
    Microlitres budget; ///< Maximum during this window.
};
/// @brief Declare a simulated receiving boundary.
/// @details No legal authority is implied.
struct ReleaseReceiver {
    std::string fluid; ///< Only compatible outputs can bind.
    std::string revision; ///< Nonempty policy revision.
    std::vector<ReleaseWindow> windows; ///< Ordered non-overlapping windows.
};
/// @brief Provide an independent process opening.
/// @details Every distinct feed store requires a receipt per tick. Outlets default to absent.
struct TreatmentPlan {
    std::vector<UtilityNode> stores; ///< Initial typed stocks.
    std::map<Id, PlantStage> stages; ///< Stable allocation order.
    std::map<Id, ReleaseReceiver> receivers; ///< Explicit simulation policies.
    std::map<Id, Id> outlets; ///< Product or secondary store to receiving boundary.
};
/// @brief Confirm one terminal arrival.
/// @details Terminal identity matches the feed store.
struct TreatmentReceipt {
    Id terminal; ///< Feed store.
    uint64_t tick; ///< Confirmed operating tick.
    std::string fluid; ///< Accepted class.
    Microlitres volume; ///< Whole accepted microlitres.
};
/// @brief Translate a reconciled collection slot into intake records.
/// @details Missing classes or inconsistent branch totals throw invalid_argument.
/// @param slot Committed or provisional collection totals.
/// @return One typed record per receiving terminal.
std::vector<TreatmentReceipt> terminalReceipts(const CollectionSlot& slot);
/// @brief Request one complete settlement.
/// @details Suspensions and outages apply only to this tick.
struct TreatmentInput {
    uint64_t tick; ///< Consecutive from one.
    std::vector<TreatmentReceipt> receipts; ///< Exact feed register including zeroes.
    std::map<Id, Microlitres> releases = { }; ///< Requested opening product by store.
    std::set<Id> offline               = { }; ///< Unavailable stages.
    std::set<Id> suspended             = { }; ///< Suspended receiving boundaries.
};
/// @brief Inspect committed stage and boundary accounts.
/// @details Amounts are whole microlitres and maps report this tick only.
struct TreatmentFrame {
    uint64_t tick = 0; ///< Zero before the first successful tick.
    std::vector<TreatmentReceipt> receipts; ///< Confirmed arrivals.
    std::map<Id, ConversionGrant> stages; ///< Actual conversion and carry.
    std::map<Id, Microlitres> stock; ///< Closing stores.
    std::map<Id, Microlitres> released; ///< Actual debits by requesting store.
    std::map<Id, Microlitres> remaining; ///< Current window balances, zero outside.
    std::map<std::string, Microlitres> losses; ///< Lost volume by feed class.
    std::map<std::string, Microlitres> produced; ///< Product and secondary credits by fluid.
};
/// @brief Settle confirmed feed and explicitly permitted releases.
/// @details Copy a session to evaluate a provisional tick before external confirmation.
class TreatmentSession {
public:
    /// @brief Validate a treatment opening.
    /// @details Invalid declarations throw invalid_argument.
    /// @param plan Typed stores, stages and authority.
    explicit TreatmentSession(TreatmentPlan plan);
    /// @brief Commit the next treatment interval.
    /// @details Invalid acknowledgements throw invalid_argument and excessive aggregates throw overflow_error before
    /// commit.
    /// @param input Complete interval including all intake receipts.
    /// @return Detached committed accounts.
    TreatmentFrame step(const TreatmentInput& input);
    /// @brief Inspect the latest committed interval.
    /// @details Returns the initial stocks at tick zero.
    /// @return Borrowed record until successful step or destruction.
    const TreatmentFrame& last() const
    {
        return m_last;
    }

private:
    TreatmentPlan m_plan; ///< Independent configuration.
    std::map<Id, Microlitres> m_limits; ///< Fixed storage limits by port.
    std::map<Id, std::string> m_classes; ///< Validated fluid classes by store.
    std::set<Id> m_feeds; ///< Required receipt identities.
    std::set<Id> m_outputs; ///< Potential release stores.
    TreatmentFrame m_last; ///< Stock, carry and remaining quota.
};
}
