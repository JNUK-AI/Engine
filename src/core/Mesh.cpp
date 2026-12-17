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

    /// Reject zero-area triangles before normalisation produces NaNs.
    void triangle(Triangles& out, Point a, Point b, Point c)
    {
        auto normal = glm::normalize(glm::cross(b - a, c - a));
        if (!std::isfinite(glm::length(normal)))
            throw std::runtime_error("Invalid or degenerate triangle");
        out.insert(out.end(), { { a, normal }, { b, normal }, { c, normal } });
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
            if (!(fields >> point.x >> point.y >> point.z) || !std::isfinite(glm::length(point)))
                throw std::runtime_error("Invalid vertex position");
            points.push_back(point);
        } else if (kind == "f") {
            std::vector<Point> face;
            std::string token;
            while (fields >> token)
                face.push_back(position(points, token));
            if (face.size() < 3)
                throw std::runtime_error("Incomplete face");
            for (size_t i = 2; i < face.size(); ++i)
                triangle(*data, face[0], face[i - 1], face[i]);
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
