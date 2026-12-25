#include "GenerationInternal.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <openssl/evp.h>
#include <stdexcept>
#include <tuple>

namespace orion {
namespace {
/// @brief Reject an invalid candidate.
/// @details The caller discards all staged mutations on exception.
/// @param valid Required condition.
/// @param message Reason for rejection.
void check(bool valid, const std::string& message)
{
    if (!valid)
        throw std::invalid_argument(message);
}

/// @brief Check the canonical SHA-256 representation.
/// @details Input equality is checked independently against the project policy.
/// @param value Expected lowercase hex.
/// @return True for exactly 64 hex digits.
bool digestFormat(const std::string& value)
{
    return (value.size() == 64) && (value.find_first_not_of("0123456789abcdef") == std::string::npos);
}

/// @brief Resolve a declared field type.
/// @details Unknown fields cannot introduce their own units.
/// @param policy Trusted schema.
/// @param key Project attribute.
/// @return Borrowed field rule.
const FieldRule& ruleFor(const GenerationPolicy& policy, const FieldKey& key)
{
    decltype(policy.fields.begin()) it = policy.fields.find(key.field);
    check(!key.asset.empty() && !key.field.empty() && it != policy.fields.end(),
        "Undeclared generation field " + key.field);
    return it->second;
}

/// @brief Validate geometry measurement.
/// @details Require a nonempty path of finite points.
/// @param value Input value.
/// @param rule Input rule.
/// @param units Input units.
static void validateGeometryMeasurement(const FieldValue& value, const FieldRule& rule, const std::string& units)
{
    const GeometryPath* path = std::get_if<GeometryPath>(&value);
    check(static_cast<bool>(path) && !path->empty() && (rule.kind == FieldKind::Geometry) && (units == "m"),
        "Invalid generation geometry");
    for (const glm::dvec3& point : *path)
        check(std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z), "Nonfinite generation point");
}

/// @brief Validate a selected value or one original alternative.
/// @details No unit conversions or implicit numeric parsing occur.
/// @param rule Field declaration.
/// @param value Label, number or geometry.
/// @param units Declared unit token.
void measure(const FieldRule& rule, const FieldValue& value, const std::string& units)
{
    check((units == rule.units) && !units.empty(), "Invalid generation units");
    const double* number     = std::get_if<double>(&value);
    const std::string* label = std::get_if<std::string>(&value);
    if (number != nullptr) {
        check((rule.kind == FieldKind::Number) && std::isfinite(*number) && (*number >= rule.minimum)
                && (*number <= rule.maximum),
            "Invalid generation measurement");
    } else if (label != nullptr) {
        check((rule.kind == FieldKind::Text) && !label->empty(), "Invalid generation label");
    } else {
        validateGeometryMeasurement(value, rule, units);
    }
}

/// @brief Validate source metadata and compare one observation against group state.
/// @details Throws when source metadata is missing, duplicated or incompatible with the policy rule.
struct GroupCheck {
    const GenerationPolicy& policy; ///< Generation policy holding field rules.
    const GenerationPlan& plan; ///< Generation plan providing input digests.
    const std::vector<SourceObservation>::const_iterator& first; ///< First observation in the group.
    const AttributeEvidence& selected; ///< Current selected evidence value.
    bool& conflict; ///< Flag set when any observation differs from first.
    bool& matches; ///< Flag set when any observation matches selected.
};

/// @brief Validate one source observation and update conflict/match flags.
/// @details Throws when source metadata is missing, duplicated or incompatible with the policy rule.
/// @param check Borrowed group context and output flags.
/// @param last Iterator to the observation under check.
static void checkObservationGroupItem(GroupCheck& check, const std::vector<SourceObservation>::const_iterator& last)
{
    auto key = [](const SourceObservation& item) { return std::tie(item.key, item.dataset, item.feature); };
    orion::check(!last->feature.empty() && check.plan.manifest.inputDigests.contains(last->dataset),
        "Unknown generation source");
    orion::check((last == check.first) || key(*last) != key(*std::prev(last)), "Duplicate observation identity");
    measure(ruleFor(check.policy, last->key), last->value, last->units);
    check.conflict = check.conflict || (last->value != check.first->value);
    check.matches  = check.matches || (last->value == check.selected.value);
}

/// @brief Resolve direct evidence before validating derived data.
/// @details Group by semantic attribute and preserve source order within each recorded path.
/// @param run Unpublished graph and review set.
/// @param policy Expected input names and field declarations.
void observations(GenerationRun& run, const GenerationPolicy& policy)
{
    GenerationPlan& plan = run.plan;
    auto key             = [](const SourceObservation& item) { return std::tie(item.key, item.dataset, item.feature); };
    std::ranges::sort(plan.observations, { }, key);
    for (decltype(plan.observations.begin()) first = plan.observations.begin(); first != plan.observations.end();) {
        AttributeEvidence& selected = plan.fields[first->key];
        bool conflict               = false;
        bool matches                = false;
        decltype(first) last        = first;
        GroupCheck ctx { policy, plan, first, selected, conflict, matches };
        while (last != plan.observations.end() && (last->key == first->key)) {
            checkObservationGroupItem(ctx, last);
            ++last;
        }
        if (selected.basis) {
            check((selected.basis == EvidenceClass::Surveyed) && matches, "Selection differs from source observations");
        } else {
            check(std::holds_alternative<std::monostate>(selected.value) && selected.method.empty()
                    && selected.parents.empty() && selected.units.empty(),
                "Invalid unknown selection");
            if (conflict)
                run.review.insert(first->key);
            else
                selected = { first->value, first->units, EvidenceClass::Surveyed };
        }
        first = last;
    }
}

/// @brief Validate evidence basis.
/// @details Distinguish direct observations from assumptions and versioned derivations.
/// @param field Input field.
/// @param observed Input observed.
/// @param key Lookup key for the current record.
static void validateEvidenceBasis(
    const AttributeEvidence& field, const std::set<FieldKey>& observed, const FieldKey& key)
{
    switch (*field.basis) {
    case EvidenceClass::Surveyed:
        check(observed.contains(key) && field.parents.empty() && field.method.empty(),
            "Missing direct field observation");
        break;
    case EvidenceClass::Assumed:
        check(!field.method.empty() && field.parents.empty(), "Missing assumption profile or unexpected parents");
        break;
    case EvidenceClass::Derived:
    case EvidenceClass::Inferred: {
        size_t split = field.method.rfind('/');
        check(
            (split != std::string::npos) && (split > 0) && (split + 1 < field.method.size()) && !field.parents.empty(),
            "Missing rule version or generation inputs");
        break;
    }
    default:
        throw std::invalid_argument("Unknown evidence class");
    }
}

/// @brief Reject generation cycles.
/// @details Resolve parent dependencies starting at independent fields.
/// @param ready Updated ready.
/// @param children Input children.
/// @param remaining Updated remaining.
/// @param plan Configuration and topology for this operation.
static void rejectGenerationCycles(std::vector<FieldKey>& ready,
    const std::map<FieldKey, std::vector<FieldKey>>& children, std::map<FieldKey, size_t>& remaining,
    const GenerationPlan& plan)
{
    for (size_t i = 0; i < ready.size(); ++i) {
        decltype(children.begin()) it = children.find(ready[i]);
        if (it != children.end()) {
            for (const FieldKey& child : it->second)
                if (--remaining.at(child) == 0)
                    ready.push_back(child);
        }
    }
    check(ready.size() == plan.fields.size(), "Cyclic generation lineage");
}

/// @brief Validate each evidence chain without recursion.
/// @details Process roots first. An unvisited remainder is cyclic.
/// @param plan Candidate with observations already resolved.
/// @param policy Independent field declarations.
void lineage(GenerationPlan& plan, const GenerationPolicy& policy)
{
    std::set<FieldKey> observed;
    for (const SourceObservation& item : plan.observations)
        observed.insert(item.key);
    std::map<FieldKey, std::vector<FieldKey>> children;
    std::map<FieldKey, size_t> remaining;
    std::vector<FieldKey> ready;
    for (auto& [key, field] : plan.fields) {
        const FieldRule& rule = ruleFor(policy, key);
        if (!field.basis)
            check(std::holds_alternative<std::monostate>(field.value) && field.units.empty() && field.method.empty()
                    && field.parents.empty(),
                "Unsupported unknown attribute");
        else {
            measure(rule, field.value, field.units);
            validateEvidenceBasis(field, observed, key);
        }
        std::ranges::sort(field.parents);
        check(std::ranges::adjacent_find(field.parents) == field.parents.end(), "Duplicate generation parent");
        for (const FieldKey& parent : field.parents) {
            decltype(plan.fields.begin()) it = plan.fields.find(parent);
            check((it != plan.fields.end()) && it->second.basis.has_value(),
                "Unknown generation parent " + parent.asset + "/" + parent.field);
            children[parent].push_back(key);
        }
        if (field.parents.empty())
            ready.push_back(key);
        else
            remaining.emplace(key, field.parents.size());
    }
    rejectGenerationCycles(ready, children, remaining, plan);
}

/// @brief Resolve mandatory graph geometry.
/// @details Reject conflicts and absent or non-geometric attributes.
/// @param plan Staged canonical records.
/// @param key Position or route key.
/// @return Geometry borrowed from the plan.
AttributeEvidence& geometry(GenerationPlan& plan, const FieldKey& key)
{
    decltype(plan.fields.begin()) it = plan.fields.find(key);
    check(it != plan.fields.end() && std::holds_alternative<GeometryPath>(it->second.value),
        "Missing geometry for " + key.asset);
    return it->second;
}

/// @brief Assign generation id.
/// @details Allocate a stable identifier and reject collisions before recording the binding.
/// @param bindings Input bindings.
/// @param name Input name.
/// @param reserved Updated reserved.
/// @param run Updated run.
/// @return Reserved generation identifier.
static Id assignGenerationId(
    const std::map<std::string, Id>& bindings, const std::string& name, std::set<Id>& reserved, GenerationRun& run)
{
    Id id = 0;
    if (!bindings.empty())
        id = bindings.at(name);
    else {
        std::string hash = generationDigest(name);
        std::from_chars(hash.data(), hash.data() + 8, id, 16);
    }
    check(static_cast<bool>(id) && reserved.insert(id).second, "Generation identity collision for " + name);
    run.ids.emplace(name, id);
    return id;
}

/// @brief Bind semantic graph identities and validate topology.
/// @details Canonicalise reversible orientation independently of observed path order.
/// @param run Unpublished run with validated fields.
/// @param reserved Existing project identities unavailable for generation.
/// @param bindings Optional typed IDs supplied by assembly.
void topology(GenerationRun& run, std::set<Id> reserved, const std::map<std::string, Id>& bindings)
{
    GenerationPlan& plan = run.plan;
    auto identify        = [&](const std::string& name) { return assignGenerationId(bindings, name, reserved, run); };
    std::map<std::string, glm::dvec3> positions;
    for (const auto& [name, port] : plan.ports) {
        const GeometryPath& point = std::get<GeometryPath>(geometry(plan, { name, "position" }).value);
        check(point.size() == 1, "Expected one generation position");
        positions.emplace(name, point.front());
        run.graph.nodes.push_back(
            { identify(name), point.front(), port.service, port.initial, port.capacity, port.fluid });
    }
    for (auto& [name, pipe] : plan.pipes) {
        check(positions.contains(pipe.from) && positions.contains(pipe.to) && pipe.from != pipe.to,
            "Unresolved generated pipe endpoints");
        AttributeEvidence& record = geometry(plan, { name, "route" });
        GeometryPath path         = std::get<GeometryPath>(record.value);
        check(path.size() >= 2, "Incomplete generated route");
        if (pipe.reversible) {
            if (pipe.to < pipe.from)
                std::swap(pipe.from, pipe.to);
            // Co-located, distinct ports can still have a nonzero route.
            auto less = [](const glm::dvec3& a, const glm::dvec3& b) {
                return std::tie(a.x, a.y, a.z) < std::tie(b.x, b.y, b.z);
            };
            bool reverseLoop = (path.front() == path.back())
                && std::lexicographical_compare(path.rbegin(), path.rend(), path.begin(), path.end(), less);
            if ((path.front() != positions.at(pipe.from)) || reverseLoop)
                std::ranges::reverse(path);
            if (record.basis != EvidenceClass::Surveyed)
                record.value = path;
        }
        check((path.front() == positions.at(pipe.from)) && (path.back() == positions.at(pipe.to)),
            "Generated route misses endpoint");
        run.graph.links.push_back({ identify(name), run.ids.at(pipe.from), run.ids.at(pipe.to),
            GeometryPath(path.begin() + 1, path.end() - 1), pipe.reversible });
    }
    static_cast<void>(UtilityNetwork(run.graph));
}
}

std::string generationDigest(std::string_view bytes)
{
    std::array<unsigned char, 32> digest { };
    unsigned length = 0;
    if (!static_cast<bool>(EVP_Digest(bytes.data(), bytes.size(), digest.data(), &length, EVP_sha256(), nullptr))
        || (length != digest.size()))
        throw std::runtime_error("Cannot digest generation input");
    constexpr std::string_view digits = "0123456789abcdef";
    std::string result;
    result.reserve(64);
    for (unsigned char byte : digest) {
        const unsigned value = static_cast<unsigned>(byte);
        result += digits[value >> 4u];
        result += digits[value & 15u];
    }
    return result;
}

GenerationRun prepareGeneration(
    GenerationPlan plan, const GenerationPolicy& policy, const std::map<std::string, Id>& bindings)
{
    const GenerationManifest& manifest = plan.manifest;
    check((manifest.schema == 1) && !manifest.generator.empty() && !manifest.inputDigests.empty()
            && digestFormat(manifest.profileDigest) && (manifest == policy.expected),
        "Unexpected generation manifest");
    for (const auto& [key, digest] : manifest.inputDigests)
        check(!key.empty() && digestFormat(digest), "Invalid generation input digest");
    for (const auto& [key, rule] : policy.fields)
        check(!key.empty() && !rule.units.empty() && std::isfinite(rule.minimum) && std::isfinite(rule.maximum)
                && (rule.minimum <= rule.maximum),
            "Invalid generation field rule");
    GenerationRun run;
    run.plan = std::move(plan);
    observations(run, policy);
    lineage(run.plan, policy);
    topology(run, policy.reserved, bindings);
    return run;
}

std::set<FieldKey> GenerationRun::ancestors(const FieldKey& key) const
{
    std::set<FieldKey> result;
    std::vector<FieldKey> pending { key };
    while (!pending.empty()) {
        const AttributeEvidence& field = plan.fields.at(pending.back());
        pending.pop_back();
        for (const FieldKey& parent : field.parents)
            if (result.insert(parent).second)
                pending.push_back(parent);
    }
    return result;
}
}
