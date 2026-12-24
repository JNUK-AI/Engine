#include <algorithm>
#include <gtest/gtest.h>
#include <orion/Assembly.h>

namespace orion::Tests {
namespace {
    const FieldKey west { "west", "position" }; ///< Direct point.
    const FieldKey east { "east", "position" }; ///< Second direct point.
    const FieldKey route { "main", "route" }; ///< Inferred geometry.
    const FieldKey cover { "main", "cover" }; ///< Assumed depth in metres.
    const ServiceKey home { "home", "water" }; ///< Known zero demand.
    const ServiceKey shop { "shop", "water" }; ///< Unknown demand.

    /// @brief Pin the two fixture studies.
    /// @details Independent pins are never taken from the candidate.
    /// @return Local metric policy.
    AssemblyPolicy rules()
    {
        AssemblyPolicy p;
        p.frame = "local";
        p.units = "m/uL";
        p.version = "assembly/1";
        p.generation.expected = { 1, "test/1", 42, generationDigest("policy"), { { "survey", generationDigest("points") }, { "design", generationDigest("paths") } } };
        p.generation.fields = { { "position", { FieldKind::Geometry, "m" } }, { "route", { FieldKind::Geometry, "m" } }, { "cover", { FieldKind::Number, "m" } }, { "level", { FieldKind::Number, "m" } } };
        p.studies = { { "survey", { "points/1", { }, true } }, { "design", { "pipes/1", { "survey" } } } };
        return p;
    }

    /// @brief Build a fictional survey and a separately authored connection.
    /// @details The same consumer has an excluded drainage service.
    /// @return Editable study fragments.
    AssemblyPlan example()
    {
        AssemblyStudy a, b;
        a.key = "survey";
        b.key = "design";
        a.bytes = "points";
        b.bytes = "paths";
        a.schema = "points/1";
        b.schema = "pipes/1";
        a.frame = b.frame = "local";
        a.units = b.units = "m/uL";
        a.version = b.version = "assembly/1";
        b.parents["survey"] = generationDigest(a.bytes);
        a.observations = { { west, "survey", "A", GeometryPath { { -2, 0, 0 } }, "m" }, { east, "survey", "B", GeometryPath { { 2, 0, 0 } }, "m" } };
        b.ports["west"] = { { "water", 10, 20 }, false, true };
        b.ports["east"] = { { "water", 0, 20 }, true, false };
        b.fields[cover] = { 1., "m", EvidenceClass::Assumed, "depth/1" };
        b.fields[route] = { GeometryPath { { -2, 0, 0 }, { 2, 0, 0 } }, "m", EvidenceClass::Inferred, "route/1", { west, east, cover } };
        b.joins["main"] = { "west", "east" };
        b.decisions = { { home, Disposition::Commissioned, "east", "" }, { shop, Disposition::Unresolved, "", "no lateral" }, { { "home", "drain" }, Disposition::Excluded, "", "outside" } };
        return { { a, b }, { { home, 0 }, { shop, std::nullopt }, { { "home", "drain" }, 9 } } };
    }

    /// @brief Publish a single fixture.
    /// @details Validation failures propagate to the test.
    /// @param plan Synthetic inputs.
    /// @param policy Independent pins.
    /// @return Retained candidate.
    AssemblySnapshot build(AssemblyPlan plan, const AssemblyPolicy& policy = rules())
    {
        AssemblyStore store;
        store.publish(std::move(plan), policy);
        return store.current();
    }

    /// @brief Reject stale or cyclic study ancestry.
    /// @details Restore the original DAG after each fault.
    TEST(StudyClosure, Pins)
    {
        AssemblyPlan p = example();
        p.studies[1].parents.clear();
        EXPECT_THROW(build(p), std::invalid_argument);
        p.studies[1].parents["survey"] = generationDigest("stale");
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        p.studies[0].bytes += "!";
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        p.studies.push_back(p.studies.front());
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        AssemblyPolicy policy = rules();
        policy.studies["survey"].parents.insert("design");
        p.studies[0].parents["design"] = generationDigest("paths");
        EXPECT_THROW(build(p, policy), std::invalid_argument);
        p.studies.pop_back();
        EXPECT_THROW(build(p, policy), std::invalid_argument);
        EXPECT_NO_THROW(build(example()));
    }

    /// @brief Require compatible input metadata.
    /// @details A private ancestor must be both declared and approved.
    TEST(StudyCompatibility, Context)
    {
        for (std::string AssemblyStudy::* field : { &AssemblyStudy::schema, &AssemblyStudy::frame, &AssemblyStudy::version, &AssemblyStudy::units }) {
            AssemblyPlan p = example();
            p.studies[1].*field = "other";
            EXPECT_THROW(build(p), std::invalid_argument);
        }
        AssemblyPolicy policy = rules();
        policy.studies["survey"].privateInput = true;
        AssemblyPlan p = example();
        EXPECT_THROW(build(p, policy), std::invalid_argument);
        p.studies[0].privateInput = true;
        EXPECT_THROW(build(p, policy), std::invalid_argument);
        policy.allowPrivate = true;
        EXPECT_TRUE(build(p, policy)->privateInput);
    }

    /// @brief Test bounded collision remapping.
    /// @details Two distinct ports can have equal coordinates.
    TEST(SemanticBindings, Exhaustion)
    {
        AssemblyPolicy policy = rules();
        policy.highest = 4;
        policy.generation.reserved = { 1 };
        AssemblyPlan p = example();
        p.studies[1].ports["other"] = { { "water" } };
        p.studies[1].fields[{ "other", "position" }] = { GeometryPath { { 2, 0, 0 } }, "m", EvidenceClass::Derived, "copy/1", { east } };
        EXPECT_THROW(build(p, policy), std::invalid_argument);
        policy.highest = 5;
        AssemblySnapshot result = build(p, policy);
        std::set<Id> ids = { 1 };
        for (const auto& [key, binding] : result->bindings) {
            EXPECT_TRUE(ids.insert(binding.id).second);
            EXPECT_EQ(binding.id, result->evidence->ids.at(key));
        }
        EXPECT_EQ(ids.size(), 5u);
        std::ranges::reverse(p.studies);
        EXPECT_EQ(build(p, policy)->bytes, result->bytes);
    }

    /// @brief Preserve a previous assembly on failure.
    /// @details Input permutation is immaterial and changed decisions affect bytes.
    TEST(AssemblyReplay, Atomic)
    {
        AssemblyStore store;
        AssemblyPlan p = example();
        store.publish(p, rules());
        AssemblySnapshot opening = store.current();
        std::ranges::reverse(p.studies);
        std::ranges::reverse(p.studies.front().decisions);
        std::ranges::reverse(p.studies.front().fields.at(route).parents);
        EXPECT_EQ(build(p)->bytes, opening->bytes);
        p.studies.front().decisions.front().reason = "changed";
        EXPECT_NE(build(p)->digest, opening->digest);
        p.studies.clear();
        EXPECT_THROW(store.publish(p, rules()), std::invalid_argument);
        EXPECT_EQ(store.current(), opening);
        store.publish(example(), rules());
        EXPECT_EQ(store.current()->digest, opening->digest);
    }

    /// @brief Isolate direct source observations from design estimates.
    /// @details Conflicting values remain independently inspectable.
    TEST(FieldComposition, Conflicts)
    {
        AssemblyPlan p = example();
        FieldKey level { "west", "level" };
        p.studies[1].observations.push_back({ level, "design", "meter", 1., "m" });
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        p.studies[0].observations.push_back({ level, "survey", "first", 1., "m" });
        p.studies[0].observations.push_back({ level, "survey", "second", 2., "m" });
        AssemblySnapshot result = build(p);
        EXPECT_TRUE(result->evidence->review.contains(level));
        EXPECT_EQ(result->evidence->plan.observations.size(), 4u);
        EXPECT_FALSE(result->evidence->plan.fields.at(level).basis);
        p.studies[1].fields[level] = { 1., "m", EvidenceClass::Surveyed };
        EXPECT_THROW(build(p), std::invalid_argument);
    }

    /// @brief Preserve field-level ancestry across studies.
    /// @details Unknown and duplicate inputs cannot support a selected route.
    TEST(AssemblyLineage, Parents)
    {
        AssemblyPlan p = example();
        AssemblySnapshot result = build(p);
        EXPECT_EQ(result->evidence->plan.fields.at(west).basis, EvidenceClass::Surveyed);
        EXPECT_EQ(result->evidence->plan.fields.at(route).basis, EvidenceClass::Inferred);
        EXPECT_TRUE(result->evidence->ancestors(route).contains(cover));
        p.studies[0].fields[cover] = p.studies[1].fields.at(cover);
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        p.studies[1].fields[cover] = { };
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        p.studies[1].fields[route].basis = EvidenceClass::Surveyed;
        EXPECT_THROW(build(p), std::invalid_argument);
    }

    /// @brief Reject incompatible joins and retain independent crossings.
    /// @details A crossing is not a junction.
    TEST(InterfaceJoins, Direction)
    {
        AssemblyPlan p = example();
        AssemblyStudy& design = p.studies[1];
        design.joins["main"].reversible = true;
        EXPECT_THROW(build(p), std::invalid_argument);
        design.joins["main"].reversible = false;
        design.ports["west"].outlet = false;
        EXPECT_THROW(build(p), std::invalid_argument);
        design.ports["west"].outlet = true;
        design.ports["west"].inlet = true;
        design.ports["east"].outlet = true;
        design.joins["main"].reversible = true;
        AssemblySnapshot initial = build(p);
        std::swap(design.joins["main"].from, design.joins["main"].to);
        std::ranges::reverse(std::get<GeometryPath>(design.fields.at(route).value));
        EXPECT_EQ(build(p)->bytes, initial->bytes);
        design.ports["south"] = { { "water" } };
        design.ports["north"] = { { "water" } };
        design.fields[{ "south", "position" }] = { GeometryPath { { 0, 0, 1 } }, "m", EvidenceClass::Assumed, "grid/1" };
        design.fields[{ "north", "position" }] = { GeometryPath { { 0, 0, -1 } }, "m", EvidenceClass::Assumed, "grid/1" };
        design.fields[{ "cross", "route" }] = { GeometryPath { { 0, 0, 1 }, { 0, 0, -1 } }, "m", EvidenceClass::Inferred, "path/1", { { "south", "position" }, { "north", "position" } } };
        design.joins["cross"] = { "south", "north" };
        EXPECT_EQ(build(p)->evidence->graph.nodes.size(), 4u);
        design.joins["cross"].to = "east";
        EXPECT_THROW(build(p), std::invalid_argument);
    }

    /// @brief Allow explicit treatment interfaces only.
    /// @details A converter is a binding, never an ordinary pipe.
    TEST(ConversionInterfaces, Recipe)
    {
        AssemblyPlan p = example();
        AssemblyPolicy policy = rules();
        AssemblyStudy& design = p.studies[1];
        design.ports["west"].port.fluid = "raw";
        EXPECT_THROW(build(p), std::invalid_argument);
        design.joins["main"].recipe = "treat";
        EXPECT_THROW(build(p), std::invalid_argument);
        policy.recipes["treat"] = { "water", "raw" };
        EXPECT_THROW(build(p, policy), std::invalid_argument);
        policy.recipes["treat"] = { "raw", "water" };
        AssemblySnapshot result = build(p, policy);
        EXPECT_TRUE(result->evidence->graph.links.empty());
        EXPECT_EQ(result->bindings.at("main").kind, AssemblyKind::Converter);
        design.joins["main"].reversible = true;
        EXPECT_THROW(build(p, policy), std::invalid_argument);
    }

    /// @brief Match the requested service register exactly.
    /// @details Explicit reasons survive successful classification.
    TEST(AssemblyInventory, Partition)
    {
        AssemblyPlan p = example();
        EXPECT_EQ(build(p)->decisions.at(shop).reason, "no lateral");
        p.studies[1].decisions.pop_back();
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        p.studies[1].decisions.back().key = home;
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        p.studies[1].decisions.back().key.consumer = "other";
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        p.studies[1].decisions[1].reason.clear();
        EXPECT_THROW(build(p), std::invalid_argument);
        p = example();
        p.studies[1].decisions.front().port = "missing";
        EXPECT_THROW(build(p), std::invalid_argument);
    }

    /// @brief Retain unknowns separately from measured zero.
    /// @details Reject one unit beyond the signed range.
    TEST(AssemblyQuantities, Bounds)
    {
        AssemblyPlan p = example();
        AssemblySnapshot run = build(p);
        EXPECT_EQ(run->totals.at({ "water", Disposition::Commissioned }).unknown, 0u);
        EXPECT_EQ(run->totals.at({ "water", Disposition::Unresolved }).unknown, 1u);
        p.requests[home] = std::numeric_limits<Microlitres>::max();
        p.requests[shop] = 1;
        EXPECT_THROW(build(p), std::overflow_error);
        p.requests[shop] = 0;
        EXPECT_NO_THROW(build(p));
        p.requests[shop] = -1;
        EXPECT_THROW(build(p), std::invalid_argument);
    }
}

}
