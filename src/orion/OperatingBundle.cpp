#include <atomic>
#include <orion/OperatingBundle.h>
#include <stdexcept>

namespace orion {
namespace {
/// @brief Frame independent variable length keys.
/// @details Payload length follows from the pinned assembly suffix.
/// @param key Versioned format key.
/// @return Canonical header.
std::string header(std::string_view key)
{
    return "ORION-OPERATING 1\n" + std::to_string(key.size()) + "\n" + std::string(key) + "\n";
}

/// @brief Resolve distribution rights.
/// @details Propagate permission through every parent and reject cycles.
/// @param ready Updated ready.
/// @param pins Input pins.
/// @param children Updated children.
/// @param pending Updated pending.
/// @return Keys eligible for redistribution.
static std::set<std::string> resolveDistributionRights(std::vector<std::string>& ready, const SourceManifest& pins,
    std::map<std::string, std::vector<std::string>>& children, std::map<std::string, size_t>& pending)
{
    std::set<std::string> allowed;
    for (size_t i = 0; i < ready.size(); ++i) {
        const std::string key         = ready[i];
        const DistributionRecord& pin = pins.at(key);
        bool grant                    = pin.redistribute;
        for (const std::string& parent : pin.parents) {
            grant = grant && allowed.contains(parent);
        }
        if (grant)
            allowed.insert(key);
        for (const std::string& child : children[key])
            if (!static_cast<bool>(--pending.at(child)))
                ready.push_back(child);
    }
    if (ready.size() != pins.size())
        throw std::invalid_argument("Missing or cyclic source ancestry");
    return allowed;
}

/// @brief Validate content and propagate ancestor permissions.
/// @details Process each edge once after validating the associated hash.
/// @param pins Independent dependency declarations.
/// @param data Complete local payloads.
/// @return Shareable keys in stable order.
std::set<std::string> eligible(const SourceManifest& pins, const Payloads& data)
{
    if (pins.size() != data.size())
        throw std::invalid_argument("Unexpected source set");
    std::map<std::string, size_t> pending;
    std::map<std::string, std::vector<std::string>> children;
    std::vector<std::string> ready;
    for (const auto& [key, pin] : pins) {
        if (key.empty() || !data.contains(key) || generationDigest(data.at(key)) != pin.digest)
            throw std::invalid_argument("Missing or stale source");
        pending[key] = pin.parents.size();
        if (pin.parents.empty())
            ready.push_back(key);
        for (const std::string& parent : pin.parents)
            children[parent].push_back(key);
    }
    return resolveDistributionRights(ready, pins, children, pending);
}
}

Payloads recoverOperatingData(const SourceManifest& pins, Payloads data)
{
    eligible(pins, data);
    return data;
}

SharedData shareOperatingData(const SourceManifest& pins, const Payloads& data)
{
    SharedData result;
    for (const std::string& key : eligible(pins, data)) {
        result.manifest.emplace(key, pins.at(key));
        result.payloads.emplace(key, data.at(key));
    }
    for (const auto& [key, pin] : pins)
        if (!pin.publicInstructions.empty())
            result.instructions.emplace(key, pin.publicInstructions);
    return result;
}

std::string encodeOperatingBundle(AssemblySnapshot assembly, std::string_view key, std::string_view payload)
{
    if (!assembly || key.empty() || payload.empty())
        throw std::invalid_argument("Incomplete operating bundle");
    return header(key) + std::string(payload) + assembly->bytes;
}

/// @brief Decode operating settings.
/// @details Check bundle framing and pinned digests before invoking the decoder.
/// @param pin Input pin.
/// @param bytes Input bytes.
/// @param assembly Input assembly.
/// @return Decoded profile settings.
static OperatingSettings decodeOperatingSettings(
    const ProfilePin& pin, const std::string& bytes, const AssemblySnapshot& assembly)
{
    const std::string prefix = header(pin.key);
    if (!assembly || !assembly->evidence || !pin.decode || pin.key.empty() || !bytes.starts_with(prefix)
        || (bytes.size() - prefix.size() <= assembly->bytes.size()) || !bytes.ends_with(assembly->bytes)
        || generationDigest(assembly->bytes) != assembly->digest)
        throw std::invalid_argument("Incompatible operating bundle");
    const std::string_view payload(bytes.data() + prefix.size(), bytes.size() - prefix.size() - assembly->bytes.size());
    if (generationDigest(payload) != pin.digest)
        throw std::invalid_argument("Stale operating settings");
    OperatingSettings settings = pin.decode(payload);
    return settings;
}

/// @brief Validate operating routes.
/// @details Require a known drainage cell and reserve each operating identity.
/// @param settings Input settings.
/// @tparam ReserveFn Callable for reserve.
/// @param reserve Input reserve.
template <typename ReserveFn>
static void validateOperatingRoutes(const OperatingSettings& settings, const ReserveFn& reserve)
{
    auto requireCell = [&](Id id) {
        if (!settings.field)
            throw std::invalid_argument("Missing operating flood field");
        try {
            settings.field->destination(id);
        } catch (const std::out_of_range&) {
            throw std::invalid_argument("Unknown operating flood cell");
        }
    };
    for (const auto& [id, inlet] : settings.devices.inlets) {
        reserve(id);
        if (inlet.cell)
            requireCell(*inlet.cell);
    }
    for (const auto& [id, route] : settings.devices.returns) {
        reserve(id);
        requireCell(route.cell);
    }
    for (const auto& [id, outlet] : settings.devices.outlets)
        reserve(id);
}

/// @brief Validate operating stages.
/// @details Check converter endpoints and require complete treatment settings.
/// @param assembly Input assembly.
/// @tparam ReserveFn Callable for reserve.
/// @param reserve Input reserve.
/// @param settings Input settings.
template <typename ReserveFn>
static void validateOperatingStages(
    const AssemblySnapshot& assembly, const ReserveFn& reserve, const OperatingSettings& settings)
{
    size_t converters = 0;
    for (const auto& [name, binding] : assembly->bindings) {
        reserve(binding.id);
        if (binding.kind != AssemblyKind::Converter)
            continue;
        ++converters;
        const AssemblyJoin& join                        = assembly->joins.at(name);
        decltype(settings.devices.stages.begin()) stage = settings.devices.stages.find(binding.id);
        if ((stage == settings.devices.stages.end()) || (stage->second.from != assembly->bindings.at(join.from).id)
            || (stage->second.to != assembly->bindings.at(join.to).id))
            throw std::invalid_argument("Invalid converter binding");
    }
    if ((converters != settings.devices.stages.size())
        || ((static_cast<bool>(converters) || !settings.devices.outlets.empty()) && !settings.plan.works))
        throw std::invalid_argument("Incomplete works policy");
}

void OperatingStore::install(
    std::string bytes, AssemblySnapshot assembly, const ProfilePin& pin, const BaseIdentities& base)
{
    OperatingSettings settings = decodeOperatingSettings(pin, bytes, assembly);
    std::set<Id> assigned;
    auto reserve = [&](Id id) {
        if (!static_cast<bool>(id) || base.graph.contains(id) || base.scene.contains(id) || !assigned.insert(id).second)
            throw std::invalid_argument("Reserved operating identity");
    };
    validateOperatingRoutes(settings, reserve);
    validateOperatingStages(assembly, reserve, settings);
    HydraulicNetwork network(
        assembly->evidence->graph, std::move(settings.heads), std::move(settings.pipes), std::move(settings.devices));
    WaterOperation opening(std::move(network), std::move(settings.plan), std::move(settings.field));
    m_current = std::make_shared<const InstalledOperation>(std::move(assembly), std::move(bytes), std::move(opening));
}

OperatingPlay::OperatingPlay(OperatingSnapshot installed)
    : m_installed(std::move(installed))
{
    if (!m_installed)
        throw std::invalid_argument("Missing operating installation");
    restart();
}

void OperatingPlay::stop()
{
    m_live.reset();
    m_snapshot.reset();
}

void OperatingPlay::restart()
{
    static std::atomic_uint64_t next { 0 };
    auto fresh = std::make_unique<WaterOperation>(m_installed->opening);
    m_session  = std::to_string(++next);
    m_live     = std::move(fresh);
    m_snapshot.reset();
    m_paused = false;
}

const WaterOperation& OperatingPlay::operation() const
{
    if (!m_live)
        throw std::logic_error("Play stopped");
    return *m_live;
}

void OperatingPlay::step(const OperationInput& input)
{
    if (!m_live)
        throw std::logic_error("Play stopped");
    if (m_paused)
        return;
    m_live->step(input);
    m_snapshot.reset();
}

InspectionFrame OperatingPlay::frame(const OperatingSnapshot& current) const
{
    if (!m_live || current != m_installed || !static_cast<bool>(m_live->last().ticks))
        return { };
    if (!m_snapshot)
        m_snapshot = m_live->network().snapshot();
    return { current->assembly->evidence, m_session, m_snapshot };
}

SourceObservation OperatingStore::original(
    const FieldKey& key, std::string_view dataset, std::string_view feature) const
{
    if (m_current)
        for (const SourceObservation& source : m_current->assembly->evidence->plan.observations)
            if ((source.key == key) && (source.dataset == dataset) && (source.feature == feature))
                return source;
    throw std::invalid_argument("Unknown observation");
}

EvidenceTrace OperatingStore::generated(const FieldKey& key, AssemblyKind kind, const OperatingPlay& play) const
{
    if (!m_current || !m_current->assembly->bindings.contains(key.asset))
        throw std::invalid_argument("Unknown asset");
    const AssetBinding& binding = m_current->assembly->bindings.at(key.asset);
    if (binding.kind != kind)
        throw std::invalid_argument("Wrong asset kind");
    return selectEvidence(m_current->assembly->evidence, { { binding.id, { key.asset, binding.service } } }, key.field,
        { }, play.frame(m_current))
        .at(binding.id);
}

std::optional<SimulatedValue> OperatingStore::reading(const EvidenceTrace& trace, const OperatingPlay& play) const
{
    return trace.current(play.frame(m_current)) ? trace.reading : std::nullopt;
}
}
