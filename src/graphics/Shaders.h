#pragma once

/// GLSL sources are built into the library so hosts can start in any directory.
namespace Engine::Shader {
/// Fullscreen triangle with world-space near and far endpoints for grid intersection.
constexpr const char* backgroundVertex = R"glsl(#version 330 core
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

/// Analytic antialiased XZ grid. The background never writes a selectable ID.
constexpr const char* backgroundFragment = R"glsl(#version 330 core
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

/// Normals use the inverse transpose to handle nonuniform parent scale.
constexpr const char* meshVertex = R"glsl(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 tint;
layout(location=3) in float unlit;
layout(location=4) in float opacity;
out vec4 paint;
out float coverage;
uniform mat4 model;
uniform mat4 vp;
out vec3 world;
out vec3 direction;
/// @brief Project a mesh corner and prepare its lighting inputs.
/// @details Transform the normal with the inverse transpose and pass through paint and coverage.
void main()
{
    vec4 p = model * vec4(position, 1);
    paint = vec4(tint, unlit);
    coverage = opacity;
    world = p.xyz;
    direction = transpose(inverse(mat3(model))) * normal;
    gl_Position = vp * p;
}
)glsl";

/// Studio key, sky fill and up to eight point lights in linear space.
constexpr const char* meshFragment = R"glsl(#version 330 core
in vec4 paint;
in float coverage;
in vec3 world;
in vec3 direction;
layout(location=0) out vec4 color;
layout(location=1) out uint identity;
uniform vec3 eye;
uniform vec3 albedo;
uniform float roughness;
uniform float metallic;
uniform uint id;
uniform uint selected;
uniform int lightCount;
uniform vec3 positions[8];
uniform vec3 energies[8];
/// @brief Evaluate a single light direction.
/// @details Combine diffuse and specular terms before applying incident energy and attenuation.
/// @param n World-space normal facing the viewer.
/// @param v Direction to the eye.
/// @param l Direction to the light.
/// @param base Linear surface colour.
/// @return Reflected linear RGB for unit incoming light.
vec3 shade(vec3 n, vec3 v, vec3 l, vec3 base)
{
    vec3 h = normalize(l + v);
    float spec = pow(max(dot(h, n), 0.0), mix(160.0, 4.0, roughness));
    vec3 reflection = mix(vec3(.06), base, metallic) * spec * (2.0 - roughness);
    return (base * (1.0 - metallic * .8) + reflection) * max(dot(n,l), 0.0);
}
/// @brief Shade a visible fragment and write its picking identity.
/// @details Discard empty coverage and mix the lit, reflective and unlit contributions before blending.
void main()
{
    if (coverage <= 0.0) discard;
    vec3 n = normalize(direction);
    vec3 v = normalize(eye - world);
    if (dot(n,v) < 0.0) n = -n;
    vec3 pigment = albedo * paint.rgb;
    vec3 base = pow(pigment, vec3(2.2));
    vec3 lit = base * (.32 + .13 * n.y);
    lit += shade(n, v, normalize(vec3(.5, .9, .4)), base) * 1.35;
    for (int i = 0; i < lightCount; ++i) {
        vec3 r = positions[i] - world;
        float d = max(dot(r,r), .001);
        lit += energies[i] * shade(n,v,r * inversesqrt(d),base) / d;
    }
    vec3 mapped = pow(lit / (lit + vec3(.75)), vec3(1.0 / 2.2));
    if (coverage < 1.0) {
        // Analytic studio reflection. Grazing angles favour reflected light
        // while the authored opacity still controls background visibility.
        vec3 ray = reflect(-v, n);
        vec3 sky = mix(vec3(.12,.19,.25), vec3(.8,.91,1), smoothstep(-.18,.13,ray.y));
        float grazing = pow(1.0 - clamp(dot(n,v), 0.0, 1.0), 5.0);
        mapped = mix(mapped, sky, (1.0 - coverage) * mix(.42, 1.0, grazing));
    }
    mapped = mix(mapped, pigment, paint.a);
    if (id == selected)
        mapped = mix(mapped, vec3(.26,.96,.79), .10 + .55 * pow(1.0 - max(dot(n,v), 0.0), 3.0));
    color = vec4(mapped, coverage);
    identity = id;
}
)glsl";
}
