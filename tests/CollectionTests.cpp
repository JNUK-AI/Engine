#include <algorithm>
#include <gtest/gtest.h>
#include <orion/Collection.h>

namespace Orion::Tests {
namespace {
    /// @brief Build two equal routes and a cycle.
    /// @details A forbidden shortcut and runoff edge cannot complete a sanitary branch.
    /// @return Independent routing fixture.
    CollectorMap routes()
    {
        return { { "f", "c", "s" }, { { 12, 1, 2, "f", 1 }, { 21, 2, 1, "f", 0 }, { 13, 1, 3, "f", 1 }, { 24, 2, 4, "f", 1 }, { 34, 3, 4, "f", 1 }, { 15, 1, 5, "s", 0 }, { 14, 1, 4, "f", 0, false } }, { { 4, "f" }, { 5, "s" } } };
    }
    /// @brief Avoid upstream and wrong-class alternatives.
    /// @details No terminal yields an explicit failure.
    TEST(CollectorContinuation, Detour)
    {
        CollectorMap m = routes();
        CollectorExtension r = extendCollector(m, 1, "f", 10, { 2 });
        EXPECT_EQ(r.path, (std::vector<Id> { 13, 34 }));
        EXPECT_EQ(r.cost, 2);
        EXPECT_EQ(r.terminal, 4u);
        m.terminals[4] = "c";
        EXPECT_EQ(extendCollector(m, 1, "f", 10).status, ExtensionStatus::Unreachable);
        m.arcs.front().cost = -1;
        EXPECT_THROW(extendCollector(m, 1, "f", 10), std::invalid_argument);
        m.arcs.front().cost = std::numeric_limits<double>::infinity();
        EXPECT_THROW(extendCollector(m, 1, "f", 10), std::invalid_argument);
    }
    /// @brief Respect the settlement budget.
    /// @details Tie breaks survive enumeration changes.
    TEST(ExtensionBounds, Stable)
    {
        CollectorMap m = routes();
        CollectorExtension r = extendCollector(m, 1, "f", 3);
        EXPECT_EQ(r.status, ExtensionStatus::Exhausted);
        EXPECT_EQ(r.settled, 3u);
        EXPECT_TRUE(r.path.empty());
        EXPECT_FALSE(r.cost);
        EXPECT_THROW(extendCollector(m, 1, "f", 0), std::invalid_argument);
        EXPECT_EQ(extendCollector(m, 1, "f", 4).path, (std::vector<Id> { 12, 24 }));
        std::ranges::reverse(m.arcs);
        EXPECT_EQ(extendCollector(m, 1, "f", 4).path, (std::vector<Id> { 12, 24 }));
    }
    /// @brief Define a surveyed downstream joint.
    /// @details The upstream end is adjustable within cover limits.
    /// @return Ordered chain in metres.
    std::vector<GravityReach> chain()
    {
        return { { 10, 1, 2, { { { 0, 10, 0 }, 8 }, { { 10, 10, 0 } } }, 1, 1 }, { 11, 2, 3, { { { 10, 10, 0 }, 7 }, { { 20, 9, 0 }, 6 } }, 1, 1 } };
    }
    const GravityLimits limits { 1, 4, .05, .8, .2 }; ///< Cover, grade, bore and wall gap.
    /// @brief Refit only derived levels at a joint.
    /// @details Preserve observed levels and distinguish local faults.
    TEST(ProfileCompatibility, Joint)
    {
        std::vector<GravityReach> reaches = chain();
        GravityReview r = reviewGravity(reaches, limits);
        ASSERT_TRUE(r.accepted);
        EXPECT_EQ(r.profiles.at(10).inverts.back(), 7);
        EXPECT_EQ(r.profiles.at(10).bases.back(), EvidenceClass::Derived);
        EXPECT_EQ(r.profiles.at(11).bases.front(), EvidenceClass::Surveyed);
        reaches[0].samples.back().observed = 7.5;
        EXPECT_TRUE(reviewGravity(reaches, limits).joints.contains(2));
        reaches = chain();
        reaches[1].samples.back().observed = 7;
        EXPECT_TRUE(reviewGravity(reaches, limits).profiles.at(11).failedSpan.has_value());
        reaches = chain();
        reaches[0].samples.front().observed = 9;
        EXPECT_FALSE(reviewGravity(reaches, limits).accepted);
        reaches = chain();
        reaches[1].bore = .7;
        EXPECT_TRUE(reviewGravity(reaches, limits).undersized.contains(11));
    }
    /// @brief Test wall proximity and missing data independently.
    /// @details A declared joint is exempt, an unrelated crossing is checked.
    TEST(CollectionClearance, Crossing)
    {
        WallTrace wall { 30, GeometryPath { { 5, 8, -1 }, { 5, 8, 1 } }, .4 };
        GravityReview r = reviewGravity(chain(), limits, { wall });
        ASSERT_FALSE(r.accepted);
        ASSERT_EQ(r.crossings.size(), 1u);
        EXPECT_EQ(r.crossings.front().first, 10u);
        wall.centreline = GeometryPath { { 5, 3, -1 }, { 5, 3, 1 } };
        EXPECT_TRUE(reviewGravity(chain(), limits, { wall }).accepted);
        wall.centreline.clear();
        r = reviewGravity(chain(), limits, { wall });
        EXPECT_TRUE(r.unknown.contains(30));
        EXPECT_FALSE(r.accepted);
        std::vector<GravityReach> reaches = chain();
        reaches[0].outside.reset();
        EXPECT_TRUE(reviewGravity(reaches, limits).unknown.contains(10));
    }
    /// @brief Supply a pumped well and a gravity branch with a common trunk.
    /// @details One fixed step at three litres per second transfers 50000 microlitres.
    /// @return Complete fictional plan.
    CollectionPlan plan()
    {
        CollectionPlan p;
        p.network = { { "f", "c", "s" }, { { 10, 1, 3, "f", 1 }, { 20, 2, 3, "f", 1 }, { 30, 3, 4, "f", 1 } }, { { 4, "f" } } };
        PipeProfile pipe { 1, 3, 1, 5 };
        pipe.power = 7;
        pipe.rising = RisingMain { p.network.classes, 10000, 80000, 3, 6 };
        p.origins[1] = { { 1, { 0, 0, 0 }, "f", 100000, 100000 }, { 10, 30 }, TransferStation { { 1, 2, 0 }, pipe, true, true } };
        p.origins[2] = { { 2, { 0, 0, 1 }, "f", 50000, 50000 }, { 20, 30 } };
        return p;
    }
    /// @brief Set one common slot budget.
    /// @details Keep a single microlitre after serving the lift.
    /// @return Powered input.
    CollectionInput slot()
    {
        CollectionInput s;
        s.links = { { 10, 100000 }, { 20, 50000 }, { 30, 100000 } };
        s.terminals = { { 4, 50001 } };
        s.power[7] = true;
        return s;
    }
    /// @brief Require permitted sites, endpoints and sufficient installed gain.
    /// @details Restore the exact head requirement after rejection.
    TEST(TransferStations, Eligibility)
    {
        CollectionPlan p = plan();
        TransferStation& lift = *p.origins[1].lift;
        lift.pipe.gain = 4.99;
        EXPECT_THROW(CollectionSession { p }, std::invalid_argument);
        lift.pipe.gain = 5;
        lift.site = false;
        EXPECT_THROW(CollectionSession { p }, std::invalid_argument);
        lift.site = true;
        lift.receiver = false;
        EXPECT_THROW(CollectionSession { p }, std::invalid_argument);
        lift.receiver = true;
        EXPECT_NO_THROW(CollectionSession { p });
    }
    /// @brief A second path cannot bypass a rising main's controls.
    /// @details Independent branches may still share the gravity trunk.
    TEST(TransferStations, ExclusivePump)
    {
        CollectionPlan p = plan();
        p.network.arcs.push_back({ 21, 2, 1, "f", 1 });
        p.origins.at(2).path = { 21, 10, 30 };
        EXPECT_THROW(CollectionSession { p }, std::invalid_argument);
        p.origins.at(2).path = { 20, 30 };
        EXPECT_NO_THROW(CollectionSession { p });
    }
    /// @brief Preserve opening stock and level state across interruptions.
    /// @details Restart in the hysteresis band and stop after emptying.
    TEST(TransferDuty, Interruption)
    {
        CollectionSession session(plan());
        CollectionInput s = slot();
        s.power.clear();
        EXPECT_EQ(session.step(s).balances.at(1).closing, 100000);
        s.power[7] = true;
        s.offDuty.insert(1);
        EXPECT_EQ(session.step(s).balances.at(1).admitted, 0);
        s.offDuty.clear();
        EXPECT_EQ(session.step(s).balances.at(1).closing, 50000);
        s.power.clear();
        EXPECT_EQ(session.step(s).balances.at(1).closing, 50000);
        s.power[7] = true;
        EXPECT_EQ(session.step(s).balances.at(1).closing, 0);
        EXPECT_EQ(session.step(s).balances.at(1).levelCall, false);
    }
    /// @brief Bound both branches by the same slot limits.
    /// @details Link and terminal bottlenecks are charged only once.
    TEST(TerminalReservations, LastUnit)
    {
        CollectionSession session(plan());
        CollectionInput s = slot();
        CollectionSlot r = session.step(s);
        EXPECT_EQ(r.balances.at(1).admitted, 50000);
        EXPECT_EQ(r.balances.at(2).admitted, 1);
        EXPECT_EQ(r.received.at(4), 50001);
        EXPECT_EQ(r.remainingLinks.at(30), 49999);
        s.links[30] = 50000;
        r = session.step(s);
        EXPECT_EQ(r.balances.at(2).admitted, 0);
        EXPECT_EQ(r.remainingTerminals.at(4), 1);
    }
    /// @brief Account for every grant and reject invalid routes.
    /// @details Cycles and incompatible receivers cannot be reserved.
    TEST(CollectionReceipts, Partition)
    {
        CollectionPlan p = plan();
        CollectionSession session(p);
        CollectionSlot r = session.step(slot());
        EXPECT_EQ(r.balances.at(1).blocked, 50000);
        EXPECT_EQ(r.balances.at(2).excess, 49999);
        p.network.arcs.push_back({ 31, 3, 1, "f", 1 });
        p.origins[1].path = { 10, 31, 10, 30 };
        EXPECT_THROW(CollectionSession { p }, std::invalid_argument);
        p = plan();
        p.network.terminals[4] = "c";
        EXPECT_THROW(CollectionSession { p }, std::invalid_argument);
        CollectionInput s = slot();
        s.links.erase(30);
        EXPECT_THROW(session.step(s), std::invalid_argument);
    }
    /// @brief Preserve the previous slot on a failed replacement.
    /// @details Late invalid returns cannot consume pending sewage.
    TEST(CollectionPersistence, Rollback)
    {
        CollectionSession session(plan());
        CollectionInput s = slot();
        s.terminals[4] = 0;
        s.incoming[2] = { "f", 25 };
        EXPECT_EQ(session.step(s).balances.at(2).rejected, 25);
        s = slot();
        s.incoming[2] = { "s", 1 };
        EXPECT_THROW(session.step(s), std::invalid_argument);
        EXPECT_EQ(session.last().tick, 1u);
        EXPECT_EQ(session.last().balances.at(1).closing, 100000);
        s.incoming[2] = { "f", 1 };
        EXPECT_EQ(session.step(s).balances.at(2).closing, 50000);
        EXPECT_EQ(session.last().tick, 2u);
    }
    /// @brief Bound shared surcharge by explicit device identity.
    /// @details Retained, rejected and routed amounts conserve each origin.
    TEST(CollectionSurcharge, Finite)
    {
        CollectionPlan p = plan();
        p.origins[1].relief = 9;
        p.origins[2].relief = 9;
        p.outlets[9] = { "s", 6 };
        EXPECT_THROW(CollectionSession { p }, std::invalid_argument);
        p.outlets[9].fluid = "f";
        CollectionSession session(p);
        CollectionInput s = slot();
        s.terminals[4] = 0;
        s.incoming = { { 1, { "f", 5 } }, { 2, { "f", 5 } } };
        CollectionSlot r = session.step(s);
        EXPECT_EQ(r.surcharge.at(9), 6);
        EXPECT_EQ(r.balances.at(2).rejected, 4);
        for (const auto& [id, b] : r.balances)
            EXPECT_EQ(b.opening + b.incoming, b.admitted + b.closing + b.surcharged + b.rejected);
    }
}

}
