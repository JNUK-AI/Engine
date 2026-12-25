#include <gtest/gtest.h>
#include <limits>
#include <orion/Hydraulics.h>

namespace orion::Tests {

namespace {
/// @brief Construct one raw store and one product store.
/// @details The stores share a service but only an explicit conversion can connect them.
/// @param processes Authored devices and routes.
/// @param raw Opening intake volume in microlitres.
/// @param capacity Product store capacity in microlitres.
/// @return A network with no passive connections.
HydraulicNetwork works(WaterProcesses processes, Microlitres raw = 1000000, Microlitres capacity = 1000000)
{
    UtilityGraph graph {
        { { 1, { 0, 0, 0 }, "water", raw, 1000000, "raw" }, { 2, { 1, 0, 0 }, "water", 0, capacity, "product" } }, { }
    };
    return HydraulicNetwork(graph, { { 1, { 1 } }, { 2, { 1 } } }, { }, processes);
}

/// @brief Supply a half-metre cell containing one litre.
/// @details The selected site lies in column one of row zero at a nonzero origin.
/// @return Mutable fixture to publish as an immutable field.
std::shared_ptr<RainField> puddle()
{
    auto field            = std::make_shared<RainField>();
    field->origin         = { -7, 12 };
    field->cells[1].water = 4;
    field->cells[1].loss  = .2f;
    return field;
}
}

/// @brief Exercise throughput, inlet stock and output space independently.
/// @details An interrupted stage has no banked allowance and cannot spend new intake.
TEST(TreatmentRate, LimitsAndRestart)
{
    WaterProcesses processes;
    processes.stages[4]    = { 1, 2, "raw", "product", 30 };
    HydraulicNetwork water = works(processes, 600000, 650000);
    HydraulicCommands controls;
    controls.stages[4] = false;
    EXPECT_EQ(water.step(controls).treatment.at(4).accepted, 0);
    EXPECT_EQ(water.step().treatment.at(4).accepted, 0);
    controls.stages[4] = true;
    EXPECT_EQ(water.step(controls).treatment.at(4).accepted, 500000);
    EXPECT_EQ(water.step().treatment.at(4).accepted, 100000);
    controls.input[1]        = 400000;
    controls.inputClasses[1] = "raw";
    EXPECT_EQ(water.step(controls).treatment.at(4).accepted, 0);
    EXPECT_EQ(water.step().treatment.at(4).accepted, 50000);
    EXPECT_EQ(water.stock(1), 350000);
    EXPECT_EQ(water.stock(2), 650000);
    EXPECT_EQ(water.step().treatment.at(4).accepted, 0);
}

/// @brief Allocate one supply across competing stages in ID order.
/// @details A later stage cannot exceed opening stock even when the first also draws.
TEST(TreatmentRate, SharedInput)
{
    WaterProcesses processes;
    processes.stages[8]    = { 1, 2, "raw", "product", 60 };
    processes.stages[3]    = { 1, 2, "raw", "product", 18 };
    HydraulicNetwork water = works(processes, 400000);
    water.step();
    EXPECT_EQ(water.last().treatment.at(3).accepted, 300000);
    EXPECT_EQ(water.last().treatment.at(8).accepted, 100000);
    EXPECT_EQ(water.stock(1), 0);
    processes.stages[8].rated = -1;
    EXPECT_THROW(works(processes), std::invalid_argument);
}

/// @brief Keep ordinary bypass flow in its original class.
/// @details Reject cross-class links, mislabelled devices and failed external transactions.
TEST(FluidClassification, BypassAndRejection)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "works", 1000000, 1000000, "raw" },
                             { 2, { 1, 0, 0 }, "works", 0, 1000000, "product" },
                             { 3, { 2, 0, 0 }, "works", 0, 1000000, "raw" } },
        { { 9, 1, 2, { } } } };
    EXPECT_THROW(UtilityNetwork { graph }, std::invalid_argument);
    graph.links.front().to = 3;
    WaterProcesses processes;
    processes.stages[4] = { 1, 2, "raw", "product", 30 };
    HydraulicNetwork water(graph, { { 1, { 60 } }, { 2, { 0 } }, { 3, { 0 } } }, { { 9, { 1, 15 } } }, processes);
    HydraulicCommands bad;
    bad.input[2]  = 4;
    bad.stages[4] = false;
    EXPECT_THROW(water.step(bad), std::invalid_argument);
    bad.inputClasses[2] = "raw";
    EXPECT_THROW(water.step(bad), std::invalid_argument);
    EXPECT_EQ(water.stock(1), 1000000);
    water.step();
    EXPECT_EQ(water.fluidClass(3), "raw");
    EXPECT_EQ(water.stock(3), 250000);
    EXPECT_EQ(water.fluidClass(2), "product");
    EXPECT_EQ(water.stock(2), 500000);
    EXPECT_EQ(water.stock(1), 250000);
    processes.stages[4].product = "raw";
    EXPECT_THROW(works(processes), std::invalid_argument);
    processes.stages.clear();
    processes.inlets[3] = { { 0, 0 }, 1, "product", 10 };
    EXPECT_THROW(works(processes), std::invalid_argument);
}

/// @brief Exchange rain and pipe volume once, leaving infiltration separate.
/// @details Check moving origin, blocking, shared cells and receiving capacity.
TEST(SurfaceCapture, HalfMetreCell)
{
    WaterProcesses processes;
    processes.inlets[2]                             = { { -6.25, 12.25 }, 1, "raw", 30 };
    HydraulicNetwork water                          = works(processes, 0);
    std::shared_ptr<const RainField> field          = puddle();
    const std::shared_ptr<const RainField> original = field;
    EXPECT_EQ(water.step({ }, field).capture.at(2).accepted, 500000);
    EXPECT_FLOAT_EQ(original->cells[1].water, 4);
    EXPECT_FLOAT_EQ(field->cells[1].water, 2);
    EXPECT_FLOAT_EQ(field->cells[1].loss, .2f);
    HydraulicCommands controls;
    controls.inlets[2] = false;
    EXPECT_EQ(water.step(controls, field).capture.at(2).accepted, 0);
    controls.inlets[2] = true;
    EXPECT_EQ(water.step(controls, field).capture.at(2).accepted, 500000);
    EXPECT_FLOAT_EQ(field->cells[1].water, 0);
    EXPECT_EQ(water.stock(1), 1000000);
    field = puddle();
    EXPECT_EQ(water.step({ }, field).capture.at(2).accepted, 0);
    EXPECT_FLOAT_EQ(field->cells[1].water, 4);
    processes.inlets[3]              = { { -6.3, 12.1 }, 1, "raw", 60 };
    HydraulicNetwork limited         = works(processes, 300000);
    std::shared_ptr<RainField> moved = puddle();
    moved->origin.x                  = 20;
    field                            = moved;
    EXPECT_EQ(limited.step({ }, field).capture.at(2).accepted, 0);
    field = puddle();
    limited.step({ }, field);
    EXPECT_EQ(limited.last().capture.at(3).accepted, 200000);
    EXPECT_NEAR(field->cells[1].water, 1.2, 1e-6);
}

/// @brief Reject a bad depth after another inlet has already reserved volume.
/// @details Preserve both published water and the prior device state until a successful retry.
TEST(SurfaceCapture, AtomicSnapshot)
{
    WaterProcesses processes;
    processes.inlets[2]                    = { { -6.25, 12.25 }, 1, "raw", 30 };
    processes.inlets[3]                    = { { -6.75, 12.25 }, 1, "raw", 30 };
    HydraulicNetwork water                 = works(processes, 0);
    std::shared_ptr<RainField> invalid     = puddle();
    invalid->cells[0].water                = std::numeric_limits<float>::quiet_NaN();
    std::shared_ptr<const RainField> field = invalid;
    EXPECT_THROW(water.step({ }, field), std::invalid_argument);
    EXPECT_EQ(field, invalid);
    EXPECT_EQ(water.stock(1), 0);
    EXPECT_TRUE(water.last().capture.empty());
    field = puddle();
    water.step({ }, field);
    EXPECT_EQ(water.stock(1), 500000);
}

/// @brief Credit overflow once across multiple eligible outlets.
/// @details A blocked outlet retains excess at the sender. A full tank with no offer cannot spill.
TEST(OverflowDischarge, ExcessAndRecovery)
{
    WaterProcesses processes;
    processes.outlets[6]   = { 1, "raw", 12, true };
    processes.outlets[5]   = { 1, "raw", 6, true };
    HydraulicNetwork water = works(processes, 900000);
    HydraulicCommands offer;
    offer.input[1]               = 500000;
    offer.inputClasses[1]        = "raw";
    offer.outlets[6]             = false;
    const HydraulicResult& first = water.step(offer);
    EXPECT_EQ(first.input.at(1).accepted, 100000);
    EXPECT_EQ(first.input.at(1).diverted, 100000);
    EXPECT_EQ(first.input.at(1).rejected(), 300000);
    EXPECT_EQ(first.discharge.at(5).fluid, "raw");
    EXPECT_EQ(first.discharge.at(5).volume, 100000);
    EXPECT_EQ(first.discharge.at(6).volume, 0);
    offer.outlets[6] = true;
    EXPECT_EQ(water.step(offer).input.at(1).diverted, 300000);
    EXPECT_EQ(water.step().discharge.at(5).volume, 0);
    EXPECT_EQ(water.stock(1), 1000000);
}

/// @brief Release treated stock only on a requested ordinary outlet.
/// @details Distinguish opening stock from newly treated volume and reject a wrong outlet class.
TEST(OverflowDischarge, TreatedOutlet)
{
    WaterProcesses processes;
    processes.stages[1]    = { 1, 2, "raw", "product", 30 };
    processes.outlets[2]   = { 2, "product", 15, false };
    HydraulicNetwork water = works(processes);
    HydraulicCommands release;
    release.releases[2] = 500000;
    EXPECT_EQ(water.step(release).discharge.at(2).volume, 0);
    EXPECT_EQ(water.step(release).discharge.at(2).volume, 250000);
    EXPECT_EQ(water.stock(1), 0);
    EXPECT_EQ(water.stock(2), 750000);
    processes.outlets[2].fluid = "raw";
    EXPECT_THROW(works(processes), std::invalid_argument);
}

/// @brief Observe live snapshot exchange through the ordinary R04 dispatch path.
/// @details Pause, manual advance and fresh Play retain independent authored rain.
TEST(SurfaceCapture, PlayBinding)
{
    WaterProcesses devices;
    devices.inlets[8] = { { -6.25, 12.25 }, 1, "raw", 30 };
    World world;
    Id sky                                    = world.create("test catchment");
    world.at(sky).surface.emplace().rainField = puddle();
    Registry registry;
    registry.addSystem("rain capture", hydraulicSystem(works(devices, 0), { }, sky));
    Simulation game;
    game.play(world, registry);
    game.advance(Step::seconds, { });
    EXPECT_FLOAT_EQ(game.world().at(sky).surface->rainField->cells[1].water, 2);
    game.pause(true);
    game.advance(Step::seconds, { });
    EXPECT_FLOAT_EQ(game.world().at(sky).surface->rainField->cells[1].water, 2);
    game.step({ });
    EXPECT_FLOAT_EQ(game.world().at(sky).surface->rainField->cells[1].water, 0);
    game.stop();
    EXPECT_FLOAT_EQ(world.at(sky).surface->rainField->cells[1].water, 4);
    game.play(world, registry);
    game.advance(Step::seconds, { });
    EXPECT_FLOAT_EQ(game.world().at(sky).surface->rainField->cells[1].water, 2);
}

/// @brief Settle only rejected stock that is still available in the reverse direction.
/// @details External inflow and a reverse pipe compete for a single overflow budget.
TEST(OverflowDischarge, SharedOutletAndReverseFlow)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "foul", 900000, 1000000 }, { 2, { 1, 0, 0 }, "foul", 500000, 500000 } },
        { { 9, 1, 2, { }, true } } };
    WaterProcesses devices;
    devices.outlets[1] = { 1, "foul", 15, true };
    HydraulicNetwork water(graph, { { 1, { 0 } }, { 2, { 30 } } }, { { 9, { 1, 30 } } }, devices);
    HydraulicCommands commands;
    commands.input[1]             = 200000;
    const HydraulicResult& result = water.step(commands);
    EXPECT_EQ(result.input.at(1).accepted, 100000);
    EXPECT_EQ(result.input.at(1).diverted, 100000);
    EXPECT_EQ(result.flow.at(9).diverted, -150000);
    EXPECT_EQ(result.flow.at(9).rejected(), -350000);
    EXPECT_EQ(result.discharge.at(1).volume, 250000);
    EXPECT_EQ(water.stock(2), 350000);
    EXPECT_EQ(water.stock(1), 1000000);
    commands.releases[1] = 1;
    EXPECT_THROW(water.step(commands), std::invalid_argument);
    EXPECT_EQ(water.stock(2), 350000);
    commands           = { };
    commands.demand[1] = 250000;
    EXPECT_EQ(water.step(commands).discharge.at(1).volume, 0);
    EXPECT_EQ(water.stock(2), 350000);
    EXPECT_EQ(water.step().flow.at(9).accepted, -250000);
    EXPECT_EQ(water.last().discharge.at(1).volume, 100000);
    EXPECT_EQ(water.stock(2), 0);
}

/// @brief Apply class restrictions at the manual accounting boundary too.
/// @details Untyped or incorrect deposits into an explicitly classified store leave it empty.
TEST(FluidClassification, DirectDeposit)
{
    UtilityNetwork network({ { { 7, { }, "water", 0, 100, "treated" } }, { } });
    UtilityBatch batch;
    batch.external[7].input = 50;
    EXPECT_THROW(network.apply(batch), std::invalid_argument);
    batch.external[7].inputClass = "raw";
    EXPECT_THROW(network.apply(batch), std::invalid_argument);
    batch.external[7].inputClass = "treated";
    network.apply(batch);
    EXPECT_EQ(network.stock(7), 50);
}

}
