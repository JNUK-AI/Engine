#include <gtest/gtest.h>
#include <orion/Lettering.h>
#include <orion/Materials.h>
#include <orion/Navigation.h>

/// @file
/// @brief Exercise reusable project components without a host or project module.
using namespace Orion;

/// @brief Check a custom rectangular outline with a counter.
/// @details The ink and background partition the advance, including blank characters.
TEST(Modules, OutlineLettering)
{
    Lettering::Glyph glyph(60, { { 0, 0 }, { 60, 0 }, { 60, 100 }, { 0, 100 } },
        { { 10, 20 }, { 50, 20 }, { 50, 80 }, { 10, 80 } });
    float ink = 0, paper = 0;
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
    auto ramp = [](float u, float v) {
        return Texture::Sample { { 1, .5f, 3 }, .5f, 3 * (u + v), .25f, 1 };
    };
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
    auto coordinates = [](float x, float y, float z, int) { return glm::vec3(x + 2, y, z); };
    std::vector<glm::vec3> faces = box.bake(coordinates);
    ASSERT_EQ(faces.size(), 24u);
    EXPECT_EQ(faces[0], glm::vec3(0, .75f, 5.5f));
    EXPECT_EQ(faces[4].x, 4);
    EXPECT_EQ(faces[8].y, 0);
    EXPECT_EQ(faces[12].y, 3);
    EXPECT_EQ(faces[16].z, 4);
    EXPECT_EQ(faces[20].z, 10);
    box.bounces = 1;
    box.floor = glm::vec3(.5f);
    faces = box.bake([](float, float, float, int face) { return glm::vec3(face == 2 ? 1 : 0); });
    EXPECT_NEAR(faces[12].x, .25f, .0001f);
    box.height = 0;
    EXPECT_THROW(box.bake(coordinates), std::invalid_argument);
}

/// @brief Open a hinged door on a raised floor.
/// @details Proximity hysteresis holds it open and contact arrests the next increment.
TEST(DoorAndLift, HingedEntrance)
{
    WalkerShape shape { 1.5f, .2f, .1f, 2 };
    HingedDoor door { { 0, 4, 0 }, 2, .1f, 0, 90, 2, 3, 4 };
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
    EXPECT_THROW((HingedDoor { { }, 2, .1f, 0, 90, 3, 2, 4 }), std::invalid_argument);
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
