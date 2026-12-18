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
}
