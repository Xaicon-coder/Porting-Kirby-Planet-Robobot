// Texture packs for emulators: folders of pictures named tex1_<w>x<h>_<hash>_<format>.png, drawn by the Vulkan backend
// in place of the game's textures with that content. The game's own ones are drawn until a picture is read.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "rt.h"

namespace gpu {
struct TexPackImage {
    u32 w = 0, h = 0, levels = 0;
    std::vector<u32> px;  // RGBA8, row 0 = bottom, all the levels one after the other
};
// a PNG file as RGBA8, top row first; false if it cannot be read. Called from the pack's own threads; set by the frontend
extern bool (*g_read_png)(const std::string &path, u32 &w, u32 &h, std::vector<u32> &px);

// reads the names of the files in dir (and the folders in it) and its pack.json; returns how many textures it has. Once,
// before the game starts
u32 texpack_open(const std::string &dir);
// whether dir has pictures a pack could be made of, without opening it (menus)
bool texpack_there(const std::string &dir);
// how many textures the open pack has (0: no pack)
u32 texpack_count();
void texpack_enable(bool on);  // (any thread) the pack is drawn: true by default
bool texpack_on();             // there is a pack and it is drawn
// the pack's name for a texture (its level 0 as the game stores it, and decoded, row 0 = bottom), or 0 if it has none
u64 texpack_find(const u8 *raw, const u32 *decoded, u32 w, u32 h, u32 fmt);
// the picture for a name texpack_find gave, or null: it is not read yet (it is asked for) or it cannot be used.
// GX thread only
std::shared_ptr<const TexPackImage> texpack_image(u64 name);
}  // namespace gpu
