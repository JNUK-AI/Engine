#include <glm/gtc/matrix_transform.hpp>
#include <orion/Frame.h>

namespace orion {
glm::mat4 View::view() const
{
    return glm::lookAt(eye, target, up);
}

glm::mat4 View::projection(float aspect) const
{
    return glm::perspective(glm::radians(verticalFov), aspect, nearPlane, clipDistance);
}

/// @brief Extend sky range.
/// @details Keep the far plane beyond visible sky layers.
/// @param result Accumulated results for the current operation.
static void extendSkyRange(Frame& result)
{
    for (const Draw& draw : result.draws) {
        const std::shared_ptr<const DetailMaps>& maps = draw.surface.details;
        if ((maps != nullptr) && static_cast<bool>(maps->skyLayer) && std::isfinite(maps->skyRange))
            result.view.clipDistance = std::max(result.view.clipDistance, maps->skyRange);
    }
}

Frame extract(const World& world, View fallback, bool useCamera)
{
    Frame result { fallback, { }, { }, world.apertures };
    for (auto& [id, entity] : world.entities()) {
        if (!world.visible(id))
            continue;
        glm::mat4 model = world.matrix(id);
        glm::vec3 position(model[3]);
        if (entity.outgoing)
            result.draws.push_back({ id, model, *entity.outgoing, { entity.progress, 1 } });
        if (entity.surface.has_value() && (entity.progress > 0))
            result.draws.push_back({ id, model, *entity.surface, { 0, entity.progress } });
        if (entity.light)
            result.lights.push_back({ position, *entity.light, -glm::normalize(glm::vec3(model[2])) });
        if (useCamera && entity.camera.has_value()) {
            const Lens& lens = *entity.camera;
            glm::mat3 basis  = lens.viewRotation * glm::mat3(model);
            position.y += lens.eyeLift;
            result.view = { position, position - glm::normalize(basis[2]), glm::normalize(basis[1]), lens.verticalFov };
            useCamera   = false;
        }
    }
    extendSkyRange(result);
    return result;
}
}
