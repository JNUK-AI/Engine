#include <algorithm>
#include <cmath>
#include <numbers>
#include <orion/Simulation.h>

namespace orion {
// Optional project module. Its key and fields appear in the editor automatically.
void extendProject(Registry& registry)
{
    registry.addBehaviour("Pulse", { { "Frequency", 1 }, { "Amount", .15f } },
        [initial = std::optional<glm::vec3>()](Entity& entity, const Parameters& settings, const Step& step) mutable {
            if (!initial)
                initial = entity.transform.scale;
            double phase           = 2 * std::numbers::pi * settings.at("Frequency") * step.time;
            float amount           = std::clamp(settings.at("Amount"), 0.f, .9f);
            entity.transform.scale = *initial * (1 + amount * float(std::sin(phase)));
        });
}
}
