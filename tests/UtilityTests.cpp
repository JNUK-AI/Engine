#include <gtest/gtest.h>
#include <limits>
#include <orion/Utility.h>

namespace orion::Tests {

namespace {
/// @brief Build two crossing pipes with independent node identities.
/// @details The first store starts with ten litres and one node shares a position with another.
/// @return Editable synthetic data in metres and microlitres.
UtilityGraph crossing()
{
    return { { { 1, { -2, 0, 0 }, "supply", 10000000 }, { 2, { 2, 0, 0 }, "supply" }, { 3, { 0, 0, -2 }, "supply" },
                 { 4, { 0, 0, 2 }, "supply" }, { 5, { 2, 0, 0 }, "supply" } },
        { { 1, 1, 2, { } }, { 2, 3, 4, { } } } };
}
}

/// @brief Require explicit directed connections.
/// @details Neither crossing spans nor coincident nodes join without a shared endpoint ID.
TEST(UtilityTopology, Junction)
{
    UtilityGraph graph = crossing();
    UtilityNetwork network(graph);
    EXPECT_TRUE(network.reachable(1, 2));
    EXPECT_FALSE(network.reachable(2, 1));
    EXPECT_FALSE(network.reachable(1, 4));
    EXPECT_FALSE(network.reachable(1, 5));
    EXPECT_TRUE(network.reachable(5, 5));
    EXPECT_THROW(network.reachable(1, 999), std::out_of_range);
    graph.nodes.push_back({ 6, { 0, 0, 0 }, "supply" });
    graph.links = { { 4, 6, 4, { } }, { 1, 1, 6, { } }, { 3, 3, 6, { } }, { 2, 6, 2, { } }, { 5, 2, 1, { } } };
    network.replace(graph);
    EXPECT_TRUE(network.reachable(1, 4));
    EXPECT_FALSE(network.reachable(1, 3));
    EXPECT_EQ(network.link(1).to, 6u);
}

/// @brief Keep the active graph and balances on failed replacement.
/// @details Corrected data may replace the graph after any rejection.
TEST(UtilityValidation, TransactionalLoad)
{
    UtilityNetwork network(crossing());
    network.apply({ { { 1, 15 } }, { } });
    for (int fault = 0; fault < 7; ++fault) {
        UtilityGraph bad = crossing();
        switch (fault) {
        case 0:
            bad.nodes.back().id = 1;
            break;
        case 1:
            bad.links.back().id = 1;
            break;
        case 2:
            bad.links.front().from = 999;
            break;
        case 3:
            bad.links.front().to = 999;
            break;
        case 4:
            bad.nodes.front().service = "drain";
            break;
        case 5:
            bad.nodes.back().service.clear();
            break;
        case 6:
            bad.nodes.back().initial = -1;
            break;
        default:
            FAIL() << "Unexpected fault index " << fault;
            break;
        }
        EXPECT_THROW(network.replace(bad), std::invalid_argument);
        EXPECT_EQ(network.stock(2), 15);
        EXPECT_TRUE(network.reachable(1, 2));
    }
    UtilityGraph fixed         = crossing();
    fixed.nodes.back().service = "drain";
    network.replace(fixed);
    EXPECT_EQ(network.stock(2), 0);
    EXPECT_EQ(network.node(5).service, "drain");
}

/// @brief Measure ordered spans in three dimensions.
/// @details Include a repeated interior vertex, zero length, nonfinite geometry and overflow.
TEST(PipeGeometry, Profile)
{
    UtilityGraph graph      = crossing();
    graph.nodes[1].position = { 1, 4, 0 };
    UtilityNetwork network(graph);
    EXPECT_DOUBLE_EQ(network.length(1), 5);
    EXPECT_DOUBLE_EQ(network.rise(1), 4);
    graph.links.front() = { 1, 2, 1, { { 1, 0, 0 }, { 1, 0, 0 } } };
    network.replace(graph);
    EXPECT_DOUBLE_EQ(network.length(1), 7);
    EXPECT_DOUBLE_EQ(network.rise(1), -4);
    EXPECT_EQ(network.link(1).bends.size(), 2u);
    graph.links.front().bends[0].x = std::numeric_limits<double>::quiet_NaN();
    EXPECT_THROW(network.replace(graph), std::invalid_argument);
    graph                         = crossing();
    graph.nodes.back().position.z = std::numeric_limits<double>::infinity();
    EXPECT_THROW(network.replace(graph), std::invalid_argument);
    graph                    = crossing();
    graph.links.front().from = 5;
    EXPECT_THROW(network.replace(graph), std::invalid_argument);
    graph                     = crossing();
    graph.nodes[0].position.x = -std::numeric_limits<double>::max();
    graph.nodes[1].position.x = std::numeric_limits<double>::max();
    EXPECT_THROW(network.replace(graph), std::invalid_argument);
    EXPECT_DOUBLE_EQ(network.length(1), 7);
}

/// @brief Commit all four external categories and pipe transfers together.
/// @details Competing debits cannot borrow from same-step credits or leave partial results.
TEST(FluidBalance, OpeningBudget)
{
    UtilityGraph graph = crossing();
    graph.links.push_back({ 3, 1, 4, { } });
    UtilityNetwork network(graph);
    network.apply({ { { 3, 2000000 }, { 1, 3000000 } }, { { 1, { 10, 4, 3, 2 } } } });
    EXPECT_EQ(network.stock(1), 5000001);
    EXPECT_EQ(network.stock(2), 3000000);
    EXPECT_EQ(network.stock(4), 2000000);
    UtilityBatch bad { { { 1, 3000000 }, { 3, 2000002 } }, { { 1, { 500, 0, 0, 0 } } } };
    EXPECT_THROW(network.apply(bad), std::invalid_argument);
    EXPECT_EQ(network.stock(1), 5000001);
    EXPECT_EQ(network.stock(2), 3000000);
    EXPECT_EQ(network.stock(4), 2000000);
    network.apply({ { { 1, 5000001 } }, { } });
    EXPECT_EQ(network.stock(1), 0);
    EXPECT_EQ(network.stock(2), 8000001);
}

/// @brief Reject invalid requests and arithmetic overflow without wrapping.
/// @details A failed transaction leaves all stores available for a valid retry.
TEST(FluidBalance, InvalidRequests)
{
    UtilityNetwork network(crossing());
    UtilityBatch batch;
    batch.transfers[1] = -1;
    EXPECT_THROW(network.apply(batch), std::invalid_argument);
    batch.transfers = { { 999, 1 } };
    EXPECT_THROW(network.apply(batch), std::out_of_range);
    batch.transfers.clear();
    batch.external[999].input = 1;
    EXPECT_THROW(network.apply(batch), std::out_of_range);
    batch.external.clear();
    batch.external[2].leak = -1;
    EXPECT_THROW(network.apply(batch), std::invalid_argument);
    batch.external[2]  = { std::numeric_limits<Microlitres>::max(), 0, 0, 0 };
    batch.transfers[1] = 1;
    EXPECT_THROW(network.apply(batch), std::overflow_error);
    EXPECT_EQ(network.stock(1), 10000000);
    EXPECT_EQ(network.stock(2), 0);
    batch.external.clear();
    network.apply(batch);
    EXPECT_EQ(network.stock(2), 1);
}

/// @brief Exercise the shared fixed-step path with two independent Play copies.
/// @details A stateful planner counts steps. Pause, manual stepping and restart preserve authored stock.
TEST(UtilityLifecycle, IndependentSessions)
{
    Registry registry;
    UtilityGraph graph = crossing();
    std::vector<Microlitres> openings;
    registry.addSystem(
        "utilities", utilitySystem(graph, [&openings, amount = 0](const UtilityNetwork& network, const Step&) mutable {
            openings.push_back(network.stock(2));
            return UtilityBatch { { { 1, ++amount } }, { } };
        }));
    Simulation editor;
    Simulation player;
    World authored;
    editor.play(authored, registry);
    player.play(authored, registry);
    editor.advance(Step::seconds, { });
    editor.pause(true);
    editor.advance(3 * Step::seconds, { });
    EXPECT_EQ(openings.size(), 1u);
    editor.step({ });
    editor.pause(false);
    editor.advance(Step::seconds, { });
    player.advance(3 * Step::seconds, { });
    EXPECT_EQ(openings, (std::vector<Microlitres> { 0, 1, 3, 0, 1, 3 }));
    editor.stop();
    editor.play(authored, registry);
    editor.advance(Step::seconds, { });
    EXPECT_EQ(openings.back(), 0);
    EXPECT_EQ(graph.nodes[1].initial, 0);
    EXPECT_THROW(utilitySystem(graph, { }), std::invalid_argument);
}

/// @brief Reserve withdrawals against opening stock even when a preceding ID supplies the port.
/// @details Reverse link numbering and retry after funding the intermediate port on a separate step.
TEST(FluidBalance, NoSameStepRelay)
{
    for (Id first : { 1u, 2u }) {
        UtilityGraph graph = crossing();
        Id second          = 3 - first;
        graph.links        = { { first, 1, 2, { } }, { second, 2, 3, { } } };
        UtilityNetwork network(graph);
        UtilityBatch relay { { { first, 100 }, { second, 100 } }, { } };
        EXPECT_THROW(network.apply(relay), std::invalid_argument);
        EXPECT_EQ(network.stock(1), 10000000);
        EXPECT_EQ(network.stock(2), 0);
        EXPECT_EQ(network.stock(3), 0);
        network.apply({ { { first, 100 } }, { } });
        network.apply(relay);
        EXPECT_EQ(network.stock(1), 9999800);
        EXPECT_EQ(network.stock(2), 100);
        EXPECT_EQ(network.stock(3), 100);
    }
}

}
