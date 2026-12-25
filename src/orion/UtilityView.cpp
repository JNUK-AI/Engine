#include <cmath>
#include <orion/MeshBuilder.h>
#include <orion/UtilityView.h>
#include <set>

namespace orion {
namespace {
/// @brief Check a position converted to graphics precision.
/// @details Reject coordinates outside the finite float range.
/// @param value Local or world position in metres.
/// @return True if each component is finite.
bool finitePosition(glm::vec3 value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}
}

/// @brief Inspection vertices.
/// @details Validate placement and make a detached unlit copy of the mesh.
/// @param pick Input pick.
/// @param picks Updated picks.
/// @param anchor Input anchor.
/// @param colour Input colour.
/// @param mesh Geometry used for this operation.
/// @return Vertices owned by the inspection layer.
static std::shared_ptr<std::vector<Vertex>> inspectionVertices(
    Id pick, std::set<Id>& picks, glm::vec3 anchor, glm::vec3 colour, const Mesh& mesh)
{
    if (!static_cast<bool>(pick) || !picks.insert(pick).second || !finitePosition(anchor) || !finitePosition(colour)
        || glm::any(glm::lessThan(colour, glm::vec3(0))) || glm::any(glm::greaterThan(colour, glm::vec3(1))))
        throw std::invalid_argument("Invalid inspection key, anchor or colour");
    auto vertices = std::make_shared<std::vector<Vertex>>(*mesh);
    for (Vertex& vertex : *vertices) {
        if (!finitePosition(vertex.position) || !finitePosition(vertex.normal))
            throw std::invalid_argument("Invalid inspection geometry");
        vertex.unlit = 1;
    }
    return vertices;
}

InspectionLayer utilityView(
    const UtilityNetwork& network, const std::map<Id, PipeView>& pipes, const std::map<Id, EquipmentView>& equipment)
{
    auto layer = std::make_shared<std::vector<Draw>>();
    std::set<Id> picks;
    auto append = [&](Id pick, glm::vec3 anchor, glm::vec3 colour, Mesh mesh) {
        std::shared_ptr<std::vector<Vertex>> vertices = inspectionVertices(pick, picks, anchor, colour, mesh);
        Surface surface;
        surface.color = colour;
        surface.mesh  = vertices;
        Transform transform;
        transform.position = anchor;
        layer->push_back({ pick, transform.matrix(), surface });
    };
    for (const auto& [id, style] : pipes) {
        const UtilityLink& link = network.link(id);
        glm::dvec3 anchor       = network.node(link.from).position;
        glm::dvec3 previous     = anchor;
        MeshBuilder<> builder;
        if (!std::isfinite(style.diameter) || (style.diameter <= 0))
            throw std::invalid_argument("Invalid pipe diameter");
        auto extend = [&](glm::dvec3 end) {
            if (previous == end)
                return;
            glm::vec3 a(previous - anchor), b(end - anchor);
            if (!finitePosition(a) || !finitePosition(b))
                throw std::invalid_argument("Invalid pipe segment");
            builder.tube(glm::vec3(1), a, b, style.diameter / 2, 16);
            previous = end;
        };
        for (glm::dvec3 bend : link.bends)
            extend(bend);
        extend(network.node(link.to).position);
        append(style.pick, glm::vec3(anchor), style.colour, builder.release());
    }
    for (const auto& [id, style] : equipment) {
        if (!finitePosition(style.size) || glm::any(glm::lessThanEqual(style.size, glm::vec3(0))))
            throw std::invalid_argument("Invalid equipment envelope");
        MeshBuilder<> builder;
        builder.box(glm::vec3(1), glm::vec3(0), style.size);
        append(style.pick, glm::vec3(network.node(id).position), style.colour, builder.release());
    }
    return layer;
}
}
