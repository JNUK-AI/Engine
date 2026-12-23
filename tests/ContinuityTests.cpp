#include <gtest/gtest.h>
#include <orion/Continuity.h>

using namespace Orion;
namespace {
const FieldKey measured { "plot", "position" }; ///< A mapped footprint point.
const FieldKey proposed { "pump", "position" }; ///< Proposed feature at the same location.
const FieldKey unresolved { "plot", "name" }; ///< No supporting data.
/// @brief Supply local deterministic synthetic inputs.
/// @details No external acquisition is required.
/// @return Component and source bytes.
Payloads inputs()
{
    return { { "supply", "water/1" }, { "foul", "sewers/2" }, { "surface", "rain/1" }, { "treatment", "process/1" }, { "policy", "rules/1" }, { "survey", "point/2" } };
}
/// @brief Pin a restricted survey and two generations of descendants.
/// @details Public instructions are independently cleared.
/// @return Detached provenance.
RebuildManifest pins()
{
    RebuildManifest result;
    for (const auto& [key, bytes] : inputs()) {
        result[key] = { generationDigest(bytes), "provider", "offline/" + key, "2026-01-01", "local", "author", "grid", "convert/1", "review/1", { }, true, "", false };
    }
    result.at("survey").redistribute = false;
    result.at("survey").instructions = "obtain point";
    result.at("survey").instructionsCleared = true;
    result.at("policy").instructions = "private";
    result.at("supply").parents["survey"] = result.at("survey").digest;
    result.at("foul").parents["supply"] = result.at("supply").digest;
    return result;
}
/// @brief Decode a synthetic commissioning fixture.
/// @details One active main delivers into a delayed return and one works intake.
/// @param data Verified inputs.
/// @return Independent model.
ContinuousPlan decode(const Payloads& data)
{
    ContinuousPlan p;
    for (const std::string key : { "supply", "foul", "surface", "treatment" })
        p.revisions[key] = generationDigest(data.at(key));
    p.frame = "grid";
    p.policy.expected = { 1, "generator/1", 1, generationDigest(data.at("policy")), { { "survey", generationDigest(data.at("survey")) } } };
    p.policy.fields = { { "position", { FieldKind::Geometry, "m" } }, { "name", { FieldKind::Text, "1" } } };
    p.evidence.manifest = p.policy.expected;
    GeometryPath point { { 8, 3, 7 } };
    p.evidence.observations = { { measured, "survey", "feature/1", point, "m" } };
    p.evidence.fields[proposed] = { point, "m", EvidenceClass::Inferred, "site/1", { measured } };
    p.evidence.fields[unresolved] = { };
    p.alternatives[proposed] = { "other" };
    p.readings[proposed] = 22;
    p.supply.feeds = { { 1, { SupplyKind::Import, "water", 10, 6, true }, 9, EvidenceClass::Assumed, "import/1" } };
    DistributionPlan& d = p.supply.network;
    d.graph.nodes = { { 1, { 0, 0, 0 }, "water", 8, 10 }, { 2, { 1, 0, 0 }, "water", 4, 20 } };
    d.graph.links = { { 11, 1, 2, { } } };
    d.heads = { { 1, { 30, 0, { }, true } }, { 2, { 10, 0, { }, { }, true } } };
    d.pipes = { { 11, { 1, .00024 } } };
    d.sites = { { 2, { 4, 10, 80 } } };
    p.foul.collection.network = { { "f", "c", "s" }, { { 12, 10, 20, "f", 1 } }, { { 20, "f" } } };
    p.foul.collection.origins[10] = { { 10, { 0, 0, 0 }, "f", 5, 10 }, { 12 } };
    p.foul.routes[2] = { 10, "f", 8000 };
    p.surface.grid = { 0, 0, 1000, true, true };
    p.surface.tiles[7] = p.surface.grid;
    p.surface.mask[30] = { 7, 0, 0 };
    p.surface.storm.classes = { "f", "c", "s" };
    p.surface.storm.patches[30] = { 30, 1, { 2 } };
    p.treatment.stores = { { 20, { 0, 0, 0 }, "f", 2, 6 }, { 22, { 1, 0, 0 }, "product", 0, 10 } };
    p.treatment.stages[40] = { { { ProcessKind::Wastewater, "f", "product" }, 1000 }, 20, 22, { }, 3, { true }, true };
    return p;
}
/// @brief Install an isolated project.
/// @details Use independent input pins.
/// @param store Destination.
/// @param plan Decoded opening.
void install(ContinuousStore& store, ContinuousPlan plan = decode(inputs()))
{
    store.install(true, pins(), inputs(), rebuildDigest(pins()), [&](const Payloads&) { return plan; });
}
/// @brief Prepare shared controls.
/// @details A dry second tick follows a wet opening.
/// @param tick Absolute tick.
/// @return All required controls.
ContinuousInput pulse(uint64_t tick)
{
    ContinuousInput i;
    i.weather = { tick, "scenario", "1", EvidenceClass::Assumed, { { 7, tick == 1 ? 3 : 0 } } };
    i.collection.links = { { 12, 5 } };
    i.collection.terminals = { { 20, 5 } };
    i.treatment.tick = tick;
    return i;
}
/// @brief Enforce revision and clock agreement.
/// @details Accept an equivalent reordered manifest.
TEST(RevisionJoin, Identity)
{
    ContinuousStore store;
    ContinuousPlan p = decode(inputs());
    p.revisions["foul"] = "stale";
    EXPECT_THROW(install(store, p), std::invalid_argument);
    p = decode(inputs());
    p.frequency = 50;
    EXPECT_THROW(install(store, p), std::invalid_argument);
    p.frequency = 60;
    p.frame = "other";
    EXPECT_THROW(install(store, p), std::invalid_argument);
    p = decode(inputs());
    p.evidence.manifest.inputDigests["survey"] = "invalid";
    EXPECT_THROW(install(store, p), std::invalid_argument);
    RebuildManifest m = pins();
    RebuildManifest reversed(m.rbegin(), m.rend());
    store.install(true, reversed, inputs(), rebuildDigest(m), decode);
    EXPECT_EQ(store.digest(), rebuildDigest(m));
}
/// @brief Deny overlapping stocks and incomplete joins.
/// @details Restore the valid plan after each invalid variant.
TEST(StockOwnership, Ports)
{
    ContinuousStore store;
    ContinuousPlan p = decode(inputs());
    p.surface.storm.ports.push_back({ 10, { 1, 0, 0 }, "s", 0, 5 });
    EXPECT_THROW(install(store, p), std::invalid_argument);
    p = decode(inputs());
    p.foul.routes.clear();
    EXPECT_THROW(install(store, p), std::invalid_argument);
    p = decode(inputs());
    p.foul.collection.network.terminals[20] = "c";
    EXPECT_THROW(install(store, p), std::invalid_argument);
    p = decode(inputs());
    p.treatment.stages[40].feed = 23;
    EXPECT_THROW(install(store, p), std::invalid_argument);
    EXPECT_NO_THROW(install(store));
}
/// @brief Enforce transitive sharing restrictions.
/// @details Only the explicitly public recipe survives denial.
TEST(RebuildClosure, Permissions)
{
    RebuildManifest m = pins();
    SharedData shared = shareRebuild(m, inputs(), rebuildDigest(m));
    EXPECT_FALSE(shared.payloads.contains("foul"));
    EXPECT_FALSE(shared.payloads.contains("supply"));
    EXPECT_FALSE(shared.payloads.contains("survey"));
    EXPECT_EQ(shared.instructions, (Payloads { { "survey", "obtain point" } }));
    m.at("survey").redistribute = true;
    EXPECT_EQ(shareRebuild(m, inputs(), rebuildDigest(m)).payloads, inputs());
}
/// @brief Refuse unpinned metadata or bytes.
/// @details Include a stale direct parent and a dependency loop.
TEST(RebuildIdentity, Offline)
{
    RebuildManifest m = pins();
    std::string digest = rebuildDigest(m);
    m.at("survey").licence.clear();
    EXPECT_THROW(rebuildDigest(m), std::invalid_argument);
    m = pins();
    m.at("survey").policy = "changed";
    EXPECT_THROW(shareRebuild(m, inputs(), digest), std::invalid_argument);
    Payloads data = inputs();
    data.at("survey") += "!";
    EXPECT_THROW(shareRebuild(pins(), data, digest), std::invalid_argument);
    m.at("survey").digest = generationDigest(data.at("survey"));
    EXPECT_THROW(shareRebuild(m, data, rebuildDigest(m)), std::invalid_argument);
    m = pins();
    m.at("survey").parents["foul"] = m.at("foul").digest;
    EXPECT_THROW(shareRebuild(m, inputs(), rebuildDigest(m)), std::invalid_argument);
    data = inputs();
    data["extra"] = "unknown";
    EXPECT_THROW(shareRebuild(pins(), data, digest), std::invalid_argument);
}
/// @brief Exercise full failure and retry.
/// @details An offline process lacks room for the proposed intake.
TEST(JointRollback, Retry)
{
    ContinuousStore store;
    install(store);
    ContinuousPlay a = store.start();
    ContinuousInput i = pulse(1);
    i.treatment.offline = { 40 };
    EXPECT_THROW(a.step(i), std::invalid_argument);
    EXPECT_FALSE(a.current());
    i = pulse(1);
    i.confirmations = std::map<Id, Microlitres> { { 20, 4 } };
    EXPECT_THROW(a.step(i), std::invalid_argument);
    i = pulse(1);
    i.treatment.receipts = { { 20, 1, "f", 5 } };
    EXPECT_THROW(a.step(i), std::invalid_argument);
    ContinuousSnapshot r = a.step(pulse(1));
    ContinuousSnapshot clean = store.start().step(pulse(1));
    EXPECT_EQ(r->supply.remaining, clean->supply.remaining);
    EXPECT_EQ(r->weather.ledger.precipitation, clean->weather.ledger.precipitation);
    EXPECT_EQ(r->treatment.stock, clean->treatment.stock);
    EXPECT_EQ(r->foul.services.at(2).fractionCarry, clean->foul.services.at(2).fractionCarry);
    EXPECT_EQ(r->treatment.stages.at(40).lossCarry, clean->treatment.stages.at(40).lossCarry);
}
/// @brief Post actual admissions after processing.
/// @details New returns wait one tick even when there is room.
TEST(JointDispatch, Order)
{
    ContinuousStore store;
    install(store);
    ContinuousPlay a = store.start();
    ContinuousSnapshot r = a.step(pulse(1));
    EXPECT_EQ(r->treatment.stock.at(20), 5);
    EXPECT_EQ(r->treatment.stock.at(22), 2);
    EXPECT_EQ(r->foul.services.at(2).queued, 3);
    EXPECT_THROW(a.step(pulse(3)), std::invalid_argument);
    EXPECT_EQ(a.current(), r);
    ContinuousInput i = pulse(2);
    i.supply.requests[2] = 0;
    ContinuousSnapshot t = a.step(i);
    EXPECT_EQ(t->foul.services.at(2).offered, 3);
    EXPECT_EQ(t->foul.services.at(2).queued, 0);
    EXPECT_EQ(t->treatment.stock.at(20), 2);
    EXPECT_EQ(t->weather.ledger.ticks, 2u);
    EXPECT_EQ(t->supply.tick, t->treatment.tick);
}
/// @brief Guard readings by immutable frame identity.
/// @details A byte-identical replacement still retires earlier live readings.
TEST(ReadingScope, Selection)
{
    ContinuousStore store;
    install(store);
    ContinuousPlay a = store.start(), b = store.start();
    ContinuousSnapshot r = a.step(pulse(1));
    b.step(pulse(1));
    EXPECT_EQ(store.inspect(proposed, a, r).reading, 2);
    EXPECT_EQ(store.inspect(proposed, a, r).readingFrame, r);
    EXPECT_FALSE(store.inspect(proposed, b, r).readingFrame);
    EXPECT_FALSE(store.inspect(proposed, b, r).reading);
    a.step(pulse(2));
    EXPECT_FALSE(store.inspect(proposed, a, r).reading);
    install(store);
    EXPECT_FALSE(store.inspect(proposed, b, b.current()).reading);
}
/// @brief Retain static evidence without a reading.
/// @details Inferred geometry coincides with the measured point.
TEST(EvidenceView, Origins)
{
    ContinuousStore store;
    install(store);
    ContinuousPlay a = store.start();
    ContinuousView v = store.inspect(proposed, a, { });
    EXPECT_EQ(v.evidence.basis, EvidenceClass::Inferred);
    EXPECT_EQ(v.ancestors.at(measured).basis, EvidenceClass::Surveyed);
    EXPECT_EQ(v.observations.at(0).feature, "feature/1");
    EXPECT_EQ(v.alternatives.at(0), "other");
    EXPECT_EQ(v.localSources.at("survey").licence, "local");
    EXPECT_EQ(v.localSources.at("survey").digest, generationDigest("point/2"));
    EXPECT_FALSE(v.localSources.contains("foul"));
    EXPECT_EQ(store.inspect(measured, a, { }).evidence.value, v.evidence.value);
    EXPECT_FALSE(store.inspect(unresolved, a, { }).evidence.basis);
    ContinuousPlan p = decode(inputs());
    p.readings[proposed] = 99;
    EXPECT_THROW(install(store, p), std::invalid_argument);
}
/// @brief Keep an installation on malformed replacement.
/// @details Explicit selection is mandatory even for verified inputs.
TEST(VerifiedOpening, Replacement)
{
    ContinuousStore store;
    EXPECT_THROW(store.start(), std::logic_error);
    EXPECT_THROW(store.install(false, pins(), inputs(), rebuildDigest(pins()), decode), std::invalid_argument);
    install(store);
    ContinuousPlay a = store.start(), b = store.start();
    Payloads data = inputs();
    data.erase("foul");
    EXPECT_THROW(store.install(true, pins(), data, rebuildDigest(pins()), decode), std::invalid_argument);
    ContinuousPlan p = decode(inputs());
    p.treatment.stages.at(40).rating = 0;
    EXPECT_THROW(install(store, p), std::invalid_argument);
    EXPECT_EQ(store.inspect(proposed, a, a.step(pulse(1))).reading, 2);
    EXPECT_EQ(b.step(pulse(1))->openingDigest, store.digest());
}
/// @brief Pause and restart from independent immutable openings.
/// @details Session readers remain usable after replacement.
TEST(IndependentPlay, Restart)
{
    ContinuousStore store;
    install(store);
    ContinuousPlay a = store.start(), b = store.start();
    ContinuousSnapshot r = a.step(pulse(1));
    a.pause(true);
    EXPECT_EQ(a.step(pulse(2)), r);
    b.step(pulse(1));
    b.restart();
    EXPECT_FALSE(b.current());
    EXPECT_EQ(b.step(pulse(1))->treatment.stock, r->treatment.stock);
    install(store);
    a.pause(false);
    EXPECT_EQ(a.step(pulse(2))->tick, 2u);
    EXPECT_EQ(b.current()->tick, 1u);
}
}
