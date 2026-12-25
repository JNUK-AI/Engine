#pragma once
#include <functional>
#include <future>
#include <orion/Foul.h>
#include <orion/OperatingBundle.h>
#include <orion/Surface.h>
#include <orion/Transfer.h>

namespace orion {
/// @brief Pin a local source or derived product.
/// @details Permission to publish instructions is independent of byte redistribution.
struct RebuildPin {
    std::string digest; ///< SHA-256 of exact local bytes.
    std::string provider; ///< Responsible organisation.
    std::string retrieval; ///< Private acquisition instructions or URL.
    std::string acquired; ///< Source date.
    std::string licence; ///< Applicable terms.
    std::string attribution; ///< Required credit.
    std::string frame; ///< Coordinate convention.
    std::string transformation; ///< Versioned processing or direct acquisition.
    std::string policy; ///< Policy revision.
    Payloads parents; ///< Direct input keys and expected digests.
    bool redistribute        = false; ///< Explicit permission for these bytes.
    std::string instructions = { }; ///< Separately reviewed public text.
    bool instructionsCleared = false; ///< Permit this key and public text.
};
/// @brief Index a complete offline reconstruction.
/// @details Keys are stable project identifiers.
using RebuildManifest = std::map<std::string, RebuildPin>;
/// @brief Identify a canonical manifest.
/// @details Reject incomplete metadata and stale parent references with invalid_argument.
/// @param pins All required inputs and products.
/// @return SHA-256 of ordered length-prefixed fields.
std::string rebuildDigest(const RebuildManifest& pins);
/// @brief Verify an offline rebuild and filter shareable contents.
/// @details Throws invalid_argument on unexpected bytes, cycles or identity mismatch.
/// @param pins Local reconstruction graph.
/// @param data Exact local payloads.
/// @param expected Independently trusted manifest digest.
/// @return Allowed payloads and separately cleared instructions.
SharedData shareRebuild(const RebuildManifest& pins, const Payloads& data, std::string_view expected);

/// @brief Supply a decoded project opening.
/// @details All store IDs share one namespace. Service and terminal references join by ID.
struct ContinuousPlan {
    Payloads revisions; ///< SHA-256 for supply, foul, surface, treatment and any regional plan.
    std::string frame; ///< Common projected frame.
    unsigned frequency = 60; ///< Ticks per second.
    PotablePlan supply; ///< Bounded water supply.
    FoulPlan foul; ///< Delayed return queues.
    SurfacePlan surface; ///< Registered weather field.
    TransferPlan transfer = { }; ///< Regional topology or direct handoff.
    TreatmentPlan treatment; ///< Process and release rules.
    GenerationPolicy policy; ///< Expected survey inputs and profile.
    GenerationPlan evidence; ///< Field observations and assumptions.
    std::map<FieldKey, std::vector<std::string>> alternatives; ///< Distinct inferred choices.
    std::map<FieldKey, Id> readings; ///< Optional closing stock bindings.
};
/// @brief Decode verified local bytes with the project's trusted deterministic reader.
/// @details The reader must not retain the input reference.
using ContinuousDecoder = std::function<ContinuousPlan(const Payloads&)>;
/// @brief Submit one complete tick.
/// @details Weather and treatment ticks must agree. Only transfer settlement supplies receipts.
struct ContinuousInput {
    WeatherPulse weather       = { }; ///< Consecutive 60 Hz forcing.
    SupplyInterval supply      = { }; ///< Demand and controls.
    CollectionInput collection = { }; ///< Infiltration and intake budgets.
    CollectionInput transfer   = { }; ///< Regional controls.
    TreatmentInput treatment   = { }; ///< Dispatch controls without receipt writers.
    std::optional<std::map<Id, Microlitres>> confirmations
        = { }; ///< Optional check of local terminal grants before regional delay.
};
/// @brief Retain one committed joint result.
/// @details Snapshots remain readable after restart and replacement.
struct ContinuousFrame : TransferFrame {
    std::string openingDigest; ///< Trusted manifest identity.
    uint64_t tick = 0; ///< Consecutive from one.
    unsigned span = 1; ///< Number of internal ticks committed together. Grants describe the last tick.
    WeatherFrame weather; ///< Cumulative storm accounts.
    PotableFrame supply; ///< Actual deliveries.
    FoulFrame foul; ///< Return queues and collection balances.
    std::map<Id, Microlitres> stormStocks; ///< Closing storm port inventories.
};
/// @brief Retain a frame by identity.
/// @details Each successful session tick publishes a distinct object.
using ContinuousSnapshot = std::shared_ptr<const ContinuousFrame>;
/// @brief Present a measured or estimated field alongside a separate live value.
/// @details Detached records include source observations for the field and all ancestors.
struct ContinuousView {
    FieldKey key; ///< Selected attribute.
    AttributeEvidence evidence; ///< Empty basis for unknown values.
    std::map<FieldKey, AttributeEvidence> ancestors; ///< Full dependency closure.
    std::vector<SourceObservation> observations; ///< Original source features.
    std::string profileDigest; ///< Assumption revision.
    std::vector<std::string> alternatives; ///< Other inferred choices.
    RebuildManifest localSources; ///< Private source metadata and ancestry. Never export this view.
    ContinuousSnapshot readingFrame; ///< Exact historical context, absent without a reading.
    std::optional<Microlitres> reading; ///< Current closing store volume only.
};
struct ContinuousOpening;
struct ContinuousState;
class WaterWorkers;
/// @brief Run an isolated disposable operation.
/// @details One owner advances a session. Readers retain immutable frames.
class ContinuousPlay {
public:
    /// @brief Inspect the original decoded controls and inventory.
    /// @details The plan stays immutable across restarts and store replacement.
    /// @return Reference valid for the lifetime of this session.
    const ContinuousPlan& plan() const;
    /// @brief Inspect surface stock and residuals.
    /// @details Reacquire after a successful step or restart.
    /// @return Borrowed current flood field.
    const FloodField& field() const;
    /// @brief Advance all four sessions atomically.
    /// @details Reject pending work or invalid input without committing. An idle paused session returns its previous
    /// frame.
    /// @param input Complete next tick.
    /// @return Immutable result or null when paused before first success.
    ContinuousSnapshot step(const ContinuousInput& input);
    /// @brief Stage one interval on an independent worker.
    /// @details Reject paused or busy sessions. Only the owner can submit, poll or restart.
    /// @param input Detached controls for the next interval.
    void submit(ContinuousInput input);
    /// @brief Stage one second on a bounded pool with a single publication.
    /// @details The factory runs off the owner thread. Its captures must outlive the job.
    /// Failed preparation or dispatch surfaces once at poll and preserves all clocks.
    /// @param prepare Producer of sixty consecutive controls, beginning at the next tick.
    /// @param workers Number of persistent computation threads, one through eight.
    void submitSecond(std::function<std::vector<ContinuousInput>()> prepare, unsigned workers);
    /// @brief Publish an outstanding worker interval.
    /// @details A paused owner retains pending work. Worker errors propagate once without commit.
    /// @param wait Wait for completion only when explicitly single stepping.
    /// @return True only when this call committed a new frame.
    bool poll(bool wait = false);
    /// @brief Inspect the last commit.
    /// @details No frame exists before a successful tick.
    /// @return Independently retained frame or null.
    ContinuousSnapshot current() const
    {
        return m_frame;
    }
    /// @brief Suspend or resume stepping.
    /// @details Keeps every posting and clock unchanged.
    /// @param value True to suspend.
    void pause(bool value)
    {
        m_paused = value;
    }
    /// @brief Restore the verified opening.
    /// @details Clears the latest frame and resumes execution.
    void restart();
    /// @brief Prevent a second writer from inheriting live frame identity.
    /// @details Start a fresh session through the store instead.
    /// @param other Existing session.
    ContinuousPlay(const ContinuousPlay& other) = delete;
    /// @brief Forbid replacing one session with a second writer's live state.
    /// @details Restart always uses the original opening.
    /// @param other Existing session.
    /// @return No assignment is available.
    ContinuousPlay& operator=(const ContinuousPlay& other) = delete;

    /// @brief Release the session.
    /// @details Member lifetimes govern pending work and retained snapshots.
    ~ContinuousPlay() = default;
    /// @brief Disable move construction.
    /// @details A running session has a single writer.
    /// @param other Source object.
    ContinuousPlay(ContinuousPlay&& other) = delete;
    /// @brief Disable move assignment.
    /// @details A running session has a single writer.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    ContinuousPlay& operator=(ContinuousPlay&& other) = delete;

private:
    friend class ContinuousStore;
    /// @brief Start from retained validated state.
    /// @details No references into project data survive decoding.
    /// @param opening Verified installation.
    explicit ContinuousPlay(std::shared_ptr<const ContinuousOpening> opening);
    std::shared_ptr<const ContinuousOpening> m_opening; ///< Pinned installation.
    std::shared_ptr<const ContinuousState> m_state; ///< Last successful state.
    ContinuousSnapshot m_frame; ///< Last commit.
    bool m_paused = false; ///< Independent pause switch.
    /// @brief Pair the committed state with its immutable reading.
    /// @details Move both owners together when publishing or retiring work.
    using Interval = std::pair<std::shared_ptr<const ContinuousState>, ContinuousSnapshot>;
    Interval m_retired; ///< One prior interval released by the next worker.
    std::shared_ptr<WaterWorkers> m_workers; ///< Session pool retained between second submissions.
    std::future<Interval> m_pending; ///< Joined on restart or destruction.
};
/// @brief Publish verified continuous simulations on one owner thread.
/// @details Failed replacement leaves the previous installation and readers intact.
class ContinuousStore {
public:
    /// @brief Verify, decode and install a complete opening.
    /// @details Throws invalid_argument on contract failures and propagates decoder errors.
    /// @param selected Explicit opt-in.
    /// @param pins Reconstruction declarations.
    /// @param data Exact local bytes.
    /// @param expected Independently approved digest.
    /// @param decode Trusted deterministic project reader.
    void install(bool selected, const RebuildManifest& pins, const Payloads& data, std::string expected,
        const ContinuousDecoder& decode);
    /// @brief Start a new isolated execution.
    /// @details Throws logic_error without an installed opening.
    /// @return Session retaining its installation.
    ContinuousPlay start() const;
    /// @brief Report the current reconstruction identity.
    /// @details Empty until first successful publication.
    /// @return Canonical SHA-256.
    std::string digest() const;
    /// @brief Inspect immutable evidence and optionally attach current stock.
    /// @details Unknown keys throw out_of_range. Missing installation throws logic_error.
    /// @param key Selected semantic key.
    /// @param play Selected session.
    /// @param frame Requested reading context, null for static data.
    /// @return Detached evidence with stale readings suppressed.
    ContinuousView inspect(const FieldKey& key, const ContinuousPlay& play, const ContinuousSnapshot& frame) const;

private:
    std::shared_ptr<const ContinuousOpening> m_current; ///< Last verified opening.
};
}
