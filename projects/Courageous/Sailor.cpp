#include "Sailor.h"
#include "Geometry.h"

namespace Courageous {
Sailor Sailor::build(Engine::Registry& registry)
{
    Geometry mesh;
    Colour wool = rgb(0x202c42), collar = rgb(0x395887), tape = rgb(0xeeeada);
    Colour skin = rgb(0xc58c68), bootLeather = rgb(0x141519);
    mesh.tube(wool, { 0, .81f, 0 }, { 0, 1.03f, 0 }, .158f, 16, .14f);
    mesh.tube(wool, { 0, .98f, 0 }, { 0, 1.39f, 0 }, .155f, 16, .19f);
    mesh.tube(wool, { 0, 1.39f, 0 }, { 0, 1.49f, 0 }, .19f, 16, .09f);
    mesh.tube(skin, { 0, 1.46f, 0 }, { 0, 1.57f, 0 }, .065f);
    mesh.tube(skin, { 0, 1.53f, -.015f }, { 0, 1.69f, 0 }, .074f, 16, .101f);
    mesh.tube(rgb(0x422f28), { 0, 1.575f, .029f }, { 0, 1.69f, .01f }, .072f, 16, .099f);
    mesh.tube(bootLeather, { 0, 1.664f, 0 }, { 0, 1.717f, 0 }, .107f, 24, .112f);
    mesh.tube(wool, { 0, 1.714f, 0 }, { 0, 1.762f, 0 }, .112f, 24, .151f);
    mesh.tube(wool, { 0, 1.762f, 0 }, { 0, 1.78f, 0 }, .151f, 24, .117f);
    // Square blue collar with three rows of white tape across the back.
    mesh.box(collar, { 0, 1.318f, .189f }, { .366f, .25f, .014f });
    mesh.quad(collar, { -.183f, 1.443f, .196f }, { .183f, 1.443f, .196f }, { .17f, 1.49f, 0 }, { -.17f, 1.49f, 0 });
    for (float inset : { .012f, .024f, .036f }) {
        mesh.box(tape, { 0, 1.193f + inset, .197f }, { .366f - 2 * inset, .005f, .002f });
        for (float side : { -1.f, 1.f })
            mesh.box(tape, { side * (.183f - inset), 1.318f + inset / 2, .197f }, { .005f, .25f - inset, .002f });
    }
    for (float side : { -1.f, 1.f }) {
        mesh.tube(skin, { side * .092f, 1.59f, 0 }, { side * .096f, 1.645f, 0 }, .017f);
        mesh.tube(collar, { side * .16f, 1.45f, 0 }, { side * .025f, 1.24f, -.19f }, .031f);
    }
    mesh.tube(bootLeather, { 0, 1.26f, -.19f }, { 0, 1.07f, -.18f }, .026f, 8, .015f);
    mesh.publish(registry, "Naval rating");
    mesh.tube(wool, { 0, .05f, 0 }, { 0, .09f, 0 }, .083f, 12, .044f);
    mesh.tube(wool, { 0, .05f, 0 }, { 0, -.31f, .022f }, .083f, 12, .062f);
    mesh.tube(wool, { 0, -.3f, .022f }, { 0, -.55f, -.015f }, .064f, 12, .051f);
    mesh.tube(skin, { 0, -.55f, -.015f }, { 0, -.66f, -.03f }, .042f, 10, .035f);
    mesh.publish(registry, "Jumper sleeve");
    mesh.tube(wool, { 0, .04f, 0 }, { 0, -.42f, 0 }, .099f, 12, .073f);
    mesh.tube(wool, { 0, -.42f, 0 }, { 0, -.82f, 0 }, .073f, 12, .101f);
    mesh.tube(bootLeather, { 0, -.83f, .045f }, { 0, -.843f, -.173f }, .067f, 12, .057f);
    mesh.publish(registry, "Bell bottoms");
    Sailor sailor { { registry.surface("Naval rating"), registry.surface("Jumper sleeve"), registry.surface("Bell bottoms") } };
    for (Engine::Surface& part : sailor.parts)
        part.color = Point(1);
    sailor.figure.shoulder = { .212f, 1.39f, 0 };
    sailor.figure.hip = { .098f, .9f, 0 };
    sailor.figure.armSpread = 4;
    return sailor;
}

void Sailor::begin(Engine::World& world, Engine::Id camera, bool pressed)
{
    perspective.begin(world.at(camera).transform, pressed);
    start = world.at(camera).transform.position;
    if (perspective.following() && !figure.body)
        figure.create(world, parts);
    if (figure.body)
        world.at(figure.body).enabled = perspective.following();
}

void Sailor::follow(Engine::World& world, Engine::Id camera, const Passage& path)
{
    Engine::Transform& view = world.at(camera).transform;
    Point delta = view.position - start;
    figure.pose(world, view, eyes, glm::length(glm::vec2(delta.x, delta.z)));
    const Engine::Transform& body = world.at(figure.body).transform;
    Point back = Engine::FollowCamera::backward(view);
    // A moving lift locks walking, but the camera can still travel inside its outline.
    int platform = -1;
    for (int i : { 0, 1 }) {
        float travel = world.apertures[i + 1];
        if (aircraftLifts[i].riding(view.position, travel, walkerShape))
            platform = i;
    }
    Point probe = view.position;
    float reach = 0;
    for (int i = 0; i < 25; ++i) {
        Point next = probe + .1f * back;
        if (platform < 0)
            next = path.tryMove(probe, .1f * back.x, .1f * back.z, world.apertures);
        else if (!aircraftLifts[platform].contains(next))
            break;
        if (next == probe)
            break;
        probe = next;
        reach += .1f;
    }
    // Keep the camera below the deckhead without pitching the sailor out of frame.
    bool below = body.position.y < 0;
    world.at(figure.body).enabled = perspective.place(view, reach, below ? -20.f : -48.f, below ? .32f : 2.f);
}
}
