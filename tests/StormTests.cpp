#include <gtest/gtest.h>
#include <orion/Storm.h>

namespace orion::Tests {

namespace {
/// @brief Build a single square metre with two possible inlets.
/// @details The observed feature is indicative. Only the inferred gully is commissioned.
/// @param opening Initial runoff in microlitres.
/// @return Independent storm configuration.
StormPlan yard(Microlitres opening = 0)
{
    StormPlan plan;
    plan.classes    = { "foul", "mixed", "rain" };
    plan.patches[1] = { 10, 1, { 1, DrainTarget::Inlet, 1000000, 0, 0, 10 } };
    plan.ports      = { { 7, { 0, 0, 0 }, "rain", opening, 10 } };
    plan.inlets[2]  = { 1, 7, EvidenceClass::Surveyed, false, 0 };
    plan.inlets[3]  = { 1, 7, EvidenceClass::Inferred, true, 6 };
    plan.returns[8] = { 7, 1 };
    return plan;
}

/// @brief Supply one scenario depth to the yard.
/// @details Zero explicitly represents a dry tick.
/// @param depth Nanometres.
/// @return Mutable tick commands.
StormInput pulse(std::int64_t depth)
{
    StormInput input;
    input.scenario[1] = depth;
    return input;
}
}

/// @brief Count only top surfaces even with covered ground mounted alone.
/// @details Ambiguity in the projected partition blocks construction.
TEST(StormOwnership, Roof)
{
    StormPlan plan  = yard();
    plan.patches[4] = { 10, 2, { 5 } };
    plan.patches[5] = { 11, 1, { 1 } };
    StormSession storm(plan);
    EXPECT_EQ(storm.owners(), (std::set<Id> { 4, 5 }));
    StormInput rain;
    rain.live = { { 4, 10 }, { 5, 10 } };
    EXPECT_EQ(storm.step(rain).precipitation, 20);
    storm.remap({ 1 });
    EXPECT_THROW(storm.step(pulse(1)), std::invalid_argument);
    EXPECT_EQ(storm.step({ }).mobile, 20);
    plan.patches[4].terrain.elevation = 1;
    EXPECT_THROW(StormSession { plan }, std::invalid_argument);
    plan.patches[4].terrain.elevation = 5;
    plan.patches[4].terrain.area      = 5;
    EXPECT_THROW(StormSession { plan }, std::invalid_argument);
}

/// @brief Respect elevation layers, barriers and exit permissions.
/// @details Equal paths resolve independently of input order.
TEST(StormConnectivity, Sealed)
{
    StormPlan plan  = yard();
    plan.patches[2] = { 20, 1, { 1 } };
    plan.patches[3] = { 30, 1, { 1, DrainTarget::Exit } };
    plan.edges      = { { 2, 3 }, { 1, 2 } };
    EXPECT_THROW(StormSession { plan }, std::invalid_argument);
    plan.exits.insert(3);
    EXPECT_EQ(StormSession(plan).field().destination(2), 1);
    std::reverse(plan.edges.begin(), plan.edges.end());
    EXPECT_EQ(StormSession(plan).field().destination(2), 1);
    plan.edges[0].blocked = true;
    EXPECT_EQ(StormSession(plan).field().destination(2), 3);
    plan.patches[3].level = 2;
    EXPECT_FALSE(StormSession(plan).field().destination(2));
}

/// @brief Reject ambiguous and incomplete forcing without consuming water.
/// @details Independent live and scenario pulses give identical volumes.
TEST(StormSources, Exclusive)
{
    StormSession a(yard()), b(yard());
    StormInput rain = pulse(7);
    rain.live[1]    = 7;
    EXPECT_THROW(a.step(rain), std::invalid_argument);
    EXPECT_THROW(a.step({ }), std::invalid_argument);
    rain.scenario.clear();
    EXPECT_EQ(a.step(rain).mobile, b.step(pulse(7)).mobile);
    EXPECT_EQ(a.ledger().ticks, 1);
    a.remap({ });
    EXPECT_THROW(a.step(rain), std::invalid_argument);
    EXPECT_THROW(a.remap({ 1, 999 }), std::out_of_range);
    EXPECT_EQ(a.step({ }).ticks, 2);
}

/// @brief Preserve all three fractions across dry and unloaded ticks.
/// @details The patch receives eight half-unit pulses with half loss and half retention.
TEST(StormCarry, Window)
{
    StormPlan plan          = yard();
    plan.patches[1].terrain = { 0, DrainTarget::None, 500000, 5000, 5000 };
    plan.inlets.clear();
    StormSession split(plan), whole(plan);
    for (int i = 0; i < 8; ++i) {
        StormInput rain;
        (static_cast<bool>(i % 2) ? rain.live : rain.scenario)[1] = 1;
        split.step(rain);
        split.remap({ });
        split.step({ });
        split.remap({ 1 });
        split.step(pulse(0));
    }
    const StormLedger& expected = whole.step(pulse(8));
    EXPECT_EQ(split.ledger().precipitation, 4);
    EXPECT_EQ(split.ledger().infiltrated, expected.infiltrated);
    EXPECT_EQ(split.ledger().retained, 1);
    EXPECT_EQ(split.ledger().mobile, expected.mobile);
}

/// @brief Require affirmative commissioning independently of evidence.
/// @details A foul receiver, unknown patch or unrated device cannot take runoff.
TEST(StormBindings, Permission)
{
    StormPlan plan = yard();
    StormSession storm(plan);
    storm.step(pulse(10));
    EXPECT_FALSE(storm.ledger().captures.contains(2));
    EXPECT_EQ(storm.ledger().captures.at(3), 6);
    plan.inlets[2].commissioned = true;
    EXPECT_THROW(StormSession { plan }, std::invalid_argument);
    plan.inlets[2].rating = 4;
    plan.inlets[2].cell   = 99;
    EXPECT_THROW(StormSession { plan }, std::out_of_range);
    plan.inlets[2].cell   = 1;
    plan.ports[0].service = "foul";
    plan.returns.clear();
    EXPECT_THROW(StormSession { plan }, std::invalid_argument);
}

/// @brief Reserve a shared port and surface only once.
/// @details A closure applies to one tick only.
TEST(StormCapture, Competition)
{
    StormPlan plan = yard(2);
    plan.inlets[2] = plan.inlets[3];
    StormSession storm(plan);
    storm.step(pulse(12));
    EXPECT_EQ(storm.ledger().captures.at(2), 6);
    EXPECT_EQ(storm.ledger().captures.at(3), 2);
    EXPECT_EQ(storm.field().stock(1, "rain"), 4);
    StormInput rain = pulse(3);
    rain.closed.insert(2);
    StormSession other(plan);
    other.step(rain);
    EXPECT_EQ(other.stock(7), 5);
    other.step(pulse(2));
    EXPECT_EQ(other.ledger().captures.at(2), 2);
}

/// @brief Keep combined returns away from separate storm ports.
/// @details A new receipt cannot finance surcharge or be recaptured immediately.
TEST(StormReturns, TypedDelay)
{
    StormPlan plan = yard();
    plan.ports.push_back({ 9, { 0, 0, 0 }, "mixed", 4, 10 });
    plan.inlets[5]  = { 1, 9, EvidenceClass::Inferred, true, 10 };
    plan.returns[6] = { 9, 1 };
    StormInput rain = pulse(8);
    rain.returns    = { { 6, 9 }, { 8, 9 } };
    StormSession storm(plan);
    storm.step(rain);
    EXPECT_EQ(storm.stock(7), 6);
    EXPECT_EQ(storm.stock(9), 2);
    EXPECT_EQ(storm.field().stock(1, "mixed"), 4);
    storm.step(pulse(0));
    EXPECT_EQ(storm.stock(7), 6);
    EXPECT_EQ(storm.stock(9), 6);
    EXPECT_EQ(storm.field().volume(), 0);
}

/// @brief Refuse excess return flow and roll back an invalid batch.
/// @details Two devices compete with retention and inactive cells.
TEST(StormBackpressure, Retry)
{
    StormPlan plan                    = yard(10);
    plan.returns[9]                   = { 7, 1 };
    plan.patches[1].terrain.retention = 5000;
    StormSession storm(plan);
    StormInput rain = pulse(8);
    rain.returns    = { { 8, 1 }, { 9, -1 } };
    EXPECT_THROW(storm.step(rain), std::invalid_argument);
    EXPECT_EQ(storm.field().volume(), 0);
    EXPECT_EQ(storm.stock(7), 10);
    rain.returns[9] = 9;
    storm.step(rain);
    EXPECT_EQ(storm.ledger().returned.at(9), 1);
    EXPECT_EQ(storm.stock(7), 8);
    storm.remap({ });
    rain.scenario.clear();
    storm.step(rain);
    EXPECT_EQ(storm.stock(7), 8);
    storm.remap({ 1 });
    rain.scenario[1] = 0;
    storm.step(rain);
    EXPECT_EQ(storm.stock(7), 8);
    EXPECT_EQ(storm.ledger().returned.at(9), 2);
    plan.patches[1].terrain.target = DrainTarget::Exit;
    plan.exits.insert(1);
    plan.inlets.clear();
    EXPECT_THROW(StormSession { plan }, std::invalid_argument);
}

/// @brief Cancel paired transfers and count held volume once.
/// @details A separate exit receives its own named export.
TEST(StormBalance, Transfers)
{
    StormPlan plan                       = yard(3);
    plan.patches[1].terrain.infiltration = 5000;
    plan.patches[1].terrain.retention    = 5000;
    plan.patches[4]                      = { 40, 1, { 0, DrainTarget::Exit } };
    plan.exits.insert(4);
    StormSession storm(plan);
    StormInput rain           = pulse(16);
    rain.live[4]              = 7;
    rain.returns[8]           = 2;
    const StormLedger& ledger = storm.step(rain);
    EXPECT_EQ(ledger.precipitation, 23);
    EXPECT_EQ(ledger.infiltrated, 8);
    EXPECT_EQ(ledger.retained, 4);
    EXPECT_EQ(ledger.mobile, 2);
    EXPECT_EQ(ledger.closingPorts, 5);
    EXPECT_EQ(ledger.exports.at(4), 7);
    EXPECT_TRUE(ledger.balanced());
    StormLedger broken = ledger;
    broken.captures[3]++;
    EXPECT_FALSE(broken.balanced());
}

/// @brief Seal reporting intervals independently of physical state.
/// @details A failed sum must preserve the last report and allow a retry.
TEST(StormRollover, Continuity)
{
    StormPlan plan  = yard(1);
    plan.patches[2] = { 20, 1, { 0, DrainTarget::None, 500000 } };
    StormSession storm(plan);
    storm.remap({ 2 });
    StormInput rain;
    rain.live[2] = 5;
    storm.step(rain);
    StormLedger first = storm.close();
    EXPECT_EQ(first.mobile, 2);
    EXPECT_EQ(storm.ledger().openingSurface, 2);
    EXPECT_EQ(storm.ledger().openingPorts, 1);
    rain.live[2] = 1;
    storm.step(rain);
    EXPECT_EQ(storm.close().mobile, 3);
    EXPECT_EQ(storm.ledger().ticks, 0);
    plan = yard();
    plan.ports.push_back({ 9, { 0, 0, 0 }, "rain", std::numeric_limits<Microlitres>::max() });
    StormSession full(plan);
    EXPECT_THROW(full.step(pulse(1)), std::overflow_error);
    EXPECT_EQ(full.field().volume(), 0);
    EXPECT_EQ(full.step(pulse(0)).ticks, 1);
}

/// @brief Check depth units over disjoint exposed roof and yard fractions.
/// @details A full millimetre over one square metre must give exactly one litre.
TEST(StormOwnership, PartialOverlap)
{
    StormPlan plan               = yard();
    plan.patches[1].terrain.area = 750000;
    plan.patches[2]              = { 10, 2, { 3, DrainTarget::None, 750000 } };
    plan.patches[3]              = { 11, 1, { 1, DrainTarget::None, 250000 } };
    plan.edges                   = { { 1, 3 } };
    StormSession storm(plan);
    StormInput input;
    input.scenario = { { 2, 1000000 }, { 3, 1000000 } };
    EXPECT_EQ(storm.step(input).precipitation, 1000000);
    EXPECT_EQ(storm.field().stock(2, "rain"), 750000);
    EXPECT_EQ(storm.field().stock(1, "rain"), 249994);
    EXPECT_EQ(storm.stock(7), 6);
    plan.edges.push_back({ 3, 1, true });
    EXPECT_THROW(StormSession { plan }, std::invalid_argument);
}

/// @brief Retry a rejected return without consuming fractional rainfall.
/// @details An interval close and a dry remap must preserve the remaining half-unit.
TEST(StormSources, Rollback)
{
    StormPlan plan               = yard();
    plan.patches[1].terrain.area = 500000;
    StormSession storm(plan);
    StormInput bad   = pulse(1);
    bad.returns[100] = 1;
    EXPECT_THROW(storm.step(bad), std::out_of_range);
    EXPECT_THROW(storm.step(pulse(-1)), std::invalid_argument);
    EXPECT_EQ(storm.step(pulse(1)).precipitation, 0);
    storm.close();
    storm.remap({ });
    storm.step({ });
    storm.remap({ 1 });
    EXPECT_EQ(storm.step(pulse(1)).precipitation, 1);
    EXPECT_EQ(storm.stock(7), 1);
}

}
