#include "Layout.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string_view>

namespace Courageous {
Arrangement arrangement()
{
    static const Arrangement value = [] {
        const char* setting = std::getenv("COURAGEOUS_HANGAR");
        std::string_view option = setting ? setting : "";
        if (option == "closed")
            return Arrangement::Closed;
        if (option == "bow")
            return Arrangement::Bow;
        if (option == "lifts")
            return Arrangement::Lifts;
        return Arrangement::Original;
    }();
    return value;
}

float forecastleHalf(float z)
{
    return z < -91 ? .2f + 10.f * (z + length / 2) / (length / 2 - 91) : 11.6f + .056f * (z - hangarFore);
}

bool IslandDoor::blocks(Point eye, float degrees) const
{
    if (!active || std::abs(eye.y - eyes) > walkerShape.step)
        return false;
    float angle = glm::radians(degrees);
    Point axis(std::sin(angle), 0, std::cos(angle));
    Point delta = eye - hinge;
    delta.y = 0;
    Point nearest = axis * std::clamp(glm::dot(delta, axis), 0.f, leafWidth);
    return glm::length(delta - nearest) < radius + .15f;
}

Point Passage::tryMove(Point from, float dx, float dz, Point openings) const
{
    float x = from.x + dx, z = from.z + dz;
    float y = from.y - eyes;
    Point proposed(x, from.y, z);
    if (door.blocks(proposed, door.yaw) || bowDoor.blocks(proposed, openings.x, walkerShape))
        return from;
    for (int i = 0; i < 2; ++i) {
        const Engine::Lift& lift = aircraftLifts[i];
        float travel = openings[i + 1];
        if (lift.riding(from, travel, walkerShape) || lift.blocks(proposed, travel, walkerShape))
            return from;
    }
    for (const Stairs& stair : stairs) {
        if (std::optional<Point> result = stair.route.step(from, x, z, walkerShape))
            return *result;
    }
    for (Platform deck : decks) {
        if (std::abs(y - deck.level) > walkerShape.step)
            continue;
        bool inside = deck.area.contains(x, z, radius);
        if (deck.level == flight && z < flightFore + radius) {
            float across = x / (flightWidth / 2 - radius);
            float along = std::min(0.f, z - flightFore) / (noseLength - radius);
            inside = across * across + along * along <= 1;
        }
        if (deck.level == upper && z < hangarFore + radius)
            inside = z >= -length / 2 + radius && std::abs(x) < forecastleHalf(z) - radius;
        if (deck.level == bridge && z > bridgeStair.route.end.z - radius)
            inside = std::abs(x - bridgeStair.route.end.x) <= bridgeStair.route.halfWidth - radius && z <= bridgeStair.route.end.z;
        if (deck.level == bridge && z < -29)
            inside = std::hypot(std::max(0.f, std::abs(x - 12) - .5f), z + 29) <= 2 - radius;
        if (!inside || blocked(deck.level, x, z, radius)
            || std::ranges::any_of(wings, [&](const WingPair& wing) { return wing.blocks(proposed); }))
            return from;
        return { x, deck.level + eyes, z };
    }
    return from;
}

void Passage::operator()(Engine::Entity& entity, [[maybe_unused]] const Engine::Parameters& parameters, const Engine::Step& tick) const
{
    Engine::Transform& pose = entity.transform;
    if (tick.time == 0 && arrangement() != Arrangement::Original) {
        pose.position = { -4.5f, upper + eyes, -2 };
        pose.rotation = { 1, -148, 0 };
        if (arrangement() == Arrangement::Bow) {
            pose.position = { -3, upper + eyes, -51 };
            pose.rotation = { 1, -11, 0 };
        } else if (arrangement() == Arrangement::Lifts) {
            pose.position = { -4, upper + eyes, -6 };
            pose.rotation = { 7, -18, 0 };
        }
    }
    Engine::WalkingMotion motion { 1.5f, 4.f };
    if (tick.controls.fast) {
        // Shorten the last stride before the first riser in either direction.
        for (const Stairs& stair : stairs) {
            if (stair.route.supports(pose.position - Point(0, eyes, 0), .6f)) {
                motion.fastSpeed = 2.4f;
                break;
            }
        }
    }
    Point delta = motion.displacement(pose, tick);
    // Resolve axes independently so the walker slides along bulkheads.
    pose.position = tryMove(tryMove(pose.position, delta.x, 0, tick.apertures), 0, delta.z, tick.apertures);
}
}
