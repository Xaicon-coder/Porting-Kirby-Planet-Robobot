// Compute shaders of the image network (vk_texai.h). The network is an SRVGGNetCompact: 18 3x3 convolutions of 64
// channels, a PReLU after each but the last, whose 48 outputs are the 4x4 texels of each source texel, added to it.
//
// What the network draws is not taken as it is. Where its image, reduced again, is not the game's, it made something
// up (it hardens soft shadows and lights): there the interpolated texture stays. Elsewhere part of the difference is
// given back, so that colours and grain are the game's.
#include "gpu/vk_texai.h"

#include <cstring>

#include "../third_party/realesrgan/animevideov3_x4.h"

namespace gpu {
namespace {

constexpr u32 kMid = 16;  // vec4s
constexpr u32 conv_in(u32 l) { return l ? kMid * 4 : 3; }
constexpr u32 conv_out(u32 l) { return l + 1 < kVkAiConvs ? kMid * 4 : 48; }
constexpr u32 vec4s(u32 n) { return (n + 3) / 4; }
// uvec4s of an output vec4: two for each tap and input vec4 (a mat4 of half floats), one with its biases and slopes
constexpr u32 out_stride(u32 l) { return 9 * vec4s(conv_in(l)) * 2 + 1; }

const char *const kHead = R"(#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x = 8, local_size_y = 4, local_size_z = ZS) in;
layout(set = 0, binding = 0) uniform texture2D src;
layout(set = 0, binding = 1, rgba8) uniform writeonly image2D dst;
layout(std430, set = 0, binding = 2) buffer RB { uint res[]; };
layout(std430, set = 0, binding = 3) readonly buffer WB { uvec4 W[]; };
layout(std430, set = 0, binding = 4) buffer FI { uvec2 fi[]; };
layout(std430, set = 0, binding = 5) buffer FO { uvec2 fo[]; };
layout(push_constant) uniform AIP { uint sw, sh, wrap_s, wrap_t, row, rows, plane, base; } P;

int ai_wrap(int v, int n, uint m) {
    if (m == 1u) { v %= n; return v < 0 ? v + n : v; }
    if (m == 2u) { const int p = 2 * n; v %= p; if (v < 0) v += p; return v >= n ? p - 1 - v : v; }
    return clamp(v, 0, n - 1);
}
ivec2 ai_at(ivec2 p) { return ivec2(ai_wrap(p.x, int(P.sw), P.wrap_s), ai_wrap(p.y, int(P.sh), P.wrap_t)); }
uint ai_index(ivec2 p) { const ivec2 q = ai_at(p); return (uint(q.y) * P.sw + uint(q.x)) * 16u; }
// the plane being done
vec3 ai_in(ivec2 p) {
    const vec4 c = texelFetch(src, ai_at(p), 0);
    return (P.plane & 3u) == 0u ? c.rgb : (P.plane & 3u) == 1u ? c.aaa : c.rrr;
}
)";

const char *const kConv = R"(
void main() {
    const ivec2 e = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, P.row);
    if (e.x >= int(P.sw) || e.y >= int(P.sh) || gl_GlobalInvocationID.y >= P.rows) return;
    const uint g = gl_LocalInvocationID.z;
#if LAST
    const uvec4 o = uvec4(g, g + 4u, g + 8u, 0u);  // a row of the 4x4: red, green, blue
#else
    const uvec4 o = g * 4u + uvec4(0, 1, 2, 3);
#endif
    const uvec4 b = P.base + o * uint(STRIDE);
    uvec4 w = W[b.x + uint(STRIDE) - 1u];
    vec4 v0 = vec4(unpackHalf2x16(w.x), unpackHalf2x16(w.y)), s0 = vec4(unpackHalf2x16(w.z), unpackHalf2x16(w.w));
    w = W[b.y + uint(STRIDE) - 1u];
    vec4 v1 = vec4(unpackHalf2x16(w.x), unpackHalf2x16(w.y)), s1 = vec4(unpackHalf2x16(w.z), unpackHalf2x16(w.w));
    w = W[b.z + uint(STRIDE) - 1u];
    vec4 v2 = vec4(unpackHalf2x16(w.x), unpackHalf2x16(w.y)), s2 = vec4(unpackHalf2x16(w.z), unpackHalf2x16(w.w));
#if !LAST
    w = W[b.w + uint(STRIDE) - 1u];
    vec4 v3 = vec4(unpackHalf2x16(w.x), unpackHalf2x16(w.y)), s3 = vec4(unpackHalf2x16(w.z), unpackHalf2x16(w.w));
#endif
    uint at = 0u;
#define MUL(v, k) { const uvec4 p = W[k + at], q = W[k + at + 1u]; \
        v += vec4(unpackHalf2x16(p.x), unpackHalf2x16(p.y)) * x.x + vec4(unpackHalf2x16(p.z), unpackHalf2x16(p.w)) * x.y + \
             vec4(unpackHalf2x16(q.x), unpackHalf2x16(q.y)) * x.z + vec4(unpackHalf2x16(q.z), unpackHalf2x16(q.w)) * x.w; }
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
#if !FIRST
            const uint f = ai_index(e + ivec2(dx, dy));
#endif
            for (uint i = 0u; i < uint(IN); i++, at += 2u) {
#if FIRST
                const vec4 x = vec4(ai_in(e + ivec2(dx, dy)), 0.0);
#else
                const uvec2 h = fi[f + i];
                const vec4 x = vec4(unpackHalf2x16(h.x), unpackHalf2x16(h.y));
#endif
                MUL(v0, b.x)
                MUL(v1, b.y)
                MUL(v2, b.z)
#if !LAST
                MUL(v3, b.w)
#endif
            }
        }
    const uint to = ai_index(e);
#if LAST
    const vec3 c = ai_in(e);
    vec4 t[3] = {v0 + c.r, v1 + c.g, v2 + c.b};
    if ((P.plane & 3u) != 0u) t[0] = t[1] = t[2] = (t[0] + t[1] + t[2]) / 3.0;
    uint r[4];
    for (int i = 0; i < 4; i++) r[i] = packUnorm4x8(vec4(t[0][i], t[1][i], t[2][i], 0.0));
    fo[to + g * 2u] = uvec2(r[0], r[1]);
    fo[to + g * 2u + 1u] = uvec2(r[2], r[3]);
#else
    v0 = mix(v0, v0 * s0, lessThan(v0, vec4(0.0)));
    v1 = mix(v1, v1 * s1, lessThan(v1, vec4(0.0)));
    v2 = mix(v2, v2 * s2, lessThan(v2, vec4(0.0)));
    v3 = mix(v3, v3 * s3, lessThan(v3, vec4(0.0)));
    fo[to + o.x] = uvec2(packHalf2x16(v0.xy), packHalf2x16(v0.zw));
    fo[to + o.y] = uvec2(packHalf2x16(v1.xy), packHalf2x16(v1.zw));
    fo[to + o.z] = uvec2(packHalf2x16(v2.xy), packHalf2x16(v2.zw));
    fo[to + o.w] = uvec2(packHalf2x16(v3.xy), packHalf2x16(v3.zw));
#endif
}
)";

// after the last convolution a texel's 16 entries are: 0-7 its 4x4 texels, 8 what the step before left for this one
const char *const kFinishHead = R"(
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

const char *const kError = R"(
void ai_finish(ivec2 e) {
    const uint at = ai_index(e);
    vec3 s = vec3(0.0);
    for (int i = 0; i < 16; i++) s += ai_drawn(at, i);
    const vec3 d = abs(s / 16.0 - ai_in(e));
    fi[at + 8u].x = floatBitsToUint(max(d.r, max(d.g, d.b)));
}
)";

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
            d[y][x] = uintBitsToFloat(fi[ai_index(q) + 8u].x);
        }
    for (int y = 0; y < 3; y++)
        for (int x = 0; x < 3; x++) {
            b[y][x] = 0.0;
            for (int i = 0; i < 9; i++) b[y][x] += d[y + i / 3][x + i % 3] / 9.0;
        }
    const uint at = ai_index(e);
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
        c = mix(ai_drawn(at, i), clamp(c, 0.0, 1.0), smoothstep(0.08, 0.2, off));
        sum += c;
        r[i] = packUnorm4x8(vec4(c, 0.0));
    }
    for (int i = 0; i < 8; i++) fo[at + uint(i)] = uvec2(r[i * 2], r[i * 2 + 1]);
    const vec3 left = ai_in(e) - sum / 16.0;
    fo[at + 8u] = uvec2(packHalf2x16(left.rg), packHalf2x16(vec2(left.b, 0.0)));
}
)";

const char *const kBack = R"(
void ai_finish(ivec2 e) {
    vec3 n[3][3];
    for (int y = 0; y < 3; y++)
        for (int x = 0; x < 3; x++) {
            const uvec2 h = fi[ai_index(e + ivec2(x - 1, y - 1)) + 8u];
            n[y][x] = vec3(unpackHalf2x16(h.x), unpackHalf2x16(h.y).x);
        }
    const uint at = ai_index(e);
    const vec4 own = texelFetch(src, e, 0);
    for (int i = 0; i < 16; i++) {
        ivec2 q;
        const vec2 t = ai_bilinear(ivec2(i & 3, i >> 2), q);
        const vec3 left = mix(mix(n[q.y + 1][q.x + 1], n[q.y + 1][q.x + 2], t.x), mix(n[q.y + 2][q.x + 1], n[q.y + 2][q.x + 2], t.x), t.y);
        const vec3 c = clamp(ai_drawn(at, i) + 0.25 * left, 0.0, 1.0);
        vec4 r = (P.plane & 4u) != 0u ? own : unpackUnorm4x8(res[at + uint(i)]);
        if ((P.plane & 3u) == 1u) r.a = c.r;
        else r.rgb = c;
        res[at + uint(i)] = packUnorm4x8(r);
    }
}
)";

const char *const kStore = R"(
void ai_finish(ivec2 e) {
    const uint at = ai_index(e);
    if (P.base == 4u) {
        for (int i = 0; i < 16; i++) imageStore(dst, e * 4 + ivec2(i & 3, i >> 2), unpackUnorm4x8(res[at + uint(i)]));
        return;
    }
    for (int i = 0; i < 4; i++) {
        const uint k = at + uint((i >> 1) * 8 + (i & 1) * 2);
        imageStore(dst, e * 2 + ivec2(i & 1, i >> 1), 0.25 * (unpackUnorm4x8(res[k]) + unpackUnorm4x8(res[k + 1u]) +
                                                              unpackUnorm4x8(res[k + 4u]) + unpackUnorm4x8(res[k + 5u])));
    }
}
)";

}  // namespace

std::string vk_texai_glsl(VkAiStep k) {
    const bool conv = k <= kVkAiLast;
    const u32 l = k == kVkAiFirst ? 0 : k == kVkAiHidden ? 1 : kVkAiConvs - 1;
    std::string src = kHead;
    src.insert(src.find("layout("), std::string("#define ZS ") + (conv ? "4" : "1") + "\n#define FIRST " + (k == kVkAiFirst ? "1" : "0") +
                                        "\n#define LAST " + (k == kVkAiLast ? "1" : "0") + "\n#define IN " + std::to_string(vec4s(conv_in(l))) +
                                        "\n#define STRIDE " + std::to_string(out_stride(l)) + "\n");
    if (conv) return src + kConv;
    return src + kFinishHead + (k == kVkAiError ? kError : k == kVkAiMix ? kMix : k == kVkAiBack ? kBack : kStore);
}

u32 vk_texai_offset(u32 conv) {
    u32 at = 0;
    for (u32 l = 0; l < conv; l++) at += vec4s(conv_out(l)) * out_stride(l);
    return at;
}

// stored in the order of the convolutions (output, input, row, column), then their biases and slopes
std::vector<u32> vk_texai_weights() {
    static const char digits[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&()*+-;<=>?@^_`{|}~";
    u8 value[256] = {};
    for (u32 i = 0; i < 85; i++) value[(u8)digits[i]] = (u8)i;
    std::vector<u16> h(kAnimeVideoCount + 1);
    const size_t len = sizeof kAnimeVideoB85 - 1;
    size_t n = 0;
    for (size_t i = 0; i < len; i += 5) {  // (five digits, four bytes; a short last group is one half)
        u32 v = 0;
        for (size_t j = 0; j < 5; j++) v = v * 85 + (i + j < len ? value[(u8)kAnimeVideoB85[i + j]] : 84);
        for (int j = 0; j < 2 && n < kAnimeVideoCount; j++, n++) {
            const u32 b = v >> (j ? 0 : 16);
            h[n] = (u16)((b >> 8 & 255) | (b & 255) << 8);
        }
    }
    std::vector<u32> w((size_t)vk_texai_offset(kVkAiConvs) * 4);
    const auto put = [&](size_t half, u16 v) { w[half / 2] |= (u32)v << (half & 1 ? 16 : 0); };
    size_t from = 0;
    for (u32 l = 0; l < kVkAiConvs; l++) {
        const u32 in = conv_in(l), out = conv_out(l);
        const size_t base = (size_t)vk_texai_offset(l) * 8;
        for (u32 o = 0; o < out; o++)
            for (u32 i = 0; i < in; i++)
                for (u32 t = 0; t < 9; t++)
                    put(base + (size_t)(o / 4) * out_stride(l) * 8 + (t * vec4s(in) + i / 4) * 16 + (i % 4) * 4 + o % 4, h[from++]);
        for (u32 s = 0; s < (l + 1 < kVkAiConvs ? 2u : 1u); s++)
            for (u32 o = 0; o < out; o++) put(base + (size_t)(o / 4 + 1) * out_stride(l) * 8 - 8 + s * 4 + o % 4, h[from++]);
    }
    if (from != kAnimeVideoCount) w.clear();
    return w;
}

}  // namespace gpu
