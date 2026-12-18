#pragma once
#include "Portholes.h"

namespace Courageous {
/// @brief Lay deck plating around open wells.
/// @details Splits boards around stair and lift cutouts and emits side faces only on exposed edges.
/// @param g Mesh receiving the plating.
/// @param colour Base paint for the boards.
/// @param level Top surface elevation in metres.
/// @param area Deck footprint in ship coordinates.
inline void plating(Geometry& g, Colour colour, float level, Bounds area)
{
    std::vector<Bounds> openings;
    for (Stairs s : stairs) {
        if (level == s.aftLevel && level > s.foreLevel)
            openings.push_back({ s.x - stairHalf, s.x + stairHalf, s.aft - run, s.aft });
    }
    if (level == flight) {
        for (float z : liftStations) {
            for (Bounds section : liftSections)
                openings.push_back({ section.left, section.right, z + section.fore, z + section.aft });
        }
    }
    std::ranges::sort(openings, { }, &Bounds::fore);
    unsigned index = 0;
    auto top = [&](Point p) {
        Finish finish = level == flight || level == mess ? Finish::Deck : Finish::Plate;
        glm::vec2 uv = coordinates(finish, p, { 0, 1, 0 });
        float tone = .94f + .045f * Texture::grain(index, 31);
        if (level == flight) {
            // Break the repeat along neighbouring planks, including across well cutouts.
            uv.y = uv.y * (1 + .18f * Texture::grain(index, 37)) + Texture::grain(index, 53);
            float edge = glm::smoothstep(10.f, 14.f, std::abs(p.x));
            float tracks = 1 - glm::smoothstep(.1f, .95f, std::abs(std::abs(p.x) - 1.3f));
            tone -= .17f * edge + .13f * tracks;
        } else {
            // Accumulated grime along the feet of the bulkheads.
            float distance = std::min(p.x - area.left, area.right - p.x);
            tone *= .74f + .26f * glm::smoothstep(0.f, 1.5f, distance);
        }
        return Engine::Vertex { p, { 0, 1, 0 }, colour * tone, 0, 1, uv, unsigned(finish) };
    };
    auto slab = [&](float l, float r, float f, float a) {
        if (r <= l || a <= f)
            return;
        // Only expose vertical faces at an opening or the outer edge. Internal
        // board faces otherwise bleed through the deck in a distant overview.
        Point down(0, -.30f, 0);
        Point lf(l, level, f), rf(r, level, f), la(l, level, a), ra(r, level, a);
        g.patch({ top(lf), top(la), top(ra), top(rf) });
        g.quad({ steel, Finish::Plate }, lf + down, la + down, ra + down, rf + down);
        g.quad(steel, lf, rf, rf + down, lf + down);
        g.quad(steel, la, ra, ra + down, la + down);
        if (l == area.left || std::ranges::any_of(openings, [l](Bounds hole) { return l == hole.right; }))
            g.quad(steel, lf, la, la + down, lf + down);
        if (r == area.right || std::ranges::any_of(openings, [r](Bounds hole) { return r == hole.left; }))
            g.quad(steel, rf, ra, ra + down, rf + down);
    };
    // Deck boards run fore and aft. Vary their tone without a coplanar overlay.
    for (float l = area.left; l < area.right;) {
        float r = std::min(l + (level == flight ? .24f : 2.f), area.right);
        ++index;
        float f = area.fore;
        for (Bounds hole : openings) {
            if (hole.right <= l || hole.left >= r)
                continue;
            slab(l, r, f, hole.fore);
            slab(l, std::min(r, hole.left), hole.fore, hole.aft);
            slab(std::max(l, hole.right), r, hole.fore, hole.aft);
            f = hole.aft;
        }
        slab(l, r, f, area.aft);
        l = r;
    }
}

/// @brief Build companionways between decks.
/// @details Uses the walking layout for landings and aligns treads, rails and destination signs with each
/// route.
/// @param g Mesh receiving all stair assemblies.
inline void companionways(Geometry& g)
{
    for (Stairs stair : stairs) {
        auto [x, z, aft, fore, name] = stair;
        float high = std::max(aft, fore);
        float low = std::min(aft, fore);
        float back = high == aft ? z - run : z;
        float landing = high == aft ? z : z - run;
        float underside = high - (high == bridge ? .32f : .30f);
        int count = int(std::ceil((high - low) / .2f));
        for (int i = 0; i < count; ++i) {
            float h = std::lerp(aft, fore, (i + .5f) / count);
            float depth = run / count;
            float station = z - (i + .5f) * depth;
            g.box(steel, { x, h - .11f, station }, { 2 * stairHalf, .22f, depth });
            g.raised(brass, { x, h, station + std::copysign(depth / 2 - .02f, fore - aft) }, { 2 * stairHalf, .008f, .04f });
            // Fit each side panel below its tread. A single sloping triangle
            // cuts across the exposed steel ends of the steps.
            float top = h - .22f;
            if (top > low) {
                float a = z - i * depth, b = z - (i + 1) * depth;
                for (float edge : { x - stairHalf, x + stairHalf })
                    g.quad(grey, { edge, low, a }, { edge, low, b }, { edge, top, b }, { edge, top, a });
            }
        }
        for (float edge : { x - stairHalf, x + stairHalf }) {
            if (high != bridge)
                g.rail({ edge, high, z - run }, { edge, high, z }, brass);
            g.rail({ edge, aft, z }, { edge, fore, z - run }, brass);
        }
        if (high != bridge) {
            g.rail({ x - stairHalf, high, back }, { x + stairHalf, high, back }, brass);
            g.sign(name, { x, high + .73f, back + .06f }, .07f);
            g.sign(high == flight ? "FLIGHT" : high == upper ? "UPPER"
                                                             : "LOWER",
                { x - stairHalf - .18f, low + .75f, back - .06f }, .034f, { -1, 0, 0 });
        } else
            g.sign(name, { x, high - .4f, z - run + .07f }, .07f);
        // The landing slab already closes the top of this end wall.
        g.box(grey, { x, (underside + low) / 2, landing + std::copysign(.04f, aft - fore) }, { 2 * stairHalf, underside - low, .08f });
    }
}

/// @brief Support the flight deck overhang.
/// @details Seats the brace in plates on the deck underside and hangar wall, turning the foot onto an end
/// bulkhead beyond the side plating.
/// @param g Mesh receiving brace and mounting plates.
/// @param side Negative one for port, positive one for starboard.
/// @param z Deck attachment station in metres.
inline void deckBrace(Geometry& g, float side, float z)
{
    Point head(side * (flightWidth / 2 - .24f), -.41f, z);
    g.box(steel, head, { .42f, .24f, .4f }, 0, Caps::Bottom);

    // Beyond the side plating, turn the foot onto the end bulkhead.
    // Seat both tube caps inside their plates, clear of the gallery windows.
    Point base(side * 12.17f, -2.2f, z);
    Point plate(.18f, .50f, .42f);
    if (z < hangarFore || z > hangarAft) {
        base.x = side * 11.6f;
        base.z = z < hangarFore ? hangarFore - .18f : hangarAft + .18f;
        std::swap(plate.x, plate.z);
    }
    g.box(steel, base, plate);
    g.tube(grey, base, head, .075f, 12);
}

/// @brief Carry the flight deck beyond the aft hangar wall.
/// @details Two braced frames project from the jambs to the transverse lattice girder.
/// All attachment points are in ship coordinates, in metres.
/// @param g Mesh receiving the cantilever and aft edge fittings.
inline void sternTruss(Geometry& g)
{
    constexpr float root = hangarAft + .24f;
    constexpr float end = flightAft - .2f;
    constexpr float span = end - root;
    g.box(grey, { 0, -1.1f, end }, { 27.8f, .22f, .32f });
    g.box(steel, { 0, -.42f, end }, { 27.8f, .24f, .36f });
    for (int i = -12; i < 12; ++i) {
        float x = i * 1.15f;
        g.tube(grey, { x, -1.1f, end }, { x, -.42f, end }, .052f);
        g.tube(pale, { x, i % 2 ? -.42f : -1.1f, end }, { x + 1.15f, i % 2 ? -1.1f : -.42f, end }, .06f);
        if (i % 2 == 0)
            g.box(steel, { x, -.46f, root + span / 2 }, { .15f, .32f, span });
    }
    g.box(grey, { 0, -.85f, root }, { 24, .52f, .42f });
    for (float side : { -1.f, 1.f }) {
        float x = side * 7.65f;
        Point footPoint(x, -5.28f, root);
        g.box(grey, { x, -3, root }, { .56f, 5.4f, .56f });
        g.box(steel, { x, -5.32f, root }, { 1, .46f, .9f });
        g.box(grey, { x, -.78f, root + span / 2 }, { .45f, .86f, span });
        g.tube(grey, footPoint, { x, -1, end }, .24f, 8);
        g.tube(grey, footPoint, { side * 11.75f, -1, end }, .2f, 8);
        // The stern elevation shows a shallow peaked girder with short knees.
        constexpr float face = hangarAft + .78f;
        Point knee(x, -3.33f, face);
        g.tube(grey, { 0, -1.8f, face }, knee, .21f, 8);
        g.tube(pale, { 0, -1.61f, face }, knee + Point(0, .19f, 0), .065f, 6);
        g.tube(grey, footPoint, knee, .18f, 8);
        g.tube(grey, knee, { x, -.85f, root }, .16f, 8);
        for (float offset : { 0.f, 3.f, 6.f }) {
            if (offset == 0 && side < 0)
                continue;
            g.tube(steel, { side * offset, -1.8f - offset * .2f, face }, { side * offset, -.85f, root }, .065f);
        }
        g.tube(grey, footPoint, { side * 12, -.86f, root }, .19f, 8);
        g.tube(grey, { x, -2.55f, root }, { side * 3.2f, -1.08f, end }, .15f, 8);
        g.box(grey, { side * 9, -.76f, root + span / 2 }, { .22f, .92f, span });
        for (int i = 1; i < 4; ++i) {
            float t = i / 4.f;
            float z = root + t * span;
            g.tube(steel, { x, -5.28f + 4.28f * t, z }, { x, -.8f, z }, .095f);
        }
    }
}

/// @brief Build the flight deck and landing markings.
/// @details Leaves the lift wells open for separately registered platforms and braces the overhang.
/// @param g Mesh receiving the flight deck.
inline void landingArea(Geometry& g)
{
    constexpr Colour deck = rgb(0x626566);
    plating(g, deck, flight, decks[0].area);
    sternTruss(g);
    // A pale crescent wraps the darker centre of the projecting bow.
    Point centre(0, 0, flightFore);
    Point down(0, -.3f, 0);
    auto nose = [&](int i, float scale) {
        float angle = glm::pi<float>() * i / 48;
        return centre + scale * Point(flightWidth / 2 * std::cos(angle), 0, -noseLength * std::sin(angle));
    };
    for (int i = 0; i < 48; ++i) {
        Point a = nose(i, 1), b = nose(i + 1, 1);
        Point c = nose(i, .65f), d = nose(i + 1, .65f);
        g.triangle({ deck, Finish::Deck }, centre, c, d);
        g.quad(pale, c, a, b, d);
        g.quad(steel, a, a + down, b + down, b);
        g.triangle(steel, centre + down, b + down, a + down);
    }
    constexpr float ringStation = 67;
    auto ring = [](int i, float r) {
        float angle = glm::two_pi<float>() * i / 80;
        return Point(r * std::cos(angle), .046f, ringStation - r * std::sin(angle));
    };
    for (int i = 0; i < 80; ++i)
        g.quad(white, ring(i, 6.25f), ring(i, 6.85f), ring(i + 1, 6.85f), ring(i + 1, 6.25f));
    for (float side : { -1.f, 1.f }) {
        float x = side * flightWidth * .5f;
        g.box(steel, { x - side * .075f, -.23f, (flightAft + flightFore) / 2 }, { .15f, .5f, flightAft - flightFore });
        g.raised(white, { side * 7.25f, 0, 37.5f }, { .58f, .04f, 135 });
        g.tube(grey, { side * 9, upper, -72 }, { side * 9, -.28f, -72 }, .19f);
        for (float z = flightFore + 1; z < flightAft; z += 4) {
            g.box(dark, { x * .98f, .025f, z }, { .25f, .06f, .65f });
            g.box(brass, { x * .98f, .061f, z }, { .18f, .018f, .38f }, .7f);
            deckBrace(g, side, z);
        }
        // Paired catapult tracks forward and transverse arrestor wires aft.
        float track = side * 6.15f;
        g.raised(steel, { track, 0, -53.5f }, { 2.8f, .028f, 36 });
        g.raised(black, { track, .028f, -53.5f }, { .48f, .04f, 36 });
        for (float offset : { -.15f, .15f })
            g.raised(grey, { track + offset, .068f, -53.5f }, { .08f, .055f, 36 });
        for (float z = 36; z < 97; z += 5) {
            if (std::abs(z - liftStations[1]) < liftLength / 2 + .25f || std::abs(z - ringStation) < 7)
                continue;
            g.box(steel, { side * 12.1f, .11f, z }, { .65f, .24f, .5f });
            g.tube(black, { 0, .05f, z }, { side * 12.1f, .14f, z }, .035f);
        }
    }
    float start = -75;
    for (float z : liftStations) {
        float end = z - liftLength / 2;
        g.raised(white, { 0, 0, (start + end) / 2 }, { .25f, .036f, end - start });
        start = z + liftLength / 2;
    }
    g.raised(white, { 0, 0, (start + 105) / 2 }, { .25f, .036f, 105 - start });
}

/// @brief Build a lift platform at the local origin.
/// @details The project positions instances of this mesh at the lift stations.
/// @param g Mesh receiving the platform and raised markings.
inline void lift(Geometry& g)
{
    constexpr float stripe = .16f;
    for (Bounds section : liftSections) {
        float centre = (section.fore + section.aft) / 2;
        float depth = section.aft - section.fore;
        g.box({ rgb(0x525d60), Finish::Plate }, { 0, -.16f, centre }, { section.right - section.left, .32f, depth });
        for (float side : { -1.f, 1.f })
            g.raised(pale, { side * (section.right - stripe / 2), 0, centre }, { stripe, .029f, depth });
    }
    // The transverse lines follow only the exposed parts of each step.
    constexpr Bounds waist = liftSections[1];
    for (Bounds end : { liftSections[0], liftSections[2] }) {
        bool forward = end.fore < waist.fore;
        float inset = forward ? stripe / 2 : -stripe / 2;
        float tip = forward ? end.fore : end.aft;
        float shoulder = forward ? waist.fore : waist.aft;
        g.raised(pale, { 0, 0, tip + inset }, { 2 * (end.right - stripe), .029f, stripe });
        for (float side : { -1.f, 1.f }) {
            float x = (end.right + waist.right) / 2 - stripe;
            g.raised(pale, { side * x, 0, shoulder + inset }, { waist.right - end.right, .029f, stripe });
        }
    }
    g.raised(white, { 0, 0, 0 }, { .25f, .036f, liftLength });
}

/// @brief Build a painted bulkhead and its collision footprint.
/// @details Adjacent paint bands share boundaries. Optional openings pierce both skins while the wall still
/// blocks walking.
/// @param g Mesh receiving the wall.
/// @param path Walking constraints for this deck.
/// @param y Deck elevation in metres.
/// @param x Centre X in metres.
/// @param z Centre Z in metres.
/// @param width Full transverse span in metres.
/// @param depth Full longitudinal span in metres.
/// @param height Wall height above deck in metres.
/// @param ports Optional row of openings borrowed during construction.
inline void bulkhead(Geometry& g, Passage& path, float y, float x, float z, float width, float depth, float height, const Portholes* ports = nullptr)
{
    path.block(y, x, z, width, depth);
    // Each band owns its part of the wall, including the door reveals.
    auto band = [&](Colour paint, float bottom, float top, Caps caps) {
        g.box({ paint, Finish::Plate }, { x, y + (bottom + top) / 2, z }, { width, top - bottom, depth }, 0, caps);
    };
    // Only perimeter walls can project beyond the floor or ceiling.
    Bounds area = y == mess ? decks[3].area : decks[1].area;
    bool outside = !area.contains(x - width / 2, z - depth / 2, 0) || !area.contains(x + width / 2, z + depth / 2, 0);
    band(dark, 0, .16f, outside ? Caps::Bottom : Caps::None);
    band(teal, .16f, 1.1f, Caps::None);
    if (ports) {
        // Retain the full collision footprint and cut both skins of the wall.
        Point fore(x - width / 2, y + 1.1f, z - depth / 2);
        Point aft(x - width / 2, y + 1.1f, z + depth / 2);
        Point across(width, 0, 0), up(0, height - 1.1f, 0);
        ports->plate(g, pale, fore, aft, y + height);
        ports->plate(g, pale, fore + across, aft + across, y + height);
        for (Point end : { fore, aft })
            g.quad(pale, end, end + across, end + across + up, end + up);
        g.quad(pale, fore + up, aft + up, aft + across + up, fore + across + up);
        return;
    }
    band(pale, 1.1f, height, outside ? Caps::Top : Caps::None);
}

/// @brief Check clearance beneath a stairwell.
/// @details Allows extra longitudinal clearance near the landings when placing fittings.
/// @param x Transverse coordinate in metres.
/// @param z Longitudinal coordinate in metres.
/// @param level Elevation of the candidate deck in metres.
/// @return True if the location is under a stair opening on this level.
inline bool belowOpening(float x, float z, float level)
{
    return std::ranges::any_of(stairs, [&](Stairs stair) {
        return stair.foreLevel == level && std::abs(stair.x - x) < stairHalf && z >= stair.aft - run - .5f && z <= stair.aft + .5f;
    });
}

/// @brief Build a flanged transverse beam with lightening holes.
/// @details Each metre of the central web joins a rectangular perimeter to an octagonal bore.
/// Solid ends retain the seats for the diagonal braces.
/// @param g Mesh receiving the steelwork.
/// @param y Height of the web centre in metres.
/// @param z Beam station in metres.
inline void hangarBeam(Geometry& g, float y, float z)
{
    for (float side : { -1.f, 1.f }) {
        g.box(steel, { 0, y + side * .17f, z }, { 15.24f, .04f, .28f });
        g.box(grey, { side * 6.31f, y, z }, { 2.62f, .3f, .24f });
    }
    constexpr Point corners[] = { { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { -1, 1, 0 },
        { -1, 0, 0 }, { -1, -1, 0 }, { 0, -1, 0 }, { 1, -1, 0 } };
    // A single two-sided sheet keeps the repeated webs inexpensive in shadow views.
    for (int cell = -5; cell < 5; ++cell) {
        Point centre(cell + .5f, y, z);
        for (int i = 0; i < 8; ++i) {
            Point a = corners[i], b = corners[(i + 1) % 8];
            Point p = centre + glm::normalize(a) * .115f, q = centre + glm::normalize(b) * .115f;
            Point u = centre + a * Point(.5f, .15f, 0), v = centre + b * Point(.5f, .15f, 0);
            g.quad(grey, p, q, v, u);
        }
    }
}

/// @brief Fit a raised service gallery inside the hangar.
/// @details Wall brackets carry the deck above the door heads. Interrupt the gallery at each aircraft
/// bay to keep posts and handrails outside the unfolded wings.
/// @param g Mesh receiving the fixed gallery.
/// @param level Hangar floor height in metres.
/// @param side Negative one for port, positive one for starboard.
inline void serviceGallery(Geometry& g, float level, float side)
{
    float y = level + 2.78f;
    float edge = side * 6.45f;
    float start = hangarFore + .4f;
    auto section = [&](float end) {
        float mid = (start + end) / 2;
        g.box({ steel, Finish::Plate }, { side * 6.98f, y - .07f, mid }, { 1.1f, .14f, end - start });
        g.box(grey, { edge, y + .065f, mid }, { .08f, .13f, end - start });
        g.rail({ edge, y, start }, { edge, y, end }, grey);
        for (float z : { start, end })
            g.rail({ edge, y, z }, { side * 7.5f, y, z }, grey);
        for (float z = start + 1; z < end; z += 2.5f) {
            Point wall(side * 7.53f, y - .14f, z);
            g.triangle(steel, wall, { edge, wall.y, z }, wall - Point(0, .4f, 0));
        }
    };
    for (Point aircraft : aircraftPositions) {
        if (aircraft.y != level)
            continue;
        section(aircraft.z - 2.5f);
        start = aircraft.z + 2;
    }
    section(hangarAft - .6f);
}

/// @brief Fit out a hangar and its side galleries.
/// @details Builds walls and fittings against the shared stair layout and records obstructions as it goes.
/// @param g Mesh receiving the interior.
/// @param path Walking constraints for solid fittings.
/// @param level Upper or lower hangar elevation in metres.
inline void hangar(Geometry& g, Passage& path, float level)
{
    float mid = (hangarFore + hangarAft) / 2;
    float span = hangarAft - hangarFore;
    constexpr float height = 4.88f;
    Portholes ports { level + 1.66f, .22f, { } };
    for (float z = hangarFore + 3; z < hangarAft; z += 4)
        ports.stations.push_back(z);
    for (float side : { -1.f, 1.f }) {
        float x = side * hangarHalf;
        plating(g, steel, level, { side < 0 ? -12 : x, side < 0 ? x : 12, hangarFore, hangarAft });
        bulkhead(g, path, level, side * 12, mid, .18f, span, height, &ports);
        // Breaks in the longitudinal bulkheads connect the hangars to both galleries.
        float start = hangarFore;
        for (float door : { -60.f, -40.f, -30.f, 0.f, 10.f, 20.f, 30.f, 54.f, 82.f, 98.f }) {
            bulkhead(g, path, level, x, (start + door - 1.25f) / 2, .18f, door - 1.25f - start, height);
            constexpr float opening = 2.52f;
            g.box(steel, { x, level + (height + opening) / 2, door }, { .28f, height - opening, 2.5f });
            for (float z : { door - 1.23f, door + 1.23f })
                g.box(brass, { x, level + opening / 2, z }, { .28f, opening, .09f });
            g.sign(level == upper ? "UPPER" : "LOWER", { x + side * .16f, level + 2.95f, door }, .07f, { 0, 0, -side });
            start = door + 1.25f;
        }
        bulkhead(g, path, level, x, (start + hangarAft) / 2, .18f, hangarAft - start, height);
        serviceGallery(g, level, side);
        // Run the pipes above the aircraft and below the diagonal braces.
        for (float offset : { 0.f, .32f, .57f }) {
            float pipe = side * (6.42f + offset);
            g.tube(offset == 0 ? signal : steel, { pipe, level + 3.92f, hangarFore }, { pipe, level + 3.92f, hangarAft }, .086f);
        }
        g.raised(brass, { side * 5.85f, level, mid }, { .085f, .018f, span });
        for (float z : ports.stations) {
            g.box(steel, { side * 7.4f, level + 2.35f, z }, { .19f, 4.7f, .22f }, 0, Caps::None);
            g.tube(steel, { side * 7.4f, level + 3.99f, z }, { side * 5.65f, level + 4.7f, z }, .1f);
            g.ceilingLamp({ side * 3.45f, level + height - .38f, z }, .6f, .22f);
            if (!belowOpening(side * 10, z, level))
                g.ceilingLamp({ side * 10, level + height, z }, .42f, .26f);
            ports.fit(g, side, z, 11.83f, 12.18f);
        }
        for (float z = -62.4f; z < hangarAft; z += 8) {
            float xOut = side * 11.81f;
            // At a stairwell the beam ends at the outer edge of the opening.
            bool atStairs = belowOpening(side * 10, z, level);
            float inner = atStairs ? 10 + stairHalf : hangarHalf;
            constexpr float outer = 11.93f;
            g.box(steel, { side * (inner + outer) / 2, level + height - .12f, z }, { outer - inner, .24f, .22f }, 0, Caps::Bottom);
            g.box(steel, { xOut, level + 2.41f, z }, { .24f, 4.82f, .20f }, 0, Caps::None);
            float head = atStairs ? inner + .2f : 11.f;
            g.tube(grey, { xOut, level + 3.32f, z }, { side * head, level + height - .12f, z }, .075f);
            g.box(grey, { xOut, level + 2.44f, z }, { .38f, .25f, .18f });
            g.tube(steel, { xOut, level + .45f, z + .22f }, { xOut, level + 1.44f, z + .22f }, .086f);
            g.tube(signal, { xOut, level + 1.44f, z + .22f }, { side * 11.64f, level + 1.44f, z + .22f }, .14f, 12);
        }
        for (float z : { -49.f, -21.f, 15.f, 43.f, 75.f }) {
            g.sign(side < 0 ? "BOW >" : "< BOW", { side * 11.87f, level + 1.64f, z - .78f }, .059f, { 0, 0, side });
            g.sign(side < 0 ? "< AFT" : "AFT >", { side * 11.87f, level + 1.64f, z + .78f }, .059f, { 0, 0, side });
        }
        g.tube(signal, { side * 11.7f, level + 2.42f, hangarFore }, { side * 11.7f, level + 2.42f, hangarAft }, .065f);
    }
    for (float z = hangarFore + 3; z < hangarAft; z += 4)
        hangarBeam(g, level + height - .19f, z);
    for (float x : { -4.6f, -1.6f, 1.6f, 4.6f })
        g.box(steel, { x, level + 4.46f, mid }, { .12f, .08f, span });
    if (level == lower) {
        // Leave the lower bay open to daylight. The walkable floor ends at the sill.
        for (float side : { -1.f, 1.f }) {
            bulkhead(g, path, level, side * 9.5f, hangarAft, 5, .2f, height);
            g.box(grey, { side * 7.32f, level + 2.4f, hangarAft + .28f }, { .64f, 4.8f, .4f });
            for (int i = 0; i < 4; ++i)
                g.box(steel, { side * (7.12f + .14f * i), level + 2.2f, hangarAft + .5f }, { .07f, 4.4f, .08f });
        }
        g.box(grey, { 0, level + 4.62f, hangarAft }, { 14, .52f, .35f });
        g.box(steel, { 0, level + 4.35f, hangarAft + .19f }, { 14, .12f, .14f });
        g.rail({ -7, level, hangarAft - .04f }, { 7, level, hangarAft - .04f });
    } else
        bulkhead(g, path, level, 0, hangarAft, 24, .2f, height);
    if (level == upper) {
        for (float side : { -1.f, 1.f })
            bulkhead(g, path, level, side * 8, hangarFore, 8, .2f, height);
        g.box(grey, { 0, level + 4.42f, hangarFore }, { 8, .92f, .3f });
    } else
        bulkhead(g, path, level, 0, hangarFore, 24, .2f, height);
    g.sign(level == upper ? "UPPER HANGAR" : "LOWER HANGAR", { 0, level + 4.35f, hangarFore + .2f }, .12f);
    g.sign("AFT", { level == lower ? 9.5f : 0.f, level + 2, hangarAft - .14f }, .17f, { -1, 0, 0 });
}

/// @brief Build the mess and berth spaces.
/// @details Coordinates exterior openings with the crew passage and records the footprints of walls and
/// furniture.
/// @param g Mesh receiving accommodation fittings.
/// @param path Walking constraints for the mess deck.
/// @param ports Porthole layout shared with the hull.
inline void accommodation(Geometry& g, Passage& path, const Portholes& ports)
{
    plating(g, rgb(0x655445), mess, decks[3].area);
    g.ceilingLamp({ 0, mess + 2.5f, 0 }, .8f, .28f);
    for (float z : { -65.f, 78.f })
        bulkhead(g, path, mess, 0, z, 23.6f, .18f, 2.5f);
    for (float side : { -1.f, 1.f }) {
        bulkhead(g, path, mess, side * 11.8f, 6.5f, .16f, 143, 2.5f, &ports);
        // Centre each doorway between beams so the lamps and supports
        // stay clear of the berth and mess signs.
        for (float z = -63; z < 78; z += 6) {
            bool atStairs = belowOpening(side * 10, z, mess);
            float span = atStairs ? 10 - stairHalf : 9;
            g.box(steel, { side * span / 2, mess + 2.39f, z }, { span, .2f, .14f });
            g.box(white, { side * 1.2f, mess + 2.22f, z }, { .3f, .15f, .9f }, 1);
            if (!atStairs)
                g.box(white, { side * 10, mess + 2.32f, z }, { .25f, .13f, .62f }, 1);
        }
        for (float z = -54; z < 75; z += 18) {
            // Paired rooms with an open entrance from the central passage.
            float x = side * 5.1f;
            bool bunks = side < 0;
            for (float end : { z - 7, z + 7 })
                bulkhead(g, path, mess, x, end, 6.6f, .15f, 2.5f);
            bulkhead(g, path, mess, side * 8.4f, z, .14f, 14, 2.5f);
            for (float offset : { -4.f, 4.f })
                bulkhead(g, path, mess, side * 1.8f, z + offset, .14f, 6, 2.5f);
            g.box(teal, { side * 1.8f, mess + 2.28f, z }, { .18f, .44f, 2 });
            g.sign(bunks ? "BERTH" : "MESS", { side * 1.68f, mess + 2.28f, z }, .049f, { 0, 0, side });
            for (float row : { z - 4.5f, z - 1.5f, z + 1.5f, z + 4.5f }) {
                g.ceilingLamp({ x, mess + 2.5f, row }, 1, .24f);
                if (bunks) {
                    for (float bed : { -6.95f, -3.1f }) {
                        path.block(mess, bed, row, 2.22f, .88f);
                        for (float h : { .38f, 1.39f }) {
                            g.box(timber, { bed, mess + h, row }, { 2.2f, .1f, .85f });
                            g.box({ grey, Finish::Cloth }, { bed, mess + h + .12f, row }, { 2.12f, .15f, .8f });
                            g.box({ white, Finish::Cloth }, { bed - .76f, mess + h + .24f, row }, { .43f, .13f, .68f });
                        }
                        for (float post : { bed - 1, bed + 1 })
                            g.box(steel, { post, mess + .74f, row }, { .07f, 1.48f, .84f });
                    }
                } else {
                    path.block(mess, x, row, 3.6f, 1.95f);
                    for (float offset : { -.8f, 0.f, .8f }) {
                        float h = offset == 0 ? .82f : .43f;
                        g.box(timber, { x, mess + h, row + offset }, { 3.6f, .08f, offset == 0 ? .88f : .36f });
                        for (float post : { x - 1.5f, x + 1.5f })
                            g.box(steel, { post, mess + h / 2, row + offset }, { .1f, h, .3f });
                    }
                }
            }
        }
    }
}
}
