// The second Kirby (kirby2.h). The game reaches the hero through the scene's component (its hero manager's pointer),
// so while the second hero's code runs, that pointer names the second manager (Acting); enemies, gimmicks and the
// camera keep seeing the first. All of it happens on the game's thread, in dispatch hooks (rt.h).
#include "kirby2.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "coop.h"
#include "kernel.h"
#include "loader.h"
#include "rt.h"
#include "story.h"

namespace kirby2 {
namespace {

// ---- the game's code
constexpr u32 kManagerCtor = 0x42d9b0;    // (memory, component)
constexpr u32 kManagerDtor = 0x42dc24;    // (manager)
constexpr u32 kManagerCreate = 0x42ddb8;  // (manager): its hero, from the context's record
constexpr u32 kManagerLeave = 0x42ddf4;   // (manager): the room ends
constexpr u32 kManagerDestroy = 0x42dba0; // (manager): its heroes
constexpr u32 kShareData = 0x42de2c;      // (manager): the player's lives and items
constexpr u32 kSaveRecord = 0x435d48;     // (record, hero)
constexpr u32 kNew = 0x4f91b4, kDelete = 0x4f91c4;
constexpr u32 kPadUpdate = 0x4b4a04;      // (hero's HID)
constexpr u32 kPads = 0x70a7f0, kPadManager = 0x105d98;
constexpr u32 kCameraTarget = 0x43af18;   // (hero's camera target updater)
constexpr u32 kCanEnterDoor = 0x4e57f0;   // (state checker): the flag
constexpr u32 kRidingValid = 0x4b7480;    // (robot's riding control)
constexpr u32 kDeathChecksOn = 0x49b078;  // (hero's death): the game looks again whether it is dead
constexpr u32 kLoadAbility = 0x49c454;   // (ability loader): the game's loading thread works for it
constexpr u32 kMapAccessor = 0x575dc8, kIsShootingMap = 0x575ae8;
constexpr u32 kHide = 0x47cd88, kShow = 0x47cde0;
constexpr u32 kStop = 0x49f718, kUnstop = 0x49f724;
constexpr u32 kSetPos = 0x502bb0, kSetLayer = 0x4e5a40, kLayer = 0x4e5a38, kResetVelocity = 0x57385c;
constexpr u32 kHeal = 0x55e588, kInvincible = 0x43d55c, kSetColor = 0x4930d4;
constexpr u32 kSceneHeap = 0x4a6744;
constexpr u32 kHeapRange = 0x4a67fc;      // (range, size): the next stretch of memory for one of the game's heaps
constexpr u32 kSceneHeapSize = 0x100f400;
constexpr u32 kDeviceMemory = 0x6e7cd4;   // where it is, its size

constexpr u32 kFrameEnd = 0x42de3c, kDraw = 0x42dfa0, kDrawEnd = 0x42dfd8;
constexpr u32 kSteps[] = {0x42de44, 0x42de7c, 0x42deb4, 0x42deec, 0x42df30, 0x42df68,
                          kDraw,    kDrawEnd, 0x42e05c, kFrameEnd};
// the second hero takes 640 KB of the scene heap, of the 800 to 950 the first level leaves free: this much more
constexpr u32 kMoreMemory = 0x800000;

// what the hero's code writes on the first player's life bar and ability panel (the last one: the alarm of a low life)
constexpr u32 kHud[] = {0x49d1a4, 0x49d1d0, 0x49d1d8, 0x49d208, 0x49d244, 0x49d24c, 0x49d25c, 0x43b724};

// the lower screen's buttons, which each hero sets by its own ability: at its making, each frame, at a change
constexpr u32 kButtons[] = {0x4b31fc, 0x4b36a8, 0x4b36d8};
constexpr u32 kDropActive = 0x4a496c, kDropPushed = 0x4a4984;  // ("Drop Ability"): is it lit? is it touched?

constexpr u32 kManagerSize = 0xE7C, kRecordSize = 0x50;

// a checksum (FNV-1a, by words) of a few words of the code above, in the version these addresses are for
constexpr u32 kKnown[] = {0x42d9b0, 0x42ddb8, 0x435d48, 0x4b4a04, 0x4b4a08, 0x42de44, 0x42de48};
constexpr u32 kKnownSum = 0xb1609b83;

// ---- the settings
bool probing, forced, hooked, roomy;
std::string without;
bool on(const char *piece) { return ("," + without + ",").find(std::string(",") + piece + ",") == std::string::npos; }

struct Scripted { u64 frame, dur; coop::Pad pad; };
std::vector<Scripted> script;

void parse_script(const char *s) {
    static const struct { const char *name; u32 bits; int cx, cy; } kNames[] = {
        {"A", 1, 0, 0}, {"B", 2, 0, 0}, {"SELECT", 4, 0, 0}, {"RIGHT", 0x10, 0, 0}, {"LEFT", 0x20, 0, 0}, {"UP", 0x40, 0, 0},
        {"DOWN", 0x80, 0, 0}, {"R", 0x100, 0, 0}, {"L", 0x200, 0, 0}, {"X", 0x400, 0, 0}, {"Y", 0x800, 0, 0},
        {"CRIGHT", 0, 156, 0}, {"CLEFT", 0, -156, 0}, {"CUP", 0, 0, 156}, {"CDOWN", 0, 0, -156},
    };
    for (std::string str = s; !str.empty();) {
        const size_t e = str.find(',');
        const std::string item = str.substr(0, e);
        str = e == std::string::npos ? "" : str.substr(e + 1);
        unsigned long long f = 0, d = 1;
        char names[64] = {};
        if (sscanf(item.c_str(), "%llu:%63[^:]:%llu", &f, names, &d) < 2) continue;
        Scripted x{f, d, {}};
        for (std::string n = names; !n.empty();) {
            const size_t p = n.find('+');
            const std::string one = n.substr(0, p);
            n = p == std::string::npos ? "" : n.substr(p + 1);
            bool known = false;
            for (const auto &k : kNames)
                if (one == k.name) {
                    x.pad.buttons |= k.bits, x.pad.cx += (s16)k.cx, x.pad.cy += (s16)k.cy;
                    known = true;
                }
            if (!known) LOG("[kirby2] unknown button %s\n", one.c_str());
        }
        script.push_back(x);
    }
}

coop::Pad pad_now() {
    coop::Pad p = coop::second_pad();
    for (const Scripted &x : script)
        if (g_frame >= x.frame && g_frame < x.frame + x.dur) {
            p.buttons |= x.pad.buttons;
            if (x.pad.cx) p.cx = x.pad.cx;
            if (x.pad.cy) p.cy = x.pad.cy;
        }
    return p;
}

// RECOMP_KIRBY2_TEST="ability1:4,ability2:7,life2:0.1,ride1:1": how the two come into the first room
float test(const char *name, float otherwise) {
    const char *s = getenv("RECOMP_KIRBY2_TEST");
    const char *at = s ? strstr(s, name) : nullptr;
    return at && at[strlen(name)] == ':' ? (float)atof(at + strlen(name) + 1) : otherwise;
}

bool wanted() { return forced || coop::connected(); }

// The hard story gives the enemies that appear from now on more health for two. Kept from room to room, since a
// room's enemies may appear before the second Kirby does.
void tell_story(int players) {
    static int told = 1;
    if (players != told) story::set_players(told = players);
}

// ---- the second Kirby
struct State {
    u32 first = 0;   // the game's manager (0: no room)
    u32 second = 0;  // ours (0: none in this room)
    bool refused = false;  // not in this room
    bool away = false;     // hidden and stopped
    u32 hidden = 0;        // the handle that shows it again
    int back = 0;          // steps until it comes back after a death
    int lost = 0;          // steps it has been out of the screen
} p2;
bool have_record;
std::vector<u8> record(kRecordSize);  // its ability and life, from room to room
u32 scratch;  // guest memory for arguments: 0 a vector or a color, 0x20 a map accessor, 0x40 a flag, 0x80 a record
const void *acting_thread;

u32 component() { return r32(p2.first); }
u32 hero_of(u32 manager) { return manager && r32(manager + 4) ? r32(manager + 8) : 0; }
bool acting(CPU *c) { return acting_thread && acting_thread == c->thread; }
void give(CPU *c, u32 value) { c->r[0] = value, c->pc = c->r[14]; }  // the hooked call returns it
float rf(u32 a) { float f; memcpy(&f, g_mem + a, 4); return f; }
void wf(u32 a, float f) { memcpy(g_mem + a, &f, 4); }

// while it lives, the component's hero manager is the second
struct Acting {
    u32 slot, saved;
    const void *outer;
    explicit Acting(CPU *c) : slot(component() + 0xDC), saved(r32(slot)), outer(acting_thread) {
        w32(slot, p2.second);
        acting_thread = c->thread;
    }
    ~Acting() {
        w32(slot, saved);
        acting_thread = outer;
    }
};

// ---- the memory of the game's scene heap: its free blocks are a list
struct Free { u32 total = 0, largest = 0; int blocks = 0; };
Free scene_free(CPU *c) {
    Free f;
    const u32 heap = rt_guest_call(c, kSceneHeap);
    for (u32 b = r32(heap + 0x34 + 0x18 + 0x24); b && f.blocks < 100000; b = r32(b + 0xC)) {
        f.total += r32(b + 4), f.largest = std::max(f.largest, r32(b + 4));
        f.blocks++;
    }
    return f;
}
void log_free(CPU *c, const char *when) {
    const Free f = scene_free(c);
    LOG("[kirby2] scene heap %s: %u KB free, largest block %u KB, %d blocks (heap of %u KB)\n", when, f.total >> 10,
        f.largest >> 10, f.blocks, r32(rt_guest_call(c, kSceneHeap) + 0x24) >> 10);
}
u32 least;  // the least free memory seen in this room
void watch_memory(CPU *c) {
    const Free f = scene_free(c);
    if (least && f.total + 0x4000 > least) return;
    least = f.total;
    log_free(c, "at its fullest so far");
}

// ---- where it is
u32 location(u32 hero) { return r32(hero + 0x48) + 0x3C + 0x14; }  // its position's three floats

void place(CPU *c) {  // next to the first Kirby
    const u32 h1 = hero_of(p2.first), h2 = hero_of(p2.second), at = location(h1);
    for (int i = 0; i < 3; i++) wf(scratch + 4 * i, rf(at + 4 * i));
    rt_guest_call(c, kSetPos, r32(h2 + 0x48), scratch);
    rt_guest_call(c, kSetLayer, r32(h2 + 0x70), rt_guest_call(c, kLayer, r32(h1 + 0x70)));
    rt_guest_call(c, kResetVelocity, r32(h2 + 0x50));
}

void go_away(CPU *c) {
    if (p2.away) return;
    const u32 h2 = hero_of(p2.second);
    p2.away = true;
    p2.hidden = rt_guest_call(c, kHide, r32(h2 + 0x1E0));
    rt_guest_call(c, kStop, r32(h2 + 0x160));
}
void come_back(CPU *c) {
    if (!p2.away) return;
    const u32 h2 = hero_of(p2.second);
    p2.away = false;
    p2.lost = 0;
    if ((s32)r32(r32(h2 + 0xA0)) <= 0) rt_guest_call(c, kHeal, r32(h2 + 0xA0));
    place(c);
    rt_guest_call(c, kShow, r32(h2 + 0x1E0), p2.hidden);
    rt_guest_call(c, kUnstop, r32(h2 + 0x160));
    rt_guest_call(c, kInvincible, r32(h2 + 0x170), 120);
}

// ---- making and ending it
bool shooting_map(CPU *c) {
    rt_guest_call(c, kMapAccessor, scratch + 0x20, r32(component() + 8));
    return rt_guest_call(c, kIsShootingMap, scratch + 0x20) & 0xFF;
}

void make(CPU *c) {
    if (p2.second || p2.refused || !hero_of(p2.first)) return;
    p2.refused = true;  // (until it is there)
    if (shooting_map(c)) {
        LOG("[kirby2] a flying level: only the first Kirby\n");
        tell_story(1);
        return;
    }
    const char *need = getenv("RECOMP_KIRBY2_NEED");  // (KB) what it takes of the scene heap
    const Free f = scene_free(c);
    if (f.largest < (need ? (u32)atoi(need) : 1200u) << 10) {
        LOG("[kirby2] not enough memory: %u KB free, largest block %u KB\n", f.total >> 10, f.largest >> 10);
        tell_story(1);
        return;
    }
    const u32 memory = rt_guest_call(c, kNew, kManagerSize);
    if (!memory) return;
    rt_guest_call(c, kManagerCtor, memory, component());
    log_free(c, "with the second manager");
    w32(memory + 0x2C8, 0x40000000);  // its heroes' ids, away from the first's
    p2.second = memory;

    // the hero is made from the context's record of the first: its own for the time being
    const u32 at = r32(component()) + 0x320;
    std::vector<u8> first(g_mem + at, g_mem + at + kRecordSize);
    if (!have_record) {  // a Kirby with no ability and a full life
        record = first;
        memset(record.data() + 4, 0, 8);
        record[0x18] = 0;
        record[4] = (u8)test("ability2", 0);
        const float life = test("life2", 1);
        memcpy(record.data() + 0xC, &life, 4);
    }
    memcpy(record.data() + 0x14, &first[0x14], 4);  // the item in stock (the lower screen shows the hero's)
    record[0] = first[0];                 // the kind of hero
    memset(record.data() + 0x10, 0, 4);  // not invincible
    record[0x20] = 0, record[0x40] = 0;  // carries nothing, rides nothing
    float life;
    memcpy(&life, record.data() + 0xC, 4);
    if (!(life > 0)) life = 1, memcpy(record.data() + 0xC, &life, 4);
    memcpy(g_mem + at, record.data(), kRecordSize);
    {
        Acting a(c);
        rt_guest_call(c, kManagerCreate, p2.second);
    }
    memcpy(g_mem + at, first.data(), kRecordSize);
    const u32 h2 = hero_of(p2.second);
    if (!h2) {
        LOG("[kirby2] the game made no hero\n");
        return;
    }
    if (on("death")) w8(r32(h2 + 0x198) + 0x7C, 1);  // the game does not look whether it is dead: look_after does
    if (on("color")) {
        const float color[4] = {1.0f, 1.0f, 0.4f, 0.0f};
        for (int i = 0; i < 4; i++) wf(scratch + 4 * i, color[i]);
        rt_guest_call(c, kSetColor, r32(h2 + 0x180), scratch);
    }
    tell_story(2);
    LOG("[kirby2] made: manager %08x, hero %08x (the first: %08x)\n", p2.second, h2, hero_of(p2.first));
    log_free(c, "with the second Kirby");
}

// once per frame, after the frame's steps
void look_after(CPU *c) {
    const u32 h1 = hero_of(p2.first), h2 = hero_of(p2.second);
    if (!h1 || !h2) return;
    if (p2.back) p2.back--;
    if (!p2.away) {
        const u32 view = r32(r32(component() + 0x88) + 0x1C) + 4, at = location(h2);
        const float x0 = std::min(rf(view), rf(view + 8)), x1 = std::max(rf(view), rf(view + 8));
        const float y0 = std::min(rf(view + 4), rf(view + 12)), y1 = std::max(rf(view + 4), rf(view + 12));
        const float x = rf(at), y = rf(at + 4), w = x1 - x0, h = y1 - y0;
        const bool out = x < x0 - w / 8 || x > x1 + w / 8 || y < y0 - h / 8 || y > y1 + h / 8;
        p2.lost = out ? p2.lost + 1 : 0;
        const bool no_life = (s32)r32(r32(h2 + 0xA0)) <= 0, crushed = r8(r32(h2 + 0x128) + 0x7F);
        if (on("death") && (no_life || crushed || y < y0 - h / 2)) {
            LOG("[kirby2] down (%s)\n", no_life ? "no life left" : crushed ? "crushed" : "fell");
            p2.back = 180;
        } else if (on("return") && p2.lost > 60) {
            LOG("[kirby2] out of the screen: back to the first Kirby\n");
            p2.lost = 0;
            place(c);
        }
    }
    // a scene: the first Kirby is led by the game (the second finishes its own, such as coming into the room)
    const bool scene = on("demo") && r8(r32(h1 + 0x210) + 4) && !r8(r32(h2 + 0x210) + 4);
    tell_story(wanted() ? 2 : 1);
    if (!wanted() || p2.back || scene) go_away(c);
    else come_back(c);
}

// ---- the hooks
void on_create(CPU *c) {
    if (acting(c)) return;
    const u32 manager = c->r[0];
    if (probing) log_free(c, "before the first Kirby");
    static bool tested;
    if (!tested && getenv("RECOMP_KIRBY2_TEST")) {
        const u32 at = r32(r32(manager)) + 0x320;
        if (const float a = test("ability1", 0)) w32(at + 4, (u32)a);
        if (test("ride1", 0)) w8(at + 0x40, 1);
        tested = true;
    }
    rt_guest_call(c, kManagerCreate, manager);
    p2 = State();
    p2.first = manager;
    least = 0;
    if (probing) log_free(c, "with the first Kirby");
    else if (wanted()) make(c);
    else tell_story(1);
    c->pc = c->r[14];
}

void on_step(CPU *c) {
    const u32 step = c->pc, manager = c->r[0];
    if (acting(c) || manager != p2.first || !manager) return;
    if (probing) {
        if (step == kFrameEnd) watch_memory(c);
        return;
    }
    if (!p2.second) {
        if (step == kFrameEnd && on("join") && wanted()) {
            make(c);
            if (hero_of(p2.second)) place(c);
        }
        return;
    }
    const bool draws = step == kDraw || step == kDrawEnd || step == 0x42e05c;
    rt_guest_call(c, step, manager);
    if (on(draws ? "draw" : "update")) {
        Acting a(c);
        rt_guest_call(c, step, p2.second);
    }
    if (step == kFrameEnd && on("update")) look_after(c);
    c->pc = c->r[14];
}

void on_leave(CPU *c) {
    if (acting(c) || c->r[0] != p2.first || !p2.second) return;
    if (const u32 h2 = hero_of(p2.second)) {
        rt_guest_call(c, kSaveRecord, scratch + 0x80, h2);
        memcpy(record.data(), g_mem + scratch + 0x80, kRecordSize);
        have_record = true;
    }
    Acting a(c);
    rt_guest_call(c, kManagerLeave, p2.second);
}
void on_destroy(CPU *c) {
    if (acting(c) || c->r[0] != p2.first || !p2.second) return;
    Acting a(c);
    rt_guest_call(c, kManagerDestroy, p2.second);
}
void on_dtor(CPU *c) {
    if (acting(c) || c->r[0] != p2.first || !p2.first) return;
    if (p2.second) {
        Acting a(c);
        rt_guest_call(c, kManagerDtor, p2.second);
        rt_guest_call(c, kDelete, p2.second);
    }
    p2 = State();
}

// The scene heap, larger when the game may have two Kirbys: elsewhere in the linear memory, so that the other heaps
// stay where they are. (On the console it takes all there is.)
void on_heap_range(CPU *c) {
    if (c->r[1] != kSceneHeapSize) return;
    const u32 range = c->r[0], size = kSceneHeapSize + kMoreMemory;
    rt_guest_call(c, kHeapRange, range, kSceneHeapSize);
    c->pc = c->r[14];
    u32 at;
    {
        kernel::Lock lk(kernel::kmutex);
        const u32 used = kernel::linear_used;
        at = kernel::alloc_linear(size);
        kernel::linear_used = used;  // (not of the memory the game may have)
    }
    if (!at) return;
    LOG("[kirby2] the scene heap is at %08x, of %u KB\n", at, size >> 10);
    w32(range, size);
    w32(range + 4, at);
    // the graphics library takes only addresses in the linear memory it knows of
    const u32 end = r32(kDeviceMemory) + r32(kDeviceMemory + 4);
    if (at + size > end) w32(kDeviceMemory + 4, at + size - r32(kDeviceMemory));
}

// its controls, in place of the first player's while its pad is read
bool dropping;
void on_pad(CPU *c) {
    if (!acting(c)) return;
    const u32 hid = c->r[0], pad = rt_guest_call(c, kPadManager, r32(kPads)) + 0xC0;
    constexpr u32 kFrom = 0x28, kSize = 0x38;  // held, pressed, released, stick, right stick, touch, gyroscope
    u8 saved[kSize];
    memcpy(saved, g_mem + pad + kFrom, kSize);
    static u32 before;
    const coop::Pad p = p2.away ? coop::Pad() : pad_now();
    dropping = p.buttons & 4;      // SELECT is the second's "Drop Ability"
    u32 held = p.buttons & 0xFF3;  // (neither START nor SELECT)
    float x = p.cx, y = p.cy;
    const float length = sqrtf(x * x + y * y);
    if (length > 40) {  // the 3DS's dead zone and range
        const float scale = std::min((length - 40) / 105, 1.0f) / length;
        x *= scale, y *= scale;
        if (p.cx > 40) held |= 1u << 28;
        if (p.cx < -40) held |= 1u << 29;
        if (p.cy > 40) held |= 1u << 30;
        if (p.cy < -40) held |= 1u << 31;
    } else x = y = 0;
    memset(g_mem + pad + kFrom, 0, kSize);
    w32(pad + 0x28, held);
    w32(pad + 0x2C, held & ~before);
    w32(pad + 0x30, before & ~held);
    wf(pad + 0x34, x);
    wf(pad + 0x38, y);
    before = held;
    rt_guest_call(c, kPadUpdate, hid);
    memcpy(g_mem + pad + kFrom, saved, kSize);
    c->pc = c->r[14];
}

// the loading thread knows only the first's manager: the second's loader has its turn after the first's
void on_load_ability(CPU *c) {
    const u32 loader = c->r[0], first = p2.first, second = p2.second;
    if (!second || loader != r32(first + 0xE70)) return;
    rt_guest_call(c, kLoadAbility, loader);
    if (const u32 other = r32(second + 0xE70)) rt_guest_call(c, kLoadAbility, other);
    c->pc = c->r[14];
}

void skip(CPU *c) {
    if (acting(c)) c->pc = c->r[14];
}
void on_riding_valid(CPU *c) {
    if (acting(c)) give(c, 0);
}
void on_drop_active(CPU *c) {  // the button on the screen is lit for the first's ability only
    if (acting(c)) give(c, 1);
}
void on_drop_pushed(CPU *c) {
    if (acting(c)) give(c, dropping);
}

void on_share_data(CPU *c) {  // one player's worth of lives, stars and stickers for both
    if (acting(c)) give(c, p2.first + 0xB8);
}
void on_can_enter_door(CPU *c) {  // a flag that never holds
    if (!acting(c)) return;
    w32(scratch + 0x40, 0);
    give(c, scratch + 0x40);
}

}  // namespace

void init() {
    const char *mode = getenv("RECOMP_KIRBY2");
    if (g_game.program_id != 0x0004000000183600ull || (mode && !strcmp(mode, "0"))) return;
    u32 sum = 2166136261u;
    for (u32 at : kKnown) sum = (sum ^ r32(at)) * 16777619u;
    if (sum != kKnownSum) {
        LOG("[kirby2] another version of the game (%08x): no second Kirby\n", sum);
        return;
    }
    probing = mode && !strcmp(mode, "probe");
    forced = mode && !strcmp(mode, "1");
    if (const char *s = getenv("RECOMP_KIRBY2_NO")) without = s;
    if (const char *s = getenv("RECOMP_KIRBY2_INPUT")) parse_script(s);
    scratch = mem::hle_alloc(0x1000);

    rt_add_dispatch_hook(kManagerCreate, on_create);
    const char *net = getenv("PLANETPORT_COOP");
    if ((forced || (net && *net && strcmp(net, "0"))) && on("memory")) {
        rt_add_dispatch_hook(kHeapRange, on_heap_range);
        roomy = true;
    }
    if (probing) {
        rt_add_dispatch_hook(kFrameEnd, on_step);
        return;
    }
    for (u32 step : kSteps) rt_add_dispatch_hook(step, on_step);
    rt_add_dispatch_hook(kManagerLeave, on_leave);
    rt_add_dispatch_hook(kManagerDestroy, on_destroy);
    rt_add_dispatch_hook(kManagerDtor, on_dtor);
    if (on("load")) rt_add_dispatch_hook(kLoadAbility, on_load_ability);
    if (on("input")) rt_add_dispatch_hook(kPadUpdate, on_pad);
    if (on("camera")) rt_add_dispatch_hook(kCameraTarget, skip);
    if (on("hud"))
        for (u32 f : kHud) rt_add_dispatch_hook(f, skip);
    if (on("buttons")) {
        for (u32 f : kButtons) rt_add_dispatch_hook(f, skip);
        rt_add_dispatch_hook(kDropActive, on_drop_active);
        rt_add_dispatch_hook(kDropPushed, on_drop_pushed);
    }
    if (on("share")) rt_add_dispatch_hook(kShareData, on_share_data);
    if (on("ride")) rt_add_dispatch_hook(kRidingValid, on_riding_valid);
    if (on("death")) rt_add_dispatch_hook(kDeathChecksOn, skip);  // (each change of state turns them on)
    if (on("doors")) rt_add_dispatch_hook(kCanEnterDoor, on_can_enter_door);
    hooked = true;
    LOG("[kirby2] ready%s%s\n", without.empty() ? "" : ", without ", without.c_str());
}

bool ready() { return hooked; }
bool needs_restart() { return hooked && !roomy; }

}  // namespace kirby2
