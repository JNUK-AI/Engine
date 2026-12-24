#include "ContinuityFixture.h"
#include <gtest/gtest.h>
#include <orion/Continuity.h>
#include <thread>

namespace orion::Tests {
namespace {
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

    /// @brief Keep one deferred interval per owner.
    /// @details Failures propagate through polling and permit a clean retry.
    TEST(IndependentPlay, Deferred)
    {
        ContinuousStore store;
        install(store);
        ContinuousPlay a = store.start();
        a.pause(true);
        EXPECT_THROW(a.submit(pulse(1)), std::logic_error);
        a.pause(false);
        a.submit(pulse(1));
        EXPECT_FALSE(a.current());
        EXPECT_THROW(a.submit(pulse(1)), std::logic_error);
        EXPECT_THROW(a.step(pulse(1)), std::logic_error);
        a.pause(true);
        EXPECT_FALSE(a.poll());
        EXPECT_FALSE(a.poll(true));
        a.pause(false);
        auto finish = [&] {
            for (int i = 0; i < 5000; ++i) {
                if (a.poll())
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return false;
        };
        ASSERT_TRUE(finish());
        ContinuousSnapshot first = a.current();
        ASSERT_EQ(first->tick, 1u);
        a.submit(pulse(4));
        EXPECT_THROW(finish(), std::invalid_argument);
        EXPECT_EQ(a.current(), first);
        EXPECT_FALSE(a.poll(true));
        a.submit(pulse(2));
        ASSERT_TRUE(a.poll(true));
        EXPECT_FALSE(a.poll(true));
        EXPECT_EQ(a.current()->tick, 2u);
        std::weak_ptr<const ContinuousFrame> retired = first;
        const std::map<Id, Microlitres> initialStock = first->treatment.stock;
        first.reset();
        EXPECT_FALSE(retired.expired());
        a.submit(pulse(3));
        a.restart();
        EXPECT_TRUE(retired.expired());
        EXPECT_FALSE(a.poll());
        EXPECT_FALSE(a.current());
        EXPECT_EQ(a.step(pulse(1))->treatment.stock, initialStock);
    }
    /// @brief Prepare one second of consecutive control samples.
    /// @details Rain resumes near the end of each interval.
    /// @param first First absolute tick.
    /// @return Detached controls for one publication.
    std::vector<ContinuousInput> secondInputs(uint64_t first)
    {
        std::vector<ContinuousInput> inputs;
        for (unsigned i = 0; i < 60; ++i) {
            ContinuousInput input = pulse(first + i);
            if (i == 55)
                input.weather.depths.at(7) = 31;
            inputs.push_back(std::move(input));
        }
        return inputs;
    }
    /// @brief Leave ample downstream room for multi-second reference runs.
    /// @details The existing small receiver remains the rollback control in single tick tests.
    /// @param store Destination for the synthetic installation.
    void installLong(ContinuousStore& store)
    {
        ContinuousPlan plan = decode(inputs());
        for (UtilityNode& node : plan.treatment.stores)
            node.capacity = 10000;
        install(store, std::move(plan));
    }
    /// @brief Compare publication boundaries against ordinary single ticks.
    /// @details Preserve queues, stocks, rain and subsequent synchronous operation.
    TEST(WaterSecond, Playback)
    {
        ContinuousStore store;
        installLong(store);
        ContinuousPlay reference = store.start(), play = store.start();
        for (uint64_t first : { 1, 61 }) {
            play.submitSecond([first] { return secondInputs(first); }, 3);
            for (const ContinuousInput& input : secondInputs(first))
                reference.step(input);
            ASSERT_TRUE(play.poll(true));
            const ContinuousFrame& f = *play.current();
            EXPECT_EQ(f.tick, first + 59);
            EXPECT_EQ(f.span, 60u);
            EXPECT_EQ(f.supply.stock, reference.current()->supply.stock);
            EXPECT_EQ(f.supply.remaining, reference.current()->supply.remaining);
            EXPECT_EQ(f.treatment.stock, reference.current()->treatment.stock);
            EXPECT_EQ(f.weather.ledger.precipitation, reference.current()->weather.ledger.precipitation);
            EXPECT_EQ(f.foul.services.at(2).fractionCarry, reference.current()->foul.services.at(2).fractionCarry);
        }
        EXPECT_EQ(play.step(pulse(121))->supply.stock, reference.step(pulse(121))->supply.stock);
    }
    /// @brief Exercise bounds and the controlled supply fallback.
    /// @details A valve closure must agree across worker counts.
    TEST(WaterWorkers, Controls)
    {
        ContinuousStore store;
        installLong(store);
        ContinuousPlay a = store.start(), b = store.start();
        auto inputs = [] {
            std::vector<ContinuousInput> data = secondInputs(1);
            data[1].supply.outage.valves.insert(11);
            return data;
        };
        EXPECT_THROW(a.submitSecond(inputs, 0), std::invalid_argument);
        EXPECT_THROW(a.submitSecond(inputs, 9), std::invalid_argument);
        a.submitSecond(inputs, 1);
        b.submitSecond(inputs, 4);
        ASSERT_TRUE(a.poll(true));
        ASSERT_TRUE(b.poll(true));
        EXPECT_EQ(a.current()->supply.stock, b.current()->supply.stock);
        EXPECT_EQ(a.current()->treatment.stock, b.current()->treatment.stock);
    }
    /// @brief Discard an invalid batch without exposing earlier intervals.
    /// @details Restart and retry use independent opening stock.
    TEST(WaterRollback, LateError)
    {
        ContinuousStore store;
        installLong(store);
        ContinuousPlay a = store.start();
        auto inputs = [] { return secondInputs(1); };
        a.submitSecond([] { return std::vector<ContinuousInput> { pulse(1) }; }, 2);
        EXPECT_THROW(a.poll(true), std::invalid_argument);
        a.submitSecond([] {
            std::vector<ContinuousInput> data = secondInputs(1);
            data.back().confirmations = std::map<Id, Microlitres> { { 20, -1 } };
            return data;
        },
            2);
        EXPECT_THROW(a.poll(true), std::invalid_argument);
        EXPECT_FALSE(a.current());
        a.submitSecond(inputs, 2);
        EXPECT_THROW(a.submit(pulse(1)), std::logic_error);
        a.pause(true);
        EXPECT_FALSE(a.poll(true));
        a.pause(false);
        ASSERT_TRUE(a.poll(true));
        EXPECT_EQ(a.current()->tick, 60u);
        ContinuousSnapshot committed = a.current();
        a.submitSecond([] {
            std::vector<ContinuousInput> data = secondInputs(61);
            data.back().weather.depths.clear();
            return data;
        },
            2);
        EXPECT_THROW(a.poll(true), std::invalid_argument);
        EXPECT_EQ(a.current(), committed);
        a.submitSecond([] { return secondInputs(61); }, 2);
        ASSERT_TRUE(a.poll(true));
        EXPECT_EQ(a.current()->tick, 120u);
        a.submitSecond([] { return secondInputs(121); }, 2);
        a.restart();
        EXPECT_FALSE(a.poll(true));
        EXPECT_FALSE(a.current());
    }
    /// @brief Preserve dry weather time, validation and later wet input.
    /// @details Invalid controls cannot advance a quiescent field.
    TEST(DryRecession, Resume)
    {
        SurfaceSession session(decode(inputs()).surface);
        for (uint64_t i = 1; i <= 5; ++i)
            session.step(pulse(i).weather);
        WeatherPulse invalid = pulse(6).weather;
        invalid.closed.insert(99);
        EXPECT_THROW(session.step(invalid), std::out_of_range);
        WeatherPulse wet = pulse(6).weather;
        wet.depths.at(7) = 1000000;
        Microlitres before = session.last().ledger.precipitation;
        EXPECT_GT(session.step(wet).ledger.precipitation, before);
        EXPECT_EQ(session.last().ledger.ticks, 6u);
    }
}

}
