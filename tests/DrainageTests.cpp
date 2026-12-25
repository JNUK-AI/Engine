#include <gtest/gtest.h>
#include <orion/Drainage.h>
#include <orion/Hydraulics.h>

namespace orion::Tests {

namespace {
/// @brief Make a one-square-metre inlet with an optional surcharge ceiling.
/// @details All cells in this fixture collect stormwater.
/// @param limit Maximum surface volume for returns in microlitres.
/// @return Dry session.
FloodField basin(Microlitres limit = 1000000)
{
    return FloodField({ { 7, { 0, DrainTarget::Inlet, 1000000, 0, 0, limit } } }, { }, "storm");
}

/// @brief Bind two inlets and two spill points to one cell.
/// @details Both inlets share a receiver and each permits half a litre per tick.
/// @param initial Opening microlitres in the first node.
/// @param capacity First node capacity in microlitres.
/// @return Independent session with no pipes.
HydraulicNetwork drains(Microlitres initial = 0, Microlitres capacity = 2000000)
{
    UtilityGraph graph {
        { { 1, { 0, 0, 0 }, "storm", initial, capacity }, { 2, { 0, 1, 0 }, "combined", 500000, 500000 } }, { }
    };
    WaterProcesses devices;
    devices.inlets[9]  = { { 0, 0 }, 1, "storm", 30, true, { }, 7 };
    devices.inlets[3]  = devices.inlets[9];
    devices.returns[4] = { 1, 7, "storm" };
    devices.returns[5] = { 2, 7, "combined" };
    return HydraulicNetwork(graph, { { 1, { 1 } }, { 2, { 1 } } }, { }, devices);
}
}

/// @brief Check hydraulic barriers and slopes.
/// @details A disconnected cell and a downhill hollow retain water.
TEST(SurfacePartition, Wall)
{
    FloodField field(
        { { 1, { 5 } }, { 2, { 3 } }, { 3, { 4, DrainTarget::Inlet } }, { 4, { 6 } }, { 5, { 2, DrainTarget::Exit } } },
        { { 1, 3 }, { 3, 2 }, { 4, 5 } }, "storm");
    EXPECT_EQ(field.destination(1), 3);
    EXPECT_EQ(field.destination(4), 5);
    EXPECT_FALSE(field.destination(2));
    EXPECT_THROW(FloodField({ { 1, { NAN } } }, { }, "storm"), std::invalid_argument);
    EXPECT_THROW(FloodField({ { 1, { 1 } } }, { { 1, 2 } }, "storm"), std::out_of_range);
}

/// @brief Resolve flats by distance then identity.
/// @details Reversed and repeated seams do not alter the winning terminal.
TEST(SurfaceFlats, Ties)
{
    std::map<Id, DrainageCell> cells { { 1, { 1, DrainTarget::Exit } }, { 2, { 1 } }, { 3, { 1, DrainTarget::Inlet } },
        { 4, { 1 } }, { 5, { 1 } }, { 6, { 1 } } };
    for (bool reverse : { false, true }) {
        std::vector<std::pair<Id, Id>> edges { { 3, 2 }, { 2, 1 }, { 2, 1 }, { 2, 4 }, { 3, 4 }, { 5, 6 } };
        if (reverse)
            std::reverse(edges.begin(), edges.end());
        FloodField field(cells, edges, "storm");
        EXPECT_EQ(field.destination(2), 1);
        EXPECT_EQ(field.destination(4), 3);
        EXPECT_EQ(field.destination(3), 3);
        EXPECT_FALSE(field.destination(5));
    }
}

/// @brief Partition equal one-millimetre pulses.
/// @details Retention applies to the remainder after infiltration.
TEST(RunoffYield, Area)
{
    FloodField field({ { 1, { 1 } }, { 2, { 1, DrainTarget::None, 1000000, 5000, 2500 } } }, { }, "storm");
    RunoffReport report = field.rain({ { 1, 1000000 }, { 2, 1000000 } });
    EXPECT_EQ(report.precipitation, 2000000);
    EXPECT_EQ(report.infiltrated, 500000);
    EXPECT_EQ(report.retained, 125000);
    EXPECT_EQ(field.retained(2), 125000);
    EXPECT_EQ(field.stock(2, "storm"), 375000);
    EXPECT_EQ(field.stock(1, "storm"), 1000000);
    EXPECT_THROW(FloodField({ { 1, { 0, DrainTarget::None, 0 } } }, { }, "storm"), std::invalid_argument);
    EXPECT_THROW(FloodField({ { 1, { 0, DrainTarget::None, 10, -1 } } }, { }, "storm"), std::invalid_argument);
    EXPECT_THROW(FloodField({ { 1, { 0, DrainTarget::None, 10, 0, 10001 } } }, { }, "storm"), std::invalid_argument);
}

/// @brief Preserve all three carries over streaming.
/// @details A failed pulse cannot change a later partition.
TEST(RunoffCarry, Fractional)
{
    FloodField field({ { 7, { 1, DrainTarget::None, 250000, 3333, 3333 } } }, { }, "storm");
    FloodField reference = field;
    field.rain({ { 7, 3 } });
    field.remap({ });
    EXPECT_THROW(field.rain({ { 7, 1 } }), std::invalid_argument);
    field.remap({ 7 });
    EXPECT_THROW(field.rain({ { 7, 100 }, { 9, 1 } }), std::out_of_range);
    for (int i = 0; i < 97; ++i)
        field.rain({ { 7, 1 } });
    reference.rain({ { 7, 100 } });
    EXPECT_EQ(field.stock(7, "storm"), reference.stock(7, "storm"));
    EXPECT_EQ(field.retained(7), reference.retained(7));
    EXPECT_EQ(field.retained(7), 5);
}

/// @brief Share receiver and cell budgets.
/// @details Capture uses only whole live mobile stock.
TEST(InletAllocation, Competition)
{
    FloodField field = basin();
    field.rain({ { 7, 800000 } });
    HydraulicNetwork water = drains(0, 600000);
    HydraulicResult report = water.step({ }, field);
    EXPECT_EQ(report.capture.at(3).accepted, 500000);
    EXPECT_EQ(report.capture.at(9).accepted, 100000);
    EXPECT_EQ(field.stock(7, "storm"), 200000);
    HydraulicCommands block;
    block.inlets[3] = false;
    block.demand[1] = 600000;
    water.step(block, field);
    EXPECT_EQ(water.step({ }, field).capture.at(9).accepted, 200000);
    block.inlets[3] = true;
    field.rain({ { 7, 100 } });
    EXPECT_EQ(water.step(block, field).capture.at(3).accepted, 100);
}

/// @brief Keep mapped and R80 capture independent.
/// @details Off-window and overlapping tile IDs confer no extra budget.
TEST(InletIdentity, Seam)
{
    FloodField field = basin();
    field.rain({ { 7, 700000 } });
    HydraulicNetwork water                = drains();
    std::shared_ptr<const RainField> rain = std::make_shared<RainField>();
    water.step({ }, rain);
    field.remap({ });
    water.step({ }, field);
    EXPECT_EQ(water.stock(1), 0);
    field.remap({ 7, 7 });
    water.step({ }, field);
    EXPECT_EQ(water.stock(1), 700000);
    EXPECT_EQ(field.stock(7, "storm"), 0);
}

/// @brief Limit returns and preserve fluid identities.
/// @details Only storm stock may re-enter the storm inlet.
TEST(SurchargeExchange, Classes)
{
    FloodField field       = basin(300000);
    HydraulicNetwork water = drains(200000);
    HydraulicCommands commands;
    commands.returns       = { { 4, 300000 }, { 5, 300000 } };
    HydraulicResult report = water.step(commands, field);
    EXPECT_EQ(report.returns.at(4).accepted, 200000);
    EXPECT_EQ(report.returns.at(5).accepted, 100000);
    EXPECT_TRUE(report.discharge.empty());
    EXPECT_EQ(water.stock(2), 400000);
    commands.inlets = { { 3, false }, { 9, false } };
    EXPECT_EQ(water.step(commands, field).returns.at(5).accepted, 0);
    commands.inlets[3] = true;
    EXPECT_EQ(water.step(commands, field).returns.at(5).accepted, 200000);
    EXPECT_EQ(field.stock(7, "combined"), 300000);
    EXPECT_EQ(field.stock(7, "storm"), 0);
    WaterProcesses invalid;
    invalid.returns[1] = { 1, 7, "combined" };
    EXPECT_THROW(HydraulicNetwork({ { { 1, { 0, 0, 0 }, "storm" } }, { } }, { { 1, { 0 } } }, { }, invalid),
        std::invalid_argument);
}

/// @brief Roll back capture on a failed return.
/// @details The two directions draw from separate opening budgets.
TEST(SurchargeTiming, Retry)
{
    FloodField field       = basin();
    HydraulicNetwork water = drains();
    field.rain({ { 7, 50 } });
    HydraulicCommands commands;
    commands.returns = { { 4, 50 }, { 5, -1 } };
    EXPECT_THROW(water.step(commands, field), std::invalid_argument);
    EXPECT_EQ(field.stock(7, "storm"), 50);
    EXPECT_EQ(water.stock(1), 0);
    commands.returns.erase(5);
    EXPECT_THROW(water.step(commands), std::invalid_argument);
    EXPECT_EQ(water.step(commands, field).returns.at(4).accepted, 0);
    water.step(commands, field);
    EXPECT_EQ(water.stock(1), 0);
    EXPECT_EQ(field.stock(7, "storm"), 50);
    water.step({ }, field);
    EXPECT_EQ(water.stock(1), 50);
}

/// @brief Stream wet cells out and back.
/// @details A rejected remap preserves the previous window.
TEST(FloodContinuity, Windows)
{
    FloodField field({ { 1, { 1 } }, { 2, { 1 } }, { 3, { 1 } } }, { }, "storm");
    field.remap({ 1, 2 });
    field.rain({ { 1, 10 }, { 2, 20 } });
    field.remap({ 2, 3 });
    EXPECT_THROW(field.remap({ 1, 9 }), std::out_of_range);
    field.rain({ { 3, 30 } });
    EXPECT_THROW(field.rain({ { 1, 10 } }), std::invalid_argument);
    field.remap({ 1, 2 });
    EXPECT_EQ(field.stock(1, "storm"), 10);
    EXPECT_EQ(field.stock(2, "storm"), 20);
    EXPECT_EQ(field.stock(3, "storm"), 30);
    EXPECT_EQ(basin().stock(7, "storm"), 0);
}

/// @brief Distinguish explicit exits from hidden storage.
/// @details An inactive terminal still receives routed rain.
TEST(SurfaceExits, Balance)
{
    FloodField field(
        { { 1, { 2 } }, { 2, { 1, DrainTarget::Exit } }, { 3, { 1, DrainTarget::Inlet } }, { 4, { 2 } }, { 5, { 0 } } },
        { { 1, 2 }, { 4, 3 } }, "storm");
    field.remap({ 1, 4, 5 });
    RunoffReport report = field.rain({ { 1, 10 }, { 4, 20 }, { 5, 30 } });
    EXPECT_EQ(report.exports.at(2), 10);
    EXPECT_EQ(report.precipitation, report.exports.at(2) + field.stock(3, "storm") + field.stock(5, "storm"));
    EXPECT_TRUE(field.rain({ }).exports.empty());
}

/// @brief Share a receiver across distinct surface sources.
/// @details A powered stable inlet has priority. R08 supplies only the remaining space.
TEST(InletIdentity, IndependentSources)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "storm", 0, 600000 } }, { } };
    WaterProcesses devices;
    devices.inlets[1] = { { 0, 0 }, 1, "storm", 30, true, 17, 7 };
    devices.inlets[2] = { { 0, 0 }, 1, "storm", 30 };
    HydraulicNetwork water(graph, { { 1, { 0 } } }, { }, devices);
    auto opening                          = std::make_shared<RainField>();
    opening->origin                       = { 0, 0 };
    opening->cells[0].water               = 4;
    std::shared_ptr<const RainField> rain = opening;
    FloodField field                      = basin();
    field.rain({ { 7, 700000 } });
    HydraulicCommands commands;
    commands.power[17] = true;
    FloodField invalid({ { 7, { 1 } } }, { }, "storm");
    EXPECT_THROW(water.step(commands, rain, &invalid), std::invalid_argument);
    EXPECT_EQ(rain, opening);
    water.step(commands, rain, &field);
    EXPECT_EQ(field.stock(7, "storm"), 200000);
    EXPECT_EQ(water.last().capture.at(2).accepted, 100000);
    EXPECT_FLOAT_EQ(rain->cells[0].water, 3.6f);
    EXPECT_FLOAT_EQ(opening->cells[0].water, 4);
    commands.demand[1] = 600000;
    water.step(commands, field);
    water.step({ }, field);
    EXPECT_EQ(water.stock(1), 0);
    EXPECT_EQ(field.stock(7, "storm"), 200000);
}

/// @brief Check maximum pulse arithmetic and rollback.
/// @details Depth and area are independently bounded before multiplication.
TEST(RunoffYield, Limits)
{
    FloodField field({ { 1, { 0, DrainTarget::None, UINT32_MAX } } }, { }, "storm");
    EXPECT_THROW(field.rain({ { 1, -1 } }), std::invalid_argument);
    EXPECT_THROW(field.rain({ { 1, 4294967296LL } }), std::invalid_argument);
    EXPECT_EQ(field.rain({ { 1, UINT32_MAX } }).precipitation, 18446744065119LL);
    EXPECT_EQ(field.stock(1, "storm"), 18446744065119LL);
}

/// @brief Protect opening stock and retained surface water.
/// @details A demand competes with a spill while an inactive destination refuses it.
TEST(SurchargeExchange, Reservation)
{
    FloodField field({ { 7, { 0, DrainTarget::Inlet, 1000000, 0, 10000, 100 } } }, { }, "storm");
    field.rain({ { 7, 80 } });
    WaterProcesses devices;
    devices.returns[4] = { 1, 7, "storm" };
    HydraulicNetwork water({ { { 1, { 0, 0, 0 }, "storm", 100, 100 } }, { } }, { { 1, { 0 } } }, { }, devices);
    HydraulicCommands commands;
    commands.returns[4] = 100;
    FloodField boundary({ { 7, { 0, DrainTarget::Exit } } }, { }, "storm");
    EXPECT_THROW(water.step(commands, boundary), std::invalid_argument);
    EXPECT_EQ(water.stock(1), 100);
    field.remap({ });
    EXPECT_EQ(water.step(commands, field).returns.at(4).accepted, 0);
    field.remap({ 7 });
    commands.demand[1] = 90;
    EXPECT_EQ(water.step(commands, field).returns.at(4).accepted, 10);
    EXPECT_EQ(field.stock(7, "storm"), 10);
    EXPECT_EQ(field.retained(7), 80);
    EXPECT_EQ(water.stock(1), 0);
}

}
