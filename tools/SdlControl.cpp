#include <SDL.h>
#include <SDL_opengl.h>
#include <cstdio>

/// @brief Exercise the SDL graphics driver in isolation.
/// @details Creates a hidden OpenGL context, reports its renderer and tears it down for comparison with
/// Orion.
/// @return Zero on success or one, two or three for video, window or context failure respectively.
int main()
{
    if (static_cast<bool>(SDL_Init(SDL_INIT_VIDEO)))
        return 1;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_Window* window = SDL_CreateWindow(
        "Test", 0, 0, 100, 100, static_cast<unsigned>(SDL_WINDOW_HIDDEN) | static_cast<unsigned>(SDL_WINDOW_OPENGL));
    if (!static_cast<bool>(window))
        return 2;
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!static_cast<bool>(context))
        return 3;
    std::fprintf(stderr, "Renderer: %s\n", glGetString(GL_RENDERER));
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
