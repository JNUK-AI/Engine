#include <SDL_opengl.h>
#include <engine/Desktop.h>
#include <iostream>
#include <stdexcept>

namespace Engine {
Desktop::Desktop(const char* title, bool hidden)
{
    if (SDL_Init(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    auto flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (hidden)
        flags |= SDL_WINDOW_HIDDEN;
    m_window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1440, 900, flags);
    if (m_window)
        m_context = SDL_GL_CreateContext(m_window);
    if (!m_context) {
        std::string error = SDL_GetError();
        if (m_window)
            SDL_DestroyWindow(m_window);
        SDL_Quit();
        throw std::runtime_error("Cannot open OpenGL 3.3: " + error);
    }
    SDL_SetWindowMinimumSize(m_window, 880, 560);
    SDL_GL_SetSwapInterval(hidden ? 0 : 1);
    std::clog << "Renderer: " << glGetString(GL_RENDERER) << " | " << glGetString(GL_VERSION) << '\n';
}

Desktop::~Desktop()
{
    SDL_GL_DeleteContext(m_context);
    SDL_DestroyWindow(m_window);
    SDL_Quit();
}

glm::ivec2 Desktop::size() const
{
    glm::ivec2 result;
    SDL_GL_GetDrawableSize(m_window, &result.x, &result.y);
    return result;
}

glm::vec3 Desktop::movement() const
{
    auto keys = SDL_GetKeyboardState(nullptr);
    glm::vec3 direction(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A], keys[SDL_SCANCODE_E] - keys[SDL_SCANCODE_Q], keys[SDL_SCANCODE_S] - keys[SDL_SCANCODE_W]);
    return direction / std::max(glm::length(direction), 1.f);
}

void Desktop::swap() const
{
    SDL_GL_SwapWindow(m_window);
}
}
