#include <SDL_opengl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <orion/Desktop.h>
#include <orion/Renderer.h>
#include <stdexcept>
#include <string_view>

namespace orion::desktop {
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
    if (static_cast<bool>(SDL_Init(SDL_INIT_VIDEO)))
        throw std::runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    unsigned flags = static_cast<unsigned>(SDL_WINDOW_OPENGL) | static_cast<unsigned>(SDL_WINDOW_RESIZABLE)
        | static_cast<unsigned>(SDL_WINDOW_ALLOW_HIGHDPI);
    if (hidden) {
        flags |= static_cast<unsigned>(SDL_WINDOW_HIDDEN);
    }
    m_window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1440, 900, flags);
    if (static_cast<bool>(m_window))
        m_context = SDL_GL_CreateContext(m_window);
    if (!static_cast<bool>(m_context)) {
        std::string error = SDL_GetError();
        if (static_cast<bool>(m_window))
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
    if (static_cast<bool>(m_audio))
        SDL_CloseAudioDevice(m_audio);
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
    glm::vec3 direction(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A], keys[SDL_SCANCODE_E] - keys[SDL_SCANCODE_Q],
        keys[SDL_SCANCODE_S] - keys[SDL_SCANCODE_W]);
    return direction / std::max(glm::length(direction), 1.f);
}

void Desktop::setMouseLook(bool enabled)
{
    if (enabled == m_mouseLook)
        return;
    // Motion collected before the transition belongs to the previous view.
    m_motion    = { };
    m_mouseLook = enabled;
    if (SDL_SetRelativeMouseMode(enabled ? SDL_TRUE : SDL_FALSE) != 0)
        std::clog << "Could not change relative mouse mode: " << SDL_GetError() << '\n';
}

void Desktop::handleEvent(const SDL_Event& event)
{
    if (event.type == SDL_WINDOWEVENT) {
        if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
            m_focused = true;
        } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            m_focused = false;
            m_actions = 0;
            setMouseLook(false);
            m_motion = { };
        } else {
            // Other window events leave focus state unchanged.
        }
        return;
    }
    if (!m_focused)
        return;
    if ((event.type == SDL_KEYDOWN) && !static_cast<bool>(event.key.repeat)
        && (event.key.keysym.scancode >= SDL_SCANCODE_1) && (event.key.keysym.scancode <= SDL_SCANCODE_7)) {
        m_actions |= 1u << static_cast<unsigned>(event.key.keysym.scancode - SDL_SCANCODE_1);
    } else {
        if ((event.type == SDL_MOUSEMOTION)
            && (m_mouseLook || static_cast<bool>((event.motion.state & SDL_BUTTON_RMASK)))) {
            m_motion += glm::vec2(event.motion.xrel, -float(event.motion.yrel));
        } else {
            // Other focused events are ignored.
        }
    }
}

void AmbientPlayer::render(std::span<const float> loop, AmbientMix target, std::span<float> output, bool accumulate)
{
    // Smooth controls over roughly 40 ms and blend with a one-pole
    // low-pass at 280 Hz. Keep the filter warm even at full brightness.
    constexpr float smoothing = 1.f / (48000 * .04f);
    target.rate               = std::isfinite(target.rate) ? std::clamp(target.rate, .25f, 2.f) : 1.f;
    target.gain               = std::clamp(target.gain, 0.f, 1.f);
    target.brightness         = std::clamp(target.brightness, 0.f, 1.f);
    for (float& sample : output) {
        m_current.gain += smoothing * (target.gain - m_current.gain);
        m_current.brightness += smoothing * (target.brightness - m_current.brightness);
        m_current.rate += smoothing * (target.rate - m_current.rate);
        // Interpolate through the loop seam without resetting motor phase.
        size_t index = static_cast<size_t>(m_cursor);
        size_t next  = index + 1 == loop.size() ? 0 : index + 1;
        float input  = std::lerp(loop[index], loop[next], float(m_cursor - index));
        m_low += .036f * (input - m_low);
        sample = (accumulate ? sample : 0.f) + m_current.gain * glm::mix(m_low, input, m_current.brightness);
        m_cursor += m_current.rate;
        while (m_cursor >= loop.size())
            m_cursor -= loop.size();
    }
}

void AmbientMixer::updateLoops(const World* world)
{
    for (auto& [id, voice] : m_voices)
        voice.active = false;
    auto activate = [&](Id id, const AmbientLayer& source) {
        if (!source.loop || source.loop->empty())
            return;
        Voice& voice = m_voices[id];
        if (voice.source.loop != source.loop)
            voice.player = { };
        voice.source = source;
        voice.active = true;
    };
    if (static_cast<bool>(world)) {
        activate(0, { world->ambience, world->ambientMix });
        for (const auto& [id, entity] : world->entities()) {
            if (entity.ambience.has_value() && world->visible(id))
                activate(id, *entity.ambience);
        }
    }
    std::erase_if(m_voices, [](const std::pair<const Id, Voice>& entry) { return !entry.second.active; });
}

bool AmbientMixer::sync(const World* world)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    updateLoops(world);
    if (!static_cast<bool>(world)) {
        m_impacts.clear();
        m_lastCue = -1;
        return false;
    }
    // Release recordings here, never in the device callback. Multiple ticks
    // in one advance may contain several impacts, including simultaneous ones.
    std::erase_if(m_impacts, [](const Impact& sound) { return sound.cursor == std::ssize(*sound.samples); });
    double first = -1;
    for (const SoundCue& cue : world->sounds) {
        if ((cue.time <= m_lastCue) || !cue.samples || cue.samples->empty())
            continue;
        if (first < 0)
            first = cue.time;
        std::ptrdiff_t delay = std::lround((cue.time - first) * 48000);
        m_impacts.push_back({ cue.samples, -delay, std::clamp(cue.gain, 0.f, 1.f) });
    }
    if (first >= 0)
        m_lastCue = world->sounds.back().time;
    return !m_voices.empty() || !m_impacts.empty();
}

void AmbientMixer::render(std::span<float> output)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    mix(output);
}

void AmbientMixer::renderDevice(std::span<Uint8> output)
{
    if (static_cast<bool>(output.size() % sizeof(float))) {
        std::ranges::fill(output, Uint8 { 0 });
        return;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    std::array<float, 1024> samples;
    while (!output.empty()) {
        const size_t count = std::min(samples.size(), output.size() / sizeof(float));
        mix(std::span<float>(samples).first(count));
        const size_t bytes = count * sizeof(float);
        std::memcpy(output.data(), samples.data(), bytes);
        output = output.subspan(bytes);
    }
}

void AmbientMixer::mix(std::span<float> output)
{
    std::ranges::fill(output, 0.f);
    for (std::map<Id, Voice>::iterator it = m_voices.begin(); it != m_voices.end(); ++it)
        it->second.player.render(*it->second.source.loop, it->second.source.mix, output, true);
    for (std::vector<Impact>::iterator it = m_impacts.begin(); it != m_impacts.end(); ++it) {
        for (float& sample : output) {
            if (it->cursor == std::ssize(*it->samples))
                break;
            if (it->cursor >= 0)
                sample += it->gain * (*it->samples)[static_cast<unsigned long>(it->cursor)];
            ++it->cursor;
        }
    }
    for (float& sample : output)
        sample = std::clamp(sample, -1.f, 1.f);
}

bool Desktop::playingAmbience() const
{
    return static_cast<bool>(m_audio) && (SDL_GetAudioDeviceStatus(m_audio) == SDL_AUDIO_PLAYING);
}

void Desktop::updateAmbience(const Simulation& session)
{
    if (!m_mixer.sync(session.active() ? &session.world() : nullptr)) {
        if (static_cast<bool>(m_audio))
            SDL_CloseAudioDevice(m_audio);
        m_audio            = 0;
        m_audioUnavailable = false;
        return;
    }
    if (!static_cast<bool>(m_audio) && !m_audioUnavailable) {
        SDL_AudioSpec spec { };
        spec.freq     = 48000;
        spec.format   = AUDIO_F32SYS;
        spec.channels = 1;
        spec.samples  = 1024;
        spec.userdata = this;
        spec.callback = [](void* context, Uint8* buffer, int bytes) {
            Desktop& host = *static_cast<Desktop*>(context);
            if (bytes > 0)
                host.m_mixer.renderDevice({ buffer, static_cast<size_t>(bytes) });
        };
        if (static_cast<bool>(SDL_WasInit(SDL_INIT_AUDIO)) || !static_cast<bool>(SDL_InitSubSystem(SDL_INIT_AUDIO)))
            m_audio = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
        m_audioUnavailable = !static_cast<bool>(m_audio);
        if (!static_cast<bool>(m_audio))
            std::clog << "Ambient audio unavailable: " << SDL_GetError() << '\n';
    }
    if (!static_cast<bool>(m_audio))
        return;
    if (playingAmbience() == session.paused())
        SDL_PauseAudioDevice(m_audio, session.paused());
}

Controls Desktop::controls(double seconds, const Registry& registry, const Simulation& session)
{
    updateAmbience(session);
    setMouseLook(m_focused && session.active() && !session.paused() && registry.wantsMouseLook(session.world()));
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    glm::vec2 arrows(
        keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT], keys[SDL_SCANCODE_UP] - keys[SDL_SCANCODE_DOWN]);
    glm::vec2 look = arrows * (90.f * float(std::clamp(seconds, 0., 8 * Step::seconds)));
    look += m_motion * .16f;
    m_motion         = { };
    unsigned actions = session.active() && !session.paused() ? m_actions : 0;
    m_actions        = 0;
    return { look, bool(static_cast<bool>(keys[SDL_SCANCODE_LSHIFT]) || static_cast<bool>(keys[SDL_SCANCODE_RSHIFT])),
        actions };
}

void Desktop::swap() const
{
    SDL_GL_SwapWindow(m_window);
}

SDL_Window* Desktop::window() const
{
    return m_window;
}

SDL_GLContext Desktop::context() const
{
    return m_context;
}

bool Desktop::mouseLook() const
{
    return m_mouseLook;
}
}
