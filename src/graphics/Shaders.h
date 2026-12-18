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

/// Resolve the display colour and the closest visible entity at the same pixel.
constexpr const char* resolveFragment = R"glsl(#version 330 core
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
    float nearest = 1.0;
    identity = 0u;
    for (int i = 0; i < samples; ++i) {
        int index = indices[i];
        sum += texelFetch(colours, p, index);
        float depth = texelFetch(depths, p, index).r;
        if (depth < nearest) {
            nearest = depth;
            identity = texelFetch(identities, p, index).r;
        }
    }
    color = sum / float(samples);
}
)glsl";

/// Normals use the inverse transpose to handle nonuniform parent scale.
constexpr const char* meshVertex = R"glsl(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 tint;
layout(location=3) in float unlit;
layout(location=4) in float opacity;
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
    vec4 p = model * vec4(position, 1);
    paint = vec4(tint, unlit);
    coverage = opacity;
    world = p.xyz;
    direction = transpose(inverse(mat3(model))) * normal;
    gl_Position = vp * p;
}
)glsl";

/// Depth-only projection of solid geometry into a cascade or point-light face.
constexpr const char* shadowVertex = R"glsl(#version 330 core
layout(location=0) in vec3 position;
uniform mat4 lightModel;
/// @brief Project a caster into the light's clip space.
/// @details The host combines the model transform with the current light projection and view.
void main()
{
    gl_Position = lightModel * vec4(position, 1);
}
)glsl";

/// Fixed-function depth testing records the nearest blocker without writing colour.
constexpr const char* shadowFragment = R"glsl(#version 330 core
/// @brief Keep the rasterized depth.
/// @details The depth-only framebuffer has no colour attachments.
void main() {}
)glsl";

/// Store view-space normals and positive linear depth for the ambient pass.
constexpr const char* surfaceFragment = R"glsl(#version 330 core
centroid in vec3 direction;
centroid in vec3 world;
uniform mat4 view;
uniform vec3 eye;
layout(location=0) out vec4 surface;
/// @brief Describe the nearest solid surface seen by the camera.
/// @details Orient both sides of thin plates toward the eye as in the material pass.
void main()
{
    vec3 n = normalize(direction);
    if (dot(n, eye - world) < 0.0) n = -n;
    surface = vec4(mat3(view) * n, 1.0 / gl_FragCoord.w);
}
)glsl";

/// Half-resolution screen-space ambient occlusion with a fixed radius in metres.
constexpr const char* occlusionFragment = R"glsl(#version 330 core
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

/// Shadowed sunlight, ambient sky fill and up to eight point lights in linear space.
constexpr const char* meshFragment = R"glsl(#version 330 core
#ifdef GL_ARB_gpu_shader5
#extension GL_ARB_gpu_shader5 : enable
#endif
centroid in vec4 paint;
centroid in float coverage;
centroid in vec3 world;
centroid in vec3 direction;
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
uniform samplerCubeShadow lampMaps[8];
uniform vec3 lampDepth;
uniform bool translucent;
uniform vec3 sun;
uniform sampler2DArrayShadow shadows;
uniform mat4 lightVP[4];
uniform vec4 splitDepths;
uniform vec4 texels;
uniform sampler2D occlusion;
/// @brief Filter one directional depth map.
/// @details Offset along the normal in proportion to slope and texel width to avoid self-shadowing.
/// @param layer Zero-based cascade index.
/// @param n World-space unit surface normal facing the viewer.
/// @return Fraction of direct sunlight reaching the receiver.
float shadowLayer(int layer, vec3 n)
{
    float cosine = dot(n, sun);
    float slope = sqrt(max(0.0, 1.0 - cosine * cosine));
    vec3 bias = n * (1.6 * slope * texels[layer]) + sun * (.0006 + .08 * texels[layer]);
    vec3 p = (lightVP[layer] * vec4(world + bias, 1.0)).xyz * .5 + .5;
    if (any(lessThan(p, vec3(0))) || any(greaterThan(p, vec3(1)))) return 1.0;
    vec2 d = vec2(.55, -.55) / float(textureSize(shadows, 0).x);
    vec2 ref = vec2(float(layer), p.z);
    return .25 * (texture(shadows, vec4(p.xy + d.xx, ref))
                + texture(shadows, vec4(p.xy + d.xy, ref))
                + texture(shadows, vec4(p.xy + d.yx, ref))
                + texture(shadows, vec4(p.xy + d.yy, ref)));
}
/// @brief Select the shadow resolution by view depth.
/// @details Cross-fade overlapping splits and fade the last cascade into full light.
/// @param n World-space unit normal facing the viewer.
/// @param depth Positive view depth in metres.
/// @return Filtered directional visibility.
float sunlight(vec3 n, float depth)
{
    if (depth >= splitDepths.w) return 1.0;
    int layer = depth < splitDepths.x ? 0 : depth < splitDepths.y ? 1 : depth < splitDepths.z ? 2 : 3;
    float visibility = shadowLayer(layer, n);
    float blend = smoothstep(.85 * splitDepths[layer], splitDepths[layer], depth);
    if (blend == 0.0) return visibility;
    float next = layer == 3 ? 1.0 : shadowLayer(layer + 1, n);
    return mix(visibility, next, blend);
}
/// @brief Upsample and smooth the ambient visibility estimate.
/// @details Reject neighbours across depth discontinuities to keep silhouettes free of halos.
/// @param depth Positive view depth in metres.
/// @return Fraction of ambient illumination reaching this fragment.
float ambientVisibility(float depth)
{
    vec2 p = (gl_FragCoord.xy - 1.5) * .5;
    ivec2 size = textureSize(occlusion, 0);
    vec2 total = vec2(0);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 q = ivec2(round(p)) + ivec2(x, y);
            if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, size))) continue;
            vec2 tap = texelFetch(occlusion, q, 0).rg;
            if (tap.y <= 0.0) continue;
            vec2 d = vec2(q) - p;
            float weight = exp2(-dot(d,d)) * (1.0 - smoothstep(.03, .16, abs(tap.y - depth)));
            total += vec2(tap.x, 1.0) * weight;
        }
    }
    return total.y > 0.0 ? total.x / total.y : 1.0;
}
/// @brief Project one point onto its nearest cubemap face.
/// @details Hardware chooses the face using the direction. The reference depth must use
/// that same dominant axis and the same perspective transform as the depth pass.
/// @param ray Vector from the lamp to the sample in metres.
/// @param bias Depth offset towards the lamp in metres.
/// @return Cubemap direction and reference depth in window coordinates.
vec4 lampLookup(vec3 ray, float bias)
{
    vec3 a = abs(ray);
    float distanceToFace = max(max(a.x, a.y), a.z) - bias;
    return vec4(ray, lampDepth.x + lampDepth.y / max(distanceToFace, .0001));
}
/// @brief Filter a point shadow across the receiving surface.
/// @details Four comparison-filtered taps share a tangent plane, so an inclined surface
/// keeps its depth gradient. Each tap projects independently, even across face boundaries.
/// @param depths Active point light's depth cubemap.
/// @param ray World-space vector from the lamp to the fragment in metres.
/// @param n World-space unit normal facing the viewer.
/// @param cosine Cosine of the incidence angle.
/// @return Fraction of this light visible after depth comparison filtering.
float lampVisibility(samplerCubeShadow depths, vec3 ray, vec3 n, float cosine)
{
    if (lampDepth.z == 0.0) return 1.0;
    vec3 a = abs(ray);
    float distanceToFace = max(max(a.x, a.y), a.z);
    float depth = lampDepth.x + lampDepth.y / distanceToFace;
    if (depth <= 0.0 || depth >= 1.0) return 1.0;
    float texel = distanceToFace * lampDepth.z;
    float slope = sqrt(max(0.0, 1.0 - cosine * cosine));
    ray += n * (1.4 * slope * texel);
    float bias = .0005 + .15 * texel;
    vec3 axis = abs(n.y) < .9 ? vec3(0,1,0) : vec3(1,0,0);
    vec3 u = normalize(cross(n, axis)) * (.62 * texel);
    vec3 v = cross(n, u);
    return .25 * (texture(depths, lampLookup(ray + u + v, bias))
                + texture(depths, lampLookup(ray + u - v, bias))
                + texture(depths, lampLookup(ray - u + v, bias))
                + texture(depths, lampLookup(ray - u - v, bias)));
}
/// @brief Select one lamp's shadow texture.
/// @details GLSL 330 requires constant sampler array indices even for uniform light indices.
/// @param i Zero-based point light slot.
/// @param ray Vector from the light to the receiver in metres.
/// @param n World-space unit surface normal.
/// @param cosine Cosine of the incidence angle.
/// @return Filtered visibility of the selected light.
float pointShadow(int i, vec3 ray, vec3 n, float cosine)
{
    switch (i) {
    case 0: return lampVisibility(lampMaps[0], ray, n, cosine);
    case 1: return lampVisibility(lampMaps[1], ray, n, cosine);
    case 2: return lampVisibility(lampMaps[2], ray, n, cosine);
    case 3: return lampVisibility(lampMaps[3], ray, n, cosine);
    case 4: return lampVisibility(lampMaps[4], ray, n, cosine);
    case 5: return lampVisibility(lampMaps[5], ray, n, cosine);
    case 6: return lampVisibility(lampMaps[6], ray, n, cosine);
    default: return lampVisibility(lampMaps[7], ray, n, cosine);
    }
}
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
#ifdef GL_ARB_gpu_shader5
    // Edge quads can include lanes with no samples. Skip their lighting
    // only when the first mask word describes every sample.
    if (gl_SampleMaskIn.length() == 1 && gl_SampleMaskIn[0] == 0) return;
#endif
    if (coverage <= 0.0) discard;
    identity = id;
    vec3 pigment = albedo * paint.rgb;
    if (paint.a >= 1.0 && id != selected) {
        color = vec4(pigment, coverage);
        return;
    }
    vec3 n = normalize(direction);
    vec3 v = normalize(eye - world);
    if (dot(n,v) < 0.0) n = -n;
    vec3 base = pow(pigment, vec3(2.2));
    float depth = 1.0 / gl_FragCoord.w;
    // Interpolated coverage can round just below one, even on an opaque triangle.
    float ambient = translucent ? 1.0 : ambientVisibility(depth);
    vec3 lit = base * (.32 + .13 * n.y) * ambient;
    if (dot(n, sun) > 0.0)
        lit += shade(n, v, sun, base) * (1.35 * sunlight(n, depth));
    for (int i = 0; i < lightCount; ++i) {
        vec3 r = positions[i] - world;
        float d = max(dot(r,r), .001);
        vec3 l = r * inversesqrt(d);
        float cosine = dot(n, l);
        if (cosine > 0.0)
            lit += energies[i] * shade(n,v,l,base) * (pointShadow(i, -r, n, cosine) / d);
    }
    vec3 mapped = pow(lit / (lit + vec3(.75)), vec3(1.0 / 2.2));
    if (translucent) {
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
}
)glsl";
}
