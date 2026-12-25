#pragma once
#include <compare>
#include <filesystem>
#include <optional>
#include <orion/Utility.h>
#include <set>
#include <string_view>
#include <variant>

namespace orion {
/// @brief Classify the support for one value.
/// @details Unknown fields have no class. Source coverage never extends to sibling attributes.
enum class EvidenceClass {
    Surveyed = 0, ///< Selected direct observation.
    Derived  = 1, ///< Calculated from parent values.
    Inferred = 2, ///< Proposed relationship or feature.
    Assumed  = 3, ///< Parameter supplied by a profile.
};

/// @brief Describe the expected value representation.
/// @details Numeric limits apply in the units supplied by the project.
enum class FieldKind {
    Number, ///< Finite scalar in the declared interval.
    Text, ///< Nonempty project label.
    Geometry, ///< Ordered XYZ coordinates in metres.
};

/// @brief Store ordered world coordinates.
/// @details XYZ metres, with positive Y upwards. A single sample represents a point.
using GeometryPath = std::vector<glm::dvec3>;

/// @brief Represent an individual measurement, label or path.
/// @details Monostate means absent, including unresolved conflicts.
using FieldValue = std::variant<std::monostate, double, std::string, GeometryPath>;

/// @brief Name a field within a project asset.
/// @details Semantic keys are independent of input order and transient scene IDs.
struct FieldKey {
    std::string asset; ///< Stable project asset identity.
    std::string field; ///< Attribute within the asset.

    /// @brief Order asset first and then field.
    /// @details Uses exact string comparisons.
    /// @param other Key to compare.
    /// @return Lexicographic order.
    std::strong_ordering operator<=>(const FieldKey& other) const = default;
};

/// @brief Specify a project attribute domain.
/// @details Bounds are inclusive. Geometry uses metres and text uses a project-defined unit token.
struct FieldRule {
    FieldKind kind; ///< Accepted representation.
    std::string units; ///< Required unit token.
    double minimum = std::numeric_limits<double>::lowest(); ///< Lowest allowed number.
    double maximum = std::numeric_limits<double>::max(); ///< Highest allowed number.
};

/// @brief Preserve a direct observation including its source feature.
/// @details Each dataset and feature can report a given asset field once.
struct SourceObservation {
    FieldKey key; ///< Observed asset and field.
    std::string dataset; ///< Input manifest key.
    std::string feature; ///< Provider feature identity.
    FieldValue value; ///< Original measurement, text or coordinates.
    std::string units; ///< Recorded units.
};

/// @brief Supply a field value and its support.
/// @details A surveyed choice must match a direct observation. Calculated and inferred
/// fields require a versioned method and known parents. Assumptions name a profile entry.
struct AttributeEvidence {
    FieldValue value; ///< Selected or generated value.
    std::string units; ///< Units matching the policy.
    std::optional<EvidenceClass> basis; ///< Absent only for unknown values.
    std::string method            = { }; ///< Rule name/version or assumption key.
    std::vector<FieldKey> parents = { }; ///< Direct dependencies.
};

/// @brief Identify reproducibility inputs.
/// @details Digests are lowercase SHA-256 hex supplied from independently checked inputs.
struct GenerationManifest {
    unsigned schema = 1; ///< Canonical file format version.
    std::string generator; ///< Versioned generator identity.
    std::uint64_t seed = 0; ///< Project generation seed.
    std::string profileDigest; ///< Project configuration digest.
    std::map<std::string, std::string> inputDigests; ///< Source digests by dataset key.

    /// @brief Compare all pinned inputs.
    /// @details Includes the complete dataset key set.
    /// @param other Manifest to check.
    /// @return True for exact agreement.
    bool operator==(const GenerationManifest& other) const
    {
        return (schema == other.schema) && (generator == other.generator) && (seed == other.seed)
            && (profileDigest == other.profileDigest) && (inputDigests == other.inputDigests);
    }
};

/// @brief Supply constraints separately from a candidate.
/// @details Reserved IDs belong to existing authored assets and callers cannot reuse them.
struct GenerationPolicy {
    GenerationManifest expected; ///< Required metadata.
    std::map<std::string, FieldRule> fields; ///< Attribute declarations by field name.
    std::set<Id> reserved; ///< Unavailable graph IDs.
};

/// @brief Configure opening stock for a generated node.
/// @details The position attribute supplies exactly one world point.
struct GeneratedPort {
    std::string service; ///< Connection family.
    Microlitres initial  = 0; ///< Opening microlitres.
    Microlitres capacity = 0; ///< Maximum microlitres.
    std::string fluid    = { }; ///< Stored class, empty to inherit service.
};

/// @brief Connect two semantic node keys.
/// @details The route attribute includes both endpoints and any interior bends.
struct GeneratedPipe {
    std::string from; ///< Declared upstream port key.
    std::string to; ///< Declared downstream port key.
    bool reversible = false; ///< Permit traversal in either direction.
};

/// @brief Collect one project candidate.
/// @details Observations with one distinct value select it automatically. An omitted
/// choice for contradictory observations leaves the field unknown and flagged for review.
struct GenerationPlan {
    GenerationManifest manifest; ///< Generation inputs and schema.
    std::vector<SourceObservation> observations; ///< Original records including conflicting observations.
    std::map<FieldKey, AttributeEvidence> fields; ///< Individual evidence and parent references.
    std::map<std::string, GeneratedPort> ports; ///< Node definitions by semantic key.
    std::map<std::string, GeneratedPipe> pipes; ///< Link definitions by semantic key.
};

/// @brief Hold a validated graph alongside its source records.
/// @details References into a run remain valid while the owning snapshot is retained.
struct GenerationRun {
    GenerationPlan plan; ///< Resolved evidence and project settings.
    UtilityGraph graph; ///< Initial graph for independent utility sessions.
    std::map<std::string, Id> ids; ///< Semantic key to graph identity.
    std::set<FieldKey> review; ///< Unresolved observation conflicts.
    std::string outputDigest; ///< SHA-256 of the canonical payload.
    std::string bytes; ///< Complete versioned bundle, including its digest.

    /// @brief Follow all direct and indirect parent keys.
    /// @details Throws out_of_range for an unknown key. Traversal is iterative.
    /// @param key Selected field.
    /// @return Unique ancestors in semantic order, excluding the selected field.
    std::set<FieldKey> ancestors(const FieldKey& key) const;
};

/// @brief Retain a published generation independently of later changes.
/// @details Share this immutable handle with any number of consumers.
using GenerationSnapshot = std::shared_ptr<const GenerationRun>;

/// @brief Compute a reproducibility digest.
/// @details Hashes the exact supplied bytes using SHA-256. Throws runtime_error on library failure.
/// @param bytes Borrowed input.
/// @return Lowercase hexadecimal digest.
std::string generationDigest(std::string_view bytes);

/// @brief Publish complete optional utility networks.
/// @details Call from one owner thread. A failed publication leaves retained handles and
/// the current run unchanged. No operation edits an authored world or running simulation.
class GenerationStore {
public:
    /// @brief Inspect the most recent accepted run.
    /// @details Empty before the first successful publication.
    /// @return Independently retained snapshot.
    GenerationSnapshot current() const
    {
        return m_current;
    }

    /// @brief Validate and optionally persist a new candidate.
    /// @details Throws invalid_argument for invalid input or runtime_error on file failure.
    /// @param plan Candidate consumed by value.
    /// @param policy Expected inputs, field constraints and reservations.
    /// @param path Optional destination replaced by atomic rename.
    void publish(GenerationPlan plan, const GenerationPolicy& policy, const std::filesystem::path& path = { });

    /// @brief Revalidate and install a previously generated bundle.
    /// @details Throws invalid_argument for malformed or incompatible data and runtime_error on I/O failure.
    /// @param path Complete bundle to read.
    /// @param policy Independently supplied expected context.
    void load(const std::filesystem::path& path, const GenerationPolicy& policy);

private:
    GenerationSnapshot m_current; ///< Last successfully committed candidate.
};
}
