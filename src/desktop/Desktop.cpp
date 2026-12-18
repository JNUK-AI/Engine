#include <SDL_opengl.h>
#include <algorithm>
#include <engine/Desktop.h>
#include <engine/Renderer.h>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace Engine {
std::optional<int> Desktop::takeSamples(std::span<char*>& arguments)
{
    if (arguments.empty() || std::string_view(arguments.front()) != "--msaa")
        return Renderer::defaultSamples;
    if (arguments.size() < 2)
        return std::nullopt;
    std::string_view value = arguments[1];
    if (value != "2" && value != "4" && value != "8")
        return std::nullopt;
    arguments = arguments.subspan(2);
    return value.front() - '0';
}

Desktop::Desktop(const char* title, bool hidden)
{
    if (SDL_Init(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    int flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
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
    // SDL enables text composition by default, which can intercept held movement keys.
    SDL_StopTextInput();
    m_focused = SDL_GetKeyboardFocus() == m_window;
    SDL_SetWindowMinimumSize(m_window, 880, 560);
    SDL_GL_SetSwapInterval(hidden ? 0 : 1);
    std::clog << "Renderer: " << glGetString(GL_RENDERER) << " | " << glGetString(GL_VERSION) << '\n';
}

Desktop::~Desktop()
{
    setMouseLook(false);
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
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    glm::vec3 direction(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A], keys[SDL_SCANCODE_E] - keys[SDL_SCANCODE_Q], keys[SDL_SCANCODE_S] - keys[SDL_SCANCODE_W]);
    return direction / std::max(glm::length(direction), 1.f);
}

void Desktop::setMouseLook(bool enabled)
{
    if (enabled == m_mouseLook)
        return;
    // Motion collected before the transition belongs to the previous view.
    m_motion = { };
    m_mouseLook = enabled;
    if (SDL_SetRelativeMouseMode(enabled ? SDL_TRUE : SDL_FALSE) != 0)
        std::clog << "Could not change relative mouse mode: " << SDL_GetError() << '\n';
}

void Desktop::handleEvent(const SDL_Event& event)
{
    if (event.type == SDL_WINDOWEVENT) {
        if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
            m_focused = true;
        else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            m_focused = false;
            m_actions = 0;
            setMouseLook(false);
            m_motion = { };
        }
    } else if (event.type == SDL_KEYDOWN && m_focused && !event.key.repeat && event.key.keysym.scancode >= SDL_SCANCODE_1 && event.key.keysym.scancode <= SDL_SCANCODE_6)
        m_actions |= 1u << (event.key.keysym.scancode - SDL_SCANCODE_1);
    else if (event.type == SDL_MOUSEMOTION && m_focused && (m_mouseLook || (event.motion.state & SDL_BUTTON_RMASK)))
        m_motion += glm::vec2(event.motion.xrel, -float(event.motion.yrel));
}

Controls Desktop::controls(double seconds, const Registry& registry, const Simulation& session)
{
    setMouseLook(m_focused && session.active() && !session.paused() && registry.wantsMouseLook(session.world()));
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    glm::vec2 arrows(keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT], keys[SDL_SCANCODE_UP] - keys[SDL_SCANCODE_DOWN]);
    glm::vec2 look = arrows * (90.f * float(std::clamp(seconds, 0., 8 * Step::seconds)));
    look += m_motion * .16f;
    m_motion = { };
    unsigned actions = session.active() && !session.paused() ? m_actions : 0;
    m_actions = 0;
    return { look, bool(keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]), actions };
}

void Desktop::swap() const
{
    SDL_GL_SwapWindow(m_window);
}

SDL_Window* Desktop::window() const { return m_window; }

SDL_GLContext Desktop::context() const { return m_context; }

bool Desktop::mouseLook() const { return m_mouseLook; }
}
