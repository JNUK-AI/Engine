#include "WaterInterval.h"
#include <orion/Continuity.h>
#include <stdexcept>

namespace orion {
/// @brief Retain the validated installation.
/// @details Every start shares the same immutable opening until its first tick.
struct ContinuousOpening {
    ContinuousPlan plan; ///< Original declarations for commissioning.
    std::string digest; ///< Approved reconstruction identity.
    RebuildManifest pins; ///< Local metadata for evidence inspection.
    GenerationSnapshot evidence; ///< Retained observations and field ancestry.
    std::map<FieldKey, std::vector<std::string>> alternatives; ///< Alternative inferred choices.
    std::map<FieldKey, Id> readings; ///< Field to store bindings.
    std::set<Id> stormPorts; ///< Storm inventory keys.
    std::shared_ptr<const ContinuousState> initial; ///< Restart state shared by all readers.
};

namespace {
    /// @brief Enforce an integration invariant.
    /// @details Rejects the provisional operation with invalid_argument.
    /// @param valid Required condition.
    /// @param reason Error diagnostic.
    void require(bool valid, const char* reason)
    {
        if (!valid)
            throw std::invalid_argument(reason);
    }
    /// @brief Encode a canonical field including arbitrary embedded separators.
    /// @details Decimal byte lengths delimit opaque strings.
    /// @param bytes Destination.
    /// @param value Exact input.
    void append(std::string& bytes, std::string_view value)
    {
        bytes += std::to_string(value.size());
        bytes += ':';
        bytes += value;
    }
    /// @brief Project validated provenance onto the existing redistribution graph.
    /// @details Private acquisition paths never become public instructions.
    /// @param pins Full local declarations.
    /// @param expected Trusted reconstruction digest.
    /// @return Independent copy for offline verification.
    SourceManifest sources(const RebuildManifest& pins, std::string_view expected)
    {
        require(rebuildDigest(pins) == expected, "Unapproved reconstruction");
        SourceManifest result;
        for (const auto& [key, pin] : pins) {
            DistributionRecord& r = result[key];
            r.digest = pin.digest;
            r.redistribute = pin.redistribute;
            if (pin.instructionsCleared)
                r.publicInstructions = pin.instructions;
            for (const auto& [parent, digest] : pin.parents)
                r.parents.insert(parent);
        }
        return result;
    }
    /// @brief Check each decoded root against its pinned source.
    /// @details A common grid label and 60 Hz are mandatory.
    /// @param plan Candidate to join.
    /// @param pins Verified input graph.
    void revisions(const ContinuousPlan& plan, const RebuildManifest& pins)
    {
        std::set<std::string> keys { "supply", "foul", "surface", "treatment" };
        if (!plan.transfer.mains.empty())
            keys.insert("transfer");
        require(plan.frequency == 60 && plan.revisions.size() == keys.size(), "Invalid continuous clock or revision set");
        for (const std::string& key : keys) {
            require(pins.contains(key) && plan.revisions.contains(key) && pins.at(key).digest == plan.revisions.at(key) && pins.at(key).frame == plan.frame, "Stale continuous component");
        }
        const GenerationManifest& manifest = plan.evidence.manifest;
        require(pins.contains("policy") && manifest.profileDigest == pins.at("policy").digest, "Unpinned continuous profile");
        for (const auto& [key, digest] : manifest.inputDigests)
            require(pins.contains(key) && digest == pins.at(key).digest, "Unpinned field input");
    }

    /// @brief Register transfer feeds.
    /// @details Check station classes and replace direct feeds with transfer handoffs.
    /// @param plan Configuration and topology for this operation.
    /// @param a Sewer class assignments.
    /// @tparam OwnFn Callable for own.
    /// @param own Input own.
    /// @param owners Updated owners.
    /// @param feeds Updated feeds.
    template <typename OwnFn>
    static void registerTransferFeeds(const ContinuousPlan& plan, const SewerClasses& a, const OwnFn& own, std::set<Id>& owners, std::map<Id, std::string>& feeds)
    {
        if (!plan.transfer.mains.empty()) {
            const CollectionPlan& pumps = plan.transfer.stations;
            const SewerClasses& classes = pumps.network.classes;
            require(classes.foul == a.foul && classes.combined == a.combined && classes.surface == a.surface, "Inconsistent transfer classes");
            for (const auto& [id, origin] : pumps.origins)
                own(origin.store);
            for (const auto& [id, main] : plan.transfer.mains)
                require(owners.insert(id).second, "Duplicate pipeline stock");
            feeds.clear();
            for (const auto& [key, id] : plan.transfer.handoffs) {
                require(pumps.origins.contains(id), "Missing station");
                feeds[key] = pumps.origins.at(id).store.fluidClass();
            }
        }
    }

    /// @brief Verify collector terminals.
    /// @details Match terminal classes and require every feed to have a collection path.
    /// @param feeds Updated feeds.
    /// @param c Collector network definition.
    static void verifyCollectorTerminals(std::map<Id, std::string>& feeds, const CollectionPlan& c)
    {
        require(feeds == c.network.terminals, "Unmatched treatment terminals");
        std::map<Id, Id> ends;
        for (const CollectorArc& arc : c.network.arcs)
            ends[arc.id] = arc.to;
        for (const auto& [id, origin] : c.origins) {
            require(!origin.path.empty() && ends.contains(origin.path.back()), "Missing terminal path");
            feeds.erase(ends.at(origin.path.back()));
        }
        require(feeds.empty(), "Unserved treatment feed");
    }

    /// @brief Check continuous readings.
    /// @details Match stock owners and distinct alternatives to their evidence.
    /// @param opening Input opening.
    /// @param owners Input owners.
    static void checkContinuousReadings(const ContinuousOpening& opening, const std::set<Id>& owners)
    {
        const std::map<FieldKey, AttributeEvidence>& fields = opening.evidence->plan.fields;
        for (const auto& [key, id] : opening.readings)
            require(fields.contains(key) && owners.contains(id), "Invalid stock reading");
        for (const auto& [key, choices] : opening.alternatives) {
            require(fields.contains(key) && fields.at(key).basis == EvidenceClass::Inferred, "Alternatives require inferred field");
            std::set<std::string> seen;
            for (const std::string& choice : choices)
                require(!choice.empty() && seen.insert(choice).second, "Invalid inference alternative");
        }
    }

    /// @brief Join registered services, sewer classes and typed intake ports.
    /// @details Every feed has one contributing terminal and every physical stock has one writer.
    /// @param plan Decoded opening.
    /// @param opening Validated evidence and requested stock readings.
    void join(const ContinuousPlan& plan, ContinuousOpening& opening)
    {
        const CollectionPlan& c = plan.foul.collection;
        const SewerClasses& a = c.network.classes;
        const SewerClasses& b = plan.surface.storm.classes;
        require(a.foul == b.foul && a.combined == b.combined && a.surface == b.surface, "Inconsistent sewer classes");
        require(plan.supply.network.sites.size() == plan.foul.routes.size(), "Incomplete service register");
        for (const auto& [id, site] : plan.supply.network.sites)
            require(plan.foul.routes.contains(id), "Missing return decision");
        std::set<Id> owners;
        const auto own = [&](const UtilityNode& store) {
            require(store.id && owners.insert(store.id).second, "Conflicting continuous stock owners");
        };
        for (const UtilityNode& store : plan.supply.network.graph.nodes)
            own(store);
        for (const auto& [id, origin] : c.origins)
            own(origin.store);
        for (const auto& [id, store] : plan.foul.surfaces)
            own(store);
        for (const UtilityNode& store : plan.surface.storm.ports) {
            own(store);
            opening.stormPorts.insert(store.id);
        }
        for (const UtilityNode& store : plan.treatment.stores)
            own(store);
        std::map<Id, std::string> feeds;
        for (const auto& [id, stage] : plan.treatment.stages) {
            require(stage.recipe.type.kind == ProcessKind::Wastewater, "Collection requires wastewater stages");
            feeds[stage.feed] = stage.recipe.type.feed;
        }
        registerTransferFeeds(plan, a, own, owners, feeds);
        verifyCollectorTerminals(feeds, c);
        checkContinuousReadings(opening, owners);
    }
    /// @brief Resolve a validated store ID to closing volume.
    /// @details Unique ownership makes lookup independent of spatial coincidence.
    /// @param frame Current committed frame.
    /// @param id Registered store.
    /// @return Whole microlitres.
    Microlitres stock(const ContinuousFrame& frame, Id id)
    {
        if (frame.supply.stock.contains(id))
            return frame.supply.stock.at(id);
        if (frame.foul.collection.balances.contains(id))
            return frame.foul.collection.balances.at(id).closing;
        if (frame.foul.surfaceStock.contains(id))
            return frame.foul.surfaceStock.at(id);
        if (frame.stormStocks.contains(id))
            return frame.stormStocks.at(id);
        if (frame.stock.contains(id))
            return frame.stock.at(id);
        if (frame.stations.balances.contains(id))
            return frame.stations.balances.at(id).closing;
        return frame.treatment.stock.at(id);
    }
}

std::string rebuildDigest(const RebuildManifest& pins)
{
    require(!pins.empty(), "Empty reconstruction");
    std::string bytes = "Orion/continuity/1";
    for (const auto& [key, pin] : pins) {
        require(!key.empty() && pin.digest.size() == 64 && pin.digest.find_first_not_of("0123456789abcdef") == std::string::npos, "Invalid reconstruction key or digest");
        append(bytes, key);
        for (const std::string* value : { &pin.digest, &pin.provider, &pin.retrieval, &pin.acquired, &pin.licence, &pin.attribution, &pin.frame, &pin.transformation, &pin.policy }) {
            require(!value->empty(), "Missing reconstruction metadata");
            append(bytes, *value);
        }
        append(bytes, pin.instructions);
        bytes += pin.redistribute ? '1' : '0';
        bytes += pin.instructionsCleared ? '1' : '0';
        append(bytes, std::to_string(pin.parents.size()));
        for (const auto& [parent, digest] : pin.parents) {
            require(pins.contains(parent) && pins.at(parent).digest == digest, "Stale reconstruction ancestor");
            append(bytes, parent);
            append(bytes, digest);
        }
    }
    return generationDigest(bytes);
}
SharedData shareRebuild(const RebuildManifest& pins, const Payloads& data, std::string_view expected)
{
    return shareOperatingData(sources(pins, expected), data);
}
void ContinuousStore::install(bool selected, const RebuildManifest& pins, const Payloads& data, std::string expected, const ContinuousDecoder& decode)
{
    require(selected && decode, "Continuous publication requires selection and reader");
    Payloads verified = recoverOperatingData(sources(pins, expected), data);
    ContinuousPlan plan = decode(verified);
    revisions(plan, pins);
    GenerationStore generation;
    generation.publish(plan.evidence, plan.policy);
    auto opening = std::make_shared<ContinuousOpening>();
    opening->digest = std::move(expected);
    opening->pins = pins;
    opening->evidence = generation.current();
    opening->alternatives = plan.alternatives;
    opening->readings = plan.readings;
    join(plan, *opening);
    opening->initial = std::make_shared<const ContinuousState>(SurfaceSession(plan.surface), PotableSession(plan.supply), FoulSession(plan.foul), TransferSession(plan.transfer, plan.treatment));
    opening->plan = std::move(plan);
    m_current = std::move(opening);
}
ContinuousPlay ContinuousStore::start() const
{
    if (!m_current)
        throw std::logic_error("No continuous installation");
    return ContinuousPlay(m_current);
}
std::string ContinuousStore::digest() const
{
    return m_current ? m_current->digest : std::string { };
}
ContinuousPlay::ContinuousPlay(std::shared_ptr<const ContinuousOpening> opening)
    : m_opening(std::move(opening))
    , m_state(m_opening->initial)
{
}
const ContinuousPlan& ContinuousPlay::plan() const { return m_opening->plan; }
const FloodField& ContinuousPlay::field() const { return m_state->surface.field(); }
void ContinuousPlay::restart()
{
    m_pending = { };
    m_retired = { };
    m_state = m_opening->initial;
    m_frame.reset();
    m_paused = false;
}
void ContinuousPlay::submit(ContinuousInput input)
{
    if (m_pending.valid() || m_paused)
        throw std::logic_error("Continuous session busy or paused");
    m_pending = std::async(std::launch::async, [opening = m_opening, state = m_state, input = std::move(input), retired = std::move(m_retired)]() mutable {
        // Reclaim large maps here, before allocating the next trial, outside the host poll.
        retired = { };
        ContinuousPlay trial(opening);
        trial.m_state = state;
        ContinuousSnapshot frame = trial.step(input);
        return std::pair { std::move(trial.m_state), std::move(frame) };
    });
}
void ContinuousPlay::submitSecond(std::function<std::vector<ContinuousInput>()> prepare, unsigned workers)
{
    if (m_pending.valid() || m_paused)
        throw std::logic_error("Continuous session busy or paused");
    require(prepare && workers && workers <= 8, "Invalid water interval configuration");
    if (!m_workers || m_workers->size() != workers)
        m_workers = std::make_shared<WaterWorkers>(workers);
    m_pending = std::async(std::launch::async, [pool = m_workers, opening = m_opening, state = m_state, build = std::move(prepare), retired = std::move(m_retired)]() mutable -> Interval {
        retired = { };
        std::vector<ContinuousInput> inputs = build();
        require(inputs.size() == 60, "Expected one second of water controls");
        auto trial = std::make_shared<ContinuousState>(*state);
        auto frame = std::make_shared<ContinuousFrame>();
        pool->run(*trial, inputs, *frame);
        frame->openingDigest = opening->digest;
        for (Id id : opening->stormPorts)
            frame->stormStocks[id] = trial->surface.stock(id);
        return { std::move(trial), std::move(frame) };
    });
}
bool ContinuousPlay::poll(bool wait)
{
    if (m_paused || !m_pending.valid() || (!wait && m_pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
        return false;
    auto [state, frame] = m_pending.get();
    m_retired = { std::move(m_state), std::move(m_frame) };
    m_state = std::move(state);
    m_frame = std::move(frame);
    return true;
}
ContinuousSnapshot ContinuousPlay::step(const ContinuousInput& input)
{
    if (m_pending.valid())
        throw std::logic_error("Continuous session busy");
    if (m_paused)
        return m_frame;
    require(input.weather.tick == input.treatment.tick && input.treatment.receipts.empty(), "Conflicting treatment clock or receipt writers");
    auto next = std::make_shared<ContinuousState>(*m_state);
    auto frame = std::make_shared<ContinuousFrame>();
    frame->tick = input.weather.tick;
    frame->openingDigest = m_opening->digest;
    frame->weather = next->surface.step(input.weather);
    for (Id id : m_opening->stormPorts)
        frame->stormStocks[id] = next->surface.stock(id);
    frame->supply = next->supply.step(input.supply);
    require(frame->supply.tick == frame->tick, "Uncommitted potable step");
    CollectionInput collection = next->transfer.bound(input.collection);
    FoulFrame preview = next->foul.preview(frame->supply, collection);
    static_cast<TransferFrame&>(*frame) = next->transfer.step(preview.collection, input.transfer, input.treatment);
    const std::map<Id, Microlitres>& accepted = preview.collection.received;
    require(!input.confirmations || *input.confirmations == accepted, "Conflicting terminal confirmations");
    frame->foul = next->foul.step(frame->supply, collection, accepted);
    m_state = std::move(next);
    m_frame = std::move(frame);
    return m_frame;
}

/// @brief Collect observation sources.
/// @details Include the inspected field and all its ancestors.
/// @param run Input run.
/// @param key Lookup key for the current record.
/// @param view Current camera view.
/// @return Datasets to trace back through their source pins.
static std::vector<std::string> collectObservationSources(const GenerationRun& run, const FieldKey& key, ContinuousView& view)
{
    std::vector<std::string> pending;
    for (const SourceObservation& observation : run.plan.observations) {
        if (observation.key == key || view.ancestors.contains(observation.key)) {
            view.observations.push_back(observation);
            pending.push_back(observation.dataset);
        }
    }
    return pending;
}

ContinuousView ContinuousStore::inspect(const FieldKey& key, const ContinuousPlay& play, const ContinuousSnapshot& frame) const
{
    if (!m_current)
        throw std::logic_error("No continuous installation");
    const GenerationRun& run = *m_current->evidence;
    ContinuousView view;
    view.key = key;
    view.evidence = run.plan.fields.at(key);
    view.profileDigest = run.plan.manifest.profileDigest;
    for (const FieldKey& ancestor : run.ancestors(key))
        view.ancestors.emplace(ancestor, run.plan.fields.at(ancestor));
    std::vector<std::string> pending = collectObservationSources(run, key, view);
    while (!pending.empty()) {
        std::string source = std::move(pending.back());
        pending.pop_back();
        const RebuildPin& pin = m_current->pins.at(source);
        if (view.localSources.emplace(source, pin).second) {
            for (const auto& [parent, digest] : pin.parents)
                pending.push_back(parent);
        }
    }
    if (m_current->alternatives.contains(key))
        view.alternatives = m_current->alternatives.at(key);
    if (play.m_opening == m_current && frame && frame == play.current() && m_current->readings.contains(key)) {
        view.readingFrame = frame;
        view.reading = stock(*frame, m_current->readings.at(key));
    }
    return view;
}
}
