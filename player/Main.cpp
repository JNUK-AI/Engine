#include <chrono>
#include <engine/Desktop.h>
#include <engine/Project.h>
#include <engine/Renderer.h>
#include <iostream>

/// Standalone host. A smoke run still loads and presents three real frames.
int main(int argc, char** argv)
try {
    using namespace Engine;
    bool smoke = argc == 3 && std::string_view(argv[1]) == "--smoke";
    if (argc != 2 && !smoke) {
        std::cerr << "Usage: player path.world\n";
        return 2;
    }
    Registry registry;
    registerProject(registry);
    Simulation simulation;
    simulation.play(loadProject(argv[argc - 1], registry), registry);
    Desktop desktop("Engine Player", smoke);
    Renderer renderer;
    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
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
        auto now = Clock::now();
        double seconds = smoke ? Step::seconds : std::chrono::duration<double>(now - last).count();
        simulation.advance(seconds, desktop.movement(), desktop.controls(seconds, registry, simulation));
        last = now;
        auto size = desktop.size();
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
