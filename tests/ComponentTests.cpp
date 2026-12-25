#include <array>
#include <gtest/gtest.h>
#include <orion/Lettering.h>
#include <orion/Materials.h>
#include <orion/MeshBuilder.h>
#include <orion/Navigation.h>
#include <type_traits>

/// @file
/// @brief Exercise reusable project components without a host or project module.

namespace orion::Tests {

/// @brief Verify that raw RGB colours remain usable without implicit material conversion.
/// @details A plain builder must retain the tint and release its previous geometry.
TEST(Modules, PlainMeshColours)
{
    static_assert(!std::is_convertible_v<glm::vec3, MeshPaint>);
    MeshBuilder<> builder;
    const glm::vec3 colour(.2f, .4f, .7f);
    builder.triangle(colour, { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 });
    const Mesh mesh = builder.release();
    ASSERT_EQ(mesh->size(), 3u);
    for (const Vertex& vertex : *mesh)
        EXPECT_EQ(vertex.tint, colour);
    EXPECT_TRUE(builder.release()->empty());
}

/// @brief Fit a fascia above existing openings without masking trim.
/// @details Overlapping obstacles may be supplied in any order.
TEST(Modules, ClearFascia)
{
    const std::array<glm::vec2, 2> blocked { glm::vec2(3, 4), glm::vec2(1, 3.2f) };
    EXPECT_EQ(clearBand(2.4f, 5, .5f, blocked), 4.f);
    EXPECT_FALSE(clearBand(2.4f, 4.4f, .5f, blocked));
    EXPECT_EQ(clearBand(2.4f, 4.4f, .5f, { }), 2.4f);
}

/// @brief Verify sash panel positions, outward glass normals and count.
/// @details Checks each vertex against the expected wall bounds and counts glazed lights.
/// @param mesh Triangle list produced by the elevation builder.
/// @param foot Base anchor of the wall segment.
/// @param glass Tint assigned to glazing vertices.
static void checkElevationSash(const Mesh& mesh, const glm::vec3& foot, const glm::vec3& glass)
{
    int lights = 0;
    for (const Vertex& vertex : *mesh) {
        EXPECT_LE(std::abs(vertex.position.z - foot.z), 1.001f);
        EXPECT_GE(vertex.position.y, 4.f);
        EXPECT_LE(vertex.position.y, 6.f);
        EXPECT_LE(vertex.position.x, foot.x);
        if (vertex.tint == glass) {
            ++lights;
            EXPECT_LT(vertex.normal.x, -.999f);
        }
    }
    EXPECT_EQ(lights, 6 * 3 * 4);
}

/// @brief Fit a divided sash on a rotated wall and reject invalid subdivisions.
/// @details Check panel depths, dimensions, outward glass and recovery after rejection.
TEST(Modules, Elevations)
{
    const glm::vec3 foot(20, 3, 11), right(0, 0, 1), frame(.1f), glass(.45f);
    EXPECT_THROW(Elevation(foot, glm::vec3(0, 1, 0)), std::invalid_argument);
    Elevation wall(foot, right);
    EXPECT_THROW(wall.grid(frame, glass, { 0, 1, 2, 2 }, { 0, 4 }), std::invalid_argument);
    EXPECT_TRUE(wall.release()->empty());
    wall.grid(frame, glass, { 0, 1, 2, 2 }, { 3, 4 });
    checkElevationSash(wall.release(), foot, glass);
    EXPECT_THROW(wall.bow(frame, { 0, 0, 2, 3 }, -1, 0), std::invalid_argument);
    EXPECT_THROW(wall.cover(frame, 0, 4, { 3, 4, 0, .1f }), std::invalid_argument);
    EXPECT_THROW(wall.panel(frame, { 0, 0, 1, 1 }, .1f, .2f), std::invalid_argument);
    EXPECT_TRUE(wall.release()->empty());
    wall.bow(frame, { 0, 0, 2, 3 }, 1, 0);
    wall.cover(glass, 0, 4, { 3, 4, 3, .1f });
    const Mesh projection = wall.release();
    bool crown            = false;
    bool edge             = false;
    for (const Vertex& vertex : *projection) {
        EXPECT_NEAR(glm::length(vertex.normal), 1.f, .001f);
        if ((vertex.tint == frame) && (vertex.position == glm::vec3(19, 6, 11)))
            crown = true;
        if ((vertex.tint == glass) && (vertex.position == glm::vec3(17, 7, 13)))
            edge = true;
    }
    EXPECT_TRUE(crown && edge);
    wall.bow(frame, { 0, 0, 4, 3 }, 2, 0, { "ARTS", glass });
    const Mesh labelled = wall.release();
    int letters         = 0;
    for (const Vertex& vertex : *labelled) {
        if (vertex.tint == glass) {
            EXPECT_NEAR(glm::length(glm::vec2(vertex.position.x - 20, vertex.position.z - 11)), 2.018f, .001f);
            EXPECT_LT(vertex.normal.x, 0);
            ++letters;
        }
    }
    EXPECT_GT(letters, 60);
    EXPECT_TRUE(wall.release()->empty());
}

/// @brief Check storefront fitting in a rotated exterior wall.
/// @details Reject undersized units and verify the glazing and outward lettering.
TEST(Modules, Storefront)
{
    const StorefrontStyle style { { .1f, .2f, .3f }, { .8f, .6f, .3f }, .5f, 1.4f, true };
    const glm::vec3 foot(40, 6, 90), right(0, 0, 1);
    EXPECT_THROW(storefront({ foot, right, 1 }, style, "Books"), std::invalid_argument);
    const Mesh mesh = storefront({ foot, right, 6 }, style, "Books & Art");
    int ink         = 0;
    int glass       = 0;
    for (const Vertex& vertex : *mesh) {
        EXPECT_LE(std::abs(vertex.position.z - foot.z), 3.001f);
        EXPECT_LT(vertex.position.x, foot.x);
        if ((vertex.tint == style.ink) && (vertex.position.y > foot.y + 2.42f)) {
            EXPECT_LT(vertex.normal.x, -.999f);
            ++ink;
        }
        glass += vertex.tint == glm::vec3(.18f, .29f, .35f);
    }
    EXPECT_GT(ink, 100);
    EXPECT_GT(glass, 4);
    EXPECT_FALSE(Lettering::fitLine("&", 1, .2f).empty());
    StorefrontStyle display = style;
    for (StorefrontDisplay treatment :
        { StorefrontDisplay::shelves, StorefrontDisplay::bars, StorefrontDisplay::pendants }) {
        display.display     = treatment;
        const Mesh detailed = storefront({ foot, right, 6 }, display, "Books & Art");
        EXPECT_GT(detailed->size(), mesh->size());
        const Mesh preserved = storefront({ foot, right, 6 }, display, "Books & Art", true);
        for (const Vertex& vertex : *preserved)
            EXPECT_GT(vertex.position.y, foot.y + 2.3f);
    }
}

/// @brief Keep each trade display inside rotated panes on either side of the door.
/// @details Test narrow and subdivided windows, distinctive finishes and protected walls.
TEST(Modules, TradeDisplays)
{
    /// @brief Window treatment identifier.
    /// @details Shared by the fixture and storefront style.
    using Display = StorefrontDisplay;
    const glm::vec3 foot(8, 3, 10), right(0, 0, 1);
    const std::pair<Display, glm::vec3> finishes[] = { { Display::salon, { .64f, .12f, .11f } },
        { Display::pharmacy, { .04f, .8f, .32f } }, { Display::parcels, { .91f, .24f, .33f } },
        { Display::garments, { .16f, .62f, .68f } }, { Display::flowers, { .93f, .42f, .57f } } };
    for (float width : { 3.f, 9.f }) {
        StorefrontStyle style { { .1f, .2f, .3f }, { 1, 1, 1 }, 1.2f, 1.5f, false };
        const Mesh sign = storefront({ foot, right, width }, style, "Unit", true);
        for (const auto& [display, tint] : finishes) {
            style.display    = display;
            const Mesh front = storefront({ foot, right, width }, style, "Unit");
            bool left        = false;
            bool rightSide   = false;
            for (const Vertex& vertex : *front) {
                if (vertex.tint != tint)
                    continue;
                const glm::vec3 offset = vertex.position - foot;
                if ((display == Display::pharmacy) && (offset.y > 1.5f)) {
                    EXPECT_LT(std::abs(offset.z), 1.9f);
                }
                EXPECT_GT(std::abs(offset.z), .62f);
                EXPECT_LT(std::abs(offset.z), width / 2 - .12f);
                EXPECT_GT(offset.y, style.sill);
                EXPECT_LT(offset.y, 1.94f);
                EXPECT_LT(vertex.normal.x, -.999f);
                left      = left || (offset.z < 0);
                rightSide = rightSide || (offset.z > 0);
            }
            EXPECT_TRUE(left && rightSide);
            EXPECT_EQ(storefront({ foot, right, width }, style, "Unit", true)->size(), sign->size());
        }
    }
}

/// @brief Measure the centred ink limits of a fitted building name.
/// @details Check punctuation, a narrow panel, invalid sizes and recovery.
TEST(Modules, FittedNames)
{
    EXPECT_THROW(Lettering::fitLine("Hall", 0, .2f), std::invalid_argument);
    EXPECT_TRUE(Lettering::fitLine("", 2, .2f).empty());
    EXPECT_FALSE(Lettering::fitLine("'", 2, .2f).empty());
    for (float width : { 1.f, 8.f }) {
        const std::vector<std::array<glm::vec2, 3>> triangles = Lettering::fitLine("King's Hall", width, .2f);
        ASSERT_FALSE(triangles.empty());
        float left  = width;
        float right = -width;
        float top   = 0;
        for (const std::array<glm::vec2, 3>& triangle : triangles) {
            for (glm::vec2 point : triangle) {
                left  = std::min(left, point.x);
                right = std::max(right, point.x);
                top   = std::max(top, point.y);
                EXPECT_LE(std::abs(point.y), .10001f);
            }
        }
        EXPECT_NEAR(left, -right, .001f);
        const bool unitWidth = orion::exactEqual(width, 1);
        EXPECT_NEAR(unitWidth ? right : top, unitWidth ? .5f : .1f, .001f);
    }
}

/// @brief Keep ink normals consistent after translation to survey coordinates.
/// @details An invalid direction must leave the builder usable for a rotated panel.
TEST(Modules, UprightLabel)
{
    MeshBuilder<> builder;
    glm::vec3 centre(4096, 30, 6000), right(.6f, 0, .8f);
    EXPECT_THROW(builder.lettering(glm::vec3(1), centre, glm::vec3(0), "Test", 2, .2f), std::invalid_argument);
    builder.lettering(glm::vec3(1), centre, right, "North Gate", 2, .2f);
    const Mesh mesh = builder.release();
    ASSERT_FALSE(mesh->empty());
    for (const Vertex& vertex : *mesh)
        EXPECT_GT(glm::dot(vertex.normal, glm::vec3(-.8f, 0, .6f)), .99999f);
}

/// @brief Check a custom rectangular outline with a counter.
/// @details The ink and background partition the advance, including blank characters.
TEST(Modules, OutlineLettering)
{
    Lettering::Glyph glyph(
        60, { { 0, 0 }, { 60, 0 }, { 60, 100 }, { 0, 100 } }, { { 10, 20 }, { 50, 20 }, { 50, 80 }, { 10, 80 } });
    float ink   = 0;
    float paper = 0;
    glyph.fill([&](glm::vec2 left, glm::vec2 right, float low, float high, bool painted) {
        glm::vec2 widths = right - left;
        (painted ? ink : paper) += .5f * (widths.x + widths.y) * (high - low);
    });
    EXPECT_FLOAT_EQ(ink, 3600);
    EXPECT_FLOAT_EQ(paper, 2400);
    EXPECT_LT(Lettering::capital('I').width, Lettering::capital('W').width);
    EXPECT_EQ(Lettering::capital('>').width, Lettering::capital('<').width);
    for (char c : std::string("0123456789^")) {
        float area = 0;
        Lettering::capital(c).fill([&](glm::vec2 left, glm::vec2 right, float low, float high, bool painted) {
            if (painted)
                area += .5f * (right.x - left.x + right.y - left.y) * (high - low);
        });
        EXPECT_GT(area, 500) << c;
    }
    EXPECT_THROW(Lettering::Glyph(-1), std::invalid_argument);
}

/// @brief Bake a three-texel ramp and inspect both seams.
/// @details Height differences use periodic neighbours. Saturation preserves packed channel limits.
TEST(Modules, RepeatingMaterial)
{
    EXPECT_FLOAT_EQ(Texture::noise(-.25f, .125f, 3, 5), Texture::noise(.75f, 1.125f, 3, 5));
    EXPECT_FLOAT_EQ(Texture::noise(0, 0, 2, 2), Texture::grain(0, 0));
    EXPECT_THROW(Texture::noise(0, 0, 0, 1), std::invalid_argument);
    auto ramp        = [](float u, float v) { return Texture::Sample { { 1, .5f, 3 }, .5f, 3 * (u + v), .25f, 1 }; };
    DetailLayer tile = Texture::bake(3, ramp);
    ASSERT_EQ(tile.colour.size(), 9u);
    EXPECT_EQ(tile.colour[0], glm::u8vec4(128, 64, 255, 128));
    EXPECT_EQ(tile.response[0], glm::u8vec4(192, 192, 64, 255));
    EXPECT_EQ(tile.response[4], glm::u8vec4(0, 0, 64, 255));
    EXPECT_THROW(Texture::bake(0, ramp), std::invalid_argument);
    EXPECT_THROW(Texture::bake(1, { }), std::invalid_argument);
}

/// @brief Sample all six faces of a small rectangular room.
/// @details With diffuse transport disabled the result is the source field. A lit floor
/// contributes to the ceiling on the first bounce.
TEST(Modules, InteriorBake)
{
    LightBake box { { -2, 2, 4, 10 }, 3, 2 };
    auto coordinates             = [](float x, float y, float z, int) { return glm::vec3(x + 2, y, z); };
    std::vector<glm::vec3> faces = box.bake(coordinates);
    ASSERT_EQ(faces.size(), 24u);
    EXPECT_EQ(faces[0], glm::vec3(0, .75f, 5.5f));
    EXPECT_EQ(faces[4].x, 4);
    EXPECT_EQ(faces[8].y, 0);
    EXPECT_EQ(faces[12].y, 3);
    EXPECT_EQ(faces[16].z, 4);
    EXPECT_EQ(faces[20].z, 10);
    box.bounces = 1;
    box.floor   = glm::vec3(.5f);
    faces       = box.bake([](float, float, float, int face) { return glm::vec3(face == 2 ? 1 : 0); });
    EXPECT_NEAR(faces[12].x, .25f, .0001f);
    box.height = 0;
    EXPECT_THROW(box.bake(coordinates), std::invalid_argument);
}

/// @brief Open a hinged door on a raised floor.
/// @details Proximity hysteresis holds it open and contact arrests the next increment.
TEST(DoorAndLift, HingedEntrance)
{
    WalkerShape shape { 1.5f, .2f, .1f, 2 };
    HingedDoor door { { 0, 4, 0 }, { 2, .1f, 0, 90 }, 2, 3, 4 };
    glm::vec3 eye(-1, 5.5f, 1);
    for (int i = 0; i < 4; ++i)
        door.advance(&eye, shape);
    EXPECT_FLOAT_EQ(door.yaw(), 90);
    eye.x = -2.5f;
    door.advance(&eye, shape);
    EXPECT_FLOAT_EQ(door.yaw(), 90);
    EXPECT_TRUE(door.blocks({ 1, 5.5f, 0 }, shape));
    EXPECT_FALSE(door.blocks({ 1, 1.5f, 0 }, shape));
    door.advance(nullptr, shape);
    float closing = door.yaw();
    EXPECT_LT(closing, 90);
    eye = { 0, 5.5f, 0 };
    door.advance(&eye, shape);
    EXPECT_FLOAT_EQ(door.yaw(), closing);
    EXPECT_THROW((HingedDoor { { }, { 2, .1f, 0, 90 }, 3, 2, 4 }), std::invalid_argument);
}

/// @brief Move through unequal storeys without skipping intermediate stops.
/// @details Start in the middle, reverse below it and protect both open shafts and the pit.
TEST(DoorAndLift, LiftRoute)
{
    constexpr Footprint floor[] = { { -1, 1, -1, 1 } };
    Lift legs[] = { { { 0, 9, 0 }, 5, floor }, { { 0, 5, 0 }, 2, floor }, { { 0, 2, 0 }, -2, floor, .02f } };
    WalkerShape shape { 1.5f, .2f, .1f, 2 };
    LiftRoute route(legs, 4, 1);
    glm::vec3 rider(0, 6.5f, 0);
    EXPECT_FLOAT_EQ(route.height(), 5);
    EXPECT_FALSE(route.blocks(rider, shape));
    EXPECT_TRUE(route.blocks({ 0, 3.5f, 0 }, shape));
    route.request(true);
    route.advance(&rider, shape);
    EXPECT_TRUE(route.riding(rider, shape));
    EXPECT_FLOAT_EQ(rider.y, route.height() + shape.eyes);
    route.request(true);
    route.advance(&rider, shape);
    EXPECT_TRUE(route.arrived());
    EXPECT_FLOAT_EQ(route.height(), 5);
    route.request(true);
    for (int i = 0; i < 4; ++i)
        route.advance(&rider, shape);
    EXPECT_FLOAT_EQ(route.height(), 2);
    EXPECT_TRUE(route.blocks({ 0, 6.5f, 0 }, shape));
    EXPECT_FLOAT_EQ(route.fraction(0), 1);
    EXPECT_FLOAT_EQ(route.fraction(2), 0);
    route.request(true);
    glm::vec3 below(0, -.5f, 0);
    for (int i = 0; i < 4; ++i)
        route.advance(&below, shape);
    EXPECT_FALSE(route.arrived());
    EXPECT_GE(route.height(), 0);
    for (int i = 0; i < 4; ++i)
        route.advance(nullptr, shape);
    EXPECT_NEAR(route.height(), -1.98f, .001f);
    EXPECT_THROW(LiftRoute(legs, 4, 4), std::invalid_argument);
    legs[1].bottom = 1;
    EXPECT_THROW(LiftRoute(legs, 4), std::invalid_argument);
}

}
