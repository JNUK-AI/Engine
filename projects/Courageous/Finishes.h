#pragma once
#include "Layout.h"
#include <glm/gtc/constants.hpp>

namespace Courageous {
/// @brief Select a ship finish independently of the underlying paint colour.
/// @details Values are one-based indices into the shared material library.
enum class Finish : unsigned {
    Paint = 1,
    Plate,
    Deck,
    Timber,
    Brass,
    Cloth,
    Sea,
    Sky
};

/// @brief Place a repeating tile on a flat face.
/// @details Use the same projection across neighbouring faces and cutouts. Boards run
/// fore and aft while furniture grain runs across the ship.
/// @param finish Material defining the physical tile dimensions.
/// @param p Position in assembly metres.
/// @param n Face normal in assembly coordinates.
/// @return Repeating UV coordinates in tiles.
inline glm::vec2 coordinates(Finish finish, Point p, Point n)
{
    n = glm::abs(n);
    glm::vec2 uv = n.y > std::max(n.x, n.z) ? glm::vec2(p.x, p.z)
        : n.x > n.z                         ? glm::vec2(p.z, p.y)
                                            : glm::vec2(p.x, p.y);
    switch (finish) {
    case Finish::Deck:
        return { (uv.x + flightWidth / 2) / (16 * .24f), uv.y / 6 };
    case Finish::Timber:
        return { uv.y / 1.44f, uv.x / 4 };
    case Finish::Plate:
        // Offset the joints from the centres of the island portholes.
        return (uv + glm::vec2(.55f, -.63f)) / 4.f;
    case Finish::Sea:
        return uv / glm::vec2(48, 32);
    default:
        return uv;
    }
}

namespace Texture {
    constexpr int size = 512; ///< Texels along each side of a tile.

    /// @brief Generate repeatable, decorrelated grain.
    /// @details Unsigned arithmetic wraps identically across the supported compilers.
    /// @param x Horizontal lattice position.
    /// @param y Vertical lattice position.
    /// @return Signed intensity in [-1,1].
    inline float grain(unsigned x, unsigned y)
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
    inline float noise(float u, float v, int columns, int rows)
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
    inline Sample sample(Finish finish, float u, float v)
    {
        float grit = grain(unsigned(u * size), unsigned(v * size));
        float broad = noise(u, v, 5, 7);
        float wear = .5f * broad + .3f * noise(u, v, 19, 23) + .2f * noise(u, v, 73, 71);
        if (finish == Finish::Sky) {
            float clouds = .6f * wear + .32f * noise(u, v, 13, 14) + .18f * noise(u, v, 41, 47) + .08f * noise(u, v, 119, 97) + .04f * grit;
            float cover = glm::smoothstep(-.25f, .38f, clouds);
            float fade = glm::smoothstep(0.f, .09f, std::min(v, 1 - v));
            Point light = glm::mix(Point(.89f, .95f, 1.01f), Point(1.24f, 1.12f, 1.03f), cover);
            return { glm::mix(Point(1), light - .09f * std::abs(broad), fade), 1, 0 };
        }
        if (finish == Finish::Sea) {
            float chop = noise(u, v + .012f * broad, 19, 53) + .4f * noise(u, v, 55, 129);
            float ripples = noise(u + .01f * chop, v, 84, 172);
            float crest = glm::smoothstep(.73f, 1.4f, chop + .35f * ripples);
            return { Point(1 + .09f * chop + .32f * crest), .35f + .15f * crest,
                2.2f * wear + 1.2f * chop + .18f * ripples + .045f * grit };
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
        if (finish == Finish::Plate) {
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
    inline Engine::DetailLayer bake(Finish finish)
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

    /// @brief Build the common library for the ship and its surroundings.
    /// @details Generate in layer order once per process, independently of the GL context.
    /// @return Shared immutable material tiles.
    inline std::shared_ptr<const Engine::DetailMaps> library()
    {
        static const std::shared_ptr<const Engine::DetailMaps> maps = [] {
            auto result = std::make_shared<Engine::DetailMaps>();
            result->size = size;
            for (unsigned i = 1; i <= unsigned(Finish::Sky); ++i)
                result->layers.push_back(bake(Finish(i)));
            return result;
        }();
        return maps;
    }
}
}
