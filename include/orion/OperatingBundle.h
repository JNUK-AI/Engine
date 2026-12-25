#pragma once
#include <orion/Assembly.h>
#include <orion/Operation.h>
#include <orion/Validation.h>

namespace orion {
/// @brief Describe decoded project settings.
/// @details Uses the native hydraulic and operation units and typed IDs.
struct OperatingSettings {
    std::map<Id, HeadProfile> heads; ///< Storage profiles.
    std::map<Id, PipeProfile> pipes; ///< Ordinary links.
    WaterProcesses devices; ///< Equipment and boundaries.
    OperationPlan plan; ///< Schedules and permissions.
    std::optional<FloodField> field; ///< Optional persistent surface.
};

/// @brief Pin a versioned project adapter.
/// @details Supply independently of the candidate. Decode deterministically or throw.
struct ProfilePin {
    std::string key; ///< Versioned adapter identity.
    std::string digest; ///< Expected payload SHA-256.
    std::function<OperatingSettings(std::string_view)> decode; ///< Borrow exact bytes during this call only.
};

/// @brief Reserve authored identities.
/// @details Neither collection is modified during publication.
struct BaseIdentities {
    std::set<Id> graph; ///< Base network.
    std::set<Id> scene; ///< Scene entities.
};

/// @brief Encode a canonical operating publication.
/// @details Rejects absent inputs. Binary strings are length delimited.
/// @param assembly Validated study closure.
/// @param key Versioned adapter identity.
/// @param payload Exact project settings.
/// @return Versioned bytes with the embedded assembly.
std::string encodeOperatingBundle(AssemblySnapshot assembly, std::string_view key, std::string_view payload);

/// @brief Retain immutable opening state.
/// @details Readers can outlive installation or removal.
struct InstalledOperation {
    AssemblySnapshot assembly; ///< Evidence and selection keys.
    std::string bytes; ///< Accepted publication.
    WaterOperation opening; ///< Never stepped in place.
};
/// @brief Share an immutable opening.
/// @details Null denotes the base alone.
using OperatingSnapshot = std::shared_ptr<const InstalledOperation>;

/// @brief Own a disposable simulation.
/// @details Single-threaded, with a new immutable frame after each successful step.
class OperatingPlay {
public:
    /// @brief Start a fresh session.
    /// @details Throws on a missing installation.
    /// @param installed Accepted reader.
    explicit OperatingPlay(OperatingSnapshot installed);
    /// @brief Pause or resume stepping.
    /// @details Paused commands are ignored.
    /// @param paused Desired state.
    void pause(bool paused)
    {
        m_paused = paused;
    }
    /// @brief Drop live state.
    /// @details Invalidates completed readings.
    void stop();
    /// @brief Restore initial conditions.
    /// @details Clears pause and previous frames.
    void restart();
    /// @brief Advance a running session by one tick.
    /// @details Throws if stopped. Failed trials retain the previous frame.
    /// @param input Commands in hydraulic units.
    void step(const OperationInput& input = { });
    /// @brief Inspect the live copy.
    /// @details Throws when stopped.
    /// @return Reference valid until stop, restart or destruction.
    const WaterOperation& operation() const;

private:
    friend class OperatingStore;
    /// @brief Obtain the latest completed frame.
    /// @details Caches a snapshot only on inspection.
    /// @param current Active installation.
    /// @return Empty on mismatch or before a successful step.
    InspectionFrame frame(const OperatingSnapshot& current) const;
    OperatingSnapshot m_installed; ///< Retained opening.
    std::unique_ptr<WaterOperation> m_live; ///< Disposable balances.
    bool m_paused = false; ///< Clock gate.
    std::string m_session; ///< Session token.
    mutable HydraulicSnapshot m_snapshot; ///< Exact completed tick.
};

/// @brief Publish an optional overlay on the host thread.
/// @details Validation completes before replacing the current reader.
class OperatingStore {
public:
    /// @brief Read the installation.
    /// @details No base data is owned here.
    /// @return Null when detached.
    OperatingSnapshot current() const
    {
        return m_current;
    }
    /// @brief Remove the overlay.
    /// @details Existing readers remain valid.
    void detach()
    {
        m_current.reset();
    }
    /// @brief Verify and install a canonical publication.
    /// @details Throws on stale bytes, invalid settings or collisions.
    /// @param bytes Untrusted publication.
    /// @param assembly Independent AssemblyStore reader.
    /// @param pin Trusted profile requirements.
    /// @param base Reserved IDs.
    void install(std::string bytes, AssemblySnapshot assembly, const ProfilePin& pin, const BaseIdentities& base);
    /// @brief Resolve an original measurement.
    /// @details Throws on absence. Never includes simulation data.
    /// @param key Asset and attribute.
    /// @param dataset Source identity.
    /// @param feature Original feature identity.
    /// @return Detached observation.
    SourceObservation original(const FieldKey& key, std::string_view dataset, std::string_view feature) const;
    /// @brief Resolve a generated asset field.
    /// @details Throws on unknown or mismatched identity.
    /// @param key Semantic attribute.
    /// @param kind Required binding type.
    /// @param play Session to inspect.
    /// @return Lineage with an optional completed reading.
    EvidenceTrace generated(const FieldKey& key, AssemblyKind kind, const OperatingPlay& play) const;
    /// @brief Check freshness at display time.
    /// @details Suppresses historical measurements.
    /// @param trace Previously selected field.
    /// @param play Active session.
    /// @return Live measurement if current.
    std::optional<SimulatedValue> reading(const EvidenceTrace& trace, const OperatingPlay& play) const;

private:
    OperatingSnapshot m_current; ///< Last accepted overlay.
};

/// @brief Pin one offline input or product.
/// @details Use public keys for independently permitted instructions.
struct DistributionRecord {
    std::string digest; ///< Expected SHA-256.
    std::set<std::string> parents; ///< All direct dependencies.
    bool redistribute = false; ///< Explicit payload permission.
    std::string publicInstructions; ///< Separately cleared retrieval metadata only.
};
/// @brief Bind public keys to dependencies.
/// @details Pins come from the project.
using SourceManifest = std::map<std::string, DistributionRecord>;
/// @brief Index binary contents.
/// @details Values own their exact bytes.
using Payloads = std::map<std::string, std::string>;

/// @brief Retain only permitted data.
/// @details The manifest is closed under parent traversal.
struct SharedData {
    SourceManifest manifest; ///< Eligible pins.
    Payloads payloads; ///< Eligible contents.
    Payloads instructions; ///< Independently permitted retrieval notes.
};

/// @brief Validate local reconstruction without network access.
/// @details Throws on missing, unexpected, cyclic or changed data.
/// @param pins Independent input and product requirements.
/// @param data Reconstructed payloads.
/// @return Verified contents.
Payloads recoverOperatingData(const SourceManifest& pins, Payloads data);

/// @brief Filter a complete local reconstruction for sharing.
/// @details Throws on invalid reconstruction. Denial propagates to descendants.
/// @param pins Independent requirements and permissions.
/// @param data Local contents.
/// @return Closed public subset and cleared instructions.
SharedData shareOperatingData(const SourceManifest& pins, const Payloads& data);
}
