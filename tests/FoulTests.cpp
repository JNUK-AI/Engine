#include <algorithm>
#include <gtest/gtest.h>
#include <orion/Foul.h>

namespace Orion::Tests {
namespace {
    /// @brief Build an exact-head lift.
    /// @details Two metres of rise and three of design loss.
    /// @return Commissionable equipment.
    TransferStation station()
    {
        PipeProfile pipe { 1, 3, 1, 5 };
        pipe.power = 7;
        pipe.rising = RisingMain { { "f", "c", "s" }, 1, 5, 3, 6 };
        return { { 10, 2, 0 }, pipe, true, true };
    }
    /// @brief Declare a two-reach chain and an alternative lift.
    /// @details Independent measured inverts fix the downstream reach.
    /// @return Synthetic route study.
    FoulStudy study()
    {
        FoulStudy s;
        s.network = { { "f", "c", "s" }, { { 10, 1, 2, "f", 1 }, { 11, 2, 3, "f", 1 }, { 12, 1, 2, "f", .1 } }, { { 3, "f" } } };
        s.store = { 1, { 0, 0, 0 }, "f", 5, 10 };
        s.limits = { 1, 4, .05, .8, .2 };
        GravityReach a { 10, 1, 2, { { { 0, 10, 0 }, 8 }, { { 10, 10, 0 } } }, 1, 1 };
        GravityReach b { 11, 2, 3, { { { 10, 10, 0 }, 7 }, { { 20, 9, 0 }, 6 } }, 1, 1 };
        s.alternatives = { { "lift", { b }, 12, station(), true }, { "gravity", { a, b } } };
        return s;
    }
    /// @brief Rank eligible paths with stable ties.
    /// @details Direction and terminal identity are mandatory.
    TEST(FoulPaths, Direction)
    {
        FoulStudy s = study();
        s.alternatives.erase(s.alternatives.begin());
        FoulAlternative other = s.alternatives.front();
        other.key = "alternate";
        s.alternatives.push_back(other);
        EXPECT_EQ(completeFoul(s).selected, "alternate");
        std::ranges::reverse(s.alternatives);
        EXPECT_EQ(completeFoul(s).selected, "alternate");
        s.network.arcs[0].permitted = false;
        EXPECT_EQ(completeFoul(s).reviews.at("gravity").failedReach, 10u);
        s = study();
        s.network.terminals[3] = "c";
        EXPECT_FALSE(completeFoul(s).selected);
        s.network.terminals[3] = "f";
        EXPECT_EQ(completeFoul(s).origin->path, (std::vector<Id> { 10, 11 }));
    }
    /// @brief Preserve observed cover and obstruction evidence.
    /// @details The detour changes the middle sample only.
    TEST(FoulGeometry, Detour)
    {
        FoulStudy s = study();
        s.alternatives.erase(s.alternatives.begin());
        s.walls = { { 30, GeometryPath { { 5, 8, -1 }, { 5, 8, 1 } }, .4 } };
        EXPECT_EQ(completeFoul(s).reviews.at("gravity").failedReach, 10u);
        FoulAlternative detour = s.alternatives.front();
        detour.key = "detour";
        detour.gravity[0].id = 14;
        detour.gravity[0].samples.insert(detour.gravity[0].samples.begin() + 1, InvertSample { { 5, 10, 4 } });
        s.network.arcs.push_back({ 14, 1, 2, "f", 2 });
        s.alternatives.push_back(detour);
        FoulDecision d = completeFoul(s);
        EXPECT_EQ(d.selected, "detour");
        EXPECT_EQ(d.reviews.at("detour").geometry->profiles.at(11).bases.front(), EvidenceClass::Surveyed);
        s.alternatives.back().gravity[0].samples.front().terrain.y = 9;
        EXPECT_FALSE(completeFoul(s).selected);
        EXPECT_EQ(s.walls.front().centreline.front().y, 8);
    }
    /// @brief Evaluate pumps only after gravity fails.
    /// @details Independent permissions and power are required.
    TEST(FoulLiftOrder, Permission)
    {
        FoulStudy s = study();
        FoulAlternative& lift = s.alternatives.front();
        lift.lift->pipe.power.reset();
        EXPECT_EQ(completeFoul(s).reviews.at("lift").status, FoulStatus::Deferred);
        s.network.arcs.front().permitted = false;
        EXPECT_FALSE(completeFoul(s).selected);
        lift.lift->pipe.power = 7;
        lift.authorised = false;
        EXPECT_FALSE(completeFoul(s).selected);
        lift.authorised = true;
        EXPECT_EQ(completeFoul(s).selected, "lift");
    }
    /// @brief Test physical thresholds.
    /// @details Reverse links and invalid downstream falls withhold a candidate.
    TEST(FoulLiftDuty, Head)
    {
        FoulStudy s = study();
        s.alternatives.pop_back();
        s.alternatives.front().lift->pipe.gain = 4.99;
        EXPECT_FALSE(completeFoul(s).selected);
        s.alternatives.front().lift->pipe.gain = 5;
        EXPECT_TRUE(completeFoul(s).selected);
        s.store.capacity = 4;
        s.store.initial = 4;
        EXPECT_FALSE(completeFoul(s).selected);
        s.store.capacity = 10;
        std::swap(s.network.arcs.back().from, s.network.arcs.back().to);
        EXPECT_FALSE(completeFoul(s).selected);
        std::swap(s.network.arcs.back().from, s.network.arcs.back().to);
        s.alternatives.front().gravity[0].samples.back().observed = 7;
        EXPECT_EQ(completeFoul(s).reviews.at("lift").failedReach, 11u);
    }
    /// @brief Prepare competing branches.
    /// @details Only branch one receives the delayed share.
    /// @return Small shared terminal.
    FoulPlan plan()
    {
        FoulPlan p;
        p.collection.network = { { "f", "c", "s" }, { { 10, 1, 3, "f", 1 }, { 20, 2, 3, "f", 1 } }, { { 3, "f" } } };
        p.collection.origins[1] = { { 1, { 0, 0, 0 }, "f", 5, 5 }, { 10 } };
        p.collection.origins[2] = { { 2, { 0, 0, 1 }, "f", 4, 5 }, { 20 } };
        p.routes[9] = { 1, "f", 8000 };
        return p;
    }
    /// @brief Declare an intake and link budgets.
    /// @details The intake binds before either link.
    /// @return One powered tick.
    CollectionInput input()
    {
        CollectionInput i;
        i.links = { { 10, 10 }, { 20, 10 } };
        i.terminals[3] = 6;
        i.power[7] = true;
        return i;
    }
    /// @brief Create a partial delivery.
    /// @details Matching service and hydraulic records share the grant.
    /// @param tick Sequence from one.
    /// @param amount Accepted whole microlitres.
    /// @return Detached potable step.
    PotableFrame grant(uint64_t tick, Microlitres amount = 0)
    {
        PotableFrame f;
        f.tick = tick;
        f.balance.status = SolveStatus::Converged;
        f.readings[9] = { true, 10, amount, 10 - amount, 30, PressureBand::Within };
        f.hydraulics.delivery[9] = { 10, amount };
        return f;
    }
    /// @brief Measure returns against delivery.
    /// @details A mismatched observation cannot advance the tick.
    TEST(FoulGrants, Partial)
    {
        FoulSession run(plan());
        PotableFrame f = grant(1, 4);
        f.readings[9].delivered = 10;
        EXPECT_THROW(run.preview(f, input()), std::invalid_argument);
        FoulFrame first = run.step(grant(1, 4), input(), { { 3, 6 } });
        EXPECT_EQ(first.services.at(9).queued, 3);
        EXPECT_EQ(first.services.at(9).consumed, 1);
        EXPECT_EQ(first.collection.balances.at(1).incoming, 0);
        EXPECT_EQ(run.preview(grant(2), input()).collection.balances.at(1).incoming, 3);
    }
    /// @brief Retain the fractional remainder by property.
    /// @details A disconnected return is never added to storage.
    TEST(FoulCarry, Replay)
    {
        FoulPlan p = plan();
        FoulSession run(p);
        PotableFrame f = grant(1, 1);
        EXPECT_EQ(run.step(f, input(), { { 3, 6 } }).services.at(9).fractionCarry, 8000);
        EXPECT_THROW(run.preview(f, input()), std::invalid_argument);
        EXPECT_THROW(run.preview(grant(3), input()), std::invalid_argument);
        EXPECT_EQ(run.step(grant(2, 1), input(), { { 3, 3 } }).services.at(9).queued, 1);
        p.routes.at(9).receiver = 0;
        FoulFrame detached = FoulSession(p).preview(grant(1, 5), input());
        EXPECT_EQ(detached.services.at(9).disconnected, 4);
        EXPECT_EQ(detached.services.at(9).queued, 0);
    }
    /// @brief Allocate only available intake.
    /// @details Reach ordering cannot affect terminal contention.
    TEST(FoulReservations, Shared)
    {
        FoulPlan p = plan();
        CollectionInput i = input();
        FoulFrame first = FoulSession(p).preview(grant(1), i);
        EXPECT_EQ(first.collection.balances.at(2).excess, 3);
        std::ranges::reverse(p.collection.network.arcs);
        EXPECT_EQ(FoulSession(p).preview(grant(1), i).collection.balances.at(2).admitted, 1);
        i.links[10] = 2;
        EXPECT_EQ(FoulSession(p).preview(grant(1), i).collection.balances.at(2).admitted, 4);
    }
    /// @brief Reject partial acknowledgements.
    /// @details A retry uses identical opening stock.
    TEST(FoulReceipts, Atomic)
    {
        FoulSession run(plan());
        EXPECT_THROW(run.step(grant(1, 5), input(), { }), std::invalid_argument);
        EXPECT_THROW(run.step(grant(1, 5), input(), { { 3, 5 } }), std::invalid_argument);
        EXPECT_THROW(run.step(grant(1, 5), input(), { { 3, 6 }, { 4, 0 } }), std::invalid_argument);
        EXPECT_EQ(run.step(grant(1, 5), input(), { { 3, 6 } }).collection.balances.at(1).opening, 5);
        EXPECT_EQ(run.preview(grant(2), input()).collection.balances.at(1).incoming, 4);
    }
    /// @brief Persist wet well and pending stock.
    /// @details A closed terminal prevents even an energised pump from transferring.
    TEST(FoulRecovery, Trip)
    {
        FoulPlan p = plan();
        p.collection.origins.erase(2);
        p.collection.origins.at(1).lift = station();
        p.authorisedLifts.insert(1);
        FoulSession run(p);
        CollectionInput i = input();
        i.power[7] = false;
        i.incoming[1] = { "f", 1 };
        EXPECT_EQ(run.step(grant(1, 5), i, { { 3, 0 } }).held.at(1), 1);
        i.incoming.clear();
        i.power[7] = true;
        i.terminals[3] = 0;
        FoulSession replay = run;
        EXPECT_EQ(run.step(grant(2), i, { { 3, 0 } }).held.at(1), 5);
        EXPECT_EQ(replay.step(grant(2), i, { { 3, 0 } }).held.at(1), 5);
        i.terminals[3] = 6;
        FoulFrame restored = run.step(grant(3), i, { { 3, 5 } });
        EXPECT_EQ(restored.collection.balances.at(1).closing, 5);
        EXPECT_EQ(restored.held.at(1), 0);
        EXPECT_EQ(replay.step(grant(3), i, { { 3, 5 } }).held, restored.held);
    }
    /// @brief Bound explicit surface exchange.
    /// @details Reject missing and incompatible receiving stores.
    TEST(FoulSurface, Capacity)
    {
        FoulPlan p = plan();
        p.collection.outlets[30] = { "f", 3 };
        p.collection.origins.at(1).relief = 30;
        EXPECT_THROW(FoulSession { p }, std::invalid_argument);
        p.surfaces[30] = { 30, { 0, 0, 0 }, "c", 1, 3 };
        EXPECT_THROW(FoulSession { p }, std::invalid_argument);
        p.surfaces.at(30).service = "f";
        FoulSession run(p);
        CollectionInput i = input();
        i.terminals[3] = 0;
        i.incoming[1] = { "f", 5 };
        FoulFrame full = run.step(grant(1), i, { { 3, 0 } });
        EXPECT_EQ(full.held.at(1), 3);
        EXPECT_EQ(full.surfaceStock.at(30), 3);
        i.incoming.clear();
        EXPECT_EQ(run.step(grant(2), i, { { 3, 0 } }).collection.surcharge.at(30), 0);
        EXPECT_EQ(run.step(grant(3), input(), { { 3, 6 } }).collection.balances.at(1).closing, 3);
    }
    /// @brief Reconcile real supply frames across an unknown request.
    /// @details Distinct origin and junction IDs must preserve the prior offer.
    TEST(FoulGrants, SupplySession)
    {
        PotablePlan supply;
        DistributionPlan& d = supply.network;
        d.graph.nodes = { { 8, { 0, 0, 0 }, "water", 8, 10 }, { 9, { 1, 0, 0 }, "water", 4, 20 } };
        d.graph.links = { { 11, 8, 9, { } } };
        d.heads = { { 8, { 30, 0, { }, true } }, { 9, { 10, 0, { }, { }, true } } };
        d.pipes = { { 11, { 1, .00024 } } };
        d.sites = { { 9, { 10, 10, 80 } } };
        supply.feeds = { { 8, { SupplyKind::Import, "water", 10, 6, true }, 9, EvidenceClass::Assumed, "import/1" } };
        PotableSession source(supply);
        FoulPlan p = plan();
        p.collection.origins[41] = p.collection.origins.at(1);
        p.collection.origins.erase(1);
        p.routes.at(9).receiver = 41;
        FoulSession run(p);
        FoulFrame first = run.step(source.step(), input(), { { 3, 6 } });
        EXPECT_EQ(first.services.at(9).queued, 3);
        SupplyInterval missing;
        missing.requests[9] = std::nullopt;
        FoulFrame next = run.step(source.step(missing), input(), { { 3, 3 } });
        EXPECT_EQ(next.services.at(9).offered, 3);
        EXPECT_EQ(next.collection.balances.at(41).incoming, 3);
        EXPECT_EQ(next.services.at(9).queued, 0);
        EXPECT_EQ(next.services.at(9).fractionCarry, 2000);
    }
    /// @brief Protect aggregation against overflow.
    /// @details Retry the same delayed share without the excessive infiltration.
    TEST(FoulCarry, Overflow)
    {
        FoulSession run(plan());
        run.step(grant(1, 5), input(), { { 3, 6 } });
        CollectionInput i = input();
        i.incoming[1] = { "f", std::numeric_limits<Microlitres>::max() };
        EXPECT_THROW(run.preview(grant(2), i), std::overflow_error);
        EXPECT_EQ(run.step(grant(2), input(), { { 3, 3 } }).collection.balances.at(1).incoming, 4);
    }
}

}
