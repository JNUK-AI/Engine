#include "GenerationInternal.h"
#include <charconv>
#include <iomanip>
#include <orion/Assembly.h>
#include <sstream>

namespace orion {
namespace {
    /// @brief Reject an invalid assembly.
    /// @details Never modifies the published candidate.
    /// @param valid Required invariant.
    /// @param message Diagnostic on failure.
    void require(bool valid, const std::string& message)
    {
        if (!valid)
            throw std::invalid_argument(message);
    }

    /// @brief Check study cycles.
    /// @details Consume dependencies starting at studies without parents.
    /// @param ready Updated ready.
    /// @param children Updated children.
    /// @param pending Updated pending.
    /// @param studies Input studies.
    static void checkStudyCycles(std::vector<std::string>& ready, std::map<std::string, std::vector<std::string>>& children, std::map<std::string, size_t>& pending, const std::vector<AssemblyStudy>& studies)
    {
        for (size_t i = 0; i < ready.size(); ++i)
            for (const std::string& child : children[ready[i]])
                if (--pending.at(child) == 0)
                    ready.push_back(child);
        require(ready.size() == studies.size(), "Cyclic study dependencies");
    }

    /// @brief Validate study metadata.
    /// @details Reject stale digests, incompatible coordinates and restricted inputs.
    /// @param pins Input pins.
    /// @param key Lookup key for the current record.
    /// @param study Study inputs and evaluation criteria.
    /// @param rule Input rule.
    /// @param policy Rules governing the current study.
    static void validateStudyMetadata(const std::map<std::string, std::string>& pins, const std::string& key, const AssemblyStudy& study, const StudyRule& rule, const AssemblyPolicy& policy)
    {
        require(generationDigest(study.bytes) == pins.at(key) && study.parents.size() == rule.parents.size(), "Stale study " + key);
        require(!rule.schema.empty() && study.schema == rule.schema && study.frame == policy.frame && study.units == policy.units && study.version == policy.version, "Incompatible study " + key);
        require(study.privateInput == rule.privateInput && (!study.privateInput || policy.allowPrivate), "Restricted study " + key);
    }

    /// @brief Check the complete study graph before decoding assets.
    /// @details Remove roots iteratively so deep dependency chains cannot exhaust the call stack.
    /// @param studies Submitted payloads.
    /// @param policy Independent pins.
    void validateStudies(const std::vector<AssemblyStudy>& studies, const AssemblyPolicy& policy)
    {
        const std::map<std::string, std::string>& pins = policy.generation.expected.inputDigests;
        require(!studies.empty() && studies.size() == pins.size() && pins.size() == policy.studies.size(), "Incomplete study set");
        require(!policy.frame.empty() && !policy.units.empty() && !policy.version.empty(), "Missing assembly context");
        std::map<std::string, size_t> pending;
        std::map<std::string, std::vector<std::string>> children;
        std::vector<std::string> ready;
        for (const AssemblyStudy& study : studies) {
            const std::string& key = study.key;
            require(policy.studies.contains(key) && pins.contains(key) && pending.emplace(key, study.parents.size()).second, "Unexpected or duplicate study " + key);
            const StudyRule& rule = policy.studies.at(key);
            validateStudyMetadata(pins, key, study, rule, policy);
            for (const auto& [parent, digest] : study.parents) {
                require(rule.parents.contains(parent) && pins.contains(parent) && pins.at(parent) == digest, "Unpinned parent of " + key);
                children[parent].push_back(key);
            }
            if (study.parents.empty())
                ready.push_back(key);
        }
        checkStudyCycles(ready, children, pending, studies);
    }

    /// @brief Collect assembly ports.
    /// @details Register each service endpoint with its source study.
    /// @param study Study inputs and evaluation criteria.
    /// @param run Updated run.
    /// @param plan Configuration and topology for this operation.
    static void collectAssemblyPorts(const AssemblyStudy& study, OperatingCandidate& run, GenerationPlan& plan)
    {
        for (const auto& [name, port] : study.ports) {
            require(!name.empty() && !port.port.service.empty() && (port.inlet || port.outlet) && run.bindings.emplace(name, AssetBinding { 0, AssemblyKind::Port, port.port.service, study.key }).second, "Invalid or duplicate port " + name);
            run.ports.emplace(name, port);
            plan.ports.emplace(name, port.port);
        }
    }

    /// @brief Collect disjoint definitions.
    /// @details Only direct observations may introduce a surveyed field.
    /// @param study Consumed adapter output.
    /// @param run Candidate under construction.
    /// @param plan Evidence for generation validation.
    void collect(AssemblyStudy& study, OperatingCandidate& run, GenerationPlan& plan)
    {
        run.privateInput |= study.privateInput;
        for (SourceObservation& observation : study.observations) {
            require(run.studies.at(study.key).survey && observation.dataset == study.key, "Unauthorised observation in " + study.key);
            plan.observations.push_back(std::move(observation));
        }
        for (auto& [key, field] : study.fields) {
            require(field.basis != EvidenceClass::Surveyed && run.owners.emplace(key, study.key).second, "Invalid field selection for " + key.asset);
            plan.fields.emplace(key, std::move(field));
        }
        collectAssemblyPorts(study, run, plan);
        for (const auto& [name, join] : study.joins) {
            AssemblyKind kind = join.recipe.empty() ? AssemblyKind::Pipe : AssemblyKind::Converter;
            require(!name.empty() && run.bindings.emplace(name, AssetBinding { 0, kind, { }, study.key }).second, "Invalid or duplicate join " + name);
            run.joins.emplace(name, join);
        }
        for (const AssemblyDecision& decision : study.decisions)
            require(run.decisions.emplace(decision.key, decision).second, "Duplicate service decision");
    }

    /// @brief Check join direction.
    /// @details Check both endpoints when reverse flow is permitted.
    /// @param a First operand.
    /// @param b Second operand.
    /// @param join Input join.
    /// @param name Input name.
    static void checkJoinDirection(const AssemblyPort& a, const AssemblyPort& b, const AssemblyJoin& join, const std::string& name)
    {
        require(a.outlet && b.inlet && (!join.reversible || (a.inlet && b.outlet)), "Invalid direction for " + name);
    }

    /// @brief Validate converter.
    /// @details Require a one way recipe matching both fluid classes.
    /// @param policy Rules governing the current study.
    /// @param join Input join.
    /// @param input Values supplied for the current operation.
    /// @param output Destination for the computed values.
    /// @param name Input name.
    static void validateConverter(const AssemblyPolicy& policy, const AssemblyJoin& join, const std::string& input, const std::string& output, const std::string& name)
    {
        decltype(policy.recipes.begin()) recipe = policy.recipes.find(join.recipe);
        require(!join.reversible && input != output && recipe != policy.recipes.end() && recipe->second.first == input && recipe->second.second == output, "Invalid converter " + name);
    }

    /// @brief Validate joins and separate conversion from transport.
    /// @details Only ordinary pipes enter the generation graph.
    /// @param run Staged bindings and ports.
    /// @param plan Ordinary topology destination.
    /// @param policy Allowed recipes.
    void connect(OperatingCandidate& run, GenerationPlan& plan, const AssemblyPolicy& policy)
    {
        for (auto& [name, join] : run.joins) {
            require(join.from != join.to && run.ports.contains(join.from) && run.ports.contains(join.to), "Unresolved join " + name);
            const AssemblyPort& a = run.ports.at(join.from);
            const AssemblyPort& b = run.ports.at(join.to);
            checkJoinDirection(a, b, join, name);
            run.bindings.at(name).service = a.port.service;
            const std::string& input = a.port.fluid.empty() ? a.port.service : a.port.fluid;
            const std::string& output = b.port.fluid.empty() ? b.port.service : b.port.fluid;
            if (join.recipe.empty()) {
                require(input == output && a.port.service == b.port.service, "Incompatible pipe " + name);
                if (join.reversible && join.to < join.from)
                    std::swap(join.from, join.to);
                plan.pipes.emplace(name, GeneratedPipe { join.from, join.to, join.reversible });
            } else {
                validateConverter(policy, join, input, output, name);
            }
        }
    }

    /// @brief Resolve typed identities in lexical asset order.
    /// @details Probe through occupied IDs once, wrapping past the inclusive maximum.
    /// @param run Unpublished binding table.
    /// @param policy Namespace bounds and reservations.
    /// @return Identities for graph validation.
    std::map<std::string, Id> allocate(OperatingCandidate& run, const AssemblyPolicy& policy)
    {
        require(policy.highest != 0, "Empty assembly namespace");
        std::set<Id> used = policy.generation.reserved;
        std::map<std::string, Id> ids;
        for (auto& [key, binding] : run.bindings) {
            std::string hash = generationDigest(std::to_string(static_cast<int>(binding.kind)) + "/" + std::to_string(binding.service.size()) + "/" + binding.service + key);
            Id raw = 0;
            std::from_chars(hash.data(), hash.data() + 8, raw, 16);
            Id start = 1 + raw % policy.highest;
            Id id = start;
            while (!used.insert(id).second) {
                id = id == policy.highest ? 1 : id + 1;
                require(id != start, "Exhausted assembly namespace");
            }
            binding.id = id;
            ids.emplace(key, id);
        }
        return ids;
    }

    /// @brief Reconcile service outcomes and checked volumes.
    /// @details Check the entire service sum before adding to each nonnegative subtotal.
    /// @param run Complete register and decisions.
    void reconcile(OperatingCandidate& run)
    {
        require(run.requests.size() == run.decisions.size(), "Incomplete service inventory");
        std::map<std::string, Microlitres> volumes;
        for (const auto& [key, amount] : run.requests) {
            require(!key.consumer.empty() && !key.service.empty() && run.decisions.contains(key), "Missing service decision");
            const AssemblyDecision& decision = run.decisions.at(key);
            if (decision.disposition == Disposition::Commissioned)
                require(decision.reason.empty() && run.ports.contains(decision.port) && run.ports.at(decision.port).port.service == key.service, "Invalid commissioned port");
            else
                require((decision.disposition == Disposition::Unresolved || decision.disposition == Disposition::Excluded) && decision.port.empty() && !decision.reason.empty(), "Invalid service exception");
            AssemblyTotals& totals = run.totals[{ key.service, decision.disposition }];
            ++totals.count;
            if (!amount) {
                ++totals.unknown;
                continue;
            }
            require(*amount >= 0, "Negative service quantity");
            Microlitres& volume = volumes[key.service];
            if (*amount > std::numeric_limits<Microlitres>::max() - volume)
                throw std::overflow_error("Service quantity overflow");
            volume += *amount;
            totals.known += *amount;
        }
    }

    /// @brief Bind assembly metadata to canonical evidence.
    /// @details Parent digests already appear in the exact manifest. Totals follow from ordered requests.
    /// @param run Validated candidate receiving bytes and digest.
    /// @param policy Common measurement and revision context.
    void encode(OperatingCandidate& run, const AssemblyPolicy& policy)
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out << "ORION-ASSEMBLY 1 " << std::quoted(policy.frame) << ' ' << std::quoted(policy.units) << ' ' << std::quoted(policy.version) << '\n';
        for (const auto& [name, rule] : run.studies) {
            out << "study " << std::quoted(name) << ' ' << std::quoted(rule.schema) << ' ' << rule.survey << ' ' << rule.privateInput << ' ' << rule.parents.size();
            for (const std::string& parent : rule.parents)
                out << ' ' << std::quoted(parent);
            out << '\n';
        }
        for (const auto& [field, owner] : run.owners)
            out << "owner " << std::quoted(field.asset) << ' ' << std::quoted(field.field) << ' ' << std::quoted(owner) << '\n';
        for (const auto& [name, binding] : run.bindings)
            out << "asset " << std::quoted(name) << ' ' << binding.id << ' ' << static_cast<int>(binding.kind) << ' ' << std::quoted(binding.service) << ' ' << std::quoted(binding.study) << '\n';
        for (const auto& [name, port] : run.ports)
            out << "direction " << std::quoted(name) << ' ' << port.inlet << ' ' << port.outlet << '\n';
        for (const auto& [name, join] : run.joins)
            if (!join.recipe.empty())
                out << "convert " << std::quoted(name) << ' ' << std::quoted(join.from) << ' ' << std::quoted(join.to) << ' ' << std::quoted(join.recipe) << '\n';
        for (const auto& [key, decision] : run.decisions)
            out << "decision " << std::quoted(key.consumer) << ' ' << std::quoted(key.service) << ' ' << static_cast<int>(decision.disposition) << ' ' << std::quoted(decision.port) << ' ' << std::quoted(decision.reason) << ' ' << run.requests.at(key).value_or(-1) << '\n';
        out << run.evidence->bytes;
        run.bytes = std::move(out).str();
        run.digest = generationDigest(run.bytes);
    }
}

void AssemblyStore::publish(AssemblyPlan plan, const AssemblyPolicy& policy)
{
    validateStudies(plan.studies, policy);
    auto run = std::make_shared<OperatingCandidate>();
    run->studies = policy.studies;
    run->requests = std::move(plan.requests);
    GenerationPlan evidence;
    evidence.manifest = policy.generation.expected;
    for (AssemblyStudy& study : plan.studies)
        collect(study, *run, evidence);
    connect(*run, evidence, policy);
    reconcile(*run);
    auto generation = std::make_shared<GenerationRun>(prepareGeneration(std::move(evidence), policy.generation, allocate(*run, policy)));
    encodeGeneration(*generation);
    run->evidence = std::move(generation);
    encode(*run, policy);
    m_current = std::move(run);
}
}
