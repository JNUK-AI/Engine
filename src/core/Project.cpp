#include <algorithm>
#include <cmath>
#include <engine/Project.h>
#include <fstream>
#include <stdexcept>
#include <unistd.h>
#include <yaml-cpp/yaml.h>

namespace Engine {
namespace {
    namespace fs = std::filesystem;
    using Node = YAML::Node;

    void require(bool ok, const std::string& reason)
    {
        if (!ok)
            throw std::runtime_error(reason);
    }

    bool inRange(glm::vec3 value, float lower, float upper)
    {
        return glm::all(glm::greaterThanEqual(value, glm::vec3(lower))) && glm::all(glm::lessThanEqual(value, glm::vec3(upper)));
    }

}

void validateEntity(const Entity& e)
{
    auto& t = e.transform;
    require(!e.name.empty(), "Every entity needs a name");
    require(inRange(t.position, -1e7f, 1e7f) && inRange(t.rotation, -1e7f, 1e7f) && inRange(t.scale, .0001f, 1e5f), "Invalid transform on " + e.name);
    if (e.surface) {
        auto& s = *e.surface;
        require(s.mesh && s.key.empty() != s.source.empty(), "Missing or ambiguous mesh on " + e.name);
        require(inRange(s.color, 0, 1) && s.metallic >= 0 && s.metallic <= 1 && s.roughness >= 0 && s.roughness <= 1, "Invalid material on " + e.name);
    }
    if (e.light)
        require(inRange(e.light->color, 0, 1) && e.light->intensity >= 0 && e.light->intensity <= 1e6f, "Invalid light on " + e.name);
    if (e.camera)
        require(e.camera->verticalFov >= 5 && e.camera->verticalFov <= 150, "Invalid camera on " + e.name);
    for (auto& script : e.scripts) {
        require(!script.key.empty(), "Empty behaviour key");
        for (auto& [key, value] : script.parameters)
            require(!key.empty() && std::isfinite(value), "Invalid behaviour parameter");
    }
}

namespace {
    Node vectorNode(glm::vec3 v)
    {
        Node node;
        node.SetStyle(YAML::EmitterStyle::Flow);
        for (float component : { v.x, v.y, v.z })
            node.push_back(component);
        return node;
    }

    glm::vec3 readVector(const Node& node)
    {
        require(node.IsSequence() && node.size() == 3, "Expected three coordinates");
        return { node[0].as<float>(), node[1].as<float>(), node[2].as<float>() };
    }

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
            auto& s = *e.surface;
            auto material = node["surface"];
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
        }
        for (auto& script : e.scripts) {
            Node attachment;
            attachment["key"] = script.key;
            attachment["parameters"] = script.parameters;
            node["scripts"].push_back(attachment);
        }
        return node;
    }

    /// Preserve sharing across file round trips, including equivalent relative paths.
    class AssetCache {
    public:
        Surface resolve(const fs::path& path)
        {
            auto key = fs::weakly_canonical(path);
            auto [it, inserted] = m_assets.try_emplace(key);
            if (inserted)
                it->second = importObj(key);
            return it->second;
        }

    private:
        std::map<fs::path, Surface> m_assets;
    };

    Entity decode(const Node& node, const fs::path& directory, const Registry& registry, AssetCache& assets)
    {
        Entity e;
        e.name = node["name"].as<std::string>();
        e.enabled = node["enabled"].as<bool>();
        e.transform = { readVector(node["position"]), readVector(node["rotation"]), readVector(node["scale"]) };
        if (auto s = node["surface"]) {
            require(s["obj"].IsDefined() != s["mesh"].IsDefined(), "Expected one mesh source");
            if (s["obj"])
                e.surface = assets.resolve(directory / s["obj"].as<std::string>());
            else
                e.surface = registry.surface(s["mesh"].as<std::string>());
            e.surface->color = readVector(s["color"]);
            e.surface->metallic = s["metallic"].as<float>();
            e.surface->roughness = s["roughness"].as<float>();
        }
        if (auto lens = node["verticalFov"])
            e.camera = Lens { lens.as<float>() };
        if (auto lamp = node["light"])
            e.light = Light { readVector(lamp["color"]), lamp["intensity"].as<float>() };
        if (auto scripts = node["scripts"]) {
            require(scripts.IsSequence(), "Expected a list of behaviours");
            for (auto attachment : scripts) {
                auto script = registry.script(attachment["key"].as<std::string>());
                for (auto& [key, value] : attachment["parameters"].as<Parameters>())
                    script.parameters.at(key) = value;
                e.scripts.push_back(std::move(script));
            }
        }
        validateEntity(e);
        return e;
    }

    /// Use a unique sibling so rename is atomic and a failed write cannot truncate a project.
    void publish(const fs::path& path, const std::string& data)
    {
        auto temporary = path.string() + ".XXXXXX";
        int fd = mkstemp(temporary.data());
        require(fd >= 0, "Cannot create a file beside " + path.string());
        size_t written = 0;
        while (written < data.size()) {
            auto count = write(fd, data.data() + written, data.size() - written);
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
}

void saveProject(const std::filesystem::path& path, const World& world)
{
    Node root;
    root["version"] = 1;
    root["entities"] = Node(YAML::NodeType::Sequence);
    auto directory = fs::absolute(path).parent_path();
    for (auto& [id, entity] : world.entities()) {
        auto node = encode(entity, directory);
        node["id"] = id;
        node["parent"] = world.parent(id);
        root["entities"].push_back(node);
    }
    publish(path, YAML::Dump(root) + "\n");
}

World loadProject(const std::filesystem::path& path, const Registry& registry)
{
    const auto root = YAML::LoadFile(path.string());
    require(root["version"].as<int>() == 1, "Unsupported project version");
    auto entities = root["entities"];
    require(entities.IsSequence(), "Expected an entity list");
    World result;
    AssetCache assets;
    auto directory = fs::absolute(path).parent_path();
    for (auto node : entities) {
        auto id = result.create("", node["id"].as<Id>());
        result.at(id) = decode(node, directory, registry, assets);
    }
    // Resolve references only once forward-declared parents exist.
    for (auto node : entities)
        require(result.reparent(node["id"].as<Id>(), node["parent"].as<Id>()), "Cyclic or missing parent");
    return result;
}
}
