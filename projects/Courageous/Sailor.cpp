#include "Sailor.h"
#include "Geometry.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Courageous {
namespace {
    const Paint serge { rgb(0x192539), Finish::Cloth }; ///< Dark blue wool.
    const Paint seam { rgb(0x111a29), Finish::Cloth }; ///< Shadowed seams.
    const Paint blue { rgb(0x355b8b), Finish::Cloth }; ///< Collar cloth.
    const Paint cotton { rgb(0xedece3), Finish::Cloth }; ///< White cotton tape and cap cover.
    constexpr Colour leather = rgb(0x15161a); ///< Black leather shoes and dark trim.
    constexpr Colour skin = rgb(0xc48963); ///< Exposed skin.
    constexpr Colour hair = rgb(0x422e24); ///< Cropped brown hair.

    /// @brief Sailor cap.
    /// @details Build the cap, leather band and tally.
    /// @param g Destination geometry.
    static void sailorCap(Geometry& g)
    {
        g.loft(leather, { { 1.677f, .085f, .106f, -.011f }, { 1.684f, .087f, .108f, -.011f }, { 1.718f, .092f, .113f, -.011f } }, 40);
        g.loft(cotton, {
                           { 1.711f, .092f, .113f, -.011f },
                           { 1.727f, .104f, .12f, -.011f },
                           { 1.744f, .123f, .135f, -.013f },
                           { 1.753f, .126f, .136f, -.013f },
                           { 1.761f, .121f, .131f, -.013f },
                           { 1.768f, .092f, .1f, -.012f },
                           { 1.77f, .035f, .04f, -.01f },
                       },
            40);
        // The tally is tied at the wearer's left temple.
        g.loft(leather, {
                            { 1.689f, .005f, .032f, -.042f, -.086f },
                            { 1.704f, .009f, .04f, -.042f, -.086f },
                            { 1.71f, .004f, .028f, -.042f, -.086f },
                        },
            12);
        g.tube(leather, { -.091f, 1.705f, -.044f }, { -.093f, 1.679f, -.044f }, .006f);
    }

    /// @brief Shape the head and rating's white-covered cap.
    /// @details The brow sits just above the walking sightline. The dark tally runs below the crown.
    /// @param g Body assembly facing negative Z.
    void head(Geometry& g)
    {
        g.loft(skin, { { 1.445f, .075f, .069f }, { 1.51f, .054f, .057f, -.004f }, { 1.59f, .057f, .06f, -.015f } });
        g.loft(skin, {
                         { 1.531f, .023f, .029f, -.078f },
                         { 1.541f, .044f, .046f, -.065f },
                         { 1.563f, .062f, .069f, -.039f },
                         { 1.59f, .071f, .085f, -.022f },
                         { 1.622f, .077f, .094f, -.017f },
                         { 1.647f, .075f, .094f, -.014f },
                         { 1.666f, .076f, .098f, -.015f },
                         { 1.715f, .076f, .096f, -.011f },
                         { 1.75f, .06f, .072f, -.01f },
                     });
        g.loft(hair, {
                         { 1.556f, .043f, .015f, .042f },
                         { 1.58f, .061f, .033f, .039f },
                         { 1.612f, .073f, .062f, .025f },
                         { 1.68f, .081f, .078f, .008f },
                         { 1.716f, .081f, .084f, -.002f },
                     });
        g.loft(skin, {
                         { 1.597f, .013f, .012f, -.112f },
                         { 1.607f, .016f, .019f, -.118f },
                         { 1.622f, .011f, .018f, -.111f },
                         { 1.663f, .009f, .008f, -.108f },
                     },
            12);
        g.tube(rgb(0x794634), { -.02f, 1.578f, -.105f }, { .02f, 1.578f, -.105f }, .003f);
        for (float s : { -1.f, 1.f }) {
            g.loft(skin, {
                             { 1.587f, .008f, .012f, -.01f, s * .071f },
                             { 1.616f, .013f, .019f, -.009f, s * .075f },
                             { 1.646f, .01f, .015f, -.004f, s * .078f },
                             { 1.651f, .005f, .008f, -.004f, s * .076f },
                         },
                12);
            Point inner(s * .016f, 1.643f, -.108f), outer(s * .045f, 1.643f, -.092f);
            Point pupil(s * .031f, 1.643f, -.105f);
            g.triangle(rgb(0xc7b8a1), inner, pupil + Point(0, .004f, 0), outer);
            g.triangle(rgb(0xc7b8a1), inner, outer, pupil - Point(0, .004f, 0));
            g.tube(hair, pupil, pupil + Point(s * .002f, 0, -.004f), .0045f, 10);
            g.tube(rgb(0x784932), inner, pupil + Point(0, .005f, 0), .0018f);
            g.tube(rgb(0x784932), outer, pupil + Point(0, .005f, 0), .0018f);
            g.tube(hair, { s * .073f, 1.64f, -.04f }, { s * .074f, 1.685f, -.04f }, .008f, 8, .012f);
            g.tube(hair, { s * .014f, 1.659f, -.112f }, { s * .051f, 1.655f, -.086f }, .004f);
        }
        sailorCap(g);
    }

    /// @brief Drape the square collar over the back and fold it into the front V.
    /// @details Sample the curved shoulder and chest at each band so the three rows of tape
    /// follow the fabric without stacked coplanar faces.
    /// @param g Jumper assembly in metres.
    void collar(Geometry& g)
    {
        // Each row gives the height, half width, centre depth and curvature across the back.
        constexpr glm::vec4 rows[] = {
            { 1.218f, .145f, .129f, .041f }, { 1.227f, .145f, .13f, .041f }, { 1.231f, .145f, .13f, .041f },
            { 1.236f, .145f, .13f, .041f }, { 1.24f, .145f, .13f, .041f }, { 1.245f, .145f, .13f, .041f }, { 1.249f, .145f, .13f, .041f },
            { 1.32f, .15f, .137f, .044f }, { 1.4f, .158f, .128f, .038f }, { 1.448f, .162f, .101f, .034f },
            { 1.493f, .155f, .051f, .026f }, { 1.499f, .147f, -.014f, .016f }
        };
        constexpr float lanes[] = { 0, .2f, .4f, .58f, .72f, .786f, .814f, .848f, .876f, .91f, .938f, 1 };
        for (float side : { -1.f, 1.f }) {
            auto back = [&](size_t row, size_t lane) {
                glm::vec4 r = rows[row];
                float u = lanes[lane];
                return Point(side * r.y * u, r.x - .037f * u * u * std::max(0.f, (r.x - 1.4f) / .099f), r.z - r.w * u * u);
            };
            for (size_t i = 1; i < std::size(rows); ++i) {
                for (size_t j = 1; j < std::size(lanes); ++j) {
                    size_t band = std::min(i, std::size(lanes) - j);
                    const Paint& fabric = band <= 6 && band % 2 == 0 ? cotton : blue;
                    auto vertex = [&](size_t row, size_t lane) {
                        Point p = back(row, lane);
                        Point up = back(std::min(row + 1, std::size(rows) - 1), lane) - back(row ? row - 1 : 0, lane);
                        Point across = back(row, std::min(lane + 1, std::size(lanes) - 1)) - back(row, lane ? lane - 1 : 0);
                        Point n = glm::normalize(side * glm::cross(across, up));
                        return fabric.vertex(p, n, Point(0, 0, 1), 0);
                    };
                    g.patch({ vertex(i - 1, j - 1), vertex(i - 1, j), vertex(i, j), vertex(i, j - 1) });
                }
            }
            Point neck(side * .059f, 1.475f, -.086f), outer = back(std::size(rows) - 1, std::size(lanes) - 1);
            Point inner(side * .047f, 1.391f, -.124f), edge(side * .114f, 1.396f, -.106f);
            Point knot(0, 1.228f, -.124f);
            g.quad(blue, neck, outer, edge, inner);
            g.triangle(blue, inner, edge, knot);
            g.quad(cotton, { 0, 1.456f, -.105f }, neck, inner, { 0, 1.391f, -.127f });
            g.triangle(cotton, { 0, 1.391f, -.127f }, inner, knot);
            g.tube(leather, edge, knot, .012f, 10, .016f);
            g.tube(leather, outer, edge, .009f, 10, .012f);
            g.quad(leather, { 0, 1.21f, -.137f }, { side * .018f, 1.21f, -.137f }, { side * .051f, 1.06f, -.11f }, { side * .023f, 1.087f, -.114f });
        }
        g.loft(leather, { { 1.203f, .018f, .016f, -.129f }, { 1.224f, .025f, .019f, -.13f }, { 1.237f, .021f, .015f, -.129f } }, 12);
    }

    /// @brief Tailor the jumper from the skirt through the shoulder line.
    /// @details The loose hem overlaps both trouser pivots and the yoke tapers into the neck.
    /// @param g Body assembly.
    void jumper(Geometry& g)
    {
        g.loft(serge, {
                          { .842f, .19f, .135f },
                          { .853f, .19f, .135f },
                          { .882f, .187f, .13f },
                          { .922f, .182f, .124f, .003f },
                          { .988f, .173f, .112f, .006f },
                          { 1.009f, .177f, .117f, .004f },
                          { 1.023f, .17f, .11f, .002f },
                          { 1.054f, .167f, .108f },
                          { 1.098f, .164f, .104f },
                          { 1.13f, .168f, .109f, .002f },
                          { 1.164f, .165f, .106f, .003f },
                          { 1.245f, .177f, .115f, .004f },
                          { 1.318f, .19f, .124f, .003f },
                          { 1.378f, .205f, .119f },
                          { 1.411f, .209f, .108f },
                          { 1.443f, .187f, .091f },
                          { 1.467f, .136f, .077f },
                          { 1.49f, .066f, .056f },
                      },
            32);
        g.loft(seam, { { .843f, .191f, .136f }, { .849f, .191f, .136f } }, 32);
        // The seat joins the two moving thighs below the jumper hem.
        g.loft(serge, { { .777f, .034f, .028f }, { .797f, .11f, .044f }, { .849f, .152f, .08f }, { .889f, .161f, .106f } });
        collar(g);
        head(g);
    }

    /// @brief Hand.
    /// @details Model the palm and individual fingers below the cuff.
    /// @param g Destination geometry.
    static void hand(Geometry& g)
    {
        g.loft(skin, {
                         { -.641f, .024f, .035f, -.034f },
                         { -.622f, .026f, .044f, -.033f },
                         { -.59f, .025f, .041f, -.03f },
                         { -.561f, .022f, .032f, -.025f },
                         { -.538f, .028f, .035f, -.023f },
                     },
            16);
        for (int i = 0; i < 4; ++i) {
            float z = -.065f + .019f * i;
            float tip = -.7f + .006f * std::abs(i - 1) + .009f * (i == 3);
            g.loft(skin, {
                             { tip, .009f, .007f, z + .01f },
                             { tip + .009f, .014f, .009f, z + .007f },
                             { -.65f, .017f, .01f, z },
                             { -.628f, .018f, .011f, z },
                         },
                10);
        }
        g.tube(skin, { 0, -.596f, -.062f }, { 0, -.656f, -.085f }, .016f, 12, .012f);
    }

    /// @brief Model a sleeve and relaxed hand about the shoulder joint.
    /// @details The elbow sits behind the wrist. Rolled folds break up the cuff and elbow.
    /// @param upper Shoulder and upper arm in shoulder coordinates.
    /// @param g Forearm and hand in shoulder coordinates before rebasing.
    void sleeve(Geometry& upper, Geometry& g)
    {
        g.loft(serge, {
                          { -.55f, .046f, .053f, -.024f },
                          { -.543f, .048f, .054f, -.024f },
                          { -.505f, .048f, .053f, -.018f },
                          { -.491f, .052f, .058f, -.016f },
                          { -.476f, .049f, .054f, -.013f },
                          { -.424f, .055f, .064f, .003f },
                          { -.365f, .061f, .068f, .023f },
                          { -.344f, .058f, .064f, .029f },
                          { -.33f, .064f, .071f, .033f },
                          { -.314f, .058f, .066f, .031f },
                          { -.297f, .05f, .055f, .028f },
                          { -.275f, .02f, .028f, .025f },
                      });
        upper.loft(serge, {
                              { -.356f, .026f, .029f, .029f },
                              { -.335f, .055f, .063f, .032f },
                              { -.302f, .063f, .072f, .028f },
                              { -.264f, .061f, .069f, .021f },
                              { -.193f, .066f, .075f, .009f },
                              { -.092f, .071f, .083f },
                              { -.035f, .072f, .088f },
                              { .011f, .067f, .081f },
                              { .043f, .052f, .061f },
                              { .06f, .031f, .041f },
                              { .066f, .012f, .014f },
                          });
        g.loft(seam, { { -.511f, .05f, .055f, -.019f }, { -.505f, .05f, .055f, -.018f } });
        hand(g);
    }

    /// @brief Embroider the anchor and single chevron shown on the rating's left arm.
    /// @details Follow the sleeve radius so the braid stays against the cloth when seen edge-on.
    /// @param g Left arm assembly in shoulder coordinates.
    void insignia(Geometry& g)
    {
        const Paint thread { rgb(0xd3b767), Finish::Cloth };
        auto stitch = [](float y, float z) {
            float along = (-y - .092f) / .101f;
            float depth = .083f - .008f * along;
            float width = .071f - .005f * along;
            return Point(-(width + .003f) * std::sqrt(1 - z * z / (depth * depth)), y, z + .009f * along);
        };
        for (float side : { -1.f, 1.f }) {
            for (int i = 0; i < 6; ++i) {
                float z = side * .009f * i, y = -.202f + .005f * i;
                g.quad(thread, stitch(y, z), stitch(y + .005f, z + side * .009f), stitch(y + .016f, z + side * .009f), stitch(y + .011f, z));
            }
            g.tube(thread, stitch(-.161f, 0), stitch(-.151f, side * .019f), .0024f);
            g.triangle(thread, stitch(-.14f, side * .021f), stitch(-.155f, side * .02f), stitch(-.148f, side * .011f));
        }
        g.tube(thread, stitch(-.116f, 0), stitch(-.161f, 0), .003f);
        g.tube(thread, stitch(-.126f, -.014f), stitch(-.126f, .014f), .002f);
        g.disc(thread, stitch(-.111f, 0), stitch(-.111f, 0) - Point(.003f, 0, 0), .007f, 12, { { .004f, seam.tint } });
    }

    /// @brief Shape the trousers and leather shoes from sole to hip.
    /// @details The knee is slightly forward and the flared hem clears the shoe vamp.
    /// @param upper Thigh geometry about the hip.
    /// @param g Lower trousers in hip coordinates before rebasing.
    /// @param shoe Leather shoe in hip coordinates before rebasing.
    void trousers(Geometry& upper, Geometry& g, Geometry& shoe)
    {
        g.loft(serge, {
                          { -.827f, .084f, .104f, -.007f },
                          { -.817f, .086f, .106f, -.007f },
                          { -.789f, .082f, .097f, -.004f },
                          { -.766f, .084f, .1f, -.003f },
                          { -.738f, .081f, .094f, .002f },
                          { -.64f, .076f, .089f, .009f },
                          { -.543f, .072f, .084f, .007f },
                          { -.47f, .071f, .078f, -.004f },
                          { -.448f, .075f, .085f, -.007f },
                          { -.43f, .071f, .078f, -.011f },
                          { -.412f, .074f, .084f, -.013f },
                          { -.384f, .056f, .066f, -.012f },
                          { -.356f, .024f, .026f, -.012f },
                      });
        upper.loft(serge, {
                              { -.479f, .025f, .033f, -.01f },
                              { -.456f, .059f, .067f, -.012f },
                              { -.421f, .073f, .081f, -.012f },
                              { -.381f, .072f, .082f, -.011f },
                              { -.265f, .079f, .094f, -.008f },
                              { -.156f, .086f, .106f, -.003f },
                              { -.103f, .082f, .089f, 0 },
                              { -.05f, .072f, .069f, 0 },
                              { .046f, .067f, .071f },
                          });
        shoe.loft(rgb(0x0e0e10), { { -.9f, .055f, .138f, -.061f }, { -.884f, .06f, .144f, -.061f }, { -.878f, .06f, .144f, -.061f } });
        shoe.loft(leather, {
                               { -.88f, .058f, .141f, -.061f },
                               { -.852f, .057f, .139f, -.06f },
                               { -.839f, .055f, .119f, -.043f },
                               { -.824f, .052f, .094f, -.019f },
                               { -.78f, .049f, .071f },
                           });
    }
}

Sailor Sailor::build(Orion::Registry& registry)
{
    Geometry mesh;
    jumper(mesh);
    mesh.publish(registry, "Naval rating");
    Sailor sailor { };
    Geometry arm, forearm, thigh, shin, shoe;
    sleeve(arm, forearm);
    trousers(thigh, shin, shoe);

    // Preserve the full, unsplit registry meshes for authored projects.
    Geometry complete = arm;
    complete.append(forearm, Point(0));
    complete.publish(registry, "Jumper sleeve");
    Geometry decorated = arm;
    insignia(decorated);
    complete = decorated;
    complete.append(forearm, Point(0));
    complete.publish(registry, "Rating sleeve");
    complete = thigh;
    complete.append(shin, Point(0));
    complete.append(shoe, Point(0));
    complete.publish(registry, "Bell bottoms");

    arm.publish(registry, "Upper sleeve");
    decorated.publish(registry, "Decorated upper sleeve");
    thigh.publish(registry, "Trouser thigh");
    // Shift each lower mesh's origin to the matching joint in the rest pose.
    mesh.append(forearm, { 0, sailor.figure.upperArm, 0 });
    mesh.publish(registry, "Cuffed forearm");
    mesh.append(shin, { 0, sailor.figure.thigh, 0 });
    mesh.publish(registry, "Flared shin");
    mesh.append(shoe, { 0, sailor.figure.hip.y - sailor.figure.ankleHeight, 0 });
    mesh.publish(registry, "Deck shoe");
    auto uniform = [&](const char* key) {
        Orion::Surface part = registry.surface(key);
        part.color = Point(1);
        part.roughness = .82f;
        return part;
    };
    sailor.parts = { uniform("Naval rating"), uniform("Upper sleeve"), uniform("Trouser thigh") };
    sailor.joints = { uniform("Cuffed forearm"), uniform("Flared shin"), uniform("Deck shoe") };
    sailor.leftSleeve = uniform("Decorated upper sleeve");
    sailor.figure.shoulder = { .191f, 1.386f, 0 };
    sailor.figure.hip = { .088f, .9f, 0 };
    sailor.figure.armSpread = 4;
    sailor.figure.swingAngle = 18;
    sailor.perspective.turnHalfLife = .01f;
    return sailor;
}

void Sailor::begin(Orion::World& world, Orion::Id camera, bool pressed)
{
    perspective.begin(world.at(camera).transform, pressed);
    start = world.at(camera).transform.position;
    if (!figure.body) {
        figure.create(world, parts);
        figure.articulate(world, joints);
        world.at(figure.arms[0]).surface = leftSleeve;
    }
    // Keep one gait through camera changes, even when the body is hidden.
    world.at(figure.body).enabled = perspective.following();
}

namespace {
    /// @brief Distinguish contact surfaces beneath a shoe.
    /// @details Narrow steel treads ring differently from broad steel plates.
    enum class Footing {
        Wood, ///< Timber boards on the flight and mess decks.
        Plate, ///< Steel deck or lift platform.
        Tread ///< Narrow companionway step.
    };

    /// @brief Resolve the finish at touchdown.
    /// @details Use the actual sole height to exclude flat landings from the
    /// nearby stair flight. Lift platforms interrupt the flight deck boards.
    /// @param sole Contact in ship metres.
    /// @param support Nearby stair or null on an uninterrupted deck.
    /// @return Material struck by the shoe.
    Footing footing(Point sole, const Orion::StairFlight* support)
    {
        if (support && sole.y > std::min(support->start.y, support->end.y) + .001f
            && sole.y < std::max(support->start.y, support->end.y) - .001f)
            return Footing::Tread;
        if (std::abs(sole.y - mess) < .001f)
            return Footing::Wood;
        if (std::abs(sole.y - flight) < .001f) {
            for (const Orion::Lift& lift : aircraftLifts) {
                if (lift.contains(sole))
                    return Footing::Plate;
            }
            return Footing::Wood;
        }
        return Footing::Plate;
    }

    /// @brief Synthesize a heel strike followed by the softer sole slap.
    /// @details A short filtered noise burst excites damped resonances. Boards
    /// absorb the impact quickly, plates ring lower than the narrow treads.
    /// @param surface Material underfoot.
    /// @param variant Variation in shoe pitch, contact delay and noise seed.
    /// @return Shared mono samples at 48 kHz, tapered to silence.
    std::shared_ptr<const std::vector<float>> strike(Footing surface, unsigned variant)
    {
        bool wood = surface == Footing::Wood;
        bool tread = surface == Footing::Tread;
        float pitch = 1 + .025f * (float(variant) - 1.5f);
        float resonance = wood ? 123.f : tread ? 493.f
                                               : 218.f;
        float damping = wood ? 38.f : tread ? 24.f
                                            : 16.f;
        auto sound = std::make_shared<std::vector<float>>(14400);
        uint32_t seed = 7321 + variant;
        float low = 0, high = 0;
        for (size_t i = 0; i < sound->size(); ++i) {
            float t = float(i) / 48000;
            seed = 1664525u * seed + 1013904223u;
            float noise = float(seed >> 8) / 8388608.f - 1;
            low += .055f * (noise - low);
            high += (wood ? .25f : .55f) * (noise - high);
            auto impact = [&](float age) {
                if (age < 0)
                    return 0.f;
                float phase = 2 * std::numbers::pi_v<float> * pitch * age;
                float thump = (.21f * std::sin(phase * 81) + .72f * low) * std::exp(-45 * age);
                float click = .42f * (high - low) * std::exp(-110 * age);
                float ring = (.11f * std::sin(phase * resonance) + .05f * std::sin(phase * resonance * 2.37f)) * std::exp(-damping * age);
                return glm::smoothstep(0.f, .001f, age) * (thump + click + ring);
            };
            float slap = impact(t - (tread ? .024f : .046f) - variant * .002f);
            (*sound)[i] = (impact(t) + .48f * slap) * (1 - glm::smoothstep(.25f, .3f, t));
        }
        return sound;
    }

    /// @brief Select a reusable footfall variation.
    /// @details Prepare all three surfaces once so the audio thread only mixes samples.
    /// @param surface Material at the planted shoe.
    /// @param index Number of previous audible steps.
    /// @return Recording for this step.
    std::shared_ptr<const std::vector<float>> footstep(Footing surface, unsigned index)
    {
        /// @brief Group impacts by finish and variation.
        /// @details The bank shares sample storage with playing cues.
        using Bank = std::array<std::array<std::shared_ptr<const std::vector<float>>, 4>, 3>;
        static const Bank sounds = [] {
            Bank result;
            for (Footing material : { Footing::Wood, Footing::Plate, Footing::Tread }) {
                for (unsigned i = 0; i < 4; ++i)
                    result[unsigned(material)][i] = strike(material, i);
            }
            return result;
        }();
        return sounds[unsigned(surface)][index % 4];
    }
}

/// @brief Supporting flight.
/// @details Find the supporting stairs within two strides.
/// @param view Current camera view.
/// @param figure Input figure.
/// @return Borrowed flight or null for a level surface.
static const Orion::StairFlight* supportingFlight(const Orion::Transform& view, const Orion::Biped& figure)
{
    const Orion::StairFlight* support = nullptr;
    for (const Stairs& stair : stairs) {
        if (stair.route.supports(view.position - Point(0, eyes, 0), 2 * figure.stepLength)) {
            support = &stair.route;
            break;
        }
    }
    return support;
}

/// @brief Riding platform.
/// @details Identify the hoist carrying the walking camera.
/// @param path Walking constraints for this deck.
/// @param view Current camera view.
/// @return Hoist index or minus one when the walker is off both lifts.
static int ridingPlatform(const Passage& path, const Orion::Transform& view)
{
    int platform = -1;
    for (int i : { 0, 1 }) {
        if (path.hoists[i].riding(view.position, walkerShape))
            platform = i;
    }
    return platform;
}

void Sailor::update(Orion::World& world, Orion::Id camera, const Passage& path, double time)
{
    Orion::Transform& view = world.at(camera).transform;
    Point delta = view.position - start;
    const Orion::StairFlight* support = supportingFlight(view, figure);
    // A hangar starting arrangement can relocate the walker on tick zero.
    if (time == 0 && glm::length(delta) > .1f)
        delta = { };
    figure.pose(world, view, eyes, delta, support);
    if (figure.footfall && std::hypot(delta.x, delta.z) > .00001f)
        world.sounds.push_back({ time, footstep(footing(*figure.footfall, support), steps++) });
    if (!perspective.following())
        return;
    Point back = Orion::FollowCamera::backward(view);
    // A moving lift locks walking, but the camera can still travel inside its outline.
    int platform = ridingPlatform(path, view);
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
    // The walking probe follows the incline, while the camera looks along a straight ray.
    for (const Stairs& stair : stairs)
        reach = perspective.stairReach(view, stair.route, eyes, reach);
    // Ease the boom under the deckhead through the open stairwell.
    float descent = std::clamp((flight + eyes - view.position.y) / 3.f, 0.f, 1.f);
    float headroom = std::lerp(1.35f, .32f, descent);
    world.at(figure.body).enabled = perspective.place(view, reach, -48.f, headroom);
}
}
