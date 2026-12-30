// Material maps: relief, roughness and metal of a texture, worked out on the player's GPU from the game's own texture
// (Vulkan backend). vulkan.cpp makes one per texture, with the texture's upscaled image, and the light reads it.
//
// The map, RGBA8 UNORM, has the texture's UVs and wrap modes:
//   R, G  the normal's x and y in the texture's space, along growing u and v: (byte - 128) / 127; z = sqrt(1 - x2 - y2)
//   B     roughness: 0 a mirror, 1 no reflection at all
//   A     metal: 0 none (glass is smooth and not metal), 1 the reflection has the texture's colour
// Without a map: kVkMatNeutral, which leaves the picture as it is.
#pragma once
#include "rt.h"

namespace gpu {
constexpr u32 kVkMatNeutral = 0x00ff8080;  // R in the low byte: flat, no reflection, no metal

// what vk_mat_push made of a texture as a whole; the shader still tells its parts from each other
enum VkMatKind : u32 {
    kVkMatNone,  // no map: masks, shadows, lettering, screens, too small or too large
    kVkMatMixed, kVkMatGrass, kVkMatEarth, kVkMatStone, kVkMatMetal, kVkMatGlass
};
enum VkMatKernel { kVkMatMake, kVkMatDown, kVkMatKernels };
struct VkMatPush {  // 32 bytes, as vk_texfilter.h's TFP
    u32 sw = 0, sh = 0, dw = 0, dh = 0;  // sizes of what is read and written
    u32 wrap_s = 0, wrap_t = 0;          // 0 clamp, 1 repeat, 2 mirror
    u32 kind = kVkMatNone;
    float relief = 0;                    // how strong: 0 flat
};
// What to run kVkMatMake with, from the game's texture as decoded (w x h RGBA8, R in the low byte, row 0 first).
// The map is dw x dh: twice the game's texture, or its own size with `light` (a quarter of the memory).
// kind == kVkMatNone: bind the neutral map and run nothing. Wrap modes are the caller's to fill in
VkMatPush vk_mat_push(const u32 *texels, u32 w, u32 h, u32 fmt, bool light);
// Compute shaders, 8x8 groups: the texture2D read at binding 0 (texelFetch, lod 0: a view of one level), the rgba8
// image2D written at 1, VkMatPush as push constants. kVkMatMake: the game's texture to level 0 of the map; kVkMatDown:
// a level of the map to the next (sizes of the two levels in sw, sh, dw, dh), down to 1x1
const char *vk_mat_glsl(VkMatKernel k);
// GLSL for the fragment shader: vec3 mat_normal(vec3 n, vec3 pos, vec2 uv, vec4 map), the surface's normal n bent by the
// map; pos and uv are the interpolated ones (their derivatives give the tangents), n and pos in the same space
const char *vk_mat_normal_glsl();
}  // namespace gpu
