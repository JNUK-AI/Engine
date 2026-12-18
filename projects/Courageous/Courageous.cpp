#include "Aircraft.h"
#include "Decks.h"
#include "Exterior.h"
#include "Machinery.h"
#include "Portals.h"

namespace Engine {
void extendProject(Registry& registry)
{
    using namespace Courageous;
    Geometry mesh;
    Passage path;
    Portholes crewPorts = crewPortholes();
    hull(mesh, crewPorts);
    mesh.publishExterior(registry, "Courageous hull");
    landingArea(mesh);
    mesh.publishExterior(registry, "Flight deck");
    lift(mesh);
    mesh.publishExterior(registry, "Aircraft lift");
    for (float level : { upper, lower }) {
        bool top = level == upper;
        plating(mesh, rgb(0x81898d), level, { -hangarHalf, hangarHalf, hangarFore, hangarAft });
        mesh.publish(registry, top ? "Upper hangar" : "Lower hangar");
        hangar(mesh, path, level);
        mesh.publish(registry, top ? "Upper gallery" : "Lower gallery");
    }
    accommodation(mesh, path, crewPorts);
    mesh.publish(registry, "Ship accommodation");
    machinery(mesh, path);
    mesh.publish(registry, "Machinery spaces");
    fittings(mesh);
    forecastle(mesh, path);
    mesh.publishExterior(registry, "Flying-off deck");
    island(mesh, path);
    mesh.publishExterior(registry, "Island");
    companionways(mesh);
    mesh.publish(registry, "Companionways");
    aircraft(registry);
    atlantic(mesh);
    mesh.publish(registry, "North Atlantic");
    mesh.box(enamel, { 0, 0, 0 }, { bowDoor.width, bowDoor.height, .14f });
    for (float x : { -1.95f, -1.f, 0.f, 1.f, 1.95f })
        mesh.box(steel, { x, 0, 0 }, { .075f, bowDoor.height, .21f });
    mesh.publish(registry, "Bow shutter");
    Surface leaf = registry.surface("Bow shutter");
    leaf.color = Point(1);
    leaf.roughness = .83f;
    Handling handling { { registry.surface("Swordfish body"), registry.surface("Swordfish port"), registry.surface("Swordfish starboard") } };
    registry.addSystem("Hangar machinery", Portals { leaf, std::move(handling), std::move(path), Sailor::build(registry) });
    // The attachment selects the walker and requests mouse capture. The world
    // system integrates movement with the moving lift and aircraft footprints.
    registry.addBehaviour("Deck walk", { }, [](Entity&, const Parameters&, const Step&) { }, MouseMode::Relative);
}
}
