#include "Editor.h"
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace Studio {
namespace UI = ImGui;

// Frame bounds in world space, including off-centre OBJ meshes.
void Editor::focus()
{
    if (!static_cast<bool>(m_selected)) {
        m_view = { };
        return;
    }
    glm::mat4 model       = world().matrix(m_selected);
    Orion::Entity& entity = world().at(m_selected);
    glm::vec3 direction   = glm::normalize(m_view.eye - m_view.target);
    glm::vec3 center(model[3]);
    float distance = 4;
    if (entity.surface) {
        const std::vector<Orion::Vertex>& vertices = *entity.surface->mesh;
        glm::vec3 low(model * glm::vec4(vertices.front().position, 1));
        glm::vec3 high = low;
        for (const Orion::Vertex& v : vertices) {
            glm::vec3 p(model * glm::vec4(v.position, 1));
            high = glm::max(high, p);
            low  = glm::min(low, p);
        }
        center   = (low + high) * .5f;
        distance = glm::clamp(glm::length(high - low) * 1.6f, .2f, 1500.f);
    }
    m_view.target = center;
    m_view.eye    = center + direction * distance;
}

// Preserve a stable up vector at grazing angles. Pan speed follows orbit distance.
void Editor::navigate(double seconds, glm::vec3 movement)
{
    ImGuiIO& io       = UI::GetIO();
    glm::vec3& eye    = m_view.eye;
    glm::vec3& target = m_view.target;
    float distance    = glm::clamp(glm::length(eye - target) * std::exp(-io.MouseWheel * .14f), .08f, 1800.f);
    glm::vec3 forward = glm::normalize(target - eye);
    glm::vec3 right   = glm::normalize(glm::cross(forward, m_view.up));
    glm::vec3 up      = glm::cross(right, forward);
    bool fly          = UI::IsMouseDown(ImGuiMouseButton_Right);
    if (fly || (io.KeyAlt && UI::IsMouseDown(ImGuiMouseButton_Left))) {
        float yaw   = std::atan2(forward.x, -forward.z) + io.MouseDelta.x * .005f;
        float pitch = std::clamp(std::asin(forward.y) - io.MouseDelta.y * .005f, -1.55f, 1.55f);
        forward     = { std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch) };
    }
    if (fly) {
        eye += (right * movement.x + m_view.up * movement.y - forward * movement.z) * float(std::min(seconds, .1))
            * (io.KeyShift ? 15.f : 4.f);
        target = eye + forward * distance;
    } else {
        if (UI::IsMouseDown(ImGuiMouseButton_Middle))
            target += (up * io.MouseDelta.y - right * io.MouseDelta.x) * distance * .0015f;
        eye = target - forward * distance;
    }
}

void Editor::manipulate(ImVec2 origin, ImVec2 size)
{
    glm::mat4 model      = world().matrix(m_selected);
    glm::mat4 view       = m_view.view();
    glm::mat4 projection = m_view.projection(size.x / size.y);
    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(origin.x, origin.y, size.x, size.y);
    float increment = m_tool == ImGuizmo::ROTATE ? 15.f : m_tool == ImGuizmo::SCALE ? .1f : .25f;
    glm::vec3 snap(increment);
    if (!ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection), m_tool,
            m_local || (m_tool == ImGuizmo::SCALE) ? ImGuizmo::LOCAL : ImGuizmo::WORLD, glm::value_ptr(model), nullptr,
            m_snap ? glm::value_ptr(snap) : nullptr))
        return;

    // Project only the edited channel back into the local TRS representation.
    glm::mat4 local = glm::inverse(world().matrix(world().parent(m_selected))) * model;
    Orion::Transform candidate;
    ImGuizmo::DecomposeMatrixToComponents(glm::value_ptr(local), glm::value_ptr(candidate.position),
        glm::value_ptr(candidate.rotation), glm::value_ptr(candidate.scale));
    Orion::Transform& pose = world().at(m_selected).transform;
    if (m_tool == ImGuizmo::TRANSLATE)
        pose.position = candidate.position;
    else if (m_tool == ImGuizmo::ROTATE)
        pose.rotation = candidate.rotation;
    else
        pose.scale = glm::max(candidate.scale, glm::vec3(.0001f));
}

// Show non-renderable components without adding any geometry to the project.
void Editor::markers(const Orion::Frame& frame, ImVec2 origin, ImVec2 size)
{
    glm::mat4 vp     = frame.view.projection(size.x / size.y) * frame.view.view();
    ImDrawList* draw = UI::GetWindowDrawList();
    for (auto& [id, entity] : world().entities()) {
        if (entity.surface.has_value() || !world().visible(id))
            continue;
        glm::vec4 clip = vp * world().matrix(id)[3];
        if (clip.w <= 0)
            continue;
        glm::vec2 p = glm::vec2(clip) / clip.w;
        ImVec2 center(origin.x + (.5f + .5f * p.x) * size.x, origin.y + (.5f - .5f * p.y) * size.y);
        ImU32 color = entity.light ? ImColor(255, 210, 108, 255) : ImColor(129, 214, 248, 255);
        draw->AddCircle(center, 6, color, 16, 2);
        draw->AddText({ center.x + 11, center.y - 9 }, color, entity.name.c_str());
    }
}

void Editor::viewportToolbar(bool playing)
{
    if (!playing) {
        for (auto [tool, name] : { std::pair(ImGuizmo::TRANSLATE, "Move"), std::pair(ImGuizmo::ROTATE, "Rotate"),
                 std::pair(ImGuizmo::SCALE, "Scale") }) {
            if (tool == m_tool)
                UI::PushStyleColor(ImGuiCol_Button, ImVec4(.10f, .39f, .35f, 1));
            bool clicked = UI::Button(name);
            if (tool == m_tool)
                UI::PopStyleColor();
            if (clicked)
                m_tool = tool;
            UI::SameLine();
        }
        UI::Checkbox("Local", &m_local);
        UI::SameLine();
        UI::Checkbox("Snap", &m_snap);
        UI::SameLine();
        UI::Checkbox("Grid", &m_grid);
    } else if (m_simulation.paused()) {
        UI::TextDisabled("Paused    /    F6 to resume    /    Esc to stop");
    } else if (m_registry.wantsMouseLook(m_simulation.world())) {
        UI::TextDisabled("WASD to move    /    Mouse to look    /    F6 to release mouse    /    Esc to stop");
    } else {
        UI::TextDisabled("Playing    /    WASD + Q/E    /    Esc to stop");
    }
}

void Editor::pickSelection(ImVec2 origin, ImVec2 size, glm::ivec2 pixels, bool handles)
{
    const ImGuiIO& io = UI::GetIO();
    if (!UI::GetIO().KeyAlt && UI::IsMouseClicked(0) && (!handles || !ImGuizmo::IsOver())) {
        int x = int((io.MousePos.x - origin.x) * pixels.x / size.x);
        int y = int((io.MousePos.y - origin.y) * pixels.y / size.y);
        select(m_renderer.pick(x, y));
        if (UI::IsMouseDoubleClicked(0))
            focus();
    }
}

bool Editor::drawHandles(const Orion::Frame& frame, ImVec2 origin, ImVec2 size)
{
    UI::PushClipRect(origin, { origin.x + size.x, origin.y + size.y }, true);
    markers(frame, origin, size);
    bool handles = static_cast<bool>(m_selected) && !UI::GetIO().KeyAlt && world().visible(m_selected);
    if (handles)
        manipulate(origin, size);
    UI::PopClipRect();
    return handles;
}

void Editor::viewport(double seconds, glm::vec3 movement)
{
    if (!UI::Begin("Viewport", nullptr,
            static_cast<ImGuiWindowFlags>(static_cast<unsigned>(ImGuiWindowFlags_NoScrollbar)
                | static_cast<unsigned>(ImGuiWindowFlags_NoScrollWithMouse)))) {
        UI::End();
        return;
    }
    bool playing = m_simulation.active();
    viewportToolbar(playing);

    ImVec2 size = UI::GetContentRegionAvail();
    size.y -= UI::GetTextLineHeightWithSpacing();
    if ((size.x > 1) && (size.y > 1)) {
        ImVec2 origin      = UI::GetCursorScreenPos();
        m_center           = { origin.x + size.x * .5f, origin.y + size.y * .5f };
        ImGuiIO& io        = UI::GetIO();
        int width          = std::max(1, int(size.x * io.DisplayFramebufferScale.x));
        int height         = std::max(1, int(size.y * io.DisplayFramebufferScale.y));
        Orion::Frame frame = playing ? extract(m_simulation.world(), Orion::View()) : extract(world(), m_view, false);
        m_triangles        = 0;
        for (Orion::Draw& draw : frame.draws)
            m_triangles += draw.surface.mesh->size() / 3;
        m_renderer.render(frame, width, height, m_grid && !playing, playing ? 0 : m_selected);
        UI::Image(m_renderer.texture(), size, { 0, 1 }, { 1, 0 });
        bool hovered = UI::IsItemHovered();
        if (!playing) {
            bool handles = drawHandles(frame, origin, size);
            if (hovered && !ImGuizmo::IsUsing()) {
                navigate(seconds, movement);
                pickSelection(origin, size, { width, height }, handles);
            }
            UI::TextDisabled("Alt + drag   Orbit      MMB   Pan      RMB + WASD   Fly      F   Focus");
        } else
            UI::TextDisabled("Runtime camera");
    }
    UI::End();
}
}
