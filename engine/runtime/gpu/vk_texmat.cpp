// Material maps (vk_texmat.h).
//
// What the game itself says comes first. Its artists painted how much each part shines into the alpha of the lit
// textures (pipes, plates, rivets and stone bright, grass and soil black): that is the roughness, and with the colour it
// tells the materials apart. Such an alpha is mostly in between; one that cuts a shape out is almost only 0 or 255.
//
// Relief is a guess: the brightness, less its own blur, taken as height. The blur takes out the light and the shadows
// painted over the surface, which are wider than its grain; slopes have a limit, for the outlines not to become walls.
#include "gpu/vk_texmat.h"

#include <algorithm>
#include <cmath>

namespace gpu {
namespace {

const char *const kMake = R"(#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform texture2D src;
layout(set = 0, binding = 1, rgba8) uniform writeonly image2D dst;
layout(push_constant) uniform MP { uint sw, sh, dw, dh, wrap_s, wrap_t, kind; float relief; } P;
const uint GRASS = 2u, EARTH = 3u, GLASS = 6u;

int wrap(int v, int n, uint m) {
    if (m == 1u) { v %= n; return v < 0 ? v + n : v; }
    if (m == 2u) { const int p = 2 * n; v %= p; if (v < 0) v += p; return v >= n ? p - 1 - v : v; }
    return clamp(v, 0, n - 1);
}
vec4 texel(ivec2 p) { return texelFetch(src, ivec2(wrap(p.x, int(P.sw), P.wrap_s), wrap(p.y, int(P.sh), P.wrap_t)), 0); }

vec3 hue(vec3 c) { return c / max(max(c.r, max(c.g, c.b)), 0.05); }
// how much of what has a texel's colour, up to 7 texels away, shines: a pipe is metal in its shaded side and in its worn
// spots too, and grains that glitter in the soil do not make it one
float shines(ivec2 p) {
    const vec3 own = hue(texel(p).rgb);
    float sum = 0.0, all = 0.0;
    for (int y = -7; y <= 7; y++)
        for (int x = -6 - (y & 1); x <= 7; x += 2) {  // (every other one, as on a chessboard)
            const vec4 c = texel(p + ivec2(x, y));
            const vec3 d = hue(c.rgb) - own;
            const float w = exp(-dot(d, d) * 30.0 - float(x * x + y * y) / 50.0);
            sum += w * smoothstep(0.02, 0.08, c.a);
            all += w;
        }
    return sum / all;
}
// roughness, metal and how much of the relief to keep, for a colour, its shine and that of its surroundings
vec3 material(vec4 c, float around) {
    if (P.kind == GLASS) return vec3(0.08, 0.0, 0.0);
    const float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b));
    const float green = smoothstep(0.02, 0.12, c.g - max(c.r * 0.92, c.b)), shine = c.a,
                solid = P.kind == EARTH ? 0.0 : P.kind == GRASS ? smoothstep(0.1, 0.25, shine) : smoothstep(0.25, 0.5, around);
    // dull: grass, or soil and rust
    const vec3 dull = mix(vec3(0.92, 0.0, 0.8), vec3(0.94, 0.0, 1.0), green);
    // what shines among grass is stone; elsewhere metal, under paint where it is green
    const vec3 bright = P.kind == GRASS ? vec3(0.72 - 0.35 * shine, 0.0, 0.6)
                                        : vec3(mix(0.58, 0.2, sqrt(shine)), mix(1.0, 0.45, green) * mix(0.7, 1.0, smoothstep(0.0, 0.3, hi - lo)), 0.15);
    return mix(dull, bright, solid);
}

void main() {
    if (gl_GlobalInvocationID.x >= P.dw || gl_GlobalInvocationID.y >= P.dh) return;
    const ivec2 o = ivec2(gl_GlobalInvocationID.xy);
    const vec2 at = (vec2(o) + 0.5) * vec2(P.sw, P.sh) / vec2(P.dw, P.dh) - 0.5;
    const ivec2 b = ivec2(floor(at));
    const vec2 t = at - vec2(b);
    // 8x8 texels around, for the height of the middle 4x4
    float y[8][8], a[8][8];
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
            const vec4 c = texel(b + ivec2(i - 3, j - 3));
            y[j][i] = dot(c.rgb, vec3(0.299, 0.587, 0.114));
            a[j][i] = c.a;
        }
    float h[4][4];
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            float wide = 0.0;
            for (int k = 0; k < 25; k++) wide += y[j + k / 5][i + k % 5];
            h[j][i] = y[j + 2][i + 2] - wide / 25.0;
        }
    // slope of the cubic B-spline through them: smooth between the texels
    const vec4 wx = vec4((1.0 - t.x) * (1.0 - t.x) * (1.0 - t.x), 3.0 * t.x * t.x * t.x - 6.0 * t.x * t.x + 4.0,
                         -3.0 * t.x * t.x * t.x + 3.0 * t.x * t.x + 3.0 * t.x + 1.0, t.x * t.x * t.x) / 6.0;
    const vec4 wy = vec4((1.0 - t.y) * (1.0 - t.y) * (1.0 - t.y), 3.0 * t.y * t.y * t.y - 6.0 * t.y * t.y + 4.0,
                         -3.0 * t.y * t.y * t.y + 3.0 * t.y * t.y + 3.0 * t.y + 1.0, t.y * t.y * t.y) / 6.0;
    const vec4 dx = vec4(-(1.0 - t.x) * (1.0 - t.x), 3.0 * t.x * t.x - 4.0 * t.x, -3.0 * t.x * t.x + 2.0 * t.x + 1.0, t.x * t.x) * 0.5;
    const vec4 dy = vec4(-(1.0 - t.y) * (1.0 - t.y), 3.0 * t.y * t.y - 4.0 * t.y, -3.0 * t.y * t.y + 2.0 * t.y + 1.0, t.y * t.y) * 0.5;
    vec2 slope = vec2(0.0);
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) slope += h[j][i] * vec2(dx[i] * wy[j], wx[i] * dy[j]);
    vec3 m = vec3(0.0);
    for (int q = 0; q < 4; q++) {
        const ivec2 at4 = ivec2(q & 1, q >> 1);
        const float part = (at4.x == 1 ? t.x : 1.0 - t.x) * (at4.y == 1 ? t.y : 1.0 - t.y);
        if (part <= 0.0) continue;  // (the light map: one texel each)
        // (single shining grains would draw scribbles in a reflection)
        float even = 0.0;
        for (int k = 0; k < 9; k++) even += a[at4.y + 2 + k / 3][at4.x + 2 + k % 3] / 9.0;
        const vec4 c = texel(b + at4);
        m += material(vec4(c.rgb, P.kind == GRASS ? c.a : even), P.kind > GRASS ? 0.0 : shines(b + at4)) * part;
    }
    slope *= P.relief * m.z;
    slope /= 1.0 + length(slope) / 0.6;
    const vec3 n = normalize(vec3(-slope, 1.0));
    imageStore(dst, o, vec4((n.xy * 127.0 + 128.0) / 255.0, m.xy));
}
)";

const char *const kDown = R"(#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform texture2D src;
layout(set = 0, binding = 1, rgba8) uniform writeonly image2D dst;
layout(push_constant) uniform MP { uint sw, sh, dw, dh, wrap_s, wrap_t, kind; float relief; } P;
void main() {
    if (gl_GlobalInvocationID.x >= P.dw || gl_GlobalInvocationID.y >= P.dh) return;
    const ivec2 o = ivec2(gl_GlobalInvocationID.xy), last = ivec2(P.sw, P.sh) - 1;
    vec3 n = vec3(0.0);
    vec2 m = vec2(0.0);
    for (int i = 0; i < 4; i++) {
        const vec4 c = texelFetch(src, min(o * 2 + ivec2(i & 1, i >> 1), last), 0);
        const vec2 xy = (c.rg * 255.0 - 128.0) / 127.0;
        n += vec3(xy, sqrt(max(1.0 - dot(xy, xy), 0.0))) * 0.25;
        m += c.ba * 0.25;
    }
    // relief too small to be seen from here on scatters the light instead
    const float len = clamp(length(n), 0.001, 1.0);
    m.x = min(sqrt(m.x * m.x + 1.0 - len), max(m.x, 0.98));
    imageStore(dst, o, vec4((n.xy / len * 127.0 + 128.0) / 255.0, m));
}
)";

const char *const kNormal = R"(
// the tangents of the texture on the surface, from the derivatives of position and UV
vec3 mat_normal(vec3 n, vec3 pos, vec2 uv, vec4 map) {
    const vec2 xy = (map.rg * 255.0 - 128.0) / 127.0;
    if (dot(xy, xy) < 1e-5) return n;
    const vec3 px = dFdx(pos), py = dFdy(pos);
    const vec2 ux = dFdx(uv), uy = dFdy(uv);
    const vec3 a = cross(py, n), b = cross(n, px);
    const vec3 t = a * ux.x + b * uy.x, s = a * ux.y + b * uy.y;
    const float most = max(dot(t, t), dot(s, s));
    if (!(most > 0.0)) return n;
    // (a and b turn with the way the triangle faces the screen)
    const float k = inversesqrt(most) * (dot(cross(px, py), n) < 0.0 ? -1.0 : 1.0);
    return normalize((t * xy.x + s * xy.y) * k + n * sqrt(max(1.0 - dot(xy, xy), 0.0)));
}
)";

}  // namespace

VkMatPush vk_mat_push(const u32 *texels, u32 w, u32 h, u32 fmt, bool light) {
    VkMatPush p;
    p.sw = w, p.sh = h;
    p.dw = light ? w : w * 2, p.dh = light ? h : h * 2;
    const u32 n = w * h;
    // (the formats with coverage only, HILO8, tables, and what is too large to be a surface)
    if (!texels || fmt == 5 || (fmt >= 6 && fmt <= 11) || std::min(w, h) < 16 || n < 1024 || n > 512 * 512) return p;
    u32 grey = 0, some = 0, between = 0, green = 0, opaque = 0;
    double sum = 0, shine = 0, jumps = 0;
    for (u32 i = 0; i < n; i++) {
        const u32 c = texels[i];
        const int r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255, a = c >> 24;
        const int hi = std::max({r, g, b}), lo = std::min({r, g, b});
        grey += hi - lo < 10;
        some += a > 7;
        between += a > 7 && a < 248;
        opaque += a > 247;
        green += g > r * 0.92 + 5 && g > b + 5;
        sum += hi;
        shine += a;
        if (i % w) jumps += std::abs(a - (int)(texels[i - 1] >> 24));
    }
    // bubbles and bulbs: grey, dark, opaque to the game, which adds them to what is behind; a bright ring, sharp lights in it
    if (grey == n) {
        u32 lights = 0, rim = 0, ring = 0, in = 0, inside = 0;
        for (u32 i = 0; i < n; i++) lights += (texels[i] & 255) > 240;
        for (u32 i = 0; i < n; i++) {
            const int x = i % w - (int)w / 2, y = i / w - (int)h / 2;
            const float d = std::sqrt((float)(x * x + y * y)) / (std::min(w, h) / 2.0f);
            const bool lit = (texels[i] & 255) > 60;
            if (d > 0.85f && d < 0.97f) ring++, rim += lit;
            if (d < 0.7f) inside++, in += lit;
        }
        if (opaque == n && sum / n < 60 && lights > n / 500 && lights < n / 12 && rim * 2 > ring && in * 5 < inside) p.kind = kVkMatGlass;
        return p;
    }
    // the shine is there, and is not a cut-out shape or a soft edge around one
    if (between * 2 < some || some < n / 200 || opaque > n / 4) return p;
    // (a shine in single grains: soil, moss, gravel)
    p.kind = green > n * 0.6 ? kVkMatGrass : jumps > shine * 0.8 ? kVkMatEarth : kVkMatMixed;
    p.relief = p.kind == kVkMatGrass ? 5.0f : 3.5f;
    return p;
}

const char *vk_mat_glsl(VkMatKernel k) { return k == kVkMatMake ? kMake : kDown; }
const char *vk_mat_normal_glsl() { return kNormal; }
}  // namespace gpu
