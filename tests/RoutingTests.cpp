#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <orion/Routing.h>

namespace orion::Tests {
namespace {
constexpr Microlitres maximum
    = std::numeric_limits<Microlitres>::max(); ///< Largest supported cycle budget in microlitres.

/// @brief Provide an independent two-level corridor fixture.
/// @details East-west ground and north-south deck routes cross without sharing a key.
/// @return Owned junction declarations in metres.
std::vector<CorridorJunction> points()
{
    return { { "a", { 0, 0, 0 } }, { "b", { 2, 0, 0 } }, { "c", { 4, 0, 0 } }, { "d", { 2, 2, 2 } },
        { "e", { 2, 4, -2 }, 1 }, { "f", { 2, 4, 2 }, 1 }, { "g", { 2, 0, 0 }, 0, true }, { "h", { 2, 0, -2 } } };
}
}

/// @brief Check unique consumers.
/// @details Repeat and permute aliases. Reject conflicting canonical ownership and retry with corrected data.
TEST(UniqueConsumers, AliasOwnership)
{
    std::vector<ConsumerLoad> loads { { "home", "door", "a", 5 }, { "home", "flat", "a", 5 },
        { "home", "door", "a", 5 } };
    EXPECT_EQ(demandInventory(loads).total, 5);
    loads.push_back({ "door", "other", "a", 5 });
    EXPECT_THROW(demandInventory(loads), std::invalid_argument);
    std::ranges::reverse(loads);
    EXPECT_THROW(demandInventory(loads), std::invalid_argument);
    loads.front() = { "home", "other", "b", 5 };
    EXPECT_THROW(demandInventory(loads), std::invalid_argument);
    loads.front().access = "a";
    loads.front().volume = 6;
    EXPECT_THROW(demandInventory(loads), std::invalid_argument);
    loads.front().volume = 5;
    EXPECT_EQ(demandInventory(loads).owners.at("other"), "home");
}

/// @brief Check demand inventory.
/// @details Compare connected zero and disconnected demand. Reject negative and overflowing totals and retry at the
/// limit.
TEST(DemandInventory, Totals)
{
    std::vector<ConsumerLoad> loads { { "one", "1", "a", 0 }, { "two", "2", "", maximum } };
    DemandInventory inventory = demandInventory(loads);
    EXPECT_EQ(inventory.disconnected, maximum);
    EXPECT_EQ(inventory.consumers.size(), 2u);
    EXPECT_EQ(inventory.consumers.at("one").access, "a");
    loads.front().volume = -1;
    EXPECT_THROW(demandInventory(loads), std::invalid_argument);
    loads.front().volume = 1;
    EXPECT_THROW(demandInventory(loads), std::overflow_error);
    loads.back().volume--;
    EXPECT_EQ(demandInventory(loads).total, maximum);
}

/// @brief Check periodic loads.
/// @details Compare two cycles including zero weights and maximum volume. Reject negative weights, zero sum and
/// oversized sums and recover.
TEST(PeriodicLoads, ExactShares)
{
    EXPECT_THROW(LoadCycle(3, { 0, 0 }), std::invalid_argument);
    EXPECT_THROW(LoadCycle(-1, { 1 }), std::invalid_argument);
    EXPECT_THROW(LoadCycle(1, { -1, 2 }), std::invalid_argument);
    EXPECT_THROW(LoadCycle(1, { 4294967295, 1 }), std::invalid_argument);
    LoadCycle cycle(5, { 1, 0, 1, 1 });
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ(cycle.step(), 1);
        EXPECT_EQ(cycle.step(), 0);
        EXPECT_EQ(cycle.step(), 2);
        EXPECT_EQ(cycle.step(), 2);
        EXPECT_EQ(cycle.carry(), 0u);
    }
    LoadCycle large(maximum, { 2147483647, 2147483648 });
    Microlitres first = large.step();
    EXPECT_EQ(large.step(), maximum - first);
    EXPECT_EQ(large.carry(), 0u);
}

/// @brief Check load playback.
/// @details Pause inside a cycle and at wrap. Reset one copy and compare the other against uninterrupted playback.
TEST(LoadPlayback, PauseAndRestart)
{
    LoadCycle cycle(1, { 1, 1 });
    EXPECT_EQ(cycle.step(), 0);
    LoadCycle copy = cycle;
    EXPECT_EQ(cycle.step(true), 0);
    EXPECT_EQ(cycle.slot(), 1u);
    EXPECT_EQ(cycle.carry(), 1u);
    cycle.reset();
    EXPECT_EQ(cycle.step(), 0);
    EXPECT_EQ(copy.step(), 1);
    EXPECT_EQ(copy.step(true), 0);
    EXPECT_EQ(copy.slot(), 0u);
    EXPECT_EQ(copy.step(), 0);
    EXPECT_EQ(cycle.step(), 1);
}

/// @brief Check corridor topology.
/// @details Cross different levels, join a validated same-level branch and keep an independent parallel segment. Reject
/// dangling endpoints and retry.
TEST(CorridorTopology, LevelsAndJunctions)
{
    std::vector<CorridorSegment> links { { "ground", "a", "b" }, { "deck", "e", "f", 1 }, { "invalid", "a", "e" },
        { "branch", "g", "h" }, { "parallel", "a", "b" } };
    links.push_back({ "bad", "a", "absent" });
    EXPECT_THROW(CorridorNetwork(points(), links), std::invalid_argument);
    links.pop_back();
    CorridorNetwork separate(points(), links);
    EXPECT_FALSE(separate.route("a", "f"));
    EXPECT_FALSE(separate.route("a", "h"));
    EXPECT_TRUE(separate.route("e", "f"));
    links.push_back({ "takeoff", "a", "g" });
    CorridorNetwork joined(points(), links);
    EXPECT_TRUE(joined.route("a", "h"));
    EXPECT_TRUE(joined.generated().contains("g"));
    EXPECT_FALSE(joined.generated().contains("b"));
    EXPECT_FALSE(joined.route("a", "f"));
}

/// @brief Check corridor exclusions.
/// @details Block each of three shortcuts independently, isolate a destination, reject malformed segments and restore
/// access.
TEST(CorridorExclusions, BlockAndRestore)
{
    std::vector<CorridorSegment> links { { "one", "a", "c", 0, 0, true }, { "two", "a", "c", 0, 0, false, true },
        { "three", "a", "c", 0, 0, false, false, true } };
    EXPECT_FALSE(CorridorNetwork(points(), links).route("a", "c"));
    links.front().penalty = -1;
    EXPECT_THROW(CorridorNetwork(points(), links), std::invalid_argument);
    links.front().penalty               = 0;
    std::vector<CorridorJunction> nodes = points();
    nodes[0].position.x                 = std::numeric_limits<double>::infinity();
    EXPECT_THROW(CorridorNetwork(nodes, links), std::invalid_argument);
    links.front().barrier = false;
    EXPECT_TRUE(CorridorNetwork(points(), links).route("c", "a"));
    links.push_back({ "zero", "b", "g" });
    EXPECT_THROW(CorridorNetwork(points(), links), std::invalid_argument);
}

/// @brief Check constrained paths.
/// @details Compare hand-enumerated detours, a cheaper blocked shortcut, a steep route, the exact grade limit and an
/// isolated endpoint.
TEST(ConstrainedPaths, GradeAndCost)
{
    CorridorNetwork network(points(),
        { { "direct", "a", "c", 0, 0, true }, { "up", "a", "d" }, { "down", "d", "c" }, { "flat", "a", "b", 0, 3 },
            { "end", "b", "c" } });
    std::optional<CorridorPath> cheap = network.route("a", "c", { 0, 1 });
    ASSERT_TRUE(cheap);
    EXPECT_NEAR(cheap->cost, 2 * std::sqrt(8.), 1e-10);
    EXPECT_EQ(cheap->junctions, (std::vector<std::string> { "a", "d", "c" }));
    EXPECT_EQ(network.route("a", "c", { 1, 1 }).value().cost, 7);
    EXPECT_EQ(network.route("a", "c", { 0, 0.5 }).value().cost, 7);
    EXPECT_TRUE(network.route("b", "d", { 0, 1 }));
    EXPECT_FALSE(network.route("a", "h"));
    EXPECT_THROW(network.route("a", "h", { -1, 1 }), std::invalid_argument);
    EXPECT_THROW(network.route("a", "missing"), std::invalid_argument);
    EXPECT_TRUE(network.route("a", "b"));
}

/// @brief Check route ordering.
/// @details Reverse parallel and diamond inputs where the last edge alone would favour the other path. Check the empty
/// path.
TEST(RouteOrdering, EntirePath)
{
    std::vector<CorridorSegment> links { { "aa", "a", "b" }, { "zz", "b", "c" }, { "ab", "a", "h" }, { "ba", "a", "b" },
        { "aa2", "h", "c" } };
    std::vector<CorridorJunction> nodes = points();
    nodes.back().position               = { 2, 0, 0 };
    for (int i = 0; i < 2; ++i) {
        CorridorNetwork graph(nodes, links);
        EXPECT_EQ(graph.route("a", "c").value().segments, (std::vector<std::string> { "aa", "zz" }));
        EXPECT_TRUE(graph.route("b", "b").value().segments.empty());
        std::ranges::reverse(links);
    }
}

/// @brief Check catchment partition.
/// @details Compare equal-cost destinations, an ineligible sink, a full sink and a farther fallback. Reject invalid
/// capacity and retry.
TEST(CatchmentPartition, CapacityAndOrder)
{
    CorridorNetwork graph(points(), { { "first", "a", "b" }, { "next", "b", "c" } });
    std::vector<ConsumerLoad> loads { { "z", "z", "a", 4 }, { "a", "a", "a", 4 }, { "b", "b", "a", 4 } };
    std::vector<Destination> sinks { { "y", "b", 4 }, { "x", "b", 4 }, { "far", "c", 4 },
        { "excluded", "a", 100, std::set<std::string> { } } };
    sinks[0].capacity = -1;
    EXPECT_THROW(graph.partition(loads, sinks), std::invalid_argument);
    sinks[0].capacity      = 4;
    CatchmentReport report = graph.partition(loads, sinks);
    EXPECT_EQ(report.decisions.at("a").destination, "x");
    EXPECT_EQ(report.decisions.at("b").destination, "y");
    EXPECT_EQ(report.decisions.at("z").destination, "far");
    EXPECT_EQ(report.decisions.at("z").basis, EvidenceClass::Inferred);
    EXPECT_EQ(report.assigned.at("excluded"), 0);
}

/// @brief Check catchment balance.
/// @details Combine blocked, disconnected, ineligible and saturated sites with a served site and reconcile every
/// volume.
TEST(CatchmentBalance, Reasons)
{
    CorridorNetwork graph(points(), { { "first", "a", "b" }, { "blocked", "c", "b", 0, 0, true } });
    std::vector<ConsumerLoad> loads { { "a", "one", "a", 3 }, { "a", "two", "a", 3 }, { "b", "b", "", 4 },
        { "c", "c", "c", 2 }, { "d", "d", "a", 1 }, { "e", "e", "b", 0 } };
    CatchmentReport report
        = graph.partition(loads, { { "sink", "b", 3, std::set<std::string> { "a", "b", "c", "d" } } });
    EXPECT_EQ(report.decisions.size(), 5u);
    EXPECT_EQ(report.decisions.at("b").reason, Unmatched::Disconnected);
    EXPECT_EQ(report.decisions.at("c").reason, Unmatched::Unreachable);
    EXPECT_EQ(report.decisions.at("d").reason, Unmatched::Capacity);
    EXPECT_EQ(report.decisions.at("e").reason, Unmatched::Ineligible);
    EXPECT_FALSE(report.decisions.at("e").basis);
    EXPECT_EQ(report.assigned.at("sink"), 3);
    EXPECT_EQ(report.unmatched, 7);
    EXPECT_EQ(report.total, 10);
}

/// @brief Compare load playback with an independent cumulative budget.
/// @details Small integer budgets cover every remainder at several weight sums.
TEST(PeriodicLoads, PrefixBudgets)
{
    for (Microlitres budget = 0; budget < 64; ++budget) {
        for (std::int64_t middle = 0; middle < 10; ++middle) {
            LoadCycle cycle(budget, { 2, middle, 3 });
            Microlitres emitted = cycle.step();
            EXPECT_EQ(emitted, budget * 2 / (5 + middle));
            emitted += cycle.step();
            EXPECT_EQ(emitted, budget * (2 + middle) / (5 + middle));
            emitted += cycle.step();
            EXPECT_EQ(emitted, budget);
            EXPECT_EQ(cycle.slot(), 0u);
            EXPECT_EQ(cycle.carry(), 0u);
        }
    }
}

/// @brief Compare every subset of a small diamond against direct enumeration.
/// @details The lexicographically smaller route visits a later junction and can replace an equal tentative path.
TEST(RouteOrdering, EnumeratedDiamond)
{
    std::vector<CorridorJunction> nodes = points();
    nodes.back().position               = { 2, 0, 0 };
    for (unsigned mask = 0; mask < 32; ++mask) {
        std::vector<CorridorSegment> links { { "z", "a", "b" }, { "a", "b", "c" }, { "b", "a", "h" }, { "y", "h", "c" },
            { "m", "a", "c" } };
        for (size_t i = 0; i < links.size(); ++i)
            links[i].barrier = static_cast<bool>(mask & (1u << i));
        CorridorNetwork network(nodes, links);
        std::optional<CorridorPath> path = network.route("a", "c");
        if (!static_cast<bool>((mask & 12)))
            EXPECT_EQ(path.value().segments, (std::vector<std::string> { "b", "y" }));
        else if (!static_cast<bool>((mask & 16)))
            EXPECT_EQ(path.value().segments, (std::vector<std::string> { "m" }));
        else if (!static_cast<bool>((mask & 3)))
            EXPECT_EQ(path.value().segments, (std::vector<std::string> { "z", "a" }));
        else
            EXPECT_FALSE(path);
    }
}

/// @brief Exercise inclusive grade and cost bounds.
/// @details Saturation or rounding away a positive edge must never create a free route.
TEST(ConstrainedPaths, NumericLimits)
{
    CorridorNetwork network(points(), { { "rise", "b", "d" } });
    EXPECT_EQ(network.route("b", "d", { 2, 1 }).value().cost, 6);
    EXPECT_FALSE(network.route("b", "d", { 2, std::nextafter(1., 0.) }));
    EXPECT_THROW(network.route("b", "d", { std::numeric_limits<double>::max(), 1 }), std::overflow_error);
    EXPECT_THROW(network.route("b", "d", { 0, std::numeric_limits<double>::quiet_NaN() }), std::invalid_argument);
    EXPECT_TRUE(network.route("d", "b", { 0, 1 }));
}

/// @brief Break ties across different junctions by destination key.
/// @details Earlier queue order cannot suppress an equally cheap destination. Zero loads can use full sinks.
TEST(CatchmentPartition, DestinationTie)
{
    CorridorNetwork graph(points(), { { "west", "b", "a" }, { "east", "b", "c" } });
    std::vector<ConsumerLoad> loads { { "p", "p", "b", 0 } };
    std::vector<Destination> sinks { { "z", "a", 0 }, { "a", "c", 0 } };
    for (int i = 0; i < 2; ++i) {
        CatchmentReport report = graph.partition(loads, sinks);
        EXPECT_EQ(report.decisions.at("p").destination, "a");
        EXPECT_EQ(report.decisions.at("p").path.value().segments, (std::vector<std::string> { "east" }));
        std::ranges::reverse(sinks);
    }
}

/// @brief Reuse a daily curve with independent site budgets.
/// @details A fresh cycle starts at zero phase and outlives the template.
TEST(LoadPlayback, SharedCurve)
{
    LoadCycle original(1, { 1, 2 });
    EXPECT_EQ(original.step(), 0);
    EXPECT_THROW(original.forBudget(-1), std::invalid_argument);
    LoadCycle other = original.forBudget(6);
    EXPECT_EQ(other.slot(), 0u);
    EXPECT_EQ(other.carry(), 0u);
    EXPECT_EQ(original.step(), 1);
    original = LoadCycle(0, { 1 });
    EXPECT_EQ(other.step(), 2);
    EXPECT_EQ(other.step(), 4);
}

}
