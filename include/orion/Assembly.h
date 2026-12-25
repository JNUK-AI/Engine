#pragma once
#include <orion/Generation.h>

namespace orion {
/// @brief Specify one required input.
/// @details Only authorised survey adapters can supply observations.
struct StudyRule {
    std::string schema; ///< Expected adapter schema.
    std::set<std::string> parents; ///< Required direct dependencies.
    bool survey       = false; ///< May introduce measurements.
    bool privateInput = false; ///< Requires local permission.
};

/// @brief Pin the complete assembly context.
/// @details Generation input digests cover the exact bytes of all required studies.
struct AssemblyPolicy {
    GenerationPolicy generation; ///< Independent pins, field rules and installed identities.
    std::map<std::string, StudyRule> studies; ///< Required inputs by manifest key.
    std::string frame; ///< Common coordinate frame.
    std::string units; ///< Common measurement convention including request interval.
    std::string version; ///< Project policy revision.
    bool allowPrivate = false; ///< Local use permission.
    Id highest        = std::numeric_limits<Id>::max(); ///< Inclusive end of the nonzero ID space.
    std::map<std::string, std::pair<std::string, std::string>> recipes; ///< Allowed input and output fluids by recipe.
};

/// @brief Declare an addressable interface.
/// @details Direction applies to ordinary pipes and conversions.
struct AssemblyPort {
    GeneratedPort port; ///< Storage and service definition.
    bool inlet  = true; ///< Accept incoming flow.
    bool outlet = true; ///< Permit outgoing flow.
};

/// @brief Connect two named interfaces.
/// @details Conversions remain separate from the ordinary utility graph.
struct AssemblyJoin {
    std::string from; ///< Sending port.
    std::string to; ///< Receiving port.
    bool reversible    = false; ///< Also permit the opposite direction.
    std::string recipe = { }; ///< Empty for ordinary pipes.
};

/// @brief Identify one service obligation.
/// @details A consumer can have several independent obligations.
struct ServiceKey {
    std::string consumer; ///< Stable consumer identity.
    std::string service; ///< Requested service family.
    /// @brief Compare obligations.
    /// @details Order by consumer then service.
    /// @param other Second obligation.
    /// @return Lexical order.
    std::strong_ordering operator<=>(const ServiceKey& other) const = default;
};

/// @brief Classify one requested service.
/// @details Commissioning here records a binding only.
enum class Disposition {
    Commissioned, ///< Assigned to a port.
    Unresolved, ///< Awaiting review.
    Excluded, ///< Outside scope.
};

/// @brief Record an assignment or explain its absence.
/// @details Exactly one decision is required per request.
struct AssemblyDecision {
    ServiceKey key; ///< Registered request.
    Disposition disposition; ///< Outcome.
    std::string port; ///< Required for commissioned requests only.
    std::string reason; ///< Required for unassigned requests only.
};

/// @brief Supply a decoded study and its original payload.
/// @details The caller owns adapter correctness. Orion checks pins and validates the decoded records.
struct AssemblyStudy {
    std::string key; ///< Manifest identity.
    std::string bytes; ///< Exact original bytes.
    std::string schema; ///< Adapter format.
    std::string frame; ///< Coordinate frame.
    std::string units; ///< Measurement convention.
    std::string version; ///< Policy revision.
    bool privateInput = false; ///< Declared restriction.
    std::map<std::string, std::string> parents; ///< Direct parent payload digests.
    std::vector<SourceObservation> observations; ///< Original survey records.
    std::map<FieldKey, AttributeEvidence> fields; ///< Unknown or generated fields.
    std::map<std::string, AssemblyPort> ports; ///< Named interfaces.
    std::map<std::string, AssemblyJoin> joins; ///< Explicit connections.
    std::vector<AssemblyDecision> decisions; ///< Service outcomes.
};

/// @brief Request a complete candidate.
/// @details Missing amounts mean unknown demand.
struct AssemblyPlan {
    std::vector<AssemblyStudy> studies; ///< Unordered inputs.
    std::map<ServiceKey, std::optional<Microlitres>> requests; ///< Microlitres per shared interval.
};

/// @brief Distinguish asset roles.
/// @details All roles share one identity space.
enum class AssemblyKind {
    Port, ///< Storage interface.
    Pipe, ///< Ordinary link.
    Converter, ///< Directed treatment interface.
};

/// @brief Bind an asset to its owner and ID.
/// @details Converter service denotes its incoming service.
struct AssetBinding {
    Id id; ///< Unique nonzero ID.
    AssemblyKind kind; ///< Asset role.
    std::string service; ///< Service family.
    std::string study; ///< Defining study.
};

/// @brief Summarise a service outcome.
/// @details Known zero contributes to count and leaves unknown unchanged.
struct AssemblyTotals {
    size_t count      = 0; ///< All requests.
    size_t unknown    = 0; ///< Requests without quantities.
    Microlitres known = 0; ///< Known volume per interval.
};

/// @brief Inspect an assembled design before operational testing.
/// @details Only the full candidate binds the graph IDs. Nested generation bytes encode evidence alone.
struct OperatingCandidate {
    GenerationSnapshot evidence; ///< Canonical field lineage and ordinary graph.
    bool privateInput = false; ///< Any restricted ancestor.
    std::map<std::string, StudyRule> studies; ///< Accepted input roles and dependencies.
    std::map<FieldKey, std::string> owners; ///< Defining study for submitted fields.
    std::map<std::string, AssetBinding> bindings; ///< Global semantic identities.
    std::map<std::string, AssemblyPort> ports; ///< Directional interfaces.
    std::map<std::string, AssemblyJoin> joins; ///< Pipes and conversion interfaces.
    std::map<ServiceKey, std::optional<Microlitres>> requests; ///< Original quantities per interval.
    std::map<ServiceKey, AssemblyDecision> decisions; ///< Exhaustive outcomes.
    std::map<std::pair<std::string, Disposition>, AssemblyTotals> totals; ///< Counts and known quantities.
    std::string bytes; ///< Canonical comparison payload.
    std::string digest; ///< SHA-256 of bytes.
};

/// @brief Retain a candidate across replacements.
/// @details Snapshots own all resolved values independently of the input adapters.
using AssemblySnapshot = std::shared_ptr<const OperatingCandidate>;

/// @brief Stage complete replacements for one offline project.
/// @details Calls require external serialisation.
class AssemblyStore {
public:
    /// @brief Inspect the latest accepted assembly.
    /// @details Initially empty.
    /// @return Shared immutable candidate.
    AssemblySnapshot current() const
    {
        return m_current;
    }
    /// @brief Validate and replace the current candidate.
    /// @details Invalid inputs throw invalid_argument and quantity overflow throws overflow_error. Failure preserves
    /// current().
    /// @param plan Complete study set and consumer register.
    /// @param policy Independent project context and permissions.
    void publish(AssemblyPlan plan, const AssemblyPolicy& policy);

private:
    AssemblySnapshot m_current; ///< Last accepted snapshot.
};
}
