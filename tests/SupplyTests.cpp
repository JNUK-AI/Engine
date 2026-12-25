#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <orion/Supply.h>

namespace orion::Tests {
namespace {
/// @brief Construct a two-source district.
/// @details Sources 1 and 2 share a junction, 4 and 5 are consumers and 6 is isolated.
/// @return A session with a closed backup valve and a half-full storage source.
HydraulicNetwork district()
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "water", 1000000000, 2000000000 }, { 2, { 0, 0, 2 }, "water" },
                             { 3, { 1, 0, 0 }, "water" }, { 4, { 2, 0, 0 }, "water" }, { 5, { 2, 0, 1 }, "water" },
                             { 6, { 3, 0, 1 }, "water" } },
        { { 10, 1, 3, { } }, { 11, 2, 3, { } }, { 12, 3, 4, { } }, { 13, 3, 5, { } } } };
    return HydraulicNetwork(graph,
        { { 1, { 29, 0, 1, true } }, { 2, { 30, 0, { }, true } }, { 3, { 30 } }, { 4, { 30, 0, { }, { }, true } },
            { 5, { 30, 0, { }, { }, true } }, { 6, { 30, 0, { }, { }, true } } },
        { { 10, { 1, 1 } }, { 11, { 1, 1, 0 } }, { 12, { 1, 1 } }, { 13, { 1, 1 } } });
}

/// @brief Obtain one downstream branch reading.
/// @details The storage source supplies thirty metres with no design loss.
/// @param elevation Ground elevation in metres.
/// @return Residual with limits ten to twenty metres.
DistrictReading branch(double elevation)
{
    return district().districts({ { 4, { elevation, 10, 20, { { 1, 0 } } } } }).at(4);
}
}

/// @brief Reject mixed identities and invalid typed input.
/// @details A failed batch leaves previously committed storage and reports intact.
TEST(SupplyBoundaries, TypedOffers)
{
    HydraulicNetwork network(
        { { { 1, { 0, 0, 0 }, "water", 0, 100, "potable" }, { 2, { 1, 0, 0 }, "water", 0, 100, "raw" } }, { } },
        { { 1, { 0 } }, { 2, { 0 } } }, { });
    HydraulicCommands commands;
    commands.boundaries[1] = { SupplyKind::Import, "potable", 10, 5, true };
    commands.boundaries[2] = { SupplyKind::Abstraction, "raw", 7, 10, false };
    network.step(commands);
    EXPECT_EQ(network.stock(1), 5);
    EXPECT_EQ(network.stock(2), 0);
    EXPECT_EQ(network.last().origins.at(2), SupplyKind::Abstraction);
    EXPECT_EQ(network.last().input.at(2).rejected(), 7);
    commands.boundaries.at(2).authorised = true;
    commands.boundaries.at(2).fluid      = "potable";
    EXPECT_THROW(network.step(commands), std::invalid_argument);
    commands.boundaries.at(2).fluid   = "raw";
    commands.boundaries.at(2).offered = -1;
    EXPECT_THROW(network.step(commands), std::invalid_argument);
    commands.boundaries.at(2).offered = 7;
    commands.input[1]                 = 1;
    commands.inputClasses[1]          = "potable";
    EXPECT_THROW(network.step(commands), std::invalid_argument);
    EXPECT_EQ(network.snapshot()->step, 1u);
    EXPECT_EQ(network.stock(1), 5);
    commands.input.clear();
    commands.inputClasses.clear();
    network.step(commands);
    EXPECT_EQ(network.stock(2), 7);
    EXPECT_EQ(network.stock(1), 10);
}

/// @brief Bound admission by opening space even with an overflow device.
/// @details Unavailable and rejected supply never enters an outlet or later step.
TEST(SupplyAdmission, OpeningSpace)
{
    WaterProcesses devices;
    devices.outlets[3] = { 1, "water", 1, true };
    HydraulicNetwork network({ { { 1, { 0, 0, 0 }, "water", 9, 10 } }, { } }, { { 1, { 0 } } }, { }, devices);
    HydraulicCommands commands;
    commands.boundaries[1] = { SupplyKind::Import, "water", 9, 4, true };
    commands.demand[1]     = 6;
    network.step(commands);
    EXPECT_EQ(network.stock(1), 4);
    EXPECT_EQ(network.last().input.at(1).rejected(), 8);
    EXPECT_EQ(network.last().discharge.at(3).volume, 0);
    commands.demand.clear();
    commands.boundaries.at(1).available = false;
    EXPECT_EQ(network.step(commands).input.at(1).accepted, 0);
    commands.boundaries.at(1).available = true;
    EXPECT_EQ(network.step(commands).input.at(1).accepted, 4);
    EXPECT_EQ(network.stock(1), 8);
    network.step();
    EXPECT_EQ(network.stock(1), 8);
    commands.boundaries.clear();
    commands.input[1] = 9;
    EXPECT_EQ(network.step(commands).input.at(1).diverted, 7);
}

/// @brief Select sources by reachable routes and opening tank level.
/// @details Closing or disabling a source never grants another source its routes.
TEST(PressureDistricts, Connectivity)
{
    HydraulicNetwork network = district();
    std::map<Id, PressureSite> sites { { 4, { 10, 10, 20, { { 1, 6 }, { 2, 1 } } } },
        { 5, { { }, 10, 20, { { 1, 0 } } } }, { 6, { 0, 10, 20, { { 1, 0 } } } } };
    std::map<Id, DistrictReading> readings = network.districts(sites);
    EXPECT_EQ(readings.at(4).residual, 14);
    EXPECT_EQ(readings.at(5).band, PressureBand::UnknownElevation);
    EXPECT_EQ(readings.at(6).band, PressureBand::Isolated);
    HydraulicCommands command;
    command.sources[1] = false;
    network.step(command);
    EXPECT_EQ(network.districts(sites).at(4).band, PressureBand::Isolated);
    command.openings[11] = 1;
    network.step(command);
    EXPECT_EQ(network.districts(sites).at(4).source, 2u);
    EXPECT_EQ(network.snapshot()->step, 2u);
    sites.at(4).losses[1] = -1;
    EXPECT_THROW(network.districts(sites), std::invalid_argument);
    sites.at(4).losses[1] = 0;
    EXPECT_EQ(network.districts(sites).at(4).residual, 19);
}

/// @brief Classify both inclusive limits and rank equal alternatives.
/// @details Prefer pressure compliance over lower loss.
TEST(PressureBands, Inclusive)
{
    EXPECT_EQ(branch(20).band, PressureBand::Within);
    EXPECT_EQ(branch(10).band, PressureBand::Within);
    EXPECT_EQ(branch(21).band, PressureBand::Low);
    EXPECT_EQ(branch(9).band, PressureBand::High);
    HydraulicNetwork network = district();
    HydraulicCommands commands;
    commands.openings[11] = 1;
    network.step(commands);
    std::map<Id, PressureSite> sites { { 4, { 5, 10, 20, { { 1, 0 }, { 2, 5 } } } } };
    EXPECT_EQ(network.districts(sites).at(4).source, 2u);
    sites.at(4).losses[1] = 5;
    EXPECT_EQ(network.districts(sites).at(4).source, 1u);
    sites.at(4).minimum = 21;
    EXPECT_THROW(network.districts(sites), std::invalid_argument);
    sites.at(4).minimum = 20;
    EXPECT_EQ(network.districts(sites).at(4).band, PressureBand::Within);
}

/// @brief Size the finite interval against actual drawdown.
/// @details Capacity spills early refill and protects a fixed reserve.
TEST(StorageSizing, Peak)
{
    EXPECT_EQ(sizeStorage({ 0, 5, 3 }, { 100, 0, 1 }, 2).interval, 9);
    EXPECT_THROW(sizeStorage({ }, { }, 0), std::invalid_argument);
    EXPECT_THROW(sizeStorage({ 1 }, { 2, 3 }, 0), std::invalid_argument);
    EXPECT_THROW(sizeStorage({ -1 }, { 2 }, 0), std::invalid_argument);
    EXPECT_THROW(sizeStorage({ 1 }, { 0 }, std::numeric_limits<Microlitres>::max()), std::overflow_error);
    EXPECT_EQ(sizeStorage({ 7 }, { 7 }, 3).interval, 3);
}

/// @brief Include peak demand spanning midnight.
/// @details A sustained shortfall has no finite repeated capacity.
TEST(StorageCycles, Wrap)
{
    StorageDesign size = sizeStorage({ 4, 0, 3 }, { 0, 7, 0 }, 2);
    EXPECT_EQ(size.interval, 6);
    EXPECT_EQ(size.repeated, 9);
    EXPECT_EQ(sizeStorage({ 3, 4, 0 }, { 0, 0, 7 }, 2).repeated, 9);
    EXPECT_FALSE(sizeStorage({ 4, 0, 3 }, { 0, 6, 0 }, 2).repeated);
    EXPECT_EQ(sizeStorage({ 0, 0 }, { 0, 0 }, 2).repeated, 2);
}

/// @brief Check SI dimensions, ratings and deterministic selection.
/// @details Limits are inclusive and prohibited entries never win.
TEST(CatalogueSizing, LinearLoss)
{
    std::vector<PipeOption> options { { 2, 0.1, 50 }, { 1, 0.5, 10 }, { 0.1, 0.1, 100, false } };
    BoreLimits limits { 10, 0.04 / std::numbers::pi, 5 };
    BoreDesign chosen = sizeBore(limits, options);
    EXPECT_EQ(chosen.option.value().diameter, 1);
    EXPECT_EQ(chosen.basis, EvidenceClass::Derived);
    EXPECT_EQ(chosen.loss, 5);
    EXPECT_DOUBLE_EQ(chosen.velocity.value(), limits.maximumVelocity);
    std::ranges::reverse(options);
    EXPECT_EQ(sizeBore(limits, options).option.value().diameter, 1);
    limits.flow = 11;
    EXPECT_EQ(sizeBore(limits, options).option.value().diameter, 2);
    options.front().resistance = -1;
    EXPECT_THROW(sizeBore(limits, options), std::invalid_argument);
    options.front().resistance = 1;
    options.push_back(options.back());
    EXPECT_THROW(sizeBore(limits, options), std::invalid_argument);
}

/// @brief Preserve observed dimensions regardless of performance.
/// @details A failing measurement and an exhausted catalogue have distinct results.
TEST(ObservedBores, Fixed)
{
    BoreLimits limits { 1, 1, 1 };
    BoreDesign measured = sizeBore(limits, { { 1, 1, 10 } }, PipeOption { 0.01, 2, 1 });
    EXPECT_FALSE(measured.adequate);
    EXPECT_EQ(measured.option.value().diameter, 0.01);
    EXPECT_EQ(measured.basis, EvidenceClass::Surveyed);
    EXPECT_EQ(measured.loss, 2);
    EXPECT_FALSE(sizeBore(limits, { { 0.01, 2, 1 } }).option);
    EXPECT_TRUE(sizeBore(limits, { }, PipeOption { 1, 1, 10 }).adequate);
}

/// @brief Intersect downstream pressure and equipment intervals.
/// @details Only a feasible positive deficit warrants a booster.
TEST(BoostSelection, Range)
{
    UtilityLink link { 10, 1, 2, { }, true };
    EXPECT_FALSE(selectBoost(link, { branch(12) }, 2, 5).link);
    EXPECT_EQ(selectBoost(link, { branch(25) }, 2, 5).gain, 5);
    EXPECT_FALSE(selectBoost(link, { branch(25) }, 0, 4).feasible);
    EXPECT_FALSE(selectBoost(link, { branch(25), branch(12) }, 0, 5).feasible);
    EXPECT_FALSE(selectBoost(link, { branch(21) }, 12, 15).feasible);
    EXPECT_FALSE(selectBoost(link, { branch(9) }, 0, 5).feasible);
    EXPECT_FALSE(selectBoost(link, { DistrictReading { } }, 0, 5).feasible);
    EXPECT_THROW(selectBoost(link, { branch(25) }, 6, 4), std::invalid_argument);
    EXPECT_EQ(selectBoost(link, { branch(21) }, 2, 5).gain, 2);
}

/// @brief Install a selected pump on a copy of a reversible link.
/// @details A disabled booster cannot act as a passive reverse connection.
TEST(DirectedBoost, Pump)
{
    UtilityLink link { 10, 1, 2, { }, true };
    BoostDesign design = selectBoost(link, { branch(25) }, 0, 5);
    ASSERT_TRUE(design.link);
    EXPECT_TRUE(link.reversible);
    EXPECT_FALSE(design.link->reversible);
    EXPECT_EQ(design.basis, EvidenceClass::Inferred);
    HydraulicNetwork network(
        { { { 1, { 0, 0, 0 }, "water", 100, 100 }, { 2, { 2, 0, 0 }, "water", 100, 200 } }, { *design.link } },
        { { 1, { 1 } }, { 2, { 9 } } }, { { 10, { 1, 1, 1, design.gain } } });
    HydraulicCommands commands;
    commands.pumps[10] = { false, true };
    EXPECT_EQ(network.step(commands).flow.at(10).accepted, 0);
    commands.pumps[10] = { true, true };
    EXPECT_EQ(network.step(commands).flow.at(10).accepted, 0);
    commands.heads[2] = 0;
    EXPECT_EQ(network.step(commands).flow.at(10).accepted, 100);
}

/// @brief Compare independent outages with and without a backup.
/// @details Queries respect current controls without modifying any live valve or stock.
TEST(IsolationDesign, Bypass)
{
    HydraulicNetwork network = district();
    EXPECT_EQ(network.isolation({ 10 }).affected.at(10), (std::set<Id> { 4, 5 }));
    HydraulicCommands command;
    command.openings[11] = 1;
    network.step(command);
    EXPECT_TRUE(network.isolation({ 10, 11 }).affected.at(10).empty());
    EXPECT_TRUE(network.isolation({ 10, 11 }).affected.at(11).empty());
    command.sources[2] = false;
    network.step(command);
    EXPECT_THROW(network.isolation({ 99 }), std::out_of_range);
    EXPECT_EQ(network.isolation({ 10 }).affected.at(10).size(), 2u);
    EXPECT_EQ(network.stock(1), 1000000000);
    EXPECT_EQ(network.snapshot()->step, 2u);
    EXPECT_TRUE(network.last().connected.at(4));
}

/// @brief Separate preexisting outages and incremental losses.
/// @details Two branch closures each lose only their marked downstream consumer.
TEST(IsolationImpact, Independent)
{
    IsolationReport report = district().isolation({ 12, 13 });
    EXPECT_EQ(report.initial, (std::set<Id> { 6 }));
    EXPECT_EQ(report.affected.at(12), (std::set<Id> { 4 }));
    EXPECT_EQ(report.affected.at(13), (std::set<Id> { 5 }));
}

/// @brief Check circular storage against independent interval enumeration.
/// @details Every pair of three-slot series with entries zero to two covers 729 scenarios.
TEST(StorageCycles, Enumerate)
{
    for (int code = 0; code < 729; ++code) {
        int digits = code;
        std::vector<Microlitres> demand, refill;
        Microlitres total = 0;
        for (int i = 0; i < 3; ++i) {
            demand.push_back(digits % 3);
            digits /= 3;
            refill.push_back(digits % 3);
            digits /= 3;
            total += demand.back() - refill.back();
        }
        Microlitres finite = 0;
        Microlitres cyclic = 0;
        for (size_t start = 0; start < 3; ++start) {
            Microlitres net = 0;
            for (size_t i = start; i < start + 3; ++i) {
                net += demand[i % 3] - refill[i % 3];
                if (i < 3)
                    finite = std::max(finite, net);
                cyclic = std::max(cyclic, net);
            }
        }
        StorageDesign result = sizeStorage(demand, refill, 7);
        EXPECT_EQ(result.interval, finite + 7);
        EXPECT_EQ(result.repeated.has_value(), total <= 0);
        if (total <= 0) {
            EXPECT_EQ(result.repeated, cyclic + 7);
        }
    }
    constexpr Microlitres maximum = std::numeric_limits<Microlitres>::max();
    EXPECT_EQ(sizeStorage({ maximum, maximum }, { maximum, maximum }, 0).repeated, 0);
}

/// @brief Trace a powered treatment route into a downstream district.
/// @details The pump, treatment stage and directed pipe must all support traversal.
TEST(IsolationDesign, TreatmentAndPower)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "raw" }, { 2, { 1, 0, 0 }, "water" }, { 3, { 2, 0, 0 }, "water" },
                             { 4, { 3, 0, 0 }, "water" } },
        { { 10, 2, 3, { } }, { 11, 4, 3, { } } } };
    WaterProcesses devices;
    devices.stages[5] = { 1, 2, "raw", "water", 1, true, 7 };
    PipeProfile pump { 1, 1, 1, 2 };
    pump.power = 8;
    HydraulicNetwork network(graph,
        { { 1, { 20, 0, { }, true } }, { 2, { 20 } }, { 3, { 20, 0, { }, { }, true } },
            { 4, { 20, 0, { }, { }, true } } },
        { { 10, pump }, { 11, { 1, 1 } } }, devices);
    std::map<Id, bool> power { { 7, true }, { 8, true } };
    EXPECT_EQ(network.isolation({ 10 }, power).affected.at(10), (std::set<Id> { 3 }));
    EXPECT_EQ(network.isolation({ 10 }, power).initial, (std::set<Id> { 4 }));
    EXPECT_TRUE(network.isolation({ 10 }, { { 7, true } }).affected.at(10).empty());
    EXPECT_TRUE(network.isolation({ 10 }, { { 8, true } }).affected.at(10).empty());
    HydraulicCommands commands;
    commands.power     = power;
    commands.pumps[10] = { false, true };
    network.step(commands);
    EXPECT_TRUE(network.isolation({ 10 }, power).initial.contains(3));
    commands.pumps[10] = { true, true };
    commands.stages[5] = false;
    network.step(commands);
    EXPECT_FALSE(network.last().connected.at(3));
    EXPECT_TRUE(network.isolation({ 10 }, power).initial.contains(3));
}

/// @brief Reject a gain whose rounded value misses the required band.
/// @details At extreme head differences no representable gain lands within ten to twenty metres.
TEST(BoostSelection, Representability)
{
    UtilityLink candidate { 10, 1, 2, { }, true };
    EXPECT_FALSE(selectBoost(candidate, { branch(1e20) }, 0, 1e21).feasible);
    EXPECT_TRUE(selectBoost(candidate, { branch(25) }, 0, 5).feasible);
}

/// @brief Isolate each catalogue constraint at the design point.
/// @details Increasing velocity, head loss or rated load beyond a limit independently rejects a bore.
TEST(CatalogueSizing, SeparateBounds)
{
    std::vector<PipeOption> options { { 1, 1, 2 } };
    EXPECT_FALSE(sizeBore({ 2, 0.001, 10 }, options).option);
    EXPECT_FALSE(sizeBore({ 2, 1, 1 }, options).option);
    EXPECT_FALSE(sizeBore({ 3, 1, 10 }, options).option);
    EXPECT_TRUE(sizeBore({ 2, 1, 2 }, options).option);
    EXPECT_THROW(sizeBore({ -1, 1, 1 }, options), std::invalid_argument);
    EXPECT_TRUE(sizeBore({ 0, 0, 0 }, options).adequate);
}

}
