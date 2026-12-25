#include "Aircraft.h"
#include "Geometry.h"
#include <cmath>

namespace Courageous {
namespace {
const Paint hide { rgb(0x503329), Finish::Cloth }; ///< Brown flying leather.
const Paint suit { rgb(0x726044), Finish::Cloth }; ///< Khaki flying suit.
const Paint vest { rgb(0xe6b73e), Finish::Cloth }; ///< Yellow life preserver.
const Paint webbing { rgb(0xbca77a), Finish::Cloth }; ///< Harness tape and scarf.
const Paint trim { rgb(0x251d1a), Finish::Cloth }; ///< Dark leather straps.
const Paint lens { rgb(0x253845), Finish::Alloy }; ///< Tinted goggle glass.

/// @brief Assemble a seated figure in metres about the seat cushion.
/// @details Turn the head independently before turning the entire rear gunner aft.
class Airman : public Geometry {
public:
    /// @brief Rotate the current assembly about its vertical axis.
    /// @details Apply the same rotation to the mesh normals and positions.
    /// @param degrees Heading change in degrees, positive towards port.
    void turn(float degrees)
    {
        float c = std::cos(glm::radians(degrees)), s = std::sin(glm::radians(degrees));
        glm::mat3 yaw(c, 0, -s, 0, 1, 0, s, 0, c);
        for (std::vector<Orion::Vertex>::iterator it = m_vertices.begin(); it != m_vertices.end(); ++it) {
            it->position = yaw * it->position;
            it->normal   = yaw * it->normal;
        }
    }
};

/// @brief Fit a leather flying helmet, ear cups and strapped goggles.
/// @details Build the face and headgear around an eye height of 80 cm above the cushion.
/// @param g Forward-facing head assembly.
/// @param skin Exposed face colour.
void helmet(Geometry& g, Colour skin)
{
    g.loft(skin,
        { { .686f, .026f, .036f, -.074f }, { .702f, .05f, .062f, -.054f }, { .752f, .077f, .095f, -.029f },
            { .793f, .081f, .095f, -.025f }, { .852f, .076f, .088f, -.02f } });
    g.loft(
        skin, { { .748f, .012f, .012f, -.119f }, { .759f, .017f, .02f, -.126f }, { .796f, .008f, .01f, -.116f } }, 12);
    g.tube(rgb(0x743e31), { -.019f, .729f, -.119f }, { .019f, .729f, -.119f }, .003f);
    g.loft(hide,
        { { .7f, .068f, .046f, .031f }, { .768f, .093f, .087f, .005f }, { .832f, .095f, .118f, -.016f },
            { .872f, .09f, .11f, -.017f }, { .907f, .069f, .086f, -.016f }, { .926f, .042f, .056f, -.014f },
            { .933f, .012f, .018f, -.014f } });
    g.loft(trim, { { .791f, .098f, .113f, -.011f }, { .816f, .099f, .121f, -.012f } });
    g.tube(trim, { -.026f, .804f, -.138f }, { .026f, .804f, -.138f }, .007f);
    for (float side : { -1.f, 1.f }) {
        g.disc(hide, { side * .073f, .78f, -.005f }, { side * .112f, .78f, -.005f }, .056f, 20,
            { { .043f, trim.tint }, { .034f, steel } });
        g.tube(trim, { side * .078f, .77f, -.045f }, { side * .034f, .692f, -.082f }, .009f);
        Point eye(side * .04f, .8f, -.113f);
        g.disc(trim, eye, eye + Point(side * .005f, 0, -.027f), .043f, 20, { { .036f, grey }, { .031f, lens.tint } });
        g.tube(grey, { side * .036f, .82f, -.142f }, { side * .052f, .816f, -.14f }, .002f);
    }
}

/// @brief Round a sleeve joint or gloved hand.
/// @details Overlap the adjoining sleeve ends to close the outside of a bend.
/// @param g Seated figure receiving the loft.
/// @param finish Cloth or leather material.
/// @param p Joint centre in metres.
/// @param r Joint radius in metres.
void rounded(Geometry& g, Paint finish, Point p, float r)
{
    g.loft(finish,
        { { p.y - r, .15f * r, .15f * r, p.z, p.x }, { p.y - .75f * r, .68f * r, .68f * r, p.z, p.x },
            { p.y - .38f * r, .94f * r, .94f * r, p.z, p.x }, { p.y, r, r, p.z, p.x },
            { p.y + .38f * r, .94f * r, .94f * r, p.z, p.x }, { p.y + .75f * r, .68f * r, .68f * r, p.z, p.x },
            { p.y + r, .15f * r, .15f * r, p.z, p.x } },
        16);
}

/// @brief Seat a flyer in battledress, life preserver and harness.
/// @details The pilot grips the stick, the observer leans on the port rim
/// and the gunner reaches for the gun mount. The seat hides the lower legs.
/// @param g Figure facing negative Z before placement.
/// @param station Zero for pilot, one for observer, two for gunner.
void seated(Geometry& g, int station)
{
    g.loft(suit,
        { { 0, .15f, .12f }, { .19f, .16f, .128f }, { .42f, .189f, .13f }, { .56f, .211f, .127f },
            { .614f, .166f, .104f }, { .65f, .083f, .08f } });
    g.loft(hide, { { .59f, .124f, .113f }, { .66f, .087f, .087f }, { .74f, .061f, .066f } });
    g.loft(vest, { { .548f, .173f, .151f, .021f }, { .622f, .19f, .173f, .022f }, { .65f, .142f, .13f, .035f } });
    g.loft(webbing, { { .644f, .123f, .117f }, { .676f, .114f, .109f }, { .694f, .087f, .08f } });
    for (float side : { -1.f, 1.f }) {
        g.loft(vest,
            { { .315f, .045f, .035f, -.11f, side * .074f }, { .48f, .073f, .059f, -.117f, side * .081f },
                { .596f, .075f, .059f, -.107f, side * .092f }, { .635f, .046f, .037f, -.09f, side * .095f } },
            16);
        Point strap(side * .092f, .506f, -.177f);
        g.tube(webbing, { side * .119f, .617f, -.132f }, strap, .014f);
        g.tube(webbing, strap, { side * .034f, .377f, -.155f }, .014f);
        g.tube(webbing, { side * .119f, .63f, .127f }, { -side * .105f, .258f, .115f }, .015f);
        Point shoulder(side * .188f, .537f, 0);
        Point elbow(side * .239f, .29f, -.064f);
        Point hand(side * .05f, .315f, -.309f);
        if ((station == 1) && (side < 0)) {
            elbow = { -.44f, .424f, -.058f };
            hand  = { -.465f, .419f, -.345f };
        } else if (station == 1) {
            hand = { .104f, .249f, -.29f };
        } else if (station == 2) {
            hand = { side * .06f, .495f, -.34f };
        } else {
            // Remaining stations keep the default hand position.
        }
        rounded(g, suit, shoulder, .094f);
        rounded(g, suit, elbow, .074f);
        g.tube(suit, shoulder, elbow, .092f, 16, .071f);
        g.tube(suit, elbow, hand, .073f, 16, .044f);
        g.tube(hide, glm::mix(elbow, hand, .72f), hand, .056f, 12, .043f);
        rounded(g, hide, hand, .052f);
        for (int finger = 0; finger < 4; ++finger) {
            Point knuckle = hand + Point(0, .029f - finger * .019f, -.038f);
            g.tube(hide, knuckle + Point(side * .026f, 0, .015f), knuckle - Point(side * .032f, 0, 0), .011f);
        }
        g.tube(hide, hand + Point(side * .02f, .025f, .018f), hand + Point(-side * .023f, .047f, -.018f), .016f);
        g.tube(suit, { side * .091f, .081f, 0 }, { side * .127f, .092f, -.38f }, .087f, 12, .073f);
    }
    g.box(steel, { 0, .395f, -.17f }, { .062f, .046f, .013f });
}
}

void cockpits(Geometry& body, Geometry& crew)
{
    constexpr float seats[]  = { .76f, 1.86f, 2.78f };
    constexpr float look[]   = { -8, 46, -22 };
    constexpr Colour faces[] = { rgb(0xc28a65), rgb(0xd29c78), rgb(0xb57b59) };
    for (int i = 0; i < 3; ++i) {
        float z    = seats[i];
        float y    = 2.47f - .155f * z;
        float back = z + (i == 2 ? -.29f : .29f);
        body.box(black, { 0, y - .29f, z }, { .86f, .15f, .85f });
        body.box(hide, { 0, y - .08f, back }, { .49f, .47f, .093f });
        body.loft(trim,
            { { y + .122f, .168f, .064f, back }, { y + .184f, .159f, .067f, back }, { y + .212f, .123f, .05f, back } },
            16);
        if (i == 0)
            body.tube(black, { 0, y - .22f, z - .31f }, { 0, y + .16f, z - .31f }, .023f);
        Airman flyer;
        helmet(flyer, faces[i]);
        flyer.turn(look[i]);
        seated(flyer, i);
        if (i == 2)
            flyer.turn(180);
        crew.append(flyer, { 0, y - .215f, z });
    }
}
}
