// Redrawing of the game's textures by an image network, in the Vulkan backend: Real-ESRGAN's x4plus-anime, or its
// lighter animevideov3 on GPUs with less to spare (third_party/realesrgan). 4x, on the player's own GPU while they
// play: vulkan.cpp runs the passes a few rows at a time over the frames, then puts the image in place of the filter's.
#pragma once
#include <string>
#include <vector>

#include "rt.h"

namespace gpu {
// what the passes read and write
enum VkAiBuf : u8 {
    kVkAiResult,          // the 4x4 RGBA8 texels of each source texel
    kVkAiFeatA, kVkAiFeatB,  // the features of each source texel
    kVkAiSkip,            // features kept for later passes
    kVkAiStrip1, kVkAiStrip2, kVkAiStrip3,  // features at 2x, 4x and 4x of a strip of rows
    kVkAiBufs
};
constexpr u32 kVkAiStripRows = 8;  // source rows done at a time at 2x and 4x (one more on each side is computed for them)
struct VkAiPass {
    u32 shader = 0;       // in VkAiNet::shaders
    VkAiBuf aux = kVkAiResult, in = kVkAiFeatA, out = kVkAiFeatB;
    u32 scale = 1;        // of what it computes
    bool strip = false;   // consecutive strip passes are repeated together, strip after strip
    u32 base = 0;         // its first uvec4 in the weights
    double cost = 0;      // multiplications for a source texel (roughly, for those after the network)
};
struct VkAiPush {
    u32 sw, sh, wrap_s, wrap_t;
    s32 row;    // the first row (source texels; a strip's may be outside)
    u32 rows;
    u32 plane;  // 0 colour, 1 alpha, 2 luminance (a grey image); + 4: the first plane done of the texture
    u32 base;   // VkAiPass's; the store shader: the upscale factor
};
struct VkAiNet {
    const char *name = "";
    // GLSL: the source texture2D at binding 0, the output rgba8 image2D at 1 (store only), aux at 2, the weights at 3,
    // in at 4, out at 5; groups of 8x4 texels
    std::vector<std::string> shaders;
    std::vector<VkAiPass> passes;  // over each plane; then the store shader (the last one), result to image
    std::vector<u32> weights;      // as the shaders read them (empty: not usable)
    u32 bytes[kVkAiBufs] = {};     // of each buffer, for a source texel (strips: of those of a strip)
};
VkAiNet vk_ai_net(bool strong);
}  // namespace gpu
