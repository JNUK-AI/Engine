#include <filesystem>
#include <gtest/gtest.h>
#include <orion/Project.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

/// @file
/// @brief Run both executables against a disposable project.

namespace orion::Tests {

namespace {
    /// @brief Launch a program for integration checks.
    /// @details Passes literal arguments to the executable and waits for the child without shell expansion.
    /// @param binary Executable path.
    /// @param flag Command-line mode.
    /// @param path Project or test argument.
    /// @param samples Optional MSAA argument placed before the mode flag.
    /// @param suite Optional Python test class to select after the script path.
    /// @return Child exit code or negative one on launch, wait or abnormal exit failure.
    int run(std::string binary, std::string flag, std::string path, std::string samples = { }, std::string suite = { })
    {
        std::string option = "--msaa";
        std::vector<char*> args { binary.data() };
        if (!samples.empty())
            args.insert(args.end(), { option.data(), samples.data() });
        args.insert(args.end(), { flag.data(), path.data() });
        if (!suite.empty())
            args.push_back(suite.data());
        args.push_back(nullptr);
        pid_t pid;
        if (posix_spawn(&pid, binary.c_str(), nullptr, nullptr, args.data(), environ))
            return -1;
        int status;
        if (waitpid(pid, &status, 0) == pid && WIFEXITED(status))
            return WEXITSTATUS(status);
        return -1;
    }
}

/// @brief Exercise editor-to-player handoff.
/// @details Replays editing gestures, reloads the saved cube and presents the result in the player.
TEST(Interaction, CreatePlayPickDragUndoRedoSaveAndRun)
{
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("orion-smoke-" + std::to_string(getpid()) + ".world");
    ASSERT_EQ(run(EDITOR_PATH, "--smoke", path), 0);
    World world = loadProject(path, Registry());
    EXPECT_EQ(run(PLAYER_PATH, "--smoke", path), 0);
    std::filesystem::remove(path);
    ASSERT_EQ(world.entities().size(), 1u);
    EXPECT_GT(glm::length(world.entities().begin()->second.transform.position), .01f);
    ASSERT_TRUE(world.entities().begin()->second.surface);
    EXPECT_EQ(world.entities().begin()->second.surface->key, "Cube");
}

/// @brief Exercise explicit sample selection in the editor.
/// @details Reject a malformed count before creating a project and pick and drag at two samples.
TEST(Interaction, SelectMultisamplingAtLaunch)
{
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("orion-msaa-" + std::to_string(getpid()) + ".world");
    EXPECT_EQ(run(EDITOR_PATH, "--smoke", path, "4x"), 2);
    EXPECT_FALSE(std::filesystem::exists(path));
    EXPECT_EQ(run(EDITOR_PATH, "--smoke", path, "2"), 0);
    EXPECT_TRUE(std::filesystem::remove(path));
}

/// @brief Check standalone project startup.
/// @details Runs a saved project and verifies a failed launch after removing the file.
TEST(Standalone, OpenProjectAndRejectMissingFile)
{
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("orion-player-" + std::to_string(getpid()) + ".world");
    World world;
    Id id = world.create("Mesh");
    world.at(id).surface = Registry().surface("Cube");
    world.at(id).scripts.push_back({ "Spin", { { "Degrees per second", 60 } } });
    saveProject(path, world);
    EXPECT_EQ(run(PLAYER_PATH, "--smoke", path), 0);
    EXPECT_EQ(run(PLAYER_PATH, "--smoke", path, "8"), 0);
    EXPECT_EQ(run(PLAYER_PATH, "--smoke", path, "3"), 2);
    std::filesystem::remove(path);
    EXPECT_EQ(run(PLAYER_PATH, "--smoke", path), 1);
}

/// @brief Check launcher argument validation.
/// @details Two project paths must produce a usage error before the client starts.
TEST(ModelLaunch, RejectsMultipleProjectsBeforeStartingTheClient)
{
    EXPECT_EQ(run(LAUNCHER_PATH, "first.world", "second.world"), 2);
}

/// @brief Check all first-party Python roots against the Vanguard limits.
/// @details Run Vanguard independently of C++ analysis so failures identify the Python gate.
TEST(SourceChecks, VerificationPythonMeetsVanguardLimits)
{
    EXPECT_EQ(run(VANGUARD_PATH, "code-standards", ORION_ROOT, { }, "--config=" ORION_ROOT "/tests/VerificationTools.toml"), 0);
}

/// @brief Require complete contracts in the default build.
/// @details Rebuilds a disposable project after removing type, parameter and return documentation.
TEST(SourceChecks, RejectsIncompleteDocumentation)
{
    EXPECT_EQ(run(CMAKE_PATH, "-DCASE=docs", "-P" SOURCE_FIXTURE), 0);
}

/// @brief Check deduction rules in a newly added source.
/// @details Exercises permitted declarations, invalid uses and a subsequent repair in the same build tree.
TEST(SourceChecks, RejectsAmbiguousAutoAndAcceptsRepairs)
{
    EXPECT_EQ(run(CMAKE_PATH, "-DCASE=auto", "-P" SOURCE_FIXTURE), 0);
}

/// @brief Exercise the optional offline terrain importer.
/// @details Run synthetic fixtures with the configured Python interpreter.
/// Exit code 77 indicates that optional geographic packages are absent.
TEST(TerrainImport, MosaicAndRoadGrades)
{
    int status = run(PYTHON_PATH, "-B", TERRAIN_FIXTURE);
    if (status == 77)
        GTEST_SKIP() << "Install the optional terrain dependencies";
    EXPECT_EQ(status, 0);
}

/// @brief Exercise offline building, roof and vegetation preparation.
/// @details Run synthetic metre-grid fixtures without project survey inputs.
/// Exit code 77 indicates missing optional geographic packages.
TEST(FeatureImport, BuildingsAndVegetation)
{
    int status = run(PYTHON_PATH, "-B", FEATURE_FIXTURE);
    if (status == 77)
        GTEST_SKIP() << "Install the optional feature import dependencies";
    EXPECT_EQ(status, 0);
}

namespace {
    /// @brief Run the matching Python class for a geometry verification suite.
    /// @details An unknown class fails the test. Exit code 77 indicates missing
    /// optional geographic packages.
    void checkGeometry()
    {
        const testing::TestInfo* test = testing::UnitTest::GetInstance()->current_test_info();
        int status = run(PYTHON_PATH, "-B", VALIDATION_FIXTURE, { }, test->test_suite_name());
        if (status == 77)
            GTEST_SKIP() << "Install the optional geometry dependencies";
        EXPECT_EQ(status, 0);
    }
}

/// @brief Exercise TrafficCalming outside a project map.
/// @details Run the corresponding metric import fixtures.
TEST(TrafficCalming, Survey)
{
    checkGeometry();
}

/// @brief Exercise InformalCrossing outside a project map.
/// @details Run the corresponding metric import fixtures.
TEST(InformalCrossing, Survey)
{
    checkGeometry();
}

/// @brief Exercise CalmingValidation outside a project map.
/// @details Run the corresponding metric import fixtures.
TEST(CalmingValidation, Survey)
{
    checkGeometry();
}

/// @brief Verify BoundaryContext for generated boundaries.
/// @details Exercise the corresponding offline survey fixtures.
TEST(BoundaryContext, Survey)
{
    checkGeometry();
}

/// @brief Verify BoundaryAccess for generated boundaries.
/// @details Exercise the corresponding offline survey fixtures.
TEST(BoundaryAccess, Survey)
{
    checkGeometry();
}

/// @brief Verify BoundaryValidation for generated boundaries.
/// @details Exercise the corresponding offline survey fixtures.
TEST(BoundaryValidation, Survey)
{
    checkGeometry();
}

/// @brief Check CrossingInference independently of geographic inputs.
/// @details Execute the matching synthetic import cases.
TEST(CrossingInference, Survey)
{
    checkGeometry();
}

/// @brief Check CrossingLayout independently of geographic inputs.
/// @details Execute the matching synthetic import cases.
TEST(CrossingLayout, Survey)
{
    checkGeometry();
}

/// @brief Exercise ParcelNetwork on independent synthetic geometry.
/// @details Run the offline import fixture in the matching suite.
TEST(ParcelNetwork, Survey)
{
    checkGeometry();
}

/// @brief Exercise BoundaryEvidence on independent synthetic geometry.
/// @details Run the offline import fixture in the matching suite.
TEST(BoundaryEvidence, Survey)
{
    checkGeometry();
}

/// @brief Exercise BoundaryClearance on independent synthetic geometry.
/// @details Run the offline import fixture in the matching suite.
TEST(BoundaryClearance, Survey)
{
    checkGeometry();
}

/// @brief Check report contents after route rejection and successful recovery.
/// @details Exercise the R34 fixtures independently of other import stages.
TEST(GeometryValidation, Publication)
{
    checkGeometry();
}

/// @brief Check road control geometry.
/// @details Exercise R45 independently of traffic rules and survey data.
TEST(RoadControls, Approaches)
{
    checkGeometry();
}

/// @brief Exercise metric marking and furniture layout.
/// @details Run the R44 synthetic geometry cases through the import fixture.
TEST(RoadsideLayout, Placement)
{
    checkGeometry();
}

/// @brief Check mapped widths, shared approaches and asphalt extents at crossings.
/// @details Exercise the R36 fixtures independently of other import stages.
TEST(GeometrySections, WidthsAndEnds)
{
    checkGeometry();
}

/// @brief Detect all three threshold violations on a protected synthetic hill.
/// @details Exercise the R37 fixtures independently of other import stages.
TEST(GeometryProfiles, SurveyLimits)
{
    checkGeometry();
}

/// @brief Check climbs, descents, bank support, perimeter rounding and protected cells.
/// @details Exercise the R38 fixtures independently of other import stages.
TEST(GeometryGrades, GradingSafety)
{
    checkGeometry();
}

/// @brief Vary road width, wall height and exclusions beside a sloping road.
/// @details Exercise the R39 fixtures independently of other import stages.
TEST(GeometryWalls, RoadClearance)
{
    checkGeometry();
}

/// @brief Check steps, uncertain joins, malformed spans and sustained deck inclines.
/// @details Exercise the R40 fixtures independently of other import stages.
TEST(GeometryDecks, SurveyTies)
{
    checkGeometry();
}

/// @brief Check skew spans, lower road isolation, insufficient separation and survey edges.
/// @details Exercise the R41 fixtures independently of other import stages.
TEST(GeometryUnderpasses, LowerRoad)
{
    checkGeometry();
}

/// @brief Check polygon repair, cap coverage, passage protection, overlaps and foundation gaps.
/// @details Exercise the R42 fixtures independently of other import stages.
TEST(GeometryBuildings, TopologyAndSupport)
{
    checkGeometry();
}

/// @brief Check blocked, repeated, unsupported and unusually tall crown samples.
/// @details Exercise the R43 fixtures independently of other import stages.
TEST(GeometryTrees, CrownScreening)
{
    checkGeometry();
}

/// @brief Check roundabout entry geometry.
/// @details Exercise connected arm direction and paint fitting in metres.
TEST(RoundaboutEntries, Survey)
{
    checkGeometry();
}

/// @brief Check island sign geometry.
/// @details Exercise sign placement and export validation.
TEST(RoundaboutBoards, Survey)
{
    checkGeometry();
}

/// @brief Determine priority at ordinary road junctions.
/// @details Run the independent graph fixtures.
TEST(JunctionPriority, Survey)
{
    checkGeometry();
}

/// @brief Validate automatic give-way geometry.
/// @details Exercise placement, exclusion and invalid export cases.
TEST(JunctionYield, Survey)
{
    checkGeometry();
}

/// @brief Check FacilityLayout survey rules.
/// @details Run independent synthetic geometry fixtures.
TEST(FacilityLayout, Survey)
{
    checkGeometry();
}

/// @brief Check RecreationGeometry survey rules.
/// @details Run independent synthetic geometry fixtures.
TEST(RecreationGeometry, Survey)
{
    checkGeometry();
}

/// @brief Check AmenityPlacement survey rules.
/// @details Run independent synthetic geometry fixtures.
TEST(AmenityPlacement, Survey)
{
    checkGeometry();
}

/// @brief Exercise power network fitting on synthetic sites.
/// @details Run the offline geometry suite with optional survey packages.
TEST(PowerDistribution, Survey)
{
    checkGeometry();
}

/// @brief Check clipped transmission route selection.
/// @details Run the offline geometry suite with optional survey packages.
TEST(TransmissionScenery, Survey)
{
    checkGeometry();
}

}
