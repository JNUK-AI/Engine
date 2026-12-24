#include <algorithm>
#include <gtest/gtest.h>
#include <orion/Distribution.h>

namespace orion::Tests {
namespace {
    /// @brief Supply one consumer from a primary and a smaller pumped standby.
    /// @details The opening consumer stock is empty, so only the second step can serve demand.
    /// @return Independent distribution fixture.
    DistributionPlan supply()
    {
        DistributionPlan p;
        p.graph = { { { 1, { 0, 0, 0 }, "water", 100000, 500000 }, { 2, { 1, 0, 0 }, "water", 0, 500000 }, { 3, { 2, 0, 0 }, "water", 100000, 500000 } }, { { 7, 1, 2, { } }, { 8, 3, 2, { } } } };
        p.heads = { { 1, { 10, 0, { }, true } }, { 2, { 4, 0, { }, { }, true } }, { 3, { 4, 0, { }, true } } };
        p.pipes = { { 7, { 1, 6 } }, { 8, { 1, 1.5, 1, 2 } } };
        p.offers[1] = { SupplyKind::Import, "water", 100000, 50000, true };
        p.offers[3] = { SupplyKind::Import, "water", 25000, 25000, true };
        p.sites[2] = { 50000, 4, 10 };
        return p;
    }
    /// @brief Validate bounded offers independently of stored volume.
    /// @details Restore eligibility and verify opening-space limits.
    TEST(SupplyFrontiers, Permissions)
    {
        DistributionPlan p = supply();
        EXPECT_EQ(reviewDistribution(p).input.at(1).accepted, 50000);
        p.offers[1].authorised = false;
        EXPECT_EQ(reviewDistribution(p).input.at(1).accepted, 0);
        EXPECT_EQ(reviewDistribution(p, { }, 2).readings.at(2).delivered, 25000);
        p.offers[1].authorised = true;
        p.offers[1].available = false;
        EXPECT_EQ(reviewDistribution(p).input.at(1).accepted, 0);
        p.offers[1].available = true;
        p.heads[1].source = false;
        EXPECT_EQ(reviewDistribution(p).input.at(1).accepted, 0);
        p.heads[1].source = true;
        p.graph.nodes.front().initial = 500000;
        EXPECT_EQ(reviewDistribution(p).input.at(1).accepted, 0);
        p.offers[1].kind = SupplyKind::Abstraction;
        EXPECT_THROW(reviewDistribution(p), std::invalid_argument);
    }
    /// @brief Require an explicit raw conversion.
    /// @details Reject connections that could turn consumers into feeds.
    TEST(PotableInterfaces, Conversion)
    {
        DistributionPlan p = supply();
        p.graph.links[0].reversible = true;
        EXPECT_THROW(reviewDistribution(p), std::invalid_argument);
        p = supply();
        p.graph.nodes[0].fluid = "raw";
        p.offers[1] = { SupplyKind::Abstraction, "raw", 100000, 50000, true };
        EXPECT_THROW(reviewDistribution(p), std::invalid_argument);
        p.graph.links.erase(p.graph.links.begin());
        p.pipes.erase(7);
        p.stages[9] = { 1, 2, "raw", "water", 3 };
        EXPECT_EQ(reviewDistribution(p).treated.at(9), 50000);
        p.stages[9].enabled = false;
        EXPECT_EQ(reviewDistribution(p).treated.at(9), 0);
        p.heads[2].source = true;
        p.offers[2] = p.offers[3];
        EXPECT_THROW(reviewDistribution(p), std::invalid_argument);
    }
    /// @brief Merge compatible physical reaches.
    /// @details Shared sites contribute once regardless of enumeration order.
    TEST(SharedTrunks, Identity)
    {
        std::vector<MainShare> shares = { { "edge", "water", "high", { { "a", { 100, 0 } } } }, { "edge", "water", "high", { { "a", { 100, 0 } }, { "b", { 0, 200 } } } } };
        MainPolicy policy { 1, 5, 100, { { .1, 1, 10 } } };
        EXPECT_EQ(sizeMains(shares, policy).at("edge").volumes, (std::vector<Microlitres> { 100, 200 }));
        std::ranges::reverse(shares);
        EXPECT_EQ(sizeMains(shares, policy).at("edge").volumes.front(), 100);
        shares[0].zone = "low";
        EXPECT_THROW(sizeMains(shares, policy), std::invalid_argument);
        shares[0].zone = "high";
        shares[0].loads["a"][0]++;
        EXPECT_THROW(sizeMains(shares, policy), std::invalid_argument);
    }
    /// @brief Size actual coincident loads.
    /// @details Preserve a measured constraint and reject disagreement or arithmetic overflow.
    TEST(CoincidentSizing, Peak)
    {
        MainPolicy policy { 2, 5, 100, { { .1, 1, 10 } } };
        std::vector<MainShare> shares = { { "edge", "water", "zone", { { "a", { 2000000, 0 } } } }, { "edge", "water", "zone", { { "b", { 0, 2000000 } } } } };
        EXPECT_EQ(sizeMains(shares, policy).at("edge").peak, 1);
        shares[0].observed = PipeOption { .05, 1, 1.5 };
        shares[1].loads["b"] = { 2000000, 0 };
        MainSizing result = sizeMains(shares, policy).at("edge");
        EXPECT_EQ(result.peak, 2);
        EXPECT_EQ(result.bore.basis, EvidenceClass::Surveyed);
        EXPECT_FALSE(result.bore.adequate);
        shares[1].observed = PipeOption { .06, 1, 1.5 };
        EXPECT_THROW(sizeMains(shares, policy), std::invalid_argument);
        shares[1].observed.reset();
        shares[1].loads["b"][0] = std::numeric_limits<Microlitres>::max();
        EXPECT_THROW(sizeMains(shares, policy), std::overflow_error);
    }
    /// @brief Keep admissions and withdrawals on opening stock.
    /// @details Check conservation through a delayed refill.
    TEST(StorageContinuity, Opening)
    {
        std::vector<ReserveSlot> rows = replayReserve({ { 6, 6, 2 }, { 0, 6, 2 } }, 8, 8, 2);
        ASSERT_EQ(rows.size(), 4u);
        EXPECT_EQ(rows[0].admitted, 0);
        EXPECT_EQ(rows[0].closing, 2);
        EXPECT_EQ(rows[2].delivered, 6);
        rows = replayReserve({ { 6, 6, 2 } }, 8, 2, 1);
        EXPECT_EQ(rows[0].shortfall, 6);
        EXPECT_EQ(rows[0].closing, 8);
        EXPECT_THROW(replayReserve({ { 1, 0, 0 } }, 8, 9, 1), std::invalid_argument);
    }
    /// @brief Include wrapping deficits and varying floors.
    /// @details A one-pass capacity may fail on the next pass.
    TEST(ReserveSizing, Wrapping)
    {
        std::vector<ReserveDemand> slots = { { 4, 8, 1 }, { 4, 0, 2 } };
        StorageDesign design = sizeReserve(slots);
        EXPECT_EQ(design.interval, 10);
        ASSERT_EQ(design.repeated, 13);
        EXPECT_EQ(replayReserve(slots, 12, 12, 2)[2].shortfall, 1);
        EXPECT_EQ(replayReserve(slots, 13, 13, 2)[2].shortfall, 0);
        EXPECT_EQ(replayReserve(slots, 10, 10, 1)[1].shortfall, 0);
        EXPECT_GT(replayReserve(slots, 9, 9, 2)[1].shortfall, 0);
        slots = { { 4, 0, 1 }, { 4, 8, 1 } };
        EXPECT_EQ(sizeReserve(slots).repeated, 13);
        slots = { { 0, 6, 0 }, { 6, 0, 1 } };
        EXPECT_EQ(sizeReserve(slots).interval, 7);
        EXPECT_EQ(sizeReserve(slots).repeated, 7);
        slots = { { 4, 4, 1 }, { 4, 4, 0 } };
        EXPECT_EQ(sizeReserve(slots).interval, 8);
        EXPECT_EQ(sizeReserve(slots).repeated, 9);
        EXPECT_EQ(replayReserve(slots, 8, 8, 2)[2].shortfall, 1);
        slots = { { 4, 4, 0 }, { 4, 0, 0 } };
        EXPECT_FALSE(sizeReserve(slots).repeated);
        EXPECT_THROW(sizeReserve({ { std::numeric_limits<Microlitres>::max(), 0, 1 } }), std::overflow_error);
    }

    /// @brief Observe reserve cycle.
    /// @details Track first feasible capacity and first repeating two-slot cycle.
    /// @param slots Input slots.
    /// @param capacity Input capacity.
    /// @param interval Updated interval.
    /// @param repeated Updated repeated.
    static void observeReserveCycle(const std::vector<ReserveDemand>& slots, const Microlitres& capacity, std::optional<Microlitres>& interval, std::optional<Microlitres>& repeated)
    {
        std::vector<ReserveSlot> rows = replayReserve(slots, capacity, capacity, 12);
        bool pass = true;
        for (size_t i = 0; i < rows.size(); ++i) {
            const ReserveSlot& row = rows[i];
            pass = pass && row.reserveMet && !row.shortfall;
            if (i == 1 && pass && !interval)
                interval = capacity;
            if (i % 2 == 1 && pass && row.closing == rows[i - 1].opening) {
                repeated = capacity;
                break;
            }
        }
    }

    /// @brief Compare calculated sizing with exhaustive small store replays.
    /// @details Enumerate two-slot profiles. A successful cycle that restores its opening state can repeat indefinitely.
    TEST(ReserveSizing, SmallCycles)
    {
        for (int code = 0; code < 729; ++code) {
            int digits = code;
            auto next = [&]() {int n=digits%3;digits/=3;return n; };
            std::vector<ReserveDemand> slots = { { next(), next(), next() }, { next(), next(), next() } };
            StorageDesign design = sizeReserve(slots);
            std::optional<Microlitres> interval, repeated;
            for (Microlitres capacity = 0; capacity <= 10; ++capacity) {
                observeReserveCycle(slots, capacity, interval, repeated);
                if (repeated)
                    break;
            }
            ASSERT_EQ(interval, design.interval) << code;
            ASSERT_EQ(repeated, design.repeated) << code;
        }
    }
    /// @brief Balance two demands over a common trunk.
    /// @details Consumer ports are directed sinks and have sufficient opening stock.
    /// @return A branched supply study.
    DistributionPlan branches()
    {
        DistributionPlan p;
        p.graph = { { { 1, { 0, 0, 0 }, "water", 500000, 1000000 }, { 2, { 1, 0, 0 }, "water", 500000, 1000000 }, { 3, { 2, 0, 0 }, "water", 500000, 1000000 }, { 4, { 1, 0, 1 }, "water", 500000, 1000000 } }, { { 1, 1, 2, { } }, { 2, 2, 3, { } }, { 3, 2, 4, { } } } };
        p.heads = { { 1, { 15, 0, { }, true } }, { 2, { 9 } }, { 3, { 6, 0, { }, { }, true } }, { 4, { 6, 0, { }, { }, true } } };
        p.pipes = { { 1, { 1, 10 } }, { 2, { 1, 10 } }, { 3, { 1, 10 } } };
        p.sites = { { 3, { 50000, 5, 7 } }, { 4, { 50000, 5, 12 } } };
        p.offers[1] = { SupplyKind::Import, "water", 100000, 100000, true };
        p.balance.changes = { { 2, 0 }, { 3, 0 }, { 4, 0 } };
        p.balance.volumeTolerance = 2;
        return p;
    }
    /// @brief Recompute after a gain change.
    /// @details Unrelated failed components cannot erase solved readings.
    TEST(JointPressure, Joined)
    {
        DistributionPlan p = branches();
        EXPECT_NEAR(reviewDistribution(p).readings.at(3).pressure.value(), 6, .001);
        p.pipes[1].gain = 3;
        p.graph.nodes.push_back({ 5, { 8, 0, 0 }, "water" });
        p.heads[5] = { 5, 0, { }, { }, true };
        p.sites[5] = { 1, 0, 10 };
        p.balance.changes[5] = 0;
        DistributionTrial result = reviewDistribution(p);
        EXPECT_EQ(result.unsolved.at(5), SolveStatus::Singular);
        EXPECT_FALSE(result.readings.at(5).pressure);
        EXPECT_FALSE(result.readings.at(5).delivered);
        EXPECT_NEAR(result.readings.at(3).pressure.value(), 9, .001);
        EXPECT_EQ(result.readings.at(3).band, PressureBand::High);
        EXPECT_EQ(result.readings.at(4).band, PressureBand::Within);
    }
    /// @brief Separate pressure, rating and delivered demand.
    /// @details Unknown requests never become measured zero.
    TEST(DistributionBands, Limits)
    {
        DistributionPlan p = supply();
        EXPECT_EQ(reviewDistribution(p).readings.at(2).band, PressureBand::Within);
        p.sites[2].minimum = 5;
        DistributionTrial run = reviewDistribution(p);
        EXPECT_EQ(run.readings.at(2).band, PressureBand::Low);
        EXPECT_EQ(run.readings.at(2).delivered, 0);
        EXPECT_EQ(run.spare.at(7), 0);
        p.sites[2] = { std::nullopt, 0, 4 };
        run = reviewDistribution(p);
        EXPECT_EQ(run.readings.at(2).band, PressureBand::Within);
        EXPECT_FALSE(run.readings.at(2).delivered);
        EXPECT_FALSE(run.readings.at(2).shortfall);
    }
    /// @brief Isolate alternate routes separately.
    /// @details A limited standby can supply only half the second request.
    TEST(SupplyContingency, Standby)
    {
        DistributionPlan p = supply();
        DistributionOutage outage;
        outage.valves.insert(7);
        DistributionTrial run = reviewDistribution(p, outage, 2);
        EXPECT_TRUE(run.partial.contains(2));
        EXPECT_EQ(run.readings.at(2).delivered, 25000);
        EXPECT_EQ(run.spare.at(8), 0);
        EXPECT_EQ(run.readings.at(2).shortfall, 25000);
        p.pipes[8].power = 77;
        EXPECT_TRUE(reviewDistribution(p, outage, 2).disconnected.contains(2));
        p.power[77] = true;
        EXPECT_TRUE(reviewDistribution(p, outage, 2).partial.contains(2));
        outage.pumps.insert(8);
        EXPECT_TRUE(reviewDistribution(p, outage, 2).disconnected.contains(2));
        outage.pumps.clear();
        outage.sources.insert(3);
        EXPECT_TRUE(reviewDistribution(p, outage, 2).disconnected.contains(2));
        EXPECT_TRUE(reviewDistribution(p).unserved.contains(2));
    }
    /// @brief Restore the original controls and stock.
    /// @details Invalid pump identities cannot alter later trials.
    TEST(DistributionReplay, Baseline)
    {
        DistributionPlan p = supply();
        DistributionTrial previous = reviewDistribution(p, { }, 2);
        EXPECT_EQ(previous.readings.at(2).delivered, 50000);
        DistributionOutage outage;
        outage.pumps.insert(7);
        EXPECT_THROW(reviewDistribution(p, outage, 2), std::invalid_argument);
        outage.pumps = { 8 };
        reviewDistribution(p, outage, 2);
        EXPECT_EQ(reviewDistribution(p, { }, 2).stock, previous.stock);
        EXPECT_EQ(reviewDistribution(p).readings.at(2).delivered, 0);
    }
}

}
