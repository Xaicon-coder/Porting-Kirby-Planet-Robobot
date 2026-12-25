#include "coop.h"

#ifdef PLANETPORT_RETE
#include <atomic>
#include <fstream>
#include <mutex>

#include "audio/host.h"
#include "partita.h"

namespace coop {

namespace {
rete::Ospitante &host() {
    static auto *h = new rete::Ospitante;  // never destroyed: the audio thread may outlive static destructors
    return *h;
}
bool is_open;  // (UI thread)
std::atomic<bool> linked;
bool wanted[2];
std::atomic<u32> pad_buttons, pad_stick;
std::string invite_written;

void on_audio(const audio::hle::Sample *s, size_t n) {
    static_assert(sizeof(*s) == 4);
    if (linked) host().audio(reinterpret_cast<const int16_t *>(s), n);
}
const char *env(const char *name) {
    const char *v = getenv(name);
    return v && *v && std::string(v) != "0" ? v : nullptr;
}
}  // namespace

bool available() { return true; }

void init() {
    if (env("PLANETPORT_COOP") && !open()) LOG("[coop] %s\n", host().stato().messaggio.c_str());
}

bool open() {
    if (is_open) return true;
    const char *port = env("PLANETPORT_COOP_PORT");
    const bool internet = !env("PLANETPORT_COOP_LOCAL");
    is_open = host().apri(port ? (u16)atoi(port) : rete::kPortaPredefinita, internet);
    if (is_open) audio::hle::g_host_tap = on_audio;
    return is_open;
}

void close() {
    audio::hle::g_host_tap = nullptr;
    linked = false;
    pad_buttons = pad_stick = 0;
    host().chiudi();
    is_open = false;
    invite_written.clear();
}

View view() {
    const rete::Stato s = host().stato();
    View v;
    v.open = is_open;
    v.connected = s.fase == rete::Fase::COLLEGATI;
    v.message = s.messaggio;
    if (is_open) v.invite = host().invito();
    if (v.connected && s.ritardo_ms >= 0)
        v.details = std::to_string(s.ritardo_ms) + " ms, " + std::to_string(s.kbit / 1000) + "." +
                    std::to_string(s.kbit / 100 % 10) + " Mbit/s";
    return v;
}

bool connected() { return linked; }

bool wants_screen(int screen) { return linked && wanted[screen]; }

void screen(int screen, const u32 *rgba, int w, int h, int pitch) {
    if (!linked) return;
    host().schermo(screen, rgba, w, h, pitch);
    wanted[screen] = false;
}

void frame() {
    if (linked) host().fotogramma();
}

void poll() {
    if (!is_open) return;
    const bool now = host().stato().fase == rete::Fase::COLLEGATI;
    if (now != linked) {
        LOG("[coop] the second player %s\n", now ? "is in" : "left");
        wanted[0] = wanted[1] = now;
        linked = now;
    }
    const rete::Comandi c = host().comandi();
    pad_buttons = c.tasti;
    pad_stick = (u16)c.cx | (u32)(u16)c.cy << 16;
    if (const char *path = env("PLANETPORT_COOP_INVITE"); path && g_frame % 30 == 0) {
        const bool local = env("PLANETPORT_COOP_LOCAL");
        if (const std::string i = local ? host().invito_locale() : host().invito(); !i.empty() && i != invite_written) {
            std::ofstream(path) << i << "\n";
            invite_written = i;
        }
    }
}

Pad second_pad() {
    const u32 s = pad_stick;
    return {pad_buttons, (s16)(s & 0xffff), (s16)(s >> 16)};
}

bool shared_pad() {
    static const bool on = env("PLANETPORT_COOP_SHARED");
    return on;
}

}  // namespace coop
#else
namespace coop {
bool available() { return false; }
void init() {}
bool open() { return false; }
void close() {}
View view() { return {}; }
bool connected() { return false; }
bool wants_screen(int) { return false; }
void screen(int, const u32 *, int, int, int) {}
void frame() {}
void poll() {}
Pad second_pad() { return {}; }
bool shared_pad() { return false; }
}  // namespace coop
#endif
