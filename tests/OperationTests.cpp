#include <gtest/gtest.h>
#include <orion/Operation.h>

namespace orion::Tests {

namespace {
/// @brief Construct a works with a small intermediate tank.
/// @details All volumes are whole microlitres and feed starts at a marked source.
/// @param devices Optional stages and outlets.
/// @param buffer Initial intermediate stock.
/// @return Independent hydraulic network.
HydraulicNetwork works(WaterProcesses devices = { }, Microlitres buffer = 0)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "raw", 100, 200 }, { 2, { 1, 0, 0 }, "clean", buffer, 60 },
                             { 3, { 2, 0, 0 }, "waste", 0, 100 } },
        { } };
    return HydraulicNetwork(graph, { { 1, { 2, 0, { }, true } }, { 2, { 1 } }, { 3, { 1 } } }, { }, devices);
}

/// @brief Build a serial process.
/// @details The downstream device sorts before the upstream one.
/// @return Explicit stage configuration.
WaterProcesses chain()
{
    WaterProcesses devices;
    devices.stages[9] = { 1, 2, "raw", "clean", 1 };
    devices.stages[3] = { 2, 3, "clean", "waste", 1 };
    return devices;
}

/// @brief Configure a return route from node one.
/// @details Receiver two has only sixty microlitres of space.
/// @param fraction Ten-thousandths of accepted delivery.
/// @return Reusable plan.
OperationPlan recycle(int fraction = 5000)
{
    OperationPlan plan;
    plan.routes[1] = { 2, "clean", fraction };
    return plan;
}

/// @brief Request a delivery from the feed node.
/// @details No additional input is supplied.
/// @param volume Requested microlitres.
/// @return Tick commands.
OperationInput draw(Microlitres volume)
{
    OperationInput in;
    in.commands.demand[1] = volume;
    return in;
}
}

/// @brief Check typed process admission and stable arbitration.
/// @details The first stage uses space and the next takes the remaining feed.
TEST(ProcessChains, Priority)
{
    WaterProcesses devices = chain();
    devices.stages[3]      = { 1, 2, "raw", "bad", 1 };
    EXPECT_THROW(works(devices), std::invalid_argument);
    devices.stages[3].product = "clean";
    devices.stages[9]         = { 1, 3, "raw", "waste", 1 };
    WaterOperation run(works(devices));
    run.step();
    EXPECT_EQ(run.network().last().treatment.at(3).accepted, 60);
    EXPECT_EQ(run.network().last().treatment.at(9).accepted, 40);
}

/// @brief Prevent same-step reuse in either direction.
/// @details An outage leaves the intermediate store full.
TEST(ProcessBuffers, Serial)
{
    WaterOperation run(works(chain()));
    run.step();
    EXPECT_EQ(run.network().stock(3), 0);
    OperationInput in;
    in.commands.stages[3] = false;
    run.step(in);
    EXPECT_EQ(run.network().stock(2), 60);
    in.commands.stages[3] = true;
    run.step(in);
    EXPECT_EQ(run.network().stock(2), 0);
    EXPECT_EQ(run.network().stock(3), 60);
    run.step();
    EXPECT_EQ(run.network().stock(2), 40);
}

/// @brief Protect ordinary release priority over lower-ID overflow.
/// @details External diversion consumes only remaining boundary allowance.
TEST(OutletBudgets, Priority)
{
    WaterProcesses devices;
    devices.outlets[2] = { 2, "clean", 1, true };
    devices.outlets[8] = { 1, "raw", 1 };
    OperationPlan plan;
    plan.receivers = { { 2, 7 } };
    plan.limits[7] = 50;
    EXPECT_THROW(WaterOperation(works(devices, 60), plan), std::invalid_argument);
    plan.receivers[8] = 7;
    plan.limits[7]    = -1;
    EXPECT_THROW(WaterOperation(works(devices, 60), plan), std::invalid_argument);
    plan.limits[7] = 50;
    WaterOperation run(works(devices, 60), plan);
    OperationInput in;
    in.commands.input[2]          = 70;
    in.commands.releases[8]       = 30;
    const OperationReport& report = run.step(in);
    EXPECT_EQ(report.tick.released, 50);
    EXPECT_EQ(report.received.at(7).at("raw"), 30);
    EXPECT_EQ(report.received.at(7).at("clean"), 20);
    EXPECT_EQ(report.tick.imported, 20);
    EXPECT_EQ(run.network().last().input.at(2).rejected(), 50);
    EXPECT_EQ(run.step(in).tick.released, 50);
}

/// @brief Reconcile signed overflow from a reverse transfer.
/// @details Unaccepted flow stays upstream and does not count as an import.
TEST(OutletAccounting, Reverse)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "water", 20, 20 }, { 2, { 1, 0, 0 }, "water", 80, 80 } },
        { { 1, 1, 2, { }, true } } };
    WaterProcesses devices;
    devices.outlets[1] = { 1, "water", 1, true };
    OperationPlan plan;
    plan.receivers[1] = 7;
    plan.limits[7]    = 30;
    WaterOperation run(HydraulicNetwork(graph, { { 1, { 0 } }, { 2, { 1 } } }, { { 1, { 1, 1 } } }, devices), plan);
    run.step();
    EXPECT_EQ(run.network().last().flow.at(1).diverted, -30);
    EXPECT_EQ(run.network().stock(2), 50);
    EXPECT_EQ(run.last().tick.imported, 0);
    EXPECT_EQ(run.last().received.at(7).at("water"), 30);
    EXPECT_EQ(run.last().tick.closing, 70);
}

/// @brief Retry the first slot after a period boundary.
/// @details A missed import never becomes a future offer.
TEST(DutySchedules, Retry)
{
    OperationPlan plan;
    plan.sources[1] = { };
    EXPECT_THROW(WaterOperation(works(), plan), std::invalid_argument);
    plan.sources = { { 2, { true } } };
    EXPECT_THROW(WaterOperation(works(), plan), std::invalid_argument);
    plan.sources = { { 1, { true, false } } };
    WaterOperation run(works(), plan);
    OperationInput in;
    in.commands.boundaries[1] = { SupplyKind::Import, "raw", 10, 10, true, true };
    EXPECT_EQ(run.step(in).tick.imported, 10);
    EXPECT_EQ(run.step(in).tick.imported, 0);
    in.commands.demand[1] = -1;
    EXPECT_THROW(run.step(in), std::invalid_argument);
    EXPECT_EQ(run.last().ticks, 2u);
    in.commands.demand.clear();
    EXPECT_EQ(run.step(in).tick.imported, 10);
    EXPECT_EQ(run.network().stock(1), 120);
}

/// @brief Intersect schedule, manual, power and damage permissions.
/// @details An off slot cannot overwrite persistent operator commands.
TEST(DutyPermissions, Interlocks)
{
    OperationPlan plan;
    plan.stages[9] = { false, true };
    WaterOperation run(works(chain()), plan);
    OperationInput in;
    in.commands.stages[9] = false;
    run.step(in);
    run.step();
    EXPECT_EQ(run.network().stock(2), 0);
    in.commands.stages[9] = true;
    run.step(in);
    EXPECT_EQ(run.network().stock(2), 0);
    run.step();
    EXPECT_EQ(run.network().stock(2), 60);
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "water", 20, 20 }, { 2, { 1, 1, 0 }, "water", 0, 20 } },
        { { 1, 1, 2, { } } } };
    plan.stages.clear();
    plan.pumps[1] = { false, true };
    PipeProfile pipe { 1, 1, 1, 2 };
    pipe.power = 4;
    WaterOperation pump(HydraulicNetwork(graph, { { 1, { 0 } }, { 2, { 1 } } }, { { 1, pipe } }), plan);
    OperationInput powered;
    powered.commands.power[4] = true;
    pump.step(powered);
    pump.step();
    powered.commands.conditions[1] = { 0, true };
    pump.step(powered);
    pump.step(powered);
    powered.commands.conditions[1] = { };
    pump.step(powered);
    EXPECT_EQ(pump.network().stock(2), 0);
    pump.step(powered);
    EXPECT_EQ(pump.network().stock(2), 20);
}

/// @brief Compare small withdrawals to a single delivery.
/// @details Queue only the portion of delivered volume eligible for return.
TEST(DelayedReturns, Residual)
{
    EXPECT_THROW(WaterOperation(works(), recycle(10001)), std::invalid_argument);
    OperationPlan plan   = recycle();
    plan.routes[1].fluid = "bad";
    EXPECT_THROW(WaterOperation(works(), plan), std::invalid_argument);
    WaterOperation split(works(), recycle(3333));
    WaterOperation whole = split;
    for (int i = 0; i < 10; ++i)
        split.step(draw(1));
    whole.step(draw(10));
    EXPECT_EQ(split.last().total.consumed, 7);
    split.step();
    whole.step();
    EXPECT_EQ(split.network().stock(2), whole.network().stock(2));
    EXPECT_EQ(whole.network().stock(2), 3);
    EXPECT_EQ(whole.step(draw(200)).pending.at(1), 30);
}

/// @brief Reject a due offer once and only once.
/// @details A failed tick retains the queue even if the receiver is full.
TEST(ReturnExpiry, Full)
{
    WaterOperation run(works({ }, 60), recycle());
    run.step(draw(20));
    OperationInput in;
    in.commands.releases[42] = 1;
    EXPECT_THROW(run.step(in), std::out_of_range);
    EXPECT_EQ(run.last().pending.at(1), 10);
    in.commands.releases.clear();
    in.commands.demand[2] = 30;
    EXPECT_EQ(run.step(in).tick.rejected, 10);
    EXPECT_EQ(run.last().offers.at(1).accepted, 0);
    run.step();
    EXPECT_EQ(run.network().stock(2), 30);
    EXPECT_EQ(run.last().total.rejected, 10);
}

/// @brief Reconcile stormwater, treatment and leaks over two reporting periods.
/// @details Independent stock sums include retained rain and pending returns.
TEST(SystemLedger, Storm)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "raw", 1000, 2000 }, { 2, { 1, 0, 0 }, "raw", 0, 2000 },
                             { 3, { 2, 0, 0 }, "water", 0, 2000 } },
        { { 7, 1, 2, { } } } };
    WaterProcesses devices;
    devices.stages[4] = { 2, 3, "raw", "water", 1 };
    devices.inlets[1] = { { 0, 0 }, 1, "raw", 1, true, { }, 5 };
    PipeProfile pipe { 1, 0.001, 1, 1 };
    pipe.condition.leakRate = 0.0006;
    OperationPlan plan;
    plan.routes[3] = { 1, "raw", 5000 };
    plan.period    = 4;
    plan.pumps[7]  = { true, true, false, true };
    FloodField field({ { 5, { 0, DrainTarget::Inlet, 1000000, 2500, 5000 } } }, { }, "raw");
    WaterOperation run(
        HydraulicNetwork(graph, { { 1, { 1 } }, { 2, { 1 } }, { 3, { 1 } } }, { { 7, pipe } }, devices), plan, field);
    Microlitres expected = 1000;
    for (int i = 0; i < 8; ++i) {
        OperationInput in;
        in.depths[5]                  = 40;
        in.commands.demand[3]         = 4;
        in.commands.input[1]          = 5;
        const OperationReport& report = run.step(in);
        EXPECT_EQ(report.tick.opening, expected);
        EXPECT_EQ(report.tick.infiltrated, 10);
        EXPECT_EQ(report.tick.leaked, 10);
        EXPECT_EQ(run.network().last().flow.at(7).accepted, i % 4 == 2 ? 0 : 16);
        expected += 5 + 40 - 10 - 10 - (i < 2 ? 0 : 2);
        Microlitres observed = run.network().stock(1) + run.network().stock(2) + run.network().stock(3)
            + run.field().retained(5) + run.field().stock(5, "raw") + report.pending.at(3);
        EXPECT_EQ(observed, expected);
        EXPECT_EQ(report.tick.closing, expected);
        EXPECT_EQ(report.period.rainfall, (i % 4 + 1) * 40);
    }
    EXPECT_EQ(run.last().total.rainfall, 320);
}

/// @brief Fail on a late whole-volume overflow.
/// @details The hydraulic candidate and its controls must roll back together.
TEST(LedgerLimits, Overflow)
{
    constexpr Microlitres limit = std::numeric_limits<Microlitres>::max();
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "raw", limit - 2, limit }, { 2, { 1, 0, 0 }, "water", 0, 20 } }, { } };
    WaterOperation run(HydraulicNetwork(graph, { { 1, { 0 } }, { 2, { 0 } } }, { }));
    run.step();
    OperationInput in;
    in.commands.input[2] = 3;
    EXPECT_THROW(run.step(in), std::overflow_error);
    EXPECT_EQ(run.network().stock(2), 0);
    EXPECT_EQ(run.last().ticks, 1u);
    in.commands.input[2] = 2;
    EXPECT_EQ(run.step(in).tick.closing, limit);
}

/// @brief Exercise real pause, manual step and restart.
/// @details Each registry copy starts at the same duty and return residual.
TEST(RestartContinuity, Play)
{
    WaterOperation original(works(), recycle());
    Registry registry;
    std::vector<OperationReport> events;
    registry.addSystem("cycle",
        operationSystem(
            original, [](const WaterOperation&, const Step&) { return draw(1); }, { },
            [&](const WaterOperation& run) { events.push_back(run.last()); }));
    World world;
    Simulation play;
    play.play(world, registry);
    play.advance(Step::seconds, { });
    play.pause(true);
    play.advance(Step::seconds, { });
    ASSERT_EQ(events.size(), 1u);
    play.step({ });
    EXPECT_EQ(events.back().pending.at(1), 1);
    play.stop();
    play.play(world, registry);
    play.advance(Step::seconds, { });
    EXPECT_EQ(events.back().ticks, 1u);
    EXPECT_EQ(events.back().pending, events.front().pending);
    EXPECT_EQ(original.network().stock(1), 100);
}

/// @brief Stage independent fields and legacy rain alongside dispatch.
/// @details Failed candidate updates cannot consume field rain or change a published snapshot.
TEST(OperationIsolation, Copies)
{
    WaterProcesses devices;
    devices.inlets[1] = { { 0, 0 }, 2, "clean", 1 };
    FloodField field({ { 5, { 0 } } }, { }, "raw");
    WaterOperation run(works(devices), { }, field);
    WaterOperation copy = run;
    OperationInput in;
    in.depths[5]                          = 10;
    auto opening                          = std::make_shared<RainField>();
    opening->origin                       = { 0, 0 };
    opening->cells[0].water               = 4;
    std::shared_ptr<const RainField> rain = opening;
    in.commands.releases[42]              = 1;
    EXPECT_THROW(run.step(in, rain), std::out_of_range);
    EXPECT_EQ(rain, opening);
    EXPECT_EQ(run.field().stock(5, "raw"), 0);
    in.commands.releases.clear();
    EXPECT_EQ(run.step(in, rain).tick.captured, 60);
    EXPECT_NE(rain, opening);
    EXPECT_EQ(copy.field().stock(5, "raw"), 0);
    EXPECT_EQ(copy.network().stock(2), 0);
    EXPECT_EQ(run.field().stock(5, "raw"), 10);
}

}
