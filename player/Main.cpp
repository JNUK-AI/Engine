#include <chrono>
#include <engine/Desktop.h>
#include <engine/Project.h>
#include <engine/Renderer.h>
#include <iostream>

/// @brief Run a project in the standalone player.
/// @details Loads the registered project and presents its simulated view. Smoke mode exits after three
/// frames.
/// @param argc Argument count including the executable.
/// @param argv Command line with optional MSAA setting, optional smoke flag and project path.
/// @return Zero on success, one on failure or two for invalid usage.
int main(int argc, char** argv)
try {
    using namespace Engine;
    std::span<char*> arguments(argv + 1, argc - 1);
    std::optional<int> samples = Desktop::takeSamples(arguments);
    bool smoke = arguments.size() == 2 && std::string_view(arguments.front()) == "--smoke";
    if (!samples || (arguments.size() != 1 && !smoke)) {
        std::cerr << "Usage: player [--msaa 2|4|8] path.world\n";
        return 2;
    }
    Registry registry;
    registerProject(registry);
    Simulation simulation;
    simulation.play(loadProject(arguments.back(), registry), registry);
    Desktop desktop("Engine Player", smoke);
    Renderer renderer;
    renderer.setSamples(*samples);

    /// @brief Measure standalone frame intervals.
    /// @details Uses monotonic time for input sampling and simulation updates.
    using Clock = std::chrono::steady_clock;
    Clock::time_point last = Clock::now();
    for (unsigned frame = 0; !smoke || frame < 3; ++frame) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            desktop.handleEvent(event);
            if (event.type == SDL_QUIT || (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE))
                return 0;
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_SPACE && !event.key.repeat)
                simulation.pause(!simulation.paused());
            if (event.type == SDL_DROPFILE)
                SDL_free(event.drop.file);
        }
        Clock::time_point now = Clock::now();
        double seconds = smoke ? Step::seconds : std::chrono::duration<double>(now - last).count();
        simulation.advance(seconds, desktop.movement(), desktop.controls(seconds, registry, simulation));
        if (!simulation.world().sounds.empty())
            desktop.updateAmbience(simulation);
        last = now;
        glm::ivec2 size = desktop.size();
        int width = size.x;
        int height = size.y;
        if (width > 0 && height > 0) {
            renderer.render(extract(simulation.world(), { }), width, height);
            renderer.present(width, height);
            desktop.swap();
        } else
            SDL_Delay(30);
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
