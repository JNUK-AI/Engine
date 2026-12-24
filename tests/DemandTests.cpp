#include <algorithm>
#include <gtest/gtest.h>
#include <orion/Demand.h>

namespace orion::Tests {
namespace {
    const ServiceKey a { "a", "water" }; ///< Metered consumer or estimate candidate.
    const ServiceKey b { "b", "water" }; ///< Explicit zero demand.
    const ServiceKey c { "c", "water" }; ///< Zero allocation weight.
    const ServiceKey other { "a", "return" }; ///< Unquantified second service.
    const FieldKey category { "a", "classification" }; ///< Inferred use.
    const FieldKey meter { "a", "demand/water" }; ///< Direct service measurement.
    const FieldKey outline { "a", "outline" }; ///< Recorded geometry.
    const FieldKey area { "a", "area" }; ///< Derived measurement.
    constexpr Microlitres limit = std::numeric_limits<Microlitres>::max(); ///< Maximum daily volume.
    /// @brief Create an independent source schema.
    /// @details The outline is surveyed while occupancy is inferred.
    /// @return Generation pins and units.
    GenerationPolicy policy()
    {
        GenerationPolicy p;
        p.expected = { 1, "tool/1", 0, generationDigest("profile"), { { "survey", generationDigest("one") }, { "check", generationDigest("two") } } };
        p.fields = { { "outline", { FieldKind::Geometry, "m" } }, { "area", { FieldKind::Number, "m2" } }, { "classification", { FieldKind::Text, "category" } }, { "demand/water", { FieldKind::Number, "uL/day" } } };
        return p;
    }
    /// @brief Describe mixed synthetic services.
    /// @details Two requests share a consumer without sharing a volume.
    /// @return Detached editable candidate.
    DemandStudy sample()
    {
        DemandStudy s;
        s.plan.manifest = policy().expected;
        s.plan.observations = { { outline, "survey", "plot", GeometryPath { { 12, 0, 20 }, { 14, 0, 21 } }, "m" }, { { "b", "demand/water" }, "survey", "closed", 0., "uL/day" } };
        s.sources["survey"] = { "grid", "recorded fields" };
        s.plan.fields[area] = { 2., "m2", EvidenceClass::Derived, "measure/1", { outline } };
        s.plan.fields[category] = { std::string("home"), "category", EvidenceClass::Inferred, "class/2", { area } };
        s.alternatives[category] = { "shop" };
        s.requests = { { a, DemandProfile { "use/1", "home", "uL/day", { 1, 5, 9 } } }, { b }, { other } };
        return s;
    }
    /// @brief Retain zero and unknown services.
    /// @details Duplicate registration cannot inflate demand.
    TEST(ServiceCensus, Partition)
    {
        DemandStudy s = sample();
        DemandRegister r = demandCensus(s, policy());
        EXPECT_EQ(r.positive, 1u);
        EXPECT_EQ(r.zero, 1u);
        EXPECT_EQ(r.unknown, 1u);
        EXPECT_FALSE(r.entries.at(other).selected);
        EXPECT_EQ(r.entries.at(b).measured, 0);
        EXPECT_EQ(r.entries.at(a).measured, std::nullopt);
        EXPECT_EQ(r.sources.at("survey").datum, "grid");
        EXPECT_EQ(r.totals.at("water"), (DemandBand { 1, 5, 9 }));
        std::ranges::reverse(s.requests);
        s.requests.push_back(s.requests.front());
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        s.requests.pop_back();
        EXPECT_EQ(demandCensus(s, policy()).totals, r.totals);
    }
    /// @brief Reject excess demand without mixing services.
    /// @details A single high estimate reaches the signed maximum.
    TEST(CensusTotals, Checked)
    {
        DemandStudy s = sample();
        s.requests.front().profile->volume.high = limit;
        s.plan.observations.back().value = 1.;
        EXPECT_THROW(demandCensus(s, policy()), std::overflow_error);
        s.plan.observations.back().value = 0.;
        DemandRegister r = demandCensus(s, policy());
        EXPECT_EQ(r.totals.at("water").high, limit);
        EXPECT_FALSE(r.totals.contains("return"));
    }
    /// @brief Preserve conflicts without substituting an estimate.
    /// @details Both meters remain independently addressable.
    TEST(DemandObservations, Conflict)
    {
        DemandStudy s = sample();
        s.plan.observations.push_back({ meter, "survey", "one", 8., "uL/day" });
        s.plan.observations.push_back({ meter, "check", "two", 9., "uL/day" });
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        s.sources["check"] = { "meter", "daily" };
        DemandRegister r = demandCensus(s, policy());
        EXPECT_TRUE(r.evidence->review.contains(meter));
        EXPECT_EQ(r.evidence->plan.observations.size(), 4u);
        EXPECT_FALSE(r.entries.at(a).selected);
        s.plan.fields[meter] = { 8., "uL/day", EvidenceClass::Surveyed };
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        s.plan.fields.erase(meter);
        s.plan.observations.pop_back();
        s.plan.observations.back().value = 0x1p53;
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        s.plan.observations.back().value = 1.5;
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        s.plan.observations.back().value = 8.;
        EXPECT_EQ(demandCensus(s, policy()).entries.at(a).measured, 8);
        EXPECT_TRUE(r.evidence->review.contains(meter));
    }
    /// @brief Ensure classification never promotes an inferred field.
    /// @details Remove ancestry and alternatives in turn.
    TEST(DemandLineage, Ancestors)
    {
        DemandStudy s = sample();
        s.alternatives.clear();
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        s = sample();
        s.plan.observations.erase(s.plan.observations.begin());
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        DemandRegister r = demandCensus(sample(), policy());
        EXPECT_EQ(r.evidence->plan.fields.at(category).basis, EvidenceClass::Inferred);
        EXPECT_EQ(r.evidence->plan.fields.at(outline).basis, EvidenceClass::Surveyed);
        EXPECT_TRUE(r.evidence->ancestors(category).contains(outline));
        EXPECT_TRUE(r.alternatives.at(category).contains("shop"));
    }
    /// @brief Validate estimates even when a meter takes priority.
    /// @details A recorded zero survives a competing eligible profile.
    TEST(EnvelopeBounds, Inclusive)
    {
        DemandStudy s = sample();
        s.plan.observations.push_back({ meter, "survey", "meter", 0., "uL/day" });
        DemandProfile& p = *s.requests.front().profile;
        p.volume = { 8, 7, 9 };
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        p.volume = { -1, 0, 1 };
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        p.volume = { 8, 8, 8 };
        p.units = "L/day";
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        p.units = "uL/day";
        DemandRegister r = demandCensus(s, policy());
        EXPECT_EQ(r.entries.at(a).selected->central, 0);
        EXPECT_EQ(r.entries.at(a).profile->volume.central, 8);
    }
    /// @brief Require eligibility and revision.
    /// @details Missing or unmatched profiles cannot silently supply zero.
    TEST(ProfileEligibility, Missing)
    {
        DemandStudy s = sample();
        s.requests.front().profile.reset();
        EXPECT_EQ(demandCensus(s, policy()).unknown, 2u);
        s = sample();
        s.requests.front().profile->category = "shop";
        EXPECT_EQ(demandCensus(s, policy()).unknown, 2u);
        s = sample();
        s.requests.front().profile->revision = "use";
        EXPECT_THROW(demandCensus(s, policy()), std::invalid_argument);
        EXPECT_EQ(demandCensus(sample(), policy()).entries.at(a).selected->central, 5);
    }
    /// @brief Distribute exact shares with stable tie breaks.
    /// @details Large products cannot overflow before division.
    TEST(WeightedShares, Exact)
    {
        std::map<ServiceKey, Microlitres> split = allocateDemand(5, { { b, 1 }, { a, 1 }, { c, 0 } });
        EXPECT_EQ(split.at(a), 3);
        EXPECT_EQ(split.at(b), 2);
        EXPECT_EQ(split.at(c), 0);
        EXPECT_EQ(split, allocateDemand(5, { { a, 1 }, { b, 1 }, { c, 0 } }));
        EXPECT_EQ(allocateDemand(1, { { a, 1 }, { b, 2 } }).at(b), 1);
        split = allocateDemand(limit, { { a, 2147483647 }, { b, 2147483648 } });
        EXPECT_EQ(split.at(a) + split.at(b), limit);
        EXPECT_EQ(split.at(b), 4611686019501129728LL);
    }
    /// @brief Check all invalid eligibility inputs.
    /// @details An empty zero-volume allocation is harmless.
    TEST(ShareValidation, Weights)
    {
        EXPECT_THROW(allocateDemand(1, { }), std::invalid_argument);
        EXPECT_THROW(allocateDemand(-1, { { a, 1 } }), std::invalid_argument);
        EXPECT_THROW(allocateDemand(1, { { a, -1 } }), std::invalid_argument);
        EXPECT_THROW(allocateDemand(1, { { a, 0 } }), std::invalid_argument);
        EXPECT_THROW(allocateDemand(1, { { a, 1 }, { other, 1 } }), std::invalid_argument);
        EXPECT_THROW(allocateDemand(1, { { a, 1 }, { a, 2 } }), std::invalid_argument);
        EXPECT_THROW(allocateDemand(1, { { a, 4294967295 }, { b, 1 } }), std::invalid_argument);
        EXPECT_EQ(allocateDemand(0, { { a, 0 } }).at(a), 0);
        EXPECT_TRUE(allocateDemand(0, { }).empty());
    }
    /// @brief Reconcile all bands across midnight.
    /// @details An unresolved service has no playback cursor.
    TEST(DailyPulses, Midnight)
    {
        DemandRegister r = demandCensus(sample(), policy());
        EXPECT_THROW(dailyPulses(r, DemandCase::Low, { }), std::invalid_argument);
        EXPECT_THROW(dailyPulses(r, DemandCase::Central, std::vector<int64_t>(7, 1)), std::invalid_argument);
        EXPECT_THROW(dailyPulses(r, static_cast<DemandCase>(8), { 1 }), std::invalid_argument);
        for (const auto& [scenario, total] : std::map<DemandCase, Microlitres> { { DemandCase::Low, 1 }, { DemandCase::Central, 5 }, { DemandCase::High, 9 } }) {
            std::map<ServiceKey, LoadCycle> clocks = dailyPulses(r, scenario, { 1, 2 });
            EXPECT_FALSE(clocks.contains(other));
            EXPECT_EQ(clocks.at(b).step(), 0);
            LoadCycle& cycle = clocks.at(a);
            Microlitres sum = 0;
            for (size_t i = 0; i < 5184000; ++i)
                sum += cycle.step();
            EXPECT_EQ(sum, total);
            EXPECT_EQ(cycle.slot(), 0u);
            EXPECT_EQ(cycle.carry(), 0u);
        }
    }
    /// @brief Compare compact and expanded curves.
    /// @details Pause and restart affect one copy only.
    TEST(PulseContinuity, Intervals)
    {
        EXPECT_THROW(LoadCycle(1, { 1 }, 0), std::invalid_argument);
        EXPECT_THROW(LoadCycle(1, { 2147483648 }, 2), std::invalid_argument);
        LoadCycle cycle(7, { 1, 3 }, 2), reference(7, { 1, 1, 3, 3 });
        EXPECT_EQ(cycle.step(), reference.step());
        LoadCycle copy = cycle;
        EXPECT_EQ(cycle.step(true), 0);
        EXPECT_EQ(cycle.carry(), copy.carry());
        for (int i = 0; i < 9; ++i)
            EXPECT_EQ(cycle.step(), reference.step());
        cycle.reset();
        EXPECT_EQ(cycle.slot(), 0u);
        EXPECT_EQ(cycle.carry(), 0u);
        EXPECT_EQ(copy.slot(), 1u);
        EXPECT_EQ(copy.carry(), 7u);
    }
}

}
