#include <algorithm>
#include <fstream>
#include <gtest/gtest.h>
#include <orion/Generation.h>
#include <type_traits>
#include <unistd.h>

namespace orion::Tests {

namespace {
const FieldKey position { "west", "position" }; ///< Observed endpoint key.
const FieldKey rating { "west", "rating" }; ///< Measured rating key.
const FieldKey depth { "pipe", "depth" }; ///< Assumed cover key.
const FieldKey route { "pipe", "route" }; ///< Inferred path key.
const FieldKey label { "west", "label" }; ///< Optional text key.
const FieldKey height { "pipe", "height" }; ///< Derived elevation key.
const glm::dvec3 west { -25, 7, 18 }; ///< First endpoint in metres.
const glm::dvec3 east { 4, 2, 29 }; ///< Second endpoint in metres.
const glm::dvec3 bend { -8, 4, 20 }; ///< Interior point in metres.

/// @brief Describe an independently pinned survey and project field schema.
/// @details Use small synthetic coordinates and two distinct source products.
/// @return Expected context for both compilation and reload.
GenerationPolicy policy()
{
    GenerationPolicy result;
    result.expected = { 1, "tool/2", 42, generationDigest("defaults"),
        { { "A", generationDigest("survey A") }, { "B", generationDigest("survey B") } } };
    result.fields   = { { "position", { FieldKind::Geometry, "m" } }, { "route", { FieldKind::Geometry, "m" } },
        { "rating", { FieldKind::Number, "L/s", 0, 10 } }, { "depth", { FieldKind::Number, "m", 0, 100 } },
        { "height", { FieldKind::Number, "m", -50, 50 } }, { "label", { FieldKind::Text, "1" } } };
    return result;
}

/// @brief Construct a small generation candidate.
/// @details Mix observed endpoints, an assumed depth and a generated route.
/// @return Editable candidate with a known zero and an unknown label.
GenerationPlan fixture()
{
    GenerationPlan plan;
    plan.manifest       = policy().expected;
    plan.observations   = { { position, "A", "site/a", GeometryPath { west }, "m" },
        { { "east", "position" }, "B", "site/b", GeometryPath { east }, "m" }, { rating, "A", "site/a", 0.0, "L/s" } };
    plan.fields[depth]  = { 2.0, "m", EvidenceClass::Assumed, "cover/default" };
    plan.fields[route]  = { GeometryPath { west, bend, east }, "m", EvidenceClass::Inferred, "corridor/1",
        { position, { "east", "position" }, depth } };
    plan.fields[height] = { 5.0, "m", EvidenceClass::Derived, "subtract/1", { route, depth } };
    plan.fields[label]  = { };
    plan.ports          = { { "west", { "supply", 10, 20 } }, { "east", { "supply", 0, 20 } } };
    plan.pipes          = { { "pipe", { "west", "east", true } } };
    return plan;
}

/// @brief Compile an isolated candidate.
/// @details No file is written.
/// @param plan Candidate by value.
/// @return Retained immutable run.
GenerationSnapshot compilePlan(GenerationPlan plan)
{
    GenerationStore store;
    store.publish(std::move(plan), policy());
    return store.current();
}

/// @brief Keep generation file tests outside the checkout.
/// @details A unique directory is removed on scope exit.
struct Files {
    std::filesystem::path root; ///< Owned temporary directory.
    /// @brief Create a test directory.
    /// @details Fail on collision or a missing temporary volume.
    Files()
    {
        std::string name = (std::filesystem::temp_directory_path() / "orion-generation-XXXXXX").string();
        if (!static_cast<bool>(mkdtemp(name.data())))
            throw std::runtime_error("Cannot create test directory");
        root = name;
    }
    /// @brief Remove test files.
    /// @details Suppress cleanup errors while unwinding.
    ~Files()
    {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }

    /// @brief Disable copy construction.
    /// @details Only the creating fixture may remove its temporary directory.
    /// @param other Source object.
    Files(const Files& other) = delete;
    /// @brief Disable copy assignment.
    /// @details Only the creating fixture may remove its temporary directory.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    Files& operator=(const Files& other) = delete;
    /// @brief Disable move construction.
    /// @details Only the creating fixture may remove its temporary directory.
    /// @param other Source object.
    Files(Files&& other) = delete;
    /// @brief Disable move assignment.
    /// @details Only the creating fixture may remove its temporary directory.
    /// @param other Source object.
    /// @return No result because assignment is deleted.
    Files& operator=(Files&& other) = delete;
};
static_assert(!std::is_copy_constructible_v<Files> && !std::is_move_constructible_v<Files>);
}

/// @brief Require support for each individual claim.
/// @details Unknown and measured zero remain distinguishable.
TEST(AttributeBasis, Support)
{
    GenerationPlan plan    = fixture();
    GenerationSnapshot run = compilePlan(plan);
    EXPECT_EQ(run->plan.fields.at(rating).basis, EvidenceClass::Surveyed);
    EXPECT_EQ(std::get<double>(run->plan.fields.at(rating).value), 0);
    EXPECT_FALSE(run->plan.fields.at(label).basis);
    plan.fields[label] = { std::string("pump"), "1", EvidenceClass::Surveyed };
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan.fields[label] = { std::string("pump"), "1", EvidenceClass::Assumed };
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan.fields[label].method = "profile/role";
    EXPECT_NO_THROW(compilePlan(plan));
    plan.fields[route].method.clear();
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
}

/// @brief Reject incomplete derivations.
/// @details A diamond exposes each estimated ancestor once.
TEST(LineageClosure, Parents)
{
    GenerationPlan plan    = fixture();
    GenerationSnapshot run = compilePlan(plan);
    EXPECT_EQ(run->ancestors(height), (std::set<FieldKey> { position, { "east", "position" }, depth, route }));
    for (const FieldKey& parent : std::vector<FieldKey> { height, depth, label, { "absent", "x" } }) {
        plan.fields[route].parents.push_back(parent);
        EXPECT_THROW(compilePlan(plan), std::invalid_argument);
        plan.fields[route].parents.pop_back();
    }
    EXPECT_NO_THROW(compilePlan(plan));
    EXPECT_THROW(run->ancestors({ "missing", "x" }), std::out_of_range);
}

/// @brief Keep competing observations pending explicit resolution.
/// @details Original coordinates and unrelated values survive review.
TEST(ObservationRetention, Alternatives)
{
    GenerationPlan plan = fixture();
    plan.observations.push_back({ rating, "B", "meter", 3.0, "L/s" });
    GenerationSnapshot run = compilePlan(plan);
    EXPECT_TRUE(run->review.contains(rating));
    EXPECT_FALSE(run->plan.fields.at(rating).basis);
    EXPECT_EQ(run->plan.observations.size(), 4u);
    std::ranges::reverse(plan.observations);
    EXPECT_EQ(compilePlan(plan)->outputDigest, run->outputDigest);
    plan.fields[rating]         = { 3.0, "L/s", EvidenceClass::Surveyed };
    GenerationSnapshot resolved = compilePlan(plan);
    EXPECT_TRUE(resolved->review.empty());
    EXPECT_EQ(std::get<GeometryPath>(resolved->plan.fields.at(position).value).front(), west);
    plan.fields[rating].value = 2.0;
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan.fields.erase(rating);
    EXPECT_TRUE(compilePlan(plan)->review.contains(rating));
}

/// @brief Validate declared types, units and bounds.
/// @details Invalid competing observations cannot hide behind a selected value.
TEST(GenerationMeasures, Dimensions)
{
    GenerationPlan plan            = fixture();
    plan.observations.back().value = 10.0;
    EXPECT_NO_THROW(compilePlan(plan));
    for (double invalid :
        { -1., 11., std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN() }) {
        plan.observations.back().value = invalid;
        EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    }
    plan                     = fixture();
    plan.fields[depth].units = "ft";
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan                     = fixture();
    plan.fields[depth].value = std::string("two");
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan                                                  = fixture();
    std::get<GeometryPath>(plan.fields[route].value)[1].y = std::numeric_limits<double>::infinity();
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
}

/// @brief Keep generated IDs independent of ordering and local reservations.
/// @details Adding a third port cannot renumber the original pair.
TEST(GenerationIdentity, Collision)
{
    GenerationPlan plan         = fixture();
    GenerationSnapshot original = compilePlan(plan);
    plan.ports["branch"]        = { "supply", 0, 10 };
    plan.observations.push_back({ { "branch", "position" }, "A", "site/c", GeometryPath { bend }, "m" });
    GenerationPolicy limits = policy();
    limits.reserved.insert(original->ids.at("pipe"));
    GenerationStore store;
    EXPECT_THROW(store.publish(plan, limits), std::invalid_argument);
    store.publish(plan, policy());
    for (const auto& [key, id] : original->ids)
        EXPECT_EQ(store.current()->ids.at(key), id);
}

/// @brief Canonicalise only direction-independent generated routes.
/// @details Compare complete encoded bytes after changing enumeration and orientation.
TEST(StableGeneration, Canonical)
{
    GenerationPlan plan         = fixture();
    GenerationSnapshot original = compilePlan(plan);
    std::ranges::reverse(plan.observations);
    std::ranges::reverse(plan.fields[route].parents);
    std::ranges::reverse(std::get<GeometryPath>(plan.fields[route].value));
    plan.pipes["pipe"] = { "east", "west", true };
    EXPECT_EQ(compilePlan(plan)->bytes, original->bytes);
    plan.pipes["pipe"].reversible = false;
    GenerationSnapshot directed   = compilePlan(plan);
    EXPECT_NE(directed->bytes, original->bytes);
    EXPECT_EQ(directed->graph.links.front().from, directed->ids.at("east"));
}

/// @brief Compare the expected inputs and check complete output bytes.
/// @details Corrupt metadata and file contents separately before a valid retry.
TEST(GenerationManifest, RoundTrip)
{
    Files files;
    std::filesystem::path path = files.root / "bundle";
    GenerationStore store;
    store.publish(fixture(), policy(), path);
    GenerationSnapshot saved         = store.current();
    GenerationPolicy stale           = policy();
    stale.expected.inputDigests["A"] = generationDigest("changed");
    EXPECT_THROW(store.load(path, stale), std::invalid_argument);
    GenerationPlan bad  = fixture();
    bad.manifest.schema = 2;
    stale.expected      = bad.manifest;
    EXPECT_THROW(store.publish(bad, stale), std::invalid_argument);
    for (const std::string& bytes : { saved->bytes.substr(0, saved->bytes.size() / 2), saved->bytes + "junk",
             std::string("x") + saved->bytes.substr(1) }) {
        std::ofstream(path, std::ios::binary) << bytes;
        EXPECT_THROW(store.load(path, policy()), std::invalid_argument);
        EXPECT_EQ(store.current(), saved);
    }
    std::ofstream(path, std::ios::binary) << saved->bytes;
    GenerationStore restored;
    restored.load(path, policy());
    EXPECT_EQ(restored.current()->bytes, saved->bytes);
}

/// @brief Validate graph and field references as one candidate.
/// @details A routed link retains its intermediate world point.
TEST(GeneratedTopology, Graph)
{
    GenerationPlan plan    = fixture();
    GenerationSnapshot run = compilePlan(plan);
    UtilityNetwork network(run->graph);
    EXPECT_EQ(network.link(run->ids.at("pipe")).bends, GeometryPath { bend });
    plan.pipes["pipe"].from = "unknown";
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan                       = fixture();
    plan.ports["west"].service = "other";
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan                       = fixture();
    plan.ports["west"].initial = 21;
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan                                                     = fixture();
    std::get<GeometryPath>(plan.fields[route].value).front() = bend;
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan = fixture();
    plan.observations.push_back({ position, "B", "other", GeometryPath { bend }, "m" });
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
}

/// @brief Replace the file and live snapshot only after complete validation.
/// @details Keep old report handles independent of later runs.
TEST(CandidatePublication, Rollback)
{
    Files files;
    GenerationStore store;
    GenerationPlan plan = fixture();
    plan.observations.push_back({ rating, "B", "meter", 3.0, "L/s" });
    std::filesystem::path path = files.root / "valid";
    store.publish(plan, policy(), path);
    GenerationSnapshot prior = store.current();
    EXPECT_THROW(store.publish(fixture(), policy(), files.root), std::runtime_error);
    EXPECT_EQ(store.current(), prior);
    plan.ports.clear();
    EXPECT_THROW(store.publish(plan, policy(), path), std::invalid_argument);
    EXPECT_EQ(store.current(), prior);
    GenerationStore other;
    other.load(path, policy());
    EXPECT_EQ(other.current()->bytes, prior->bytes);
    store.publish(fixture(), policy(), path);
    EXPECT_TRUE(store.current()->review.empty());
    EXPECT_TRUE(prior->review.contains(rating));
    EXPECT_EQ(other.current()->graph.nodes.size(), 2u);
}

/// @brief Keep original path order when building a reversible pipe.
/// @details The canonical graph and surveyed record can have opposite traversal.
TEST(ObservationRetention, OriginalGeometry)
{
    GenerationPlan plan = fixture();
    plan.fields.erase(route);
    GeometryPath surveyed { west, bend, east };
    plan.observations.push_back({ route, "A", "line/1", surveyed, "m" });
    GenerationSnapshot run = compilePlan(plan);
    EXPECT_EQ(std::get<GeometryPath>(run->plan.fields.at(route).value), surveyed);
    EXPECT_EQ(run->graph.links.front().from, run->ids.at("east"));
    plan.observations.push_back(plan.observations.back());
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    plan.observations.back().dataset = "undeclared";
    EXPECT_THROW(compilePlan(plan), std::invalid_argument);
}

/// @brief Require a version for hypotheses and calculations.
/// @details A plain name cannot identify which generation method was used.
TEST(AttributeBasis, VersionedRules)
{
    GenerationPlan plan = fixture();
    for (const std::string method : { "corridor", "/v2", "corridor/" }) {
        plan.fields[route].method = method;
        EXPECT_THROW(compilePlan(plan), std::invalid_argument);
    }
    plan.fields[route].method = "corridor/v2";
    EXPECT_NO_THROW(compilePlan(plan));
}

/// @brief Reject malformed records even with a matching payload digest.
/// @details A retained good run survives truncation, extra records and invalid numbers.
TEST(GenerationManifest, MalformedPayload)
{
    Files files;
    GenerationStore store;
    GenerationPlan plan = fixture();
    plan.fields[label]  = { std::string("valve \"A\"\nlevel 2"), "1", EvidenceClass::Assumed, "label/default" };

    const std::filesystem::path path = files.root / "bundle";
    store.publish(plan, policy(), path);
    store.load(path, policy());
    GenerationSnapshot prior = store.current();
    std::string payload      = prior->bytes.substr(prior->bytes.find('\n') + 1);
    EXPECT_EQ(std::get<std::string>(prior->plan.fields.at(label).value), "valve \"A\"\nlevel 2");
    size_t begin = payload.find("number 0");
    ASSERT_NE(begin, std::string::npos);
    for (const std::string& bad : { payload.substr(0, begin + 6), payload + "extra",
             std::string(payload).replace(begin, 8, "number nan"), std::string(payload).replace(0, 1, "2") }) {
        std::ofstream(path, std::ios::binary) << "ORION-GENERATION " << generationDigest(bad) << '\n' << bad;
        EXPECT_THROW(store.load(path, policy()), std::invalid_argument);
        EXPECT_EQ(store.current(), prior);
    }
}

}
