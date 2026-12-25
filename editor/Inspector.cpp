#include "Editor.h"
#include <glm/gtc/type_ptr.hpp>
#include <misc/cpp/imgui_stdlib.h>

namespace Studio {
namespace UI = ImGui;

void Editor::select(Orion::Id id)
{
    m_selected = world().contains(id) ? id : 0;
}

void Editor::create(const std::string& kind)
{
    m_selected            = world().create(kind);
    Orion::Entity& entity = world().at(m_selected);
    if (kind == "Camera") {
        entity.camera.emplace();
        entity.transform.position = m_view.eye;
        glm::vec3 forward         = glm::normalize(m_view.target - m_view.eye);
        entity.transform.rotation
            = glm::degrees(glm::vec3(std::asin(forward.y), std::atan2(-forward.x, -forward.z), 0));
    } else if (kind == "Point light") {
        entity.light.emplace();
        entity.transform.position = m_view.target + glm::vec3(0, 2, 0);
    } else {
        entity.transform.position = m_view.target;
        if (kind != "Empty")
            entity.surface = m_registry.surface(kind);
    }
    m_document.commit();
    m_status = "Created " + kind;
}

void Editor::duplicate()
{
    if (static_cast<bool>(m_selected)) {
        m_selected = world().duplicate(m_selected);
        m_document.commit();
    }
}

void Editor::erase()
{
    if (static_cast<bool>(m_selected)) {
        world().erase(m_selected);
        select(0);
        m_document.commit();
    }
}

// Each row uses the entity ID, so repeated display names remain independently selectable.
void Editor::row(Orion::Id id, const std::multimap<Orion::Id, Orion::Id>& children)
{
    Orion::Entity& entity = world().at(id);
    unsigned flags        = static_cast<unsigned>(ImGuiTreeNodeFlags_SpanAvailWidth)
        | static_cast<unsigned>(ImGuiTreeNodeFlags_OpenOnArrow) | static_cast<unsigned>(ImGuiTreeNodeFlags_DefaultOpen);
    if (!children.contains(id)) {
        flags |= static_cast<unsigned>(ImGuiTreeNodeFlags_Leaf);
    }
    if (id == m_selected) {
        flags |= static_cast<unsigned>(ImGuiTreeNodeFlags_Selected);
    }
    UI::PushID(static_cast<int>(id));
    if (!entity.enabled)
        UI::PushStyleColor(ImGuiCol_Text, UI::GetStyleColorVec4(ImGuiCol_TextDisabled));
    bool expanded = UI::TreeNodeEx("##entity", static_cast<ImGuiTreeNodeFlags>(flags), "%s", entity.name.c_str());
    if (!entity.enabled)
        UI::PopStyleColor();
    if (UI::IsItemClicked()) {
        select(id);
        if (UI::IsMouseDoubleClicked(0))
            focus();
    }
    if (expanded) {
        auto [first, last] = children.equal_range(id);
        for (; first != last; ++first)
            row(first->second, children);
        UI::TreePop();
    }
    UI::PopID();
}

void Editor::hierarchy()
{
    if (UI::Begin("Hierarchy")) {
        UI::BeginDisabled(!static_cast<bool>(m_selected));
        if (UI::Button("Duplicate"))
            duplicate();
        UI::SameLine();
        if (UI::Button("Delete"))
            erase();
        UI::EndDisabled();
        UI::Separator();
        std::multimap<Orion::Id, Orion::Id> children;
        for (auto& [id, entity] : world().entities())
            children.emplace(world().parent(id), id);
        auto [first, last] = children.equal_range(0);
        for (; first != last; ++first)
            row(first->second, children);
        if (children.empty())
            UI::TextDisabled("No entities");
    }
    UI::End();
}

void Editor::palette()
{
    if (UI::Begin("Create")) {
        UI::SeparatorText("MESHES");
        for (auto& [name, mesh] : m_registry.meshes()) {
            if (UI::Selectable(name.c_str(), false, 0, { 0, 23 }))
                create(name);
        }
        UI::SeparatorText("OBJECTS");
        for (const char* kind : { "Empty", "Camera", "Point light" }) {
            if (UI::Selectable(kind, false, 0, { 0, 23 }))
                create(kind);
        }
        UI::Spacing();
        if (UI::Button("Link OBJ...", { -1, 0 }))
            request(Action::Import);
    }
    UI::End();
}

void Editor::componentMenu(Orion::Entity& entity) const
{
    if (UI::Button("+  Add component", { -1, 0 }))
        UI::OpenPopup("Components");
    if (!UI::BeginPopup("Components"))
        return;
    if (UI::MenuItem("Mesh", nullptr, false, !entity.surface))
        entity.surface = m_registry.surface("Cube");
    if (UI::MenuItem("Camera", nullptr, false, !entity.camera))
        entity.camera.emplace();
    if (UI::MenuItem("Point light", nullptr, false, !entity.light))
        entity.light.emplace();
    UI::SeparatorText("BEHAVIOURS");
    for (auto& [name, definition] : m_registry.behaviours()) {
        if (UI::MenuItem(name.c_str()))
            entity.scripts.push_back(m_registry.script(name));
    }
    UI::EndPopup();
}

void Editor::material(Orion::Surface& surface) const
{
    UI::SeparatorText("MESH");
    std::string name = surface.source.empty() ? surface.key : surface.source.filename().string();
    if (UI::BeginCombo("Geometry", name.c_str())) {
        for (auto& [key, mesh] : m_registry.meshes()) {
            if (UI::Selectable(key.c_str(), key == surface.key))
                m_registry.setMesh(surface, key);
        }
        UI::EndCombo();
    }
    UI::TextDisabled("%zu triangles", surface.mesh->size() / 3);
    UI::ColorEdit3("Albedo", glm::value_ptr(surface.color), ImGuiColorEditFlags_Float);
    UI::SliderFloat("Metallic", &surface.metallic, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    UI::SliderFloat("Roughness", &surface.roughness, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
}

void Editor::scripts(Orion::Entity& entity)
{
    for (size_t i = 0; i < entity.scripts.size(); ++i) {
        UI::PushID(static_cast<int>(i));
        Orion::Script& script = entity.scripts[i];
        UI::SeparatorText(script.key.c_str());
        for (auto& [name, value] : script.parameters) {
            UI::TextUnformatted(name.c_str());
            UI::SetNextItemWidth(-1);
            UI::DragFloat(("##" + name).c_str(), &value, .05f);
        }
        bool remove = UI::SmallButton("Remove behaviour");
        UI::PopID();
        if (remove) {
            entity.scripts.erase(entity.scripts.begin() + static_cast<long>(i));
            break;
        }
    }
}

void Editor::parentSelector()
{
    Orion::Id parent = world().parent(m_selected);
    if (UI::BeginCombo("Parent", static_cast<bool>(parent) ? world().at(parent).name.c_str() : "World")) {
        if (UI::Selectable("World", !static_cast<bool>(parent)))
            world().reparent(m_selected, 0);
        for (auto& [id, candidate] : world().entities()) {
            if (id == m_selected)
                continue;
            UI::PushID(static_cast<int>(id));
            if (UI::Selectable(candidate.name.c_str(), id == parent) && !world().reparent(m_selected, id))
                m_status = "A parent cannot be its own descendant";
            UI::PopID();
        }
        UI::EndCombo();
    }
}

void Editor::visualComponents(Orion::Entity& entity) const
{
    if (entity.surface) {
        material(*entity.surface);
        if (UI::SmallButton("Remove mesh"))
            entity.surface.reset();
    }
    if (entity.light) {
        UI::SeparatorText("POINT LIGHT");
        UI::ColorEdit3("Colour", glm::value_ptr(entity.light->color));
        UI::DragFloat("Intensity", &entity.light->intensity, .1f, 0, 1e6f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (UI::SmallButton("Remove light"))
            entity.light.reset();
    }
    if (entity.camera) {
        UI::SeparatorText("CAMERA");
        UI::SliderFloat("Vertical FOV", &entity.camera->verticalFov, 5, 150, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (UI::SmallButton("Remove camera"))
            entity.camera.reset();
    }
}

void Editor::inspector()
{
    bool visible = UI::Begin("Inspector");
    if (!visible || !static_cast<bool>(m_selected)) {
        if (visible)
            UI::TextDisabled("No selection");
        UI::End();
        return;
    }
    Orion::Entity& entity = world().at(m_selected);
    UI::PushID(static_cast<int>(m_selected));
    UI::SetNextItemWidth(-1);
    UI::InputText("##name", &entity.name);
    UI::Checkbox("Enabled", &entity.enabled);
    UI::SameLine();
    if (UI::Button("Focus"))
        focus();
    parentSelector();
    UI::SeparatorText("TRANSFORM");
    Orion::Transform& pose = entity.transform;
    UI::DragFloat3("Position", glm::value_ptr(pose.position), .025f, -1e7f, 1e7f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    UI::DragFloat3("Rotation", glm::value_ptr(pose.rotation), .5f, -1e7f, 1e7f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
    UI::DragFloat3("Scale", glm::value_ptr(pose.scale), .01f, .0001f, 1e5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    if (UI::SmallButton("Reset transform"))
        pose = { };
    visualComponents(entity);
    scripts(entity);
    UI::Spacing();
    UI::Separator();
    if (!m_simulation.active())
        componentMenu(entity);
    UI::PopID();
    UI::End();
}
}
