#pragma once
#include <array>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <orion/Navigation.h>
#include <span>
#include <unordered_map>
#include <vector>

namespace Orion {
/// @brief Fixed-tick head and geometric field of view for a seated driver.
/// @details Local forward is negative Z. Positive gaze turns right.
struct DriverVision {
    float yaw = 0; ///< Head angle relative to the cabin in degrees.
    float horizontal = 180; ///< Full horizontal field in degrees.
    float vertical = 110; ///< Full vertical field in degrees.
    float range = 120; ///< Maximum sight distance in metres.
    float turnLimit = 70; ///< Maximum yaw on either side in degrees.
    float turnRate = 150; ///< Head rotation speed in degrees per second.

    /// @brief Turn toward an intended bearing.
    /// @details Advances one simulation tick and rejects nonfinite requests.
    /// @param degrees Desired cabin-relative bearing.
    void look(float degrees);

    /// @brief Check angular and range limits.
    /// @details Test before casting rays against scene geometry.
    /// @param delta Target relative to the eyes in cabin axes, metres.
    /// @return True inside the current view.
    bool includes(glm::vec3 delta) const;

    /// @brief Test a sight segment against a vertical capsule footprint.
    /// @details Clip the ray to the obstacle height before testing its plan view.
    /// @param eye World origin in metres.
    /// @param target World endpoint in metres.
    /// @param wall Height-bounded obstacle in world metres.
    /// @return True if the obstacle interrupts the sight line.
    static bool blocked(glm::vec3 eye, glm::vec3 target, const WalkerBarrier& wall);
};

/// @brief Direction suggested by an observed indicator.
/// @details Relative to the observed vehicle's heading, independent of traffic handedness.
enum class ObservedTurn {
    None, ///< No recent indication.
    Left, ///< Left indication.
    Right, ///< Right indication.
};

/// @brief Short-lived estimate of one observed road user.
/// @details Own one track per observer and target. Missing samples never read target state.
class VisualTrack {
public:
    static constexpr unsigned retention = 120; ///< Two seconds at 60 simulation ticks per second.

    /// @brief Record one tick of sight or occlusion.
    /// @details Reject nonfinite positions. Estimate horizontal velocity across actual
    /// observation intervals and project from the last sighting until expiry.
    /// @param sighting Observed world position in metres or null when unseen.
    /// @param flash Visible illuminated direction lamp, if any.
    /// @return Observed or predicted centre, empty before first sight or after expiry.
    std::optional<glm::vec3> update(std::optional<glm::vec3> sighting, ObservedTurn flash = ObservedTurn::None);

    /// @brief Recall a recent visible direction indication.
    /// @details A dark lamp does not immediately cancel a blinking signal.
    /// @return Last observed side for up to one second.
    ObservedTurn turn() const { return m_turn; }

    /// @brief Read estimated travel in the horizontal plane.
    /// @details A single observation or expired track gives zero.
    /// @return X and Z velocity in metres per second.
    glm::vec2 velocity() const { return m_velocity; }

private:
    ObservedTurn m_turn = ObservedTurn::None; ///< Most recent visible indication.
    unsigned m_flashAge = 0; ///< Fixed ticks since the last observed flash.
    std::optional<glm::vec3> m_seen; ///< Last actual world position.
    glm::vec2 m_velocity { }; ///< Measured horizontal velocity.
    unsigned m_age = 0; ///< Elapsed unseen ticks.
};

/// @brief Schedule a seated driver's attention at priority approaches.
/// @details Recent side checks expire independently. A conflict preempts a glance.
class DriverAttention {
public:
    /// @brief Choose the next gaze after processing the current view.
    /// @details Call once per fixed tick. Turn forward between checks and after departure.
    /// @param eyes Driver's current gaze, advanced by one tick.
    /// @param approaching True when preparing to enter a priority junction.
    /// @param blocked True when a queue or occupied exit prevents entry.
    /// @param bearing Optional observed or remembered threat angle in degrees, positive right.
    /// @return True outside the approach or ready to proceed after both checks.
    bool advance(DriverVision& eyes, bool approaching, bool blocked, std::optional<float> bearing);

private:
    unsigned m_left = 0; ///< Remaining ticks of a recent left check.
    unsigned m_right = 0; ///< Remaining ticks of a recent right check.
    unsigned m_dwell = 0; ///< Consecutive observations at the intended side.
    unsigned m_forward = 0; ///< Forward observations required before the next check.
    int m_watch = 0; ///< Signed consecutive ticks tracking traffic to one side.
    int m_side = 0; ///< Current glance, negative left or positive right.
};

/// @brief One directed route segment.
/// @details A self-link ends a path. Other links may merge or form cycles.
struct LaneNode {
    glm::vec2 point; ///< Horizontal world coordinates in metres.
    size_t next; ///< Index of the downstream station.
    float limit; ///< Local cruise speed in metres per second.
    float setback = 0; ///< Positive holding distance upstream of this junction link in metres.
    bool circulating = false; ///< Station lies on a roundabout rim.
    bool junction = false; ///< End of an approach to a multi-arm junction.
    bool exit = false; ///< An outgoing road leaves the rim at this station.
    unsigned shared = 0; ///< Common single-lane section, zero on independent lanes.
};

/// @brief A direction change on an ordered route.
/// @details Indices refer to the route that produced the manoeuvre.
struct LaneManoeuvre {
    size_t begin; ///< First station of the connecting link.
    size_t end; ///< First station on the departing road.
    std::optional<size_t> preceding; ///< Last unused exit before the chosen exit.
    float degrees; ///< Signed heading change or accumulated rim sweep, positive clockwise in XZ.
    bool roundabout; ///< True for a complete or already underway roundabout traversal.
};

/// @brief A vehicle's location along a directed segment.
/// @details Values belong to the network that created them.
struct LanePosition {
    size_t node = 0; ///< Start of current segment.
    float offset = 0; ///< Forward displacement in metres.
};

/// @brief Snapshot of a possible conflicting vehicle.
/// @details Lane followers use the route graph. Free vehicles use a horizontal velocity.
struct LaneTraffic {
    LanePosition at; ///< Network station for lane followers.
    float speed; ///< Forward speed in metres per second.
    glm::vec2 origin { }; ///< Free vehicle position in metres.
    glm::vec2 direction { }; ///< Unit heading for free travel, zero for lane followers.
    ObservedTurn turn = ObservedTurn::None; ///< Recent visual evidence of a possible turn.
};

/// @brief Immutable lane geometry shared by independent drivers.
/// @details Sampling and speed planning use horizontal metres and fixed simulation ticks.
class LaneNetwork {
public:
    /// @brief Validate and own a directed graph.
    /// @details Throws invalid_argument on empty, invalid or degenerate links.
    /// @param nodes Positions, speed limits and outgoing links.
    /// @param branches Additional directed connections by station index.
    explicit LaneNetwork(std::vector<LaneNode> nodes, std::vector<std::pair<size_t, size_t>> branches = { });

    /// @brief Identify the single-lane section at a station.
    /// @details A zero identifies ordinary lanes. Invalid indices throw.
    /// @param node Index in this graph or route.
    /// @return Shared identifier common to both travel directions.
    unsigned shared(size_t node) const { return m_nodes.at(node).shared; }

    /// @brief Find through journeys on a nearby shared road.
    /// @details Follow the straightest incoming connection and default exit.
    /// Reject invalid search geometry. Returned paths own their stations.
    /// @param eye Observer position in horizontal metres.
    /// @param radius Maximum station distance in metres.
    /// @return Ordered exercise routes for the nearest shared section.
    std::vector<std::shared_ptr<const LaneNetwork>> sharedRoutes(glm::vec2 eye, float radius) const;

    /// @brief Find reachable stations in a route distance interval.
    /// @details Exclude the origin. Reject invalid ranges and out-of-range origins.
    /// @param origin Starting station.
    /// @param minimum Shortest allowed journey in metres.
    /// @param maximum Longest allowed journey in metres.
    /// @return Station indices in increasing shortest-path distance order.
    std::vector<size_t> destinations(size_t origin, float minimum, float maximum) const;

    /// @brief Extract a finite shortest path through directed branches.
    /// @details Validate both indices and retain limits and yield distances. The
    /// returned network owns its stations and terminates at the requested goal.
    /// @param origin Starting station in the shared network.
    /// @param destination Target station in the same network.
    /// @return Independent path or null for an unreachable or identical destination.
    std::shared_ptr<const LaneNetwork> route(size_t origin, size_t destination) const;

    /// @brief Join consecutive routes for steering and braking lookahead.
    /// @details Reject nonlinear networks and mismatched endpoints. The shared
    /// station takes its limit and setback from the departing route.
    /// @param onward Next ordered path from the current destination.
    /// @return An independent path with the overlapping endpoint included once.
    LaneNetwork followedBy(const LaneNetwork& onward) const;

    /// @brief Extract junctions and roundabout departures in traversal order.
    /// @details Requires a linear route. An unfinished rim has no known exit.
    /// @return Geometry and indices for each manoeuvre, including straight continuations.
    std::vector<LaneManoeuvre> manoeuvres() const;

    /// @brief Check whether this route still needs an exit.
    /// @details Use on an ordered route before scheduling its continuation.
    /// @return True when the final station lies on a circulating lane.
    bool endsOnRoundabout() const { return m_nodes.back().circulating; }

    /// @brief Return the number of potential starting stations.
    /// @details Indices are stable for this network's lifetime.
    /// @return Number of nodes.
    size_t size() const { return m_nodes.size(); }

    /// @brief Advance along links, clamping at a path end.
    /// @details Reject invalid distances or offsets before walking the graph.
    /// @param from Starting position.
    /// @param metres Nonnegative forward distance in metres.
    /// @return Downstream station and residual distance.
    LanePosition ahead(LanePosition from, float metres) const;

    /// @brief Find the closest forward station within a local travel window.
    /// @details Restrict the search to the current directed path to avoid jumping
    /// across crossings. Reject invalid points or windows outside 0 to 10000 m.
    /// @param from Last accepted station.
    /// @param position Measured chassis centre in horizontal metres.
    /// @param reach Maximum forward distance in metres.
    /// @return Nearest station, preferring the first on ties.
    LanePosition project(LanePosition from, glm::vec2 position, float reach) const;

    /// @brief Interpolate the horizontal path.
    /// @details Uses bounds-checked links with linear interpolation.
    /// @param at Valid network position.
    /// @return Horizontal position in metres.
    glm::vec2 point(LanePosition at) const;

    /// @brief Find a directed stop line on the route ahead.
    /// @details Follow successors for up to 70 metres. Reject degenerate bars and directions.
    /// @param at Current lane position.
    /// @param a First stop line endpoint in metres.
    /// @param b Second stop line endpoint in metres.
    /// @param facing Direction towards controlled traffic.
    /// @return Route metres to the crossing or infinity if absent.
    float stopDistance(LanePosition at, glm::vec2 a, glm::vec2 b, glm::vec2 facing) const;
    /// @brief Anticipate a visible speed restriction on the planned route.
    /// @details Allow comfortable braking at 2 m/s². Ignore unrelated or receding signs.
    /// @param at Current lane position.
    /// @param a First edge of the controlled span in metres.
    /// @param b Other edge of the span in metres.
    /// @param facing Direction towards approaching traffic.
    /// @param posted Positive sign speed in m/s. Invalid values throw std::invalid_argument.
    /// @return Fraction of current lane speed, at most one.
    float signPace(LanePosition at, glm::vec2 a, glm::vec2 b, glm::vec2 facing, float posted) const;

    /// @brief Find the next upstream hold within the planning horizon.
    /// @details Skip crossings already entered by this vehicle.
    /// @param at Current lane station.
    /// @return Distance in metres or infinity when no hold is ahead.
    float nextHold(LanePosition at) const;

    /// @brief Limit travel before a priority crossing or merge.
    /// @details Test the swept paths of approaching vehicles and leave space
    /// to clear the junction. A driver past the holding point continues.
    /// @param at Yielding vehicle's station.
    /// @param current Forward speed in metres per second.
    /// @param clear Unobstructed distance on the intended route in metres.
    /// @param others Nearby vehicles on the same level, excluding the caller.
    /// @param conflict Optional output for the current centre of the conflicting vehicle, empty for queues or clear travel.
    /// @param roads Public lane geometry for observed traffic. Defaults to this network.
    /// @return Travel in metres to the holding point or the original clearance.
    float giveWay(LanePosition at, float current, float clear, std::span<const LaneTraffic> others, std::optional<glm::vec2>* conflict = nullptr, const LaneNetwork* roads = nullptr) const;

    /// @brief Advance along an ordered route at each segment's limit.
    /// @details Clamp at the destination. Reject invalid positions, times and traversed branches or loops.
    /// @param at Starting station and offset in metres.
    /// @param seconds Nonnegative elapsed free-flow seconds.
    /// @return Station and offset at the end of the interval.
    LanePosition afterSeconds(LanePosition at, double seconds) const;

    /// @brief Estimate the remaining free-flow time on an ordered route.
    /// @details Reject nonsequential successors and invalid lane positions.
    /// @param at Start station and offset in metres.
    /// @return Seconds at each segment's speed limit, excluding delays.
    float travelTime(LanePosition at) const;

    /// @brief Find a rolling speed consistent with the visible road ahead.
    /// @details Anticipate bends, lower limits and terminal stations within
    /// braking range. Use for initial placement before integrating motion.
    /// @param at Position along a directed route.
    /// @param clear Unoccupied travel in metres after vehicle clearance.
    /// @param cruise Preferred fraction of the current limit in (0, 1].
    /// @return Target speed in metres per second.
    float targetSpeed(LanePosition at, float clear, float cruise = 1) const;

    /// @brief Plan speed for the next fixed tick.
    /// @details Anticipate bends and speed limits, brake for a stop and cap travel at clearance.
    /// @param at Current position.
    /// @param current Nonnegative forward speed in metres per second.
    /// @param clear Unoccupied travel in metres after allowing for vehicle size.
    /// @param cruise Preferred fraction of the current lane limit in (0, 1].
    /// @return New forward speed in metres per second.
    float speed(LanePosition at, float current, float clear, float cruise = 1) const;

private:
    /// @brief Combine road geometry, limits and unobstructed travel.
    /// @details Reduce clearance at route ends before applying tick integration.
    /// @param at Route position.
    /// @param current Forward speed in metres per second.
    /// @param clear Available metres on entry and after endpoint clipping.
    /// @param cruise Preferred fraction of the lane limit.
    /// @return Desired speed before acceleration and braking in metres per second.
    float speedPlan(LanePosition at, float current, float& clear, float cruise) const;

    /// @brief Traverse directed edges in increasing metric distance.
    /// @details Stop at the requested destination or the distance bound.
    /// @param origin Source station.
    /// @param destination Optional target station.
    /// @param minimum Lower bound for collecting reachable stations in metres.
    /// @param maximum Search radius in metres.
    /// @return Ordered route when targeting a station, otherwise all reachable candidates in range.
    std::vector<size_t> search(size_t origin, std::optional<size_t> destination, float minimum, float maximum) const;

    /// @brief Check whether observed motion can follow the rim to a merge.
    /// @details Match position and heading to a directed circulating segment.
    /// Follow only unambiguous circulating links, independently of intended exits.
    /// @param other Observed traffic on the same level.
    /// @param merge First shared station in horizontal metres.
    /// @param reach Forecast travel plus clearance in metres.
    /// @return True if the matched arc reaches the merge in range.
    bool approachesOnRim(const LaneTraffic& other, glm::vec2 merge, float reach) const;

    friend class SharedTraffic;
    std::unordered_map<size_t, size_t> m_rim; ///< Unique circulating successor by station.
    std::unordered_map<size_t, std::vector<size_t>> m_branches; ///< Non-default outgoing edges.
    std::vector<LaneNode> m_nodes; ///< Validated immutable lane data.
    std::vector<float> m_lengths; ///< Segment lengths, zero at terminal nodes.
};

/// @brief One vehicle in a shared-lane admission snapshot.
/// @details Routes and section identifiers belong to the same survey.
struct LaneRequest {
    const LaneNetwork* path = nullptr; ///< Ordered intent borrowed during admission, null for an empty slot.
    LanePosition at { }; ///< Measured station along the intent.
    float clear = 0; ///< Available metres after signals and local hazards.
};

/// @brief Coordinate entry onto opposing single-lane routes.
/// @details Retain a grant across ticks until the holder exits or disappears.
class SharedTraffic {
public:
    /// @brief Limit approach distances in a simultaneous traffic snapshot.
    /// @details Occupants take precedence over approaching vehicles. A red
    /// stop or blocked entrance prevents a new grant. Invalid positions throw.
    /// @param fleet Stable vehicle slots with mutable clear distances in metres.
    void admit(std::span<LaneRequest> fleet);

private:
    std::unordered_map<unsigned, size_t> m_grants; ///< Section to active vehicle slot.
};

/// @brief Evidence behind a driver's current braking decision.
/// @details An unassociated face alone does not identify a controlled path.
enum class SignalDecision {
    None, ///< No stop aspect in memory.
    Uncertain, ///< Unmatched observation.
    OtherPath, ///< Stop line on a different path.
    Stop, ///< Stop on the intended path.
};

/// @brief Interpret observed traffic signals for one driver.
/// @details Retain independent observations in world metres without survey identities.
class SignalMemory {
public:
    /// @brief Age remembered observations.
    /// @details Call once per tick before collecting new sightings.
    void advance();

    /// @brief Record a visible signal face.
    /// @details Replace the indication at this location. Reject invalid directions.
    /// @param position Seen head location in horizontal metres.
    /// @param facing Direction towards the approaching driver.
    /// @param red Whether the aspect requests a stop.
    void head(glm::vec2 position, glm::vec2 facing, bool red);

    /// @brief Remember a visible transverse marking.
    /// @details Reject degenerate observations.
    /// @param a First visible end in horizontal metres.
    /// @param b Second visible end in horizontal metres.
    void paint(glm::vec2 a, glm::vec2 b);

    /// @brief Decide whether a remembered stop indication applies.
    /// @details Associate each face with the nearest aligned marking before considering the intended path.
    /// @param intent Driver's intended path.
    /// @param at Driver's position along that path.
    /// @param decision Optional output for the driver’s assessment.
    /// @return Metres to the nearest inferred stop or infinity if none applies.
    float stop(const LaneNetwork& intent, LanePosition at, SignalDecision* decision = nullptr) const;

private:
    /// @brief One remembered signal face.
    /// @details Age is measured in unseen simulation ticks.
    struct Face {
        glm::vec2 position; ///< Observed horizontal location.
        glm::vec2 facing; ///< Unit direction from the face.
        unsigned age = 0; ///< Ticks since last sighting.
    };
    /// @brief One remembered road marking.
    /// @details Endpoints are independent of any signal observation.
    struct Mark {
        glm::vec2 a; ///< First observed endpoint.
        glm::vec2 b; ///< Second observed endpoint.
        unsigned age = 0; ///< Ticks since last sighting.
    };
    std::vector<Face> m_stops; ///< Recently seen stop indications.
    std::vector<Mark> m_marks; ///< Recently seen transverse paint.
};

/// @brief Describe the ground directly below one tyre.
/// @details Samples share a world height datum. Zero grip gives no tyre force.
struct TyreContact {
    float height = 0; ///< Support elevation in metres.
    float grip = 1; ///< Nonnegative coefficient of friction.
    float resistance = .025f; ///< Nonnegative low-speed rolling resistance coefficient.
};

/// @brief Report one corner of the vehicle after integration.
/// @details Forces refer to the final physics substep in body coordinates.
struct WheelState {
    float load = 0; ///< Nonnegative normal reaction in newtons.
    glm::vec2 force { }; ///< Forward and right tyre force in newtons.
    float steer = 0; ///< Steering angle in radians, positive right.
    float spin = 0; ///< Rolling angle in radians, positive forward.
    float compression = 0; ///< Spring deflection relative to level rest in metres.
};

/// @brief Record cumulative mechanical wear as fractions from zero to one.
/// @details Reset by value to repair all components without altering motion.
struct MechanicalWear {
    float drive = 0; ///< Loss of propulsion.
    float steering = 0; ///< Reduction in available steering lock.
    float brakes = 0; ///< Reduction in service brake force.
};

/// @brief Express driver inputs for one physics tick.
/// @details Positive steering is right. A service brake request overrides drive.
struct CarControls {
    float throttle = 0; ///< Signed drive fraction.
    float turn = 0; ///< Signed steering fraction.
    float brake = 0; ///< Service brake fraction from zero to one.
};

/// @brief Simulate a 1200 kg compact car with four independent contacts.
/// @details Order is front left, front right, rear left, rear right. Keep
/// one instance per car. Reset by value after relocating. The first tick
/// fits the chassis to the road. The caller supplies contact geometry.
class FourWheelCar {
public:
    static constexpr float mass = 1200; ///< Chassis mass in kg.
    static constexpr float yawInertia = 1680; ///< Polar inertia in kg m².
    MechanicalWear damage; ///< Accumulated component wear.
    static constexpr float halfBase = 1.25f; ///< Distance from centre to axle in metres.
    static constexpr float halfTrack = .78f; ///< Lateral tyre offset in metres.
    static constexpr float radius = .314f; ///< Rolling radius in metres.
    std::array<WheelState, 4> wheels { }; ///< Last resolved wheel forces and angles.
    float speed = 0; ///< Forward speed in metres per second.
    float lateral = 0; ///< Rightward speed in metres per second.
    float yawRate = 0; ///< Clockwise angular velocity in radians per second.
    float height = 0; ///< Sprung reference elevation in world metres.
    float pitch = 0; ///< Nose-up inclination in radians.
    float roll = 0; ///< Right-side-up inclination in radians.

    /// @brief Pursue a directed route using the measured rear axle pose.
    /// @details Convert curvature and planned acceleration into bounded inputs.
    /// Does not move the car. Reject invalid pose or speed before use.
    /// @param route Borrowed route with the intended turns already selected.
    /// @param at Current measured station.
    /// @param position Chassis centre in horizontal metres.
    /// @param yaw Heading in degrees, zero facing negative Z.
    /// @param planned Nonnegative desired forward speed at the next tick in m/s.
    /// @param road Current tyre samples for slope and resistance compensation.
    /// @return Normalised steering, drive and brake requests.
    CarControls pursue(const LaneNetwork& route, LanePosition at, glm::vec2 position, float yaw, float planned, const std::array<TyreContact, 4>& road) const;

    /// @brief Advance the chassis and tyres by one fixed tick.
    /// @details Uses four substeps. Throws invalid_argument before mutation
    /// on nonfinite inputs or negative contact coefficients.
    /// @param yaw In/out Orion heading in degrees, zero facing negative Z.
    /// @param throttle Signed drive request from -1 to 1.
    /// @param turn Steering request from -1 to 1, positive right.
    /// @param brake Service brake fraction from zero to one, overriding drive.
    /// @param road Four support samples valid during this call.
    /// @return Horizontal world displacement in metres before collision.
    glm::vec2 advance(float& yaw, float throttle, float turn, float brake, const std::array<TyreContact, 4>& road);

    /// @brief Resolve a planar contact, returning the normal impulse.
    /// @details Apply equal and opposite impulses at a common point. A null
    /// second car represents a fixed obstacle. Throws invalid_argument for
    /// nonfinite geometry, a nonunit normal or self-contact before mutation.
    /// @param yaw This car's heading in degrees.
    /// @param offset Contact minus this centre in world XZ metres.
    /// @param normal Unit world XZ normal pointing towards this car.
    /// @param other Optional second car, borrowed and updated during the call.
    /// @param otherYaw Second heading in degrees.
    /// @param otherOffset Contact minus the second centre in world XZ metres.
    /// @return Normal impulse in N s, zero for separating contacts.
    float impact(float yaw, glm::vec2 offset, glm::vec2 normal, FourWheelCar* other = nullptr, float otherYaw = 0, glm::vec2 otherOffset = { });

    /// @brief Arrest planar motion at a blocking collision.
    /// @details Preserve steering, wheel angles and sprung body response.
    void stop();

private:
    bool fitted = false; ///< Whether the previous ground samples are valid.
    std::array<float, 4> previous { }; ///< Last support elevations in metres.
    float steering = 0; ///< Centre steer in radians.
    float rise = 0; ///< Vertical velocity in metres per second.
    float pitchRate = 0; ///< Pitch velocity in radians per second.
    float rollRate = 0; ///< Roll velocity in radians per second.
};
}
