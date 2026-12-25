#include "Shaders.h"

namespace orion::graphics {
const char backgroundVertex[] = R"glsl(#version 330 core
uniform mat4 inverseVP;
out vec4 nearPoint;
out vec4 farPoint;
/// @brief Generate the fullscreen background triangle.
/// @details Unproject its corners to provide both ends of the ray for each pixel.
void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    gl_Position = vec4(p, 0.0, 1.0);
    nearPoint = inverseVP * vec4(p, -1.0, 1.0);
    farPoint = inverseVP * vec4(p, 1.0, 1.0);
}
)glsl";

const char backgroundFragment[] = R"glsl(#version 330 core
in vec4 nearPoint;
in vec4 farPoint;
uniform bool showGrid;
layout(location=0) out vec4 color;
layout(location=1) out uint identity;
/// @brief Estimate antialiased grid coverage.
/// @details Screen derivatives soften line edges and fade cells smaller than a pixel.
/// @param p Ground coordinates in grid cells.
/// @return Line coverage from zero to one.
float grid(vec2 p)
{
    vec2 d = max(fwidth(p), vec2(.0001));
    vec2 lines = abs(fract(p - .5) - .5) / d;
    return (1.0 - min(min(lines.x, lines.y), 1.0)) * (1.0 - smoothstep(.2, .8, max(d.x,d.y)));
}
/// @brief Paint the background and optional ground grid.
/// @details Intersect the view ray with the XZ plane and leave the picking ID at zero.
void main()
{
    vec3 a = nearPoint.xyz / nearPoint.w;
    vec3 ray = normalize(farPoint.xyz / farPoint.w - a);
    vec3 base = mix(vec3(.105,.121,.147), vec3(.235,.263,.303), smoothstep(-.95,.45,ray.y));
    identity = 0u;
    if (showGrid) {
        float t = -a.y / (abs(ray.y) < .00001 ? .00001 : ray.y);
        vec2 p = (a + t * ray).xz;
        vec3 line = vec3(.112) * grid(p) + vec3(.09) * grid(p * .1);
        vec2 axis = 1.0 - smoothstep(vec2(.25), vec2(1.4), abs(p) / max(fwidth(p), vec2(.0001)));
        line = mix(line, vec3(.12,.29,.5), axis.x);
        line = mix(line, vec3(.51,.145,.12), axis.y);
        if (t > 0.0)
            base += line * exp(-.023*t);
    }
    color = vec4(base, 1);
}
)glsl";

const char resolveFragment[] = R"glsl(#version 330 core
uniform sampler2DMS colours;
uniform usampler2DMS identities;
uniform sampler2DMS depths;
uniform int samples;
uniform int indices[8];
layout(location=0) out vec4 color;
layout(location=1) out uint identity;
/// @brief Average the selected colour samples and preserve one exact entity ID.
/// @details Empty samples contain the background and clear depth. A thin foreground
/// edge remains selectable even when most of the pixel shows a more distant object.
void main()
{
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 sum = vec4(0);
    float nearest = 0.0;
    identity = 0u;
    for (int i = 0; i < samples; ++i) {
        int index = indices[i];
        sum += texelFetch(colours, p, index);
        float depth = texelFetch(depths, p, index).r;
        if (depth > nearest) {
            nearest = depth;
            identity = texelFetch(identities, p, index).r;
        }
    }
    color = sum / float(samples);
}
)glsl";

const char meshVertex[] = R"glsl(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 tint;
layout(location=3) in float unlit;
layout(location=4) in float opacity;
layout(location=5) in vec2 uv;
layout(location=6) in uint detail;
layout(location=7) in float retroreflection;
layout(location=8) in float switched;
uniform float lampPower;
centroid out float returnStrength;
uniform vec3 swell, chop;
uniform vec2 amplitudes, drift;
uniform uint waterLayer;
uniform vec3 eye;
centroid out vec2 coordinates;
flat out uint layerIndex;
flat out int leaf;
uniform uint foliageLayers;
uniform vec3 wind;
// A covered edge can miss the pixel centre. Interpolate inside the primitive
// to avoid extrapolating vertex colours or discarding a visible opacity ramp.
centroid out vec4 paint;
centroid out float coverage;
uniform mat4 model;
uniform mat4 vp;
centroid out vec3 world;
centroid out vec3 direction;
/// @brief Project a mesh corner and prepare its lighting inputs.
/// @details Transform the normal with the inverse transpose and pass through paint and coverage.
void main()
{
    vec3 local = position;
    vec3 facing = normal;
    coordinates = uv;
    leaf = detail > 0u && detail <= 32u && (foliageLayers & (1u << (detail-1u))) != 0u ? 1 : 0;
    if (leaf != 0) {
        float phase = wind.z + dot(position,vec3(.17,.31,.09));
        float gust = .78*sin(phase) + .22*sin(3.0*phase + position.y);
        local.xz += wind.xy * gust * clamp(uv.y,0.0,1.0);
    }
    if (opacity < 1.0) {
        coordinates += drift;
        vec3 plane = vec3(position.xz, 1.0);
        vec2 phase = vec2(dot(swell, plane), dot(chop, plane));
        vec2 height = amplitudes * (1.0 - unlit);
        local.y += dot(height, sin(phase));
        vec2 slope = height * cos(phase);
        if (detail != 0u && detail == waterLayer) {
            // Unresolved back slopes would flip the two-sided lighting at
            // grazing angles. Keep displacement but filter their normals.
            vec3 localEye = (inverse(model) * vec4(eye,1)).xyz;
            float incidence = abs(dot(normalize(localEye-local), normal));
            slope *= smoothstep(.025,.16,incidence);
        }
        facing.xz -= facing.y * (slope.x * swell.xy + slope.y * chop.xy);
    }
    vec4 p = model * vec4(local, 1);
    paint = vec4(mix(tint,vec3(.55),switched * (1.0-lampPower)), mix(unlit,lampPower,switched));
    returnStrength = retroreflection;
    coverage = opacity;
    layerIndex = detail;
    world = p.xyz;
    direction = transpose(inverse(mat3(model))) * facing;
    gl_Position = vp * p;
}
)glsl";

const char coverageTest[] = R"glsl(
uniform vec2 coverageBand;
uniform vec4 foliageFade;
/// @brief Keep exactly one layer per pixel during an opaque replacement.
/// @details Interleaved gradient noise is stable across frames and draw orders.
void applyCoverage()
{
    float end = coverageBand.y;
    if (leaf != 0 && foliageFade.w > foliageFade.z) {
        float range = distance(world.xz, foliageFade.xy);
        end = min(end, 1.0 - smoothstep(foliageFade.z, foliageFade.w, range));
    }
    if (coverageBand.x > 0.0 || end < 1.0) {
        float t = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(.06711056,.00583715))));
        if (t < coverageBand.x || t >= end) discard;
    }
}
)glsl";

const char shadowFragment[] = R"glsl(#version 330 core
centroid in vec3 world;
centroid in vec2 coordinates;
flat in uint layerIndex;
flat in int leaf;
uniform sampler2DArray detailMaps;
/// @brief Keep depth only where the leaf blocks light.
/// @details The depth-only framebuffer has no colour attachments.
void main()
{
    if (leaf != 0 && texture(detailMaps,vec3(coordinates,2.0*(float(layerIndex)-1.0))).a < .5) discard;
    applyCoverage();
}
)glsl";

const char surfaceFragment[] = R"glsl(#version 330 core
centroid in vec3 direction;
centroid in vec3 world;
uniform mat4 view;
uniform vec3 eye;
layout(location=0) out vec4 surface;
centroid in vec4 paint;
centroid in vec2 coordinates;
flat in uint layerIndex;
flat in int leaf;
uniform sampler2DArray detailMaps;
uniform vec3 tintScale;
layout(location=1) out vec4 reflectedTint;
/// @brief Describe the nearest solid surface seen by the camera.
/// @details Orient both sides of thin plates toward the eye as in the material pass.
void main()
{
#ifdef CAMERA_NEAR
    gl_FragDepth = CAMERA_NEAR * gl_FragCoord.w;
#endif
    if (leaf != 0 && texture(detailMaps,vec3(coordinates,2.0*(float(layerIndex)-1.0))).a < .5) discard;
    applyCoverage();
    vec3 n = normalize(direction);
    if (dot(n, eye - world) < 0.0) n = -n;
    reflectedTint = vec4(tintScale * paint.rgb, paint.a);
    surface = vec4(mat3(view) * n, 1.0 / gl_FragCoord.w);
}
)glsl";

const char occlusionFragment[] = R"glsl(#version 330 core
uniform sampler2D surfaces;
uniform vec2 projectionScale;
layout(location=0) out vec2 ambient;
/// @brief Reconstruct a position relative to the camera.
/// @details Unproject the centre of a full-resolution texel using the perspective diagonal.
/// @param pixel Integer texel coordinates.
/// @param size Full-resolution target size in pixels.
/// @param depth Positive view depth in metres.
/// @return View-space position in metres.
vec3 positionAt(ivec2 pixel, ivec2 size, float depth)
{
    vec2 ndc = (vec2(pixel) + .5) * (2.0 / vec2(size)) - 1.0;
    return vec3(ndc / projectionScale, -1.0) * depth;
}
/// @brief Estimate visibility of the hemisphere above the surface.
/// @details Rotate a spiral per pixel, rejecting empty, coplanar and distant neighbours.
/// Store linear depth alongside visibility for edge-aware reconstruction.
void main()
{
    ivec2 size = textureSize(surfaces, 0);
    ivec2 pixel = min(ivec2(gl_FragCoord.xy) * 2 + 1, size - 1);
    vec4 centre = texelFetch(surfaces, pixel, 0);
    ambient = vec2(1.0, centre.w);
    if (centre.w <= 0.0) return;
    const float radius = 1.2;
    float pixels = min(128.0, .5 * float(size.y) * projectionScale.y * radius / centre.w);
    if (pixels < 1.0) return;
    vec3 p = positionAt(pixel, size, centre.w);
    float angle = 6.2831853 * fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(.06711056,.00583715))));
    vec2 dir = vec2(cos(angle), sin(angle));
    const mat2 rotate = mat2(-.737369, .67549, -.67549, -.737369);
    const int taps = 20;
    float sum = 0.0;
    for (int i = 0; i < taps; ++i) {
        float r = (float(i) + .5) / float(taps);
        ivec2 q = pixel + ivec2(round(dir * (pixels * r)));
        dir = rotate * dir;
        if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, size))) continue;
        float z = texelFetch(surfaces, q, 0).w;
        if (z <= 0.0) continue;
        vec3 d = positionAt(q, size, z) - p;
        float d2 = dot(d,d);
        float elevation = max(0.0, dot(centre.xyz,d) - max(.008, .001 * centre.w));
        sum += elevation * inversesqrt(d2 + .0001) * max(0.0, 1.0 - d2 / (radius * radius));
    }
    ambient.x -= min(.85, sum * (3.3 / float(taps))) * smoothstep(1.0, 5.0, pixels);
}
)glsl";
}
