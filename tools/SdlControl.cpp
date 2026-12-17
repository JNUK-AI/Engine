#include <SDL.h>
#include <SDL_opengl.h>
#include <cstdio>
/// Reproduce the driver's lifetime without linking anything from the engine.
int main()
{
    if (SDL_Init(SDL_INIT_VIDEO))
        return 1;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    auto window = SDL_CreateWindow("Test", 0, 0, 100, 100, SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL);
    if (!window)
        return 2;
    auto context = SDL_GL_CreateContext(window);
    if (!context)
        return 3;
    std::fprintf(stderr, "Renderer: %s\n", glGetString(GL_RENDERER));
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
