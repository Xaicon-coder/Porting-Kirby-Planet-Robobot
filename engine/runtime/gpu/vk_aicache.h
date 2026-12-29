// The textures the image network drew (vk_texai.h), kept on the player's disk so that a screen seen before has them at
// once. Reading, writing and packing are done by a thread of its own.
#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "rt.h"

namespace gpu {
struct AiStored {
    enum : int { kWaiting, kFound, kMissing };
    std::atomic<int> state{kWaiting};
    std::vector<u32> px;  // once found: 16 RGBA8 texels (4x4, by rows) for each of the w x h
};
// dir is made if missing; its oldest files go when they are more than max_bytes in all
void ai_cache_open(const std::string &dir, u64 max_bytes);
bool ai_cache_is_open();
std::shared_ptr<AiStored> ai_cache_load(u64 key, u32 w, u32 h);
// px as AiStored's; owner keeps them alive until they are written
void ai_cache_save(u64 key, u32 w, u32 h, const u32 *px, std::shared_ptr<void> owner);
// (for tests) a w x h image packed without loss, and back: false if it is damaged
std::vector<u8> ai_pack(const u32 *px, u32 w, u32 h);
bool ai_unpack(const std::vector<u8> &in, u32 w, u32 h, std::vector<u32> &px);
}  // namespace gpu
