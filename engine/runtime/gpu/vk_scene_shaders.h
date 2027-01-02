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
    uvec4 on[128];     // x: is this draw of the scene (seen by the game's main camera)? y: its place in the batch; z: is it a character? w: how much of the effects, 0..255
    uvec4 nballs;      // the characters' shadows: how many
    vec4 ball[16];     // ... centre and size
    uvec4 under[16];   // ... x: place in the batch (what is drawn later is above it: the character itself)
    uvec4 fx;          // x: the effects on (kScene*), y: samples of the soft shadows, z: is there a last picture? w: are models rounded?
    vec4 sky;          // the sky's own colour (linear), high up and near the horizon, as the last picture had it:
    vec4 horizon;      // ... w: how much of the picture it was
)"

// How much the light of a lit draw is taken away. `seg` is the draw's place in Scene::on.
inline const char *const kVkSceneFS = R"(
layout(std140, set = 0, binding = 19) uniform SceneU {)" VK_SCENE_BLOCK R"(} SC;
layout(set = 0, binding = 20) uniform texture2D sc_map;
layout(set = 0, binding = 21) uniform sampler sc_cmp;
layout(set = 0, binding = 22) uniform texture2D sc_contact;
layout(set = 0, binding = 23) uniform texture2D sc_last;  // the last picture, a quarter as large, and its mipmaps
layout(set = 0, binding = 24) uniform sampler sc_lin;
layout(set = 0, binding = 25) uniform texture2D sc_mat;  // the material map (vk_texmat.h)
layout(set = 0, binding = 26) uniform sampler sc_mats;
// mid: the picture halfway from the last one; kind: 1 glass, 2 adds light, 4 a texture has a material map, 8 and 16: which,
// 32: the first texture is painted over that one
layout(push_constant) uniform SceneP { layout(offset = 64) uint seg; uint mid; uint kind; } SP;
float sc_noise() { return fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); }
vec2 sc_disc(int i, int n, float rot) {
    const float r = sqrt((float(i) + 0.5) / float(n)), a = float(i) * 2.3999632 + rot;
    return r * vec2(cos(a), sin(a));
}
// flat_: 1 on leaves, 0 elsewhere; calm: 1 also on what hardly curves, as ground and pipes; G: the way the surface faces
float sc_shadow(vec3 P, vec3 N, vec3 G, float flat_, float calm, bool who) {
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
    const int fine = int(SC.fx.y), few = clamp(fine / 2, 8, 16);
    for (int i = 0; i < few; i++) {
        const vec2 d = sc_disc(i, few, rot) * reach, uv = q.xy + d;
        const float z = texelFetch(sc_map, ivec2(clamp(uv, 0.0, 0.9999) * SC.opt.w), 0).r;
        if (z < q.z + clamp(dot(slope, d), -most, 0.0)) sum += z, n += 1.0;
    }
    if (n == 0.0) return 0.0;
    const float gap = (q.z - sum / n) * SC.size.y;
    const float rad = clamp(gap * 0.16, who ? 0.18 : 0.05, 0.45) / SC.size.x;
    float s = 0.0;
    for (int i = 0; i < fine; i++) {
        const vec2 d = sc_disc(i, fine, rot) * rad;
        s += textureLod(sampler2DShadow(sc_map, sc_cmp), vec3(q.xy + d, q.z + clamp(dot(slope, d), -most, 0.0)), 0.0);
    }
    // whatever is close and covers next to nothing (a leaf seen edge on, the hidden rim of a piece of ground) is found by
    // some pixels and missed by others: it fades out. The edge of anything larger covers half of what is around (not on a
    // character: an arm's shadow on the body is as small)
    const float thin = calm * (1.0 - smoothstep(0.6, 1.4, gap));
    // (on a character, what covers it is a part of itself: the fewer samples find it, the lighter, so that its edge is soft)
    if (who) return (1.0 - s / float(fine)) * smoothstep(0.0, 0.8, n / float(few));
    return (1.0 - s / float(fine)) * mix(1.0, smoothstep(2.0, 6.5, n * 16.0 / float(few)), thin);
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
// The new light works on linear colours (squares and roots are close enough) and in view units: level 1-1's objects
// are 20 to 40 away, its towers 40 to 160, what is painted on the sky farther.
vec3 sc_picture(vec3 P, float lod) {  // the last picture's colour around a point of the scene
    const float w = max(-P.z, 1.0);
    const vec2 g = (vec2(dot(SC.m0, vec4(P, 1.0)), dot(SC.m1, vec4(P, 1.0))) / w + 1.0) * SC.view.xy + SC.view.zw;
    const vec2 uv = vec2(g.x, SC.target.x - g.y) / vec2(SC.target.y, SC.target.x);
    const vec3 c = textureLod(sampler2D(sc_last, sc_lin), clamp(uv, 0.01, 0.99), lod).rgb;
    return c * c;
}
float sc_ggx(float nh, float a) { const float a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (3.14159 * d * d); }
// what a mirror there would show: the last picture in that direction, or the sky where that is outside it
vec3 sc_mirror(vec3 P, vec3 R, float rough) {
    const vec3 sky = mix(SC.horizon.rgb, SC.sky.rgb, smoothstep(0.0, 0.7, R.y)) * mix(0.35, 1.15, smoothstep(-0.25, 0.25, R.y));
    const vec3 near_ = sc_picture(P + vec3(R.xy, 0.0) * (-P.z) * 0.22, mix(1.0, 5.0, rough));
    return mix(near_, sky, 0.45);
}
// who: a character. They keep the game's own bright colours: the light only models them
uvec4 sc_rich(uvec4 c4, vec4 mt, vec3 N, vec3 Ng, vec3 P, float flat_, vec3 f, float dark, bool who) {
    const uint fx = SC.fx.x;
    const float w = -P.z;
    const vec3 V = normalize(-P);
    // (some pipes' normals look away from the camera: an outline is where the surface itself turns away too)
    const float nv = clamp(max(dot(N, V), abs(dot(Ng, V))), 0.0, 1.0), here_ = 1.0 - smoothstep(120.0, 190.0, w);
    const bool last = SC.fx.z != 0u, glass = (SP.kind & 1u) != 0u, adds = (SP.kind & 2u) != 0u;
    vec3 c = vec3(c4.rgb) / 255.0;
    c *= c;
    float a = float(c4.a) / 255.0;
    // (the sky's hue, its brightness left out)
    const vec3 sky = mix(vec3(1.0), last && SC.sky.w > 0.0 ? SC.sky.rgb / max(dot(SC.sky.rgb, vec3(0.3, 0.5, 0.2)), 0.05) : vec3(0.75, 1.0, 1.35), 0.4);
    if (!adds && !glass) {
        const vec3 own = c;
        if ((fx & 4u) != 0u) {
            // a warm sun and the sky's cool light, around what the game's own light gives to a surface facing the camera
            const float nl = dot(N, SC.light.xyz), sun = smoothstep(-0.3, 0.65, nl) * (1.0 - 0.85 * dark);
            // (it only takes light away: what faces the sun keeps the texture's own colour, nothing is brighter or shines)
            const vec3 shade = who ? vec3(0.74, 0.72, 0.76) : mix(vec3(0.62, 0.59, 0.58), vec3(0.66, 0.70, 0.76), 0.5 + 0.5 * N.y);
            c *= mix(vec3(1.0), mix(shade, vec3(1.0, 0.985, 0.95), sun), here_);
        }
        if ((fx & 16u) != 0u && last) {
            // what the surface looks at, mostly the ground below, lights it with its colour
            const vec3 b = sc_picture(P + N * 1.1 - vec3(0.0, 1.0, 0.0), 3.5);
            c += here_ * (0.15 + 0.85 * sqrt(max(own, 0.0))) * b * (who ? 0.2 : 0.45) * smoothstep(0.55, -0.8, N.y) * (1.0 - 0.6 * dark);
        }
        c = min(c, own) * f * f;
        if ((SP.kind & 4u) != 0u && mt.b < 0.99 && !who) {
            // what the material map makes shine: the sun's highlight, and a blurred picture of what is around. Metal alone:
            // stone, earth and cloth keep their relief and show next to nothing of it
            const float rough = max(mt.b, 0.5), shine = (1.0 - rough) * mix(0.08, 1.2, smoothstep(0.3, 0.8, mt.a)) * here_;
            const float most = max(own.r, max(own.g, own.b));
            const vec3 hue = own / max(most, 0.02), H = normalize(SC.light.xyz + V);
            // (a dark metal reflects little, whatever its hue)
            const vec3 F0 = mix(vec3(0.04), hue * clamp(3.0 * most, 0.12, 0.9), mt.a);
            const vec3 F = F0 + (max(vec3(0.35 * shine), F0) - F0) * pow(1.0 - nv, 5.0);
            const float s = sc_ggx(max(dot(N, H), 0.0), max(rough * rough, 0.05)) * max(dot(N, SC.light.xyz), 0.0) * (1.0 - dark);
            const vec3 R = reflect(-V, N);
            const vec3 e = last ? sc_mirror(P, R, max(rough, 0.55)) : vec3(0.3);  // (sharper, the picture's edges show as stripes)
            c = c * (1.0 - 0.6 * mt.a * shine) + shine * F * (e * 1.1 * mix(1.0, 0.3, dark) + min(s, 3.0) * vec3(1.0, 0.95, 0.86) * 0.2) * f;
            c = min(c, own * 1.2 + 0.02);  // (the game paints its own highlights on pipes: not a second one over them)
        }
        if ((fx & 8u) != 0u) {
            // (thin, and in the surface's own colour)
            const float r = pow(1.0 - nv, 6.0) * smoothstep(-0.2, 0.8, N.y) * (1.0 - flat_) * here_;
            c += r * own * sky * 0.35;
        }
    }
    if (glass && (fx & 64u) != 0u && last) {
        const float fr = 0.05 + 0.95 * pow(1.0 - nv, 4.0);
        const vec3 R = reflect(-V, N), H = normalize(SC.light.xyz + V);
        const vec3 e = sc_mirror(P, R, 0.15);
        const float s = min(sc_ggx(max(dot(N, H), 0.0), 0.09) * 0.05, 1.0);
        const float r = clamp(fr * 0.85, 0.0, 0.9), k = 1.0 - (1.0 - r) * (1.0 - s);
        const vec3 add = (e * 1.25 * r + vec3(1.0, 0.97, 0.9) * s) / max(r + s, 1e-4);
        const float to = 1.0 - (1.0 - a) * (1.0 - k);
        c = (c * a * (1.0 - k) + add * k) / max(to, 1e-4);
        a = to;
    }
    if ((fx & 32u) != 0u && SC.horizon.w > 0.0) {
        // haze: thin among the near towers, thicker far away and low down; the sky and what is painted on it have theirs
        const float up = (P.y + 0.25 * w) / (0.5 * w);
        const float h = 0.62 * smoothstep(34.0, 150.0, w) * (1.0 - smoothstep(180.0, 230.0, w)) * mix(1.15, 0.7, smoothstep(0.0, 1.0, up));
        c = adds ? c * (1.0 - h) : mix(c, SC.horizon.rgb, h);
    }
    // bright colours bend towards white instead of being cut
    if (!who) c = mix(c, 0.7 + 0.3 * (1.0 - exp(-(c - 0.7) / 0.3)), greaterThan(c, vec3(0.7)));
    c = min(c, vec3(1.0));
    return uvec4(vec4(sqrt(max(c, 0.0)), a) * 255.0 + 0.5);
}
// bent: the surface's normal with the material map's relief
uvec4 sc_whole(uvec4 c4, vec3 bent, vec4 mt) {
    const uvec3 c = c4.rgb;
    if (SC.light.w == 0.0 || SC.on[SP.seg].x == 0u) return c4;
    const vec4 q = normalize(v_quat);
    const vec3 N = vec3(2.0 * (q.x * q.z + q.w * q.y), 2.0 * (q.y * q.z - q.w * q.x), 1.0 - 2.0 * (q.x * q.x + q.y * q.y));
    const vec3 P = -v_view.xyz, dx = dFdx(P), dy = dFdy(P), G = cross(dx, dy);
    // leaves are flat pieces: their normals stay the same, or turn (for the light's sake) faster than any pipe's
    const float turn = (length(dFdx(N)) + length(dFdy(N))) / max(length(dx) + length(dy), 1e-9);
    const float flat_ = 1.0 - smoothstep(0.02, 0.1, turn) * (1.0 - smoothstep(3.0, 4.5, turn));
    const float nl = dot(N, SC.lamp.xyz);
    vec3 f = vec3(1.0);
    float dark = 0.0;
    const bool who = SC.on[SP.seg].z != 0u && (SP.kind & 1u) == 0u;
    // a surface turned away from the light is in the shade already, as the game draws it
    const float lit = smoothstep(0.0, 0.45, nl);
    if (SC.opt.y > 0.0) {
        if (lit > 0.0) f = mix(vec3(1.0), vec3(0.52, 0.54, 0.60), dark = lit * sc_shadow(P, N, G, flat_, max(flat_, 1.0 - smoothstep(0.5, 0.8, turn)), who));
        if ((SC.fx.x & 4u) != 0u) {
            // the new light darkens the shade by itself: walls in it (caves, the earth under the grass) must stay readable
            const float less = who ? 0.45 : 0.7 * (1.0 - smoothstep(0.3, 0.75, N.y));
            f = mix(f, vec3(who ? 1.0 : 1.0 + 0.22 * dark), less), dark *= 1.0 - less;
        }
        const float u = who ? 0.0 : sc_under(P);
        f = min(f, mix(vec3(1.0), vec3(0.42, 0.43, 0.46), u));
        dark = max(dark, u);
    }
    if (SC.opt.z > 0.0) f *= mix(vec3(1.0), vec3(0.38, 0.40, 0.50), SC.opt.z * sc_near(P));
    if ((SC.fx.x & ~3u) != 0u) {
        // The game leans some normals far from the surface they are on, one piece of ground unlike the next: its own
        // light hardly shows it, this one would. There the surface itself counts
        const vec3 Ng = G * (dot(G, P) > 0.0 ? -1.0 : 1.0) / max(length(G), 1e-20);
        // (models left angular lean theirs more: up to half a side of a pipe)
        const float off = (SC.fx.w != 0u ? smoothstep(0.015, 0.06, 1.0 - dot(N, Ng)) : smoothstep(0.08, 0.25, 1.0 - dot(N, Ng)));
        return sc_rich(c4, mt, normalize(mix(N, Ng, off) + bent - N), Ng, P, flat_, f, dark, who);
    }
    return uvec4(uvec3(vec3(c) * f + 0.5), c4.a);
}
float sc_share() { return float(SC.on[SP.seg].w) / 255.0; }
uvec4 sc_light(uvec4 c4, vec3 bent, vec4 mt) {
    const uvec4 c = sc_whole(c4, bent, mt);
    return SC.on[SP.seg].w >= 255u ? c : uvec4(mix(vec4(c4), vec4(c), sc_share()) + 0.5);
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
    uvec4 fx;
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
        O.on[s] = uvec4(1u, I.seg[s].z, I.seg[s].w & 1u, I.seg[s].w >> 1);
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
    O.fx = I.fx;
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
// The sky's colour in the picture just drawn, for the next one's light and haze: the pixels far away, or with nothing
// of the scene in them. It follows slowly, so that nothing flickers.
inline const char *const kVkSceneSky = R"(#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x = 1) in;
layout(std430, set = 0, binding = 18) buffer SceneO {)" VK_SCENE_BLOCK R"(} O;
layout(set = 0, binding = 3) uniform utexture2D near_t;
layout(set = 0, binding = 4) uniform texture2D last_t;
void main() {
    const ivec2 a = textureSize(near_t, 0), b = textureSize(last_t, 2);
    const vec2 up2 = vec2(O.m1.x, O.m1.y);
    vec4 hi = vec4(0.0), lo = vec4(0.0);
    const int n = 24;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const vec2 p = (vec2(x, y) + 0.5) / float(n);
            const float w = uintBitsToFloat(texelFetch(near_t, ivec2(p * vec2(a)), 0).x);
            if (w > 0.0 && w < 200.0) continue;
            vec3 c = texelFetch(last_t, ivec2(p * vec2(b)), 2).rgb;
            c *= c;
            // (which way is up in the target: the 3DS's screen lies on its side)
            const vec2 e = vec2(p.x, 1.0 - p.y) * 2.0 - 1.0;
            const float h = dot(e, normalize(vec2(O.m0.y, O.m1.y))) * 0.5 + 0.5;
            const float k = smoothstep(0.35, 0.75, h);
            hi += vec4(c, 1.0) * k;
            lo += vec4(c, 1.0) * (1.0 - k);
        }
    if (hi.w + lo.w < 8.0) { O.sky.w *= 0.9; O.horizon.w *= 0.9; if (O.sky.w < 0.01) O.sky.w = O.horizon.w = 0.0; return; }
    const vec4 all_ = hi + lo;
    const vec3 s = hi.w > 4.0 ? hi.rgb / hi.w : all_.rgb / all_.w, z = lo.w > 4.0 ? lo.rgb / lo.w : all_.rgb / all_.w;
    const float k = O.sky.w > 0.0 ? 0.08 : 1.0;
    O.sky = vec4(mix(O.sky.rgb, s, k), 1.0);
    O.horizon = vec4(mix(O.horizon.rgb, z, k), 1.0);
}
)";
}  // namespace gpu
