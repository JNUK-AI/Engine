#include <engine/Project.h>
#include <filesystem>
#include <gtest/gtest.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

/// @file
/// @brief Run both executables against a disposable project.
using namespace Engine;

namespace {
/// @brief Launch a program for integration checks.
/// @details Passes literal arguments to the executable and waits for the child without shell expansion.
/// @param binary Executable path.
/// @param flag Command-line mode.
/// @param path Project or test argument.
/// @param samples Optional MSAA argument placed before the mode flag.
/// @return Child exit code or negative one on launch, wait or abnormal exit failure.
int run(std::string binary, std::string flag, std::string path, std::string samples = { })
{
    std::string option = "--msaa";
    std::vector<char*> args { binary.data() };
    if (!samples.empty())
        args.insert(args.end(), { option.data(), samples.data() });
    args.insert(args.end(), { flag.data(), path.data(), nullptr });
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
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("engine-smoke-" + std::to_string(getpid()) + ".world");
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
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("engine-msaa-" + std::to_string(getpid()) + ".world");
    EXPECT_EQ(run(EDITOR_PATH, "--smoke", path, "4x"), 2);
    EXPECT_FALSE(std::filesystem::exists(path));
    EXPECT_EQ(run(EDITOR_PATH, "--smoke", path, "2"), 0);
    EXPECT_TRUE(std::filesystem::remove(path));
}

/// @brief Check standalone project startup.
/// @details Runs a saved project and verifies a failed launch after removing the file.
TEST(Standalone, OpenProjectAndRejectMissingFile)
{
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("engine-player-" + std::to_string(getpid()) + ".world");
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

/// @brief Check geometry repair and reporting during offline import.
/// @details Exit code 77 indicates missing optional geographic packages.
TEST(GeometryValidation, RepairsAndReview)
{
    int status = run(PYTHON_PATH, "-B", VALIDATION_FIXTURE);
    if (status == 77)
        GTEST_SKIP() << "Install the optional geometry dependencies";
    EXPECT_EQ(status, 0);
}
