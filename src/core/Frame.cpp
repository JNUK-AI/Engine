#include <engine/Frame.h>
#include <glm/gtc/matrix_transform.hpp>

namespace Engine {
glm::mat4 View::view() const
{
    return glm::lookAt(eye, target, up);
}

glm::mat4 View::projection(float aspect) const
{
    return glm::perspective(glm::radians(verticalFov), aspect, .03f, 2000.f);
}

Frame extract(const World& world, View fallback, bool useCamera)
{
    Frame result { fallback, { }, { }, world.apertures };
    for (auto& [id, entity] : world.entities()) {
        if (!world.visible(id))
            continue;
        glm::mat4 model = world.matrix(id);
        glm::vec3 position(model[3]);
        if (entity.surface)
            result.draws.push_back({ id, model, *entity.surface });
        if (entity.light)
            result.lights.push_back({ position, *entity.light });
        if (useCamera && entity.camera) {
            result.view = { position, position - glm::normalize(glm::vec3(model[2])), glm::normalize(glm::vec3(model[1])), entity.camera->verticalFov };
            useCamera = false;
        }
    }
    return result;
}
}
