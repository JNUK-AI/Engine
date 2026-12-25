#include <gtest/gtest.h>
#include <orion/Operation.h>

namespace orion::Tests {

namespace {
/// @brief Configure a typed three-store trial.
/// @details Stock and capacity are in microlitres. Devices and permissions are independent.
struct WorksTrial {
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "raw", 20, 20 }, { 2, { 1, 0, 0 }, "clean", 0, 10 },
                             { 3, { 2, 0, 0 }, "effluent", 0, 10 } },
        { } }; ///< Separate feed, intermediate and final stores.
    WaterProcesses devices; ///< Typed equipment bindings.
    OperationPlan plan; ///< Independent simulated permissions and duty.

    /// @brief Supply two serial conversions.
    /// @details The upstream stage has a five microlitre rating per tick.
    WorksTrial()
    {
        devices.stages[4] = { 1, 2, "raw", "clean", 0.0003 };
        devices.stages[5] = { 2, 3, "clean", "effluent", 1 };
        plan.works.emplace();
        plan.works->recipes[4] = { "raw", "clean", true };
        plan.works->recipes[5] = { "clean", "effluent", true };
        plan.stages            = { { 4, { true } }, { 5, { true } } };
    }

    /// @brief Compile an isolated session.
    /// @details Optional field and controls are copied. Each node has one head profile.
    /// @param field Persistent floodwater if present.
    /// @return Fresh operation.
    WaterOperation run(std::optional<FloodField> field = { }) const
    {
        std::map<Id, HeadProfile> heads;
        for (const UtilityNode& node : graph.nodes)
            heads[node.id] = { node.id == 1 ? 2. : 1. };
        std::map<Id, PipeProfile> pipes;
        for (const UtilityLink& link : graph.links)
            pipes[link.id] = { 1, 0.00012 };
        return WaterOperation(HydraulicNetwork(graph, heads, pipes, devices), plan, std::move(field));
    }

    /// @brief Add a shared fictional receiving boundary.
    /// @details Disabled recipes preserve the two opening stores for outlet studies.
    void outlets()
    {
        graph.nodes[1].initial         = 10;
        plan.works->recipes[4].enabled = false;
        plan.works->recipes[5].enabled = false;
        devices.outlets[6]             = { 2, "clean", 1 };
        devices.outlets[2]             = { 1, "raw", 1, true };
        plan.receivers                 = { { 6, 90 }, { 2, 90 } };
        plan.limits[90]                = 5;
    }
};
}

/// @brief Compile only fully bound stages.
/// @details A valid chain can be rebuilt after invalid edits.
TEST(WorksRecipes, Types)
{
    WorksTrial t;
    t.plan.works->recipes.erase(5);
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.plan.works->recipes[5] = { "clean", "wrong", true };
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.plan.works->recipes[5].product = "effluent";
    t.plan.works->recipes[6]         = t.plan.works->recipes[5];
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.plan.works->recipes.erase(6);
    t.plan.stages.erase(4);
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.plan.stages[4]       = { true };
    t.devices.stages[4].to = 1;
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.devices.stages[4].to    = 2;
    t.devices.stages[4].rated = 0;
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.devices.stages[4].rated = 1;
    EXPECT_NO_THROW(t.run());
}

/// @brief Test intersecting control masks.
/// @details Manual commands cannot override a recipe and survive maintenance.
TEST(WorksInterlocks, Restore)
{
    WorksTrial t;
    t.graph.nodes[1].initial         = 1;
    t.plan.works->recipes[5].enabled = false;
    t.devices.stages[4].power        = 10;
    t.plan.stages[4]                 = { true, false, true };
    WaterOperation run               = t.run();
    OperationInput in;
    in.commands.stages[5] = true;
    run.step(in);
    EXPECT_EQ(run.network().stock(2), 1);
    EXPECT_FALSE(run.last().works.stages.at(4).powered);
    in.commands.power[10] = true;
    in.commands.stages[4] = false;
    EXPECT_FALSE(run.step(in).works.stages.at(4).onDuty);
    in.commands.stages.clear();
    EXPECT_FALSE(run.step(in).works.stages.at(4).manualEnabled);
    in.commands.stages[4] = true;
    EXPECT_EQ(run.step(in).works.stages.at(4).processed, 5);
    EXPECT_EQ(run.network().stock(2), 6);
    EXPECT_EQ(run.network().stock(3), 0);
}

/// @brief Do not recycle space freed by a delivery.
/// @details Competing stages share opening feed and free space.
TEST(WorksHeadroom, Shared)
{
    WorksTrial t;
    t.graph.nodes[1].initial = 10;
    t.devices.stages[5]      = t.devices.stages[4];
    t.plan.works->recipes[5] = t.plan.works->recipes[4];
    t.graph.nodes[0].initial = 8;
    WaterOperation run       = t.run();
    OperationInput in;
    in.commands.demand[2] = 7;
    EXPECT_EQ(run.step(in).works.stages.at(4).processed, 0);
    run.step();
    EXPECT_EQ(run.last().works.stages.at(4).processed, 5);
    EXPECT_EQ(run.last().works.stages.at(5).processed, 2);
    EXPECT_EQ(run.network().stock(1), 1);
    t.graph.nodes[1].initial = 0;
    run                      = t.run();
    EXPECT_EQ(run.step().works.stages.at(5).processed, 3);
}

/// @brief Exercise maintenance and delayed availability.
/// @details A serial conversion cannot consume an upstream grant immediately.
TEST(WorksBuffers, Deferred)
{
    WorksTrial t;
    t.plan.stages[4]     = { false, true };
    t.devices.outlets[8] = { 2, "clean", 1 };
    t.plan.receivers[8]  = 9;
    t.plan.limits[9]     = 10;
    t.plan.works->authorised.insert(8);
    WaterOperation run = t.run();
    EXPECT_EQ(run.step().works.stages.at(4).closingFeed, 20);
    OperationInput in;
    in.commands.demand[2]   = 1;
    in.commands.releases[8] = 2;
    run.step(in);
    const StageSettlement& report = run.last().works.stages.at(4);
    EXPECT_EQ(report.openingFeed, 20);
    EXPECT_EQ(report.closingFeed, 15);
    EXPECT_EQ(report.openingProduct, 0);
    EXPECT_EQ(report.closingProduct, 5);
    EXPECT_EQ(run.network().last().delivery.at(2).accepted, 0);
    EXPECT_EQ(run.last().tick.released, 0);
    EXPECT_EQ(run.last().works.stages.at(5).processed, 0);
    EXPECT_EQ(run.step().works.stages.at(5).processed, 5);
    EXPECT_EQ(run.network().stock(3), 5);
}

/// @brief Split delivery by actual accepted volume.
/// @details Fractional disconnected water is independent of connected carry.
TEST(ServiceFractions, Shortage)
{
    WorksTrial t;
    t.outlets();
    t.plan.routes[1]              = { 3, "effluent", 8000 };
    t.plan.works->disconnected[1] = 8000;
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.plan.works->disconnected = { { 2, 10001 } };
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.plan.works->disconnected[2] = 8000;
    WaterOperation split = t.run(), whole = t.run();
    OperationInput in;
    in.commands.demand = { { 1, 1 }, { 2, 1 } };
    for (int i = 0; i < 4; ++i)
        split.step(in);
    EXPECT_EQ(split.last().works.services.at(1).fractionCarry, 2000);
    EXPECT_EQ(split.last().works.services.at(2).disconnected, 1);
    in.commands.demand = { { 1, 4 }, { 2, 4 } };
    whole.step(in);
    EXPECT_EQ(whole.last().tick.consumed, split.last().total.consumed);
    EXPECT_EQ(whole.last().tick.disconnected, split.last().total.disconnected);
    EXPECT_EQ(whole.last().tick.disconnected, 3);
    in.commands.demand                 = { { 2, 100 } };
    const ServiceSettlement& shortfall = whole.step(in).works.services.at(2);
    EXPECT_EQ(shortfall.delivered, 6);
    EXPECT_EQ(shortfall.disconnected, 5);
    EXPECT_EQ(shortfall.consumed, 1);
    EXPECT_EQ(shortfall.queued, 0);
}

/// @brief Offer each queue to a shared store once.
/// @details Empty demand still reports expiry. Failed ticks leave queues intact.
TEST(ServiceExpiry, Competing)
{
    WorksTrial t;
    t.outlets();
    t.plan.routes      = { { 1, { 3, "effluent", 10000 } }, { 2, { 3, "effluent", 10000 } } };
    WaterOperation run = t.run();
    OperationInput in;
    in.commands.demand = { { 1, 7 }, { 2, 6 } };
    EXPECT_EQ(run.step(in).works.services.at(2).queued, 6);
    in.commands.releases[77] = 1;
    EXPECT_THROW(run.step(in), std::out_of_range);
    EXPECT_EQ(run.last().pending.at(2), 6);
    const ServiceSettlement& due = run.step().works.services.at(2);
    EXPECT_EQ(due.offered, 6);
    EXPECT_EQ(due.accepted, 3);
    EXPECT_EQ(due.rejected, 3);
    EXPECT_EQ(run.network().stock(3), 10);
    EXPECT_EQ(run.step().works.services.at(2).offered, 0);
    EXPECT_EQ(run.last().total.rejected, 3);
}

/// @brief Deny ordinary and exceptional routes without explicit policy.
/// @details A valid receiving budget grants no permission by itself.
TEST(WorksAuthority, Denied)
{
    WorksTrial t;
    t.outlets();
    t.plan.receivers.erase(6);
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.plan.receivers[6] = 90;
    t.plan.limits.clear();
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.plan.limits[90] = 5;
    t.plan.works->authorised.insert(55);
    EXPECT_THROW(t.run(), std::invalid_argument);
    t.plan.works->authorised.clear();
    WaterOperation run = t.run();
    OperationInput in;
    in.commands.input[1]    = 8;
    in.commands.outlets     = { { 2, true }, { 6, true } };
    in.commands.releases[6] = 4;
    EXPECT_EQ(run.step(in).tick.released, 0);
    EXPECT_FALSE(run.last().works.releases.at(6).authorised);
    EXPECT_EQ(run.last().works.remainingLimits.at(90), 5);
}

/// @brief Separate process output from overflow at a shared boundary.
/// @details Ordinary releases precede lower-ID spill routes each tick.
TEST(WorksReceipts, Classes)
{
    WorksTrial t;
    t.outlets();
    t.plan.works->authorised = { 2, 6 };
    WaterOperation run       = t.run();
    OperationInput in;
    in.commands.input[1]    = 7;
    in.commands.releases[6] = 3;
    for (int i = 0; i < 2; ++i) {
        const WorksReport& report = run.step(in).works;
        EXPECT_EQ(report.releases.at(6).volume, 3);
        EXPECT_FALSE(report.releases.at(6).overflow);
        EXPECT_EQ(report.releases.at(2).volume, 2);
        EXPECT_TRUE(report.releases.at(2).overflow);
        EXPECT_EQ(report.releases.at(2).fluid, "raw");
        EXPECT_EQ(report.releases.at(2).receiver, 90);
        EXPECT_EQ(report.remainingLimits.at(90), 0);
        EXPECT_EQ(run.last().received.at(90).at("clean"), 3);
    }
}

/// @brief Independently sum persistent stores and queues.
/// @details One pipe, two stages and a field operate on the same clock.
TEST(WorksBalance, Inventory)
{
    WorksTrial t;
    t.graph.nodes.push_back({ 7, { 3, 0, 0 }, "raw", 0, 20 });
    t.graph.links.push_back({ 8, 1, 7, { } });
    t.devices.inlets[1]  = { { 0, 0 }, 7, "raw", 1, true, { }, 5 };
    t.devices.outlets[9] = { 3, "effluent", 1 };
    t.plan.receivers[9]  = 12;
    t.plan.limits[12]    = 1;
    t.plan.works->authorised.insert(9);
    t.plan.routes[2]              = { 7, "raw", 5000 };
    t.plan.period                 = 2;
    t.plan.works->disconnected[7] = 10000;
    WaterOperation run            = t.run(FloodField({ { 5, { 0, DrainTarget::Inlet } } }, { }, "raw"));
    OperationInput in;
    in.depths[5]            = 3;
    in.commands.demand[7]   = 1;
    in.commands.demand[2]   = 2;
    in.commands.releases[9] = 1;
    for (int i = 0; i < 4; ++i) {
        const OperationReport& report = run.step(in);
        Microlitres inventory         = run.field().volume() + report.pending.at(2);
        for (const UtilityNode& node : t.graph.nodes)
            inventory += run.network().stock(node.id);
        EXPECT_EQ(inventory, report.tick.closing);
        EXPECT_EQ(report.total.opening + report.total.rainfall,
            inventory + report.total.consumed + report.total.disconnected + report.total.released
                + report.total.rejected);
        EXPECT_EQ(report.period.rainfall, 3 * (1 + i % 2));
    }
    EXPECT_EQ(run.last().total.disconnected, 3);
    EXPECT_EQ(run.last().period.disconnected, 2);
    EXPECT_GT(run.last().total.released, 0);
    EXPECT_GT(run.network().stock(7), 0);
}

/// @brief Reject late aggregate overflow after hydraulic and weather changes.
/// @details A corrected retry matches a pristine copy, including delayed carry.
TEST(WorksRollback, Weather)
{
    WorksTrial t;
    t.outlets();
    t.plan.works->authorised.insert(6);
    t.plan.routes[2]    = { 3, "effluent", 8000 };
    t.devices.inlets[1] = { { 0, 0 }, 3, "effluent", 1 };
    t.graph.nodes.push_back({ 7, { 3, 0, 0 }, "raw", std::numeric_limits<Microlitres>::max() - 45 });
    WaterOperation run = t.run(FloodField({ { 5, { 0 } } }, { }, "raw"));
    OperationInput in;
    in.commands.demand[2] = 2;
    run.step(in);
    WaterOperation control                    = run;
    auto original                             = std::make_shared<RainField>();
    original->cells[0].water                  = 1;
    std::shared_ptr<const RainField> rain     = original;
    std::shared_ptr<const RainField> expected = original;
    in.commands.releases[6]                   = 1;
    in.depths[5]                              = 8;
    EXPECT_THROW(run.step(in, rain), std::overflow_error);
    EXPECT_EQ(rain, original);
    EXPECT_EQ(run.field().volume(), 0);
    EXPECT_EQ(run.last().ticks, 1);
    EXPECT_EQ(run.last().works.services.at(2).fractionCarry, 6000);
    EXPECT_EQ(run.last().pending.at(2), 1);
    EXPECT_EQ(run.last().works.releases.at(6).volume, 0);
    in.depths[5] = 1;
    run.step(in, rain);
    control.step(in, expected);
    EXPECT_NE(rain, original);
    EXPECT_EQ(rain->cells[0].water, expected->cells[0].water);
    EXPECT_EQ(run.last().total.closing, control.last().total.closing);
    EXPECT_EQ(run.last().pending, control.last().pending);
    EXPECT_EQ(run.last().works.services.at(2).fractionCarry, control.last().works.services.at(2).fractionCarry);
    EXPECT_EQ(run.last().works.releases.at(6).volume, 1);
}

/// @brief Preserve basis-point precision at the signed volume limit.
/// @details A disconnected return is counted separately and never enters the queue.
TEST(ServiceFractions, Maximum)
{
    constexpr Microlitres maximum = std::numeric_limits<Microlitres>::max();
    WorksTrial t;
    t.graph.nodes[0].initial      = maximum;
    t.graph.nodes[0].capacity     = maximum;
    t.plan.works->disconnected[1] = 9999;
    WaterOperation run            = t.run();
    OperationInput in;
    in.commands.demand[1]         = maximum;
    const OperationReport& report = run.step(in);
    EXPECT_EQ(report.tick.consumed, maximum / 10000 + 1);
    EXPECT_EQ(report.tick.disconnected, maximum - report.tick.consumed);
    EXPECT_TRUE(report.pending.empty());
    EXPECT_EQ(report.tick.closing, 0);
}

/// @brief Keep existing manual operations independent of opt-in commissioning.
/// @details The same devices require explicit permission when works policy is present.
TEST(WorksAuthority, Legacy)
{
    WorksTrial t;
    t.outlets();
    t.devices.stages.clear();
    t.plan.stages.clear();
    t.plan.works->recipes.clear();
    OperationInput in;
    in.commands.releases[6] = 4;
    WaterOperation strict   = t.run();
    EXPECT_EQ(strict.step(in).tick.released, 0);
    t.plan.works.reset();
    WaterOperation legacy = t.run();
    EXPECT_EQ(legacy.step(in).tick.released, 4);
    EXPECT_TRUE(legacy.last().works.releases.empty());
}

}
