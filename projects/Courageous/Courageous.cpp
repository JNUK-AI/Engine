#include "Aircraft.h"
#include "Decks.h"
#include "Exterior.h"
#include "Machinery.h"

namespace Engine {
void extendProject(Registry& registry)
{
    using namespace Courageous;
    Geometry mesh;
    Passage path;
    Portholes crewPorts = crewPortholes();
    hull(mesh, crewPorts);
    mesh.publish(registry, "Courageous hull");
    landingArea(mesh);
    mesh.publish(registry, "Flight deck");
    lift(mesh);
    mesh.publish(registry, "Aircraft lift");
    for (float level : { upper, lower }) {
        bool top = level == upper;
        plating(mesh, top ? rgb(0x68777a) : rgb(0x556568), level, { -hangarHalf, hangarHalf, hangarFore, hangarAft });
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
    mesh.publish(registry, "Flying-off deck");
    island(mesh, path);
    mesh.publish(registry, "Island");
    companionways(mesh);
    mesh.publish(registry, "Companionways");
    aircraft(mesh, path);
    mesh.publish(registry, "Swordfish");
    atlantic(mesh);
    mesh.publish(registry, "North Atlantic");
    registry.addBehaviour("Deck walk", { }, std::move(path), MouseMode::Relative);
}
}
