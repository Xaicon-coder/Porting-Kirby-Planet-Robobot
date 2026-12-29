// Lettering of the Vulkan backend (runtime/gpu/vk_texnet.cpp): a small convolutional network that upscales the coverage
// of characters 4x. vulkan.cpp dispatches it in place of the Smooth kernel, whose contrast stretching closes the holes
// of small letters and melts their thin strokes.
#pragma once
#include <string>
#include <vector>

#include "rt.h"

namespace gpu {
constexpr u32 kVkNetLayers = 4;
constexpr u32 kVkNetRadius[kVkNetLayers] = {2, 1, 1, 1};  // texels each layer reads around its own
constexpr u32 kVkNetFeatureBytes = 2 * 4 * 8;             // of a source texel, in each of the two feature buffers
// The compute shader of a layer: the source texture2D at binding 0, the rgba8 output image2D at 1 (last layer), the
// rectangles in source texels at 2 (as vk_texfilter.h), the weights at 3, the features read at 4 and written at 5;
// push constants TFP, whose last member is the layer's first vec4 in the weights.
std::string vk_texnet_glsl(u32 layer);
std::vector<float> vk_texnet_weights();  // as the shaders read them
u32 vk_texnet_offset(u32 layer);         // vec4s
}  // namespace gpu
