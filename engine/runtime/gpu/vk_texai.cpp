// The image networks as compute passes (vk_texai.h).
//
// animevideov3 is an SRVGGNetCompact: 18 3x3 convolutions of 64 channels, whose last gives the 4x4 texels of each source
// texel. x4plus-anime is an RRDBNet: 6 blocks of 3 dense blocks of 5 convolutions, then two 2x enlargements with a
// convolution after each and two more at 4x; these go a strip of rows at a time, their features being 16 times as many.
//
// What a network draws is not taken as it is. Where its image, reduced again, is not the game's, it made something up
// (it hardens soft shadows and lights): there the interpolated texture stays. No texel may leave the range of the 9
// game texels around it (no new outlines or specks). Then part of the difference is given back, so that colours and
// grain are the game's: in x4plus-anime all of it where the 9 texels are flat, for thin lines to stay regular. Last, the
// fine contrast is raised within the same range: what is given back would be as blurred as the game's texture.
#include "gpu/vk_texai.h"

#include <cstring>

// the weights: half floats, written by planetport/texture/importa.py
#if defined(__APPLE__)
#define WEIGHTS_SECTION ".const_data\n"
#define WEIGHTS_SYM(n) "_" n
#elif defined(_WIN32)
#define WEIGHTS_SECTION ".section .rdata,\"dr\"\n"
#define WEIGHTS_SYM(n) n
#else
#define WEIGHTS_SECTION ".section .rodata\n"
#define WEIGHTS_SYM(n) n
#endif
#define WEIGHTS(name, file)                                                                              \
    __asm__(WEIGHTS_SECTION ".balign 16\n.globl " WEIGHTS_SYM(#name) "\n" WEIGHTS_SYM(#name) ":\n.incbin \"" \
            REALESRGAN_DIR "/" file "\"\n.globl " WEIGHTS_SYM(#name "_end") "\n" WEIGHTS_SYM(#name "_end") ":\n.byte 0\n.text\n"); \
    extern "C" const unsigned char name[], name##_end[];
WEIGHTS(planetport_ai_light, "animevideov3_x4.bin")
WEIGHTS(planetport_ai_strong, "x4plus_anime.bin")

namespace gpu {
namespace {

const char *const kHead = R"(
layout(local_size_x = 8, local_size_y = 4, local_size_z = ZS) in;
layout(set = 0, binding = 0) uniform texture2D src;
layout(set = 0, binding = 1, rgba8) uniform writeonly image2D dst;
layout(std430, set = 0, binding = 2) buffer AUX { uint aux[]; };
layout(std430, set = 0, binding = 3) readonly buffer WB { uvec4 W[]; };
layout(std430, set = 0, binding = 4) buffer FI { uvec2 fi[]; };
layout(std430, set = 0, binding = 5) buffer FO { uvec2 fo[]; };
layout(push_constant) uniform AIP { uint sw, sh, wrap_s, wrap_t; int row; uint rows, plane, base; } P;

int ai_wrap(int v, int n, uint m) {
    if (m == 1u) { v %= n; return v < 0 ? v + n : v; }
    if (m == 2u) { const int p = 2 * n; v %= p; if (v < 0) v += p; return v >= n ? p - 1 - v : v; }
    return clamp(v, 0, n - 1);
}
ivec2 ai_at(ivec2 p) { return ivec2(ai_wrap(p.x, int(P.sw), P.wrap_s), ai_wrap(p.y, int(P.sh), P.wrap_t)); }
uint ai_texel(ivec2 p) { const ivec2 q = ai_at(p); return uint(q.y) * P.sw + uint(q.x); }
// a texel of a strip at 2x or 4x (n), 16 vec4s each
uint ai_strip(ivec2 p, int n) {
    const int w = int(P.sw) * n;
    return uint(clamp(p.y - P.row * n, 0, int(P.rows) * n - 1) * w + ai_wrap(p.x, w, P.wrap_s)) * 16u;
}
// the plane being done
vec3 ai_in(ivec2 p) {
    const vec4 c = texelFetch(src, ai_at(p), 0);
    return (P.plane & 3u) == 0u ? c.rgb : (P.plane & 3u) == 1u ? c.aaa : c.rrr;
}
vec4 ai_half4(uvec2 h) { return vec4(unpackHalf2x16(h.x), unpackHalf2x16(h.y)); }
uvec2 ai_pack4(vec4 v) { return uvec2(packHalf2x16(v.xy), packHalf2x16(v.zw)); }
)";

// a 3x3 convolution. FROM: what it reads (0 the texture, 1 features, 2 features enlarged 2x, 3 a 2x strip enlarged 2x, 4 a
// 4x strip); TO: what it writes (0 features from vec4 OFF on, 1 a strip, 2 the drawn 4x4 texels at once, 3 one of them);
// NV: vec4s an invocation computes; REST: what is added (1 a fifth, to the block's input; 2 also to the group's; 3 to the
// first features; 4 none, but they are the first ones)
const char *const kConv = R"(
void main() {
    if (gl_GlobalInvocationID.x >= P.sw * uint(SCALE) || gl_GlobalInvocationID.y >= P.rows * uint(SCALE)) return;
    const ivec2 e = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, P.row * SCALE);
    const uint g = gl_LocalInvocationID.z;
#if TO == 2
    const uvec4 o = uvec4(g, g + 4u, g + 8u, 0u);  // a row of the 4x4: red, green, blue
#else
    const uvec4 o = g * 4u + uvec4(0, 1, 2, 3);
#endif
    const uvec4 b = P.base + o * uint(STRIDE);
#define START(v, s, k) uvec4 w##v = W[k + uint(STRIDE) - 1u]; vec4 v = ai_half4(w##v.xy); const vec4 s = ai_half4(w##v.zw);
#define MUL(v, k) { const uvec4 p = W[k + at], q = W[k + at + 1u]; \
        v += ai_half4(p.xy) * x.x + ai_half4(p.zw) * x.y + ai_half4(q.xy) * x.z + ai_half4(q.zw) * x.w; }
#define SLOPE(v, s) v = mix(v, v * s, lessThan(v, vec4(0.0)));
    START(v0, s0, b.x)
#if NV > 1
    START(v1, s1, b.y)
    START(v2, s2, b.z)
#endif
#if NV > 3
    START(v3, s3, b.w)
#endif
    uint at = 0u;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const ivec2 t = e + ivec2(dx, dy);
#if FROM == 1
            const uint f = ai_texel(t) * uint(PER);
#elif FROM == 2
            const uint f = ai_texel(t >> 1) * uint(PER);
#elif FROM == 3
            const uint f = ai_strip(t >> 1, 2);
#elif FROM == 4
            const uint f = ai_strip(t, 4);
#endif
            for (uint i = 0u; i < uint(IN); i++, at += 2u) {
#if FROM == 0
                const vec4 x = vec4(ai_in(t), 0.0);
#else
                const vec4 x = ai_half4(fi[f + i]);
#endif
                MUL(v0, b.x)
#if NV > 1
                MUL(v1, b.y)
                MUL(v2, b.z)
#endif
#if NV > 3
                MUL(v3, b.w)
#endif
            }
        }
#if ACT
    SLOPE(v0, s0)
    SLOPE(v1, s1)
    SLOPE(v2, s2)
    SLOPE(v3, s3)
#endif
#if TO == 2
    const uint to = ai_texel(e) * uint(PER);
    const vec3 c = ai_in(e);
    vec4 t[3] = {v0 + c.r, v1 + c.g, v2 + c.b};
    if ((P.plane & 3u) != 0u) t[0] = t[1] = t[2] = (t[0] + t[1] + t[2]) / 3.0;
    uint r[4];
    for (int i = 0; i < 4; i++) r[i] = packUnorm4x8(vec4(t[0][i], t[1][i], t[2][i], 0.0));
    fo[to + g * 2u] = uvec2(r[0], r[1]);
    fo[to + g * 2u + 1u] = uvec2(r[2], r[3]);
#elif TO == 3
    // (the strip's own rows, not the ones around)
    if (gl_GlobalInvocationID.y < 4u || gl_GlobalInvocationID.y >= P.rows * 4u - 4u) return;
    if ((P.plane & 3u) != 0u) v0.rgb = vec3((v0.r + v0.g + v0.b) / 3.0);
    const uint i = uint((e.y & 3) * 4 + (e.x & 3));
    fo[ai_texel(e >> 2) * uint(PER) + (i >> 1)][i & 1u] = packUnorm4x8(vec4(v0.rgb, 0.0));
#else
#if TO == 1
    const uint to = ai_strip(e, SCALE);
#else
    const uint own = ai_texel(e), to = own * uint(PER) + uint(OFF);
#endif
#if REST == 1 || REST == 2
#define ADD(v, k) v = v * 0.2 + ai_half4(fi[own * uint(PER) + k]);
    ADD(v0, o.x) ADD(v1, o.y) ADD(v2, o.z) ADD(v3, o.w)
#endif
#define KEPT(k) uvec2(aux[(own * 32u + k) * 2u], aux[(own * 32u + k) * 2u + 1u])
#define KEEP(v, k) { const uvec2 h = ai_pack4(v); aux[(own * 32u + k) * 2u] = h.x; aux[(own * 32u + k) * 2u + 1u] = h.y; }
#if REST == 2
    v0 = v0 * 0.2 + ai_half4(KEPT(o.x));
    v1 = v1 * 0.2 + ai_half4(KEPT(o.y));
    v2 = v2 * 0.2 + ai_half4(KEPT(o.z));
    v3 = v3 * 0.2 + ai_half4(KEPT(o.w));
#endif
#if REST == 3
    v0 += ai_half4(KEPT(16u + o.x));
    v1 += ai_half4(KEPT(16u + o.y));
    v2 += ai_half4(KEPT(16u + o.z));
    v3 += ai_half4(KEPT(16u + o.w));
#endif
#if REST == 2 || REST == 4
    KEEP(v0, o.x) KEEP(v1, o.y) KEEP(v2, o.z) KEEP(v3, o.w)
#endif
#if REST == 4
    KEEP(v0, 16u + o.x) KEEP(v1, 16u + o.y) KEEP(v2, 16u + o.z) KEEP(v3, 16u + o.w)
#endif
    fo[to + o.x] = ai_pack4(v0);
    fo[to + o.y] = ai_pack4(v1);
    fo[to + o.z] = ai_pack4(v2);
    fo[to + o.w] = ai_pack4(v3);
#endif
}
)";

// after the network, a texel's first entries are: 0-7 its 4x4 texels, 8 what the step before left for this one
const char *const kFinish = R"(
vec3 ai_drawn(uint at, int i) { return unpackUnorm4x8(fi[at + uint(i >> 1)][i & 1]).rgb; }
// the bilinear weights of output texel i of the 4x4, and the first of the four source texels
vec2 ai_bilinear(ivec2 o, out ivec2 b) {
    const vec2 f = (vec2(o) + 0.5) * 0.25 - 0.5;
    b = ivec2(floor(f));
    return f - vec2(b);
}
void ai_finish(ivec2 e);
void main() {
    const ivec2 e = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, P.row);
    if (e.x < int(P.sw) && e.y < int(P.sh) && gl_GlobalInvocationID.y < P.rows) ai_finish(e);
}
)";

// how far each texel ended up from the game's
const char *const kError = R"(
void ai_finish(ivec2 e) {
    const uint at = ai_texel(e) * uint(PER);
    vec3 s = vec3(0.0);
    for (int i = 0; i < 16; i++) s += ai_drawn(at, i);
    const vec3 d = abs(s / 16.0 - ai_in(e));
    fi[at + 8u].x = floatBitsToUint(max(d.r, max(d.g, d.b)));
}
)";

// the mix with the interpolated texture. Masks and grey images, soft ones above all, are trusted less
const char *const kMix = R"(
vec4 cubic(float t) {  // (a = -0.75)
    const vec4 d = vec4(1.0 + t, t, 1.0 - t, 2.0 - t);
    const vec2 n = (1.25 * d.yz - 2.25) * d.yz * d.yz + 1.0;
    const vec2 f = ((-0.75 * d.xw + 3.75) * d.xw - 6.0) * d.xw + 3.0;
    return vec4(f.x, n.x, n.y, f.y);
}
void ai_finish(ivec2 e) {
    vec3 n[5][5];
    float d[5][5], b[3][3];
    for (int y = 0; y < 5; y++)
        for (int x = 0; x < 5; x++) {
            const ivec2 q = e + ivec2(x - 2, y - 2);
            n[y][x] = ai_in(q);
            d[y][x] = uintBitsToFloat(fi[ai_texel(q) * uint(PER) + 8u].x);
        }
    for (int y = 0; y < 3; y++)
        for (int x = 0; x < 3; x++) {
            b[y][x] = 0.0;
            vec3 l = n[y + 1][x + 1], h = l;
            for (int i = 0; i < 9; i++) {
                b[y][x] += d[y + i / 3][x + i % 3] / 9.0;
                l = min(l, n[y + i / 3][x + i % 3]), h = max(h, n[y + i / 3][x + i % 3]);
            }
            h -= l;
            // (in faint patterns a small error is already a wrong drawing)
            if ((P.plane & 3u) == 0u) b[y][x] /= clamp(2.0 * max(h.r, max(h.g, h.b)), 0.2, 1.0);
        }
    const vec2 trust = (P.plane & 3u) == 0u ? vec2(0.15, 0.35) : vec2(0.05, 0.15);
    vec3 lo = n[2][2], hi = n[2][2];  // the 9 game texels around this one
    for (int y = 1; y < 4; y++)
        for (int x = 1; x < 4; x++) lo = min(lo, n[y][x]), hi = max(hi, n[y][x]);
    const vec3 range = hi - lo;
    const uint at = ai_texel(e) * uint(PER);
    vec3 sum = vec3(0.0);
    uint r[16];
    for (int i = 0; i < 16; i++) {
        ivec2 q;
        const vec2 t = ai_bilinear(ivec2(i & 3, i >> 2), q);
        const float off = mix(mix(b[q.y + 1][q.x + 1], b[q.y + 1][q.x + 2], t.x), mix(b[q.y + 2][q.x + 1], b[q.y + 2][q.x + 2], t.x), t.y);
        const vec4 cx = cubic(t.x), cy = cubic(t.y);
        vec3 c = vec3(0.0);
        for (int y = 0; y < 4; y++)
            for (int x = 0; x < 4; x++) c += n[q.y + 1 + y][q.x + 1 + x] * cx[x] * cy[y];
        c = mix(ai_drawn(at, i), clamp(c, 0.0, 1.0), smoothstep(trust.x, trust.y, off));
        c = clamp(c, lo, hi);
        sum += c;
        r[i] = packUnorm4x8(vec4(c, 0.0));
    }
    for (int i = 0; i < 8; i++) fo[at + uint(i)] = uvec2(r[i * 2], r[i * 2 + 1]);
    fo[at + 8u] = ai_pack4(vec4(ai_in(e) - sum / 16.0, max(range.r, max(range.g, range.b))));
}
)";

// the correction that brings its average back towards the game's
const char *const kBack = R"(
void ai_finish(ivec2 e) {
    vec4 n[3][3];  // what is missing, and the contrast there
    for (int y = 0; y < 3; y++)
        for (int x = 0; x < 3; x++) n[y][x] = ai_half4(fi[ai_texel(e + ivec2(x - 1, y - 1)) * uint(PER) + 8u]);
    const uint at = ai_texel(e);
    const vec4 own = texelFetch(src, e, 0);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 16; i++) {
        ivec2 q;
        const vec2 t = ai_bilinear(ivec2(i & 3, i >> 2), q);
        const vec4 left = mix(mix(n[q.y + 1][q.x + 1], n[q.y + 1][q.x + 2], t.x), mix(n[q.y + 2][q.x + 1], n[q.y + 2][q.x + 2], t.x), t.y);
        const vec3 c = clamp(ai_drawn(at * uint(PER), i) + mix(GIVE_FLAT, GIVE_BACK, smoothstep(0.12, 0.35, left.a)) * left.rgb,
                             0.0, 1.0);
        vec4 r = (P.plane & 4u) != 0u ? own : unpackUnorm4x8(aux[at * 16u + uint(i)]);
        if ((P.plane & 3u) == 1u) r.a = c.r;
        else r.rgb = c;
        aux[at * 16u + uint(i)] = packUnorm4x8(r);
        sum += c;
    }
    fo[at * uint(PER) + 8u] = ai_pack4(vec4(sum / 16.0, 0.0));
}
)";

// the fine contrast. The networks wipe the grain of a surface (grass, rust, metal) and what was given back came from the
// game's texels interpolated, as blurred as without a network: the picture's difference from its own blur is raised,
// between the darkest and the lightest of the 9 game texels around, so without halos. Not in masks, shadows and grey
// images, which have to stay soft
const char *const kCrisp = R"(
void ai_finish(ivec2 e) {
    if ((P.plane & 3u) != 0u) return;
    vec3 n[5][5], m[3][3], l[3][3], h[3][3];
    for (int y = 0; y < 5; y++)
        for (int x = 0; x < 5; x++) n[y][x] = ai_in(e + ivec2(x - 2, y - 2));
    for (int y = 0; y < 3; y++)
        for (int x = 0; x < 3; x++) {
            m[y][x] = ai_half4(fi[ai_texel(e + ivec2(x - 1, y - 1)) * uint(PER) + 8u]).rgb;
            l[y][x] = h[y][x] = n[y][x];
            for (int i = 1; i < 9; i++) l[y][x] = min(l[y][x], n[y + i / 3][x + i % 3]), h[y][x] = max(h[y][x], n[y + i / 3][x + i % 3]);
        }
    const uint at = ai_texel(e) * 16u;
#define AI_MIX(v) mix(mix(v[q.y + 1][q.x + 1], v[q.y + 1][q.x + 2], t.x), mix(v[q.y + 2][q.x + 1], v[q.y + 2][q.x + 2], t.x), t.y)
    for (int i = 0; i < 16; i++) {
        ivec2 q;
        const vec2 t = ai_bilinear(ivec2(i & 3, i >> 2), q);
        vec4 r = unpackUnorm4x8(aux[at + uint(i)]);
        r.rgb = clamp(r.rgb + float(CRISP) * (r.rgb - AI_MIX(m)), min(AI_MIX(l), r.rgb), max(AI_MIX(h), r.rgb));
        aux[at + uint(i)] = packUnorm4x8(r);
    }
}
)";

// the result into the image, 4x or 2x. On the way its edges get steeper: twice, each texel goes towards the darkest or
// the lightest of the 9 around it, whichever is nearer, the more the closer it already is. Only colours that are there,
// so no halos and no new detail; nothing where the 9 are alike, nor in what is grey (masks and shadows stay soft)
const char *const kStore = R"(
vec3 ai_e[8][8];
void ai_steeper(int from, int to) {
    vec3 r[8][8];
    for (int y = from; y < to; y++)
        for (int x = from; x < to; x++) {
            const vec3 Y = vec3(0.299, 0.587, 0.114);
            vec3 l = ai_e[y][x], h = l;
            for (int i = 0; i < 9; i++) {
                const vec3 c = ai_e[y - 1 + i / 3][x - 1 + i % 3];
                if (dot(c, Y) < dot(l, Y)) l = c;
                if (dot(c, Y) > dot(h, Y)) h = c;
            }
            const float a = dot(l, Y), b = dot(h, Y), t = clamp((2.0 * dot(ai_e[y][x], Y) - a - b) / max(b - a, 1e-4), -1.0, 1.0);
            r[y][x] = mix(ai_e[y][x], t < 0.0 ? l : h, abs(t) * smoothstep(4.0 / 255.0, 16.0 / 255.0, b - a));
        }
    for (int y = from; y < to; y++)
        for (int x = from; x < to; x++) ai_e[y][x] = r[y][x];
}
void ai_finish(ivec2 e) {
    const uint at = ai_texel(e) * 16u;
    bool grey = true;
    for (int i = 0; i < 9; i++) {
        const vec3 c = ai_in(e + ivec2(i % 3 - 1, i / 3 - 1));
        grey = grey && c.r == c.g && c.g == c.b;
    }
    if (!grey) {
        for (int i = 0; i < 64; i++) {
            const ivec2 o = e * 4 + ivec2(i & 7, i >> 3) - 2;
            const ivec2 p = ivec2(ai_wrap(o.x, int(P.sw) * 4, P.wrap_s), ai_wrap(o.y, int(P.sh) * 4, P.wrap_t));
            ai_e[i >> 3][i & 7] = unpackUnorm4x8(aux[ai_texel(p >> 2) * 16u + uint((p.y & 3) * 4 + (p.x & 3))]).rgb;
        }
        ai_steeper(1, 7);
        ai_steeper(2, 6);
    }
    vec4 r[16];
    for (int i = 0; i < 16; i++) {
        r[i] = unpackUnorm4x8(aux[at + uint(i)]);
        if (!grey) r[i].rgb = ai_e[(i >> 2) + 2][(i & 3) + 2];
    }
    if (P.base == 4u) {
        for (int i = 0; i < 16; i++) imageStore(dst, e * 4 + ivec2(i & 3, i >> 2), r[i]);
        return;
    }
    for (int i = 0; i < 4; i++) {
        const int k = (i >> 1) * 8 + (i & 1) * 2;
        imageStore(dst, e * 2 + ivec2(i & 1, i >> 1), 0.25 * (r[k] + r[k + 1] + r[k + 4] + r[k + 5]));
    }
}
)";

struct Conv {
    u32 in, out;  // channels
    int from, to, off, act, rest;
};

struct Builder {
    VkAiNet net;
    u32 per = 16;  // vec4s of a texel in the feature buffers
    double give_back = 0.5, give_flat = 1.0;  // of the difference, on edges and on flat areas
    const unsigned char *data = nullptr, *end = nullptr;

    std::string define(const char *name, double v) {
        char s[64];
        snprintf(s, sizeof s, "#define %s %g\n", name, v);
        return s;
    }
    u32 shader(const std::string &defines, const std::string &body) {
        const std::string s = "#version 450\n#extension GL_EXT_samplerless_texture_functions : require\n" + defines +
                              define("PER", per) + define("GIVE_BACK", give_back) +
                              define("GIVE_FLAT", give_flat) + define("CRISP", 1.5) + kHead + body;
        for (u32 i = 0; i < net.shaders.size(); i++)
            if (net.shaders[i] == s) return i;
        net.shaders.push_back(s);
        return (u32)net.shaders.size() - 1;
    }
    u16 half() {
        if (data + 2 > end) {
            data = end + 1;  // (short: noticed at the end)
            return 0;
        }
        const u16 v = (u16)(data[0] | data[1] << 8);
        data += 2;
        return v;
    }
    // the next convolution of the file. slopes: they are in the file, else a fifth
    void conv(const Conv &c, VkAiBuf in, VkAiBuf out, u32 scale, bool slopes) {
        const u32 iv = (c.in + 3) / 4, ov = (c.out + 3) / 4, stride = 9 * iv * 2 + 1;
        const u32 nv = c.to == 2 ? 3 : ov == 1 ? 1 : 4;
        VkAiPass p;
        p.shader = shader(define("ZS", nv == 1 ? 1 : c.to == 2 ? 4 : ov / 4) + define("SCALE", scale) + define("IN", iv) + define("STRIDE", stride) +
                              define("FROM", c.from) + define("TO", c.to) + define("OFF", c.off) + define("ACT", c.act) + define("NV", nv) +
                              define("REST", c.rest),
                          kConv);
        p.aux = c.rest > 1 ? kVkAiSkip : kVkAiResult;
        p.in = in;
        p.out = out;
        p.scale = scale;
        p.strip = scale > 1;
        p.base = (u32)(net.weights.size() / 4);
        p.cost = 9.0 * c.in * c.out * scale * scale;
        net.passes.push_back(p);
        const size_t base = net.weights.size() * 2;
        net.weights.resize(net.weights.size() + (size_t)ov * stride * 4);
        const auto put = [&](size_t at, u16 v) { net.weights[at / 2] |= (u32)v << (at & 1 ? 16 : 0); };
        for (u32 o = 0; o < c.out; o++)
            for (u32 i = 0; i < c.in; i++)
                for (u32 t = 0; t < 9; t++) put(base + (size_t)(o / 4) * stride * 8 + (t * iv + i / 4) * 16 + (i % 4) * 4 + o % 4, half());
        for (u32 o = 0; o < c.out; o++) put(base + (size_t)(o / 4 + 1) * stride * 8 - 8 + o % 4, half());
        for (u32 o = 0; o < c.out && c.act; o++) put(base + (size_t)(o / 4 + 1) * stride * 8 - 4 + o % 4, slopes ? half() : 0x3266);
    }
    void finish(VkAiBuf drawn, VkAiBuf other) {
        const auto add = [&](const char *body, VkAiBuf in, VkAiBuf out) {
            VkAiPass p;
            p.shader = shader(define("ZS", 1), std::string(kFinish) + body);
            p.in = in;
            p.out = out;
            p.cost = 3000;
            net.passes.push_back(p);
        };
        add(kError, drawn, other);
        add(kMix, drawn, other);
        add(kBack, other, drawn);
        add(kCrisp, drawn, other);
        shader(define("ZS", 1), std::string(kFinish) + kStore);
        net.bytes[kVkAiResult] = 64;
        net.bytes[kVkAiFeatA] = net.bytes[kVkAiFeatB] = per * 8;
        if (data != end) net.weights.clear();
    }
};
VkAiBuf other(VkAiBuf b) { return b == kVkAiFeatA ? kVkAiFeatB : kVkAiFeatA; }

}  // namespace

VkAiNet vk_ai_net(bool strong) {
    Builder b;
    if (!strong) {
        b.net.name = "animevideov3";
        b.give_back = b.give_flat = 0.25;
        b.data = planetport_ai_light;
        b.end = planetport_ai_light_end;
        VkAiBuf at = kVkAiFeatA;
        b.conv({3, 64, 0, 0, 0, 1, 0}, other(at), at, 1, true);
        for (int i = 0; i < 16; i++, at = other(at)) b.conv({64, 64, 1, 0, 0, 1, 0}, at, other(at), 1, true);
        b.conv({64, 48, 1, 2, 0, 0, 0}, at, other(at), 1, true);
        b.finish(other(at), at);
        return std::move(b.net);
    }
    b.net.name = "x4plus-anime";
    b.data = planetport_ai_strong;
    b.end = planetport_ai_strong_end;
    // a texel's features: the dense block's input (16 vec4s), then what its first four convolutions add (8 each)
    b.per = 48;
    VkAiBuf at = kVkAiFeatA;
    b.conv({3, 64, 0, 0, 0, 0, 4}, other(at), at, 1, false);
    for (int block = 0; block < 18; block++, at = other(at)) {
        for (int i = 0; i < 4; i++) b.conv({64u + 32u * i, 32, 1, 0, 16 + 8 * i, 1, 0}, at, at, 1, false);
        b.conv({192, 64, 1, 0, 0, 0, block % 3 == 2 ? 2 : 1}, at, other(at), 1, false);
    }
    b.conv({64, 64, 1, 0, 0, 0, 3}, at, other(at), 1, false);
    at = other(at);
    b.conv({64, 64, 2, 1, 0, 1, 0}, at, kVkAiStrip1, 2, false);
    b.conv({64, 64, 3, 1, 0, 1, 0}, kVkAiStrip1, kVkAiStrip2, 4, false);
    b.conv({64, 64, 4, 1, 0, 1, 0}, kVkAiStrip2, kVkAiStrip3, 4, false);
    b.conv({64, 3, 4, 3, 0, 0, 0}, kVkAiStrip3, other(at), 4, false);
    b.finish(other(at), at);
    b.net.bytes[kVkAiSkip] = 256;
    b.net.bytes[kVkAiStrip1] = 4 * 128;
    b.net.bytes[kVkAiStrip2] = b.net.bytes[kVkAiStrip3] = 16 * 128;
    return std::move(b.net);
}

}  // namespace gpu
