// GLSL of the scene effects (PlanetPort): soft shadows and contact shadows over the game's own lit models. Used by
// vk_scene.inl (the passes) and fsgen.cpp (what the game's fragment shaders add when the effects are on).
#pragma once

namespace gpu {
// What the setup shader finds out about the picture. Positions are in the game's view space (the vertex programs hand
// the lit draws' view vectors over: minus the position, relative to the camera).
#define VK_SCENE_BLOCK R"(
    vec4 m0, m1, m2;   // view space (x, y, z, 1) to clip x, y and z
    vec4 inv;          // back: the 2x2 part of m0 and m1 inverted
    vec4 light;        // where the shadows come from; w: 1 when there is a scene
    vec4 lamp;         // towards the game's light
    vec4 s0, s1, s2;   // view space to the shadow map: u, v (0..1) and depth (0 near the light)
    vec4 size;         // view units across the shadow map, and along its depth; nearest and farthest w
    vec4 view;         // viewport half width, half height, x, y
    vec4 opt;          // target pixels per game pixel, soft shadows on, contact shadows on, shadow map texels
    vec4 target;       // the target's height in game pixels
    uvec4 on[128];     // x: is this draw of the scene (seen by the game's main camera)? y: its place in the batch
    uvec4 nballs;      // the characters' shadows: how many
    vec4 ball[16];     // ... centre and size
    uvec4 under[16];   // ... x: place in the batch (what is drawn later is above it: the character itself)
)"

// How much the light of a lit draw is taken away. `seg` is the draw's place in Scene::on.
inline const char *const kVkSceneFS = R"(
layout(std140, set = 0, binding = 19) uniform SceneU {)" VK_SCENE_BLOCK R"(} SC;
layout(set = 0, binding = 20) uniform texture2D sc_map;
layout(set = 0, binding = 21) uniform sampler sc_cmp;
layout(set = 0, binding = 22) uniform texture2D sc_contact;
layout(push_constant) uniform SceneP { layout(offset = 64) uint seg; uint mid; } SP;  // mid: the picture halfway from the last one
float sc_noise() { return fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); }
vec2 sc_disc(int i, int n, float rot) {
    const float r = sqrt((float(i) + 0.5) / float(n)), a = float(i) * 2.3999632 + rot;
    return r * vec2(cos(a), sin(a));
}
// flat_: 1 on leaves, 0 elsewhere; G: the way the surface faces
float sc_shadow(vec3 P, vec3 N, vec3 G, float flat_) {
    const float texel = SC.size.x / SC.opt.w;
    // (what is closer than this makes none: leaves and flowers are flat pictures a hair apart. Contacts see to it)
    P += N * (0.04 + 2.0 * texel) + SC.light.xyz * 0.2;
    const vec4 p = vec4(P, 1.0);
    const vec3 q = vec3(dot(SC.s0, p), dot(SC.s1, p), dot(SC.s2, p));
    if (any(lessThan(q.xy, vec2(0.0))) || any(greaterThan(q.xy, vec2(1.0)))) return 0.0;
    // how a flat piece's depth changes across the map, so that its samples do not find the piece itself
    const vec3 g = vec3(dot(G, SC.s0.xyz) / dot(SC.s0.xyz, SC.s0.xyz), dot(G, SC.s1.xyz) / dot(SC.s1.xyz, SC.s1.xyz),
                        dot(G, SC.s2.xyz) / dot(SC.s2.xyz, SC.s2.xyz));
    const vec2 slope = -flat_ * g.xy / (abs(g.z) > 1e-9 ? g.z : 1e-9);
    const float most = 0.9 / SC.size.y;
    const float rot = sc_noise() * 6.2831853;
    // the farther what covers the light, the softer the shadow
    const float reach = 0.45 / SC.size.x;
    float sum = 0.0, n = 0.0;
    for (int i = 0; i < 16; i++) {
        const vec2 d = sc_disc(i, 16, rot) * reach, uv = q.xy + d;
        const float z = texelFetch(sc_map, ivec2(clamp(uv, 0.0, 0.9999) * SC.opt.w), 0).r;
        if (z < q.z + clamp(dot(slope, d), -most, 0.0)) sum += z, n += 1.0;
    }
    if (n == 0.0) return 0.0;
    const float gap = (q.z - sum / n) * SC.size.y;
    const float rad = clamp(gap * 0.16, 0.05, 0.45) / SC.size.x;
    float s = 0.0;
    for (int i = 0; i < 32; i++) {
        const vec2 d = sc_disc(i, 32, rot) * rad;
        s += textureLod(sampler2DShadow(sc_map, sc_cmp), vec3(q.xy + d, q.z + clamp(dot(slope, d), -most, 0.0)), 0.0);
    }
    // on what stands along the light, as leaves do, whatever is close and covers next to nothing (another leaf, seen
    // edge on) is found by some pixels and missed by others: it fades out
    const float steep = 1.0 - smoothstep(0.35, 0.6, abs(dot(G, SC.light.xyz)) / max(length(G), 1e-20));
    const float thin = flat_ * steep * (1.0 - smoothstep(0.4, 1.0, gap));
    return (1.0 - s / 32.0) * mix(1.0, smoothstep(0.0, 6.0, n), thin);
}
// Under the characters. The game marks what a ball around the spot below them touches and darkens it: the same place
// and size here, fading out instead of ending in a few straight edges.
float sc_under(vec3 P) {
    float s = 0.0;
    for (uint i = 0u; i < SC.nballs.x; i++) {
        if (SC.on[SP.seg].y > SC.under[i].x) continue;
        const float d = distance(P, SC.ball[i].xyz) / SC.ball[i].w;
        s = max(s, 1.0 - smoothstep(0.5, 1.2, d));
    }
    return s;
}
// contact shadows are per pixel of the nearest surface: at an edge, the neighbour that is this surface
float sc_near(vec3 P) {
    const float w = -P.z;
    ivec2 c = ivec2(gl_FragCoord.xy);
    if (SP.mid != 0u) {  // they are the whole picture's: where this point is in that one
        const vec2 g = (vec2(dot(SC.m0, vec4(P, 1.0)), dot(SC.m1, vec4(P, 1.0))) / w + 1.0) * SC.view.xy + SC.view.zw;
        c = ivec2(floor(vec2(g.x, SC.target.x - g.y) * SC.opt.x));
    }
    const ivec2 hi = textureSize(sc_contact, 0) - 1;
    const ivec2 o[5] = ivec2[5](ivec2(0), ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
    float best = 0.03 * w, r = 0.0;
    for (int i = 0; i < 5; i++) {
        const vec4 t = texelFetch(sc_contact, clamp(c + o[i], ivec2(0), hi), 0);
        const float d = abs(t.y - w);
        if (d < best) best = d, r = t.x;
        if (i == 0 && d < 0.01 * w) break;
    }
    return r;
}
uvec3 sc_light(uvec3 c) {
    if (SC.light.w == 0.0 || SC.on[SP.seg].x == 0u) return c;
    const vec4 q = normalize(v_quat);
    const vec3 N = vec3(2.0 * (q.x * q.z + q.w * q.y), 2.0 * (q.y * q.z - q.w * q.x), 1.0 - 2.0 * (q.x * q.x + q.y * q.y));
    const vec3 P = -v_view.xyz, dx = dFdx(P), dy = dFdy(P), G = cross(dx, dy);
    // leaves are flat pieces: their normals stay the same, or turn (for the light's sake) faster than any pipe's
    const float turn = (length(dFdx(N)) + length(dFdy(N))) / max(length(dx) + length(dy), 1e-9);
    const float flat_ = 1.0 - smoothstep(0.02, 0.1, turn) * (1.0 - smoothstep(3.0, 4.5, turn));
    const float nl = dot(N, SC.lamp.xyz);
    vec3 f = vec3(1.0);
    // a surface turned away from the light is in the shade already, as the game draws it
    const float lit = smoothstep(0.0, 0.45, nl);
    if (SC.opt.y > 0.0) {
        if (lit > 0.0) f = mix(vec3(1.0), vec3(0.52, 0.54, 0.60), lit * sc_shadow(P, N, G, flat_));
        f = min(f, mix(vec3(1.0), vec3(0.42, 0.43, 0.46), sc_under(P)));
    }
    if (SC.opt.z > 0.0) f *= mix(vec3(1.0), vec3(0.38, 0.40, 0.50), SC.opt.z * sc_near(P));
    return uvec3(vec3(c) * f + 0.5);
}
)";

// Finds the scene among the lit draws: the nearest one's camera, fitted from its vertices, and every draw that
// follows it (backgrounds have a camera of their own, pictures over the scene none). One thread, a few vertices each.
inline const char *const kVkSceneSetup = R"(#version 450
layout(local_size_x = 1) in;
layout(std430, set = 0, binding = 15) readonly buffer GV { float gv[]; };
layout(std430, set = 0, binding = 16) readonly buffer CV { float cv[]; };
layout(std430, set = 0, binding = 17) readonly buffer IX { uint idx[]; };
layout(std430, set = 0, binding = 18) buffer SceneO {)" VK_SCENE_BLOCK R"(} O;
layout(std140, set = 0, binding = 0) uniform In {
    vec4 view, opt, target;
    uvec4 n;             // draws, shadow volumes
    uvec4 seg[128];      // first index, count, place in the batch
    vec4 dir[128];       // towards the light
    uvec4 ball[16];      // the game's shadow volumes: first index, count, place in the batch
} I;
float V(uint i, uint k) { return (i & 0x80000000u) != 0u ? cv[(i & 0x7fffffffu) * 24u + k] : gv[i * 24u + k]; }
vec4 clip(uint i) { return vec4(V(i, 0u), V(i, 1u), V(i, 2u), V(i, 3u)); }
vec3 pos(uint i) { return -vec3(V(i, 18u), V(i, 19u), V(i, 20u)); }
const uint kS = 20u;
bool here(uint i) {  // seen by the scene's camera?
    const vec4 c = clip(i), p = vec4(pos(i), 1.0);
    return all(lessThanEqual(abs(vec3(dot(O.m0, p), dot(O.m1, p), dot(O.m2, p)) - c.xyz), vec3(0.01 * abs(c.w) + 0.01)));
}
uint pick(uint s, uint k) { return idx[I.seg[s].x + (I.seg[s].y <= kS ? k : uint(float(k) * float(I.seg[s].y) / float(kS)))]; }
void main() {
    O.light = vec4(0.0);
    for (uint s = 0u; s < 128u; s++) O.on[s] = uvec4(0u);
    // the nearest draw with depth to it
    uint ref = 128u;
    float best = 1e30;
    for (uint s = 0u; s < I.n.x; s++) {
        float sum = 0.0, lo = 1e30, hi = -1e30;
        bool ok = I.seg[s].y >= 300u;
        for (uint k = 0u; k < kS && ok; k++) {
            const uint i = pick(s, k);
            const float w = V(i, 3u);
            if (abs(w + pos(i).z) > 0.001 * abs(w) + 0.001) ok = false;  // (its w is the distance: a perspective camera)
            sum += w; lo = min(lo, w); hi = max(hi, w);
        }
        if (ok && lo > 0.0 && hi - lo > 0.01 * lo && sum < best) best = sum, ref = s;
    }
    if (ref == 128u) return;
    // clip = m * (position, 1), least squares around the mean
    vec3 pm = vec3(0.0), cm = vec3(0.0);
    for (uint k = 0u; k < kS; k++) { const uint i = pick(ref, k); pm += pos(i); cm += clip(i).xyz; }
    pm /= float(kS); cm /= float(kS);
    mat3 A = mat3(0.0), B = mat3(0.0);
    for (uint k = 0u; k < kS; k++) {
        const uint i = pick(ref, k);
        const vec3 p = pos(i) - pm, c = clip(i).xyz - cm;
        A += outerProduct(p, p);
        B += outerProduct(p, c);
    }
    const float tr = A[0][0] + A[1][1] + A[2][2];
    for (int d = 0; d < 3; d++) A[d][d] += tr * 1e-6;
    const mat3 X = inverse(A) * B;
    const vec4 m0 = vec4(X[0], cm.x - dot(X[0], pm)), m1 = vec4(X[1], cm.y - dot(X[1], pm)), m2 = vec4(X[2], cm.z - dot(X[2], pm));
    const float det = m0.x * m1.y - m0.y * m1.x;
    if (abs(det) < 1e-6) return;
    O.m0 = m0; O.m1 = m1; O.m2 = m2;
    float lo = 1e30, hi = 0.0;
    for (uint s = 0u; s < I.n.x; s++) {
        bool ok = true;
        for (uint k = 0u; k < kS && ok; k++) ok = here(pick(s, k));
        if (!ok) continue;
        O.on[s] = uvec4(1u, I.seg[s].z, 0u, 0u);
        for (uint k = 0u; k < kS; k++) {
            const float w = V(pick(s, k), 3u);
            if (w > 0.0) lo = min(lo, w), hi = max(hi, w);
        }
    }
    const vec4 inv = vec4(m1.y, -m0.y, -m1.x, m0.x) / det;
    O.inv = inv;
    O.view = I.view;
    O.opt = I.opt;
    O.target = I.target;
    uint nb = 0u;
    for (uint s = 0u; s < I.n.y; s++) {
        vec3 u = vec3(1e30), v = vec3(-1e30);
        bool ok = true;
        const uint each = max(I.ball[s].y / 72u, 1u);  // (its corners come up several times)
        for (uint k = 0u; k < I.ball[s].y; k += each) {
            const uint i = idx[I.ball[s].x + k];
            const vec3 p = pos(i);
            u = min(u, p); v = max(v, p);
            if (k < each * 3u && !here(i)) ok = false;
        }
        const vec3 d = v - u;
        if (!ok || d.x <= 0.0) continue;
        O.ball[nb] = vec4((u + v) * 0.5, 0.5 * max(d.x, max(d.y, d.z)));
        O.under[nb++] = uvec4(I.ball[s].z, 0u, 0u, 0u);
    }
    O.nballs = uvec4(nb, 0u, 0u, 0u);
    // The shadows fall steeper than the light does, or most of them would be behind what makes them, out of sight.
    // the shadow map covers what the camera sees between the nearest and the farthest vertex
    const vec3 L = normalize(I.dir[ref].xyz * vec3(1.0, 1.0, 0.45));
    O.lamp = vec4(normalize(I.dir[ref].xyz), 0.0);
    const vec3 U = normalize(cross(abs(L.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0), L)), W = cross(L, U);
    vec3 a = vec3(1e30), b = vec3(-1e30);
    for (uint k = 0u; k < 8u; k++) {
        const float w = (k & 4u) != 0u ? hi : lo;
        const vec2 r = vec2((k & 1u) != 0u ? w : -w, (k & 2u) != 0u ? w : -w) - vec2(m0.w - m0.z * w, m1.w - m1.z * w);
        const vec3 p = vec3(inv.x * r.x + inv.y * r.y, inv.z * r.x + inv.w * r.y, -w);
        const vec3 q = vec3(dot(p, U), dot(p, W), dot(p, L));
        a = min(a, q); b = max(b, q);
    }
    const float side = max(b.x - a.x, b.y - a.y) * 1.02, deep = (b.z - a.z) * 1.5 + 1.0;
    const vec3 c = (a + b) * 0.5;
    O.s0 = vec4(U / side, 0.5 - c.x / side);
    O.s1 = vec4(W / side, 0.5 - c.y / side);
    O.s2 = vec4(-L / deep, 0.5 + c.z / deep);
    O.size = vec4(side, deep, lo, hi);
    O.light = vec4(L, 1.0);
}
)";

// the scene from the light
inline const char *const kVkSceneMapVS = R"(#version 450
layout(std430, set = 0, binding = 15) readonly buffer GV { float gv[]; };
layout(std430, set = 0, binding = 16) readonly buffer CV { float cv[]; };
layout(std430, set = 0, binding = 17) readonly buffer IX { uint idx[]; };
layout(std140, set = 0, binding = 19) uniform SceneU {)" VK_SCENE_BLOCK R"(} SC;
layout(push_constant) uniform P { layout(offset = 48) uvec4 flags; } D;  // (VsDraw's: w, the draw's place in `on`)
float V(uint i, uint k) { return (i & 0x80000000u) != 0u ? cv[(i & 0x7fffffffu) * 24u + k] : gv[i * 24u + k]; }
void main() {
    const uint i = idx[uint(gl_VertexIndex)];
    const vec4 p = vec4(-V(i, 18u), -V(i, 19u), -V(i, 20u), 1.0);
    gl_Position = vec4(dot(SC.s0, p) * 2.0 - 1.0, dot(SC.s1, p) * 2.0 - 1.0, dot(SC.s2, p), 1.0);
    if (SC.light.w == 0.0 || SC.on[D.flags.w].x == 0u) gl_Position = vec4(2.0, 2.0, 0.0, 1.0);
}
)";
inline const char *const kVkSceneMapFS = "#version 450\nvoid main() {}\n";

// the scene from the camera: distance and normal of the nearest surface
inline const char *const kVkSceneNearFS = R"(#version 450
layout(location = 3) in vec4 v_quat;
layout(location = 4) in vec4 v_view;
layout(location = 0) out uvec2 o;
layout(std140, set = 0, binding = 19) uniform SceneU {)" VK_SCENE_BLOCK R"(} SC;
layout(push_constant) uniform SceneP { layout(offset = 64) uint seg; } SP;
void main() {
    if (SC.light.w == 0.0 || SC.on[SP.seg].x == 0u) discard;
    const vec4 q = normalize(v_quat);
    const vec2 n = vec2(2.0 * (q.x * q.z + q.w * q.y), 2.0 * (q.y * q.z - q.w * q.x));
    o = uvec2(floatBitsToUint(v_view.z), packSnorm2x16(n));
}
)";

// how closed in each point is, within a short reach; then smoothed along the surface
#define VK_SCENE_CONTACT_HEAD R"(#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x = 8, local_size_y = 8) in;
layout(std140, set = 0, binding = 19) uniform SceneU {)" VK_SCENE_BLOCK R"(} SC;
layout(set = 0, binding = 3) uniform utexture2D near_t;
layout(set = 0, binding = 4) uniform texture2D in_t;
layout(set = 0, binding = 23, rgba16f) uniform writeonly image2D out_i;
vec3 at(ivec2 c, float w) {
    const vec2 g = (vec2(c) + 0.5) / SC.opt.x;  // (the game's y goes up)
    const vec2 ndc = (vec2(g.x, SC.target.x - g.y) - SC.view.zw) / SC.view.xy - 1.0;
    const vec2 r = ndc * w - vec2(SC.m0.w - SC.m0.z * w, SC.m1.w - SC.m1.z * w);
    return vec3(SC.inv.x * r.x + SC.inv.y * r.y, SC.inv.z * r.x + SC.inv.w * r.y, -w);
}
)"
inline const char *const kVkSceneContact = VK_SCENE_CONTACT_HEAD R"(
void main() {
    const ivec2 c = ivec2(gl_GlobalInvocationID.xy), sz = textureSize(near_t, 0);
    if (any(greaterThanEqual(c, sz))) return;
    const uvec2 g = texelFetch(near_t, c, 0).xy;
    const float w = uintBitsToFloat(g.x);
    if (w <= 0.0) { imageStore(out_i, c, vec4(0.0)); return; }
    const vec2 nxy = unpackSnorm2x16(g.y);
    const vec3 N = vec3(nxy, sqrt(max(0.0, 1.0 - dot(nxy, nxy)))), P = at(c, w);
    const float R = 0.9;  // view units
    const float px = R * length(SC.m0.xyz) * SC.view.x * SC.opt.x / w;
    const float rot = fract(52.9829189 * fract(dot(vec2(c & 3), vec2(0.06711056, 0.00583715)) * 16.0)) * 6.2831853;
    float s = 0.0;
    const int n = 20;
    for (int i = 0; i < n; i++) {
        const float r = (float(i) + 0.5) / float(n), a = float(i) * 2.3999632 + rot;
        const ivec2 t = c + ivec2(round(vec2(cos(a), sin(a)) * max(r * px, 1.5)));
        if (any(lessThan(t, ivec2(0))) || any(greaterThanEqual(t, sz))) continue;
        const float tw = uintBitsToFloat(texelFetch(near_t, t, 0).x);
        if (tw <= 0.0) continue;
        const vec3 d = at(t, tw) - P;
        const float dd = dot(d, d);
        const float fall = max(0.0, 1.0 - dd / (R * R));
        s += max(0.0, dot(N, d) * inversesqrt(dd + 1e-6) - 0.10) * fall;
    }
    imageStore(out_i, c, vec4(clamp(s * 4.5 / float(n), 0.0, 1.0), w, 0.0, 0.0));
}
)";
inline const char *const kVkSceneSmooth = VK_SCENE_CONTACT_HEAD R"(
void main() {
    const ivec2 c = ivec2(gl_GlobalInvocationID.xy), hi = textureSize(in_t, 0) - 1;
    if (any(greaterThan(c, hi))) return;
    const float w = texelFetch(in_t, c, 0).y;
    float s = 0.0, n = 1e-6;
    for (int y = -2; y < 2; y++)
        for (int x = -2; x < 2; x++) {
            const vec4 t = texelFetch(in_t, clamp(c + ivec2(x, y), ivec2(0), hi), 0);
            const float k = max(0.0, 1.0 - abs(t.y - w) * 8.0 / max(w * 0.1, 0.01));
            s += t.x * k; n += k;
        }
    imageStore(out_i, c, vec4(s / n, w, 0.0, 0.0));
}
)";
}  // namespace gpu
