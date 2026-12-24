#include "ContinuityFixture.h"
#include <gtest/gtest.h>
#include <limits>
#include <orion/Commissioning.h>
#include <orion/Transfer.h>

namespace Orion::Tests {
namespace {
    /// @brief Create two stations on a common trunk.
    /// @details Only one well receives local discharges.
    /// @return Fictional regional register.
    TransferPlan region()
    {
        TransferPlan p;
        CollectionPlan& s = p.stations;
        s.network = { { "f", "c", "s" }, { { 60, 50, 70, "f", 1 }, { 61, 51, 70, "f", 1 }, { 62, 70, 80, "f", 1 } }, { { 80, "f" } } };
        for (Id id : { 50, 51 }) {
            PipeProfile pipe { 1, 1, 1, 5 };
            pipe.power = id;
            pipe.rising = RisingMain { s.network.classes, 0, 1, 1, 5 };
            s.origins[id] = { { id, { }, "f", 0, 6 }, { id + 10, 62 }, TransferStation { { 1, 2, 0 }, pipe, true, true } };
            p.evidence[id] = { "operator", "trial/1" };
        }
        p.evidence[80] = { "", "trial/1" };
        p.handoffs[20] = 50;
        p.external.insert(51);
        p.mains[80] = { 20, 5, 1 };
        return p;
    }
    /// @brief Power both wells.
    /// @details Use a five unit trunk.
    /// @param tick Consecutive slot.
    /// @return Coupled input.
    ContinuousInput drive(uint64_t tick)
    {
        ContinuousInput i = pulse(tick);
        i.transfer.links = { { 60, 5 }, { 61, 5 }, { 62, 5 } };
        i.transfer.terminals[80] = 5;
        i.transfer.power = { { 50, true }, { 51, true } };
        return i;
    }
    /// @brief Post one local grant.
    /// @details The terminal total reconciles with the sole origin.
    /// @param t Consecutive tick.
    /// @param n Microlitres admitted.
    /// @return Typed slot.
    CollectionSlot local(uint64_t t, Microlitres n = 0)
    {
        CollectionSlot s;
        s.tick = t;
        s.received[20] = n;
        s.balances[10] = { "f", 20, n, n };
        return s;
    }
    /// @brief Exercise independent control demand.
    /// @details Both services share the same regional installation.
    /// @return Pinned installation.
    ContinuousStore installed()
    {
        ContinuousStore store;
        Payloads data = inputs();
        data["transfer"] = "trial/1";
        RebuildManifest m = pins();
        m["transfer"] = m.at("supply");
        m["transfer"].digest = generationDigest(data.at("transfer"));
        ContinuousPlan p = decode(data);
        p.revisions["transfer"] = m.at("transfer").digest;
        p.transfer = region();
        DistributionPlan& d = p.supply.network;
        d.graph.nodes.push_back({ 3, { 3, 0, 0 }, "water", 10, 20 });
        d.graph.nodes.push_back({ 4, { 4, 0, 0 }, "water", 8, 20 });
        d.graph.links.push_back({ 14, 3, 4, { } });
        d.heads[3] = { 20 };
        d.heads[4] = { 10, 0, { }, { }, true };
        d.pipes[14] = { 1, .00024 };
        d.sites[4] = { 1, 0, 80 };
        p.supply.reserves[3] = 0;
        p.foul.routes[4] = { 0, "f", 8000 };
        store.install(true, m, data, rebuildDigest(m), [&](const Payloads&) { return p; });
        return store;
    }
    /// @brief Reject aliasing.
    /// @details Restore the independent inlet.
    TEST(TransferBindings, Unique)
    {
        TransferPlan p = region();
        p.handoffs[21] = 51;
        EXPECT_THROW(TransferSession(p, decode(inputs()).treatment), std::invalid_argument);
        p.handoffs.erase(21);
        TransferSession run(p, decode(inputs()).treatment);
        CollectionSlot s = local(1);
        s.balances[10].fluid = "s";
        EXPECT_THROW(run.step(s, drive(1).transfer, { 1, { } }), std::invalid_argument);
        EXPECT_EQ(run.step(local(1), drive(1).transfer, { 1, { } }).treatment.tick, 1);
    }
    /// @brief Keep inference explicit.
    /// @details A document cannot replace the rule.
    TEST(TransferProvenance, Rule)
    {
        TransferPlan p = region();
        p.evidence[50].rule.clear();
        EXPECT_THROW(TransferSession(p, decode(inputs()).treatment), std::invalid_argument);
        p.evidence[50].rule = "test/1";
        EXPECT_NO_THROW(TransferSession(p, decode(inputs()).treatment));
    }
    /// @brief Verify relay timing.
    /// @details No arrival can be pumped twice in one tick.
    TEST(TransferCascade, Relay)
    {
        TransferPlan p = region();
        p.external.clear();
        p.stations.network.arcs.front().to = 81;
        p.stations.network.terminals[81] = "f";
        p.stations.origins[50].path = { 60 };
        p.mains[81] = { 51, 6, 1 };
        p.evidence[81] = { "", "relay/1" };
        TransferSession run(p, decode(inputs()).treatment);
        CollectionInput i = drive(1).transfer;
        i.terminals[81] = 5;
        for (uint64_t t = 1; t <= 5; ++t)
            EXPECT_EQ(run.step(local(t, t == 1 ? 3 : 0), i, { t, { } }).treatment.receipts.front().volume, t == 5 ? 3 : 0);
        p.mains[81].receiver = 50;
        p.handoffs.clear();
        p.external.insert(51);
        EXPECT_THROW(TransferSession(p, decode(inputs()).treatment), std::invalid_argument);
    }
    /// @brief Exercise priority and power.
    /// @details Only powered opening stock receives trunk room.
    TEST(RegionalPumps, Contention)
    {
        TransferSession run(region(), decode(inputs()).treatment);
        CollectionInput i = drive(1).transfer;
        i.incoming[51] = { "f", 4 };
        run.step(local(1, 4), i, { 1, { } });
        i.incoming.clear();
        i.power[50] = false;
        EXPECT_EQ(run.step(local(2), i, { 2, { } }).stations.balances.at(50).closing, 4);
        i.power[50] = true;
        EXPECT_EQ(run.step(local(3), i, { 3, { } }).stations.balances.at(50).admitted, 4);
    }
    /// @brief Retain batches until due.
    /// @details Treatment receives only mature stock.
    TEST(TransferTransit, Deadline)
    {
        TransferSession run(region(), decode(inputs()).treatment);
        CollectionInput i = drive(1).transfer;
        run.step(local(1, 5), i, { 1, { } });
        EXPECT_EQ(run.step(local(2), i, { 2, { } }).transit.at(80).at(3), 5);
        EXPECT_EQ(run.step(local(3), i, { 3, { } }).treatment.stock.at(20), 5);
        TransferPlan p = region();
        p.mains.at(80).delay = std::numeric_limits<uint64_t>::max();
        TransferSession late(p, decode(inputs()).treatment);
        late.step(local(1, 5), i, { 1, { } });
        EXPECT_THROW(late.step(local(2), i, { 2, { } }), std::overflow_error);
        EXPECT_EQ(late.last().stations.balances.at(50).closing, 5);
        i.offDuty.insert(50);
        EXPECT_EQ(late.step(local(2), i, { 2, { } }).stock.at(80), 0);
    }
    /// @brief Exercise a blocked main.
    /// @details No new intake can exceed free space.
    TEST(TransferPressure, Resume)
    {
        TransferSession run(region(), decode(inputs()).treatment);
        CollectionInput i = drive(1).transfer;
        run.step(local(1, 5), i, { 1, { } });
        EXPECT_EQ(run.bound(pulse(2).collection).terminals.at(20), 1);
        run.step(local(2, 1), i, { 2, { } });
        i.terminals[80] = 0;
        EXPECT_EQ(run.step(local(3), i, { 3, { } }).stock.at(80), 5);
        i.terminals[80] = 3;
        EXPECT_EQ(run.step(local(4), i, { 4, { } }).stock.at(80), 3);
        EXPECT_EQ(run.last().transit.at(80).at(3), 2);
        EXPECT_EQ(run.last().transit.at(80).at(5), 1);
        TreatmentPlan full = decode(inputs()).treatment;
        full.stores.front().initial = 6;
        TransferSession closed(region(), full);
        i = drive(1).transfer;
        for (uint64_t tick = 1; tick <= 3; ++tick)
            closed.step(local(tick, tick == 1 ? 5 : 0), i, { tick, { }, { }, { 40 } });
        EXPECT_EQ(closed.last().transit.at(80).at(3), 5);
        EXPECT_EQ(closed.step(local(4), i, { 4, { } }).stock.at(80), 5);
        EXPECT_EQ(closed.step(local(5), i, { 5, { } }).stock.at(80), 2);
        EXPECT_EQ(closed.step(local(6), i, { 6, { } }).stock.at(80), 0);
    }
    /// @brief Reject duplicate writers.
    /// @details Preserve explicit zero separately from unknown.
    TEST(TransferImports, Unknown)
    {
        TransferSession run(region(), decode(inputs()).treatment);
        CollectionInput i = drive(1).transfer;
        i.incoming[50] = { "f", 1 };
        EXPECT_THROW(run.step(local(1), i, { 1, { } }), std::invalid_argument);
        i.incoming.clear();
        EXPECT_TRUE(run.step(local(1), i, { 1, { } }).imports.empty());
        i.incoming[51] = { "f", 0 };
        EXPECT_TRUE(run.step(local(2), i, { 2, { } }).imports.contains(51));
    }
    /// @brief Reject conflicting writers.
    /// @details Direct admission remains available without a pump.
    TEST(TransferSettlement, Direct)
    {
        TransferSession run({ }, decode(inputs()).treatment);
        EXPECT_THROW(run.step(local(1, 2), { }, { 1, { { 20, 1, "f", 2 } } }), std::invalid_argument);
        EXPECT_EQ(run.step(local(1, 2), { }, { 1, { } }).treatment.stock.at(20), 2);
    }
    /// @brief Demand an independent pin.
    /// @details A complete register installs.
    TEST(TransferOpening, Pinned)
    {
        ContinuousStore s;
        ContinuousPlan p = decode(inputs());
        p.transfer = region();
        EXPECT_THROW(install(s, p), std::invalid_argument);
        EXPECT_FALSE(installed().digest().empty());
    }
    /// @brief Roll back late failures.
    /// @details Confirm the local handoff independently of treatment.
    TEST(TransferCommit, Retry)
    {
        ContinuousPlay run = installed().start();
        ContinuousInput i = drive(1);
        i.confirmations = std::map<Id, Microlitres> { { 20, 0 } };
        EXPECT_THROW(run.step(i), std::invalid_argument);
        EXPECT_EQ(run.step(drive(1))->stations.balances.at(50).closing, 5);
    }
    /// @brief Count mobile stock.
    /// @details Compare the batch schedule as well as aggregate levels.
    TEST(TransferAudit, Balance)
    {
        ContinuousPlay run = installed().start();
        ContinuousInput i = drive(1);
        i.transfer.incoming[51] = { "f", 2 };
        run.step(i);
        DispatchPoint a = dispatchPoint(run, nullptr);
        run.step(drive(2));
        DispatchPoint b = dispatchPoint(run, &a);
        EXPECT_TRUE(matchesDispatch(b, b));
        EXPECT_EQ(b.stocks.at(80), 5);
        EXPECT_EQ(b.stocks.at(51), 2);
        DispatchPoint changed = b;
        changed.transit.clear();
        EXPECT_FALSE(matchesDispatch(b, changed));
    }
    /// @brief Assess a timed outage.
    /// @details A queued batch precludes premature recovery.
    TEST(TransferIncident, Backlog)
    {
        ContinuousStore s = installed();
        IncidentStudy i { s.digest(), IncidentKind::Station, 50, 2, 2, 3, { 2 }, { 4 }, { drive(1), drive(2), drive(3) } };
        EXPECT_EQ(replayIncident(s, i).status, Verdict::Fail);
        i.inputs.clear();
        for (uint64_t tick = 1; tick <= 7; ++tick) {
            ContinuousInput input = drive(tick);
            input.supply.requests[2] = 0;
            i.inputs.push_back(input);
        }
        i.recoverBy = 7;
        IncidentTrace recovered = replayIncident(s, i);
        EXPECT_EQ(recovered.status, Verdict::Pass);
        EXPECT_EQ(recovered.recoveredAt, 6);
        i.target = 99;
        EXPECT_EQ(replayIncident(s, i).status, Verdict::Unevaluated);
    }
    /// @brief Verify installed workload dimensions for regional transfers.
    /// @details The direct control has eight nodes and four links. Two wells and one trunk
    /// add three stocks, three station arcs and one delivery to the treatment feed.
    TEST(WorkloadIdentity, RegionalDimensions)
    {
        TrialSpec spec { installed().digest(), "build", "cpu", "headless", 8, 4, 1, 2 };
        EXPECT_THROW(measureContinuous(spec, [] { }, installed, drive), std::runtime_error);
        spec.nodes = 11;
        EXPECT_THROW(measureContinuous(spec, [] { }, installed, drive), std::runtime_error);
        spec.links = 8;
        EXPECT_NO_THROW(measureContinuous(spec, [] { }, installed, drive));
    }
}

}
