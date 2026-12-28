// Redrawing of the game's textures by an image network, in the Vulkan backend (runtime/gpu/vk_texai.cpp):
// realesr-animevideov3 of Real-ESRGAN (third_party/realesrgan), 4x, on the player's own GPU while they play. vulkan.cpp
// runs it a few rows at a time over the frames, then puts its image in place of the filter's.
#pragma once
#include <string>
#include <vector>

#include "rt.h"

namespace gpu {
// the network's convolutions, then: how far each texel ended up from the game's; the mix with the interpolated
// texture; the correction that brings its average back to the game's; the copy into the image (4x or 2x)
constexpr u32 kVkAiConvs = 18;
enum VkAiStep { kVkAiFirst, kVkAiHidden, kVkAiLast, kVkAiError, kVkAiMix, kVkAiBack, kVkAiStore, kVkAiKernels };
constexpr u32 kVkAiPasses = kVkAiConvs + 4;  // over each plane (colour, alpha); then kVkAiStore
constexpr u32 kVkAiTexelBytes = 128;         // of a source texel, in each of the two working buffers
constexpr u32 kVkAiResultBytes = 64;         // ...in the result: its 4x4 texels, RGBA8
constexpr VkAiStep vk_ai_step(u32 pass) {
    return pass == 0 ? kVkAiFirst : pass + 1 < kVkAiConvs ? kVkAiHidden : (VkAiStep)(pass - kVkAiConvs + 1 + kVkAiLast);
}
struct VkAiPush {
    u32 sw, sh, wrap_s, wrap_t;
    u32 row;     // the band's first row
    u32 rows;
    u32 plane;   // 0 colour, 1 alpha, 2 luminance (a grey image); + 4: the first plane done of the texture
    u32 base;    // the convolution's first uvec4 in the weights; kVkAiStore: the upscale factor
};
// The compute shader of a step: the source texture2D at binding 0, the rgba8 output image2D at 1 (kVkAiStore), the
// result at 2, the weights at 3, the working buffer read at 4 and written at 5. Groups of 8x4 source texels.
std::string vk_texai_glsl(VkAiStep k);
std::vector<u32> vk_texai_weights();  // as the shaders read them (empty: not readable)
u32 vk_texai_offset(u32 conv);        // uvec4s
}  // namespace gpu
