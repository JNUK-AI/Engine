#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <orion/Treatment.h>
#include <stdexcept>
#include <tuple>

namespace orion {
namespace {
/// @brief Check a treatment precondition.
/// @details Reject malformed declarations before publication.
/// @param valid Required predicate.
/// @param reason Diagnostic on failure.
void require(bool valid, const char* reason)
{
    if (!valid)
        throw std::invalid_argument(reason);
}
/// @brief Add whole nonnegative volumes.
/// @details Throws overflow_error on excessive sums.
/// @param total Running quantity.
/// @param amount Additional microlitres.
void add(Microlitres& total, Microlitres amount)
{
    require(amount >= 0, "Negative treatment volume");
    if (amount > std::numeric_limits<Microlitres>::max() - total)
        throw std::overflow_error("Treatment volume overflow");
    total += amount;
}
/// @brief Validate an independent process interface.
/// @details Reject empty or unchanged fluid classes.
/// @param type Service and material keys.
void validate(const ProcessType& type)
{
    require(((type.kind == ProcessKind::Potable) || (type.kind == ProcessKind::Wastewater)) && !type.feed.empty()
            && !type.product.empty() && type.feed != type.product,
        "Invalid treatment interface");
}
/// @brief Validate sequential conversion fractions.
/// @details Positive diversion requires a distinct class.
/// @param recipe Proposed conversion.
void validate(const TreatmentRecipe& recipe)
{
    validate(recipe.type);
    require((recipe.lossPoints >= 0) && (recipe.lossPoints <= 10000) && (recipe.secondaryPoints >= 0)
            && (recipe.secondaryPoints <= 10000),
        "Invalid treatment fraction");
    require(((recipe.secondaryPoints > 0) == !recipe.secondary.empty()) && recipe.secondary != recipe.type.feed
            && recipe.secondary != recipe.type.product,
        "Invalid secondary stream");
}
/// @brief Partition one feed grant without mutating carry.
/// @details Reuse the checked service split for both fractions.
/// @param recipe Validated material rule.
/// @param volume Candidate feed debit.
/// @param prior Last committed fractions.
/// @return Exact credits, losses and residuals.
ConversionGrant convert(const TreatmentRecipe& recipe, Microlitres volume, const ConversionGrant& prior)
{
    ServiceSettlement loss     = settleDelivery(volume, recipe.lossPoints, prior.lossCarry, true);
    ServiceSettlement diverted = settleDelivery(loss.consumed, recipe.secondaryPoints, prior.secondaryCarry, true);
    return { volume, diverted.consumed, loss.queued, diverted.queued, loss.fractionCarry, diverted.fractionCarry };
}
/// @brief Find the largest grant fitting both outputs.
/// @details Each whole output is monotone with fixed opening residuals.
/// @param recipe Validated process.
/// @param limit Available rated feed.
/// @param room Remaining product space.
/// @param secondaryRoom Remaining secondary space.
/// @param prior Committed residuals.
/// @return Actual conversion.
ConversionGrant fit(const TreatmentRecipe& recipe, Microlitres limit, Microlitres room, Microlitres secondaryRoom,
    const ConversionGrant& prior)
{
    Microlitres low = 0;
    while (low < limit) {
        Microlitres mid       = std::midpoint(limit, low);
        ConversionGrant grant = convert(recipe, mid, prior);
        if ((grant.product <= room) && (grant.secondary <= secondaryRoom))
            low = mid;
        else
            limit = mid - 1;
    }
    return convert(recipe, low, prior);
}
/// @brief Record the unclipped inventory at a slot boundary.
/// @details Opening is slot zero. Only the first overflow is retained.
/// @param profile Running envelope.
/// @param capacity Proposed tank limit.
/// @param slot Absolute boundary index.
void observe(BufferProfile& profile, Microlitres capacity, size_t slot)
{
    profile.peak = std::max(profile.peak, profile.closing);
    if (!profile.firstOverflow && (profile.closing > capacity))
        profile.firstOverflow = slot;
}
}

/// @brief Validate facility evidence.
/// @details Check reference versions and process interfaces.
/// @param site Input site.
static void validateFacilityEvidence(const FacilitySite& site)
{
    size_t slash = site.reference.rfind('/');
    require(site.basis == EvidenceClass::Surveyed ? !site.reference.empty()
                                                  : (site.basis == EvidenceClass::Inferred)
                && (slash != std::string::npos) && (slash > 0) && (slash + 1 < site.reference.size()),
        "Invalid site evidence");
    for (const ProcessType& available : site.interfaces)
        validate(available);
}

FacilityReview screenFacilities(const ProcessType& type, double minimumArea, const std::vector<FacilitySite>& sites)
{
    validate(type);
    require(std::isfinite(minimumArea) && (minimumArea > 0), "Invalid process pad requirement");
    FacilityReview result;
    for (const FacilitySite& site : sites) {
        require(!site.key.empty() && result.sites.emplace(site.key, site).second && std::isfinite(site.area)
                && (site.area >= 0),
            "Invalid treatment site");
        validateFacilityEvidence(site);
        std::set<FacilityHold>& holds = result.holds[site.key];
        if (!site.access)
            holds.insert(FacilityHold::Access);
        if (site.area < minimumArea)
            holds.insert(FacilityHold::Pad);
        if (site.excluded)
            holds.insert(FacilityHold::Excluded);
        if (!std::ranges::contains(site.interfaces, type))
            holds.insert(FacilityHold::Interface);
        if (holds.empty())
            result.ranked.push_back(site.key);
    }
    std::ranges::sort(result.ranked, [&](const std::string& a, const std::string& b) {
        return std::tie(result.sites.at(a).cost, a) < std::tie(result.sites.at(b).cost, b);
    });
    return result;
}

/// @brief Sum treatment loads.
/// @details Combine terminal loads with reserve and count usable duty slots.
/// @param study Study inputs and evaluation criteria.
/// @param count Input count.
/// @param result Accumulated results for the current operation.
/// @return Required volume in microlitres.
static Microlitres sumTreatmentLoads(const DutyStudy& study, size_t count, ProcessRating& result)
{
    std::set<Id> terminals;
    for (const TerminalProfile& branch : study.branches) {
        require(static_cast<bool>(branch.terminal) && terminals.insert(branch.terminal).second
                && (branch.loads.size() == count),
            "Invalid treatment branch");
        for (size_t i = 0; i < count; ++i)
            add(result.loads[i], branch.loads[i]);
    }
    Microlitres total = study.reserve;
    for (size_t i = 0; i < count; ++i) {
        add(total, result.loads[i]);
        if ((study.duty[i]) && !study.outages[i])
            ++result.dutySlots;
    }
    return total;
}

/// @brief Select treatment option.
/// @details Choose the lowest permitted rating that meets the requirement.
/// @param result Accumulated results for the current operation.
/// @param study Study inputs and evaluation criteria.
static void selectTreatmentOption(ProcessRating& result, const DutyStudy& study)
{
    for (const auto& [key, option] : result.catalogue) {
        if (option.permitted && (option.type == study.type) && (option.rating >= *result.required)
            && (!result.selected || (option.rating < result.catalogue.at(*result.selected).rating)))
            result.selected = key;
    }
    result.status = result.selected ? RatingStatus::Sized : RatingStatus::Exhausted;
}

ProcessRating sizeTreatment(const DutyStudy& study)
{
    validate(study.type);
    size_t count = study.duty.size();
    require(static_cast<bool>(count) && (count == study.outages.size()) && (study.reserve >= 0),
        "Invalid process schedule");
    ProcessRating result;
    result.type = study.type;
    result.loads.resize(count);
    Microlitres total = sumTreatmentLoads(study, count, result);
    for (const ProcessOption& option : study.catalogue) {
        validate(option.type);
        require(!option.key.empty() && (option.rating > 0) && result.catalogue.emplace(option.key, option).second,
            "Invalid treatment option");
    }
    if (!static_cast<bool>(total)) {
        result.required = 0;
        return result;
    }
    if (!static_cast<bool>(result.dutySlots)) {
        result.status = RatingStatus::NoDuty;
        return result;
    }
    Microlitres slots = static_cast<Microlitres>(result.dutySlots);
    result.required   = total / slots + (total % slots != 0);
    selectTreatmentOption(result, study);
    return result;
}

BufferStudy sizeBuffers(const TreatmentRecipe& recipe, const std::vector<BufferSlot>& slots, size_t cycles,
    BufferLimit feed, BufferLimit product)
{
    validate(recipe);
    require(static_cast<bool>(cycles) && !slots.empty() && (feed.initial >= 0) && (product.initial >= 0)
            && (feed.capacity >= 0) && (product.capacity >= 0),
        "Invalid buffer horizon");
    if (cycles > std::numeric_limits<size_t>::max() / slots.size())
        throw std::overflow_error("Treatment horizon overflow");
    BufferStudy study;
    study.feed.closing    = feed.initial;
    study.product.closing = product.initial;
    observe(study.feed, feed.capacity, 0);
    observe(study.product, product.capacity, 0);
    ConversionGrant grant;
    size_t boundary = 0;
    for (size_t cycle = 0; cycle < cycles; ++cycle) {
        Microlitres startFeed    = study.feed.closing;
        Microlitres startProduct = study.product.closing;
        for (const BufferSlot& slot : slots) {
            require((slot.capacity >= 0) && (slot.withdrawal >= 0), "Invalid process slot");
            grant = convert(recipe, std::min(slot.capacity, study.feed.closing), grant);
            study.feed.closing -= grant.processed;
            study.product.closing -= std::min(slot.withdrawal, study.product.closing);
            add(study.feed.closing, slot.accepted);
            add(study.product.closing, grant.product);
            ++boundary;
            observe(study.feed, feed.capacity, boundary);
            observe(study.product, product.capacity, boundary);
        }
        study.feed.drift.push_back(study.feed.closing - startFeed);
        study.product.drift.push_back(study.product.closing - startProduct);
    }
    return study;
}

std::vector<TreatmentReceipt> terminalReceipts(const CollectionSlot& slot)
{
    require(slot.tick != 0, "Uncommitted collection slot");
    std::map<Id, TreatmentReceipt> records;
    for (const auto& [id, row] : slot.balances) {
        require(static_cast<bool>(row.terminal) && !row.fluid.empty() && slot.received.contains(row.terminal),
            "Unbound collection receipt");
        TreatmentReceipt& record
            = records.try_emplace(row.terminal, row.terminal, slot.tick, row.fluid, 0).first->second;
        require(row.fluid == record.fluid, "Mixed terminal receipts");
        add(record.volume, row.admitted);
    }
    require(records.size() == slot.received.size(), "Missing terminal class");
    std::vector<TreatmentReceipt> result;
    for (const auto& [id, record] : records) {
        require(slot.received.at(id) == record.volume, "Unreconciled collection intake");
        result.push_back(record);
    }
    return result;
}

/// @brief Check release bindings.
/// @details Match each permitted outlet to its declared fluid class.
/// @param plan Configuration and topology for this operation.
/// @param outputs Input outputs.
/// @param classes Input classes.
static void checkReleaseBindings(
    const TreatmentPlan& plan, const std::set<Id>& outputs, const std::map<Id, std::string>& classes)
{
    for (const auto& [store, receiver] : plan.outlets)
        require(outputs.contains(store) && plan.receivers.contains(receiver)
                && (plan.receivers.at(receiver).fluid == classes.at(store)),
            "Invalid release binding");
}

/// @brief Initialise release windows.
/// @details Check receiver identities and successive nonoverlapping budget windows.
/// @param plan Configuration and topology for this operation.
/// @param last Updated last.
static void initialiseReleaseWindows(const TreatmentPlan& plan, TreatmentFrame& last)
{
    for (const auto& [id, receiver] : plan.receivers) {
        require(
            static_cast<bool>(id) && !receiver.fluid.empty() && !receiver.revision.empty() && !receiver.windows.empty(),
            "Invalid release receiver");
        uint64_t previous = 0;
        for (const ReleaseWindow& window : receiver.windows) {
            require((window.first > previous) && (window.last >= window.first) && (window.budget >= 0),
                "Invalid release window");
            previous = window.last;
        }
        last.remaining[id] = 0;
    }
}

TreatmentSession::TreatmentSession(TreatmentPlan plan)
    : m_plan(std::move(plan))
{
    UtilityNetwork validation({ m_plan.stores, { } });
    for (const UtilityNode& node : m_plan.stores) {
        m_limits[node.id]     = node.capacity;
        m_classes[node.id]    = validation.node(node.id).fluidClass();
        m_last.stock[node.id] = node.initial;
    }
    std::map<Id, ProcessKind> kinds;
    for (const auto& [id, stage] : m_plan.stages) {
        validate(stage.recipe);
        const ProcessType& type = stage.recipe.type;
        require(static_cast<bool>(id) && (stage.rating > 0) && !stage.duty.empty()
                && (stage.secondary.has_value() == (stage.recipe.secondaryPoints > 0)),
            "Invalid treatment stage");
        const auto bindPort = [&](Id port, const std::string& fluid) {
            require(m_classes.contains(port) && (m_classes.at(port) == fluid)
                    && (kinds.try_emplace(port, type.kind).first->second == type.kind),
                "Invalid treatment port");
        };
        bindPort(stage.feed, type.feed);
        bindPort(stage.product, type.product);
        m_feeds.insert(stage.feed);
        m_outputs.insert(stage.product);
        if (stage.secondary) {
            bindPort(*stage.secondary, stage.recipe.secondary);
            m_outputs.insert(*stage.secondary);
        }
        m_last.stages[id] = { };
    }
    for (Id feed : m_feeds)
        require(!m_outputs.contains(feed), "Treatment feed must be independent of outputs");
    initialiseReleaseWindows(m_plan, m_last);
    checkReleaseBindings(m_plan, m_outputs, m_classes);
}

/// @brief Open release windows.
/// @details Carry forward only budgets still in the same release window.
/// @param plan Configuration and topology for this operation.
/// @param frame Frame for the current operation.
/// @param input Values supplied for the current operation.
/// @param last Input last.
static void openReleaseWindows(
    const TreatmentPlan& plan, TreatmentFrame& frame, const TreatmentInput& input, const TreatmentFrame& last)
{
    for (const auto& [id, receiver] : plan.receivers) {
        Microlitres& remaining = frame.remaining[id];
        for (const ReleaseWindow& window : receiver.windows) {
            if ((input.tick >= window.first) && (input.tick <= window.last)) {
                remaining = input.tick == window.first ? window.budget : last.remaining.at(id);
                break;
            }
        }
    }
}

/// @brief Grant releases.
/// @details Limit permitted releases by available stock and remaining budget.
/// @param input Values supplied for the current operation.
/// @param outputs Input outputs.
/// @param frame Frame for the current operation.
/// @param plan Configuration and topology for this operation.
static void grantReleases(
    const TreatmentInput& input, const std::set<Id>& outputs, TreatmentFrame& frame, const TreatmentPlan& plan)
{
    for (const auto& [store, request] : input.releases) {
        require(outputs.contains(store) && (request >= 0), "Invalid release request");
        Microlitres& grant = frame.released[store];
        if (!plan.outlets.contains(store))
            continue;
        Id receiver = plan.outlets.at(store);
        if (input.suspended.contains(receiver))
            continue;
        Microlitres& stock     = frame.stock.at(store);
        Microlitres& remaining = frame.remaining.at(receiver);
        grant                  = std::min({ request, stock, remaining });
        stock -= grant;
        remaining -= grant;
    }
}

/// @brief Accept treatment receipts.
/// @details Require exactly one in-capacity receipt for every feed after conversion.
/// @param feeds Input feeds.
/// @param input Values supplied for the current operation.
/// @param classes Input classes.
/// @param limits Bounds applied during validation.
/// @param frame Frame for the current operation.
static void acceptTreatmentReceipts(const std::set<Id>& feeds, const TreatmentInput& input,
    const std::map<Id, std::string>& classes, const std::map<Id, Microlitres>& limits, TreatmentFrame& frame)
{
    std::set<Id> pending = feeds;
    for (const TreatmentReceipt& receipt : input.receipts) {
        Id id = receipt.terminal;
        require(static_cast<bool>(pending.erase(id)) && (receipt.tick == input.tick)
                && (receipt.fluid == classes.at(id)) && (receipt.volume >= 0)
                && (receipt.volume <= limits.at(id) - frame.stock.at(id)),
            "Invalid treatment receipt");
        frame.stock.at(id) += receipt.volume;
    }
    require(pending.empty(), "Incomplete treatment receipts");
    frame.receipts = input.receipts;
}

TreatmentFrame TreatmentSession::step(const TreatmentInput& input)
{
    require(static_cast<bool>(input.tick) && (input.tick - 1 == m_last.tick), "Invalid treatment tick");
    for (Id id : input.offline)
        require(m_plan.stages.contains(id), "Unknown treatment outage");
    for (Id id : input.suspended)
        require(m_plan.receivers.contains(id), "Unknown release suspension");
    TreatmentFrame frame;
    frame.tick  = input.tick;
    frame.stock = m_last.stock;
    openReleaseWindows(m_plan, frame, input, m_last);
    grantReleases(input, m_outputs, frame, m_plan);
    for (const auto& [id, stage] : m_plan.stages) {
        const bool active
            = stage.enabled && !input.offline.contains(id) && (stage.duty[(input.tick - 1) % stage.duty.size()]);
        Microlitres& feed     = frame.stock.at(stage.feed);
        Microlitres& product  = frame.stock.at(stage.product);
        Microlitres room      = stage.secondary ? m_limits.at(*stage.secondary) - frame.stock.at(*stage.secondary) : 0;
        ConversionGrant grant = fit(stage.recipe, active ? std::min(stage.rating, feed) : 0,
            m_limits.at(stage.product) - product, room, m_last.stages.at(id));
        frame.stages[id]      = grant;
        feed -= grant.processed;
        product += grant.product;
        add(frame.losses[stage.recipe.type.feed], grant.loss);
        add(frame.produced[stage.recipe.type.product], grant.product);
        if (stage.secondary) {
            frame.stock.at(*stage.secondary) += grant.secondary;
            add(frame.produced[stage.recipe.secondary], grant.secondary);
        }
    }
    acceptTreatmentReceipts(m_feeds, input, m_classes, m_limits, frame);
    TreatmentFrame result = frame;
    m_last                = std::move(frame);
    return result;
}
}
