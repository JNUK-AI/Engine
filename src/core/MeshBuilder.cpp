#include <cmath>
#include <engine/MeshBuilder.h>

namespace Engine {
MeshPaint::MeshPaint(glm::vec3 colour)
    : tint(colour)
{
}

Engine::Vertex MeshPaint::vertex(glm::vec3 position, glm::vec3 normal, [[maybe_unused]] glm::vec3 projection, float unlit) const
{
    return { position, normal, tint, unlit };
}

std::vector<Vertex> ellipticalLoft(std::initializer_list<LoftSection> sections, int sides)
{
    if (sections.size() < 2 || sides < 3)
        throw std::invalid_argument("Insufficient loft sections or samples");
    const LoftSection* rings = sections.begin();
    for (size_t i = 0; i < sections.size(); ++i) {
        const LoftSection& ring = rings[i];
        if (!(ring.width > 0 && ring.depth > 0) || (i && !(ring.y > rings[i - 1].y)) || !std::isfinite(ring.width) || !std::isfinite(ring.depth) || !std::isfinite(ring.y) || !std::isfinite(ring.x) || !std::isfinite(ring.z))
            throw std::invalid_argument("Invalid loft section");
    }
    std::vector<Vertex> result;
    result.reserve(6 * sections.size() * sides);
    std::vector<Vertex> prior(sides), current(sides);
    for (size_t i = 0; i < sections.size(); ++i) {
        const LoftSection& ring = rings[i];
        for (int j = 0; j < sides; ++j) {
            float angle = glm::two_pi<float>() * j / sides;
            float x = std::sin(angle), z = std::cos(angle);
            auto point = [&](const LoftSection& r) { return glm::vec3(r.x + r.width * x, r.y, r.z + r.depth * z); };
            glm::vec3 p = point(ring);
            // Weight adjacent slopes equally even when the profile samples are uneven.
            glm::vec3 vertical(0);
            if (i)
                vertical += glm::normalize(p - point(rings[i - 1]));
            if (i + 1 < sections.size())
                vertical += glm::normalize(point(rings[i + 1]) - p);
            glm::vec3 tangent(ring.width * z, 0, -ring.depth * x);
            current[j] = { p, glm::normalize(glm::cross(tangent, vertical)) };
        }
        for (int j = 0; j < sides; ++j) {
            int k = (j + 1) % sides;
            if (i)
                result.insert(result.end(), { prior[j], prior[k], current[k], current[k], current[j], prior[j] });
            if (!i || i + 1 == sections.size()) {
                glm::vec3 n(0, i ? 1 : -1, 0);
                result.push_back({ { ring.x, ring.y, ring.z }, n });
                result.push_back({ current[i ? k : j].position, n });
                result.push_back({ current[i ? j : k].position, n });
            }
        }
        current.swap(prior);
    }
    return result;
}
}
