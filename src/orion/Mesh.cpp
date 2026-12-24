#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <limits>
#include <orion/MeshBuilder.h>
#include <orion/Project.h>
#include <sstream>
#include <stdexcept>

namespace orion {
namespace {
    /// @brief Represent a mesh position or direction.
    /// @details Primitive generators and OBJ decoding use the same three-component object space.
    using Point = glm::vec3;

    /// @brief Accumulate mesh vertices before publication.
    /// @details Every consecutive triple defines one independently shaded triangle.
    using Triangles = std::vector<Vertex>;

    /// @brief Append a triangle with a flat normal.
    /// @details Computes the cross product in double precision to reduce overflow and underflow. Degenerate
    /// faces throw std::runtime_error.
    /// @param out Vertex buffer to extend.
    /// @param a First position.
    /// @param b Second position.
    /// @param c Third position completing the winding.
    void triangle(Triangles& out, Point a, Point b, Point c)
    {
        glm::dvec3 cross = glm::cross(glm::dvec3(b) - glm::dvec3(a), glm::dvec3(c) - glm::dvec3(a));
        double area = glm::length(cross);
        if (!(area > 0) || !std::isfinite(area))
            throw std::runtime_error("Invalid or degenerate triangle");
        Point normal(cross / area);
        out.insert(out.end(), { { a, normal }, { b, normal }, { c, normal } });
    }

    /// @brief Extract corners for a triangle fan.
    /// @details Reject nonplanar, concave or multiply wound faces with std::runtime_error.
    /// @param face Ordered boundary of at least four points.
    /// @return Corners without redundant straight edge samples.
    std::vector<Point> faceCorners(const std::vector<Point>& face)
    {
        // Work relative to the first point so the tolerance scales with the face.
        auto offset = [&](size_t i) { return glm::dvec3(face[i]) - glm::dvec3(face.front()); };
        glm::dvec3 area(0);
        double extent = 0;
        for (size_t i = 1; i < face.size(); ++i) {
            area += glm::cross(offset(i - 1), offset(i));
            extent = std::max(extent, glm::length(offset(i)));
        }
        if (glm::length(area) == 0)
            throw std::runtime_error("Degenerate face");
        glm::dvec3 normal = glm::normalize(area);
        double turning = 0;
        std::vector<Point> corners;
        for (size_t i = 0; i < face.size(); ++i) {
            glm::dvec3 point = offset(i);
            if (std::abs(glm::dot(normal, point)) > extent * 1e-6)
                throw std::runtime_error("Nonplanar face");
            glm::dvec3 incoming = point - offset(i ? i - 1 : face.size() - 1);
            glm::dvec3 outgoing = offset((i + 1) % face.size()) - point;
            double cross = glm::dot(normal, glm::cross(incoming, outgoing));
            double dot = glm::dot(incoming, outgoing);
            if (cross < 0 || (cross == 0 && dot <= 0))
                throw std::runtime_error("Concave or degenerate face");
            if (cross == 0)
                continue; // Redundant point along a straight edge.
            turning += std::atan2(cross, dot);
            corners.push_back(face[i]);
        }
        // A star can turn in the same direction at every vertex but wind twice.
        if (corners.size() < 3 || std::abs(turning - glm::two_pi<double>()) > 1e-5)
            throw std::runtime_error("Invalid face winding");
        return corners;
    }

    /// @brief Triangulate a validated polygon boundary.
    /// @details Checks planarity, convexity and traversal before constructing a fan. Rejects invalid faces
    /// with std::runtime_error.
    /// @param out Destination triangle list.
    /// @param face Ordered polygon positions in either winding.
    void triangulate(Triangles& out, const std::vector<Point>& face)
    {
        if (face.size() < 3)
            throw std::runtime_error("Incomplete face");
        if (face.size() == 3)
            return triangle(out, face[0], face[1], face[2]);

        const std::vector<Point> corners = faceCorners(face);
        for (size_t i = 2; i < corners.size(); ++i)
            triangle(out, corners[0], corners[i - 1], corners[i]);
    }

    /// @brief Split a quadrilateral into triangles.
    /// @details Preserves the winding supplied by the primitive generator.
    /// @param out Destination triangle list.
    /// @param a First corner.
    /// @param b Second corner.
    /// @param c Third corner.
    /// @param d Fourth corner.
    void quad(Triangles& out, Point a, Point b, Point c, Point d)
    {
        triangle(out, a, b, c);
        triangle(out, a, c, d);
    }

    /// @brief Build a unit cube.
    /// @details Expands three orthogonal bases into six outward-facing squares.
    /// @return Shared triangle list centred at the origin.
    Mesh cube()
    {
        MeshBuilder<> builder;
        builder.box(Point(1), Point(0), Point(1));
        return builder.release();
    }

    /// @brief Sample a circle in the XZ plane.
    /// @details A full revolution spans 48 equal angular steps.
    /// @param slice Angular step measured from positive X.
    /// @return Unit direction toward the selected rim point.
    Point radial(int slice)
    {
        float angle = slice * glm::two_pi<float>() / 48;
        return { std::cos(angle), 0, std::sin(angle) };
    }

    /// @brief Build a closed unit cylinder.
    /// @details Joins two rings of radius 0.5 around the Y axis and caps both ends.
    /// @return Shared triangles for the side wall and both caps.
    Mesh cylinder()
    {
        auto data = std::make_shared<Triangles>();
        Point top(0, .5f, 0);
        for (int i = 0; i < 48; ++i) {
            glm::vec3 a = radial(i) * .5f;
            glm::vec3 b = radial(i + 1) * .5f;
            quad(*data, a - top, a + top, b + top, b - top);
            triangle(*data, top, b + top, a + top);
            triangle(*data, -top, a - top, b - top);
        }
        return data;
    }

    /// @brief Build a smooth unit-diameter sphere.
    /// @details Samples longitude and latitude with radial normals and omits degenerate triangles at the
    /// poles.
    /// @return Shared sphere vertices centred at the origin.
    Mesh sphere()
    {
        auto data = std::make_shared<Triangles>();
        auto point = [](int i, int j) {
            float angle = (j - 12) * glm::pi<float>() / 24;
            glm::vec3 n = radial(i) * std::cos(angle) + Point(0, std::sin(angle), 0);
            return Vertex { n * .5f, n };
        };
        for (int i = 0; i < 48; ++i) {
            for (int j = 0; j < 24; ++j) {
                if (j != 23)
                    data->insert(data->end(), { point(i, j), point(i, j + 1), point(i + 1, j + 1) });
                if (j)
                    data->insert(data->end(), { point(i, j), point(i + 1, j + 1), point(i + 1, j) });
            }
        }
        return data;
    }

    /// @brief Resolve an OBJ face position index.
    /// @details Positive indices start at one. Negative indices count from the current end. Invalid
    /// references throw std::runtime_error.
    /// @param points Positions read so far.
    /// @param token Face token, optionally including UV and normal indices.
    /// @return Object-space position referenced by the token.
    Point position(const std::vector<Point>& points, std::string_view token)
    {
        std::string_view digits = token.substr(0, token.find('/'));
        long index = 0;
        const char* end = digits.data() + digits.size();
        std::from_chars_result result = std::from_chars(digits.data(), end, index);
        if (result.ec != std::errc() || result.ptr != end || !index)
            throw std::runtime_error("Invalid position index");
        long offset = index < 0 ? static_cast<long>(points.size()) + index : index - 1;
        if (offset < 0 || static_cast<size_t>(offset) >= points.size())
            throw std::runtime_error("Position outside mesh");
        return points[offset];
    }
}

Mesh combineMeshes(std::span<const Surface> parts)
{
    auto result = std::make_shared<std::vector<Vertex>>();
    size_t total = 0;
    for (const Surface& part : parts) {
        if (!part.mesh || part.mesh->size() % 3 != 0)
            throw std::invalid_argument("Expected complete triangle lists");
        if (part.mesh->size() > result->max_size() - total)
            throw std::length_error("Combined mesh too large");
        total += part.mesh->size();
    }
    result->reserve(total);
    for (const Surface& part : parts)
        result->insert(result->end(), part.mesh->begin(), part.mesh->end());
    return result;
}

Registry::Registry()
{
    const auto plane = std::make_shared<Triangles>();
    quad(*plane, { -.5f, 0, -.5f }, { -.5f, 0, .5f }, { .5f, 0, .5f }, { .5f, 0, -.5f });
    addMesh("Plane", plane);
    addMesh("Cube", cube());
    addMesh("Cylinder", cylinder());
    addMesh("Sphere", sphere());
}

namespace {

    /// @brief Check lighting and special layer assignments.
    /// @details Clouds require a sky layer distinct from water.
    /// @param maps Nonempty detail maps.
    void validateLighting(const DetailMaps& maps)
    {
        if (!(maps.cloudCover >= 0 && maps.cloudCover <= 1) || (!maps.skyLayer && maps.cloudCover != 0) || maps.skyLayer > maps.layers.size() || maps.waterLayer > maps.layers.size() || (maps.waterLayer && maps.waterLayer == maps.skyLayer) || !(maps.diffuseFill >= 0 && maps.diffuseFill <= 1))
            throw std::invalid_argument("Invalid cloud cover, sky, water layer or diffuse fill");
    }

    /// @brief Check rendering distances.
    /// @details Nonzero ranges require the corresponding texture layer.
    /// @param maps Nonempty detail maps.
    void validateDistances(const DetailMaps& maps)
    {
        if (!std::isfinite(maps.hazeDistance) || maps.hazeDistance <= 0)
            throw std::invalid_argument("Invalid haze distance");
        if (!std::isfinite(maps.skyRange) || maps.skyRange < 0 || (maps.skyRange > 0 && !maps.skyLayer))
            throw std::invalid_argument("Invalid sky range or missing sky layer");
        if (!std::isfinite(maps.shoreDepth) || maps.shoreDepth < 0 || (maps.shoreDepth > 0 && !maps.waterLayer))
            throw std::invalid_argument("Invalid shore depth or missing water layer");
    }

    /// @brief Check material layer masks.
    /// @details Reject absent layers and inconsistent wetness or reflection settings.
    /// @param maps Nonempty detail maps.
    void validateMasks(const DetailMaps& maps)
    {
        if (maps.layers.size() < 32 && (maps.foliageLayers >> maps.layers.size()))
            throw std::invalid_argument("Invalid foliage layer");
        if (maps.puddleLayers & ~maps.wetLayers)
            throw std::invalid_argument("Puddles require wet layers");
        if (maps.layers.size() < 32 && (maps.wetLayers >> maps.layers.size()))
            throw std::invalid_argument("Invalid wet layer");
        if (maps.environment > maps.layers.size() || (maps.reflectiveLayers && !maps.environment)
            || (maps.layers.size() < 32 && (maps.reflectiveLayers >> maps.layers.size())))
            throw std::invalid_argument("Invalid panorama or reflecting layer");
    }

    /// @brief Check interior image dimensions.
    /// @details Check resolution bounds before multiplying image dimensions.
    /// @param room Probe under inspection.
    /// @param resolution Shared cube face size in pixels.
    void validateProbeImages(const Interior& room, int resolution)
    {
        if (room.resolution < 1 || room.resolution > 4096 || room.resolution != resolution
            || (!room.daylight.empty() && room.daylight.size() != room.faces.size())
            || (!room.ceilingBlend.empty() && room.ceilingBlend.size() != size_t(room.resolution * room.resolution))
            || std::ranges::any_of(room.ceilingBlend, [](float depth) { return !(depth >= 0 && depth <= 1); })
            || room.faces.size() != 6u * room.resolution * room.resolution)
            throw std::invalid_argument("Invalid interior probe");
    }

    /// @brief Check room bounds and light attenuation.
    /// @details Reject nonfinite dimensions and negative extinction.
    /// @param room Interior probe in world coordinates.
    void validateVolume(const Interior& room)
    {
        if (!glm::all(glm::lessThan(room.low, room.high)) || !std::isfinite(glm::length(room.high - room.low))
            || !std::isfinite(room.extinction) || room.extinction < 0)
            throw std::invalid_argument("Invalid interior probe");
    }

    /// @brief Check stacked interior probes.
    /// @details Require overlapping footprints and a vertical gap for each linked pair.
    /// @param interiors Ordered room probes.
    void validateInteriors(const std::vector<Interior>& interiors)
    {
        if (interiors.size() > 8)
            throw std::invalid_argument("Too many interior probes");
        for (size_t i = 0; i < interiors.size(); ++i) {
            const Interior& room = interiors[i];
            if (room.blendBelow) {
                if (room.blendBelow <= i + 1 || room.blendBelow > interiors.size())
                    throw std::invalid_argument("Expected a later interior below this room");
                const Interior& below = interiors[room.blendBelow - 1];
                if (below.high.y >= room.low.y || below.high.x <= room.low.x || below.low.x >= room.high.x
                    || below.high.z <= room.low.z || below.low.z >= room.high.z)
                    throw std::invalid_argument("Expected stacked interiors with a common footprint and vertical gap");
            }
            validateProbeImages(room, interiors.front().resolution);
            validateVolume(room);
        }
    }

    /// @brief Check vertex paint and geometry.
    /// @details Report the offending colour channel and position for invalid paint.
    /// @param vertex Vertex under inspection.
    /// @param key Registry mesh key.
    /// @param i Zero based vertex index.
    void validateVertex(const Vertex& vertex, const std::string& key, size_t i)
    {
        auto check = [&](float value, const char* channel) {
            if (value >= 0 && value <= 1)
                return;
            std::ostringstream message;
            message.precision(std::numeric_limits<float>::max_digits10);
            message << "Invalid vertex paint in mesh '" << key << "', vertex " << i
                    << ", " << channel << "=" << value << " outside [0,1] at ("
                    << vertex.position.x << ", " << vertex.position.y << ", " << vertex.position.z << ")";
            throw std::invalid_argument(message.str());
        };
        check(vertex.tint.r, "red");
        check(vertex.tint.g, "green");
        check(vertex.tint.b, "blue");
        check(vertex.unlit, "unlit");
        check(vertex.opacity, "opacity");
        float length = glm::length(vertex.normal);
        if (!std::isfinite(glm::length(vertex.position)) || !std::isfinite(length) || length < .0001f)
            throw std::invalid_argument("Invalid vertex");
    }

    /// @brief Check all vertices before registering a mesh.
    /// @details Require finite texture coordinates and one layer per triangle.
    /// @param mesh Nonempty triangle list.
    /// @param key Registry mesh key.
    /// @param layers Available detail layer count.
    void validateTriangles(const Mesh& mesh, const std::string& key, size_t layers)
    {
        for (size_t i = 0; i < mesh->size(); ++i) {
            const Vertex& vertex = (*mesh)[i];
            if (!std::isfinite(vertex.uv.x) || !std::isfinite(vertex.uv.y)
                || vertex.detail > layers || vertex.detail != (*mesh)[i - i % 3].detail)
                throw std::invalid_argument("Invalid triangle detail mapping");
            validateVertex(vertex, key, i);
        }
    }
}

void DetailMaps::validate() const
{
    if (size <= 0 || layers.empty())
        throw std::invalid_argument("Empty detail maps");
    validateLighting(*this);
    validateDistances(*this);
    validateMasks(*this);
    validateInteriors(interiors);
    size_t count = size_t(size) * size;
    for (const DetailLayer& layer : layers) {
        if (layer.colour.size() != count || layer.response.size() != count)
            throw std::invalid_argument("Incorrect detail map dimensions");
    }
}

void Registry::addMesh(std::string key, Mesh mesh, std::shared_ptr<const DetailMaps> details)
{
    if (key.empty() || !mesh || mesh->empty() || mesh->size() % 3)
        throw std::invalid_argument("Expected a named triangle list");
    if (details)
        details->validate();
    size_t layers = details ? details->layers.size() : 0;
    validateTriangles(mesh, key, layers);
    if (!m_meshes.emplace(key, std::move(mesh)).second)
        throw std::invalid_argument("Duplicate mesh: " + key);
    if (details)
        m_details.emplace(key, std::move(details));
}

void Registry::setMesh(Surface& target, const std::string& key) const
{
    target.mesh = mesh(key);
    target.key = key;
    target.source.clear();
    decltype(m_details.begin()) it = m_details.find(key);
    target.details = it == m_details.end() ? nullptr : it->second;
}

Mesh readObj(std::istream& stream)
{
    auto data = std::make_shared<Triangles>();
    std::vector<Point> points;
    std::string line;
    while (std::getline(stream, line)) {
        std::istringstream fields(line.substr(0, line.find('#')));
        std::string kind;
        fields >> kind;
        if (kind == "v") {
            Point point;
            for (int i = 0; i < 3; ++i) {
                if (!(fields >> point[i]) || !std::isfinite(point[i]) || (!fields.eof() && !std::isspace(fields.peek())))
                    throw std::runtime_error("Invalid vertex position");
            }
            points.push_back(point);
        } else if (kind == "f") {
            std::vector<Point> face;
            std::string token;
            while (fields >> token)
                face.push_back(position(points, token));
            triangulate(*data, face);
        }
    }
    if (stream.bad() || data->empty())
        throw std::runtime_error("No readable triangles");
    return data;
}

Surface importObj(const std::filesystem::path& path)
{
    std::ifstream stream(path);
    if (!stream)
        throw std::runtime_error("Cannot open mesh: " + path.string());
    try {
        return { readObj(stream), { }, std::filesystem::absolute(path) };
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}
}
