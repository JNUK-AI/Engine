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

const char meshFragment[] = R"glsl(#version 330 core
#ifdef GL_ARB_gpu_shader5
#extension GL_ARB_gpu_shader5 : enable
#endif
centroid in vec4 paint;
centroid in float returnStrength;
centroid in float coverage;
centroid in vec2 coordinates;
flat in uint layerIndex;
flat in int leaf;
uniform sampler2DArray detailMaps;
uniform uint reflectiveLayers;
uniform uint skyLayer;
uniform uint waterLayer;
uniform vec3 swell, chop;
uniform float diffuseFill;
uniform float shoreDepth;
uniform vec3 current, breakers[8];
uniform bool hasSolids;
uniform float panoramaSlice;
uniform bool hasDetails;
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
uniform vec3 beamDirection[8];
uniform float beamLimit[8];
uniform float night, lampPower;
uniform samplerBuffer fixedLights;
uniform bool hasFixedLights;
uniform vec3 fixedEnergy;
uniform float fixedRange, fixedLimit;
uniform int shadowCount;
uniform samplerCubeShadow lampMaps[8];
uniform vec3 lampDepth;
uniform bool translucent;
uniform vec3 sun;
uniform float cloudCover;
uniform float hazeDistance;
uniform uint wetLayers, puddleLayers;
uniform sampler2D rainGrid;
uniform bool hasRainGrid;
uniform vec3 rainOrigin;
uniform vec3 precipitation; // Rain, retained water and repeating phase.
uniform vec2 drift;
const vec3 horizon = vec3(.78,.81,.84);
uniform sampler2DArrayShadow shadows;
uniform mat4 lightVP[4];
uniform vec4 splitDepths;
uniform vec4 texels;
uniform sampler2D occlusion;
uniform sampler2DArray rooms;
uniform sampler2D hitDepth;
uniform sampler2D hitColour;
uniform mat4 vp;
uniform int roomCount;
uniform int transferBase[8], blendBelow[8];
uniform vec3 apertures;

/// @brief Reconstruct local radiance from independent daylight contributions.
/// @details Use identical filtering for bounced light, reflections and volume samples.
/// @param i Lighting box index.
/// @param uv Face coordinates and absolute base slice.
/// @param lod Filter level.
/// @return Linear radiance at the current opening fractions.
vec4 roomLight(int i, vec3 uv, float lod)
{
    vec4 result = textureLod(rooms,uv,lod);
    if (transferBase[i] >= 0) {
        uv.z += float(transferBase[i]-6*i);
        vec3 gain = textureLod(rooms,uv,lod).rgb;
        result.rgb += vec3(.73,.87,1) * dot(gain,apertures);
    }
    return result;
}
uniform vec3 roomLow[8], roomHigh[8];
uniform float fogDensity[8];

/// @brief Trace a short reflection through camera depth.
/// @details Estimate hit radiance from the solid pass tint and local irradiance.
/// @param ray Reflected unit vector.
/// @param fallback Box projection used off screen and for disocclusions.
/// @param fill Local lighting.
/// @param rejectNormal View-space normal of the emitting plane, or zero to allow parallel hits.
/// @return Linear reflected radiance.
vec3 screenRay(vec3 ray, vec3 fallback, vec3 fill, vec3 rejectNormal)
{
    // Translucent water has no solid entry of its own. Trace farther
    // across the channel and accept hits parallel to the bed behind it.
    bool acrossWater = translucent && layerIndex == waterLayer && shoreDepth > 0.0;
    if (acrossWater && !hasSolids) return fallback;
    if (acrossWater) rejectNormal = vec3(0);
    float stepLength = acrossWater ? .18 : .065;
    for (int j = 0; j < 22; ++j) {
        vec4 clip = vp * vec4(world + ray * stepLength, 1);
        vec2 uv = .5 + .5 * clip.xy / clip.w;
        if (clip.w <= 0.0 || any(greaterThan(abs(uv-.5), vec2(.499)))) break;
        vec4 hitSurface = textureLod(hitDepth, uv, 0.0);
        float z = hitSurface.w;
        float delta = clip.w - z;
        if (z > 0.0 && dot(hitSurface.xyz,rejectNormal) < .995 && delta >= 0.0 && delta < .025 + .12 * stepLength) {
            vec4 hit = textureLod(hitColour, uv, 0.0);
            return pow(hit.rgb, vec3(2.2)) * mix(fill, vec3(4,2.8,1.6), hit.a);
        }
        stepLength *= acrossWater ? 1.34 : 1.28;
    }
    return fallback;
}

/// @brief Sample a rectangular cubemap with local parallax correction.
/// @details Intersect the ray with the nearest exiting plane of the probe.
/// @param i Interior index.
/// @param p Normalized box position.
/// @param ray World reflection direction.
/// @param lod Roughness filter level.
/// @return Radiance at the wall intersection.
vec3 boxRay(int i, vec3 p, vec3 ray, float lod)
{
    vec3 d = ray / (roomHigh[i] - roomLow[i]);
    vec3 t = mix(p,1.0-p,step(vec3(0),d)) / max(abs(d),vec3(.000001));
    vec3 q = p + d * min(t.x,min(t.y,t.z));
    int axis = t.x < min(t.y,t.z) ? 0 : (t.y < t.z ? 1 : 2);
    vec2 uv = axis == 0 ? q.zy : (axis == 1 ? q.xz : q.xy);
    return roomLight(i, vec3(uv,6*i+2*axis+(d[axis]>0.0 ? 1 : 0)),lod).rgb;
}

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
/// @param diffuse Linear diffuse colour.
/// @param highlight Specular colour and exponent.
/// @return Reflected linear RGB for unit incoming light.
vec3 shade(vec3 n, vec3 v, vec3 l, vec3 diffuse, vec4 highlight)
{
    vec3 h = normalize(l + v);
    float spec = pow(clamp(dot(h, n), 0.0, 1.0), highlight.w);
    return (diffuse + highlight.rgb * spec) * max(dot(n,l), 0.0);
}
/// @brief Transform tangent slopes to a world-space shading normal.
/// @details Invert the local UV gradient, accounting for mirrored faces. Degenerate
/// coordinates keep the geometric normal. Normalize the axes separately for rectangular tiles.
/// @param n Unit normal facing the eye.
/// @param dx World displacement per horizontal pixel.
/// @param dy World displacement per vertical pixel.
/// @param u Horizontal pixel step in texture coordinates.
/// @param w Vertical pixel step in texture coordinates.
/// @param slopes Signed tangent and bitangent components relative to the normal.
/// @return Unit lighting direction.
vec3 mappedNormal(vec3 n, vec3 dx, vec3 dy, vec2 u, vec2 w, vec2 slopes)
{
    float orientation = sign(u.x * w.y - u.y * w.x);
    if (orientation == 0.0) return n;
    vec3 t = normalize(dx * w.y - dy * u.y);
    vec3 b = normalize(dy * u.x - dx * w.x);
    return normalize(n + orientation * (t * slopes.x + b * slopes.y));
}
/// @brief Generate a repeatable cloud density sample.
/// @details Hash lattice corners without a texture lookup.
/// @param p Integer lattice position.
/// @return Unit interval sample.
float cloudHash(vec2 p)
{
    vec3 h = fract(p.xyx * .1031);
    h += dot(h, h.yzx + 33.33);
    return fract((h.x + h.y) * h.z);
}
/// @brief Interpolate repeatable lattice noise.
/// @details Ease both axes to keep the gradient continuous at cell boundaries.
/// @param p Position in noise cells.
/// @return Unit interval sample.
float weatherNoise(vec2 p)
{
    vec2 cell = floor(p), f = smoothstep(vec2(0), vec2(1), fract(p));
    float a = mix(cloudHash(cell), cloudHash(cell + vec2(1,0)), f.x);
    float b = mix(cloudHash(cell + vec2(0,1)), cloudHash(cell + vec2(1)), f.x);
    return mix(a,b,f.y);
}
/// @brief Compute surface disturbance around banks and circular obstructions.
/// @details Alternate signed vortices along a widening wake, using radius
/// units for distance. Advect foam filaments with the water material.
/// @param shore Fractional turbulence from shallow solid contact.
/// @return Horizontal normal perturbation and foam fraction.
vec3 whiteWater(float shore)
{
    float speed = length(current.xy);
    float energy = smoothstep(.0,.75,speed)*(1.0-smoothstep(95.0,180.0,distance(eye,world)));
    if (energy <= 0.0) return vec3(0);
    vec2 along = current.xy/speed;
    vec2 across = vec2(-along.y,along.x);
    float phase = current.z;
    vec2 foamUV = coordinates*24.0;
    vec2 swirl = vec2(0);
    float strength = shore*.68;
    for (int i = 0; i < 8; ++i) {
        vec3 obstacle = breakers[i];
        if (obstacle.z <= 0.0) continue;
        vec2 offset = (world.xz-obstacle.xy)/obstacle.z;
        float r = length(offset);
        if (r > 11.0) continue;
        float x = dot(offset,along), y = dot(offset,across);
        float collar = 1.0-smoothstep(.92,1.49,r);
        float wave = 1.8*x-phase;
        float wake = smoothstep(.2,1.25,x)*(1.0-smoothstep(2.0,10.0,x));
        float side = y-.53*sin(wave);
        wake *= 1.0-smoothstep(.35,1.6+.09*x,abs(side));
        strength = max(strength,max(collar,.85*wake));
        // Counter-rotate alternating cores shed from the two sides.
        vec2 core = vec2(sin(wave),y-.65*cos(wave));
        float rotation = 2.9*cos(wave)*exp(-dot(core,core))*wake;
        vec2 curl = mat2(cos(rotation),sin(rotation),-sin(rotation),cos(rotation))*core-core;
        swirl += curl + collar*vec2(-y,x)*.35;
    }
    if (strength <= 0.0) return vec3(0);
    vec2 p = foamUV + 1.55*swirl;
    vec2 turn = vec2(cos(phase),sin(phase));
    vec2 cell = floor(p*.57);
    vec2 local = fract(p*.57)-.5;
    float spin = (weatherNoise(cell)-.5)*5.0*sin(phase+dot(cell,vec2(1.7,2.3)));
    p += shore*vec2(-local.y,local.x)*spin*(1.0-smoothstep(.0,.5,length(local)));
    float streak = weatherNoise(p*vec2(1.4,3.2)+.35*turn);
    float fleck = weatherNoise(p*8.0+streak*2.0-turn);
    float lace = smoothstep(.54,.72,.6*streak+.4*fleck);
    vec2 rough = vec2(streak,fleck)-.5;
    float foam = min(1.0,energy*.13 + sqrt(energy)*.87*lace);
    return strength*vec3(energy*(.28*rough+.14*swirl),foam);
}
/// @brief Scatter rain impacts over a wet surface.
/// @details Randomise the centre and timing within each 24 cm cell. A brief
/// splash gives way to two expanding rings on pooled water. Suppress
/// subpixel rings as the projected footprint grows.
/// @param position Horizontal world position in metres.
/// @param footprint Maximum pixel extent in metres.
/// @param pool Local fraction covered by standing water.
/// @return Horizontal normal offset and highlight intensity.
vec3 rainImpact(vec2 position, float footprint, float pool)
{
    vec2 grid = position / .24;
    vec2 cell = floor(grid);
    float age = fract(precipitation.z + cloudHash(cell + 19.2));
    if (age > .48) return vec3(0);
    vec2 centre = .36 + .28 * vec2(cloudHash(cell), cloudHash(cell+37.5));
    vec2 offset = (fract(grid) - centre) * .24;
    float r = length(offset);
    float width = .002 + .48 * footprint;
    float crest = r - (.004 + .16*age);
    float ring = 1.0 - smoothstep(0.0,width,abs(crest));
    float echo = 1.0 - smoothstep(0.0,width,abs(crest+.014));
    float fade = precipitation.x * (1.0-smoothstep(.006,.032,footprint));
    float ripple = pool * (1.0-smoothstep(.08,.48,age)) * (ring-.48*echo);
    float flash = (1.0-smoothstep(.0,.095,age)) * (1.0-smoothstep(.002,.013+width,r));
    return fade * vec3(.17*ripple*offset/max(.001,r), .55*flash+.13*abs(ripple));
}
/// @brief Project a layered cloud deck onto the sky.
/// @details Rotate successive noise octaves and fade the deck into haze at grazing angles.
/// @param ray Unit viewing direction.
/// @param clearSky Sky colour including the sun.
/// @return Display colour for this direction.
vec3 clouds(vec3 ray, vec3 clearSky)
{
    float elevation = max(ray.y, 0.0);
    vec2 p = ray.xz * (1.65 / (elevation + .08)) + drift;
    float density = 0.0, amplitude = .5;
    for (int i = 0; i < 7; ++i) {
        density += amplitude * weatherNoise(p);
        amplitude *= .51;
        p = mat2(1.62,1.23,-1.23,1.62) * p + vec2(7.3,11.4);
    }
    float thickness = density + cloudCover - 1.0;
    float opacity = max(smoothstep(.0,.13,thickness),smoothstep(.9,1.0,cloudCover));
    vec3 deck = mix(vec3(.91,.92,.94), vec3(.46,.51,.58), smoothstep(.14,.87,thickness));
    deck += .13 * pow(max(dot(ray,sun),0.0), 6.0);
    vec3 sky = mix(clearSky,deck,opacity);
    return mix(sky * (1.0 - .22*precipitation.x),horizon,smoothstep(0.0,.5,cloudCover) * exp(-6.0 * elevation));
}
/// @brief Look up vertical cover and smoothed water depth.
/// @details Fetch the barrier without interpolation so roof edges stay sharp.
/// Blend back to the global wetness near the edge of the local simulation.
/// @param p World position in metres.
/// @return Exposure, water depth in millimetres and local simulation weight.
vec3 rainAt(vec3 p)
{
    vec3 openAir = vec3(1,0,0);
    if (!hasRainGrid) return openAir;
    vec2 cell = (p.xz-rainOrigin.xy)*rainOrigin.z;
    vec2 size = vec2(textureSize(rainGrid,0));
    float edge = min(min(cell.x,cell.y),min(size.x-cell.x,size.y-cell.y));
    if (edge <= 0.0) return openAir;
    vec4 column = texelFetch(rainGrid,ivec2(cell),0);
    float exposure = step(column.y,p.y+.05) * (p.y < column.w ? .4 : 1.0);
    float depth = textureLod(rainGrid,cell/size,0.0).z;
    return vec3(exposure,depth,smoothstep(0.0,12.0,edge));
}
/// @brief Sample wind-slanted streaks on parallel vertical planes.
/// @details Intersect the eye ray with the next four world-space planes. Fade
/// nearby streaks and stop at the visible surface so distant rain stays behind it.
/// @param origin Eye position in the local plane basis, in metres.
/// @param ray Unit direction in the same basis.
/// @param distanceLimit Distance to the visible surface in metres.
/// @param swapped Whether the plane basis exchanges world X and Z.
/// @return Accumulated streak coverage.
float rainPlanes(vec3 origin, vec3 ray, float distanceLimit, bool swapped)
{
    if (abs(ray.z) < .08) return 0.0;
    float side = sign(ray.z);
    float plane = floor(origin.z * .5) + step(0.0,side);
    float total = 0.0;
    for (int i = 0; i < 4; ++i, plane += side) {
        float t = (plane * 2.0 - origin.z) / ray.z;
        if (t > min(distanceLimit,16.0)) break;
        vec2 p = origin.xy + t * ray.xy;
        float column = (p.x + .14*p.y) * 4.0;
        vec2 cell = vec2(floor(column),plane);
        float seed = cloudHash(cell + 67.2);
        float fall = p.y * .55 + precipitation.z * (4.0 + floor(seed*3.0));
        float y = abs(fract(fall + cloudHash(cell+3.1)) - .5);
        float x = abs(fract(column) - (.12 + .76 * seed));
        float streak = (1.0-smoothstep(.0,.045,y)) * (1.0-smoothstep(.0,.012+.006*t,x));
        if (streak > 0.0) {
            vec3 point = origin + t*ray;
            float exposure = rainAt(swapped ? point.zyx : point).x;
            if (seed >= exposure) streak = 0.0;
        }
        total += streak * smoothstep(.4,1.8,t) * (1.0-smoothstep(6.0,16.0,t));
    }
    return total;
}
/// @brief Composite precipitation without changing depth or identity.
/// @details Cross two sets of planes to cover all horizontal viewing angles.
/// @param background Display colour of the surface or sky.
/// @return Colour including the intervening rain.
vec3 rainfall(vec3 background)
{
    if (precipitation.x <= 0.0) return background;
    vec3 ray = normalize(world-eye);
    float limit = length(world-eye);
    float amount = rainPlanes(eye,ray,limit,false) + rainPlanes(eye.zyx,ray.zyx,limit,true);
    return mix(background,vec3(.79,.86,.93),min(.65,amount*.54*precipitation.x));
}
/// @brief Shade a visible fragment and write its picking identity.
/// @details Discard empty coverage and mix the lit, reflective and unlit contributions before blending.
void main()
{
#ifdef CAMERA_NEAR
    gl_FragDepth = gl_DepthRange.near + gl_DepthRange.diff * (CAMERA_NEAR * gl_FragCoord.w);
#endif
    // Derivatives need neighbouring lanes, including those discarded for empty coverage.
    vec2 u = dFdx(coordinates), w = dFdy(coordinates);
    vec3 dx = dFdx(world), dy = dFdy(world);
#ifdef GL_ARB_gpu_shader5
    // Edge quads can include lanes with no samples. Skip their lighting
    // only when the first mask word describes every sample.
    if (gl_SampleMaskIn.length() == 1 && gl_SampleMaskIn[0] == 0) return;
#endif
    applyCoverage();
    if (coverage <= 0.0) discard;
    identity = id;
    vec3 pigment = albedo * paint.rgb;
    bool detailed = hasDetails && layerIndex != 0u;
    bool water = detailed && layerIndex == waterLayer;
    float slice = 2.0 * (float(layerIndex) - 1.0);
    float splash = 0.0;
    float matte = roughness;
    float metal = metallic, localAO = 1.0;
    if (detailed) {
        vec4 stain = textureGrad(detailMaps, vec3(coordinates, slice), u, w);
        // The haze at the horizon is authored in the vertex tint alone.
        if (water) stain = mix(stain, vec4(128.0/255.0), paint.a);
        pigment = min(vec3(1), pigment * stain.rgb * (255.0 / 128.0));
        if (leaf != 0 && stain.a < .5) discard;
        if (leaf == 0) matte *= stain.a;
        if (layerIndex == skyLayer && paint.a >= .9999) {
            // Chord length approximates radians near the half-degree solar disc.
            // Use the eye ray so walking across a finite sky dome introduces no parallax.
            vec3 ray = world - eye;
            float angle = length(normalize(ray) - sun);
            float edge = clamp(.5 * length(cross(dx, normalize(ray))) / length(ray), .00001, .0046);
            float disc = 1.0 - smoothstep(.00465 - edge, .00465 + edge, angle);
            float halo = .58 * exp(-angle * 24.0);
            pigment = mix(pigment, vec3(1,.94,.78), halo);
            pigment = mix(pigment, vec3(1,1,.95), disc);
            if (cloudCover > 0.0)
                pigment = clouds(normalize(ray), pigment);
            vec3 darkSky = mix(vec3(.085,.112,.166),vec3(.008,.016,.043),smoothstep(0.0,.65,normalize(ray).y));
            pigment = mix(pigment, darkSky, night);
        }
    }
    float shore = 0.0;
    float alpha = coverage;
    if (translucent && water && shoreDepth > 0.0 && hasSolids) {
        // Convert view-space Z separation to metres along the surface normal.
        float bed = texelFetch(hitDepth,ivec2(gl_FragCoord.xy),0).w;
        if (bed > 0.0) {
            float depth = 1.0 / gl_FragCoord.w;
            float gap = max(0.0,bed-depth)*abs(dot(eye-world,normalize(direction)))/depth;
            shore = 1.0-smoothstep(.36,1.5,gap/shoreDepth);
            alpha *= smoothstep(0.0,shoreDepth,gap);
            if (alpha <= 0.0) discard;
        }
    }
    vec3 churn = vec3(0);
    if (water && translucent && dot(current.xy,current.xy) > 0.0) {
        churn = whiteWater(shore);
        pigment = mix(pigment,vec3(.89,.93,.90),churn.z);
        matte = mix(matte,.78,churn.z);
    }
    if (paint.a >= 1.0 && id != selected) {
        color = vec4(rainfall(pigment), alpha);
        return;
    }
    vec3 n = normalize(direction);
    vec3 v = normalize(eye - world);
    if (dot(n,v) < 0.0) n = -n;
    n = normalize(n + vec3(churn.x,0,churn.y));
    vec3 geometric = n;
    vec3 base = pow(pigment, vec3(2.2));
    float depth = 1.0 / gl_FragCoord.w;
    // Interpolated coverage can round just below one, even on an opaque triangle.
    float ambient = translucent ? 1.0 : ambientVisibility(depth);
    vec3 lit = diffuseFill * base * (.32 + .13 * n.y + cloudCover * (.24 + .08 * n.y)) * ambient;
    vec3 diffuse = base * (1.0 - metallic * .8);
    vec4 highlight = vec4(mix(vec3(.06), base, metallic) * (2.0 - roughness), mix(160.0, 4.0, roughness));
    if (detailed) {
        vec4 response = textureGrad(detailMaps, vec3(coordinates, slice + 1.0), u, w);
        vec2 slopes = (response.xy * 255.0 - 128.0) / 128.0;
        if (water) {
            // Integer rotations and scales stay seamless when the drift wraps.
            // Transform the gradients for mip filtering and rotate slopes back.
            mat2 chopUV = mat2(3,1,-1,3);
            mat2 rippleUV = mat2(11,-4,4,11);
            // Integer phase cycles make the finer ripples travel across the
            // swell without a discontinuity when either angle wraps.
            vec2 phase = vec2(swell.z, chop.z) * .15915494;
            vec2 chopSlope = textureGrad(detailMaps,vec3(chopUV*coordinates,slice+1.0),chopUV*u,chopUV*w).xy;
            vec2 rippleSlope = textureGrad(detailMaps,vec3(rippleUV*coordinates+phase,slice+1.0),rippleUV*u,rippleUV*w).xy;
            slopes += .24 * ((chopSlope*255.0-128.0)/128.0 * chopUV);
            slopes += .055 * ((rippleSlope*255.0-128.0)/128.0 * rippleUV);
            // At grazing angles a pixel spans many crests. Broaden the
            // reflection lobe as the unresolved slopes disappear.
            float footprint = max(length(u), length(w)) * float(textureSize(detailMaps,0).x);
            float distant = smoothstep(1.0, 12.0, footprint);
            slopes *= (.79 - .56*distant) * (1.0 - paint.a);
            matte = min(1.0, matte + .19*distant);
        }
        float film = 0.0, puddle = 0.0;
        vec2 ripple = vec2(0);
        bool receivesRain = layerIndex <= 32u && (wetLayers & (1u << (layerIndex-1u))) != 0u;
        vec3 localRain = receivesRain ? rainAt(world) : vec3(0);
        // Drained asphalt retains a thin damp film while standing water moves on.
        float retained = max(.78*precipitation.y,smoothstep(0.0,.25,localRain.y));
        float wetness = step(.01,localRain.x) * mix(precipitation.y*localRain.x,retained,localRain.z);
        if (wetness > 0.0) {
            // Vary film thickness in world metres across boundaries between streamed tiles.
            vec2 patchUV = world.xz * vec2(.82,1.27);
            float pool = .55*weatherNoise(patchUV) + .3*weatherNoise(patchUV*3.7) + .15*weatherNoise(patchUV*11.3);
            pool = mix(pool,.5,smoothstep(15.0,45.0,depth));
            film = wetness * (.48 + .52*smoothstep(.34,.64,pool));
            base *= 1.0 - .76*wetness;
            matte = mix(matte,.065,film);
            slopes *= 1.0 - .85*film;
            if ((puddleLayers & (1u << (layerIndex-1u))) != 0u && geometric.y > .9) {
                float flatness = smoothstep(.975,.999,geometric.y);
                float threshold = .99 - .40 * wetness;
                float basin = pool + .065*(weatherNoise(patchUV*22.0)-.5);
                puddle = flatness * smoothstep(.3,.9,wetness)
                       * smoothstep(threshold-.024,threshold+.024,basin)
                       * (1.0-smoothstep(15.0,35.0,depth));
                float standing = smoothstep(.45,1.4,localRain.y + (basin-.5)*.75);
                puddle = mix(puddle,flatness*standing,localRain.z);
                matte = mix(matte,.045,puddle);
                base *= 1.0 - .48*puddle;
                slopes *= 1.0 - .97*puddle;
                float footprint = max(length(dx),length(dy));
                if (precipitation.x > 0.0 && footprint < .032) {
                    vec3 impact = rainImpact(world.xz,footprint,puddle);
                    ripple = impact.xy * localRain.x;
                    splash = impact.z * localRain.x;
                }
            }
        }
        n = mappedNormal(n, dx, dy, u, w, slopes);
        if (puddle > 0.0)
            n = normalize(mix(n,vec3(0,1,0),.87*puddle) + vec3(ripple.x,0,ripple.y));
        localAO = response.a;
        metal = mix(metallic, 1.0, response.z);
        diffuse = base * (1.0 - metal);
        vec3 f0 = mix(vec3(.04), base, metal);
        // Narrower lobes concentrate more light around the mirror direction.
        float exponent = min(512.0, 2.0 / max(.0039, pow(matte, 4.0)));
        highlight = vec4(f0 * ((exponent + 8.0) / 8.0), exponent);
        // Blur the studio horizon on rough finishes. Bring out grazing reflections
        // on polished surfaces, attenuated by the same visibility as the sky fill.
        float blur = .045 + .65 * matte;
        float sky = smoothstep(-blur, blur, reflect(-v, n).y);
        vec3 environment = mix(vec3(.11,.095,.08), vec3(.65,.80,1.0), sky);
        float edge = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 5.0);
        vec3 fresnel = mix(f0, vec3(1), edge * (1.0 - matte));
        vec3 fill = diffuseFill * diffuse * vec3(.9,.97,1.06) * (.21 + .115 * n.y + cloudCover * (.32 + .10 * n.y));
        if (film > 0.0) {
            vec3 ray = reflect(-v,n);
            float grazing = 1.0 - clamp(dot(n,v),0.0,1.0);
            float sheen = .025 + .8*pow(grazing,3.0);
            fresnel = mix(fresnel,vec3(sheen),film);
            vec3 skyLight = mix(environment,vec3(.44,.49,.55)*sky,cloudCover);
            if (matte < .46 && ray.y > .01 && depth < 55.0) {
                vec3 reflected = screenRay(ray,skyLight,vec3(.65,.71,.78),texelFetch(hitDepth,ivec2(gl_FragCoord.xy),0).xyz);
                skyLight = mix(skyLight,reflected,.8*(1.0-smoothstep(.18,.46,matte))*(1.0-smoothstep(35.0,55.0,depth)));
            }
            environment = mix(environment,skyLight,film);
            fresnel = mix(fresnel,vec3(.065 + .91*pow(grazing,2.1)),puddle);
        }
        if (layerIndex <= 32u && (reflectiveLayers & (1u << (layerIndex-1u))) != 0u) {
            vec3 ray = reflect(-v,n);
            // Longitude repeats. Keep latitude inside the last complete mip texel
            // so the poles cannot bleed into one another on a repeating array.
            vec2 uv = vec2(atan(ray.z,ray.x)*.15915494+.5,asin(clamp(ray.y,-1.0,1.0))*.31830989+.5);
            float lod = matte*6.0;
            if (water) lod = max(lod, 3.15);
            float inset = min(.5,exp2(ceil(lod))*.5/float(textureSize(detailMaps,0).y));
            uv.y = clamp(uv.y,inset,1.0-inset);
            environment = textureLod(detailMaps,vec3(uv,panoramaSlice),lod).rgb * (255.0/128.0);
            if (matte < .48 && dot(ray,geometric) > .015)
                environment = mix(environment,screenRay(ray,environment,vec3(.85,.91,1),texelFetch(hitDepth,ivec2(gl_FragCoord.xy),0).xyz),.78*(1.0-smoothstep(.15,.48,matte)));
            if (water) {
                // Adjacent crests mask glancing reflections from steep facets.
                float visibility = smoothstep(-.12,.25,dot(n,v));
                edge *= mix(.2,.87,visibility);
                f0 = vec3(.021);
            }
            fresnel = mix(f0,vec3(1),edge*(1.0-.45*matte));
            fill *= 1.0-.4*edge;
        }
        lit = (fill + environment * fresnel * (1.0 - .93 * matte)) * ambient * response.a;
    }
    vec3 mist = vec3(0);
    float transmission = 1.0;
    float exterior = 1.0;
    lit *= mix(vec3(1),vec3(.012,.022,.047),night);
    vec3 outdoor = lit;
    int second = -1;
    float lowerWeight = 0.0;
    for (int i=0; i<roomCount; ++i) {
        if (second >= 0 && i != second) continue;
        vec3 p = (world-roomLow[i])/(roomHigh[i]-roomLow[i]);
        if (any(lessThan(p.xz,vec2(0))) || any(greaterThan(p.xz,vec2(1)))) continue;
        if (i == second) {
            p.y = 1.0;
        } else if (p.y < 0.0) {
            int below = blendBelow[i];
            if (below < 0) continue;
            if (world.y <= roomHigh[below].y || any(lessThan(world.xz,roomLow[below].xz))
                || any(greaterThan(world.xz,roomHigh[below].xz))) continue;
            // Sample the facing boundaries, keeping both reflection rays inside
            // their boxes. Only receivers in the gap need a second lookup.
            second = below;
            lowerWeight = 1.0-smoothstep(roomHigh[below].y,roomLow[i].y,world.y);
            p.y = 0.0;
        } else if (p.y > 1.0) continue;
        // Interpolate opposite lightmaps through the volume for suspended geometry.
        float first = float(i*6);
        vec3 across = mix(roomLight(i,vec3(p.zy,first),1.0).rgb,
                          roomLight(i,vec3(p.zy,first+1.0),1.0).rgb,p.x);
        vec4 ceiling = roomLight(i,vec3(p.xz,first+3.0),2.0);
        float skyWeight = ceiling.a < 1.0 ? smoothstep(ceiling.a,1.0,p.y) : 0.0;
        vec3 vertical = mix(roomLight(i,vec3(p.xz,first+2.0),1.0).rgb,ceiling.rgb,p.y);
        vec3 fill = mix(across,vertical,.25+.65*n.y*n.y);
        vec3 ray = reflect(-v,n);
        // Elongate the reflection filter along the brushed surface tangent.
        vec3 tangent = dx*w.y - dy*u.y;
        vec3 spread = tangent * inversesqrt(max(1e-18,dot(tangent,tangent))) * (.13*matte);
        vec3 reflected = .5*boxRay(i,p,ray,matte*6.0)
                       + .25*boxRay(i,p,ray+spread,matte*6.0)
                       + .25*boxRay(i,p,ray-spread,matte*6.0);
        if (matte < .6) reflected = mix(reflected,screenRay(ray,reflected,fill,vec3(0)),1.0-smoothstep(.18,.6,matte));
        float grazing = pow(1.0-max(0.0,dot(n,v)),5.0);
        vec3 fresnel = mix(mix(vec3(.04),base,metal),vec3(1),grazing);
        vec3 interior = (diffuse*fill + fresnel*reflected*(1.0-.65*matte))*ambient*localAO;
        float weight = i == second ? lowerWeight : 1.0;
        lit = mix(lit,mix(interior,outdoor,skyWeight),weight);
        exterior = mix(exterior,skyWeight,weight);
        vec3 scatter = vec3(0);
        float visibility = 1.0;
        // Integrate scattering only on the segment inside this room.
        vec3 span = roomHigh[i]-roomLow[i];
        vec3 travel = (eye-world)/span;
        vec3 limits = mix(p,1.0-p,step(vec3(0),travel))/max(abs(travel),vec3(1e-7));
        float segment = min(1.0,min(limits.x,min(limits.y,limits.z)));
        // Filter each interval over its projected footprint. A fixed mip lets an
        // entire interval switch from dark to sunlit as its midpoint crosses a hatch.
        const int samples = 8;
        vec3 stride = travel * (segment / float(samples));
        vec2 footprint = stride.xz * vec2(textureSize(rooms,0).xy);
        float lod = log2(max(2.0,length(footprint)));
        float through = exp(-fogDensity[i]*length(world-eye)*segment/float(samples));
        for (int j=0; j<samples; ++j) {
            vec3 q = p+stride*(float(j)+.5);
            vec3 floorLight = roomLight(i,vec3(q.xz,first+2.0),lod).rgb;
            vec3 overhead = roomLight(i,vec3(q.xz,first+3.0),lod).rgb;
            // Composite from the receiver towards the eye, attenuating distant scatter.
            scatter = mix(.65*mix(floorLight,overhead,q.y),scatter,through);
            visibility *= through;
        }
        mist = mix(mist,scatter,weight);
        transmission = mix(transmission,visibility,weight);
        if (second < 0 || i == second) break;
    }
    if (exterior > 0.0 && dot(geometric, sun) > 0.0)
        lit += shade(n, v, sun, diffuse, highlight) * ((1.0-night) * exterior * mix(1.35,.055,cloudCover) * sunlight(geometric, depth));
    if (hasFixedLights) {
        ivec2 cell = ivec2(floor(world.xz / fixedRange)) & ivec2(63);
        ivec2 span = ivec2(texelFetch(fixedLights, cell.y * 64 + cell.x).xy);
        for (int j = 0; j < span.y; ++j) {
            vec3 source = texelFetch(fixedLights, span.x + j).xyz;
            vec3 r = source - world;
            float d = max(dot(r,r), .001);
            if (d >= fixedRange * fixedRange || r.y <= 0.0) continue;
            vec3 l = r * inversesqrt(d);
            float cosine = dot(geometric,l);
            if (cosine <= 0.0 || l.y <= fixedLimit) continue;
            float beam = smoothstep(fixedLimit, mix(fixedLimit,1.0,.75), l.y);
            beam *= 1.0 - smoothstep(.64,1.0,d/(fixedRange * fixedRange));
            for (int i = lightCount; i < shadowCount; ++i) {
                if (all(equal(positions[i],source))) {
                    beam *= mix(1.0,pointShadow(i,-r,geometric,cosine),energies[i].r);
                    break;
                }
            }
            lit += fixedEnergy * (lampPower * beam / d) * shade(n,v,l,diffuse,highlight);
        }
    }
    for (int i = 0; i < lightCount; ++i) {
        vec3 r = positions[i] - world;
        float d = max(dot(r,r), .001);
        vec3 l = r * inversesqrt(d);
        float cosine = dot(geometric, l);
        float limit = beamLimit[i];
        float beam = limit < 0.0 ? 1.0 : smoothstep(limit, mix(limit,1.0,.75), dot(-l,beamDirection[i]));
        if (beam == 0.0) continue;
        if (cosine > 0.0) {
            vec3 response = shade(n,v,l,diffuse,highlight);
            // Retroreflectors return incident energy in a narrow cone around the source.
            if (returnStrength > 0.0 && dot(direction,v) > 0.0)
                response += base * (1200.0 * returnStrength * cosine * pow(clamp(dot(l,v),0.0,1.0),128.0));
            lit += energies[i] * beam * response * (pointShadow(i, -r, geometric, cosine) / d);
        }
    }
    lit = mist + lit*transmission;
    vec3 mapped = pow(lit / (lit + vec3(.75)), vec3(1.0 / 2.2));
    if (translucent) {
        // Analytic studio reflection. Grazing angles favour reflected light
        // while the authored opacity still controls background visibility.
        vec3 ray = reflect(-v, n);
        vec3 sky = mix(vec3(.12,.19,.25), vec3(.8,.91,1), smoothstep(-.18,.13,ray.y));
        float grazing = pow(1.0 - clamp(dot(n,v), 0.0, 1.0), 5.0);
        mapped = mix(mapped, sky, (1.0 - coverage) * mix(.42, 1.0, grazing));
    }
    if (cloudCover > 0.0) {
        float distanceRatio = length(world - eye) / mix(hazeDistance,360.0,precipitation.x);
        mapped = mix(mapped,mix(horizon,vec3(.085,.112,.166),night),exterior * cloudCover * (1.0 - exp(-distanceRatio * distanceRatio)));
    }
    mapped = mix(mapped,vec3(.92,.96,1),splash);
    mapped = mix(mapped, pigment, paint.a);
    if (id == selected)
        mapped = mix(mapped, vec3(.26,.96,.79), .10 + .55 * pow(1.0 - clamp(dot(geometric,v), 0.0, 1.0), 3.0));
    color = vec4(rainfall(mapped), alpha);
}
)glsl";
}
