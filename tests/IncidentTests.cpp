#include <gtest/gtest.h>
#include <limits>
#include <orion/Hydraulics.h>

namespace orion::Tests {

namespace {
/// @brief Build two delivery paths and a backwards branch.
/// @details Equal head isolates connectivity from actual movement unless a drop is requested.
/// @param drop Supply head above other ports in metres.
/// @return Independent network with a powered pump and gravity bypass.
HydraulicNetwork loop(double drop = 0)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "water", 500000, 1000000 }, { 2, { 1, 0, 0 }, "water", 500000, 1000000 },
                             { 3, { 2, 0, 0 }, "water", 500000, 1000000 },
                             { 4, { 3, 0, 0 }, "water", 500000, 1000000 } },
        { { 10, 1, 3, { } }, { 11, 1, 2, { } }, { 12, 3, 2, { }, true }, { 13, 4, 3, { } } } };
    PipeProfile pump { 1, .6, 1, 0 };
    pump.power = 7;
    HeadProfile source { drop };
    source.source = true;
    HeadProfile customer { 0 };
    customer.consumer = true;
    return HydraulicNetwork(graph, { { 1, source }, { 2, { 0 } }, { 3, customer }, { 4, customer } },
        { { 10, pump }, { 11, { 1, .6 } }, { 12, { 1, .6 } }, { 13, { 1, .6 } } });
}
}

/// @brief Account for two leaks and a simultaneous break.
/// @details Loss outranks demand and never spends same-step input. Repair retains the total.
TEST(PipeFailures, SharedStockAndRepair)
{
    HydraulicNetwork water = loop(2);
    HydraulicCommands c;
    c.power[7]                   = true;
    c.conditions[10]             = { 24, true };
    c.conditions[11]             = { 12, false };
    c.demand[1]                  = 1;
    c.input[1]                   = 100000;
    const HydraulicResult& first = water.step(c);
    EXPECT_EQ(first.loss.at(10).accepted, 400000);
    EXPECT_EQ(first.loss.at(11).accepted, 100000);
    EXPECT_EQ(first.delivery.at(1).accepted, 0);
    EXPECT_EQ(first.rates.at(10), 0);
    EXPECT_EQ(water.stock(1), 100000);
    EXPECT_EQ(water.step().totalLoss.at(10), 500000);
    c.conditions[10] = { };
    c.conditions[11] = { };
    c.demand.clear();
    EXPECT_EQ(water.step(c).loss.at(11).accepted, 0);
    EXPECT_EQ(water.stock(1), 100000);
    c.input.clear();
    const HydraulicResult& restored = water.step(c);
    EXPECT_EQ(restored.flow.at(10).accepted, 10000);
    EXPECT_EQ(restored.flow.at(11).accepted, 10000);
    EXPECT_EQ(restored.totalLoss.at(11), 100000);
    EXPECT_EQ(water.stock(1), 80000);
}

/// @brief Reject malformed damage and late validation failures.
/// @details No speculative debit or broken state survives the rejected step.
TEST(PipeFailures, AtomicIncident)
{
    HydraulicNetwork water = loop(1);
    HydraulicCommands c;
    c.conditions[11] = { -1, true };
    EXPECT_THROW(water.step(c), std::invalid_argument);
    c.conditions[11] = { 1, true };
    c.releases[99]   = 1;
    EXPECT_THROW(water.step(c), std::out_of_range);
    EXPECT_EQ(water.stock(1), 500000);
    EXPECT_TRUE(water.last().loss.empty());
    EXPECT_EQ(water.step().flow.at(11).accepted, 10000);
    EXPECT_EQ(water.last().totalLoss.at(11), 0);
}

/// @brief Exercise independent passive and powered paths.
/// @details Neither an absent signal nor explicit downtime banks pump throughput.
TEST(UtilityPower, RestorationAndManualStop)
{
    HydraulicNetwork water = loop(1);
    HydraulicCommands c;
    for (int tick = 0; tick < 3; ++tick) {
        EXPECT_EQ(water.step(c).flow.at(10).accepted, 0);
        EXPECT_EQ(water.last().flow.at(11).accepted, 10000);
        c.power[7] = false;
    }
    c.power[7] = true;
    EXPECT_EQ(water.step(c).flow.at(10).accepted, 10000);
    EXPECT_EQ(water.step().flow.at(10).accepted, 0);
    c.pumps[10] = { false, true };
    EXPECT_EQ(water.step(c).flow.at(10).accepted, 0);
}

/// @brief Share a supply across devices with independent permissions.
/// @details A blackout leaves surface water untouched and isolates the product port.
TEST(UtilityPower, ProcessSupply)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "water", 500000, 1000000 }, { 2, { 1, 0, 0 }, "water", 500000, 1000000 } },
        { } };
    WaterProcesses devices;
    devices.stages[3]  = { 1, 2, "water", "water", .6, true, 8 };
    devices.inlets[4]  = { { 0, 0 }, 1, "water", .6, true, 8 };
    devices.outlets[5] = { 2, "water", .6, false, true, 8 };
    HydraulicNetwork water(graph, { { 1, { 0, 0, { }, true } }, { 2, { 0, 0, { }, { }, true } } }, { }, devices);
    auto field                            = std::make_shared<RainField>();
    field->origin                         = { 0, 0 };
    field->cells[0].water                 = 4;
    std::shared_ptr<const RainField> rain = field;
    HydraulicCommands c;
    c.releases[5]              = 10000;
    c.demand[2]                = 1;
    const HydraulicResult& off = water.step(c, rain);
    EXPECT_EQ(off.treatment.at(3).accepted, 0);
    EXPECT_EQ(off.capture.at(4).accepted, 0);
    EXPECT_EQ(off.discharge.at(5).volume, 0);
    EXPECT_EQ(off.delivery.at(2).accepted, 0);
    EXPECT_EQ(rain, field);
    c.power[8]                = true;
    const HydraulicResult& on = water.step(c, rain);
    EXPECT_EQ(on.treatment.at(3).accepted, 10000);
    EXPECT_EQ(on.capture.at(4).accepted, 10000);
    EXPECT_EQ(on.discharge.at(5).volume, 10000);
    EXPECT_EQ(on.delivery.at(2).accepted, 1);
}

/// @brief Recalculate service before dispatch through a reversible bypass.
/// @details Closing the final path preserves stock. An incoming-only neighbour stays isolated.
TEST(UtilityIsolation, AlternatePathsAndSources)
{
    HydraulicNetwork water = loop();
    HydraulicCommands c;
    c.power[7]     = true;
    c.demand       = { { 3, 1 }, { 4, 1 } };
    c.openings[10] = 0;
    EXPECT_EQ(water.step(c).delivery.at(3).accepted, 1);
    EXPECT_FALSE(water.last().connected.at(4));
    EXPECT_EQ(water.last().delivery.at(4).accepted, 0);
    c.conditions[12] = { 0, true };
    EXPECT_EQ(water.step(c).delivery.at(3).accepted, 0);
    EXPECT_EQ(water.stock(3), 499999);
    c.openings[10] = 1;
    EXPECT_EQ(water.step(c).delivery.at(3).accepted, 1);
    c.power.clear();
    EXPECT_FALSE(water.step(c).connected.at(3));
    c.power[7]   = true;
    c.sources[1] = false;
    EXPECT_FALSE(water.step(c).connected.at(3));
    c.sources[3] = true;
    EXPECT_THROW(water.step(c), std::invalid_argument);
    c.sources = { { 1, true } };
    EXPECT_TRUE(water.step(c).connected.at(3));
    EXPECT_EQ(water.stock(3), 499997);
    EXPECT_EQ(water.stock(4), 500000);
}

/// @brief Reject an unrepresentable running loss before publishing a debit.
/// @details Refill on alternate ticks, then repair and retain the last valid counter.
TEST(PipeFailures, CounterOverflow)
{
    constexpr Microlitres full = 5000000000000000000LL;
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "water", full, full }, { 2, { 1, 0, 0 }, "water", 0, 1 } },
        { { 10, 1, 2, { } } } };
    HydraulicNetwork water(graph, { { 1, { 0 } }, { 2, { 0 } } }, { { 10, { 1, 1 } } });
    HydraulicCommands c;
    c.conditions[10] = { 3e14, true };
    EXPECT_EQ(water.step(c).totalLoss.at(10), full);
    c.input[1] = full;
    EXPECT_EQ(water.step(c).input.at(1).accepted, full);
    EXPECT_THROW(water.step(), std::overflow_error);
    EXPECT_EQ(water.stock(1), full);
    c.conditions[10] = { };
    EXPECT_EQ(water.step(c).totalLoss.at(10), full);
}

/// @brief Compare inspected and uninspected simulations with the same controls.
/// @details Retained values survive unknown IDs, a rejected command and a successful repair.
TEST(UtilityDiagnostics, StableRead)
{
    HydraulicNetwork water   = loop(2);
    HydraulicNetwork control = water;
    EXPECT_THROW(water.snapshot(), std::logic_error);
    HydraulicCommands c;
    c.conditions[11] = { .6, true };
    c.demand[3]      = 50000;
    water.step(c);
    control.step(c);
    HydraulicSnapshot first = water.snapshot();
    EXPECT_EQ(first->step, 1u);
    EXPECT_DOUBLE_EQ(first->nodes.at(3).requested, 0.05);
    EXPECT_DOUBLE_EQ(first->nodes.at(3).delivered, 0);
    EXPECT_EQ(first->nodes.at(3).block, UtilityBlock::Isolated);
    EXPECT_EQ(first->links.at(10).block, UtilityBlock::Power);
    EXPECT_EQ(first->links.at(11).block, UtilityBlock::Failed);
    EXPECT_DOUBLE_EQ(first->links.at(11).lost, 0.01);
    EXPECT_EQ(first->links.at(11).fluid, "water");
    EXPECT_DOUBLE_EQ(first->nodes.at(1).pressure, 2);
    EXPECT_THROW(first->links.at(999), std::out_of_range);
    EXPECT_EQ(water.snapshot()->step, 1u);
    c.openings[10] = -1;
    EXPECT_THROW(water.step(c), std::invalid_argument);
    EXPECT_EQ(water.snapshot()->step, 1u);
    c.openings[10]   = 1;
    c.power[7]       = true;
    c.conditions[11] = { };
    water.step(c);
    control.step(c);
    HydraulicSnapshot next = water.snapshot();
    EXPECT_EQ(next->step, 2u);
    EXPECT_DOUBLE_EQ(next->nodes.at(3).delivered, 0.05);
    EXPECT_DOUBLE_EQ(next->links.at(10).delivered, 0.01);
    EXPECT_DOUBLE_EQ(first->nodes.at(3).delivered, 0);
    EXPECT_DOUBLE_EQ(next->links.at(11).totalLost, 0.01);
    for (Id id : { 1u, 2u, 3u, 4u })
        EXPECT_EQ(water.stock(id), control.stock(id));
}

/// @brief Publish actual outlet volume and closing tank pressure after commit.
/// @details No observer event occurs during pause. Restart begins a new sequence.
TEST(UtilityDiagnostics, PlaySnapshots)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "raw", 1000000, 1000000 } }, { } };
    WaterProcesses devices;
    devices.outlets[5] = { 1, "raw", 6 };
    HydraulicNetwork water(graph, { { 1, { 0, 1, 1 } } }, { }, devices);
    Registry registry;
    std::vector<HydraulicSnapshot> events;
    registry.addSystem("water",
        hydraulicSystem(
            water,
            [](const HydraulicNetwork&, const Step&) {
                HydraulicCommands c;
                c.releases[5] = 200000;
                c.demand[1]   = 1;
                return c;
            },
            { }, [&](HydraulicSnapshot snapshot) { events.push_back(snapshot); }));
    World world;
    Simulation play;
    play.play(world, registry);
    play.advance(Step::seconds, { });
    play.pause(true);
    play.advance(Step::seconds, { });
    ASSERT_EQ(events.size(), 1u);
    EXPECT_DOUBLE_EQ(events[0]->outlets.at(5).discharged, .1);
    EXPECT_EQ(events[0]->outlets.at(5).block, UtilityBlock::Capacity);
    EXPECT_EQ(events[0]->nodes.at(1).block, UtilityBlock::Pressure);
    EXPECT_DOUBLE_EQ(events[0]->nodes.at(1).pressure, .0009);
    play.step({ });
    EXPECT_EQ(events.back()->step, 2u);
    play.stop();
    play.play(world, registry);
    play.advance(Step::seconds, { });
    EXPECT_EQ(events.back()->step, 1u);
    EXPECT_DOUBLE_EQ(events[0]->nodes.at(1).pressure, .0009);
}

}
