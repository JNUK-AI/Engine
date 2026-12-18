#pragma once
#include "Layout.h"

namespace Courageous {
/// @brief Select a ship finish independently of the underlying paint colour.
/// @details Values are one-based indices into the shared material library.
enum class Finish : unsigned {
    Paint = 1,
    Plate,
    Deck,
    Timber,
    Brass,
    MachineEnamel,
    MachinedSteel,
    PolishedBrass,
    PlantRoom,
    Cloth,
    Sea,
    Sky,
    Enamel,
    Chequer,
    Worn,
    Zinc,
    Oil,
    Stripe,
    OutsidePaint,
    OutsidePlate,
    FlightBoards,
    WingUnderside,
    WingCamouflage,
    UpperWing,
    LowerWing,
    Airframe,
    Alloy,
    Panorama
};

/// @brief Place a repeating tile on a flat face.
/// @details Use the same projection across neighbouring faces and cutouts. Boards run
/// fore and aft while furniture grain runs across the ship.
/// @param finish Material defining the physical tile dimensions.
/// @param p Position in assembly metres.
/// @param n Face normal in assembly coordinates.
/// @return Repeating UV coordinates in tiles.
glm::vec2 coordinates(Finish finish, Point p, Point n);

namespace Texture {
    /// @brief Generate repeatable, decorrelated grain.
    /// @details Unsigned arithmetic wraps identically across the supported compilers.
    /// @param x Horizontal lattice position.
    /// @param y Vertical lattice position.
    /// @return Signed intensity in [-1,1].
    float grain(unsigned x, unsigned y);

    /// @brief Supply the machinery spaces with a below-deck reflection environment.
    /// @details Shares the ship's layer numbering through the plant room panorama.
    /// @return Immutable tiles and reflection settings for the plant.
    std::shared_ptr<const Engine::DetailMaps> machineryLibrary();

    /// @brief Build the common library for the ship and its surroundings.
    /// @details Generate in layer order once per process, independently of the GL context.
    /// @return Shared immutable material tiles.
    std::shared_ptr<const Engine::DetailMaps> library();
}
}
