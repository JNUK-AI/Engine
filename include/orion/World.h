#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <optional>
#include <orion/Namespace.h>
#include <string>
#include <type_traits>
#include <vector>

/// Public model, authoring, simulation and graphics interfaces.
namespace orion {
/// @brief Compare two arithmetic values for exact IEEE-754 equality.
/// @details Uses ordered comparisons on the common type so NaN compares false and signed zeroes compare equal without
/// direct floating-point equality operators.
/// @tparam A Left operand arithmetic type.
/// @tparam B Right operand arithmetic type.
/// @param lhs Left operand value.
/// @param rhs Right operand value.
/// @return True when lhs and rhs represent the same numeric value.
template <typename A, typename B>
    requires(std::is_arithmetic_v<A> && std::is_arithmetic_v<B>)
constexpr bool exactEqual(A lhs, B rhs) noexcept
{
    const std::common_type_t<A, B> a = static_cast<std::common_type_t<A, B>>(lhs);
    const std::common_type_t<A, B> b = static_cast<std::common_type_t<A, B>>(rhs);
    return (a <= b) && (b <= a);
}

/// @brief Identify an entity within a world.
/// @details Zero denotes the hierarchy root or a pixel with no entity.
using Id = std::uint32_t;

/// @brief Describe a local pose relative to a parent.
/// @details Translation uses metres, Euler angles use degrees and scale factors must be positive.
struct Transform {
    /// Translation measured in the parent frame.
    glm::vec3 position { 0 };
    /// Euler angles in degrees, applied X first.
    glm::vec3 rotation { 0 };
    /// Per-axis multiplier. Zero would make normal transformation singular.
    glm::vec3 scale { 1 };

    /// @brief Compose the local transform.
    /// @details Scale precedes rotations about X, Y and Z in that order, followed by translation.
    /// @return Matrix mapping local points into parent space.
    glm::mat4 matrix() const;

    /// @brief Compare local poses.
    /// @details History uses exact component values, without a geometric tolerance.
    /// @param other Pose to compare.
    /// @return True if translation, rotation and scale match.
    bool operator==(const Transform& other) const;
};

/// @brief Describe one triangle corner.
/// @details Positions and unit normals use object space. Tint, lighting and coverage interpolate across the
/// face.
struct Vertex {
    /// Object-space offset from the entity origin.
    glm::vec3 position;
    /// Surface direction before inverse-transpose transformation.
    glm::vec3 normal;
    /// Display RGB multipliers in [0,1]. White preserves the surface colour.
    glm::vec3 tint { 1 };
    /// Blend from shaded (0) to the unlit tinted surface (1).
    float unlit { 0 };
    /// Interpolated coverage in [0,1]. Zero is invisible and unpickable.
    float opacity { 1 };
    /// Repeating texture coordinates, measured in tiles.
    glm::vec2 uv { 0 };
    /// One-based detail layer shared by all three corners, or zero for no map.
    std::uint32_t detail { 0 };
    /// Point-light return towards the source, from zero to full strength.
    float retroreflection { 0 };
    /// Blend the unlit fraction with the shared lamp power on switched lenses.
    float switched { 0 };
};

/// @brief Share an immutable triangle list.
/// @details Each consecutive triple forms a face. Snapshots retain storage by reference.
using Mesh = std::shared_ptr<const std::vector<Vertex>>;

/// @brief Describe a repeating material tile.
/// @details Both images use four bytes per texel in row-major order, starting at UV (0,0).
struct DetailLayer {
    /// Display RGB multipliers (128 is neutral) and roughness multiplier (255 is neutral).
    std::vector<glm::u8vec4> colour;
    /// Tangent slopes (128 is flat), metallic fraction and ambient visibility (255 is open).
    std::vector<glm::u8vec4> response;
};

/// @brief Supply a static world-space lighting box for meshes sharing a library.
/// @details Store six square linear HDR lightmaps in -X,+X,-Y,+Y,-Z,+Z order.
/// Face coordinates increase along ZY, XZ and XY respectively. First containing box wins.
struct Interior {
    glm::vec3 low { 0 }; ///< Minimum corner in metres.
    glm::vec3 high { 0 }; ///< Maximum corner in metres.
    float extinction { 0 }; ///< Inverse metres.
    int resolution { 1 }; ///< Texels per edge, common to the library.
    /// Optional per-texel linear daylight gain for three independent apertures.
    std::vector<glm::vec3> daylight { };
    std::vector<glm::vec3> faces; ///< Row-major outgoing radiance.
    /// Optional +Y face map of transition depths as fractions of room height in [0,1].
    /// Zero or an empty map keeps the hard ceiling boundary.
    std::vector<float> ceilingBlend { };
    /// One-based index of a later interior strictly below this one. Blend across
    /// the gap where their footprints overlap. Zero leaves the gap outdoors.
    unsigned blendBelow { 0 };
};

/// @brief Share material tiles across registered meshes.
/// @details Each image has the same square dimensions. The registry key resolves these
/// immutable data along with the mesh, including after project reload.
struct DetailMaps {
    int size { 0 }; ///< Width and height in texels.
    std::vector<DetailLayer> layers; ///< Layer one uses the first entry.

    std::vector<Interior> interiors { }; ///< Up to eight local probes.

    unsigned environment { 0 }; ///< One-based panorama colour layer or zero for studio lighting.
    std::uint32_t reflectiveLayers { 0 }; ///< Bit zero opts layer one into outdoor reflections.
    unsigned skyLayer { 0 }; ///< One-based unlit sky layer showing the directional sun, or zero to disable.
    float diffuseFill { 1 }; ///< Fraction of exterior diffuse ambient light retained, in [0, 1].
    unsigned waterLayer { 0 }; ///< One-based wave tile with multiscale slopes and haze, zero disables it.
    std::uint32_t wetLayers { 0 }; ///< Bit zero opts the first detail layer into wet shading.
    std::uint32_t puddleLayers { 0 }; ///< Subset of wet layers supporting shallow pools and rain impacts.
    float cloudCover { 0 }; ///< Sky cover from zero (clear) to one (overcast). Requires a sky layer when nonzero.
    std::uint32_t foliageLayers { 0 }; ///< Layer bits selecting masked leaves with flexible tips.
    float shoreDepth { 0 }; ///< Solid contact fade distance for translucent water in metres, zero to disable.

    float hazeDistance { 680 }; ///< Dry overcast attenuation length in metres.
    float skyRange { 0 }; ///< Requested far distance in metres, zero keeps the camera range.

    /// @brief Check the dimensions of all images before registration or upload.
    /// @details Throws std::invalid_argument for empty or incomplete maps. Also protects
    /// frames assembled directly without the registry.
    void validate() const;
};

/// @brief Describe one horizontal runoff cell.
/// @details The uppermost surface receives rainfall. Heights use world metres.
struct RainCell {
    float elevation { 0 }; ///< Height of the receiving surface.
    float cover { -10000 }; ///< Height of an overhead barrier or a sentinel below the world.
    float water { 0 }; ///< Retained depth in millimetres.
    float loss { 0 }; ///< Local infiltration or drain capacity in millimetres per second.
    float canopy { -10000 }; ///< Top of porous cover in metres or a sentinel below the world.
    float storage { 0 }; ///< Intercepted canopy water in millimetres.
};

/// @brief Simulate a local rain catchment.
/// @details Each cell represents a half-metre square in row-major XZ order.
/// Publish an immutable snapshot on the sky for visualisation.
struct RainField {
    static constexpr int side      = 128; ///< Cells per edge.
    static constexpr float spacing = .5f; ///< Cell width in metres.
    glm::vec2 origin { 0 }; ///< Minimum XZ corner in world metres.
    std::array<RainCell, static_cast<unsigned long>(side* side)> cells { }; ///< Equal-area columns.

    /// @brief Advance runoff by a quarter second with closed outer edges.
    /// @details Transfer at most the available water to lower neighbours.
    /// Reject invalid rates before changing the field.
    /// @param rain Nonnegative input in millimetres per second.
    /// @param evaporation Nonnegative drying rate in millimetres per second.
    void advance(float rain, float evaporation);

    /// @brief Query vertical shelter at a world position.
    /// @details Points outside the field and on the upper surface are exposed.
    /// @param point World position in metres.
    /// @return True if the point is below an overhead barrier.
    bool sheltered(glm::vec3 point) const;
    /// @brief Estimate the fraction of direct rain reaching a point.
    /// @details Overhead solid cover blocks all rain. Outside the grid rain is unobstructed.
    /// @param point Listener position in world metres.
    /// @return Direct rainfall fraction in the unit interval.
    float exposure(glm::vec3 point) const;
};

/// @brief Describe an immutable network of fixed downward lights.
/// @details Positions are in world metres. All fixtures share one beam and power control.
struct Downlights {
    std::vector<glm::vec3> positions; ///< World-space emitter centres.
    glm::vec3 energy { 1 }; ///< Linear RGB intensity at one metre.
    float halfAngle { 72 }; ///< Outer half-angle in degrees between 1 and 89.
    float range { 32 }; ///< Maximum influence distance in metres.
};

/// @brief Override the authored sky during simulation.
/// @details All values are unit fractions. Rain phase wraps once per second.
struct Weather {
    float cloudCover { 0 }; ///< Fraction of cloud cover.
    float rain { 0 }; ///< Precipitation intensity.
    float wetness { 0 }; ///< Accumulated surface water.
    float phase { 0 }; ///< Position in the repeating rainfall animation.
    float night { 0 }; ///< Blend from daylight to dark sky and cool ambient illumination.

    float lampPower { 0 }; ///< Switched emitter and fixed downlight power.

    /// @brief Compare weather snapshots.
    /// @details Compare all fractions exactly.
    /// @param other Snapshot to compare.
    /// @return True for identical states.
    bool operator==(const Weather& other) const;
};

/// @brief Drive shallow foam and wakes on a runtime water surface.
/// @details Positions use world XZ metres. A nonpositive radius disables a slot.
struct Whitewater {
    glm::vec2 velocity { 0 }; ///< World XZ current in metres per second.
    float phase { 0 }; ///< Periodic eddy animation angle in radians.
    std::array<glm::vec3, 8> obstacles { }; ///< X, Z and radius in metres.

    /// @brief Compare the current and every obstruction.
    /// @details Exact equality for runtime snapshots.
    /// @param other Snapshot to compare.
    /// @return True if the settings match.
    bool operator==(const Whitewater& other) const;
};

/// @brief Pair geometry with its material.
/// @details The registry key or absolute OBJ path identifies the source for persistence.
struct Surface {
    /// Strong reference held by the document, history and extracted frames.
    Mesh mesh;
    /// Stable registry name, empty for a linked asset.
    std::string key;
    /// Absolute linked file, converted to a relative path on save.
    std::filesystem::path source;
    /// Display-encoded RGB in the unit interval.
    glm::vec3 color { .49f, .68f, .92f };
    /// Fraction of the base colour used for specular reflection.
    float metallic { 0 };
    /// Unit interval from glossy to matte.
    float roughness { .55f };
    /// Optional material tiles supplied by the registered mesh.
    std::shared_ptr<const DetailMaps> details { };

    /// Runtime XZ wave vectors (radians/metre) and phases (radians) for translucent vertices.
    glm::vec3 swell { 0 };
    /// Secondary XZ wave vector (radians/metre) and phase (radians).
    glm::vec3 chop { 0 };
    /// Runtime vertical amplitudes in metres, attenuated by the unlit weight.
    glm::vec2 amplitudes { 0 };
    std::optional<Whitewater> whitewater; ///< Runtime foam and wakes on translucent water.
    /// Runtime offset in repeating texture coordinates for translucent vertices and procedural sky clouds.
    glm::vec2 drift { 0 };
    std::shared_ptr<const RainField> rainField { }; ///< Optional local weather snapshot on the sky.
    std::shared_ptr<const Downlights> downlights { }; ///< Fixed emitters on the active sky.
    std::optional<Weather> weather { }; ///< Runtime override for a registered sky only.
    glm::vec3 wind { 0 }; ///< Local XZ foliage displacement amplitudes in metres and phase in radians.

    /// Runtime world XZ centre and inner/outer foliage radii in metres. Equal radii disable fading.
    glm::vec4 foliageFade { 0 };

    /// @brief Compare surface snapshots.
    /// @details Mesh identity avoids a scan of the shared vertex data.
    /// @param other Surface to compare.
    /// @return True if geometry identity, source and material match.
    bool operator==(const Surface& other) const;
};

/// @brief Emit light in every direction.
/// @details Intensity falls with the inverse square of distance from the transformed entity origin.
struct Light {
    /// Linear RGB weights per channel.
    glm::vec3 color { 1 };
    /// Relative energy before distance attenuation.
    float intensity { 15 };
    /// Outer half-angle in degrees around local negative Z, or 180 for omnidirectional.
    float halfAngle { 180 };

    /// @brief Compare light settings.
    /// @details Entity position is stored separately in the transform.
    /// @param other Light to compare.
    /// @return True for equal colour and intensity.
    bool operator==(const Light& other) const;
};

/// @brief Define a perspective camera.
/// @details The owning entity looks along local negative Z with positive Y up.
struct Lens {
    /// Vertical field of view in degrees, from 5 to 150.
    float verticalFov { 55 };

    /// Runtime world-space orientation offset applied about the eye after resolving the hierarchy.
    glm::mat3 viewRotation { 1 };
    /// Runtime eye displacement in world metres along the vertical axis.
    float eyeLift = 0;

    /// @brief Compare projection settings.
    /// @details The owning entity supplies the pose separately.
    /// @param other Lens to compare.
    /// @return True for equal vertical fields of view.
    bool operator==(const Lens& other) const;
};

/// @brief Store editable behaviour settings by name.
/// @details Field names persist in project files and drive the inspector.
using Parameters = std::map<std::string, float>;

/// @brief Attach a registered behaviour to an entity.
/// @details The project stores the key and numeric values. Simulation owns the live callback.
struct Script {
    /// Behaviour name, stable across project reloads.
    std::string key;
    /// Named overrides copied from the registry at attachment time.
    Parameters parameters;

    /// @brief Compare authored attachments.
    /// @details Runtime callback state has no bearing on document history.
    /// @param other Attachment to compare.
    /// @return True if keys and parameter maps match.
    bool operator==(const Script& other) const;
};

/// @brief Control runtime ambience without replacing the sample loop.
/// @details Unit values preserve the original recording.
struct AmbientMix {
    float gain { 1 }; ///< Linear output multiplier in [0, 1].
    float brightness { 1 }; ///< Blend from low-pass filtered to full spectrum in [0, 1].
    float rate { 1 }; ///< Playback speed relative to the recording, clamped to [0.25, 2].

    /// @brief Compare playback settings.
    /// @details All controls participate in snapshot equality.
    /// @param other Settings to compare.
    /// @return True when both controls match.
    bool operator==(const AmbientMix& other) const;
};

/// @brief Attach a runtime sound to a visible entity.
/// @details Systems supply the listener-dependent mix and immutable mono samples.
struct AmbientLayer {
    std::shared_ptr<const std::vector<float>> loop; ///< Normalized 48 kHz recording.
    AmbientMix mix; ///< Independent playback targets.

    /// @brief Compare playback sources.
    /// @details Samples are compared by shared identity.
    /// @param other Source to compare.
    /// @return True if both the loop and controls match.
    bool operator==(const AmbientLayer& other) const;
};

/// @brief Group the editable components of a scene node.
/// @details World owns its identity and parent link, allowing component edits without structural changes.
struct Entity {
    /// Human-readable label. Names need not be unique.
    std::string name;
    /// Disabling a node suppresses drawing and behaviours throughout its subtree.
    bool enabled { true };
    /// Pose relative to the parent or world origin.
    Transform transform;
    /// Optional visible geometry and its material.
    std::optional<Surface> surface;
    /// Optional source centred at the transformed origin.
    std::optional<Light> light;
    /// Optional runtime viewpoint, resolved in identity order.
    std::optional<Lens> camera;
    /// Ordered attachments, with independent callback state during Play.
    std::vector<Script> scripts;

    /// Optional Play-only sound, muted with the containing subtree.
    std::optional<AmbientLayer> ambience;

    std::shared_ptr<const Surface> outgoing { }; ///< Previous appearance during a Play transition.
    float progress { 1 }; ///< Fraction covered by the replacement.
    float transitionSeconds { 0 }; ///< Total duration, zero when settled.

    /// @brief Replace a runtime surface while keeping identity and pose.
    /// @details Retain only the current appearance as the departing layer.
    /// Invalid durations throw before either layer changes.
    /// @param next Incoming surface or empty to fade out.
    /// @param seconds Finite duration in seconds, zero for immediate installation.
    void replaceSurface(std::optional<Surface> next, float seconds);

    /// @brief Advance a runtime replacement and release its old appearance.
    /// @details Invalid intervals throw without changing the transition.
    /// @param seconds Finite nonnegative elapsed simulation seconds.
    void advanceSurface(float seconds);

    /// @brief Compare editable entity state.
    /// @details Identity and parent links are compared separately by World.
    /// @param other Entity to compare.
    /// @return True when all fields and ordered attachments match.
    bool operator==(const Entity& other) const;
};

/// @brief Play a finite mono recording once.
/// @details Systems timestamp cues with the current fixed tick. The desktop
/// shares the immutable samples while the tail plays across later frames.
struct SoundCue {
    double time; ///< Simulation seconds at the start of the tick.
    std::shared_ptr<const std::vector<float>> samples; ///< Normalized 48 kHz mono recording.
    float gain { 1 }; ///< Linear amplitude multiplier in [0, 1].

    /// @brief Compare cue snapshots.
    /// @details Uses shared sample identity.
    /// @param other Cue to compare.
    /// @return True for identical time, recording and gain.
    bool operator==(const SoundCue& other) const;
};

/// @brief Own an ordered forest of scene entities.
/// @details Parent links must remain acyclic. Reacquire references after deletion or snapshot replacement.
class World {
public:
    /// @brief Create an entity at the root.
    /// @details Throws std::invalid_argument for zero, the maximum ID or an ID already in use.
    /// @param name Display name, which can repeat.
    /// @param restored Unused identity to restore, or empty for automatic allocation.
    /// @return The new entity ID.
    Id create(std::string name, std::optional<Id> restored = { });

    /// @brief Copy a complete subtree.
    /// @details The new root keeps its original parent and gets a name suffix. A missing root throws
    /// std::out_of_range.
    /// @param root Entity to clone with its descendants.
    /// @return ID of the copied root.
    Id duplicate(Id root);

    /// @brief Remove a subtree.
    /// @details Other IDs remain valid. A missing root throws std::out_of_range before removal.
    /// @param root Entity to erase with its descendants.
    void erase(Id root);

    /// @brief Move an entity under a different parent.
    /// @details Local transforms are preserved. Missing nodes and cycles leave the graph unchanged.
    /// @param child Entity to move.
    /// @param target New parent ID or zero for a root.
    /// @return True if the link was accepted.
    bool reparent(Id child, Id target);

    /// @brief Resolve an entity transform.
    /// @details Ancestor transforms multiply from the left. Zero denotes the identity transform.
    /// @param id Entity or hierarchy root.
    /// @return Local-to-world matrix.
    glm::mat4 matrix(Id id) const;

    /// @brief Resolve inherited visibility.
    /// @details A disabled ancestor hides its entire branch. Zero is always visible.
    /// @param id Entity or hierarchy root.
    /// @return True when every node on the path is enabled.
    bool visible(Id id) const;

    /// @brief Find the immediate parent.
    /// @details A stale entity ID throws std::out_of_range.
    /// @param id Child to query.
    /// @return Parent ID or zero for a root entity.
    Id parent(Id id) const;

    /// @brief Check an entity reference.
    /// @details Zero is reserved and never appears in the entity table.
    /// @param id Candidate identity.
    /// @return True if the entity exists.
    bool contains(Id id) const;

    /// @brief Edit an entity by ID.
    /// @details A stale ID throws std::out_of_range. Reacquire after replacing the world.
    /// @param id Entity to edit.
    /// @return Borrowed mutable component bundle.
    Entity& at(Id id);

    /// @brief Inspect an entity by ID.
    /// @details A stale ID throws std::out_of_range. The world owns the result.
    /// @param id Entity to inspect.
    /// @return Borrowed read-only component bundle.
    const Entity& at(Id id) const;

    /// @brief Enumerate entities in ID order.
    /// @details Traversal includes disabled nodes. Use visible() to filter their branches.
    /// @return Read-only reference to the world’s entity table.
    const std::map<Id, Entity>& entities() const;

    /// Runtime opening fractions supplied by systems. Not persisted with authored entities.
    glm::vec3 apertures { 0 };

    /// Optional runtime loop of normalised mono samples at 48 kHz, shared with the desktop.
    std::shared_ptr<const std::vector<float>> ambience;

    std::vector<SoundCue> sounds; ///< One-shot cues collected during the latest advance or single step.
    AmbientMix ambientMix; ///< Runtime playback targets, excluded from project files.

    /// @brief Compare complete world snapshots.
    /// @details History includes the identity allocator so future creation remains deterministic.
    /// @param other Snapshot to compare.
    /// @return True if components, parent links and the next ID agree.
    bool operator==(const World& other) const;

private:
    /// @brief Collect a subtree in breadth-first order.
    /// @details Parents precede their children during duplication. An unknown root throws std::out_of_range.
    /// @param root Starting entity.
    /// @return The root followed by every descendant.
    std::vector<Id> branch(Id root) const;
    std::map<Id, Entity> m_entities; ///< Components indexed by live ID.
    std::map<Id, Id> m_parents; ///< One direct parent per live ID, zero at the root.
    Id m_next { 1 }; ///< Next identity available for creation.
};
}
