// Lettering network of the Vulkan backend. It is ours: planetport/texture/ draws the characters it learns from (free
// fonts, reduced as 3DS textures are) and writes vk_texnet_weights.h. Nothing in it comes from a game.
//
// A 5x5 convolution, two 3x3 ones and a last 3x3 one that gives the 4x4 output texels of each source texel, added to the
// bilinear interpolation. Luminance and coverage go through it separately (fonts with an outline have both). It reads 5
// texels around, less than the 8 of a partial update's margin.
#include "gpu/vk_texnet.h"

#include "gpu/vk_texnet_weights.h"

namespace gpu {
namespace {

static_assert(kVkNetFeatureBytes == 2 * kLettersMid * 8);
u32 layer_in(u32 l) { return l ? kLettersMid : 1; }  // (vec4s; the input is one number, in a vec4)
u32 layer_out(u32 l) { return l + 1 < kVkNetLayers ? kLettersMid : 4; }
u32 layer_taps(u32 l) { return (2 * kVkNetRadius[l] + 1) * (2 * kVkNetRadius[l] + 1); }

const char *const kNetHead = R"(#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform texture2D src;
layout(set = 0, binding = 1, rgba8) uniform writeonly image2D dst;
layout(std430, set = 0, binding = 2) readonly buffer RC { uvec4 rc[]; };
layout(std430, set = 0, binding = 3) readonly buffer WB { vec4 W[]; };
layout(std430, set = 0, binding = 4) readonly buffer FI { uvec2 fi[]; };
layout(std430, set = 0, binding = 5) writeonly buffer FO { uvec2 fo[]; };
layout(push_constant) uniform TFP { uint sw, sh, dw, dh, wrap_s, wrap_t, factor, base; } P;

int tn_wrap(int v, int n, uint m) {
    if (m == 1u) { v %= n; return v < 0 ? v + n : v; }
    if (m == 2u) { const int p = 2 * n; v %= p; if (v < 0) v += p; return v >= n ? p - 1 - v : v; }
    return clamp(v, 0, n - 1);
}
ivec2 tn_at(ivec2 p) { return ivec2(tn_wrap(p.x, int(P.sw), P.wrap_s), tn_wrap(p.y, int(P.sh), P.wrap_t)); }
// the two planes: luminance, coverage
vec2 tn_in(ivec2 p) { return texelFetch(src, tn_at(p), 0).ra; }
uint tn_index(ivec2 p, uint plane) { const ivec2 q = tn_at(p); return ((uint(q.y) * P.sw + uint(q.x)) * 2u + plane) * uint(MID); }
)";

// one layer: v[] <- weights * inputs, for one texel and plane
const char *const kNetBody = R"(
vec4 v[OUT];
void tn_layer(ivec2 e, uint plane) {
    vec4 x[IN];
    for (int o = 0; o < OUT; o++) v[o] = W[P.base + uint(OUT * TAPS * IN * 4 + o)];
    int t = 0;
    for (int dy = -RADIUS; dy <= RADIUS; dy++)
        for (int dx = -RADIUS; dx <= RADIUS; dx++, t++) {
#if FIRST
            x[0] = vec4(tn_in(e + ivec2(dx, dy))[plane] - 0.5, 0.0, 0.0, 0.0);
#else
            const uint at = tn_index(e + ivec2(dx, dy), plane);
            for (int i = 0; i < IN; i++) {
                const uvec2 h = fi[at + uint(i)];
                x[i] = vec4(unpackHalf2x16(h.x), unpackHalf2x16(h.y));
            }
#endif
            uint w = P.base + uint(t * IN * 4);
            for (int o = 0; o < OUT; o++, w += uint(TAPS * IN * 4))
                for (int i = 0; i < IN; i++) {
                    const uint q = w + uint(i * 4);
                    v[o] += W[q] * x[i].x + W[q + 1u] * x[i].y + W[q + 2u] * x[i].z + W[q + 3u] * x[i].w;
                }
        }
}
)";

const char *const kNetHidden = R"(
void main() {
    const uvec4 r = rc[gl_GlobalInvocationID.z];
    if (gl_GlobalInvocationID.x >= r.z || gl_GlobalInvocationID.y >= r.w) return;
    const ivec2 e = ivec2(r.xy + gl_GlobalInvocationID.xy);
    if (e.x >= int(P.sw) || e.y >= int(P.sh)) return;
    for (uint p = 0u; p < 2u; p++) {
        tn_layer(e, p);
        const uint at = tn_index(e, p);
        for (int o = 0; o < OUT; o++) {
            const vec4 h = mix(v[o], v[o] * 0.125, lessThan(v[o], vec4(0.0)));
            fo[at + uint(o)] = uvec2(packHalf2x16(h.xy), packHalf2x16(h.zw));
        }
    }
}
)";

const char *const kNetLast = R"(
vec2 n[3][3], res[16];
// output texel (x, y) of the 4x4: the network's correction of the interpolated texels, none where all is flat
vec2 tn_out(int x, int y, vec2 k) {
    const vec2 f = (vec2(x, y) + 0.5) * 0.25 - 0.5;
    const ivec2 b = ivec2(floor(f));
    const vec2 t = f - vec2(b);
    const vec2 c = mix(mix(n[b.y + 1][b.x + 1], n[b.y + 1][b.x + 2], t.x), mix(n[b.y + 2][b.x + 1], n[b.y + 2][b.x + 2], t.x), t.y);
    return clamp(c + res[y * 4 + x] * k, 0.0, 1.0);
}
void main() {
    const uvec4 r = rc[gl_GlobalInvocationID.z];
    if (gl_GlobalInvocationID.x >= r.z || gl_GlobalInvocationID.y >= r.w) return;
    const ivec2 e = ivec2(r.xy + gl_GlobalInvocationID.xy);
    if (e.x >= int(P.sw) || e.y >= int(P.sh)) return;
    for (uint p = 0u; p < 2u; p++) {
        tn_layer(e, p);
        for (int i = 0; i < 16; i++) res[i][p] = v[i / 4][i & 3];
    }
    vec2 lo = vec2(1.0), hi = vec2(0.0);
    for (int y = 0; y < 3; y++)
        for (int x = 0; x < 3; x++) {
            n[y][x] = tn_in(e + ivec2(x - 1, y - 1));
            lo = min(lo, n[y][x]);
            hi = max(hi, n[y][x]);
        }
    const vec2 k = smoothstep(vec2(0.0), vec2(0.03), hi - lo);
    const int by = P.factor == 4u ? 1 : 2;
    for (int y = 0; y < 4; y += by)
        for (int x = 0; x < 4; x += by) {
            vec2 o = tn_out(x, y, k);
            if (by == 2) o = 0.25 * (o + tn_out(x + 1, y, k) + tn_out(x, y + 1, k) + tn_out(x + 1, y + 1, k));
            imageStore(dst, e * int(P.factor) + ivec2(x, y) / by, o.rrrg);
        }
}
)";

}  // namespace

std::string vk_texnet_glsl(u32 layer) {
    std::string src = kNetHead;
    const std::string def = "#define MID " + std::to_string(kLettersMid) + "\n#define IN " + std::to_string(layer_in(layer)) +
                            "\n#define OUT " + std::to_string(layer_out(layer)) + "\n#define RADIUS " +
                            std::to_string(kVkNetRadius[layer]) + "\n#define TAPS " + std::to_string(layer_taps(layer)) +
                            "\n#define FIRST " + (layer ? "0" : "1") + "\n";
    src.insert(src.find("layout("), def);
    return src + kNetBody + (layer + 1 < kVkNetLayers ? kNetHidden : kNetLast);
}

u32 vk_texnet_offset(u32 layer) {
    u32 at = 0;
    for (u32 l = 0; l < layer; l++) at += layer_out(l) * (layer_taps(l) * layer_in(l) * 4 + 1);
    return at;
}

// stored as bytes, with a scale for each output (then the layer's biases)
std::vector<float> vk_texnet_weights() {
    std::vector<float> w;
    const signed char *q = kLettersW;
    const float *scale = kLettersScale;
    for (u32 l = 0; l < kVkNetLayers; l++) {
        const u32 out = layer_out(l), per = layer_taps(l) * layer_in(l) * 4;
        for (u32 o = 0; o < out; o++, scale += 4)
            for (u32 i = 0; i < per; i++)
                for (u32 c = 0; c < 4; c++) w.push_back((float)*q++ * scale[c]);
        for (u32 o = 0; o < out * 4; o++) w.push_back(*scale++);
    }
    return w;
}

}  // namespace gpu
