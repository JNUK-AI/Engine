#include <chrono>
#include <iostream>
#include <orion/Desktop.h>
#include <orion/Project.h>
#include <orion/Renderer.h>

namespace {
/// @brief Process pending player input before advancing the simulation.
/// @details Toggle pause on a fresh space press and release unused drop paths.
/// @param desktop Receives window and input events.
/// @param simulation Live simulation whose pause state can change.
/// @return False when the user closes the window or presses Escape.
bool processEvents(Orion::Desktop& desktop, Orion::Simulation& simulation)
{
    SDL_Event event;
    while (static_cast<bool>(SDL_PollEvent(&event))) {
        desktop.handleEvent(event);
        if ((event.type == SDL_QUIT) || ((event.type == SDL_KEYDOWN) && (event.key.keysym.sym == SDLK_ESCAPE)))
            return false;
        if ((event.type == SDL_KEYDOWN) && (event.key.keysym.sym == SDLK_SPACE) && !static_cast<bool>(event.key.repeat))
            simulation.pause(!simulation.paused());
        if (event.type == SDL_DROPFILE)
            SDL_free(event.drop.file);
    }
    return true;
}
}

/// @brief Run a project in the standalone player.
/// @details Loads the registered project and presents its simulated view. Smoke mode exits after three
/// frames.
/// @param argc Argument count including the executable.
/// @param argv Command line with optional MSAA setting, optional smoke flag and project path.
/// @return Zero on success, one on failure or two for invalid usage.
int main(int argc, char** argv)
try {
    std::span<char*> arguments(argv + 1, static_cast<unsigned long>(argc - 1));
    std::optional<int> samples = Orion::Desktop::takeSamples(arguments);
    bool smoke                 = (arguments.size() == 2) && (std::string_view(arguments.front()) == "--smoke");
    if (!samples || ((arguments.size() != 1) && !smoke)) {
        std::cerr << "Usage: player [--msaa 2|4|8] path.world\n";
        return 2;
    }
    Orion::Registry registry;
    registerProject(registry);
    Orion::Simulation simulation;
    simulation.play(loadProject(arguments.back(), registry), registry);
    Orion::Desktop desktop("Orion Player", smoke);
    Orion::Renderer renderer;
    renderer.setSamples(*samples);

    /// @brief Measure standalone frame intervals.
    /// @details Uses monotonic time for input sampling and simulation updates.
    using Clock            = std::chrono::steady_clock;
    Clock::time_point last = Clock::now();
    for (unsigned frame = 0; !smoke || (frame < 3); ++frame) {
        if (!processEvents(desktop, simulation))
            return 0;
        Clock::time_point now = Clock::now();
        double seconds        = smoke ? Orion::Step::seconds : std::chrono::duration<double>(now - last).count();
        simulation.advance(seconds, desktop.movement(), desktop.controls(seconds, registry, simulation));
        if (!simulation.world().sounds.empty())
            desktop.updateAmbience(simulation);
        last            = now;
        glm::ivec2 size = desktop.size();
        int width       = size.x;
        int height      = size.y;
        if ((width > 0) && (height > 0)) {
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
