#pragma once

/// GLSL sources are built into the library so hosts can start in any directory.
namespace Engine::Shader {
/// Fullscreen triangle with world-space near and far endpoints for grid intersection.
extern const char backgroundVertex[];

/// Analytic antialiased XZ grid. The background never writes a selectable ID.
extern const char backgroundFragment[];

/// Resolve the display colour and the closest visible entity at the same pixel.
extern const char resolveFragment[];

/// Normals use the inverse transpose to handle nonuniform parent scale.
extern const char meshVertex[];

/// Depth-only projection of solid geometry into a cascade or point-light face.
extern const char shadowVertex[];

/// Fixed-function depth testing records the nearest blocker without writing colour.
extern const char shadowFragment[];

/// Store view-space normals and positive linear depth for the ambient pass.
extern const char surfaceFragment[];

/// Half-resolution screen-space ambient occlusion with a fixed radius in metres.
extern const char occlusionFragment[];

/// Shadowed sunlight, ambient sky fill and up to eight point lights in linear space.
extern const char meshFragment[];
}
