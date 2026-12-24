#include <algorithm>
#include <gtest/gtest.h>
#include <orion/Surface.h>

namespace orion::Tests {
namespace {
    /// @brief Two sampled tiles with one further mask square.
    /// @details Rain on the left flows across a flat to the right inlet.
    /// @return Independent declarations with one observed feature and an inferred connection.
    SurfacePlan yard()
    {
        SurfacePlan p;
        p.grid = { 10000, 9000, 1000, true, true };
        p.tiles = { { 10, p.grid }, { 20, p.grid } };
        p.mask = { { 1, { 10, 0, 0 } }, { 2, { 20, 1, 0 } }, { 3, { 20, 2, 0 } } };
        p.claims = { { "roof", CoverKind::Roof, 500, 0, 1500, 1000 }, { "road", CoverKind::Hard, -500, 0, 2000, 500 }, { "soil", CoverKind::Permeable, 0, 0, 1000, 1000 } };
        StormPlan& s = p.storm;
        s.classes = { "f", "c", "s" };
        s.patches = { { 1, { 1, 1, { 2 } } }, { 2, { 2, 1, { 2, DrainTarget::Inlet, 1000000, 0, 0, 6 } } } };
        s.edges = { { 1, 2 }, { 2, 3 } };
        s.ports = { { 7, { 0, 0, 0 }, "s", 0, 10 } };
        s.inlets = { { 8, { 2, 7, EvidenceClass::Surveyed, false, 0 } }, { 9, { 2, 7, EvidenceClass::Inferred, true, 6 } } };
        s.returns = { { 4, { 7, 2 } } };
        return p;
    }
    /// @brief Supply two explicit weather increments.
    /// @details The second tile stays dry.
    /// @param tick Absolute tick from one.
    /// @param depth First tile increment in nanometres.
    /// @return Versioned hypothetical weather.
    WeatherPulse pulse(uint64_t tick, int64_t depth = 0)
    {
        return { tick, "scenario", "v1", EvidenceClass::Assumed, { { 10, depth }, { 20, 0 } } };
    }
    /// @brief Withhold and restore tiles.
    /// @details Unclassified and unsampled areas remain independent.
    TEST(SurfaceMask, Mount)
    {
        SurfacePlan p = yard();
        SurfaceSession s(p);
        EXPECT_EQ(s.report().total, 3000000);
        EXPECT_EQ(s.report().unsampled, 1000000);
        EXPECT_EQ(s.report().unresolved, 250000);
        s.mount({ 10 });
        EXPECT_EQ(s.report().unsampled, 2000000);
        EXPECT_EQ(s.report().unresolved, 0);
        EXPECT_THROW(s.mount({ 30 }), std::invalid_argument);
        EXPECT_EQ(s.report().unsampled, 2000000);
        s.mount({ 10, 20 });
        EXPECT_EQ(s.report().unsampled, 1000000);
        p.mask.at(3).column = 1;
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
    }
    /// @brief Partition clipped overlaps.
    /// @details A same-class claim wins by key only.
    TEST(SurfaceOwnership, Union)
    {
        SurfacePlan p = yard();
        p.claims.push_back({ "a", CoverKind::Roof, 750, 0, 1250, 1000 });
        const CoverKind saved = p.claims.front().kind;
        p.claims.front().kind = static_cast<CoverKind>(99);
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p.claims.front().kind = saved;
        SurfaceReport r = SurfaceSession(p).report();
        EXPECT_EQ(r.roof, 1000000);
        EXPECT_EQ(r.hard, 500000);
        EXPECT_EQ(r.permeable, 250000);
        EXPECT_EQ(r.owned.at("a"), 500000);
        EXPECT_EQ(r.owned.at("roof"), 500000);
        std::ranges::reverse(p.claims);
        EXPECT_EQ(SurfaceSession(p).report().owned, r.owned);
        p.claims.front().x1 = 750;
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p.claims.erase(p.claims.begin());
        EXPECT_EQ(SurfaceSession(p).report().roof, 1000000);
    }
    /// @brief Reject incompatible grids and outlets.
    /// @details A registered tile must keep the common axes and area.
    TEST(TileRegistration, Frames)
    {
        SurfacePlan p = yard();
        p.tiles[20].south = false;
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p = yard();
        p.tiles[20].originX++;
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p = yard();
        p.tiles[10].pitch = 500;
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p = yard();
        p.mask.at(2).row = 1;
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p = yard();
        p.storm.exits.insert(1);
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p.storm.patches.at(1).terrain.target = DrainTarget::Exit;
        EXPECT_NO_THROW(SurfaceSession { p });
    }
    /// @brief Compare flat, disconnected and sunken terrain.
    /// @details Only an active registered seam can lead to a terminal.
    TEST(SeamRouting, Flats)
    {
        SurfacePlan p = yard();
        p.mask[5] = { 10, 0, 1 };
        p.storm.patches[5] = { 5, 1, { 2, DrainTarget::Exit } };
        p.storm.exits.insert(5);
        p.storm.edges.push_back({ 1, 5 });
        SurfaceSession s(p);
        EXPECT_EQ(s.report().destinations.at(1), 2u);
        EXPECT_TRUE(s.report().missing.contains({ 2, 3 }));
        s.mount({ 10 });
        EXPECT_EQ(s.report().destinations.at(1), 5u);
        s.mount({ 10, 20 });
        EXPECT_EQ(s.report().destinations.at(1), 2u);
        std::ranges::reverse(p.storm.edges);
        EXPECT_EQ(SurfaceSession(p).report().destinations.at(1), 2u);
        p.storm.edges.back().blocked = true;
        SurfaceSession blocked(p);
        EXPECT_TRUE(blocked.report().blocked.contains({ 1, 2 }));
        EXPECT_EQ(blocked.report().destinations.at(1), 5u);
        p.storm.patches.at(1).terrain.elevation = 1;
        EXPECT_TRUE(SurfaceSession(p).report().ponds.contains(1));
    }
    /// @brief Reserve one device per terminal.
    /// @details Geometry survives suspension.
    TEST(CaptureOwnership, Duplicate)
    {
        SurfacePlan p = yard();
        p.storm.inlets[8].commissioned = true;
        p.storm.inlets[8].rating = 3;
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p.storm.inlets[8].commissioned = false;
        SurfaceSession s(p);
        EXPECT_EQ(s.report().capture.at(1), 9u);
        EXPECT_EQ(s.inlets().at(8).basis, EvidenceClass::Surveyed);
        WeatherPulse wet = pulse(1, 10);
        wet.closed.insert(9);
        EXPECT_EQ(s.step(wet).ledger.mobile, 10);
        EXPECT_EQ(s.step(pulse(2)).ledger.captures.at(9), 6);
    }
    /// @brief Restrict mixing to registered combined stores.
    /// @details A separate runoff inlet cannot admit combined returns.
    TEST(CaptureClasses, Permission)
    {
        SurfacePlan p = yard();
        p.storm.ports.front().service = "f";
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p.storm.ports.front().service = "c";
        EXPECT_THROW(SurfaceSession { p }, std::invalid_argument);
        p.combined.insert(7);
        EXPECT_NO_THROW(SurfaceSession { p });
        p.storm.ports.push_back({ 6, { 0, 0, 0 }, "s", 0, 10 });
        p.storm.inlets[9].port = 6;
        p.storm.ports.front().initial = 5;
        SurfaceSession s(p);
        WeatherPulse back = pulse(1);
        back.returns[4] = 5;
        s.step(back);
        EXPECT_EQ(s.step(pulse(2)).ledger.mobile, 5);
        EXPECT_EQ(s.stock(6), 0);
    }
    /// @brief Share finite port and surface capacity.
    /// @details A rejected exchange can be retried without a debit.
    TEST(StormReservations, Shared)
    {
        SurfacePlan p = yard();
        p.storm.patches[1].terrain.target = DrainTarget::Inlet;
        p.storm.inlets[10] = { 1, 7, EvidenceClass::Inferred, true, 8 };
        p.storm.ports.front().initial = 6;
        p.storm.returns[5] = { 7, 2 };
        SurfaceSession s(p);
        WeatherPulse wet = pulse(1, 5);
        wet.depths[20] = 6;
        wet.returns = { { 4, 3 }, { 5, -1 } };
        EXPECT_THROW(s.step(wet), std::invalid_argument);
        EXPECT_EQ(s.stock(7), 6);
        wet.returns[5] = 5;
        StormLedger r = s.step(wet).ledger;
        EXPECT_TRUE(r.balanced());
        EXPECT_EQ(r.captures.at(9), 4);
        EXPECT_EQ(r.captures.at(10), 0);
        EXPECT_EQ(r.returned.at(4), 3);
        EXPECT_EQ(r.returned.at(5), 1);
        EXPECT_EQ(s.stock(7), 6);
    }
    /// @brief Prevent instantaneous return loops.
    /// @details A full inlet and port leave the entire return outstanding.
    TEST(StormRecession, Backpressure)
    {
        SurfacePlan p = yard();
        p.storm.ports.front().initial = 10;
        SurfaceSession s(p);
        WeatherPulse back = pulse(1);
        back.returns[4] = 8;
        StormLedger r = s.step(back).ledger;
        EXPECT_EQ(r.mobile, 6);
        EXPECT_EQ(r.captures.at(9), 0);
        EXPECT_EQ(s.stock(7), 4);
        back.tick = 2;
        back.closed.insert(9);
        EXPECT_EQ(s.step(back).ledger.returned.at(4), 6);
        EXPECT_EQ(s.step(pulse(3)).ledger.captures.at(9), 6);
        SurfaceSession empty(yard());
        back = pulse(1, 6);
        back.returns[4] = 6;
        EXPECT_EQ(empty.step(back).ledger.returned.at(4), 0);
    }
    /// @brief Enforce consecutive source-bound weather.
    /// @details The clock crosses midnight without resetting accounting.
    TEST(WeatherSeries, Midnight)
    {
        SurfaceSession s(yard(), 5183999);
        WeatherPulse w = pulse(5184000, 1);
        w.revision.clear();
        EXPECT_THROW(s.step(w), std::invalid_argument);
        w.revision = "2";
        w.basis = EvidenceClass::Surveyed;
        EXPECT_EQ(s.step(w).daySlot, 5183999u);
        EXPECT_THROW(s.step(w), std::invalid_argument);
        w.tick++;
        w.depths.erase(10);
        EXPECT_THROW(s.step(w), std::invalid_argument);
        EXPECT_EQ(s.last().weather.basis, EvidenceClass::Surveyed);
        EXPECT_EQ(s.step(pulse(w.tick)).daySlot, 0u);
    }
    /// @brief Preserve fractional losses and ponding across a remount.
    /// @details A dry tick drains mobile stock only after an exit reopens.
    TEST(WeatherContinuity, Recession)
    {
        SurfacePlan p = yard();
        p.grid.pitch = 500;
        p.tiles = { { 10, p.grid }, { 20, p.grid } };
        for (auto& [id, patch] : p.storm.patches)
            patch.terrain.area = 250000;
        p.storm.patches[1].terrain.infiltration = 2500;
        p.storm.patches[1].terrain.retention = 5000;
        p.storm.patches[2].terrain.target = DrainTarget::Exit;
        p.storm.exits = { 2 };
        p.storm.inlets.clear();
        p.storm.returns.clear();
        SurfaceSession whole(p), split(p, 5183999);
        StormLedger expected = whole.step(pulse(1, 32)).ledger;
        split.mount({ 10, 20 }, { 2 });
        split.step(pulse(5184000, 15));
        StormLedger a = split.close();
        split.mount({ 20 });
        WeatherPulse dry = pulse(5184001);
        dry.depths.erase(10);
        split.step(dry);
        split.mount({ 10, 20 }, { 2 });
        StormLedger b = split.step(pulse(5184002, 17)).ledger;
        EXPECT_EQ(a.precipitation + b.precipitation, 8);
        EXPECT_EQ(a.infiltrated + b.infiltrated, expected.infiltrated);
        EXPECT_EQ(b.retained, expected.retained);
        EXPECT_EQ(b.mobile, 3);
        EXPECT_TRUE(b.exports.empty());
        split.mount({ 10, 20 });
        StormLedger end = split.step(pulse(5184003)).ledger;
        EXPECT_EQ(end.exports, expected.exports);
        EXPECT_EQ(end.mobile, 0);
        EXPECT_TRUE(end.balanced());
        EXPECT_EQ(split.step(pulse(5184004)).ledger.exports, end.exports);
    }
    /// @brief Test a dormant receiving tile during rainfall.
    /// @details Restoring the seam transfers only the free surface inventory.
    TEST(StormRecession, Remount)
    {
        SurfaceSession s(yard());
        s.mount({ 10 });
        WeatherPulse wet = pulse(1, 11);
        wet.depths.erase(20);
        EXPECT_EQ(s.step(wet).ledger.mobile, 11);
        EXPECT_EQ(s.field().stock(1, "s"), 11);
        s.mount({ });
        EXPECT_EQ(s.report().unsampled, s.report().total);
        WeatherPulse paused = pulse(2);
        paused.depths.clear();
        EXPECT_TRUE(s.step(paused).ledger.balanced());
        s.mount({ 10, 20 });
        EXPECT_EQ(s.step(pulse(3)).ledger.captures.at(9), 6);
        EXPECT_EQ(s.field().stock(1, "s"), 0);
        EXPECT_EQ(s.field().stock(2, "s"), 5);
    }
    /// @brief Preserve a partial claim at a negative grid address.
    /// @details Reversing both registered axes leaves local area unchanged.
    TEST(SurfaceOwnership, SignedBounds)
    {
        SurfacePlan p = yard();
        p.grid.east = false;
        p.grid.south = false;
        p.tiles = { { 10, p.grid }, { 20, p.grid } };
        p.mask[1].column = -1;
        p.mask[2].column = 0;
        p.mask[3].column = 1;
        p.claims = { { "strip", CoverKind::Hard, -750, -10, 250, 900 } };
        SurfaceSession s(p);
        EXPECT_EQ(s.report().hard, 900000);
        s.mount({ 10 });
        EXPECT_EQ(s.report().hard, 675000);
    }
}

}
