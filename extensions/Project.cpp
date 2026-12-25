#include <cmath>
#include <numbers>
#include <orion/Simulation.h>

namespace orion {
// Example project code. The editor discovers these behaviours at startup.
void registerProject(Registry& registry)
{
    registry.addBehaviour(
        "Spin", { { "Degrees per second", 60 } }, [](Entity& entity, const Parameters& fields, const Step&) {
            float& yaw = entity.transform.rotation.y;
            yaw        = std::fmod(yaw + fields.at("Degrees per second") * float(Step::seconds), 360.f);
        });
    registry.addBehaviour(
        "Move", { { "Metres per second", 3 } }, [](Entity& entity, const Parameters& fields, const Step& step) {
            glm::vec3 displacement = step.input * fields.at("Metres per second") * float(Step::seconds);
            entity.transform.position += step.worldToParent * displacement;
        });
    registry.addBehaviour("Bob", { { "Height", .5f }, { "Frequency", 1 } },
        [origin = std::optional<float>()](Entity& entity, const Parameters& fields, const Step& step) mutable {
            float& y = entity.transform.position.y;
            if (!origin)
                origin = y;
            y = *origin
                + fields.at("Height") * float(std::sin(2 * std::numbers::pi * step.time * fields.at("Frequency")));
        });
#ifdef ORION_HAS_EXTENSION
    extendProject(registry);
#endif
}
}
