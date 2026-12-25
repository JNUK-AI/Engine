#include "Layout.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string_view>

namespace Courageous {
Arrangement arrangement()
{
    static const Arrangement value = [] {
        const char* setting     = std::getenv("COURAGEOUS_HANGAR");
        std::string_view option = static_cast<bool>(setting) ? setting : "";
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

bool Passage::obstructed(const Point& from, const Point& proposed, const Point& openings) const
{
    if ((entranceActive && door.blocks(proposed, walkerShape)) || bowDoor.blocks(proposed, openings.x, walkerShape))
        return true;
    for (const Orion::LiftRoute& hoist : hoists) {
        if (hoist.riding(from, walkerShape) || hoist.blocks(proposed, walkerShape))
            return true;
    }
    return false;
}

/// @brief Inside deck.
/// @details Check the usable footprint including curved ends and landings.
/// @param deck Input deck.
/// @param x Horizontal coordinate.
/// @param z Longitudinal coordinate.
/// @return Whether the walking centre fits within the supported footprint.
static bool insideDeck(const Platform& deck, float x, float z)
{
    bool inside = deck.area.contains(x, z, radius);
    if ((orion::exactEqual(deck.level, flight)) && (z < flightFore + radius)) {
        float across = x / (flightWidth / 2 - radius);
        float along  = std::min(0.f, z - flightFore) / (noseLength - radius);
        inside       = across * across + along * along <= 1;
    }
    if ((orion::exactEqual(deck.level, upper)) && (z < hangarFore + radius))
        inside = (z >= -length / 2 + radius) && (std::abs(x) < forecastleHalf(z) - radius);
    if ((orion::exactEqual(deck.level, bridge)) && (z > bridgeStair.route.end.z - radius))
        inside = (std::abs(x - bridgeStair.route.end.x) <= bridgeStair.route.halfWidth - radius)
            && (z <= bridgeStair.route.end.z);
    if ((orion::exactEqual(deck.level, bridge)) && (z < -29))
        inside = std::hypot(std::max(0.f, std::abs(x - 12) - .5f), z + 29) <= 2 - radius;
    return inside;
}

Point Passage::lowerLiftHeight(const Platform& deck, float x, float z, const Point& proposed) const
{
    if (orion::exactEqual(deck.level, lower)) {
        for (int i : { 0, 1 }) {
            if ((orion::exactEqual(hoists[i].fraction(1), 1)) && lowerLifts[i].contains(proposed))
                return { x, hoists[i].height() + eyes, z };
        }
    }
    return { x, deck.level + eyes, z };
}

Point Passage::tryMove(Point from, float dx, float dz, Point openings) const
{
    float x = from.x + dx;
    float z = from.z + dz;
    float y = from.y - eyes;
    Point proposed(x, from.y, z);
    if (obstructed(from, proposed, openings))
        return from;
    for (const Stairs& stair : stairs) {
        std::optional<Point> result = stair.route.step(from, x, z, walkerShape);
        if (result) {
            return *result;
        }
    }
    for (Platform deck : decks) {
        if (std::abs(y - deck.level) > walkerShape.step)
            continue;
        bool inside = insideDeck(deck, x, z);
        if (!inside || blocked(deck.level, x, z, radius)
            || (std::ranges::any_of(wings, [&](const WingPair& wing) { return wing.blocks(proposed); })))
            return from;
        return lowerLiftHeight(deck, x, z, proposed);
    }
    return from;
}

void Passage::operator()(
    Orion::Entity& entity, [[maybe_unused]] const Orion::Parameters& parameters, const Orion::Step& tick) const
{
    if ((orion::exactEqual(tick.time, 0)) && (arrangement() != Arrangement::Original)) {
        entity.transform.position = { -4.5f, upper + eyes, -2 };
        entity.transform.rotation = { 1, -148, 0 };
        if (arrangement() == Arrangement::Bow) {
            entity.transform.position = { -3, upper + eyes, -51 };
            entity.transform.rotation = { 1, -11, 0 };
        } else if (arrangement() == Arrangement::Lifts) {
            entity.transform.position = { -4, upper + eyes, -6 };
            entity.transform.rotation = { 7, -18, 0 };
        } else {
            // Original arrangement keeps the authored transform.
        }
    }
    Orion::WalkingMotion motion { 1.5f, 4.f };
    if (tick.controls.fast) {
        // Shorten the last stride before the first riser in either direction.
        for (const Stairs& stair : stairs) {
            if (stair.route.supports(entity.transform.position - Point(0, eyes, 0), 0.6f)) {
                motion.fastSpeed = 2.4f;
                break;
            }
        }
    }
    Point delta = motion.displacement(entity.transform, tick);
    // Resolve axes independently so the walker slides along bulkheads.
    entity.transform.position
        = tryMove(tryMove(entity.transform.position, delta.x, 0, tick.apertures), 0, delta.z, tick.apertures);
}
}
