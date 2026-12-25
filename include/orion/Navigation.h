#pragma once
#include <glm/glm.hpp>
#include <limits>
#include <optional>
#include <orion/Namespace.h>
#include <span>
#include <vector>

namespace orion {
/// @brief Dimensions and angular travel.
/// @details Values are supplied together for one navigation operation.
struct DoorLeaf {
    float width { }; ///< Leaf length in metres.
    float clearance { }; ///< Extra radius around the leaf in metres.
    float closed { }; ///< Closed yaw in degrees.
    float swing { }; ///< Signed rotation to fully open in degrees.
};

/// @brief Traction and longitudinal slope.
/// @details Values are supplied together for one navigation operation.
struct RoadSurface {
    float grip { }; ///< Surface traction fraction from zero to one.
    float grade { }; ///< Sine of the slope, positive uphill along the nose.
};

/// @brief Integrate a compact vehicle with a kinematic bicycle model.
/// @details One state per car, with a 2.5 m wheelbase. Reset on teleport.
/// The caller resolves swept contact and clears speed on impact.
struct VehicleMotion {
    float speed    = 0; ///< Signed longitudinal velocity in m/s, positive forward.
    float steering = 0; ///< Front wheel angle in radians, positive right.

    /// @brief Advance one fixed tick and update heading and speed.
    /// @details Limit acceleration and braking by grip. Opposite input
    /// stops the car before engaging the other direction on a later tick.
    /// @param yaw In/out Y rotation in degrees, zero facing negative Z.
    /// @param throttle Signed drive request from -1 to 1.
    /// @param turn Signed steering request from -1 to 1, positive right.
    /// @param brake Override drive and stop without reversing.
    /// @param surface Traction and longitudinal slope.
    /// @return World XZ displacement in metres before contact resolution.
    glm::vec2 advance(float& yaw, float throttle, float turn, bool brake, RoadSurface surface);
};

/// @brief Describe a walker for local clearance queries.
/// @details All dimensions are in metres. Queries use eye positions with Y up.
struct WalkerShape {
    float eyes; ///< Eye height above the supporting surface.
    float radius; ///< Horizontal clearance on either side.
    float step; ///< Maximum vertical change in one step.
    float clearance; ///< Required free height under a descending lift.
};

/// @brief Describe a finite sloping deck with flat ends.
/// @details Endpoints are in world XZ metres, elevations are Y metres.
struct DeckSpan {
    glm::vec2 a; ///< Start of the centreline.
    glm::vec2 b; ///< End of the centreline.
    float startHeight; ///< Elevation at a.
    float endHeight; ///< Elevation at b.
    float width; ///< Full running width in metres.
};

/// @brief Find reachable support on an ordered set of deck spans.
/// @details Use the nearest projected centreline inside the width and
/// elevation limits. Consecutive spans sharing an endpoint and elevation
/// support the outer corner of a bend. Ignore zero-length spans.
/// @param spans Borrowed spans in traversal order for this query.
/// @param position Probe centre in world XZ metres.
/// @param current Previous support elevation in metres.
/// @param tolerance Exclusive vertical reach in metres.
/// @param inset Required clearance from either side in metres.
/// @return Deck elevation in metres, or no value outside reachable decks.
std::optional<float> deckSupport(
    std::span<const DeckSpan> spans, glm::vec2 position, float current, float tolerance, float inset);

/// @brief Represent a vertical barrier with rounded ends.
/// @details Endpoints share world XZ metres. Equal endpoints define a post.
struct WalkerBarrier {
    glm::vec2 a; ///< First endpoint.
    glm::vec2 b; ///< Second endpoint.
    float bottom; ///< Lower elevation in metres.
    float top; ///< Upper elevation in metres.
    float radius; ///< Nonnegative half-thickness in metres.
};

/// @brief Find the outward normal at the deepest overlapping obstacle.
/// @details Uses the same height interval and radius as walkerBlocked.
/// @param barriers Nearby fixed obstacles borrowed for this query.
/// @param body Circular probe dimensions in metres.
/// @param position Probe centre in world XZ metres.
/// @param floor Lower probe elevation in metres.
/// @return Unit normal, zero for coincident axes, or nullopt when clear.
std::optional<glm::vec2> barrierNormal(
    std::span<const WalkerBarrier> barriers, WalkerShape body, glm::vec2 position, float floor);

/// @brief Test body clearance at a proposed resting position.
/// @details Vertical contact at the soles or above the head is allowed.
/// @param barriers Nearby barriers borrowed for this query.
/// @param body Walker dimensions including total clearance height.
/// @param position Horizontal centre in world XZ metres.
/// @param floor Elevation at the soles in metres.
/// @return True when at least one solid penetrates the walker.
bool walkerBlocked(std::span<const WalkerBarrier> barriers, WalkerShape body, glm::vec2 position, float floor);

/// @brief Sweep a circular walker and retain tangential movement at contact.
/// @details Resolve up to four successive hits at constant elevation. Allow
/// movement out of initial overlap. The caller supplies floor support.
/// @param barriers Barriers covering the entire path including slides.
/// @param body Walker dimensions in metres.
/// @param position Initial world XZ centre in metres.
/// @param floor Elevation at the soles in metres.
/// @param travel Requested horizontal displacement in metres.
/// @return Resolved world XZ centre in metres.
glm::vec2 slideWalker(
    std::span<const WalkerBarrier> barriers, WalkerShape body, glm::vec2 position, float floor, glm::vec2 travel);

/// @brief Smooth supported elevation changes for one walking camera.
/// @details Reset on relocation. This state never affects collision or support.
class WalkerView {
public:
    /// @brief Follow a step with a critically damped response.
    /// @details Advance once per fixed tick, including when stationary.
    /// @param rise Signed supported height change in metres, zero during free motion.
    /// @param speed Horizontal speed in metres per second.
    /// @return Vertical offset in metres relative to the physical eye.
    float advance(float rise, float speed);

private:
    float offset   = 0; ///< Remaining eye displacement in metres.
    float velocity = 0; ///< Vertical response speed in metres per second.
};

/// @brief Track vertical motion for a supported walker.
/// @details Keep one per character. Reset to a fresh value after teleportation.
class WalkerFall {
public:
    /// @brief Begin an upward arc from confirmed support.
    /// @details Call on a press edge after checking the current floor.
    /// @param velocity Positive finite launch speed in metres per second.
    /// @return False without changing state for invalid or airborne launches.
    bool jump(float velocity);

    /// @brief Query whether vertical travel is active.
    /// @details Remains true at the apex and after overhead contact until landing.
    /// @return True between launch or support loss and touchdown.
    bool airborne() const
    {
        return inAir;
    }

    /// @brief Integrate one fixed tick of vertical movement at 9.81 metres per second squared.
    /// @details Grounded steps down within the snap distance follow the floor.
    /// The caller checks permitted upward steps before advancing.
    /// @param feet Current foot elevation in metres.
    /// @param support Target floor elevation in metres.
    /// @param snap Maximum grounded step down in metres.
    /// @param limit Highest foot elevation in metres after allowing for body height.
    /// @return New foot elevation, clamped on landing or head contact.
    float advance(float feet, float support, float snap, float limit = std::numeric_limits<float>::infinity());

private:
    bool inAir  = false; ///< Suppresses ground snap during a jump or fall.
    float speed = 0; ///< Downward speed in metres per second.
};

/// @brief Bound an axis-aligned rectangle in the XZ plane.
/// @details Limits are inclusive and expressed in metres.
struct Footprint {
    float left; ///< Minimum X.
    float right; ///< Maximum X.
    float minZ; ///< Minimum Z.
    float maxZ; ///< Maximum Z.

    /// @brief Test a position against the rectangle.
    /// @details Positive margins shrink the area and negative margins expand it.
    /// @param x World or local X in metres.
    /// @param z Corresponding Z in metres.
    /// @param margin Clearance from each edge in metres.
    /// @return Whether the adjusted rectangle contains the point.
    bool contains(float x, float z, float margin) const;
};

/// @brief Place a footprint on a horizontal plane.
/// @details Use the same coordinates for walkable surfaces and obstacles.
struct Platform {
    float level; ///< Floor elevation in metres.
    Footprint area; ///< Horizontal extent.
};

/// @brief Test a circular footprint against a solid convex polygon.
/// @details Coordinates share a horizontal frame in metres. Either winding is accepted.
/// @param outline Ordered vertices borrowed for the call. Adjacent duplicates are ignored.
/// @param centre Disc centre in the outline's frame.
/// @param radius Nonnegative disc radius in metres.
/// @return True on overlap or contact, false for fewer than three distinct vertices.
bool intersectsConvexOutline(std::span<const glm::vec2> outline, glm::vec2 centre, float radius);

/// @brief Collect rectangular obstacles on discrete floors.
/// @details Use resolved floor elevations for exact matching. Queries test short steps, not swept volumes.
struct CollisionMap {
    std::vector<Platform> solids; ///< Static obstacles and temporary moving footprints.

    /// @brief Add a centred obstacle.
    /// @details The footprint excludes the querying walker's clearance.
    /// @param level Floor elevation in metres.
    /// @param x Centre X in metres.
    /// @param z Centre Z in metres.
    /// @param width Full X extent in metres.
    /// @param depth Full Z extent in metres.
    void block(float level, float x, float z, float width, float depth);

    /// @brief Check clearance on one floor.
    /// @details Expands each solid by the given radius on both axes.
    /// @param level Floor elevation in metres.
    /// @param x Proposed X in metres.
    /// @param z Proposed Z in metres.
    /// @param radius Horizontal clearance in metres.
    /// @return True on contact with any expanded obstacle.
    bool blocked(float level, float x, float z, float radius) const;
};

/// @brief Connect two landings by a straight flight in any horizontal direction.
/// @details Walkers follow a continuous slope over the visible treads.
struct StairFlight {
    glm::vec3 start; ///< First landing centre in metres.
    glm::vec3 end; ///< Opposite landing centre in metres.
    float halfWidth; ///< Distance from centreline to either rail in metres.

    float maximumRise = .2f; ///< Maximum vertical spacing of adjacent tread tops in metres.
    float railRadius  = 0; ///< Rail thickness from its centre in metres. Zero leaves approaches open.

    /// @brief Divide the flight into equally spaced treads.
    /// @details Tread centres sample the incline halfway through each interval.
    /// @return Number of treads, or zero for a flat flight or invalid rise.
    int treadCount() const;

    /// @brief Check whether a walker is on the incline or approaching a landing.
    /// @details Match elevation as well as width to exclude decks above or below the stairs.
    /// @param floor Ground point below the walker in world metres.
    /// @param approach Extra reach beyond either landing in metres.
    /// @return True when this flight can support the walker's shoes.
    bool supports(glm::vec3 floor, float approach) const;

    /// @brief Sample the walking surface.
    /// @details Interpolates in either ascent or descent order.
    /// @param fraction Distance along the flight from zero to one.
    /// @return Surface height in metres.
    float height(float fraction) const;

    /// @brief Resolve a short step near the flight.
    /// @details Prevents lateral entry through a rail and excessive changes in height.
    /// A positive rail radius reserves walker clearance around both ends in flight-local axes.
    /// @param from Current eye position in metres.
    /// @param x Proposed X in metres.
    /// @param z Proposed Z in metres.
    /// @param shape Walking clearance.
    /// @return If blocked, unchanged eyes; otherwise adjusted eyes or no result outside the flight.
    std::optional<glm::vec3> step(glm::vec3 from, float x, float z, WalkerShape shape) const;
};

/// @brief Move reversibly between two stops in fixed ticks.
/// @details Preview the next fraction before committing so an obstruction can pause motion.
class TravelDrive {
public:
    /// @brief Start stationary at either stop.
    /// @details Throws invalid_argument for a nonpositive duration.
    /// @param duration Full travel in simulation ticks.
    /// @param extended Start at full extension when true.
    explicit TravelDrive(int duration, bool extended = false);

    /// @brief Reverse the requested direction.
    /// @details Keeps the current position, including when obstructed.
    void reverse();

    /// @brief Check whether motion is complete.
    /// @details A blocked drive retains its target.
    /// @return True only at the requested stop.
    bool arrived() const;

    /// @brief Read the displacement.
    /// @details Eases in and out while retaining exact endpoints.
    /// @return Normalised extension from zero to one.
    float fraction() const;

    /// @brief Advance one permitted tick.
    /// @details Further ticks at the requested stop are harmless.
    void advance();

    /// @brief Preview a proposed motion.
    /// @details Preserves position and direction.
    /// @return Normalised extension after one permitted tick.
    float next() const;

private:
    int m_duration; ///< Full travel in ticks.
    int m_tick; ///< Current extension in ticks.
    bool m_extended; ///< Requested stop.
};

/// @brief Operate paired leaves sliding along X across a passage.
/// @details The opening spans twice the leaf width. The passage boundaries extend to its sides.
struct SlidingDoor {
    glm::vec3 sill; ///< Centre of the threshold in metres.
    float width; ///< Travel and width of each leaf in metres.
    float height; ///< Leaf height in metres.
    float halfDepth; ///< Clearance on either side of the door plane in metres.

    float frameHalfWidth = 2 * width; ///< Distance in metres to the outer edge of each fixed pocket.

    /// @brief Locate a leaf centre.
    /// @details Leaves meet at the sill centre when closed.
    /// @param side Negative one for left or positive one for right.
    /// @param fraction Normalised opening.
    /// @return Leaf position in metres.
    glm::vec3 leaf(float side, float fraction) const;

    /// @brief Check passage through the current gap.
    /// @details Only checks walkers on the sill level.
    /// @param eye Proposed eye position in metres.
    /// @param fraction Normalised opening.
    /// @param shape Walking clearance.
    /// @return Whether the walker intersects a closed portion of the passage.
    bool blocks(glm::vec3 eye, float fraction, WalkerShape shape) const;

    /// @brief Advance unless the leaves would close on a walker.
    /// @details Opening always proceeds. A blocked closure retries on the next tick.
    /// @param drive Runtime travel state.
    /// @param eye Borrowed eye position in metres or null for an empty passage.
    /// @param shape Walking clearance.
    void advance(TravelDrive& drive, const glm::vec3* eye, WalkerShape shape) const;
};

/// @brief Operate a vertical lift between two floors.
/// @details The platform can sit slightly above the lower floor when fully descended.
struct Lift {
    glm::vec3 top; ///< Origin at the upper landing in metres.
    float bottom; ///< Lower floor elevation in metres.
    std::span<const Footprint> sections; ///< Local rectangles whose storage must outlive the lift.
    float offset  = 0; ///< Platform height above the bottom stop in metres.
    float contact = .04f; ///< Rider contact tolerance in metres.
    float landing = .05f; ///< Landing interlock tolerance in metres.

    /// @brief Locate the platform.
    /// @details Interpolates the two physical stop heights.
    /// @param fraction Normalised downward travel.
    /// @return Platform elevation in metres.
    float height(float fraction) const;

    /// @brief Query the union of platform sections.
    /// @details Ignores elevation.
    /// @param point World position in metres.
    /// @param margin Signed inset in metres, negative to expand.
    /// @return Whether any adjusted section contains the point.
    bool contains(glm::vec3 point, float margin = 0) const;

    /// @brief Identify a rider on a moving platform.
    /// @details A walker at a stop can leave freely.
    /// @param eye Eye position in metres.
    /// @param fraction Normalised downward travel.
    /// @param shape Walking clearance.
    /// @return True for an embarked walker between stops.
    bool riding(glm::vec3 eye, float fraction, WalkerShape shape) const;

    /// @brief Protect an open shaft or insufficient headroom.
    /// @details Applies at both landings, independently of rider motion.
    /// @param eye Proposed eye position in metres.
    /// @param fraction Normalised downward travel.
    /// @param shape Walking clearance.
    /// @return Whether to reject the proposed step.
    bool blocks(glm::vec3 eye, float fraction, WalkerShape shape) const;

    /// @brief Advance the platform and carry an embarked walker.
    /// @details Stops for a straddled shaft or insufficient clearance below a descending platform.
    /// @param drive Runtime travel state.
    /// @param eye Borrowed mutable eye position in metres, or null for no walker.
    /// @param shape Walking clearance.
    void advance(TravelDrive& drive, glm::vec3* eye, WalkerShape shape) const;
};

/// @brief Drive a vertical platform through consecutive storeys.
/// @details Legs run from highest to lowest. Keep the leg array and footprint
/// storage alive and immutable for the lifetime of the route and its copies.
class LiftRoute {
public:
    /// @brief Start at a landing with the motor stopped.
    /// @details Throws invalid_argument for empty, disconnected or misaligned
    /// legs, nonpositive duration or invalid starting index. Only the final
    /// landing can have an offset.
    /// @param legs Contiguous downward legs sharing the same platform.
    /// @param ticks Duration of each leg in fixed updates.
    /// @param start Zero-based landing index from the top.
    LiftRoute(std::span<const Lift> legs, int ticks, size_t start = 0);

    /// @brief Select an adjacent landing or reverse a moving drive.
    /// @details At either end the only possible direction is selected.
    /// @param down Prefer the lower landing at an intermediate stop.
    void request(bool down);

    /// @brief Attempt one fixed update.
    /// @details Reuses the active leg's passenger and obstruction checks.
    /// @param eye Borrowed mutable rider position in metres, or null.
    /// @param shape Walker dimensions.
    /// @return Signed change in active leg fraction, positive down and zero when stalled.
    float advance(glm::vec3* eye, WalkerShape shape);

    /// @brief Read the current platform height.
    /// @details Includes the final landing offset.
    /// @return Elevation in metres.
    float height() const;

    /// @brief Check the requested stop.
    /// @details A stalled drive is still in transit.
    /// @return True at rest at a landing.
    bool arrived() const;

    /// @brief Read one leg's downward travel.
    /// @details Completed legs stay extended while lower legs move.
    /// Throws out_of_range for an invalid leg.
    /// @param leg Zero-based leg index from the top.
    /// @return Fraction from zero to one.
    float fraction(size_t leg) const;

    /// @brief Identify passengers during travel.
    /// @details Docked passengers can step off.
    /// @param eye Walker eye position in metres.
    /// @param shape Walker dimensions.
    /// @return True to suspend horizontal movement.
    bool riding(glm::vec3 eye, WalkerShape shape) const;

    /// @brief Protect every exposed well along the route.
    /// @details The bottom floor stays accessible when headroom permits.
    /// @param eye Proposed walker eye position in metres.
    /// @param shape Walker dimensions.
    /// @return True when the proposed step would enter a blocked region.
    bool blocks(glm::vec3 eye, WalkerShape shape) const;

private:
    std::span<const Lift> m_legs; ///< Borrowed route geometry.
    int m_ticks; ///< Duration of each stroke.
    size_t m_leg; ///< Current stroke index.
    TravelDrive m_drive; ///< Reversible travel on the selected leg.
};

/// @brief Operate a vertical door with a proximity sensor.
/// @details Uses degrees around +Y from +Z and measures approach from the
/// closed leaf centre. Contact with a proposed pose suspends travel.
class HingedDoor {
public:
    /// @brief Configure a closed door.
    /// @details Throws invalid_argument for invalid dimensions, nonfinite poses,
    /// reversed sensor distances or nonpositive duration.
    /// @param pivot Floor-level hinge in metres.
    /// @param leaf Dimensions and angular travel.
    /// @param enter Opening distance in metres.
    /// @param leave Closing distance in metres, at least enter.
    /// @param ticks Duration of a full swing in fixed updates.
    HingedDoor(glm::vec3 pivot, DoorLeaf leaf, float enter, float leave, int ticks);

    glm::vec3 hinge; ///< Current floor-level pivot in metres.

    /// @brief Read the visible leaf angle.
    /// @details Interpolates with the reversible drive.
    /// @return Current yaw in degrees.
    float yaw() const;

    /// @brief Test the current door against a walker.
    /// @details Includes the hinge and tip, restricted to the threshold level.
    /// @param eye Proposed eye position in metres.
    /// @param shape Walker dimensions.
    /// @return True on overlap.
    bool blocks(glm::vec3 eye, WalkerShape shape) const;

    /// @brief Update proximity and attempt a single swing increment.
    /// @details The leaf closes automatically after the walker leaves.
    /// @param eye Borrowed eye position in metres or null for no walker.
    /// @param shape Walker dimensions.
    void advance(const glm::vec3* eye, WalkerShape shape);

private:
    /// @brief Check clearance at an arbitrary angle.
    /// @details Projects the horizontal walker centre onto the finite leaf.
    /// @param eye Eye position in metres.
    /// @param shape Walker dimensions.
    /// @param angle Yaw in degrees.
    /// @return True on overlap.
    bool overlaps(glm::vec3 eye, WalkerShape shape, float angle) const;

    float m_width; ///< Leaf length from the hinge in metres.
    float m_clearance; ///< Collision margin around the leaf in metres.
    float m_closed; ///< Initial yaw in degrees.
    float m_swing; ///< Signed angular travel in degrees.
    float m_enter; ///< Opening radius in metres.
    float m_leave; ///< Closing radius in metres.
    TravelDrive m_drive; ///< Current swing.
    bool m_opening = false; ///< Requested end of travel.
};
}
