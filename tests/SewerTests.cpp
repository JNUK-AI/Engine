#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <orion/Hydraulics.h>
#include <orion/Sewer.h>

namespace Orion::Tests {
namespace {
    /// @brief Define project-specific fluid keys for a synthetic sewer.
    /// @details None of the keys carries engine-specific geographic meaning.
    /// @return Independent fluid declarations.
    SewerClasses classes() { return { "waste", "mixed", "rain" }; }

    /// @brief Create a five-metre directed lift with hysteresis.
    /// @details The design rate is 0.0002 litres per second, requiring two metres of resistance loss.
    /// @return Profile requiring signal 42.
    PipeProfile lift()
    {
        PipeProfile pipe { 10000, 0.0003, 1, 7 };
        pipe.power = 42;
        pipe.rising = RisingMain { classes(), 2, 8, 0.0002, 8 };
        return pipe;
    }

    /// @brief Build a wet well beside an independent gravity branch.
    /// @details The receiver has an overflow to expose any unintended diversion.
    /// @param pipe Lift settings.
    /// @param stock Initial wet-well microlitres.
    /// @param space Receiver space in microlitres.
    /// @param reversible Test invalid reverse permission.
    /// @param fluid Project fluid key.
    /// @return A fresh network.
    HydraulicNetwork well(PipeProfile pipe, Microlitres stock = 8, Microlitres space = 100, bool reversible = false, std::string fluid = "waste")
    {
        UtilityGraph graph { { { 1, { 0, 0, 0 }, fluid, stock, 20 }, { 2, { 1, 5, 0 }, fluid, 0, space }, { 3, { 4, 2, 0 }, "mixed", 100, 100 }, { 4, { 4, 1, 0 }, "mixed", 0, 100 } },
            { { 10, 1, 2, { }, reversible }, { 11, 3, 4, { } } } };
        WaterProcesses devices;
        devices.outlets[8] = { 2, fluid, 1, true };
        return HydraulicNetwork(graph, { { 1, { 0 } }, { 2, { 5 } }, { 3, { 2 } }, { 4, { 1 } } }, { { 10, pipe }, { 11, { 10000, 1 } } }, devices);
    }

    /// @brief Declare a powered step.
    /// @details No other device state changes.
    /// @return Commands for one tick.
    HydraulicCommands powered()
    {
        HydraulicCommands commands;
        commands.power[42] = true;
        return commands;
    }

    /// @brief Cross two separate pipes at a specified elevation difference.
    /// @details Both have the same service but explicitly distinct fluids.
    /// @param height Second centreline elevation in metres.
    /// @return Foul and surface paths without a shared node.
    UtilityGraph crossing(double height)
    {
        return { { { 1, { -2, 0, 0 }, "sewer", 10, 10, "waste" }, { 2, { 2, 0, 0 }, "sewer", 0, 10, "waste" }, { 3, { 0, height, -2 }, "sewer", 0, 10, "rain" }, { 4, { 0, height, 2 }, "sewer", 0, 10, "rain" } },
            { { 10, 1, 2, { } }, { 20, 3, 4, { } } } };
    }
}

/// @brief Preserve surveyed inverts and label fitted values.
/// @details A failed local constraint returns no partial geometry.
TEST(GravityProfiles, Observations)
{
    std::vector<InvertSample> sites { { { 0, 10, 0 }, 8 }, { { 3, 11, 4 } }, { { 3, 9, 9 } } };
    GravityDesign fit = fitGravity(sites, 0.5, 1, 3, 0.1);
    ASSERT_EQ(fit.inverts.size(), 3u);
    EXPECT_EQ(fit.inverts, (std::vector<double> { 8, 7.5, 7 }));
    EXPECT_EQ(fit.bases[0], EvidenceClass::Surveyed);
    EXPECT_EQ(fit.bases[1], EvidenceClass::Derived);
    EXPECT_EQ(fit.centreline[1], glm::dvec3(3, 7.75, 4));
    sites[1].observed = 6;
    fit = fitGravity(sites, 0.5, 1, 3, 0.1);
    EXPECT_EQ(fit.failedSample, 1u);
    EXPECT_TRUE(fit.inverts.empty());
    EXPECT_EQ(sites[1].observed, 6);
    sites[1].observed = 7.5;
    EXPECT_EQ(fitGravity(sites, 0.5, 1, 3, 0.1).bases.at(1), EvidenceClass::Surveyed);
}

/// @brief Require downstream fall at every bend.
/// @details A feasible end-to-end fall cannot hide a constrained middle span.
TEST(GravitySpans, Hump)
{
    std::vector<InvertSample> sites { { { 0, 10, 0 }, 8 }, { { 5, 12, 0 } }, { { 10, 9, 0 }, 7 } };
    EXPECT_EQ(fitGravity(sites, 1, 1, 3, 0.1).failedSpan, 0u);
    sites[1].terrain.y = 10;
    sites[1].observed = 8;
    EXPECT_EQ(fitGravity(sites, 1, 1, 3, 0.1).failedSpan, 0u);
    sites[1].observed = 7.5;
    sites[1].terrain.x = 0;
    EXPECT_THROW(fitGravity(sites, 1, 1, 3, 0.1), std::invalid_argument);
    sites[1].terrain.x = 5;
    EXPECT_EQ(fitGravity(sites, 1, 1, 3, 0.1).inverts.size(), 3u);
    sites[2].minimum = 7.1;
    EXPECT_EQ(fitGravity(sites, 1, 1, 3, 0.1).failedSample, 2u);
}

/// @brief Count each canonical service once.
/// @details Validate disconnected components and reject ambiguous routes before returning totals.
TEST(CollectorLoads, Merge)
{
    std::vector<CollectorService> sites { { "one", "a", 2 }, { "two", "b", 3 }, { "one", "a", 2 } };
    std::vector<CollectorLink> pipes { { "p", "a", "c", 10 }, { "q", "b", "c", 10 }, { "t", "c", "works", 6 } };
    EXPECT_EQ(collectLoads(sites, pipes, { "works" }).reaches.at("t").peak, 5);
    sites.back().flow = 4;
    EXPECT_THROW(collectLoads(sites, pipes, { "works" }), std::invalid_argument);
    sites.pop_back();
    pipes.push_back({ "s", "c", "other", 1 });
    EXPECT_THROW(collectLoads(sites, pipes, { "works" }), std::invalid_argument);
    pipes.back() = { "s", "x", "y", 1 };
    pipes.push_back({ "r", "y", "x", 1 });
    EXPECT_THROW(collectLoads(sites, pipes, { "works" }), std::invalid_argument);
    pipes.pop_back();
    std::ranges::reverse(pipes);
    EXPECT_EQ(collectLoads(sites, pipes, { "works" }).received.at("works"), 5);
}

/// @brief Propagate design peaks separately from admitted flow.
/// @details Charge each overload exactly where it first occurs.
TEST(CollectorBalance, Bottlenecks)
{
    CollectorStudy study = collectLoads({ { "a", "a", 5 }, { "b", "b", 3 }, { "off", "", 2 }, { "dead", "x", 1 } }, { { "one", "a", "b", 4 }, { "two", "b", "end", 6 }, { "three", "x", "z", 2 } }, { "end" });
    EXPECT_EQ(study.reaches.at("two").peak, 8);
    EXPECT_EQ(study.reaches.at("one").excess, 1);
    EXPECT_EQ(study.reaches.at("two").excess, 1);
    EXPECT_EQ(study.received.at("end"), 6);
    EXPECT_EQ(study.disconnected, 3);
    EXPECT_EQ(study.unmatched, 5);
    EXPECT_EQ(study.total, 11);
}

/// @brief Start and stop a lift at inclusive thresholds.
/// @details The opening level governs dispatch and copies retain independent state.
TEST(LiftControl, Levels)
{
    PipeProfile pipe = lift();
    pipe.rising->start = 2;
    EXPECT_THROW(well(pipe), std::invalid_argument);
    pipe.rising->start = 21;
    EXPECT_THROW(well(pipe), std::invalid_argument);
    HydraulicNetwork network = well(lift());
    EXPECT_TRUE(network.step(powered()).liftRunning.at(10));
    EXPECT_EQ(network.stock(1), 5);
    HydraulicNetwork copy = network;
    EXPECT_TRUE(network.step(powered()).liftRunning.at(10));
    EXPECT_EQ(network.stock(1), 2);
    EXPECT_FALSE(network.step(powered()).liftRunning.at(10));
    EXPECT_EQ(copy.stock(1), 5);
    HydraulicCommands refill = powered();
    refill.input[1] = 6;
    EXPECT_FALSE(network.step(refill).liftRunning.at(10));
    EXPECT_TRUE(network.step(powered()).liftRunning.at(10));
}

/// @brief Separate power and manual permission from the level command.
/// @details Failed dispatch rolls back a pending threshold change.
TEST(LiftPermissions, Interrupted)
{
    HydraulicNetwork network = well(lift());
    network.step(powered());
    EXPECT_TRUE(network.step().liftRunning.at(10));
    EXPECT_EQ(network.stock(1), 5);
    HydraulicCommands command = powered();
    command.pumps[10] = { false, true };
    EXPECT_EQ(network.step(command).flow.at(10).accepted, 0);
    command.pumps[10] = { true, true };
    EXPECT_EQ(network.step(command).flow.at(10).accepted, 3);
    command.input[1] = -1;
    EXPECT_THROW(network.step(command), std::invalid_argument);
    EXPECT_TRUE(network.last().liftRunning.at(10));
    EXPECT_FALSE(network.step(powered()).liftRunning.at(10));
    EXPECT_EQ(well(lift(), 0).step(powered()).flow.at(10).accepted, 0);
}

/// @brief Validate the directed lift and project service declarations.
/// @details The rating must cover the five-metre rise and design loss.
TEST(RisingMains, Design)
{
    PipeProfile pipe = lift();
    pipe.gain = 6.99;
    EXPECT_THROW(well(pipe), std::invalid_argument);
    pipe.gain = 9;
    EXPECT_THROW(well(pipe), std::invalid_argument);
    pipe = lift();
    pipe.power.reset();
    EXPECT_THROW(well(pipe), std::invalid_argument);
    EXPECT_THROW(well(lift(), 8, 10, true), std::invalid_argument);
    EXPECT_THROW(well(lift(), 8, 10, false, "rain"), std::invalid_argument);
    EXPECT_THROW(well(lift(), 8, 10, false, "potable"), std::invalid_argument);
    EXPECT_EQ(well(lift(), 8, 10, false, "mixed").step(powered()).flow.at(10).accepted, 3);
}

/// @brief Keep rising-main rejections in the wet well.
/// @details The downstream overflow cannot bypass space and other gravity pipes still operate.
TEST(LiftGrants, Receiver)
{
    HydraulicNetwork network = well(lift(), 8, 1);
    const HydraulicResult& report = network.step(powered());
    EXPECT_EQ(report.flow.at(10).accepted, 1);
    EXPECT_EQ(report.flow.at(10).diverted, 0);
    EXPECT_EQ(report.discharge.at(8).volume, 0);
    EXPECT_EQ(network.stock(1), 7);
    EXPECT_GT(report.flow.at(11).accepted, 0);
    HydraulicCommands command = powered();
    command.heads[2] = 12;
    EXPECT_EQ(network.step(command).rates.at(10), 0);
    command.heads[2] = -5;
    EXPECT_DOUBLE_EQ(network.step(command).rates.at(10), 0.0002);
}

/// @brief Do not infer transfers from crossings.
/// @details A conversion explicitly names both endpoint classes.
TEST(SewerSeparation, Conversion)
{
    UtilityGraph graph = crossing(0);
    EXPECT_FALSE(UtilityNetwork(graph).reachable(1, 4));
    graph.links.push_back({ 30, 1, 4, { } });
    EXPECT_THROW((void)UtilityNetwork(graph), std::invalid_argument);
    graph.links.pop_back();
    std::map<Id, HeadProfile> heads { { 1, { 0 } }, { 2, { 0 } }, { 3, { 0 } }, { 4, { 0 } } };
    std::map<Id, PipeProfile> pipes { { 10, { 1, 0 } }, { 20, { 1, 0 } } };
    WaterProcesses devices;
    devices.stages[1] = { 1, 4, "mixed", "rain", 1 };
    EXPECT_THROW(HydraulicNetwork(graph, heads, pipes, devices), std::invalid_argument);
    devices.stages.at(1).feed = "waste";
    HydraulicNetwork network(graph, heads, pipes, devices);
    EXPECT_EQ(network.step().treatment.at(1).accepted, 10);
    EXPECT_THROW(sewerConflicts(graph, { "same", "same", "rain" }, { { 10, 1 }, { 20, 1 } }, 0), std::invalid_argument);
}

/// @brief Compare wall gaps in three dimensions.
/// @details Equality passes and a bend can introduce two independent conflicts.
TEST(SewerClearance, Geometry)
{
    std::map<Id, double> diameters { { 10, 1 }, { 20, 1 } };
    EXPECT_TRUE(sewerConflicts(crossing(2), classes(), diameters, 1).empty());
    UtilityGraph graph = crossing(1.5);
    std::vector<ClearanceConflict> conflicts = sewerConflicts(graph, classes(), diameters, 1);
    ASSERT_EQ(conflicts.size(), 1u);
    EXPECT_DOUBLE_EQ(conflicts.front().gap, 0.5);
    graph = crossing(3);
    graph.links.back().bends.push_back({ 0, 1, 0 });
    EXPECT_EQ(sewerConflicts(graph, classes(), diameters, 1).size(), 2u);
    EXPECT_THROW(sewerConflicts(graph, classes(), { { 10, 1 } }, 1), std::invalid_argument);
    graph = crossing(0);
    graph.nodes[2].position = { -1, 0, 1 };
    graph.nodes[3].position = { 1, 0, 1 };
    EXPECT_EQ(sewerConflicts(graph, classes(), diameters, 1).size(), 1u);
}

/// @brief Prevent a rounded invert from losing a required fraction of fall.
/// @details A two-metre representable step cannot satisfy a 2.5 metre requirement.
TEST(GravitySpans, RepresentableFall)
{
    double high = 1e16;
    std::vector<InvertSample> samples { { { 0, high + 10, 0 }, high }, { { 10, high + 10, 0 }, high - 2 } };
    EXPECT_EQ(fitGravity(samples, 2, 0, 20, 0.25).failedSpan, 0u);
    samples.back().observed.reset();
    GravityDesign result = fitGravity(samples, 2, 0, 20, 0.25);
    ASSERT_EQ(result.inverts.size(), 2u);
    EXPECT_GE(result.inverts.front() - result.inverts.back(), 2.5);
}

/// @brief Check that an incident exemption applies only at the connected spans.
/// @details A later bend returns across the first pipe without a junction.
TEST(SewerClearance, IncidentAndReturn)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "waste" }, { 2, { 4, 0, 0 }, "waste" }, { 3, { 2, 0, -2 }, "waste" } },
        { { 8, 1, 2, { } }, { 9, 2, 3, { { 2, 0, 2 } } } } };
    std::map<Id, double> diameters { { 8, 0.5 }, { 9, 0.5 } };
    std::vector<ClearanceConflict> conflicts = sewerConflicts(graph, classes(), diameters, 0.2);
    ASSERT_EQ(conflicts.size(), 1u);
    EXPECT_EQ(conflicts.front().secondSpan, 1u);
    EXPECT_DOUBLE_EQ(conflicts.front().gap, -0.5);
    graph.links.back().bends.clear();
    EXPECT_TRUE(sewerConflicts(graph, classes(), diameters, 0.2).empty());
}

/// @brief Compare a skew crossing against an independent perpendicular distance.
/// @details At z zero the second pipe is two metres above the first, with unit slope along Z.
TEST(SewerClearance, Skew)
{
    UtilityGraph graph = crossing(2);
    graph.nodes[2].position = { -1, 0, -2 };
    graph.nodes[3].position = { 1, 4, 2 };
    std::ranges::reverse(graph.links);
    std::vector<ClearanceConflict> conflicts = sewerConflicts(graph, classes(), { { 10, 0.5 }, { 20, 1.5 } }, 0.5);
    ASSERT_EQ(conflicts.size(), 1u);
    EXPECT_EQ(conflicts.front().first, 10u);
    EXPECT_NEAR(conflicts.front().gap, std::sqrt(2.) - 1, 1e-12);
}

/// @brief Limit an enabled main by valve opening, damage and unreserved stock.
/// @details Existing withdrawals have priority and no opening volume can be spent twice.
TEST(LiftGrants, Limits)
{
    HydraulicNetwork network = well(lift());
    HydraulicCommands commands = powered();
    commands.openings[10] = 0.25;
    EXPECT_EQ(network.step(commands).flow.at(10).accepted, 1);
    commands.conditions[10] = { 0, true };
    EXPECT_EQ(network.step(commands).flow.at(10).block, UtilityBlock::Failed);
    commands.conditions[10] = { };
    commands.openings[10] = 1;
    commands.demand[1] = 6;
    EXPECT_EQ(network.step(commands).flow.at(10).accepted, 1);
    EXPECT_EQ(network.stock(1), 0);
    EXPECT_FALSE(network.step(powered()).liftRunning.at(10));
}

/// @brief Require malformed or overflowing collector inputs to fail explicitly.
/// @details Restoring the rate permits a direct terminal load and a stranded service.
TEST(CollectorBalance, InputLimits)
{
    constexpr double maximum = std::numeric_limits<double>::max();
    EXPECT_THROW(collectLoads({ { "a", "x", maximum }, { "b", "y", maximum } }, { }, { "x" }), std::overflow_error);
    EXPECT_THROW(collectLoads({ { "a", "x", -1 } }, { }, { "x" }), std::invalid_argument);
    EXPECT_THROW(collectLoads({ }, { { "p", "a", "b", 1 }, { "p", "b", "x", 2 } }, { "x" }), std::invalid_argument);
    CollectorStudy result = collectLoads({ { "a", "x", 2 }, { "b", "y", 4 } }, { }, { "x" });
    EXPECT_EQ(result.received.at("x"), 2);
    EXPECT_EQ(result.unmatched, 4);
}

}
