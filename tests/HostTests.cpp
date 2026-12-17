#include <engine/Project.h>
#include <filesystem>
#include <gtest/gtest.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

/** @file Run both executables against a disposable project. */
using namespace Engine;

namespace {
/// Start an actual binary. Never invoke a shell or depend on a shell quoting convention.
int run(std::string binary, std::string flag, std::string path)
{
    char* args[] = { binary.data(), flag.data(), path.data(), nullptr };
    pid_t pid;
    if (posix_spawn(&pid, binary.c_str(), nullptr, nullptr, args, environ))
        return -1;
    int status;
    if (waitpid(pid, &status, 0) == pid && WIFEXITED(status))
        return WEXITSTATUS(status);
    return -1;
}
}

TEST(Interaction, CreatePlayPickDragUndoRedoSaveAndRun)
{
    auto path = std::filesystem::temp_directory_path() / ("engine-smoke-" + std::to_string(getpid()) + ".world");
    ASSERT_EQ(run(EDITOR_PATH, "--smoke", path), 0);
    auto world = loadProject(path, Registry());
    EXPECT_EQ(run(PLAYER_PATH, "--smoke", path), 0);
    std::filesystem::remove(path);
    ASSERT_EQ(world.entities().size(), 1u);
    EXPECT_GT(glm::length(world.entities().begin()->second.transform.position), .01f);
    ASSERT_TRUE(world.entities().begin()->second.surface);
    EXPECT_EQ(world.entities().begin()->second.surface->key, "Cube");
}

TEST(Standalone, OpenProjectAndRejectMissingFile)
{
    auto path = std::filesystem::temp_directory_path() / ("engine-player-" + std::to_string(getpid()) + ".world");
    World world;
    auto id = world.create("Mesh");
    world.at(id).surface = Registry().surface("Cube");
    world.at(id).scripts.push_back({ "Spin", { { "Degrees per second", 60 } } });
    saveProject(path, world);
    EXPECT_EQ(run(PLAYER_PATH, "--smoke", path), 0);
    std::filesystem::remove(path);
    EXPECT_EQ(run(PLAYER_PATH, "--smoke", path), 1);
}

TEST(ModelLaunch, RejectsMultipleProjectsBeforeStartingTheClient)
{
    EXPECT_EQ(run(LAUNCHER_PATH, "first.world", "second.world"), 2);
}
