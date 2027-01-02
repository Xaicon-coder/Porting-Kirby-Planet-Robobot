#include "lag.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace std::chrono;

namespace lag {
namespace {
constexpr auto kHeld = milliseconds(200), kLost = milliseconds(1000);
constexpr int kOtherColour = 24;  // (sum over the channels)
struct Press { double read, picture, shown; int vblanks; };  // ms from the press; VBlanks from the reading to the picture
struct State {
    bool on = false, exits = false;
    u32 button = 0;
    int x = 0, y = 0, wanted = 60, lost = 0, n = 0;
    u64 from = 0;  // the first VBlank with a press
    milliseconds apart{400};
    steady_clock::time_point at;       // the press
    bool read = false, seen = false, done = true;
    steady_clock::time_point read_at, seen_at;
    u64 read_vblank = 0, vblank = 0;
    u32 colour = 0, before = 0;
    std::vector<Press> presses;
};
State &state() {
    static State s = [] {
        State s;
        const char *e = getenv("RECOMP_LAG");
        char name[16] = {};
        if (!e || sscanf(e, "%15[A-Z]@%d/%d:%d", name, &s.x, &s.y, &s.wanted) < 3) return s;
        static const struct { const char *name; u32 bit; } kButtons[] = {
            {"A", 1u << 0}, {"B", 1u << 1}, {"SELECT", 1u << 2}, {"START", 1u << 3}, {"RIGHT", 1u << 4}, {"LEFT", 1u << 5},
            {"UP", 1u << 6}, {"DOWN", 1u << 7}, {"R", 1u << 8}, {"L", 1u << 9}, {"X", 1u << 10}, {"Y", 1u << 11}};
        for (auto &b : kButtons)
            if (!strcmp(name, b.name)) s.button = b.bit;
        s.on = s.button && s.x >= 0 && s.x < 400 && s.y >= 0 && s.y < 240 && s.wanted > 0;
        s.exits = getenv("RECOMP_LAG_EXIT") != nullptr;
        if (const char *v = getenv("RECOMP_LAG_FROM")) s.from = strtoull(v, nullptr, 10);
        if (const char *v = getenv("RECOMP_LAG_APART")) s.apart = milliseconds(std::max(atoi(v), 50));
        s.at = steady_clock::now() + seconds(5);  // (the game starts)
        return s;
    }();
    return s;
}
double ms(steady_clock::duration d) { return duration<double, std::milli>(d).count(); }
void report(const State &s) {
    const auto line = [&](const char *what, double Press::*m) {
        std::vector<double> v;
        for (const Press &p : s.presses) v.push_back(p.*m);
        std::sort(v.begin(), v.end());
        double sum = 0;
        for (double x : v) sum += x;
        LOG("[lag] %s: average %.1f ms, median %.1f, from %.1f to %.1f\n", what, sum / v.size(), v[v.size() / 2], v.front(), v.back());
    };
    LOG("[lag] %zu presses, %d without an answer\n", s.presses.size(), s.lost);
    if (s.presses.empty()) return;
    line("press to reading", &Press::read);
    line("press to new picture", &Press::picture);
    line("press to picture handed over", &Press::shown);
    int count[8] = {};
    for (const Press &p : s.presses) count[std::clamp(p.vblanks, 0, 7)]++;
    LOG("[lag] VBlanks from the reading to the picture: 0: %d, 1: %d, 2: %d, 3: %d, 4: %d, more: %d\n", count[0], count[1], count[2],
        count[3], count[4], count[5] + count[6] + count[7]);
}
// the next press: presses fall evenly over two VBlanks' time, whatever the period of the pictures
void next(State &s) {
    s.n++;
    const double part = s.n * 0.6180339887498949;
    s.at = steady_clock::now() + s.apart + duration_cast<steady_clock::duration>(duration<double, std::milli>((part - (int)part) * 33.43));
    s.read = s.seen = false;
    s.done = true;
    if ((int)s.presses.size() + s.lost < s.wanted) return;
    report(s);
    s.on = false;
    if (s.exits) rt_exit(0);
}
}  // namespace

bool on() { return state().on; }

void poll(u32 &buttons) {
    State &s = state();
    if (!s.on) return;
    const auto now = steady_clock::now();
    if (now < s.at || s.vblank < s.from) return;
    if (!s.read) {
        if (s.at + kHeld < now) s.at = now;  // (the first one, with RECOMP_LAG_FROM)
        s.read = true;
        s.done = false;
        s.read_at = now;
        s.read_vblank = s.vblank + 1;  // (read at the VBlank that is starting)
        s.before = s.colour;
    }
    if (now < s.at + kHeld) buttons |= s.button;
    if (!s.done && now > s.at + kLost) {
        s.lost++;
        LOG("[lag] press %d: no answer, colour %06x\n", s.n, s.before & 0xFFFFFF);
        next(s);
    }
}

void image(const u32 *px, int w, int h, int pitch) {
    State &s = state();
    if (!s.on || !px) return;
    s.colour = px[(size_t)(s.y * h / 240) * pitch + s.x * w / 400];
    if (!s.read || s.seen || s.done) return;
    int other = 0;
    for (int c = 0; c < 24; c += 8) other += abs((int)(s.colour >> c & 0xFF) - (int)(s.before >> c & 0xFF));
    if (other < kOtherColour) return;
    s.seen = true;
    s.seen_at = steady_clock::now();
}

void presented(u64 vblank) {
    State &s = state();
    if (!s.on) return;
    s.vblank = vblank;
    if (!s.seen || s.done) return;
    s.presses.push_back({ms(s.read_at - s.at), ms(s.seen_at - s.at), ms(steady_clock::now() - s.at), (int)(vblank - s.read_vblank)});
    LOG("[lag] press %d: %.1f ms, colour %06x then %06x\n", s.n, s.presses.back().shown, s.before & 0xFFFFFF, s.colour & 0xFFFFFF);
    next(s);
}
}  // namespace lag
