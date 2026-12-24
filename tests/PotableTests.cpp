#include <algorithm>
#include <gtest/gtest.h>
#include <orion/Potable.h>

namespace orion::Tests {
namespace {
    /// @brief Make a project-declared bounded import.
    /// @details Its location is never inferred from any neighbouring node.
    /// @return A fictional source with a finite allowance.
    PotableFeed feed()
    {
        return { 1, { SupplyKind::Import, "water", 10, 6, true }, 9, EvidenceClass::Assumed, "import/1" };
    }
    /// @brief Open two independent districts.
    /// @details Supplies and reserves are whole microlitres, heads are metres.
    /// @return Fresh opening with an ordinary main and a powered standby.
    PotablePlan district()
    {
        PotablePlan p;
        p.feeds = { feed() };
        p.reserves = { { 3, 2 } };
        DistributionPlan& d = p.network;
        d.graph.nodes = { { 1, { 0, 0, 0 }, "water", 8, 10 }, { 2, { 1, 0, 0 }, "water", 4, 20 }, { 3, { 4, 0, 0 }, "water", 5, 20 }, { 4, { 5, 0, 0 }, "water", 2, 20 } };
        d.graph.links = { { 11, 1, 2, { } }, { 12, 3, 4, { } } };
        d.heads = { { 1, { 30, 0, { }, true } }, { 2, { 10, 0, { }, { }, true } }, { 3, { 20 } }, { 4, { 10, 0, { }, { }, true } } };
        d.pipes = { { 11, { 1, .00024 } }, { 12, { 1, .00018, 1, 1 } } };
        d.sites = { { 2, { 4, 10, 80 } }, { 4, { 2, 10, 80 } } };
        return p;
    }
    /// @brief Keep evidence and operating eligibility separate.
    /// @details An explicit source role requires a matching offer.
    TEST(FeedPortfolio, Binding)
    {
        PotablePlan p = district();
        p.feeds.clear();
        EXPECT_THROW(PotableSession { p }, std::invalid_argument);
        p.feeds = { feed(), feed() };
        EXPECT_THROW(PotableSession { p }, std::invalid_argument);
        p.feeds.pop_back();
        p.feeds.front().offer.fluid = "raw";
        EXPECT_THROW(PotableSession { p }, std::invalid_argument);
        p.feeds = { feed() };
        p.feeds.front().reference = "unversioned";
        EXPECT_THROW(PotableSession { p }, std::invalid_argument);
        p.feeds.front().basis = EvidenceClass::Surveyed;
        p.feeds.front().reference = "dataset/port";
        p.feeds.front().offer.authorised = false;
        PotableSession run(p);
        EXPECT_EQ(run.feeds().at(1).basis, EvidenceClass::Surveyed);
        EXPECT_EQ(run.step().remaining.at(1), 9);
        p.feeds.front().basis = EvidenceClass::Inferred;
        p.feeds.front().reference = "rule/2";
        EXPECT_EQ(PotableSession(p).step().hydraulics.input.at(1).accepted, 0);
    }
    /// @brief Charge only admitted volume.
    /// @details The first admission is room limited and an outage preserves budget.
    TEST(FeedBudget, Exhaustion)
    {
        PotableSession run(district());
        PotableFrame first = run.step();
        EXPECT_EQ(first.hydraulics.input.at(1).accepted, 2);
        EXPECT_EQ(first.remaining.at(1), 7);
        SupplyInterval off;
        off.outage.sources.insert(1);
        EXPECT_EQ(run.step(off).remaining.at(1), 7);
        EXPECT_EQ(run.step().remaining.at(1), 3);
        EXPECT_EQ(run.step().remaining.at(1), 0);
        EXPECT_EQ(run.step().hydraulics.input.at(1).accepted, 0);
        EXPECT_EQ(first.remaining.at(1), 7);
    }
    /// @brief Declare alternative directed reaches.
    /// @details An excluded shortcut competes with a wrong-class feed and a loop.
    /// @return One-zone candidate with shared demand and reserve refill.
    MainStudy study()
    {
        MainStudy s;
        s.zone = "hill";
        s.policy = { 1, 10, 100, { { 1, 1, 5 }, { 2, 1, 10 } } };
        s.feeds = { feed() };
        s.edges = { { "short", 1, 3, "water", 1, false }, { "raw", 1, 3, "raw", 1 }, { "back", 3, 1, "water", 1 }, { "trunk", 1, 2, "water", 2 }, { "branch", 2, 3, "water", 1 }, { "loop", 3, 2, "water", 1 } };
        s.loads = { { "a", 2, { 4000000, 0 }, { } }, { "b", 3, { 0, 4000000 }, { 0, 1000000 } }, { "c", 5, { 0, 0 }, { } } };
        return s;
    }
    /// @brief Apply direction, exclusion and class eligibility.
    /// @details No offer or permission is implied by a corridor.
    TEST(MainFrontiers, Directed)
    {
        MainStudy s = study();
        MainDesign r = completeMains(s);
        EXPECT_EQ(r.paths.at("b").edges, (std::vector<std::string> { "trunk", "branch" }));
        EXPECT_EQ(r.paths.at("c").hold, MainHold::NoPath);
        s.feeds.front().budget = 0;
        EXPECT_EQ(completeMains(s).paths.at("a").hold, MainHold::NoFeed);
        s.feeds = { feed() };
        s.edges.front().allowed = true;
        EXPECT_EQ(completeMains(s).paths.at("b").edges, (std::vector<std::string> { "short" }));
        s.edges.front().cost = 0;
        EXPECT_THROW(completeMains(s), std::invalid_argument);
    }
    /// @brief Check deterministic ties and recovery.
    /// @details Equal routes keep the smaller source and final edge identifiers.
    TEST(MainPaths, Stable)
    {
        MainStudy s = study();
        s.edges.push_back({ "alternate", 2, 3, "water", 1 });
        s.edges.push_back({ "other", 7, 3, "water", 3 });
        PotableFeed second = feed();
        second.port = 7;
        s.feeds.push_back(second);
        MainDesign first = completeMains(s);
        std::ranges::reverse(s.feeds);
        std::ranges::reverse(s.edges);
        std::ranges::reverse(s.loads);
        EXPECT_EQ(completeMains(s).paths, first.paths);
        EXPECT_EQ(first.paths.at("b").source, 1);
        EXPECT_EQ(first.paths.at("b").edges.back(), "alternate");
        s.edges.push_back({ "new", 3, 5, "water", 1 });
        EXPECT_EQ(completeMains(s).paths.at("c").hold, MainHold::None);
    }
    /// @brief Recompute concurrent grants after changing the route.
    /// @details A refill occupies the same time grid as service demand.
    TEST(JointMainLoads, Refill)
    {
        MainStudy s = study();
        MainDesign r = completeMains(s);
        EXPECT_EQ(r.mains.at("trunk").peak, 5);
        EXPECT_EQ(r.peakSlot.at("trunk"), 1u);
        s.loads[0].grants = { 0, 4000000 };
        s.edges.back().cost = 2; // Keep the shortcut via the return leg slower than the trunk.
        EXPECT_EQ(completeMains(s).mains.at("trunk").peak, 9);
        s.edges.front().allowed = true;
        EXPECT_EQ(completeMains(s).mains.at("trunk").peak, 4);
        s.loads[1].grants[1] = std::numeric_limits<Microlitres>::max();
        EXPECT_THROW(completeMains(s), std::overflow_error);
        s.loads[1].refill.pop_back();
        EXPECT_THROW(completeMains(s), std::invalid_argument);
    }
    /// @brief Preserve observed bores and reject unsupported branches.
    /// @details Only dependent requests are held when a branch fails.
    TEST(MainHolds, Observed)
    {
        MainStudy s = study();
        s.edges[4].observed = PipeOption { .5, 1, 4 };
        MainDesign r = completeMains(s);
        EXPECT_EQ(r.mains.at("branch").bore.basis, EvidenceClass::Surveyed);
        EXPECT_EQ(r.paths.at("b").hold, MainHold::Capacity);
        EXPECT_EQ(r.paths.at("a").hold, MainHold::None);
        s.edges[4].observed->rated = 5;
        EXPECT_EQ(completeMains(s).paths.at("b").hold, MainHold::None);
        s.policy.catalogue.clear();
        EXPECT_EQ(completeMains(s).paths.at("a").hold, MainHold::Capacity);
    }
    /// @brief Search bounded alternatives from the same opening.
    /// @details Cycles and truncation never publish the last failed attempt.
    TEST(PotableSearch, Limit)
    {
        PotablePlan p = district();
        PotableChoice closed { "closed" }, open { "open" };
        closed.openings[11] = 0;
        open.gains[12] = 2;
        open.storage[3] = { 10, 20 };
        std::vector<SupplyInterval> schedule(2);
        EXPECT_EQ(balancePotable(p, { closed, open }, schedule, 1).status, PotableStatus::Exhausted);
        EXPECT_EQ(balancePotable(p, { closed, closed }, schedule, 2).status, PotableStatus::Cycle);
        PotableSearchResult result = balancePotable(p, { closed, open }, schedule, 2);
        ASSERT_EQ(result.status, PotableStatus::Feasible);
        ASSERT_TRUE(result.accepted);
        EXPECT_EQ(result.accepted->key, "open");
        EXPECT_EQ(result.frames.size(), 2u);
        EXPECT_EQ(result.frames.front().tick, 1u);
        EXPECT_EQ(p.network.pipes.at(11).opening, 1);
    }
    /// @brief Separate physical violations, unknown demand and failed solves.
    /// @details All checks use inclusive pressure and reserve limits.
    TEST(PotableDecision, Outcomes)
    {
        PotablePlan p = district();
        PotableChoice option { "base" };
        for (double head : { 10., 80. }) {
            option.heads[2] = head;
            EXPECT_EQ(balancePotable(p, { option }, { { } }, 1).status, PotableStatus::Feasible);
        }
        option.heads[2] = 81;
        PotableSearchResult rejected = balancePotable(p, { option }, { { } }, 1);
        EXPECT_EQ(rejected.status, PotableStatus::Infeasible);
        EXPECT_TRUE(rejected.frames.empty());
        EXPECT_FALSE(rejected.accepted);
        EXPECT_TRUE(rejected.attempts.front().pressure.contains(2));
        option.heads.clear();
        p.network.sites.at(2).request.reset();
        EXPECT_EQ(balancePotable(p, { option }, { { } }, 1).status, PotableStatus::Incomplete);
        p = district();
        p.network.balance.changes = { { 1, 0 }, { 2, 0 } };
        EXPECT_EQ(balancePotable(p, { option }, { { } }, 1).status, PotableStatus::Nonconverged);
        p.network.balance.iterations = 0;
        EXPECT_THROW(balancePotable(p, { option }, { { } }, 1), std::invalid_argument);
    }
    /// @brief Check outage, reserve depletion and atomic rejection.
    /// @details Unknown requests have no sampled withdrawal.
    TEST(PotableDispatch, Reserve)
    {
        PotableSession session(district());
        SupplyInterval interval;
        interval.outage.sources.insert(1);
        interval.requests[4] = 5;
        PotableFrame first = session.step(interval);
        EXPECT_FALSE(first.readings.at(2).reachable);
        EXPECT_EQ(first.readings.at(4).delivered, 2);
        EXPECT_EQ(first.readings.at(4).shortfall, 3);
        EXPECT_EQ(first.reserveDeficit.at(3), 0);
        interval.requests[99] = 0;
        EXPECT_THROW(session.step(interval), std::invalid_argument);
        interval.requests.erase(99);
        interval.requests[4] = std::nullopt;
        PotableFrame next = session.step(interval);
        EXPECT_EQ(next.tick, 2u);
        EXPECT_FALSE(next.readings.at(4).delivered);
        EXPECT_EQ(next.reserveDeficit.at(3), 2);
        EXPECT_EQ(next.remaining, first.remaining);
        EXPECT_EQ(session.step().readings.at(4).delivered, 0);
    }
    /// @brief Reopen equipment without resetting the session.
    /// @details A closed reversible link stays sealed against reverse pressure.
    TEST(PotableRecovery, Controls)
    {
        PotableSession baseline(district()), run(district());
        SupplyInterval outage;
        outage.outage.valves.insert(11);
        PotableFrame closed = run.step(outage);
        EXPECT_EQ(closed.hydraulics.flow.at(11).accepted, 0);
        EXPECT_EQ(closed.readings.at(4).delivered, baseline.step().readings.at(4).delivered);
        EXPECT_TRUE(run.step().readings.at(2).reachable);
        PotablePlan p = district();
        p.network.graph.nodes.push_back({ 5, { 6, 0, 0 }, "water", 10, 20 });
        p.network.graph.links.push_back({ 13, 3, 5, { }, true });
        p.network.heads[5] = { 50 };
        p.network.pipes[13] = { 1, .00012 };
        outage.outage.valves.insert(13);
        outage.outage.pumps.insert(12);
        PotableSession reverse(p);
        closed = reverse.step(outage);
        EXPECT_EQ(closed.hydraulics.flow.at(13).accepted, 0);
        EXPECT_EQ(closed.hydraulics.flow.at(12).accepted, 0);
        PotableFrame restored = reverse.step();
        EXPECT_LT(restored.hydraulics.flow.at(13).accepted, 0);
        EXPECT_GT(restored.hydraulics.flow.at(12).accepted, 0);
    }
    /// @brief Retry an isolated free junction from its original stock.
    /// @details Only a successful solution can charge the allowance.
    TEST(PotableDispatch, Rollback)
    {
        PotablePlan p = district();
        p.network.balance.changes[2] = 0;
        PotableSession run(p);
        SupplyInterval outage;
        outage.outage.valves.insert(11);
        PotableFrame failed = run.step(outage);
        EXPECT_NE(failed.balance.status, SolveStatus::Converged);
        EXPECT_EQ(failed.tick, 0u);
        EXPECT_TRUE(failed.readings.empty());
        PotableFrame resumed = run.step();
        ASSERT_EQ(resumed.tick, 1u);
        EXPECT_EQ(resumed.remaining.at(1), 7);
        EXPECT_EQ(resumed.stock, PotableSession(p).step().stock);
    }
}

}
