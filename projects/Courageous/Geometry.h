#pragma once
#include "Finishes.h"
#include <orion/MeshBuilder.h>
#include <string_view>

namespace Courageous {
/// @brief Represent a display RGB colour.
/// @details Components range from zero to one and multiply the surface colour at each vertex.
using Colour = glm::vec3;

/// @brief Unpack a paint colour.
/// @details Divides each byte by 255 without changing the display encoding.
/// @param value Packed hexadecimal RGB with red in bits 16 through 23.
/// @return Normalized red, green and blue channels.
constexpr Colour rgb(unsigned value)
{
    return Colour((value >> 16u) & 255u, (value >> 8u) & 255u, value & 255u) / 255.f;
}

/// @brief Pair an authored tint with the material underneath it.
/// @details Ordinary colours use painted metal unless a fitting supplies its own finish.
struct Paint {
    Colour tint; ///< Display RGB before texturing.
    Finish finish; ///< Tile used for lit faces.

    /// @brief Choose the surface treatment for a face or assembly.
    /// @details Accepts plain colours for the common painted fittings.
    /// @param colour Display RGB tint.
    /// @param material Shared material tile.
    Paint(Colour colour, Finish material = Finish::Paint);

    /// @brief Shade one primitive corner.
    /// @details The projection direction is shared across each curved strip.
    /// @param position Object-space position in metres.
    /// @param normal Unit shading normal.
    /// @param projection Face direction for texture mapping.
    /// @param unlit Fraction of lighting bypassed.
    /// @return Complete triangle vertex.
    Orion::Vertex vertex(glm::vec3 position, glm::vec3 normal, glm::vec3 projection, float unlit) const;
};

extern const Paint enamel;
constexpr Colour grey  = rgb(0x94a1a5);
constexpr Colour pale  = rgb(0xd2d6cd);
constexpr Colour steel = rgb(0x526470);
constexpr Colour dark  = rgb(0x283845);
constexpr Colour black = rgb(0x151e27);
extern const Paint brass;
constexpr Colour signal = rgb(0xd54a35);
constexpr Colour white  = rgb(0xfff5d6);
extern const Paint timber;
constexpr Colour teal = rgb(0x386568);

using Orion::Caps;

/// @brief Build a coloured triangle list in metres.
/// @details An assembly collects its fittings in one buffer before publishing an immutable registry mesh.
class Geometry : public Orion::MeshBuilder<Paint> {
public:
    /// @brief Transfer the assembly to the mesh registry.
    /// @details Moves the vertex buffer into shared storage and clears the builder for reuse. Registry
    /// validation can throw.
    /// @param registry Destination for the immutable mesh.
    /// @param key Unique project mesh name.
    void publish(Orion::Registry& registry, std::string key);

    /// @brief Apply weather-exposed finishes before publishing an exterior assembly.
    /// @details Keep original UV projections, geometry, fabric, glass and unlit markings.
    /// @param registry Destination mesh registry. Duplicate keys fail registration.
    /// @param key Stable assembly name.
    void publishExterior(Orion::Registry& registry, std::string key);

    /// @brief Build a translucent pane with a diagonal highlight.
    /// @details Adjacent strips vary tint and opacity across one surface without overlapping decals.
    /// @param corner Starting lower corner.
    /// @param across Horizontal displacement to the far edge in metres.
    /// @param height Vertical span in metres.
    /// @param offset Start of the highlight as a fraction of pane width.
    void pane(Point corner, Point across, float height, float offset);

    /// @brief Mount a downward-facing lamp on a beam or ceiling.
    /// @details A steel case encloses the top and sides above the diffuser. A working light
    /// sits at the mouth of the case, 10 cm below the mounting surface. The recessed backing
    /// blocks upward rays without putting the emitter on a shadow-casting face.
    /// @param mount Centre of the contact with the overhead structure in metres.
    /// @param width Transverse width of the fitting in metres.
    /// @param depth Fore-and-aft length of the fitting in metres.
    void ceilingLamp(Point mount, float width, float depth);

    /// @brief Build a two-bar guardrail.
    /// @details Post spacing is at most 2.5 metres along the supplied span.
    /// @param a First post foot.
    /// @param b Last post foot, distinct from the first.
    /// @param cap Top rail tint.
    void rail(Point a, Point b, Paint cap = pale);

    /// @brief Paint a brass-edged sign.
    /// @details Fits proportional vector letters within the board and tiles their backgrounds to avoid
    /// overlapping faces.
    /// @param text Capital letters, spaces and direction symbols.
    /// @param centre Centre of the board.
    /// @param unit Board scale in metres per layout unit.
    /// @param right Horizontal unit vector along the baseline, defaulting to starboard.
    void sign(std::string_view text, Point centre, float unit, Point right = { 1, 0, 0 });
};
}
