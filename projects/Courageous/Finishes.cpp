#include "Finishes.h"
#include "Illumination.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Courageous {
glm::vec2 coordinates(Finish finish, Point p, Point n)
{
    if (finish == Finish::Airframe)
        return { (p.z + 2) / 10, p.y / 3 };
    n = glm::abs(n);
    glm::vec2 uv = n.y > std::max(n.x, n.z) ? glm::vec2(p.x, p.z)
        : n.x > n.z                         ? glm::vec2(p.z, p.y)
                                            : glm::vec2(p.x, p.y);
    switch (finish) {
    case Finish::Deck:
        return { (uv.x + flightWidth / 2) / (16 * .24f), uv.y / 6 };
    case Finish::Timber:
        return { uv.y / 1.44f, uv.x / 4 };
    case Finish::Chequer:
    case Finish::Worn:
        return uv / 2.f;
    case Finish::Enamel:
    case Finish::Plate:
        // Offset the joints from the centres of the island portholes.
        return (uv + glm::vec2(.55f, -.63f)) / 4.f;
    case Finish::Sea:
        return uv / seaTile;
    default:
        return uv;
    }
}

namespace Texture {
    constexpr int size = 512; ///< Texels along each side of a tile.

    float grain(unsigned x, unsigned y)
    {
        unsigned h = x * 0x9e3779b1u + y * 0x85ebca77u;
        h = (h ^ (h >> 16)) * 0x7feb352du;
        h = (h ^ (h >> 15)) * 0x846ca68bu;
        return float(h ^ (h >> 16)) * (2.f / 4294967296.f) - 1;
    }

    /// @brief Sample a seamless field of smooth value noise.
    /// @details Wrap the lattice before interpolation to match value and slope at tile boundaries.
    /// @param u Horizontal coordinate in tiles.
    /// @param v Vertical coordinate in tiles.
    /// @param columns Horizontal cell count.
    /// @param rows Vertical cell count.
    /// @return Signed intensity in [-1,1].
    static float noise(float u, float v, int columns, int rows)
    {
        float x = u * columns, y = v * rows;
        int i = int(std::floor(x)), j = int(std::floor(y));
        float a = glm::smoothstep(0.f, 1.f, x - i);
        float b = glm::smoothstep(0.f, 1.f, y - j);
        int left = (i % columns + columns) % columns, right = (left + 1) % columns;
        auto row = [&](int k) {
            unsigned r = (k % rows + rows) % rows;
            return std::lerp(grain(left, r), grain(right, r), a);
        };
        return std::lerp(row(j), row(j + 1), b);
    }

    /// @brief Describe local colour, reflectance and relief before filtering.
    /// @details Height is measured in texels for differentiation. The other components
    /// multiply the underlying finish or specify a metal fraction.
    struct Sample {
        Point colour; ///< Display RGB multipliers.
        float roughness; ///< Fraction of the assembly roughness.
        float height; ///< Relief above the surrounding surface in texels.
        float metal { 0 }; ///< Blend towards a fully metallic finish.
        float visibility { 1 }; ///< Ambient light reaching the surface.
    };

    /// @brief Synthesize the material at one texel centre.
    /// @details Combine broad weathering with fine grain. Joint depths and rivet heads
    /// affect highlights as well as colour.
    /// @param finish Type of surface being generated.
    /// @param u Horizontal coordinate within one repeat.
    /// @param v Vertical coordinate within one repeat.
    /// @return Display tint multipliers, surface response and local height.
    static Sample sample(Finish finish, float u, float v)
    {
        if (finish == Finish::PlantRoom) {
            // Off-screen reflections see dark deck plates, a painted dado,
            // pale bulkheads and rows of warm overhead strip lights.
            Point wall = glm::mix(Point(.045f, .06f, .065f), Point(.46f, .47f, .44f), glm::smoothstep(.48f, .5f, v));
            Point room = glm::mix(wall, Point(.095f), glm::smoothstep(.61f, .64f, v));
            float strip = 1 - glm::smoothstep(.012f, .022f, std::abs(v - .73f));
            float lamp = strip * (1 - glm::smoothstep(.24f, .28f, std::abs(std::remainder(u * 8, 1.f))));
            return { room + Point(1.88f, 1.65f, 1.24f) * lamp, 1, 0 };
        }
        if (finish == Finish::Panorama) {
            // Match the Atlantic sky bands at their angular elevations.
            float elevation = (v - .5f) * glm::pi<float>();
            float low = glm::smoothstep(0.f, .32f, elevation);
            float high = glm::smoothstep(.32f, 1.13f, elevation);
            float skyV = std::clamp(elevation < .32f ? elevation * .55f / .32f : .55f + (elevation - .32f) * .45f / .81f, 0.f, 1.f);
            Point clouds = sample(Finish::Sky, glm::fract(u + .5f), skyV).colour;
            Point sky = glm::mix(glm::mix(Point(1.38f, 1.44f, 1.36f), Point(.52f, .84f, 1.14f), low), Point(.09f, .26f, .5f), high);
            Point ocean = glm::mix(Point(.025f, .065f, .09f), Point(.22f, .35f, .42f), std::exp(5 * std::min(0.f, elevation)));
            return { glm::mix(ocean, sky * clouds * clouds, glm::smoothstep(-.025f, .012f, elevation)), 1, 0 };
        }
        if (finish == Finish::OutsidePaint || finish == Finish::OutsidePlate || finish == Finish::FlightBoards) {
            bool boards = finish == Finish::FlightBoards;
            Sample base = sample(boards ? Finish::Deck : finish == Finish::OutsidePlate ? Finish::Plate
                                                                                        : Finish::Paint,
                u, v);
            // Keep the existing seams and fasteners. Damp grain and rain tracks
            // darken the substrate and smooth only the exposed high points.
            float film = .65f * noise(u, v, boards ? 5 : 9, 4) + .35f * noise(u, v, boards ? 32 : 67, 9);
            float wet = glm::smoothstep(-.36f, .34f, film) * base.visibility;
            base.colour *= 1.f - (boards ? .31f : .095f) * wet;
            base.roughness = std::lerp(boards ? .74f : .61f, boards ? .26f : .29f, wet);
            base.height *= 1.f - .47f * wet;
            base.metal = 0;
            return base;
        }
        float grit = grain(unsigned(u * size), unsigned(v * size));
        float broad = noise(u, v, 5, 7);
        float wear = .5f * broad + .3f * noise(u, v, 19, 23) + .2f * noise(u, v, 73, 71);
        if (finish == Finish::MachineEnamel)
            return { Point(1 + .08f * wear + .02f * grit), .37f + .1f * wear, .07f * wear + .02f * grit };
        if (finish == Finish::MachinedSteel) {
            float brush = noise(u, v, 8, 212);
            return { Point(1 + .09f * brush + .06f * wear), .31f + .11f * brush, .055f * brush, .84f };
        }
        if (finish == Finish::PolishedBrass)
            return { Point(1 + .06f * wear), .23f + .09f * wear, .025f * wear + .01f * grit, .95f };
        if (finish == Finish::Alloy)
            return { Point(.99f + .12f * wear + .04f * grit), .38f + .24f * wear, .12f * wear + .025f * grit, .48f };
        if (finish >= Finish::WingUnderside && finish <= Finish::Airframe) {
            // Paint into the skin so the markings follow the ribs and cannot float or cast shadows.
            bool wing = finish != Finish::Airframe;
            float x = wing ? 7 * u : 10 * u - 2;
            float y = wing ? 2.5f * (v - .5f) : 3 * v;
            float roundelRadius = wing ? std::hypot(x - 5.45f, y) / .72f : std::hypot(x - 3.9f, y - 1.37f) / .46f;
            float rib = wing ? glm::smoothstep(.87f, 1.f, std::cos(22 * glm::two_pi<float>() * u)) : 0;
            float seam = wing && x > 3.4f && (std::abs(y - .54f) < .009f || (y > .54f && std::abs(x - 3.45f) < .014f)) ? 1 : 0;
            // The outer slats sit along the upper wing's swept leading edge.
            if ((finish == Finish::UpperWing || finish == Finish::WingUnderside) && x > 3.35f
                && (std::abs(y + .91f) < .01f || (y < -.91f && x < 3.37f)))
                seam = 1;
            if (!wing) {
                float station = glm::fract(x * 1.25f);
                float stringer = glm::fract((y + .15f * x) * 5);
                seam = station < .022f ? .48f : 0;
                rib = glm::smoothstep(.82f, 1.f, std::cos(glm::two_pi<float>() * stringer));
            }
            Point paint(.81f, .83f, .8f);
            if (finish == Finish::UpperWing || finish == Finish::WingCamouflage)
                paint = glm::mix(Point(.29f, .34f, .38f), Point(.4f, .44f, .35f), glm::smoothstep(-.04f, .04f, noise(u, v, 6, 3) + .13f * broad));
            if (roundelRadius < 1 && finish != Finish::WingCamouflage && finish != Finish::WingUnderside) {
                bool top = finish == Finish::UpperWing;
                paint = roundelRadius < (top ? .39f : .22f) ? Point(.72f, .11f, .09f)
                    : !top && roundelRadius < .61f          ? Point(.96f)
                    : !wing && roundelRadius > .88f         ? Point(.95f, .64f, .1f)
                                                            : Point(.08f, .15f, .28f);
            }
            return { paint * (1 + .095f * wear + .04f * grit + .04f * rib - .51f * seam),
                .79f + .18f * wear - .09f * rib, .22f * wear + .04f * grit + .48f * rib - .74f * seam };
        }
        if (finish == Finish::Sky) {
            // Shear the smaller clouds across the broad weather front. The low
            // cloud bank dissolves in haze and the top meets a plain zenith.
            float x = u + .021f * broad + .035f * v;
            float y = v + .024f * noise(u, v, 11, 6);
            float cloud = .54f * noise(x, y, 18, 5) + .32f * noise(x, y, 43, 13)
                + .19f * noise(x, y, 94, 24) + .135f * noise(x, y, 178, 48) + .085f * noise(x, y, 245, 96);
            float cover = glm::smoothstep(-.12f, .29f, cloud);
            float fade = glm::smoothstep(0.f, .12f, v) * (1 - glm::smoothstep(.76f, 1.f, v));
            Point base = glm::mix(Point(.79f, .89f, .98f), Point(.63f, .81f, .98f), v);
            Point light = glm::mix(Point(.92f, .95f, .99f), Point(1.35f, 1.17f, 1.05f),
                glm::smoothstep(-.22f, .52f, cloud + .35f * noise(x, y + .035f, 43, 13)));
            return { glm::mix(Point(1), glm::mix(base, light, cover), fade), 1, 0 };
        }
        if (finish == Finish::Sea) {
            // Cross two wind directions and break the crests into streaks.
            float x = u + .018f * noise(u, v, 12, 9);
            float y = v + .023f * broad + .006f * noise(u, v, 24, 15);
            float swell = noise(x, y, 11, 27);
            float chop = noise(x, y + .007f * swell, 27, 66);
            float ripples = noise(u + .004f * chop, v, 86, 153);
            float crest = glm::smoothstep(.86f, 1.4f, swell + .45f * chop + .23f * ripples);
            return { Point(1 + .16f * swell + .09f * chop + .75f * crest), .29f + .5f * crest,
                2.6f * swell + .78f * chop + .19f * ripples + .024f * grit };
        }
        if (finish == Finish::Deck || finish == Finish::Timber) {
            bool deck = finish == Finish::Deck;
            int count = deck ? 16 : 8;
            float board = std::floor(u * count);
            float across = u * count - board;
            float along = glm::fract(v + .5f * grain(unsigned(board), 7));
            float edge = std::min(across, 1 - across) * size / count;
            float end = std::min(along, 1 - along) * size;
            float gap = 1 - glm::smoothstep(0.f, deck ? 1.35f : 1.05f, deck ? std::min(edge, end) : edge);
            float bend = u + .006f * broad + .002f * noise(u, v, 15, 8);
            float fibre = noise(bend, v, 107, 9) + .65f * noise(bend, v, 221, 25);
            float age = .6f * grain(unsigned(board), 11) + .6f * noise(u, v, 11, 3);
            float plug = deck ? 1 - glm::smoothstep(1.f, 2.f, glm::length(glm::vec2(edge - 6, end - 5))) : 0;
            float tone = 1 + .065f * age + .13f * fibre + .19f * wear + .065f * grit - .67f * gap - .44f * plug;
            return { Point(tone) + Point(.03f, 0, -.035f) * age, (deck ? .91f : .65f) + .2f * wear,
                .09f * fibre + .07f * grit - .65f * gap - .22f * plug, 0, 1 - .32f * gap };
        }
        if (finish == Finish::Zinc)
            return { Point(1 + .13f * wear + .08f * grit), .48f, .08f * grit, .9f };
        if (finish == Finish::Oil)
            return { Point(.86f + .25f * wear), .145f, .008f * grit, .18f };
        if (finish == Finish::Stripe)
            return { Point(.94f - .6f * glm::smoothstep(.16f, .45f, wear + .22f * grit)), .79f, .06f * grit };
        if (finish == Finish::Chequer || finish == Finish::Worn) {
            bool smooth = finish == Finish::Worn;
            float a = std::remainder(u * 32, 1.f), b = std::remainder(v * 32, 1.f);
            if ((int(std::round(u * 32)) + int(std::round(v * 32))) % 2)
                b = -b;
            float rib = 1 - glm::smoothstep(.35f, .48f, std::abs(a + b) + 3.f * std::abs(a - b));
            float joint = 1 - glm::smoothstep(0.f, .004f, std::min({ u, v, 1 - u, 1 - v }));
            float relief = rib * (smooth ? .07f : .48f);
            return { Point(.98f + .17f * wear + .055f * grit + .15f * relief - .5f * joint),
                smooth ? .301f : .66f + .12f * wear, relief + .035f * grit - .55f * joint, .85f, 1 - .42f * joint };
        }
        if (finish == Finish::Plate || finish == Finish::Enamel) {
            // Butt joints with two rows of fasteners and streaks below the heads.
            float x = std::abs(glm::fract(u + .5f) - .5f) * size;
            float y = std::abs(glm::fract(2 * v + .5f) - .5f) * size / 2;
            float seam = 1 - glm::smoothstep(0.f, 1.4f, std::min(x, y));
            float bolt = std::min(glm::length(glm::vec2(x - 5, std::remainder(y, 16.f))),
                glm::length(glm::vec2(y - 5, std::remainder(x, 16.f))));
            float head = 1 - glm::smoothstep(.5f, 2.5f, bolt);
            float streak = noise(u, v, 126, 8);
            float stain = glm::smoothstep(.15f, .88f, streak - wear) * std::exp(-.034f * std::min(x, y));
            float shade = .98f + .16f * wear + .05f * streak + .055f * grit - .45f * seam - .14f * head;
            if (finish == Finish::Enamel) {
                float chip = glm::smoothstep(.32f, .54f, wear + .16f * grit + .24f * seam) * glm::smoothstep(.0f, .21f, seam + head);
                float brush = noise(u, v, 8, 212);
                Point paint = Point(shade + .025f * brush) - Point(.12f, .18f, .23f) * stain;
                return { glm::mix(paint, Point(.39f, .19f, .103f), chip), .51f + .085f * wear,
                    .18f * wear + .04f * brush - .5f * seam + .92f * head - .2f * chip, 0, 1 - .4f * seam - .17f * head };
            }
            return { Point(shade) - Point(.13f, .23f, .30f) * stain, .78f + .22f * wear + .18f * stain,
                .4f * wear + .065f * grit - .56f * seam + .93f * head, .05f, 1 - .3f * seam };
        }
        if (finish == Finish::Cloth) {
            float weave = std::sin(u * glm::two_pi<float>() * 144) * std::sin(v * glm::two_pi<float>() * 144);
            return { Point(1 + .17f * wear + .1f * weave + .06f * grit), 1, .16f * weave + .25f * wear };
        }
        if (finish == Finish::Brass) {
            float tarnish = glm::smoothstep(.08f, .62f, wear);
            return { Point(1 + .06f * grit) - Point(.34f, .23f, .1f) * tarnish,
                .32f + .5f * tarnish, .18f * wear + .035f * grit, .9f - .35f * tarnish };
        }
        return { Point(.99f + .17f * wear + .06f * grit), .68f + .28f * wear, .24f * wear + .055f * grit, .08f };
    }

    /// @brief Bake a tile and its matching normal slopes.
    /// @details Central differences wrap on both axes so the lighting repeats seamlessly.
    /// @param finish Ship material to generate.
    /// @return Packed layer ready for registration.
    static Engine::DetailLayer bake(Finish finish)
    {
        Engine::DetailLayer layer;
        std::vector<float> height(size * size);
        layer.colour.reserve(height.size());
        layer.response.reserve(height.size());
        auto byte = [](float value) { return std::uint8_t(std::clamp(value + .5f, 0.f, 255.f)); };
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                Sample s = sample(finish, (x + .5f) / size, (y + .5f) / size);
                height[y * size + x] = s.height;
                layer.colour.emplace_back(byte(s.colour.r * 128), byte(s.colour.g * 128), byte(s.colour.b * 128), byte(s.roughness * 255));
                layer.response.emplace_back(128, 128, byte(s.metal * 255), byte(s.visibility * 255));
            }
        }
        auto h = [&](int x, int y) { return height[((y + size) % size) * size + (x + size) % size]; };
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                glm::u8vec4& response = layer.response[y * size + x];
                response.r = byte(128 + 64 * (h(x - 1, y) - h(x + 1, y)));
                response.g = byte(128 + 64 * (h(x, y - 1) - h(x, y + 1)));
            }
        }
        return layer;
    }

    std::shared_ptr<const Engine::DetailMaps> machineryLibrary()
    {
        static const std::shared_ptr<const Engine::DetailMaps> maps = [] {
            auto result = std::make_shared<Engine::DetailMaps>();
            result->size = size;
            result->environment = unsigned(Finish::PlantRoom);
            result->diffuseFill = library()->diffuseFill;
            const std::vector<Engine::DetailLayer>& layers = library()->layers;
            result->layers.assign(layers.begin(), layers.begin() + result->environment);
            for (Finish layer : { Finish::MachineEnamel, Finish::MachinedSteel, Finish::PolishedBrass })
                result->reflectiveLayers |= 1u << (unsigned(layer) - 1);
            return result;
        }();
        return maps;
    }

    std::shared_ptr<const Engine::DetailMaps> library()
    {
        static const std::shared_ptr<const Engine::DetailMaps> maps = [] {
            auto result = std::make_shared<Engine::DetailMaps>();
            result->size = size;
            for (unsigned i = 1; i <= unsigned(Finish::Panorama); ++i)
                result->layers.push_back(bake(Finish(i)));
            result->environment = unsigned(Finish::Panorama);
            result->skyLayer = unsigned(Finish::Sky);
            result->waterLayer = unsigned(Finish::Sea);
            result->diffuseFill = .55f;
            for (Finish layer : { Finish::OutsidePaint, Finish::OutsidePlate, Finish::FlightBoards, Finish::Sea, Finish::WingUnderside, Finish::WingCamouflage, Finish::UpperWing, Finish::LowerWing, Finish::Airframe, Finish::Alloy })
                result->reflectiveLayers |= 1u << (unsigned(layer) - 1);
            for (float level : { upper, lower }) {
                result->interiors.push_back(lighting(level, { -hangarHalf, hangarHalf, hangarFore, 52 }));
                result->interiors.push_back(lighting(level, { -hangarHalf, hangarHalf, 52, hangarAft }));
            }
            for (float level : { upper, lower }) {
                result->interiors.push_back(lighting(level, { -12, -hangarHalf, hangarFore, hangarAft }, true));
                result->interiors.push_back(lighting(level, { hangarHalf, 12, hangarFore, hangarAft }, true));
            }
            return result;
        }();
        return maps;
    }
}
}
