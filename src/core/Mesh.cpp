#include <algorithm>
#include <cctype>
#include <charconv>
#include <engine/Project.h>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <sstream>
#include <stdexcept>

namespace Engine {
namespace {
    using Point = glm::vec3;
    using Triangles = std::vector<Vertex>;

    /// Float cross products can underflow or overflow even for finite OBJ coordinates.
    void triangle(Triangles& out, Point a, Point b, Point c)
    {
        auto cross = glm::cross(glm::dvec3(b) - glm::dvec3(a), glm::dvec3(c) - glm::dvec3(a));
        auto area = glm::length(cross);
        if (!(area > 0) || !std::isfinite(area))
            throw std::runtime_error("Invalid or degenerate triangle");
        Point normal(cross / area);
        out.insert(out.end(), { { a, normal }, { b, normal }, { c, normal } });
    }

    /// A fan is valid only for a planar, convex boundary traversed once.
    void triangulate(Triangles& out, const std::vector<Point>& face)
    {
        if (face.size() < 3)
            throw std::runtime_error("Incomplete face");
        if (face.size() == 3)
            return triangle(out, face[0], face[1], face[2]);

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
        auto normal = glm::normalize(area);
        double turning = 0;
        std::vector<Point> corners;
        for (size_t i = 0; i < face.size(); ++i) {
            auto point = offset(i);
            if (std::abs(glm::dot(normal, point)) > extent * 1e-6)
                throw std::runtime_error("Nonplanar face");
            auto incoming = point - offset(i ? i - 1 : face.size() - 1);
            auto outgoing = offset((i + 1) % face.size()) - point;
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
        for (size_t i = 2; i < corners.size(); ++i)
            triangle(out, corners[0], corners[i - 1], corners[i]);
    }

    void quad(Triangles& out, Point a, Point b, Point c, Point d)
    {
        triangle(out, a, b, c);
        triangle(out, a, c, d);
    }

    /// Generate six outward-facing unit faces from three orthogonal bases.
    Mesh cube()
    {
        auto data = std::make_shared<Triangles>();
        glm::mat3 axes(.5f);
        for (int i = 0; i < 3; ++i) {
            for (float sign : { -1.f, 1.f }) {
                auto n = axes[i] * sign;
                auto a = axes[(i + 1) % 3] * sign;
                auto b = axes[(i + 2) % 3];
                quad(*data, n - a - b, n + a - b, n + a + b, n - a + b);
            }
        }
        return data;
    }

    Point radial(int slice)
    {
        float angle = slice * glm::two_pi<float>() / 48;
        return { std::cos(angle), 0, std::sin(angle) };
    }

    Mesh cylinder()
    {
        auto data = std::make_shared<Triangles>();
        Point top(0, .5f, 0);
        for (int i = 0; i < 48; ++i) {
            auto a = radial(i) * .5f;
            auto b = radial(i + 1) * .5f;
            quad(*data, a - top, a + top, b + top, b - top);
            triangle(*data, top, b + top, a + top);
            triangle(*data, -top, a - top, b - top);
        }
        return data;
    }

    Mesh sphere()
    {
        auto data = std::make_shared<Triangles>();
        auto point = [](int i, int j) {
            float angle = (j - 12) * glm::pi<float>() / 24;
            auto n = radial(i) * std::cos(angle) + Point(0, std::sin(angle), 0);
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

    /// OBJ positions are one-based, or count backwards from the vertices seen so far.
    Point position(const std::vector<Point>& points, std::string_view token)
    {
        auto digits = token.substr(0, token.find('/'));
        long index = 0;
        auto end = digits.data() + digits.size();
        auto result = std::from_chars(digits.data(), end, index);
        if (result.ec != std::errc() || result.ptr != end || !index)
            throw std::runtime_error("Invalid position index");
        long offset = index < 0 ? static_cast<long>(points.size()) + index : index - 1;
        if (offset < 0 || static_cast<size_t>(offset) >= points.size())
            throw std::runtime_error("Position outside mesh");
        return points[offset];
    }
}

Registry::Registry()
{
    auto plane = std::make_shared<Triangles>();
    quad(*plane, { -.5f, 0, -.5f }, { -.5f, 0, .5f }, { .5f, 0, .5f }, { .5f, 0, -.5f });
    addMesh("Plane", plane);
    addMesh("Cube", cube());
    addMesh("Cylinder", cylinder());
    addMesh("Sphere", sphere());
}

void Registry::addMesh(std::string key, Mesh mesh)
{
    if (key.empty() || !mesh || mesh->empty() || mesh->size() % 3)
        throw std::invalid_argument("Expected a named triangle list");
    for (const auto& vertex : *mesh) {
        glm::vec4 paint(vertex.tint, vertex.unlit);
        if (!glm::all(glm::greaterThanEqual(paint, glm::vec4(0))) || !glm::all(glm::lessThanEqual(paint, glm::vec4(1))))
            throw std::invalid_argument("Invalid vertex colour");
        if (!(vertex.opacity >= 0 && vertex.opacity <= 1))
            throw std::invalid_argument("Invalid vertex opacity");
        float length = glm::length(vertex.normal);
        if (!std::isfinite(glm::length(vertex.position)) || !std::isfinite(length) || length < .0001f)
            throw std::invalid_argument("Invalid vertex");
    }
    if (!m_meshes.emplace(key, std::move(mesh)).second)
        throw std::invalid_argument("Duplicate mesh: " + key);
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
