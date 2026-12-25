// The hard story's rules (story.h), for Kirby: Planet Robobot (Europe): what changes in the game when the story is
// played on Hard. Each rule is a dispatch hook on one of the game's own functions that changes its argument or its
// result; the hooked functions are listed in games/0004000000183600/dispatched.txt. The rules apply in the story
// only: the Arenas, Meta Knightmare Returns, the theater and the sub-games keep the game's own.
//
// RECOMP_STORY_TRACE=1 logs every hit, heal, invulnerability and health set up, with the values before and after
// (in the original story too, where nothing is changed).
//
// The choice of the story in the game (story_choice.h) is here too: asked when the title screen makes way for the
// file choice, where the game is made to put its save away and read the other story's.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <vector>

#include "frontend.h"
#include "kernel.h"
#include "loader.h"
#include "settings.h"
#include "story.h"
#include "story_choice.h"

namespace story {
namespace {

// ---- the rules (percentages of the game's own values)
constexpr int kDamagePct = 200;           // damage to Kirby, on foot or in the armor
constexpr int kHealPct = 50;              // food and drinks (Maxim Tomatoes still heal everything)
constexpr int kInvinciblePct = 59;        // the time without damage after a hit: 135 frames -> 80
constexpr int kBossHealthPct = 175;
constexpr int kMidBossHealthPct = 150;
constexpr int kEnemyHealthPct = 150;
constexpr int kExtraPlayerHealthPct = 150;  // on top of those, with two players or more
constexpr bool kExBosses = false;         // the EX bosses of Meta Knightmare Returns in the story

// The game makes hits weaker when Kirby has little health left; the rules undo it.
constexpr float kPinchRate = 0.3f, kPinchDamage = 0.7f;
constexpr float kWeakRate = 0.5f, kWeakDamage = 0.8f;

// Enemies with 1 point are made to fall at the first touch, and those with 999 never: both are left alone.
constexpr u32 kFragileHealth = 1, kEndlessHealth = 999;

// ---- the game's functions
constexpr u32 kHealthReset = 0x0055e0dc;       // (health, points): sets the maximum and fills it
constexpr u32 kHealthDecDecimal = 0x0055e440;  // (health, tenths *)
constexpr u32 kHealthDecInt = 0x0055e334;      // (health, points)
constexpr u32 kHealthIncInt = 0x0055e3c4;      // (health, points)
constexpr u32 kSetInvincible = 0x0043d55c;     // (invincible, frames): after a hit
constexpr u32 kBossRetries = 0x00574fc0;       // (retry counts, kind): the defeats that weaken a boss
constexpr u32 kStageRetries = 0x004b0ab4;      // (component): the defeats that give Kirby more health
constexpr u32 kIsEx = 0x004fd16c;              // (context): whether the bosses are the EX ones
constexpr u32 kIsStory = 0x001fd2ec;           // (context): the game's own test (called, not hooked)
constexpr u32 kTitleEnd = 0x0018c84c;          // (scene state, what comes next): once, when the title is left
constexpr u32 kMountSave = 0x0019ebd8;         // (save files): the first thing done with the save at boot
constexpr u32 kSaveJob = 0x001bd2dc;           // (save manager, archive, job): queued for the save thread (called)
constexpr u32 kSaveBusy = 0x001bd4fc;          // (save manager): jobs still to do (called)
constexpr u32 kSaveManager = 0x00105ec8;       // (application) (called)
constexpr u32 kSaveStorage = 0x00105ed8;       // (application) (called)
constexpr u32 kSaveData = 0x004be77c;          // (storage): the save in memory (called)

// Where kHealthReset and the retry counts are called from (the return address says whose health it is)
constexpr u32 kFromHero = 0x00432a08;
constexpr u32 kFromHeroMaximum = 0x004404b8;
constexpr u32 kFromBoss = 0x00579528;
constexpr u32 kFromEnemy = 0x0058c084;
constexpr u32 kFromShootEnemy = 0x0057bc00;
constexpr u32 kFromHandicap = 0x0059e5e4;
constexpr u32 kFromStageRetries = 0x00440464;
constexpr u32 kFromHalberdDamage = 0x0045dcc8;  // (a hit that the game does not weaken)

// ---- its objects: each starts with its scene's component, which starts with the scene's context
constexpr u32 kHeroHealth = 0xa0;
constexpr u32 kBossHandicap = 0x8c;
constexpr u32 kHandicapType = 4;
enum HandicapType { HANDICAP_NONE = 0, HANDICAP_MID_BOSS = 3 };  // (the others are bosses)
constexpr u32 kHealthNow = 0, kHealthMax = 8;                    // in tenths of a point
constexpr u32 kApplication = 0x0070a7f0;                         // (a pointer to it)
constexpr u32 kTitleToMenu = 1;                                  // kTitleEnd's other value is the opening movie
constexpr u32 kSaveDataSize = 0x73f0;                            // in memory: the file, then the session's own data
constexpr u32 kSaveRequested = 0x5b98;                           // (byte) the game means to save
constexpr u32 kJobResults = 0x220, kJobResultSize = 12;          // for each archive, how its last job went (byte: well)
enum SaveArchive { SAVE_DATA, EXTRA_DATA };
enum SaveJob { JOB_MOUNT, JOB_UNMOUNT, JOB_UNMOUNT_IF_MOUNTED, JOB_FORMAT, JOB_CREATE, JOB_LOAD, JOB_SAVE, JOB_CREATE_EXTRA };

// The first eight instructions of each function above, hashed: another version of the game has other code there.
constexpr struct {
    u32 addr, hash;
} kPrints[] = {
    {kHealthReset, 0x09c2a714},  {kHealthDecDecimal, 0x74ac0af8}, {kHealthDecInt, 0xa7a0e4cf},
    {kHealthIncInt, 0x852dc2d3}, {kSetInvincible, 0x0234a73c},    {kBossRetries, 0xf5c63a46},
    {kStageRetries, 0x732ccfaa}, {kIsEx, 0xcf9519b0},             {kIsStory, 0xd0964a13},
    {kTitleEnd, 0x1d2ab9c4},     {kMountSave, 0x8c63ab9e},        {kSaveJob, 0x6756880a},
    {kSaveBusy, 0xa7bfe1d2},     {kSaveManager, 0x51f45b42},      {kSaveStorage, 0xa257e77d},
    {kSaveData, 0x141647c6},
};

u32 fingerprint(u32 addr) {  // FNV-1a
    u32 h = 0x811c9dc5;
    for (u32 i = 0; i < 32; i++) h = (h ^ r8(addr + i)) * 0x01000193;
    return h;
}

bool tracing;
bool ex_bosses = kExBosses;
u32 scratch;  // guest memory for a changed amount: the game's own may be read again

bool hard_story(CPU *c, u32 context) { return active() == HARD && context && rt_guest_call(c, kIsStory, context); }
bool hard_story_of(CPU *c, u32 object) {  // an object that starts with the component
    const u32 component = object ? r32(object) : 0;
    return component && hard_story(c, r32(component));
}

u32 percent_up(u32 v, int pct) { return (u32)(((u64)v * pct + 99) / 100); }

void return_value(CPU *c, u32 v) {
    c->r[0] = v;
    c->pc = c->r[14];
}

// With the trace on, runs the function here to log the health before and after it.
void trace_health(CPU *c, const char *what, u32 given, u32 used) {
    if (!tracing) return;
    const u32 health = c->r[0], before = r32(health + kHealthNow);
    rt_guest_call(c, c->pc, health, c->r[1]);
    LOG("[story] %s %08x: %u.%u -> %u.%u points, health %u -> %u of %u (tenths)\n", what, health, given / 10, given % 10,
        used / 10, used % 10, before, r32(health + kHealthNow), r32(health + kHealthMax));
    c->pc = c->r[14];
}

// ---- Kirby's health, by address (the health object does not say whose it is)
struct Hero {
    u32 health, object;
} heroes[4];
u32 next_hero;

void forget_hero(u32 health) {
    for (Hero &h : heroes)
        if (h.health == health) h = {};
}
void remember_hero(u32 health, u32 object) {
    forget_hero(health);
    for (Hero &h : heroes)
        if (!h.health) {
            h = {health, object};
            return;
        }
    heroes[next_hero++ % std::size(heroes)] = {health, object};
}
u32 hero_of(u32 health) {
    for (const Hero &h : heroes)
        if (h.health == health && r32(h.object + kHeroHealth) == health) return h.object;
    return 0;
}

// ---- hooks
void on_health_reset(CPU *c) {
    const u32 health = c->r[0], points = c->r[1], from = c->r[14], owner = c->r[4];
    const char *who;
    int pct = 100;
    switch (from) {
    case kFromHero: remember_hero(health, owner), who = "Kirby"; break;
    case kFromHeroMaximum: remember_hero(health, r32(owner)), who = "Kirby (maximum)"; break;
    case kFromBoss: {
        forget_hero(health);
        const u32 type = r32(r32(owner + kBossHandicap) + kHandicapType);
        who = type == HANDICAP_MID_BOSS ? "mid-boss" : type == HANDICAP_NONE ? "boss (staged)" : "boss";
        pct = type == HANDICAP_MID_BOSS ? kMidBossHealthPct : type == HANDICAP_NONE ? 100 : kBossHealthPct;
        break;
    }
    case kFromEnemy:
    case kFromShootEnemy:
        forget_hero(health);
        who = "enemy";
        pct = points <= kFragileHealth || points >= kEndlessHealth ? 100 : kEnemyHealthPct;
        break;
    default: return;  // (scenery, and what the game's scripts set themselves)
    }
    if (pct != 100 && hard_story_of(c, owner)) {
        c->r[1] = percent_up(points, pct);
        if (players() >= 2) c->r[1] = percent_up(c->r[1], kExtraPlayerHealthPct);
    }
    if (tracing) LOG("[story] health of %s %08x: %u -> %u points\n", who, health, points, c->r[1]);
}

void on_health_dec(CPU *c) {
    const u32 health = c->r[0], hero = hero_of(health), tenths = r32(c->r[1]);
    u32 used = tenths;
    if (hero && (s32)tenths > 0 && hard_story_of(c, hero)) {
        float scale = kDamagePct / 100.0f;
        if (c->r[14] != kFromHalberdDamage) {
            const float rate = (float)r32(health + kHealthNow) / (float)std::max(r32(health + kHealthMax), 1u);
            if (rate <= kPinchRate) scale /= kPinchDamage;
            else if (rate <= kWeakRate) scale /= kWeakDamage;
        }
        used = (u32)std::lround(std::min(tenths, 1000000u) * scale);
        w32(scratch, used);
        c->r[1] = scratch;
    }
    trace_health(c, hero ? "hit on Kirby" : "hit on", tenths, used);
}

void on_health_dec_points(CPU *c) {
    const u32 hero = hero_of(c->r[0]), points = c->r[1];
    if (hero && (s32)points > 0 && hard_story_of(c, hero)) c->r[1] = percent_up(std::min(points, 100000u), kDamagePct);
    trace_health(c, hero ? "hit on Kirby" : "hit on", points * 10, c->r[1] * 10);
}

void on_health_inc(CPU *c) {
    const u32 hero = hero_of(c->r[0]), points = c->r[1];
    if (hero && (s32)points > 0 && hard_story_of(c, hero)) c->r[1] = percent_up(points, kHealPct);
    trace_health(c, hero ? "heal of Kirby" : "heal of", points * 10, c->r[1] * 10);
}

void on_set_invincible(CPU *c) {
    const u32 frames = c->r[1];
    // (which scene: Kirby's last known object, as the invincibility does not point to it)
    for (const Hero &h : heroes)
        if (h.health && hero_of(h.health) && hard_story_of(c, h.object)) {
            c->r[1] = (frames * kInvinciblePct + 50) / 100;
            break;
        }
    if (tracing) LOG("[story] invincible: %u -> %u frames\n", frames, c->r[1]);
}

void on_boss_retries(CPU *c) {
    if (c->r[14] == kFromHandicap && hard_story_of(c, c->r[0])) return_value(c, 0);
}

void on_stage_retries(CPU *c) {
    if (c->r[14] == kFromStageRetries && hard_story(c, r32(c->r[0]))) return_value(c, 0);
}

void on_is_ex(CPU *c) {
    if (hard_story(c, c->r[0])) return_value(c, 1);
}

// ---- the choice of the story
std::vector<u8> new_save;  // the save data in memory as the game sets it up at boot, before it reads the file

u32 save_manager(CPU *c) { return rt_guest_call(c, kSaveManager, r32(kApplication)); }
u32 save_data(CPU *c) { return rt_guest_call(c, kSaveData, rt_guest_call(c, kSaveStorage, r32(kApplication))); }

bool save_idle(CPU *c) {  // waits for the game's save thread, 20 seconds at most
    const CPU saved = *c;
    for (int i = 0; i < 1250; i++) {
        if (!(rt_guest_call(c, kSaveBusy, save_manager(c)) & 0xff)) return true;
        c->r[0] = 16'000'000, c->r[1] = 0;
        rt_svc(c, 0x0A);  // SleepThread
        *c = saved;
    }
    return false;
}
bool save_job(CPU *c, SaveArchive archive, SaveJob job) {
    const u32 manager = save_manager(c);
    rt_guest_call(c, kSaveJob, manager, archive, job);
    const bool done = save_idle(c), well = done && r8(manager + kJobResults + archive * kJobResultSize);
    if (tracing) LOG("[story] save job %d.%d: %s\n", archive, job, well ? "ok" : done ? "refused" : "stuck");
    return well;
}

// From this story's save to another's, with the game's own jobs, in the order it does them at boot.
bool change_save(CPU *c, int story) {
    if (new_save.empty() || !save_idle(c)) return false;
    const u32 data = save_data(c);
    if (r8(data + kSaveRequested) && !save_job(c, SAVE_DATA, JOB_SAVE)) return false;  // (what this story still had to write)
    save_job(c, SAVE_DATA, JOB_UNMOUNT_IF_MOUNTED);
    save_job(c, EXTRA_DATA, JOB_UNMOUNT);
    change(story);
    // Nothing of the other story stays in memory: a file with no save behind it must be a new one.
    for (u32 i = 0; i < kSaveDataSize; i++) w8(data + i, new_save[i]);
    if (!save_job(c, EXTRA_DATA, JOB_MOUNT) && save_job(c, EXTRA_DATA, JOB_CREATE_EXTRA)) save_job(c, EXTRA_DATA, JOB_MOUNT);
    if (save_job(c, SAVE_DATA, JOB_MOUNT)) return save_job(c, SAVE_DATA, JOB_LOAD);
    std::error_code ec;
    if (std::filesystem::exists(kernel::save_root() + "/savedata/savedata.dat", ec) || ec) return false;  // (never formatted over)
    return save_job(c, SAVE_DATA, JOB_FORMAT) && save_job(c, SAVE_DATA, JOB_MOUNT) && save_job(c, SAVE_DATA, JOB_CREATE);
}

void on_mount_save(CPU *c) {
    if (!new_save.empty()) return;
    const u32 data = save_data(c);
    new_save.resize(kSaveDataSize);
    for (u32 i = 0; i < kSaveDataSize; i++) new_save[i] = r8(data + i);
}

void on_title_end(CPU *c) {
    if (c->r[1] != kTitleToMenu || !g_settings.story_choice) return;
    const int story = ask(c, active());
    if (story == active()) return;
    if (change_save(c, story)) return;
    LOG("[story] the other save could not be read here: starting again\n");
    change(story);
    frontend_restart();
}

}  // namespace

void install_rules() {
    if (g_game.program_id != kPlanetRobobot) return;
    for (const auto &p : kPrints)
        if (fingerprint(p.addr) != p.hash) {
            LOG("[story] unexpected code at %08x (another version of the game?): the hard story's rules are off\n",
                p.addr);
            return;
        }
    tracing = getenv("RECOMP_STORY_TRACE") != nullptr;
    if (const char *v = getenv("RECOMP_STORY_EX")) ex_bosses = atoi(v) != 0;  // (tests)
    scratch = mem::hle_alloc(4, 4);
    rt_add_dispatch_hook(kHealthReset, on_health_reset);
    rt_add_dispatch_hook(kHealthDecDecimal, on_health_dec);
    rt_add_dispatch_hook(kHealthDecInt, on_health_dec_points);
    rt_add_dispatch_hook(kHealthIncInt, on_health_inc);
    rt_add_dispatch_hook(kSetInvincible, on_set_invincible);
    rt_add_dispatch_hook(kBossRetries, on_boss_retries);
    rt_add_dispatch_hook(kStageRetries, on_stage_retries);
    if (ex_bosses) rt_add_dispatch_hook(kIsEx, on_is_ex);
    rt_add_dispatch_hook(kMountSave, on_mount_save);
    rt_add_dispatch_hook(kTitleEnd, on_title_end);
    LOG("[story] rules ready%s%s\n", active() == HARD ? "" : g_settings.story_choice ? " (to be chosen)" : " (trace only)",
        ex_bosses ? ", EX bosses" : "");
}

}  // namespace story
