// Which goals Kirby: Planet Robobot (Europe) has reached (goals.h), from the game's own progress: three save files in
// one block, whose first part is savedata.dat as it is on disk. What that file holds at the start was reached before;
// what appears in memory while playing is new. The offsets were found by running the game (docs/PROGETTO.md).
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "goals.h"
#include "kernel.h"
#include "rt.h"
#include "story.h"

namespace goals {
namespace {

constexpr u32 kApp = 0x0070a7f0, kProgress = 0x2a628;  // [[[kApp] + 4] + kProgress + 4]: the block
constexpr u32 kImage = 0x5b98;                         // the part that is on disk
constexpr u32 kSlots = 0x2738, kSlotSize = 0x1174, kSlotCount = 3;

// ---- in a slot, a byte each unless said
constexpr u32 kStoryCleared = 1;
constexpr u32 kStages = 5, kStageSize = 8, kStageCount = 43;  // open, unlocked, cleared, then its five Code Cubes
constexpr u32 kCleared = 2, kCubes = 3, kCubesPerStage = 5;
constexpr u32 kBossBeaten = 0x15d;                         // two bytes for each of the six areas
constexpr u32 kStickers = 0xad4, kStickerCount = 200;      // two bytes each, from number 1: how many, whether new
constexpr u32 kExStages[] = {5, 11, 18, 25, 32, 39, 40};
// the other modes: 1 once cleared
constexpr u32 kRumble[] = {0xa1a, 0xa2e, 0xa42};                       // easy, normal, hard
constexpr u32 kClash[] = {0xa64, 0xa70, 0xa7c, 0xa88, 0xa94, 0xaa0};  // its six quests
constexpr u32 kMetaKnight[] = {0xd58, 0xd59, 0xd5a, 0xd5b, 0xd5c, 0xd5d};  // its six areas
constexpr u32 kArena = 0xd10, kTrueArena = 0xd30;

using Image = std::vector<u8>;
using Events = std::set<std::string>;

Events look_at_slot(const u8 *s, bool hard) {
    Events found;
    static const char *const kAreas[] = {"area1_clear", "area2_clear", "area3_clear", "area4_clear", "area5_clear", "area6_clear"};
    for (u32 a = 0; a < std::size(kAreas); a++)
        if (s[kBossBeaten + 2 * a] == 1) found.insert(kAreas[a]);
    if (s[kStoryCleared] == 1) found.insert("story_clear");
    if (hard && s[kBossBeaten] == 1) found.insert("hard_area1_clear");
    if (hard && s[kStoryCleared] == 1) found.insert("hard_story_clear");

    u32 cubes = 0, stickers = 0;
    for (u32 i = 0; i < kStageCount; i++)
        for (u32 c = 0; c < kCubesPerStage; c++) cubes += s[kStages + i * kStageSize + kCubes + c] == 1;
    if (cubes >= 10) found.insert("cubes_10");
    if (cubes >= 50) found.insert("cubes_50");
    if (cubes >= 100) found.insert("cubes_100");

    const auto ex_cleared = [s](u32 i) { return s[kStages + i * kStageSize + kCleared] == 1; };
    const auto ex = std::count_if(std::begin(kExStages), std::end(kExStages), ex_cleared);
    if (ex >= 1) found.insert("ex_first");
    if (ex == std::size(kExStages)) found.insert("ex_all");

    for (u32 k = 1; k <= kStickerCount; k++) stickers += s[kStickers + 2 * k] != 0;
    if (stickers >= 50) found.insert("stickers_50");
    if (stickers >= 100) found.insert("stickers_100");
    if (stickers >= kStickerCount) found.insert("stickers_all");

    auto all = [s](const auto &places) { return std::all_of(std::begin(places), std::end(places), [s](u32 at) { return s[at] == 1; }); };
    if (s[kRumble[2]] == 1) found.insert("rumble_hard");
    if (all(kClash)) found.insert("clash_all");
    if (all(kMetaKnight)) found.insert("meta_knight_clear");
    if (s[kArena] == 1) found.insert("arena_clear");
    if (s[kTrueArena] == 1) found.insert("true_arena_clear");
    // the game's own 100%: all of the above but the last area's second EX stage, which it does not count
    bool everything = all(kRumble) && std::all_of(std::begin(kExStages), std::end(kExStages) - 1, ex_cleared);
    for (const char *e : {"area1_clear", "area2_clear", "area3_clear", "area4_clear", "area5_clear", "area6_clear", "story_clear", "cubes_100",
                          "stickers_all", "clash_all", "meta_knight_clear", "arena_clear", "true_arena_clear"})
        everything = everything && found.count(e);
    if (everything) found.insert("complete");
    return found;
}

Events look_at_image(const Image &m) {
    Events e;
    if (m.size() >= kImage)
        for (u32 n = 0; n < kSlotCount; n++) e.merge(look_at_slot(m.data() + kSlots + n * kSlotSize, story::active() == story::HARD));
    return e;
}

Image read_file(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    return Image(std::istreambuf_iterator<char>(f), {});
}

bool guest_block(u32 a, u32 size) {
    return a % 4 == 0 && ((a >= mem::HEAP_BASE && a < mem::STACK_TOP - size) ||
                          (a >= mem::LINEAR_BASE && a < mem::LINEAR_BASE + mem::LINEAR_SIZE - size));
}

Image read_memory() {
    // PLANETPORT_PROVA_SALVATAGGIO="50:file,170:file": from those frames, a file in place of the game's memory (tests)
    if (const char *v = getenv("PLANETPORT_PROVA_SALVATAGGIO")) {
        std::string file;
        for (std::string all = std::string(v) + ","; !all.empty(); all.erase(0, all.find(',') + 1))
            if (const size_t c = all.find(':'); c != std::string::npos && g_frame >= strtoull(all.c_str(), nullptr, 10))
                file = all.substr(c + 1, all.find(',') - c - 1);
        return file.empty() ? Image() : read_file(file);
    }
    u32 a = r32(kApp);
    for (const u32 off : {4u, kProgress + 4}) {
        if (!guest_block(a, off + 4)) return {};
        a = r32(a + off);
    }
    if (!guest_block(a, kImage)) return {};
    return Image(gptr(a), gptr(a) + kImage);
}

}  // namespace

void look() {
    static std::string save;  // whose progress `had` is: each story has its own
    static Events had, last;
    static bool loaded;  // the game has read that save: until then its memory is empty, or the other story's
    if (const std::string root = kernel::save_root(); save != root) {
        save = root;
        const Image file = read_file(save + "/savedata/savedata.dat");
        had = look_at_image(file);
        last.clear();
        loaded = false;
        if (!file.empty()) save_loaded();
        for (const std::string &e : had)
            for (const Goal &g : kGoals)
                if (e == g.event && !earned(g)) reach(g.event, true);
        return;
    }
    if (g_frame % 60) return;
    const Image now = read_memory();
    if (now.empty()) return;
    const Events seen = look_at_image(now);
    if (!loaded) {
        loaded = seen == had;
        return;
    }
    for (const std::string &e : seen)  // (twice in a row: never something half written)
        if (last.count(e) && had.insert(e).second) reach(e.c_str());
    last = seen;
}
}  // namespace goals
