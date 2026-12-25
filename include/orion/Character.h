#pragma once
#include <array>
#include <orion/Simulation.h>

namespace orion {
struct StairFlight;

/// @brief Convert look and movement into horizontal walking motion.
/// @details The caller resolves the proposed step against project terrain.
struct WalkingMotion {
    float speed; ///< Normal speed in metres per second.
    float fastSpeed; ///< Accelerated speed in metres per second.
    float pitchLimit = 85; ///< Maximum absolute pitch in degrees.

    /// @brief Apply look and propose one fixed step.
    /// @details Pitch affects sight only. Translation remains in the XZ plane.
    /// @param pose Root pose whose yaw and pitch are updated in degrees.
    /// @param tick Input for the current simulation step.
    /// @return World displacement in metres before collision handling.
    glm::vec3 displacement(Transform& pose, const Step& tick) const;
};

/// @brief Switch a root camera between eye and follow poses.
/// @details Keep one instance per walker per session. Projects supply unobstructed reach.
class FollowCamera {
public:
    float minimumReach = .55f; ///< Minimum clearance in metres for third person.
    float targetDrop   = .53f; ///< Aim distance below eye level in metres.
    float downwardBias = 15; ///< Downward pitch adjustment in degrees.
    float turnHalfLife = 0; ///< Seconds for filtered yaw speed to halve. Zero disables smoothing.
    float maximumPitch = 14; ///< Maximum upward pitch in degrees.

    /// @brief Restore the physical eye pose before resolving movement.
    /// @details A rising input edge toggles perspective once.
    /// @param eye Root camera updated in place.
    /// @param pressed Current toggle button state.
    void begin(Transform& eye, bool pressed);

    /// @brief Read the requested perspective.
    /// @details Temporary obstructions leave the requested mode unchanged.
    /// @return True when third person is selected.
    bool following() const;

    /// @brief Rate-limit horizontal look while following a walker.
    /// @details Call once per fixed tick after begin, before resolving walking.
    /// Smooth only the capped sample. Reversals cancel residual motion immediately.
    /// @param degrees Requested horizontal look displacement in degrees.
    /// @param rate Maximum degrees per second. Nonpositive values disable limiting.
    /// @return Horizontal look for this tick, unfiltered in first person.
    float turn(float degrees, float rate);

    /// @brief Compute the horizontal direction behind the walker.
    /// @details Ignores pitch and roll.
    /// @param eye Resolved root pose.
    /// @return Unit direction in world space.
    static glm::vec3 backward(const Transform& eye);

    /// @brief Limit the follow boom above a flight rising behind the walker.
    /// @details Accounts for the pitch, both landings and discrete tread tops.
    /// @param eye Physical walker pose after movement.
    /// @param stairs Candidate flight in world coordinates.
    /// @param height Eye height above the walking surface in metres.
    /// @param reach Available boom length in metres before testing this flight.
    /// @param minimumPitch Lower pitch bound used by place in degrees.
    /// @return Unobstructed boom length in metres, unchanged for unrelated flights.
    float stairReach(
        const Transform& eye, const StairFlight& stairs, float height, float reach, float minimumPitch = -48) const;

    /// @brief Offset the view after resolving movement.
    /// @details Call once after begin. Insufficient clearance preserves first person.
    /// @param eye Physical camera replaced by the display pose until next begin.
    /// @param reach Available boom length in metres.
    /// @param minimumPitch Lower pitch bound in degrees.
    /// @param headroom Maximum height above eye level in metres.
    /// @return Whether to show the figure.
    bool place(Transform& eye, float reach, float minimumPitch = -48, float headroom = 2);

private:
    float m_turn = 0; ///< Filtered horizontal rotation in degrees per fixed tick.
    Transform m_eye; ///< Physical pose saved before display offset.
    bool m_offset    = false; ///< Restore the physical pose next tick.
    bool m_following = false; ///< Requested perspective.
    bool m_held      = false; ///< Previous toggle sample.
};

/// @brief Assemble a jointed figure from project surfaces.
/// @details Body origin is at the soles. Paired limbs pivot at shoulders and hips.
/// Each instance belongs to one runtime world.
struct Biped {
    Id body = 0; ///< Root entity or zero before creation.
    std::array<Id, 2> arms { }; ///< Left and right shoulder joints.
    std::array<Id, 2> legs { }; ///< Left and right hip joints.
    std::array<Id, 2> elbows { }; ///< Forearms parented to shoulders.
    std::array<Id, 2> knees { }; ///< Shins parented to thighs.
    std::array<Id, 2> feet { }; ///< Shoes parented to shins at the ankles.
    float upperArm    = .315f; ///< Shoulder to elbow in metres.
    float thigh       = .42f; ///< Hip to knee in metres.
    float ankleHeight = .09f; ///< Sole to ankle in metres. Shin length is hip height minus thigh and ankle.
    float stepLength  = .54f; ///< Forward walking travel per footfall in metres.
    float sideStep    = .30f; ///< Lateral travel per footfall in metres.
    float clearance   = .105f; ///< Peak sole lift in metres.
    glm::vec3 shoulder { .2f, 1.4f, 0 }; ///< Right shoulder offset in metres.
    glm::vec3 hip { .1f, .9f, 0 }; ///< Right hip offset in metres.
    float armSpread  = 0; ///< Rest angle from vertical in degrees.
    float swingAngle = 22; ///< Peak limb rotation in degrees.
    float cadence    = 4.5f; ///< Radians per metre travelled.
    std::optional<glm::vec3> footfall; ///< World sole contact in metres on the landing tick only.
    float phase = 0; ///< Current gait phase in radians.

    /// @brief Create the hierarchy once in a runtime world.
    /// @details Retains IDs and copies surfaces. Repeated creation throws.
    /// @param world Destination for the five entities.
    /// @param parts Body, arm and leg surfaces in order.
    void create(World& world, const std::array<Surface, 3>& parts);

    /// @brief Add elbow, knee and ankle joints to an existing figure.
    /// @details Supply upper limbs to create first. Throws logic_error for an absent or
    /// already articulated figure and invalid_argument for impossible segment lengths.
    /// @param world Runtime world owning the figure.
    /// @param parts Forearm, shin and shoe surfaces with origins at their respective joints.
    void articulate(World& world, const std::array<Surface, 3>& parts);

    /// @brief Align the root to a walker and advance opposing limbs.
    /// @details Jointed figures step in place when the heading changes. Requires a live hierarchy.
    /// @param world Runtime world owning the figure.
    /// @param eye Resolved physical pose before camera offset.
    /// @param height Eye height above the soles in metres.
    /// @param distance Horizontal travel in metres this tick, assumed forward for jointed figures.
    void pose(World& world, const Transform& eye, float height, float distance);

    /// @brief Step along resolved motion and solve joint angles for planted shoes.
    /// @details Call once per fixed tick. The floor follows eye elevation, including vertical lifts.
    /// Above 2.5 m/s on level ground, jointed figures run with a flight phase.
    /// Above 2 m/s along stairs, take two treads when leg reach permits.
    /// A figure without lower limbs uses the original rigid gait.
    /// @param world Runtime world owning the figure.
    /// @param eye Physical eye pose after collision handling.
    /// @param height Height above the supporting plane in metres.
    /// @param displacement Actual world displacement in metres since the preceding tick.
    /// @param stairs Optional flight under or within stepping distance of the walker, borrowed for this tick.
    void pose(
        World& world, const Transform& eye, float height, glm::vec3 displacement, const StairFlight* stairs = nullptr);

    /// @brief Forget planted positions after teleportation or a hidden interval.
    /// @details The next pose starts from a neutral stance at the new location.
    void resetStride();

private:
    /// @brief Per-tick walking geometry.
    /// @details Stored on the stack for the duration of a pose update.
    struct Gait;

    /// @brief Contact.
    /// @details Fit a requested foot position to the supporting tread.
    /// @param gait Walking geometry and swing state for this tick.
    /// @param point Input point.
    /// @return Contact relative to the current floor.
    glm::vec3 contact(const Gait& gait, glm::vec3 point) const;

    /// @brief Align floor.
    /// @details Keep planted anchors fixed when changing stair elevation.
    /// @param gait Walking geometry and swing state for this tick.
    void alignFloor(Gait& gait);

    /// @brief Initialise shoes.
    /// @details Place both shoes before the first displacement.
    /// @param gait Walking geometry and swing state for this tick.
    void initialiseShoes(const Gait& gait);

    /// @brief Begin motion.
    /// @details Release a shoe when pivoting and reset progress for a reversal.
    /// @param gait Walking geometry and swing state for this tick.
    /// @return Whether to advance the swing.
    bool beginMotion(const Gait& gait);

    /// @brief Plan approach.
    /// @details Select a tread length only for travel along the flight.
    /// @param gait Walking geometry and swing state for this tick.
    void planApproach(Gait& gait) const;

    /// @brief Plan stride.
    /// @details Limit level steps by heading change and switch running cadence.
    /// @param gait Walking geometry and swing state for this tick.
    void planStride(Gait& gait);

    /// @brief Choose tread.
    /// @details Count from the planted shoe and allow two-tread steps at speed.
    /// @param gait Walking geometry and swing state for this tick.
    /// @param fast Whether the stride can span two treads.
    /// @param along Input along.
    /// @param travel Input travel.
    void chooseTread(const Gait& gait, bool fast, float along, float& travel);

    /// @brief Snap travel.
    /// @details Align touchdown to a riser or to the landing.
    /// @param gait Walking geometry and swing state for this tick.
    /// @param previousDouble Input previous double.
    /// @param travel Input travel.
    void snapTravel(const Gait& gait, bool previousDouble, float& travel);

    /// @brief Launch shoe.
    /// @details Set the launch pose and quantise travel to fixed updates.
    /// @param gait Walking geometry and swing state for this tick.
    void launchShoe(const Gait& gait);

    /// @brief Limit reach.
    /// @details Keep the planted foot inside the supporting leg reach.
    /// @param gait Walking geometry and swing state for this tick.
    /// @param levelStep Input level step.
    void limitReach(const Gait& gait, bool levelStep);

    /// @brief Swing arms.
    /// @details Match elbow bend and arm spread to foot separation.
    /// @param i Current index.
    /// @param targets Input targets.
    /// @param world World borrowed for the duration of the call.
    void swingArms(int i, const std::array<glm::vec3, 2>& targets, World& world);

    /// @brief Fit pelvis.
    /// @details Lower the pelvis to respect both leg lengths.
    /// @param basis Local coordinate basis.
    /// @param neutral Input neutral.
    /// @param targets Input targets.
    /// @param stairs Input stairs.
    /// @param distance Input distance.
    /// @return Pelvis height above the ankle plane.
    float fitPelvis(const glm::mat3& basis, const std::array<glm::vec3, 2>& neutral, std::array<glm::vec3, 2>& targets,
        const StairFlight* stairs, float distance);

    /// @brief Neutral shoe positions.
    /// @details Project both hip pivots onto the walking plane.
    /// @param world World borrowed for the duration of the call.
    /// @param basis Local coordinate basis.
    /// @param root Input root.
    /// @return Projected hip positions.
    std::array<glm::vec3, 2> neutralFeet(World& world, const glm::mat3& basis, const Transform& root);
    /// @brief Advance swing.
    /// @details Set lift on release and advance the swing fraction.
    /// @param gait Walking geometry and swing state for this tick.
    /// @param levelStep Input level step.
    void advanceSwing(const Gait& gait, bool levelStep);

    /// @brief Landing point.
    /// @details Project touchdown from the remaining stride and tread spacing.
    /// @param gait Walking geometry and swing state for this tick.
    /// @return Projected shoe position in metres.
    glm::vec3 landingPoint(const Gait& gait);

    /// @brief Recover support.
    /// @details Limit heel lag while running and settle the heel after slowing.
    /// @param gait Walking geometry and swing state for this tick.
    void recoverSupport(const Gait& gait);

    /// @brief Constrain swing.
    /// @details Maintain clearance and limit horizontal swing speed.
    /// @param gait Walking geometry and swing state for this tick.
    /// @param rise Input rise.
    /// @param landing Target foot position in metres.
    /// @param foot Position of the swinging shoe.
    /// @param before Input before.
    void constrainSwing(const Gait& gait, float rise, glm::vec3 landing, glm::vec3& foot, glm::vec3 before);

    /// @brief Finish swing.
    /// @details Publish foot contact and switch support at touchdown.
    /// @param gait Walking geometry and swing state for this tick.
    /// @param foot Position of the swinging shoe.
    /// @param landing Target foot position in metres.
    void finishSwing(const Gait& gait, glm::vec3& foot, glm::vec3 landing);
    /// @brief Advance swing and support contacts.
    /// @details Update one shoe at a time while pivoting or stopping.
    /// @param gait Body pose and supporting flight.
    void stepFeet(Gait gait);

    glm::vec3 m_shoeBounds { }; ///< Half-width, toe reach and heel reach from the ankle in metres.
    float m_drop   = 0; ///< Previous pelvis lowering below the walking plane in metres.
    float m_run    = 0; ///< Running arm pose weight, eased across speed changes.
    bool m_running = false; ///< Whether the current step includes flight.
    float m_floor  = 0; ///< Previous support plane elevation in metres.

    std::array<float, 2> m_heading { }; ///< World shoe headings in degrees.
    float m_previousYaw = 0; ///< Body heading at the previous tick in degrees.
    float m_turnStride  = 0; ///< Maximum stride planned at toe-off for the current turn in metres.
    float m_launchYaw   = 0; ///< Swing heading at toe-off in degrees.
    std::array<glm::vec3, 2> m_anchors { }; ///< World XZ and height above the floor in metres.
    float m_lift = 0; ///< Swing clearance chosen at toe-off in metres.
    glm::vec3 m_launch { }; ///< Swing foot position at toe-off.
    glm::vec3 m_direction { }; ///< Last horizontal walking direction.
    float m_progress   = 0; ///< Fraction of the current step.
    float m_stairLead  = 0; ///< Horizontal lead in metres for a two-tread touchdown, zero for walking.
    float m_stride     = 0; ///< Planned body travel before the next footfall in metres.
    int m_swing        = 0; ///< Index of the moving foot.
    bool m_initialized = false; ///< Whether contact positions have been established.
    bool m_stopping    = false; ///< Settling the stance or pivoting one foot at a time.
};
}
