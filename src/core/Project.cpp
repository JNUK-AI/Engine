#include "Publication.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <orion/Project.h>
#include <stdexcept>
#include <unistd.h>
#include <yaml-cpp/yaml.h>

namespace Orion {
namespace {
    namespace fs = std::filesystem;

    /// @brief Represent a YAML value during project transfer.
    /// @details Only the persistence layer translates between these nodes and world components.
    using Node = YAML::Node;

    /// @brief Enforce a project file invariant.
    /// @details Throws std::runtime_error with the supplied explanation when the condition fails.
    /// @param ok Condition required to proceed.
    /// @param reason Diagnostic identifying invalid data or an I/O failure.
    void require(bool ok, const std::string& reason)
    {
        if (!ok)
            throw std::runtime_error(reason);
    }

    /// @brief Test all components against inclusive limits.
    /// @details Each coordinate must satisfy both comparisons, which also rejects NaNs.
    /// @param value Three-component value to check.
    /// @param lower Minimum permitted component.
    /// @param upper Maximum permitted component.
    /// @return True when all three coordinates are within bounds.
    bool inRange(glm::vec3 value, float lower, float upper)
    {
        return glm::all(glm::greaterThanEqual(value, glm::vec3(lower))) && glm::all(glm::lessThanEqual(value, glm::vec3(upper)));
    }

}

/// @brief Validate entity surface.
/// @details Check mesh provenance and normalised material channels.
/// @param e Input e.
static void validateEntitySurface(const Entity& e)
{
    if (e.surface) {
        const Surface& s = *e.surface;
        require(s.mesh && s.key.empty() != s.source.empty(), "Missing or ambiguous mesh on " + e.name);
        require(inRange(s.color, 0, 1) && s.metallic >= 0 && s.metallic <= 1 && s.roughness >= 0 && s.roughness <= 1, "Invalid material on " + e.name);
    }
}

/// @brief Validate entity optics.
/// @details Reject invalid light cones or camera fields of view.
/// @param e Input e.
static void validateEntityOptics(const Entity& e)
{
    if (e.light)
        require(inRange(e.light->color, 0, 1) && e.light->intensity >= 0 && e.light->intensity <= 1e6f && (e.light->halfAngle == 180 || (e.light->halfAngle >= 1 && e.light->halfAngle < 90)), "Invalid light on " + e.name);
    if (e.camera)
        require(e.camera->verticalFov >= 5 && e.camera->verticalFov <= 150, "Invalid camera on " + e.name);
}

void validateEntity(const Entity& e)
{
    const Transform& t = e.transform;
    require(!e.name.empty(), "Every entity needs a name");
    require(inRange(t.position, -1e7f, 1e7f) && inRange(t.rotation, -1e7f, 1e7f) && inRange(t.scale, .0001f, 1e5f), "Invalid transform on " + e.name);
    validateEntitySurface(e);
    validateEntityOptics(e);
    for (const Script& script : e.scripts) {
        require(!script.key.empty(), "Empty behaviour key");
        for (auto& [key, value] : script.parameters)
            require(!key.empty() && std::isfinite(value), "Invalid behaviour parameter");
    }
}

namespace {
    /// @brief Encode three numeric components.
    /// @details Uses a compact YAML flow sequence in X, Y, Z order.
    /// @param v Vector or RGB triple to store.
    /// @return Sequence node containing three scalars.
    Node vectorNode(glm::vec3 v)
    {
        Node node;
        node.SetStyle(YAML::EmitterStyle::Flow);
        for (float component : { v.x, v.y, v.z })
            node.push_back(component);
        return node;
    }

    /// @brief Read three numeric components.
    /// @details Rejects a sequence of the wrong length and propagates scalar conversion errors.
    /// @param node YAML sequence in component order.
    /// @return Decoded three-component value.
    glm::vec3 readVector(const Node& node)
    {
        require(node.IsSequence() && node.size() == 3, "Expected three coordinates");
        return { node[0].as<float>(), node[1].as<float>(), node[2].as<float>() };
    }

    /// @brief Serialize the components of one entity.
    /// @details Validates the entity and records OBJ links relative to the destination directory.
    /// @param e Entity whose components will be written.
    /// @param directory Base directory for asset references.
    /// @return YAML mapping before identity and parent fields are added.
    Node encode(const Entity& e, const fs::path& directory)
    {
        validateEntity(e);
        Node node;
        node["name"] = e.name;
        node["enabled"] = e.enabled;
        node["position"] = vectorNode(e.transform.position);
        node["rotation"] = vectorNode(e.transform.rotation);
        node["scale"] = vectorNode(e.transform.scale);
        if (e.surface) {
            const Surface& s = *e.surface;
            Node material = node["surface"];
            if (s.source.empty())
                material["mesh"] = s.key;
            else
                material["obj"] = fs::relative(s.source, directory).generic_string();
            material["color"] = vectorNode(s.color);
            material["metallic"] = s.metallic;
            material["roughness"] = s.roughness;
        }
        if (e.camera)
            node["verticalFov"] = e.camera->verticalFov;
        if (e.light) {
            node["light"]["color"] = vectorNode(e.light->color);
            node["light"]["intensity"] = e.light->intensity;
            if (e.light->halfAngle != 180)
                node["light"]["halfAngle"] = e.light->halfAngle;
        }
        for (const Script& script : e.scripts) {
            Node attachment;
            attachment["key"] = script.key;
            attachment["parameters"] = script.parameters;
            node["scripts"].push_back(attachment);
        }
        return node;
    }

    /// @brief Reuse OBJ assets within one load.
    /// @details Canonical paths allow equivalent relative links to share immutable vertex storage.
    class AssetCache {
    public:
        /// @brief Resolve a linked asset.
        /// @details Imports the OBJ on first use and propagates path and import errors.
        /// @param path Source file resolved against the project directory.
        /// @return Independent surface settings sharing the cached mesh.
        Surface resolve(const fs::path& path)
        {
            fs::path key = fs::weakly_canonical(path);
            auto [it, inserted] = m_assets.try_emplace(key);
            if (inserted)
                it->second = importObj(key);
            return it->second;
        }

    private:
        std::map<fs::path, Surface> m_assets; ///< Imported surfaces keyed by canonical OBJ path.
    };

    /// @brief Restore components from a project record.
    /// @details Resolves named assets and behaviour defaults before applying persisted fields.
    /// @param node Serialized entity mapping.
    /// @param directory Base directory for relative links.
    /// @param registry Available project definitions.
    /// @param assets Mesh cache shared across this load.
    /// @return Reconstructed entity without its hierarchy links.
    Entity decode(const Node& node, const fs::path& directory, const Registry& registry, AssetCache& assets)
    {
        Entity e;
        e.name = node["name"].as<std::string>();
        e.enabled = node["enabled"].as<bool>();
        e.transform = { readVector(node["position"]), readVector(node["rotation"]), readVector(node["scale"]) };
        if (Node s = node["surface"]) {
            require(s["obj"].IsDefined() != s["mesh"].IsDefined(), "Expected one mesh source");
            if (s["obj"])
                e.surface = assets.resolve(directory / s["obj"].as<std::string>());
            else
                e.surface = registry.surface(s["mesh"].as<std::string>());
            e.surface->color = readVector(s["color"]);
            e.surface->metallic = s["metallic"].as<float>();
            e.surface->roughness = s["roughness"].as<float>();
        }
        if (Node lens = node["verticalFov"])
            e.camera = Lens { lens.as<float>() };
        if (Node lamp = node["light"])
            e.light = Light { readVector(lamp["color"]), lamp["intensity"].as<float>(), lamp["halfAngle"] ? lamp["halfAngle"].as<float>() : 180.f };
        if (Node scripts = node["scripts"]) {
            require(scripts.IsSequence(), "Expected a list of behaviours");
            for (Node::iterator::value_type attachment : scripts) {
                Script script = registry.script(attachment["key"].as<std::string>());
                for (auto& [key, value] : attachment["parameters"].as<Parameters>())
                    script.parameters.at(key) = value;
                e.scripts.push_back(std::move(script));
            }
        }
        validateEntity(e);
        return e;
    }
}

/// @brief Publish a completed file.
/// @details Writes and synchronizes a unique sibling before an atomic rename. Failed writes throw
/// std::runtime_error and leave the old file intact.
/// @param path Final project destination.
/// @param data Complete serialized project bytes.
void publishFile(const fs::path& path, const std::string& data)
{
    std::string temporary = path.string() + ".XXXXXX";
    int fd = mkstemp(temporary.data());
    require(fd >= 0, "Cannot create a file beside " + path.string());
    size_t written = 0;
    while (written < data.size()) {
        ssize_t count = write(fd, data.data() + written, data.size() - written);
        if (count <= 0)
            break;
        written += static_cast<size_t>(count);
    }
    bool complete = written == data.size() && !fsync(fd);
    if (close(fd) || !complete || rename(temporary.c_str(), path.c_str())) {
        unlink(temporary.c_str());
        throw std::runtime_error("Cannot save " + path.string());
    }
}

void saveProject(const std::filesystem::path& path, const World& world)
{
    Node root;
    root["version"] = 1;
    root["entities"] = Node(YAML::NodeType::Sequence);
    fs::path directory = fs::absolute(path).parent_path();
    for (auto& [id, entity] : world.entities()) {
        Node node = encode(entity, directory);
        node["id"] = id;
        node["parent"] = world.parent(id);
        root["entities"].push_back(node);
    }
    publishFile(path, YAML::Dump(root) + "\n");
}

World loadProject(const std::filesystem::path& path, const Registry& registry)
{
    const Node root = YAML::LoadFile(path.string());
    require(root["version"].as<int>() == 1, "Unsupported project version");
    Node entities = root["entities"];
    require(entities.IsSequence(), "Expected an entity list");
    World result;
    AssetCache assets;
    fs::path directory = fs::absolute(path).parent_path();
    for (Node::iterator::value_type node : entities) {
        Id id = result.create("", node["id"].as<Id>());
        result.at(id) = decode(node, directory, registry, assets);
    }
    // Resolve references only once forward-declared parents exist.
    for (Node::iterator::value_type node : entities)
        require(result.reparent(node["id"].as<Id>(), node["parent"].as<Id>()), "Cyclic or missing parent");
    return result;
}
}
