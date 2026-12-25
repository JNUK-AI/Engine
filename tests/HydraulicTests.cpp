#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <orion/Hydraulics.h>

namespace orion::Tests {

namespace {
/// @brief Supply a pair of ports at elevations three and four metres.
/// @details Each holds one litre with one litre of spare capacity.
/// @param reversible Whether negative link volume is permitted.
/// @return Independent graph with a single pipe.
UtilityGraph pairGraph(bool reversible = false)
{
    return { { { 1, { 0, 3, 0 }, "water", 1000000, 2000000 }, { 2, { 1, 4, 0 }, "water", 1000000, 2000000 } },
        { { 7, 1, 2, { }, reversible } } };
}

/// @brief Configure a directed pipe between two fixed heads.
/// @details Upstream head exceeds downstream head by three metres.
/// @param pipe Resistance, rating and device settings.
/// @return A fresh hydraulic session.
HydraulicNetwork fixture(PipeProfile pipe)
{
    return HydraulicNetwork(pairGraph(), { { 1, { 7 } }, { 2, { 4 } } }, { { 7, pipe } });
}
}

/// @brief Gate delivery at the pressure threshold including equality.
/// @details Preserve the requested amount and retry after head recovery.
TEST(PressureHead, ElevationAndDemand)
{
    HydraulicNetwork water(pairGraph(), { { 1, { 8, 5 } }, { 2, { 8, 5 } } }, { { 7, { 1, 0 } } });
    EXPECT_DOUBLE_EQ(water.pressure(1), 5);
    EXPECT_DOUBLE_EQ(water.pressure(2), 4);
    HydraulicCommands commands;
    commands.demand              = { { 1, 300 }, { 2, 500 } };
    const HydraulicResult& first = water.step(commands);
    EXPECT_EQ(first.delivery.at(1).accepted, 300);
    EXPECT_EQ(first.delivery.at(2).requested, 500);
    EXPECT_EQ(first.delivery.at(2).accepted, 0);
    commands.heads[2] = 10;
    EXPECT_EQ(water.step(commands).delivery.at(2).accepted, 500);
    commands.heads[2] = std::numeric_limits<double>::quiet_NaN();
    EXPECT_THROW(water.step(commands), std::invalid_argument);
    EXPECT_DOUBLE_EQ(water.pressure(2), 6);
}

/// @brief Distinguish passive direction from a one-way link.
/// @details Compare the cap and both signs and verify reverse conservation.
TEST(PipeResistance, SignedRate)
{
    HydraulicNetwork water(pairGraph(true), { { 1, { 4 } }, { 2, { 4 } } }, { { 7, { 1, 3 } } });
    EXPECT_DOUBLE_EQ(water.step().rates.at(7), 0);
    HydraulicCommands command;
    command.heads[1] = 5;
    EXPECT_DOUBLE_EQ(water.step(command).rates.at(7), 1);
    command.heads[1] = 6;
    EXPECT_DOUBLE_EQ(water.step(command).rates.at(7), 2);
    command.heads[1]   = 1;
    Microlitres before = water.stock(1);
    EXPECT_DOUBLE_EQ(water.step(command).rates.at(7), -3);
    EXPECT_EQ(water.last().flow.at(7).accepted, -50000);
    EXPECT_EQ(water.stock(1), before + 50000);
    EXPECT_EQ(water.stock(1) + water.stock(2), 2000000);
    command.heads[1] = 40;
    EXPECT_DOUBLE_EQ(water.step(command).rates.at(7), 3);
    HydraulicNetwork slower = fixture({ 2, 5 });
    EXPECT_DOUBLE_EQ(slower.step().rates.at(7), 1.5);
    EXPECT_THROW(fixture({ 0, 1 }), std::invalid_argument);
    EXPECT_THROW(fixture({ 1, -1 }), std::invalid_argument);
    EXPECT_THROW(fixture({ 1, std::numeric_limits<double>::infinity() }), std::invalid_argument);
}

/// @brief Prevent reverse flow through gravity pipes.
/// @details A downstream rise stops an active link until the gradient returns.
TEST(GravityFlow, Backwater)
{
    HydraulicNetwork water = fixture({ 1, 10 });
    EXPECT_EQ(water.step().flow.at(7).accepted, 50000);
    HydraulicCommands command;
    for (double head : { 7., 9., 4. }) {
        command.heads[2] = head;
        EXPECT_EQ(water.step(command).flow.at(7).accepted, exactEqual(head, 4) ? 50000 : 0);
    }
}

/// @brief Limit incoming stock using shared space across competing links.
/// @details Earlier link IDs have priority. Demand does not create space until the next tick.
TEST(UtilityStorage, CompetingGrants)
{
    UtilityGraph graph      = pairGraph();
    graph.nodes[1].capacity = 1060000;
    graph.links.push_back({ 3, 1, 2, { } });
    HydraulicNetwork water(graph, { { 1, { 7 } }, { 2, { 4 } } }, { { 7, { 1, 3 } }, { 3, { 1, 3 } } });
    const HydraulicResult& first = water.step();
    EXPECT_EQ(first.flow.at(3).accepted, 50000);
    EXPECT_EQ(first.flow.at(7).requested, 50000);
    EXPECT_EQ(first.flow.at(7).accepted, 10000);
    EXPECT_EQ(first.flow.at(7).rejected(), 40000);
    EXPECT_EQ(water.stock(1), 940000);
    HydraulicCommands drain;
    drain.demand[2] = 2000000;
    EXPECT_EQ(water.step(drain).delivery.at(2).accepted, 1060000);
    EXPECT_EQ(water.stock(2), 0);
    HydraulicCommands refill;
    refill.input[2] = 1200000;
    EXPECT_EQ(water.step(refill).input.at(2).rejected(), 140000);
    EXPECT_EQ(water.stock(1), 940000);
    EXPECT_EQ(water.stock(2), 1060000);
}

/// @brief Derive tank pressure from stored volume and surface area.
/// @details One litre over a square metre raises the head by one millimetre.
TEST(UtilityStorage, DepthAndLimits)
{
    UtilityGraph graph = pairGraph();
    HydraulicNetwork water(graph, { { 1, { 3, 0, 1 } }, { 2, { 4 } } }, { { 7, { 1, 0 } } });
    EXPECT_NEAR(water.pressure(1), 0.001, 1e-12);
    HydraulicCommands drain;
    drain.demand[1] = 1000000;
    water.step(drain);
    EXPECT_DOUBLE_EQ(water.pressure(1), 0);
    UtilityNetwork base(graph);
    UtilityBatch excess;
    excess.external[1].input = 1000001;
    EXPECT_THROW(base.apply(excess), std::overflow_error);
    EXPECT_EQ(base.stock(1), 1000000);
    graph.nodes[0].capacity = 999999;
    EXPECT_THROW(base.replace(graph), std::invalid_argument);
}

/// @brief Pump only across a surmountable rise with available energy and intake.
/// @details Check shutoff, source and sink budgets, empty intake and recovery.
TEST(PumpTransfer, GainAndRecovery)
{
    UtilityGraph graph     = pairGraph();
    graph.nodes[0].initial = 50;
    HydraulicNetwork water(graph, { { 1, { 3 } }, { 2, { 9 } } }, { { 7, { 1, 3, 1, 5 } } });
    EXPECT_EQ(water.step().flow.at(7).accepted, 0);
    HydraulicCommands command;
    command.heads[2] = 4;
    command.pumps[7] = { false, true };
    EXPECT_EQ(water.step(command).flow.at(7).accepted, 0);
    command.pumps[7] = { true, false };
    EXPECT_EQ(water.step(command).flow.at(7).accepted, 0);
    command.pumps[7] = { true, true };
    EXPECT_EQ(water.step(command).flow.at(7).accepted, 50);
    EXPECT_EQ(water.step().flow.at(7).accepted, 0);
    command.input[1] = 100000;
    EXPECT_EQ(water.step(command).flow.at(7).accepted, 0);
    EXPECT_EQ(water.step().flow.at(7).accepted, 50000);
    EXPECT_THROW(HydraulicNetwork(pairGraph(true), { { 1, { 3 } }, { 2, { 4 } } }, { { 7, { 1, 3, 1, 5 } } }),
        std::invalid_argument);
}

/// @brief Apply openings on step boundaries with atomic recovery.
/// @details Unknown links and nonfinite commands must preserve all earlier settings.
TEST(ValveControl, Commands)
{
    HydraulicNetwork water = fixture({ 1, 3 });
    HydraulicCommands command;
    command.openings[7] = .5;
    EXPECT_EQ(water.step(command).flow.at(7).accepted, 25000);
    command.heads[1] = 4;
    for (double invalid : { -.1, 1.1, std::numeric_limits<double>::infinity() }) {
        command.openings[7] = invalid;
        EXPECT_THROW(water.step(command), std::invalid_argument);
    }
    command.openings = { { 7, 0 }, { 8, .25 } };
    EXPECT_THROW(water.step(command), std::out_of_range);
    EXPECT_EQ(water.stock(1), 975000);
    EXPECT_EQ(water.last().flow.at(7).accepted, 25000);
    EXPECT_EQ(water.step().flow.at(7).accepted, 25000);
    command.heads.clear();
    command.openings = { { 7, 0 } };
    EXPECT_EQ(water.step(command).flow.at(7).accepted, 0);
    command.openings[7] = 1;
    EXPECT_EQ(water.step(command).flow.at(7).accepted, 50000);
}

/// @brief Keep valve state local to Play and discard it on restart.
/// @details Two registry copies start open. Pausing preserves the first copy's closure.
TEST(ValveControl, IndependentPlay)
{
    Registry registry;
    std::vector<Microlitres> received;
    registry.addSystem(
        "pipes", hydraulicSystem(fixture({ 1, 3 }), [&received](const HydraulicNetwork& water, const Step& tick) {
            if (!water.last().flow.empty())
                received.push_back(water.last().flow.at(7).accepted);
            HydraulicCommands commands;
            if (orion::exactEqual(tick.time, Step::seconds))
                commands.openings[7] = 0;
            return commands;
        }));
    World world;
    Simulation a;
    Simulation b;
    a.play(world, registry);
    b.play(world, registry);
    a.advance(2 * Step::seconds, { });
    a.pause(true);
    a.advance(Step::seconds, { });
    EXPECT_EQ(received.size(), 1u);
    a.step({ });
    a.step({ });
    b.advance(2 * Step::seconds, { });
    a.stop();
    a.play(world, registry);
    a.advance(2 * Step::seconds, { });
    EXPECT_EQ(received, (std::vector<Microlitres> { 50000, 0, 0, 50000, 50000 }));
}

/// @brief Reject malformed profile and request data before changing stock.
/// @details A closed valve from a failed batch must never reach the next valid step.
TEST(PressureHead, InvalidProfilesAndRequests)
{
    EXPECT_THROW(HydraulicNetwork(pairGraph(), { }, { }), std::invalid_argument);
    EXPECT_THROW(HydraulicNetwork(pairGraph(), { { 1, { 3, 0, 0 } }, { 2, { 4 } } }, { { 7, { 1, 3 } } }),
        std::invalid_argument);
    EXPECT_THROW(
        HydraulicNetwork(pairGraph(), { { 1, { 3, -1 } }, { 2, { 4 } } }, { { 7, { 1, 3 } } }), std::invalid_argument);
    EXPECT_THROW(fixture({ 1, 3, 1, -1 }), std::invalid_argument);
    EXPECT_THROW(fixture({ 1, std::numeric_limits<double>::max() }), std::overflow_error);
    HydraulicNetwork water = fixture({ 1, 3 });
    HydraulicCommands change;
    change.openings[7] = 0;
    change.demand[1]   = 100;
    change.input[2]    = -1;
    EXPECT_THROW(water.step(change), std::invalid_argument);
    change.input.clear();
    change.pumps[7] = { true, true };
    EXPECT_THROW(water.step(change), std::invalid_argument);
    EXPECT_EQ(water.stock(1), 1000000);
    EXPECT_EQ(water.step().flow.at(7).accepted, 50000);
}

/// @brief Exercise directed traversal and signed volume limits.
/// @details Reject the unrepresentable magnitude of the minimum signed quantity.
TEST(PipeResistance, ReverseBounds)
{
    UtilityNetwork network(pairGraph(true));
    EXPECT_TRUE(network.reachable(2, 1));
    UtilityBatch batch;
    batch.transfers[7] = std::numeric_limits<Microlitres>::min();
    EXPECT_THROW(network.apply(batch), std::invalid_argument);
    batch.transfers[7] = -100;
    network.apply(batch);
    EXPECT_EQ(network.stock(1), 1000100);
    network.replace(pairGraph());
    EXPECT_FALSE(network.reachable(2, 1));
    EXPECT_THROW(network.apply(batch), std::invalid_argument);
    HydraulicNetwork limited = fixture({ 1, 1 });
    EXPECT_EQ(limited.step().flow.at(7).requested, 16666);
}

/// @brief Keep an unavailable pump shut even under downhill head.
/// @details Test partial sink acceptance, remaining source stock and restart without catch-up.
TEST(PumpTransfer, DownhillShutoff)
{
    UtilityGraph graph      = pairGraph();
    graph.nodes[1].capacity = 1000021;
    HydraulicNetwork water(graph, { { 1, { 7 } }, { 2, { 4 } } }, { { 7, { 1, 3, 1, 5 } } });
    HydraulicCommands command;
    command.pumps[7] = { true, false };
    EXPECT_EQ(water.step(command).flow.at(7).accepted, 0);
    EXPECT_EQ(water.step().flow.at(7).accepted, 0);
    command.pumps[7] = { true, true };
    EXPECT_EQ(water.step(command).flow.at(7).accepted, 21);
    EXPECT_EQ(water.last().flow.at(7).rejected(), 49979);
    EXPECT_EQ(water.stock(1), 999979);
}

/// @brief Preserve integral microlitre rates expressed as decimal litres.
/// @details A half-open 0.6 litre per second valve grants exactly 5000 microlitres per tick.
TEST(ValveControl, DecimalRating)
{
    HydraulicNetwork water = fixture({ 2, .6, .5 });
    EXPECT_EQ(water.step().flow.at(7).accepted, 5000);
    HydraulicNetwork lower = fixture({ 2, std::nextafter(.6, 0.), .5 });
    EXPECT_EQ(lower.step().flow.at(7).accepted, 4999);
}

}
