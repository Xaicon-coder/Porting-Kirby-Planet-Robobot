// Launcher di PlanetPort per computer (vedi launcher_pc.h). Si disegna con il renderer di SDL e con lo stesso testo
// del menu in gioco (runtime/text.h); si usa con mouse, tastiera o controller.
#include "launcher_pc.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <vector>

#include <unistd.h>

#include "aggiorna.h"
#include "../prepara/prepara.h"
#include "lang.h"
#include "loader.h"
#include "platform.h"
#include "settings.h"
#include "story.h"
#include "text.h"

extern char **g_argv;

namespace launcher_pc {
namespace {

const unsigned char kIcona[] = {
#include "icona.inc"
};

bool italiano() { return lang::italian(); }

// ---- finestra e disegno
SDL_Window *fin;
SDL_Renderer *ren;
SDL_Texture *logo;
std::vector<SDL_Gamepad *> pad;
float k = 1, W = 0, H = 0;  // k: pixel per unità; W x H: finestra in pixel

using Colore = SDL_FColor;
constexpr Colore rgb(unsigned c, float a = 1) { return {(c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, a}; }
constexpr Colore kSfondo1 = rgb(0x2B1B5A), kSfondo2 = rgb(0x120A2E), kRosa = rgb(0xF5568F), kViola = rgb(0x9A2C93),
                 kPesca = rgb(0xFF9A9E), kAzzurro = rgb(0x5FD9FF), kBianco = rgb(0xFFFFFF), kGrigio = rgb(0xB9B0D6);

std::map<std::string, text::Texture> testi;
void svuota_testi() {
    for (auto &[c, t] : testi) SDL_DestroyTexture(t.tex);
    testi.clear();
}
const text::Texture &testo(const std::string &s, float px, Colore c, bool grassetto) {
    char chiave[64];
    snprintf(chiave, sizeof chiave, "|%.1f|%d|%d|%d|%d", px, (int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255), grassetto);
    if (auto it = testi.find(s + chiave); it != testi.end()) return it->second;
    if (testi.size() > 500) svuota_testi();
    const SDL_Color c8{(Uint8)(c.r * 255), (Uint8)(c.g * 255), (Uint8)(c.b * 255), 255};
    return testi[s + chiave] = text::render(ren, s, px, c8, grassetto);
}
enum Allinea { SX, CENTRO, DX };
// scrive s con il centro della riga a y; dimensione in unità
float scrivi(const std::string &s, float x, float y, float dim, Colore c, bool grassetto = false, Allinea a = SX) {
    if (s.empty()) return 0;
    const text::Texture &t = testo(s, dim * k, c, grassetto);
    if (!t.tex) return 0;
    const SDL_FRect d{std::round(x - (a == CENTRO ? t.w / 2.0f : a == DX ? (float)t.w : 0)), std::round(y - t.h / 2.0f), (float)t.w, (float)t.h};
    SDL_RenderTexture(ren, t.tex, nullptr, &d);
    return (float)t.w;
}
std::vector<std::string> a_capo(const std::string &s, float dim, float largo) {
    std::vector<std::string> righe;
    std::string riga;
    for (size_t i = 0; i < s.size();) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        const std::string parola = s.substr(i, j - i), nuova = riga.empty() ? parola : riga + " " + parola;
        if (!riga.empty() && text::width(nuova, dim * k, false) > largo) righe.push_back(riga), riga = parola;
        else riga = nuova;
        i = j + 1;
    }
    if (!riga.empty()) righe.push_back(riga);
    return righe;
}

// un rettangolo arrotondato con i bordi sfumati di un pixel; il colore va da a (sinistra) a b (destra)
void riquadro(const SDL_FRect &r, float raggio, Colore a, Colore b) {
    if (r.w <= 0 || r.h <= 0) return;
    raggio = std::min({raggio, r.w / 2, r.h / 2});
    constexpr int kArco = 8;
    std::vector<SDL_Vertex> v;
    std::vector<int> ix;
    auto colore = [&](float x) {
        const float t = std::clamp((x - r.x) / r.w, 0.0f, 1.0f);
        return Colore{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
    };
    v.push_back({{r.x + r.w / 2, r.y + r.h / 2}, colore(r.x + r.w / 2), {}});
    const SDL_FPoint centri[4] = {{r.x + r.w - raggio, r.y + r.h - raggio}, {r.x + raggio, r.y + r.h - raggio},
                                  {r.x + raggio, r.y + raggio}, {r.x + r.w - raggio, r.y + raggio}};
    for (int q = 0; q < 4; q++)
        for (int i = 0; i <= kArco; i++) {
            const float g = (q + (float)i / kArco) * (float)M_PI / 2, cx = std::cos(g), cy = std::sin(g);
            const float dentro = std::max(0.0f, raggio - 0.5f), fuori = raggio + 0.5f;
            const SDL_FPoint pd{centri[q].x + cx * dentro, centri[q].y + cy * dentro}, pf{centri[q].x + cx * fuori, centri[q].y + cy * fuori};
            Colore c = colore(pd.x);
            v.push_back({pd, c, {}});
            c.a = 0;
            v.push_back({pf, c, {}});
        }
    const int n = 4 * (kArco + 1);
    for (int i = 0; i < n; i++) {
        const int d0 = 1 + 2 * i, d1 = 1 + 2 * ((i + 1) % n);
        ix.insert(ix.end(), {0, d0, d1, d0, d0 + 1, d1, d1, d0 + 1, d1 + 1});
    }
    SDL_RenderGeometry(ren, nullptr, v.data(), (int)v.size(), ix.data(), (int)ix.size());
}
void riquadro(const SDL_FRect &r, float raggio, Colore c) { riquadro(r, raggio, c, c); }

void sfondo() {
    SDL_Vertex v[4] = {{{0, 0}, kSfondo1, {}}, {{W, 0}, rgb(0x1F1346), {}}, {{0, H}, rgb(0x1F1346), {}}, {{W, H}, kSfondo2, {}}};
    const int ix[6] = {0, 1, 2, 1, 3, 2};
    SDL_RenderGeometry(ren, nullptr, v, 4, ix, 6);
    static const float stelle[][3] = {{0.93f, 0.05f, 3}, {0.97f, 0.44f, 2}, {0.62f, 0.035f, 1.5f}, {0.27f, 0.79f, 2}, {0.985f, 0.72f, 1.5f}};
    for (auto &s : stelle) riquadro({s[0] * W - s[2] * k, s[1] * H - s[2] * k, 2 * s[2] * k, 2 * s[2] * k}, s[2] * k, rgb(0xFFFFFF, 0.55f));
}

void apri_finestra() {
    if (fin) return;
    SDL_SetHint(SDL_HINT_APP_NAME, "PlanetPort");
#ifdef _WIN32
    // (come frontend_init: la ricerca dei controller DirectInput può fermare l'avvio per 30 secondi)
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) FATAL("SDL_Init: %s\n", SDL_GetError());
    fin = SDL_CreateWindow("PlanetPort", 1120, 700, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!fin) FATAL("SDL_CreateWindow: %s\n", SDL_GetError());
    SDL_SetWindowMinimumSize(fin, 800, 500);
    ren = SDL_CreateRenderer(fin, nullptr);
    if (!ren) FATAL("SDL_CreateRenderer: %s\n", SDL_GetError());
    SDL_SetRenderVSync(ren, 1);
    if (SDL_Surface *s = SDL_LoadPNG_IO(SDL_IOFromConstMem(kIcona, sizeof kIcona), true)) {
        SDL_SetWindowIcon(fin, s);
        logo = SDL_CreateTextureFromSurface(ren, s);
        SDL_DestroySurface(s);
    }
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    for (int i = 0; i < n; i++)
        if (SDL_Gamepad *g = SDL_OpenGamepad(ids[i])) pad.push_back(g);
    SDL_free(ids);
}
void chiudi_finestra() {
    svuota_testi();
    for (SDL_Gamepad *g : pad) SDL_CloseGamepad(g);
    pad.clear();
    if (logo) SDL_DestroyTexture(logo);
    logo = nullptr;
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(fin);
    ren = nullptr;
    fin = nullptr;
}
void inizia_fotogramma() {
    int w = 0, h = 0;
    SDL_GetCurrentRenderOutputSize(ren, &w, &h);
    if ((float)w != W || (float)h != H) svuota_testi();
    W = (float)w, H = (float)h;
    k = std::max(0.4f, std::min(W / 1120, H / 700));
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    sfondo();
}
void disegna_logo(float x, float y, float lato) {
    const SDL_FRect d{x, y, lato, lato};
    if (logo) SDL_RenderTexture(ren, logo, nullptr, &d);
}

// ---- comandi: gli eventi di mouse, tastiera e controller come poche azioni
enum Azione { NIENTE, SU, GIU, SINISTRA, DESTRA, CONFERMA, INDIETRO, SCHEDA_PRIMA, SCHEDA_DOPO, GIOCA_ORA };
// Conferma è il tasto che il controller chiama A (o Croce)
bool e_conferma(SDL_Gamepad *g, SDL_GamepadButton b) {
    const SDL_GamepadButtonLabel l = SDL_GetGamepadButtonLabel(g, b);
    if (l == SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) return b == SDL_GAMEPAD_BUTTON_SOUTH;
    return l == SDL_GAMEPAD_BUTTON_LABEL_A || l == SDL_GAMEPAD_BUTTON_LABEL_CROSS;
}
Azione azione(const SDL_Event &ev) {
    if (ev.type == SDL_EVENT_KEY_DOWN) switch (ev.key.scancode) {
        case SDL_SCANCODE_UP: return SU;
        case SDL_SCANCODE_DOWN: return GIU;
        case SDL_SCANCODE_LEFT: return SINISTRA;
        case SDL_SCANCODE_RIGHT: return DESTRA;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
        case SDL_SCANCODE_SPACE: return CONFERMA;
        case SDL_SCANCODE_ESCAPE: return INDIETRO;
        case SDL_SCANCODE_TAB: return ev.key.mod & SDL_KMOD_SHIFT ? SCHEDA_PRIMA : SCHEDA_DOPO;
        case SDL_SCANCODE_PAGEUP: return SCHEDA_PRIMA;
        case SDL_SCANCODE_PAGEDOWN: return SCHEDA_DOPO;
        case SDL_SCANCODE_F5: return GIOCA_ORA;
        default: return NIENTE;
        }
    if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) switch (ev.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return SU;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return GIU;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return SINISTRA;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return DESTRA;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return SCHEDA_PRIMA;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return SCHEDA_DOPO;
        case SDL_GAMEPAD_BUTTON_START: return GIOCA_ORA;
        case SDL_GAMEPAD_BUTTON_SOUTH:
        case SDL_GAMEPAD_BUTTON_EAST:
            return e_conferma(SDL_GetGamepadFromID(ev.gbutton.which), (SDL_GamepadButton)ev.gbutton.button) ? CONFERMA : INDIETRO;
        default: return NIENTE;
        }
    if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)) {
        static bool spinta;  // la levetta: un passo per spinta
        const int v = ev.gaxis.value;
        if (std::abs(v) < 8000) spinta = false;
        if (std::abs(v) > 20000 && !spinta) {
            spinta = true;
            return ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX ? (v > 0 ? DESTRA : SINISTRA) : v > 0 ? GIU : SU;
        }
    }
    return NIENTE;
}
void collega_controller(const SDL_Event &ev) {
    if (ev.type == SDL_EVENT_GAMEPAD_ADDED && !SDL_GetGamepadFromID(ev.gdevice.which))
        if (SDL_Gamepad *g = SDL_OpenGamepad(ev.gdevice.which)) pad.push_back(g);
    if (ev.type == SDL_EVENT_GAMEPAD_REMOVED)
        for (size_t i = 0; i < pad.size(); i++)
            if (SDL_GetGamepadID(pad[i]) == ev.gdevice.which) {
                SDL_CloseGamepad(pad[i]);
                pad.erase(pad.begin() + i);
                break;
            }
}

// Per le prove automatiche, PLANETPORT_PROVA_LAUNCHER="passo,passo,...", uno per fotogramma: tasto:<nome SDL>,
// clic:<x>/<y> (unità della finestra 1120x700), foto:<file.png>, aspetta:<fotogrammi>, esiste:<file> (lo aspetta), esci; un controller finto con
// trascina:<file> (sulla finestra), pad:<vendor>:<product> (esadecimali), che resta collegato anche nel gioco,
// e premi:<tasto SDL> o lascia:<tasto SDL>
struct Prova {
    std::vector<std::string> passi;
    size_t i = 0;
    int attesa = 0;
    SDL_Joystick *finto = nullptr;
    std::string trascinato;
    Prova() {
        const char *e = getenv("PLANETPORT_PROVA_LAUNCHER");
        for (std::string s = e ? e : ""; !s.empty();) {
            const size_t v = s.find(',');
            passi.push_back(s.substr(0, v));
            s = v == std::string::npos ? "" : s.substr(v + 1);
        }
    }
    void passo() {  // dopo il disegno, prima di mostrarlo
        if (attesa > 0) return void(attesa--);
        if (i >= passi.size()) return;
        const std::string p = passi[i++], a = p.substr(std::min(p.size(), p.find(':') + 1));
        if (p.rfind("esiste:", 0) == 0) {
            std::error_code ec;
            if (!std::filesystem::exists(a, ec)) i--;
            return;
        }
        SDL_Event ev{};
        if (p.rfind("tasto:", 0) == 0) {
            ev.type = SDL_EVENT_KEY_DOWN;
            ev.key.scancode = SDL_GetScancodeFromName(a.c_str());
            SDL_PushEvent(&ev);
        } else if (p.rfind("clic:", 0) == 0) {
            float x = 0, y = 0;
            sscanf(a.c_str(), "%f/%f", &x, &y);
            const float d = SDL_GetWindowPixelDensity(fin);
            ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            ev.button.button = SDL_BUTTON_LEFT;
            ev.button.x = x * k / d;
            ev.button.y = y * k / d;
            SDL_PushEvent(&ev);
        } else if (p.rfind("trascina:", 0) == 0) {
            trascinato = a;
            ev.type = SDL_EVENT_DROP_FILE;
            ev.drop.data = trascinato.c_str();
            SDL_PushEvent(&ev);
        } else if (p.rfind("pad:", 0) == 0) {
            unsigned v = 0, d = 0;
            sscanf(a.c_str(), "%x:%x", &v, &d);
            SDL_VirtualJoystickDesc j;
            SDL_INIT_INTERFACE(&j);
            j.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            j.vendor_id = (Uint16)v;
            j.product_id = (Uint16)d;
            j.naxes = SDL_GAMEPAD_AXIS_COUNT;
            j.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            finto = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&j));
            for (int g = SDL_GAMEPAD_AXIS_LEFT_TRIGGER; finto && g <= SDL_GAMEPAD_AXIS_RIGHT_TRIGGER; g++)
                SDL_SetJoystickVirtualAxis(finto, g, SDL_JOYSTICK_AXIS_MIN);
        } else if (p.rfind("premi:", 0) == 0 || p.rfind("lascia:", 0) == 0) {
            SDL_SetJoystickVirtualButton(finto, atoi(a.c_str()), p[0] == 'p');
        } else if (p.rfind("aspetta:", 0) == 0) {
            attesa = atoi(a.c_str());
        } else if (p == "esci") {
            ev.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&ev);
        } else if (p.rfind("foto:", 0) == 0) {
            if (SDL_Surface *s = SDL_RenderReadPixels(ren, nullptr)) {
                SDL_SavePNG(s, a.c_str());
                SDL_DestroySurface(s);
            }
        }
    }
};
Prova &prova() {
    static Prova p;
    return p;
}
void mostra() {
    prova().passo();
    SDL_RenderPresent(ren);
    // (senza sincronia, o con la finestra nascosta, il ciclo non deve occupare un processore intero)
    static Uint64 ultimo;
    const Uint64 ora = SDL_GetTicksNS();
    if (ora - ultimo < 6000000) SDL_DelayNS(6000000 - (ora - ultimo));
    ultimo = SDL_GetTicksNS();
}

// chiude questa finestra e fa ripartire il programma
[[noreturn]] void riavvia() {
    settings_save();
    chiudi_finestra();
    execv(platform::exe_path().c_str(), g_argv);
    FATAL("cannot restart: %s\n", strerror(errno));
}

// ---- schede e righe
struct Riga {
    std::string nome, valore, nota;
    std::function<void(int)> cambia;  // -1 o +1
    std::function<void()> attiva;
    int acceso = -1;      // interruttore: 0 o 1
    float livello = -1;   // cursore: 0-1
    bool titolo = false;
    bool tasto = false;    // un comando da assegnare
    bool riavvio = false;  // (nel menu in gioco: vale dal prossimo avvio)
    bool scelta() const { return !titolo && (cambia || attiva); }
};
enum Scheda { GIOCA, GRAFICA, SCHERMI, AUDIO, CONTROLLER, AGGIORNAMENTI, SCHEDE };
const char *nome_scheda(int s) {
    switch (s) {
    case GIOCA: return T("Gioca", "Play");
    case GRAFICA: return T("Grafica", "Graphics");
    case SCHERMI: return T("Schermi", "Screens");
    case AUDIO: return T("Audio e velocità", "Audio & speed");
    case CONTROLLER: return T("Comandi", "Controls");
    default: return T("Aggiornamenti", "Updates");
    }
}

bool filmati_convertiti() {  // (planetport/filmati)
    static const bool ci_sono = [] {
        std::error_code e;
        for (std::filesystem::directory_iterator it(g_game.dir + "/filmati-hd", e), f; !e && it != f; it.increment(e))
            if (it->path().extension() == ".mp4") return true;
        return false;
    }();
    return ci_sono;
}

template <class V> void ruota(V &v, const std::vector<V> &scelte, int d) {
    auto it = std::find(scelte.begin(), scelte.end(), v);
    const int n = (int)scelte.size(), i = it == scelte.end() ? 0 : (int)(it - scelte.begin());
    v = scelte[(i + d + n) % n];
}
Riga interruttore(const char *nome, bool &v, std::string nota) {
    Riga r;
    r.nome = nome;
    r.nota = std::move(nota);
    r.acceso = v;
    r.cambia = [&v](int) { v = !v; };
    return r;
}
Riga percento(const char *nome, int &v, int da, int a, int passo, std::string nota) {
    Riga r;
    r.nome = nome;
    r.valore = std::to_string(v) + "%";
    r.nota = std::move(nota);
    r.livello = (float)(v - da) / (float)(a - da);
    r.cambia = [&v, da, a, passo](int d) { v = std::clamp(v + d * passo, da, a); };
    return r;
}
Riga titolo(const std::string &s, const std::string &valore = "") {
    Riga r;
    r.nome = s;
    r.valore = valore;
    r.titolo = true;
    return r;
}

// Livelli di qualità: insiemi di scelte della scheda Grafica
struct Qualita {
    const char *it, *en;
    int scale, msaa, aniso, tex_filter;
};
constexpr Qualita kQualita[] = {{"Leggera", "Light", 2, 1, 4, 0},
                                {"Equilibrata", "Balanced", 0, 4, 16, 1},
                                {"Alta", "High", 6, 4, 16, 1},
                                {"Massima", "Maximum", 8, 8, 16, 1}};
constexpr int kNQualita = sizeof kQualita / sizeof kQualita[0];
int qualita() {
    const Settings &s = g_settings;
    for (int i = 0; i < kNQualita; i++)
        if (s.scale == kQualita[i].scale && s.msaa == kQualita[i].msaa && s.aniso == kQualita[i].aniso &&
            (s.tex_filter != 0) == (kQualita[i].tex_filter != 0))
            return i;
    return -1;
}
Riga riga_qualita() {
    const int q = qualita();
    Riga r;
    r.nome = T("Qualità grafica", "Graphics quality");
    r.valore = q < 0 ? T("Personalizzata", "Custom") : T(kQualita[q].it, kQualita[q].en);
    r.nota = T("Leggera per i portatili senza scheda video, Equilibrata per quasi tutti, Alta e Massima per una scheda video recente.",
               "Light for laptops without a graphics card, Balanced for most, High and Maximum for a recent graphics card.");
    r.cambia = [q](int d) {
        const Qualita &n = kQualita[q < 0 ? 1 : (q + d + kNQualita) % kNQualita];
        g_settings.scale = n.scale, g_settings.msaa = n.msaa, g_settings.aniso = n.aniso;
        // (il tipo di upscaling già scelto resta; se era spento, quello di serie)
        if (!n.tex_filter) g_settings.tex_filter = 0;
        else if (!g_settings.tex_filter) g_settings.tex_filter = Settings().tex_filter;
    };
    return r;
}

// 119,88 Hz compresi, come in frontend.cpp
constexpr float kSchermoVeloce = 118;
Riga riga_fotogrammi() {
    Settings &s = g_settings;
    Riga r;
    r.nome = T("Fotogrammi al secondo", "Frames per second");
    r.valore = s.fps > 60 ? "120" : "60";
    r.cambia = [](int d) { ruota(s.fps, {60, 120}, d); };
    const SDL_DisplayID schermo = SDL_GetDisplayForWindow(fin);
    const SDL_DisplayMode *m = SDL_GetCurrentDisplayMode(schermo);
    const float hz = m ? m->refresh_rate : 0;
    float massimo = hz;
    int n = 0;
    SDL_DisplayMode **modi = SDL_GetFullscreenDisplayModes(schermo, &n);
    for (int i = 0; modi && i < n; i++)
        if (m && modi[i]->w == m->w && modi[i]->h == m->h) massimo = std::max(massimo, modi[i]->refresh_rate);
    SDL_free(modi);
    const std::string questo = std::to_string((int)std::lround(hz)), max = std::to_string((int)std::lround(massimo));
    if (s.fps <= 60)
        r.nota = T("60 è il ritmo del gioco originale. 120 aggiunge un'immagine intermedia tra una e l'altra: la velocità del gioco non cambia.",
                   "60 is the original game's pace. 120 adds a picture in between: the game's speed stays the same.");
    else if (hz >= kSchermoVeloce)
        r.nota = T("Un'immagine intermedia tra quelle del gioco, per movimenti più fluidi. Impegna di più la scheda video.",
                   "A picture in between the game's own, for smoother motion. It asks more of the graphics card.");
    else if (massimo >= kSchermoVeloce)
        r.nota = italiano() ? "Lo schermo può arrivare a " + max + " Hz ma ora è a " + questo + ": cambialo nelle impostazioni del sistema, o il gioco resta a 60."
                            : "The display can do " + max + " Hz but is set to " + questo + ": change it in the system's settings, or the game stays at 60.";
    else
        r.nota = italiano() ? "Questo schermo " + (hz > 0 ? "è a " + questo + " Hz" : std::string("non dichiara la sua frequenza")) +
                                  ": per i 120 ne serve uno da almeno 120. Il gioco resta a 60."
                            : "This display " + (hz > 0 ? "runs at " + questo + " Hz" : std::string("does not say its refresh rate")) + ": 120 needs one of 120 Hz or more. The game stays at 60.";
    return r;
}

// ---- comandi: nomi e assegnazione
int assegno = -1;          // il comando che aspetta un tasto (-1: nessuno)
Uint64 assegno_fino = 0;
const char *nome_comando(int b) {
    static const char *const nomi[BIND_BUTTONS] = {"A", "B", "X", "Y", "L", "R", "ZL", "ZR", "START", "SELECT"};
    switch (b) {
    case BIND_UP: return T("Croce su", "D-pad up");
    case BIND_DOWN: return T("Croce giù", "D-pad down");
    case BIND_LEFT: return T("Croce sinistra", "D-pad left");
    case BIND_RIGHT: return T("Croce destra", "D-pad right");
    case BIND_PAD_UP: return T("Muovi su", "Move up");
    case BIND_PAD_DOWN: return T("Muovi giù", "Move down");
    case BIND_PAD_LEFT: return T("Muovi a sinistra", "Move left");
    case BIND_PAD_RIGHT: return T("Muovi a destra", "Move right");
    default: return nomi[b];
    }
}
std::string nome_tasto(int sc) {
    if (!sc) return "-";
    const std::string n = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)sc, SDL_KMOD_NONE, false));
    return n.empty() ? SDL_GetScancodeName((SDL_Scancode)sc) : n;
}
// il tasto del controller come è scritto su quello collegato
std::string nome_bottone(int b) {
    SDL_Gamepad *g = pad.empty() ? nullptr : pad[0];
    const SDL_GamepadType t = g ? SDL_GetGamepadType(g) : SDL_GAMEPAD_TYPE_UNKNOWN;
    const bool ps = t == SDL_GAMEPAD_TYPE_PS3 || t == SDL_GAMEPAD_TYPE_PS4 || t == SDL_GAMEPAD_TYPE_PS5;
    const bool nin = t >= SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO && t <= SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR;
    if (g && b >= SDL_GAMEPAD_BUTTON_SOUTH && b <= SDL_GAMEPAD_BUTTON_NORTH) switch (SDL_GetGamepadButtonLabel(g, (SDL_GamepadButton)b)) {
        case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
        case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
        case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
        case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return T("Croce ✕", "Cross ✕");
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return T("Cerchio ○", "Circle ○");
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return T("Quadrato □", "Square □");
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return T("Triangolo △", "Triangle △");
        default: break;
        }
    switch (b) {
    case -1: return "-";
    case SDL_GAMEPAD_BUTTON_SOUTH: return T("Tasto in basso", "Bottom button");
    case SDL_GAMEPAD_BUTTON_EAST: return T("Tasto a destra", "Right button");
    case SDL_GAMEPAD_BUTTON_WEST: return T("Tasto a sinistra", "Left button");
    case SDL_GAMEPAD_BUTTON_NORTH: return T("Tasto in alto", "Top button");
    case SDL_GAMEPAD_BUTTON_BACK: return t == SDL_GAMEPAD_TYPE_PS5 ? "Create" : ps ? "Share" : nin ? "−" : T("Indietro", "Back");
    case SDL_GAMEPAD_BUTTON_GUIDE: return "Home";
    case SDL_GAMEPAD_BUTTON_START: return ps ? "Options" : nin ? "+" : T("Menu", "Menu");
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L3";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R3";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return ps ? "L1" : nin ? "L" : "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return ps ? "R1" : nin ? "R" : "RB";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return T("Croce su", "D-pad up");
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return T("Croce giù", "D-pad down");
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return T("Croce sinistra", "D-pad left");
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return T("Croce destra", "D-pad right");
    case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "Touchpad";
    case kBindLeftTrigger: return ps ? "L2" : nin ? "ZL" : "LT";
    case kBindRightTrigger: return ps ? "R2" : nin ? "ZR" : "RT";
    default: return T("Tasto ", "Button ") + std::to_string(b);
    }
}
std::string tasti_premuti(SDL_Gamepad *g) {
    std::string s;
    auto metti = [&](int b) { s += (s.empty() ? "" : " + ") + nome_bottone(b); };
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++)
        if (SDL_GetGamepadButton(g, (SDL_GamepadButton)b)) metti(b);
    if (SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000) metti(kBindLeftTrigger);
    if (SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000) metti(kBindRightTrigger);
    return s;
}
// chi aveva già il tasto prende quello che si libera: nessun comando resta senza, nessun tasto ne fa due
template <int N> void assegna(int (&v)[N], int quale, int nuovo) {
    for (int i = 0; i < N; i++)
        if (i != quale && v[i] == nuovo) v[i] = v[quale];
    v[quale] = nuovo;
}
// "per posizione": il tasto a destra è A, come sul 3DS; "per lettera" (o Croce = A) sui controller Xbox e PlayStation
bool per_posizione() { return g_settings.pad[BIND_A] == SDL_GAMEPAD_BUTTON_EAST && g_settings.pad[BIND_B] == SDL_GAMEPAD_BUTTON_SOUTH; }
bool per_lettera() { return g_settings.pad[BIND_A] == SDL_GAMEPAD_BUTTON_SOUTH && g_settings.pad[BIND_B] == SDL_GAMEPAD_BUTTON_EAST; }

std::string batteria(SDL_Gamepad *g) {
    int p = -1;
    const SDL_PowerState s = SDL_GetGamepadPowerInfo(g, &p);
    return p >= 0 && (s == SDL_POWERSTATE_ON_BATTERY || s == SDL_POWERSTATE_CHARGING) ? std::to_string(p) + "%" : "";
}

std::vector<Riga> righe(int scheda) {
    std::vector<Riga> r;
    Settings &s = g_settings;
    switch (scheda) {
    case GIOCA: {
        if (story::available()) {
            Riga st;
            st.nome = T("Storia", "Story");
            st.valore = s.story == story::HARD ? T("Difficile", "Hard") : T("Originale", "Original");
            st.nota = s.story == story::HARD
                          ? T("La stessa storia, molto più dura: colpi doppi, cure dimezzate, nemici e boss con più vita. Ha un salvataggio suo.",
                              "The same story, much harder: double damage, half healing, tougher enemies and bosses. It has its own save.")
                          : T("Il gioco com'è nato. La storia difficile ha un salvataggio separato.",
                              "The game as it was made. The hard story keeps a separate save.");
            st.cambia = [](int d) { s.story = (s.story + d + story::MODES) % story::MODES; };
            r.push_back(st);
            r.push_back(interruttore(T("Scegli la storia nel gioco", "Choose the story in the game"), s.story_choice,
                                     T("Dopo la schermata del titolo, Kirby ti chiede se giocare la storia originale o quella difficile.",
                                       "After the title screen, the game asks whether to play the original story or the hard one.")));
        }
        r.push_back(riga_qualita());
        r.push_back(riga_fotogrammi());
        r.push_back(interruttore(T("Schermo intero", "Fullscreen"), s.fullscreen, T("Anche in gioco, con F11.", "In the game too, with F11.")));
        Riga c;
        c.nome = "Controller";
        const char *nome = pad.empty() ? nullptr : SDL_GetGamepadName(pad[0]);
        c.valore = pad.empty() ? T("Nessuno: si gioca con la tastiera", "None: the keyboard plays") : nome ? nome : "Controller";
        if (pad.size() > 1) c.valore += " +" + std::to_string(pad.size() - 1);
        c.titolo = true;
        r.push_back(c);
        r.push_back(interruttore(T("Apri il launcher all'avvio", "Open the launcher at start"), s.launcher,
                                 T("Se lo spegni il gioco parte subito. Lo ritrovi dal menu in gioco (Esc), alla voce Torna al launcher.",
                                   "Off: the game starts right away. The in-game menu (Esc) brings it back.")));
        break;
    }
    case GRAFICA: {
        r.push_back(riga_qualita());
        r.push_back(riga_fotogrammi());
        Riga ris;
        ris.nome = T("Risoluzione interna", "Internal resolution");
        const int alto = 240 * s.scale;
        ris.valore = s.scale ? std::to_string(s.scale) + "×  (" + std::to_string(400 * s.scale) + " × " + std::to_string(alto) + ")"
                             : T("Automatica", "Automatic");
        ris.nota = s.scale ? T("Quella del 3DS, 400 × 240, moltiplicata.", "The 3DS's 400 × 240, multiplied.")
                           : T("Disegna al doppio della finestra e poi riduce. Scende da sola se la scheda video non ce la fa.",
                               "Draws at twice the window's size, then shrinks. Goes down by itself when the graphics card can't keep up.");
        ris.cambia = [](int d) { ruota(s.scale, {0, 1, 2, 3, 4, 5, 6, 8}, d); };
        r.push_back(ris);
        Riga aa;
        aa.nome = T("Bordi levigati (MSAA)", "Anti-aliasing (MSAA)");
        aa.valore = s.msaa > 1 ? std::to_string(s.msaa) + "×" : T("Spento", "Off");
        aa.nota = T("Toglie le scalette dai bordi. Se la scheda video non arriva a 8×, usa il massimo che può.",
                    "Smooths jagged edges. A graphics card that can't do 8× uses the most it can.");
        aa.cambia = [](int d) { ruota(s.msaa, {1, 2, 4, 8}, d); };
        aa.riavvio = true;
        r.push_back(aa);
        Riga an;
        an.nome = T("Filtro delle texture", "Texture filtering");
        an.valore = s.aniso > 1 ? std::to_string(s.aniso) + "×" : T("Normale", "Standard");
        an.nota = T("Superfici più nitide quando sono viste di taglio.", "Sharper surfaces when seen at an angle.");
        an.cambia = [](int d) { ruota(s.aniso, {1, 2, 4, 8, 16}, d); };
        an.riavvio = true;
        r.push_back(an);
        Riga tf;
        const char *const filtri[] = {T("Originali", "Original"), T("Pixel netti", "Sharp pixels"), T("Contorni lisci", "Smooth contours")};
        tf.nome = T("Upscaling delle texture", "Texture upscaling");
        tf.valore = filtri[std::clamp(s.tex_filter, 0, 2)];
        tf.nota = T("Ridisegna in grande le piccole immagini del gioco. Le scritte restano nitide in entrambi i modi.",
                    "Redraws the game's small pictures larger. Lettering is crisp either way.");
        tf.cambia = [](int d) { ruota(s.tex_filter, {0, 1, 2}, d); };
        r.push_back(tf);
        if (s.tex_filter || filmati_convertiti()) {
            r.push_back(interruttore(filmati_convertiti() ? T("Filmati in Full HD", "Full HD videos") : T("Upscaling dei filmati", "Video upscaling"), s.video_upscaling,
                                     filmati_convertiti() ? T("Le copie in Full HD che hai convertito prendono il posto dei filmati originali.",
                                                              "The Full HD copies you converted take the place of the original videos.")
                                                          : T("Un filtro delicato, che non accentua i difetti della compressione. Spento: come sul 3DS.",
                                                              "A gentle filter that does not bring out compression artefacts. Off: as on the 3DS.")));
            r.back().riavvio = true;
        }
        r.push_back(interruttore(T("Sincronia verticale", "Vertical sync"), s.vsync,
                                 T("Accesa evita le righe spezzate. Spenta riduce un po' il ritardo dei comandi.",
                                   "On avoids tearing. Off takes a little delay off the controls.")));
        r.push_back(interruttore(T("Schermo intero", "Fullscreen"), s.fullscreen, T("Anche in gioco, con F11.", "In the game too, with F11.")));
        r.push_back(interruttore(T("Mostra i fotogrammi al secondo", "Show the frame rate"), s.show_fps,
                                 T("Un contatore in alto a sinistra.", "A counter in the top left corner.")));
        break;
    }
    case SCHERMI: {
        const char *const disposizioni[] = {T("Uno sopra l'altro", "Stacked"),
                                            T("Solo quello superiore", "Top screen only"),
                                            T("Affiancati", "Side by side"),
                                            T("Superiore grande, inferiore piccolo", "Large top, small bottom"),
                                            T("Solo quello inferiore", "Bottom screen only"),
                                            T("Uno sopra l'altro, invertiti", "Stacked, bottom first")};
        Riga d;
        d.nome = T("Disposizione", "Layout");
        d.valore = disposizioni[std::clamp(s.layout, 0, 5)];
        d.nota = T("I due schermi del 3DS nella finestra. In gioco si cambia con F2, e Tab li scambia.",
                   "The 3DS's two screens in the window. F2 changes it in the game, Tab swaps them.");
        d.cambia = [](int v) { s.layout = (std::clamp(s.layout, 0, 5) + v + 6) % 6; };
        r.push_back(d);
        r.push_back(interruttore(T("Una finestra per schermo", "One window per screen"), s.split,
                                 T("Per mettere i due schermi su due monitor.", "To put each screen on its own monitor.")));
        const char *const quando[] = {T("Mai", "Never"), T("Quando cambia", "When it changes"), T("Sempre", "Always")};
        Riga p;
        p.nome = T("Altro schermo in un angolo", "Other screen in a corner");
        p.valore = quando[s.pip];
        p.nota = T("Con un solo schermo in vista, l'altro compare in piccolo.", "When one screen fills the window, the other shows small.");
        p.cambia = [](int v) { ruota(s.pip, {0, 1, 2}, v); };
        r.push_back(p);
        if (s.pip) {
            const char *const angoli[] = {T("In alto a destra", "Top right"), T("In alto a sinistra", "Top left"),
                                          T("In basso a destra", "Bottom right"), T("In basso a sinistra", "Bottom left")};
            Riga a;
            a.nome = T("Angolo", "Corner");
            a.valore = s.pip_x >= 0 ? T("Dove l'hai trascinato", "Where you dragged it") : angoli[s.pip_corner];
            a.nota = T("In gioco puoi anche trascinarlo.", "You can also drag it in the game.");
            a.cambia = [](int v) {
                if (s.pip_x >= 0) s.pip_x = s.pip_y = -1;
                else ruota(s.pip_corner, {0, 1, 2, 3}, v);
            };
            r.push_back(a);
            r.push_back(percento(T("Grandezza nell'angolo", "Size in the corner"), s.pip_size, 15, 80, 5,
                                 T("Rispetto all'altezza della finestra.", "Of the window's height.")));
        }
        break;
    }
    case AUDIO:
        r.push_back(percento("Volume", s.volume, 0, 100, 5, ""));
        r.push_back(percento(T("Velocità del gioco", "Game speed"), s.speed, 25, 200, 25,
                             T("100% è quella del 3DS. Sopra il 100% i 120 fotogrammi e la sincronia verticale si spengono.",
                               "100% is the 3DS's. Above it, 120 frames and vertical sync turn off.")));
        break;
    case CONTROLLER: {
        for (SDL_Gamepad *g : pad) {
            const char *n = SDL_GetGamepadName(g);
            const std::string premuti = tasti_premuti(g), b = batteria(g);
            r.push_back(titolo(n ? n : "Controller", !premuti.empty() ? premuti : b.empty() ? T("Collegato", "Connected") : b));
        }
        if (pad.empty())
            r.push_back(titolo(T("Nessun controller collegato", "No controller connected"), "PS4 · PS5 · Xbox · Switch Pro"));
        Riga d;
        d.nome = T("Tasti A, B, X, Y", "A, B, X, Y buttons");
        d.valore = per_posizione() ? T("Come sul 3DS", "As on the 3DS") : per_lettera() ? T("Come su Xbox", "As on Xbox") : T("Personalizzati", "Custom");
        d.nota = per_lettera() ? T("A è il tasto in basso: A su Xbox, Croce su PlayStation.", "A is the bottom button: A on Xbox, Cross on PlayStation.")
                               : T("A è il tasto a destra, nella stessa posizione del 3DS e dei controller Switch.",
                                   "A is the right button, where the 3DS and Switch controllers have it.");
        d.cambia = [](int) {
            const bool lettera = !per_lettera();
            assegna(s.pad, BIND_A, lettera ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST);
            assegna(s.pad, BIND_B, lettera ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH);
            assegna(s.pad, BIND_X, lettera ? SDL_GAMEPAD_BUTTON_WEST : SDL_GAMEPAD_BUTTON_NORTH);
            assegna(s.pad, BIND_Y, lettera ? SDL_GAMEPAD_BUTTON_NORTH : SDL_GAMEPAD_BUTTON_WEST);
        };
        r.push_back(d);
        r.push_back(percento(T("Zona morta della levetta", "Stick dead zone"), s.deadzone, 0, 60, 2,
                             T("Alzala se Kirby si muove da solo.", "Raise it if Kirby moves on his own.")));
        for (int b = 0; b < BIND_COUNT; b++) {
            Riga c;
            c.nome = nome_comando(b);
            const bool aspetta = assegno == b;
            c.valore = aspetta ? T("Premi un tasto…", "Press a button…")
                               : nome_tasto(s.key[b]) + (b < BIND_BUTTONS ? "   ·   " + nome_bottone(s.pad[b]) : std::string("   ·   ") + T("Levetta", "Stick"));
            c.nota = aspetta ? T("Sulla tastiera o sul controller. Esc annulla.", "On the keyboard or the controller. Esc cancels.")
                             : T("Tastiera e controller. Invio per cambiare.", "Keyboard and controller. Enter to change.");
            c.tasto = true;
            c.attiva = [b] { assegno = b, assegno_fino = SDL_GetTicks() + 8000; };
            r.push_back(c);
        }
        Riga z;
        z.nome = T("Ripristina i comandi", "Reset the controls");
        z.nota = T("Tastiera, controller e zona morta come all'inizio.", "Keyboard, controller and dead zone as they were.");
        z.attiva = [] {
            const Settings nuove;
            std::copy(std::begin(nuove.key), std::end(nuove.key), s.key);
            std::copy(std::begin(nuove.pad), std::end(nuove.pad), s.pad);
            s.deadzone = nuove.deadzone;
        };
        r.push_back(z);
        break;
    }
    case AGGIORNAMENTI: {
        using aggiorna::Fase;
        r.push_back(titolo(T("Versione installata", "Installed version"), aggiorna::versione_attuale()));
        if (!aggiorna::disponibile()) {
            r.push_back(titolo(T("Su Mac si aggiorna dai sorgenti", "On a Mac, update from the source")));
            break;
        }
        const char *const modi[] = {T("Mai", "Never"), T("Avvisami", "Tell me"), T("Installa da solo", "Install by itself")};
        Riga a;
        a.nome = T("All'avvio del launcher", "When the launcher starts");
        a.valore = modi[s.updates];
        a.nota = T("Il controllo chiede a GitHub l'elenco delle versioni. Senza il tuo consenso non parte nessuna richiesta.",
                   "The check asks GitHub for the list of versions. Nothing is sent unless you turn it on.");
        a.cambia = [](int d) { ruota(s.updates, {0, 1, 2}, d); };
        r.push_back(a);
        const aggiorna::Vista v = aggiorna::vista();
        Riga c;
        c.nome = T("Cerca adesso", "Check now");
        c.attiva = [] { aggiorna::avvia(false); };
        switch (v.fase) {
        case Fase::Fermo: break;
        case Fase::Cerco: c.valore = T("Sto cercando…", "Checking…"); break;
        case Fase::Aggiornato: c.valore = T("Nessuna versione più recente", "No newer version"); break;
        case Fase::Errore:
            c.valore = T("Non riuscito", "Failed");
            c.nota = v.errore;
            break;
        case Fase::Disponibile:
            if (aggiorna::installabile()) {
                c.nome = T("Installa la versione ", "Install version ") + v.versione;
                c.attiva = [] { aggiorna::avvia(true); };
                c.nota = T("I salvataggi e i file del gioco restano dove sono.", "Saves and game files stay where they are.");
            } else {
                c.nome = T("Apri la pagina della versione ", "Open the page of version ") + v.versione;
                c.attiva = [p = v.pagina] {
                    if (p.rfind("https://github.com/", 0) == 0) SDL_OpenURL(p.c_str());
                };
                c.nota = T("Questa copia è compilata dai sorgenti: si aggiorna da lì.", "This copy was built from the source: update it from there.");
            }
            break;
        case Fase::Scarico: {
            c.nome = T("Scarico la versione ", "Downloading version ") + v.versione;
            c.valore = std::to_string((int)(v.avanzamento * 100)) + "%";
            c.livello = v.avanzamento;
            c.attiva = nullptr;
            c.titolo = true;
            break;
        }
        case Fase::Installato:
            c.nome = T("Riavvia PlanetPort", "Restart PlanetPort");
            c.valore = T("Versione ", "Version ") + v.versione;
            c.attiva = [] { riavvia(); };
            break;
        }
        r.push_back(c);
        break;
    }
    }
    return r;
}

bool dentro(const SDL_FRect &r, float x, float y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

// un pulsante grande; quello scelto ha il bordo bianco
void pulsante(const SDL_FRect &r, const std::string &s, bool scelto, float dim, bool pieno = true) {
    const float b = 3 * k;
    if (scelto) riquadro({r.x - b, r.y - b, r.w + 2 * b, r.h + 2 * b}, r.h / 2 + b, kBianco);
    if (pieno) riquadro(r, r.h / 2, kRosa, kViola);
    else riquadro(r, r.h / 2, rgb(0x4A3A86));
    scrivi(s, r.x + r.w / 2, r.y + r.h / 2, dim, kBianco, true, CENTRO);
}

// ---- la finestra delle impostazioni
struct Launcher {
    int scheda = GIOCA, scelta = 0;
    bool su_gioca = true;  // il pulsante GIOCA è scelto (altrimenti la riga `scelta`)
    float scorri = 0;
    SDL_Texture *icona = nullptr;
    std::vector<Riga> r;
    // dove sono le cose, dal disegno, per il mouse
    SDL_FRect zona_gioca{}, zona_schede[SCHEDE]{}, zona_righe{};
    std::vector<SDL_FRect> zone;

    static constexpr float kRiga = 50, kPasso = 56;

    void vai(int s) {
        scheda = (s + SCHEDE) % SCHEDE;
        assegno = -1;
        scorri = 0;
        su_gioca = false;
        r = righe(scheda);
        scelta = prossima(-1, 1);
        if (scelta < 0) su_gioca = true;
    }
    int prossima(int da, int d) const {
        for (int i = da + d; i >= 0 && i < (int)r.size(); i += d)
            if (r[i].scelta()) return i;
        return -1;
    }
    void usa(int i, int d) {  // d 0: conferma
        if (i < 0 || i >= (int)r.size() || !r[i].scelta()) return;
        const Riga riga = r[i];
        if (riga.attiva) {
            if (d == 0) riga.attiva();
        } else {
            riga.cambia(d ? d : 1);
        }
        settings_save();
    }
    void muovi(int d) {
        if (su_gioca) {
            if (d < 0)
                if (const int i = prossima((int)r.size(), -1); i >= 0) su_gioca = false, scelta = i;
            return;
        }
        const int i = prossima(scelta, d);
        if (i >= 0) scelta = i;
        else if (d > 0) su_gioca = true;
    }

    void clic(float x, float y, bool &gioca) {
        if (dentro(zona_gioca, x, y)) return void(gioca = true);
        for (int i = 0; i < SCHEDE; i++)
            if (dentro(zona_schede[i], x, y)) return vai(i);
        if (!dentro(zona_righe, x, y)) return;
        for (int i = 0; i < (int)zone.size() && i < (int)r.size(); i++) {
            const SDL_FRect &z = zone[i];
            if (!dentro(z, x, y) || !r[i].scelta()) continue;
            su_gioca = false;
            scelta = i;
            if (r[i].attiva || r[i].acceso >= 0) return usa(i, 0);
            usa(i, x < z.x + z.w * 0.72f ? -1 : 1);  // (la freccia sinistra e quella destra)
            return;
        }
    }

    // vero: gioca; falso: esci
    bool ciclo() {
        if (const auto px = smdh_icon(g_game.dir + "/exefs/icon.bin"); !px.empty()) {
            icona = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 48, 48);
            if (icona) SDL_UpdateTexture(icona, nullptr, px.data(), 48 * 4);
        }
        r = righe(scheda);
        scelta = prossima(-1, 1);
        int esito = -1;
        while (esito < 0) {
            bool gioca = false;
            for (SDL_Event ev; SDL_PollEvent(&ev);) {
                collega_controller(ev);
                r = righe(scheda);
                if (ev.type == SDL_EVENT_QUIT) esito = 0;
                if (assegna_evento(ev)) continue;
                const float d = SDL_GetWindowPixelDensity(fin);
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) clic(ev.button.x * d, ev.button.y * d, gioca);
                if (ev.type == SDL_EVENT_MOUSE_MOTION) {
                    const float x = ev.motion.x * d, y = ev.motion.y * d;
                    if (dentro(zona_gioca, x, y)) su_gioca = true;
                    if (dentro(zona_righe, x, y))
                        for (int i = 0; i < (int)zone.size() && i < (int)r.size(); i++)
                            if (dentro(zone[i], x, y) && r[i].scelta()) su_gioca = false, scelta = i;
                }
                if (ev.type == SDL_EVENT_MOUSE_WHEEL) scorri -= ev.wheel.y * kPasso;
                switch (azione(ev)) {
                case SU: muovi(-1), in_vista(); break;
                case GIU: muovi(1), in_vista(); break;
                case SINISTRA:
                case DESTRA:
                    if (!su_gioca) usa(scelta, azione_verso(ev));
                    break;
                case CONFERMA:
                    if (su_gioca) gioca = true;
                    else usa(scelta, 0);
                    break;
                case INDIETRO:
                    if (scheda != GIOCA) vai(GIOCA);
                    su_gioca = true;
                    break;
                case SCHEDA_PRIMA: vai(scheda - 1); break;
                case SCHEDA_DOPO: vai(scheda + 1); break;
                case GIOCA_ORA: gioca = true; break;
                case NIENTE: break;
                }
                r = righe(scheda);
            }
            if (gioca && esito < 0) esito = 1;
            assegna_in_corso();
            r = righe(scheda);
            scelta = std::clamp(scelta, 0, std::max(0, (int)r.size() - 1));
            if (!su_gioca && !r.empty() && !r[scelta].scelta()) {
                const int i = prossima(scelta, 1);
                if (i >= 0) scelta = i;
                else su_gioca = true;
            }
            disegna();
            mostra();
        }
        if (icona) SDL_DestroyTexture(icona);
        return esito == 1;
    }
    static int azione_verso(const SDL_Event &ev) {
        if (ev.type == SDL_EVENT_KEY_DOWN) return ev.key.scancode == SDL_SCANCODE_RIGHT ? 1 : -1;
        if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) return ev.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ? 1 : -1;
        return ev.gaxis.value > 0 ? 1 : -1;
    }
    void in_vista() {  // la riga scelta con tasti o controller non resta fuori
        if (su_gioca || zona_righe.h <= 0) return;
        const float alto = zona_righe.h / k, y = scelta * kPasso;
        scorri = std::clamp(scorri, y + kRiga - alto, std::max(0.0f, y - (scelta == prossima(-1, 1) ? y : 0)));
    }

    void disegna_riga(const Riga &q, const SDL_FRect &z, bool scelto) {
        const float cy = z.y + z.h / 2, m = 20 * k;
        if (q.titolo) {
            riquadro(z, 14 * k, rgb(0xFFFFFF, 0.04f));
        } else {
            if (scelto) riquadro({z.x - 2 * k, z.y - 2 * k, z.w + 4 * k, z.h + 4 * k}, 16 * k, kRosa, kPesca);
            riquadro(z, 14 * k, scelto ? rgb(0x4B3A8E) : rgb(0x35276B));
        }
        scrivi(q.nome, z.x + m, cy, 18, q.titolo ? kGrigio : kBianco, !q.titolo);
        if (q.acceso >= 0) {
            const SDL_FRect i{z.x + z.w - m - 52 * k, cy - 14 * k, 52 * k, 28 * k};
            if (q.acceso) riquadro(i, 14 * k, kRosa, kPesca);
            else riquadro(i, 14 * k, rgb(0x1B1240));
            const float c = q.acceso ? i.x + i.w - 14 * k : i.x + 14 * k;
            riquadro({c - 10 * k, cy - 10 * k, 20 * k, 20 * k}, 10 * k, q.acceso ? kBianco : kGrigio);
            return;
        }
        const Colore cv = q.titolo ? kGrigio : kAzzurro;
        if (!q.cambia) {
            if (q.livello >= 0) riquadro({z.x + m, z.y + z.h - 8 * k, (z.w - 2 * m) * q.livello, 3 * k}, 1.5f * k, kRosa, kPesca);
            scrivi(q.valore, z.x + z.w - m, cy, 17, cv, false, DX);
            return;
        }
        // il valore tra due frecce, nella parte destra della riga
        const float sx = z.x + z.w * 0.47f, dx = z.x + z.w - m, mezzo = (sx + dx) / 2;
        const Colore f = scelto ? kBianco : kGrigio;
        for (int v = 0; v < 2; v++) {
            const float x = v ? dx : sx, a = (v ? -8 : 8) * k;
            SDL_Vertex t[3] = {{{x, cy}, f, {}}, {{x + a, cy - 7 * k}, f, {}}, {{x + a, cy + 7 * k}, f, {}}};
            SDL_RenderGeometry(ren, nullptr, t, 3, nullptr, 0);
        }
        if (q.livello >= 0) {
            const float largo = dx - sx - 100 * k, x0 = sx + 20 * k;
            riquadro({x0, cy - 3 * k, largo, 6 * k}, 3 * k, rgb(0x1B1240));
            riquadro({x0, cy - 3 * k, largo * std::max(q.livello, 0.01f), 6 * k}, 3 * k, kRosa, kPesca);
            riquadro({x0 + largo * q.livello - 8 * k, cy - 8 * k, 16 * k, 16 * k}, 8 * k, kBianco);
            scrivi(q.valore, dx - 18 * k, cy, 16, cv, false, DX);
        } else {
            scrivi(q.valore, mezzo, cy, 17, cv, true, CENTRO);
        }
    }

    void disegna() {
        inizia_fotogramma();
        zone.clear();
        // a sinistra: il nome e le schede
        const float barra = 250 * k;
        riquadro({-20 * k, -20 * k, barra + 20 * k, H + 40 * k}, 0, rgb(0x0D0724, 0.55f));
        disegna_logo(24 * k, 24 * k, 56 * k);
        scrivi("PlanetPort", 92 * k, 46 * k, 23, kBianco, true);
        scrivi(std::string(T("versione ", "version ")) + aggiorna::versione_attuale(), 92 * k, 69 * k, 12.5f, kGrigio);
        for (int i = 0; i < SCHEDE; i++) {
            const SDL_FRect z{14 * k, (112 + 52 * i) * k, barra - 28 * k, 44 * k};
            zona_schede[i] = z;
            if (i == scheda) riquadro(z, 14 * k, kRosa, kViola);
            scrivi(nome_scheda(i), z.x + 18 * k, z.y + z.h / 2, 18, i == scheda ? kBianco : kGrigio, i == scheda);
            if (i == AGGIORNAMENTI && i != scheda) {
                const auto f = aggiorna::vista().fase;  // un puntino quando c'è qualcosa da vedere
                if (f == aggiorna::Fase::Disponibile || f == aggiorna::Fase::Installato)
                    riquadro({z.x + z.w - 26 * k, z.y + z.h / 2 - 5 * k, 10 * k, 10 * k}, 5 * k, kAzzurro);
            }
        }
        const bool con_pad = !pad.empty();
        scrivi(con_pad ? nome_bottone(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) + " / " + nome_bottone(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) + T("  cambia scheda", "  switch page")
                       : T("Tab  cambia scheda", "Tab  switch page"),
               24 * k, H - 28 * k, 13, kGrigio);

        // a destra: titolo, righe, nota e GIOCA
        const float x = barra + 32 * k, largo = W - x - 32 * k;
        float y = 34 * k;
        if (scheda == GIOCA) {
            const SDL_FRect c{x, y, largo, 132 * k};
            riquadro(c, 20 * k, rgb(0x9A2C93, 0.55f), rgb(0xF5568F, 0.55f));
            if (icona) {
                const SDL_FRect i{c.x + 24 * k, c.y + 24 * k, 84 * k, 84 * k};
                riquadro({i.x - 4 * k, i.y - 4 * k, i.w + 8 * k, i.h + 8 * k}, 12 * k, kBianco);
                SDL_RenderTexture(ren, icona, nullptr, &i);
            } else {
                disegna_logo(c.x + 24 * k, c.y + 24 * k, 84 * k);
            }
            scrivi(g_game.name, c.x + 132 * k, c.y + 52 * k, 28, kBianco, true);
            scrivi(T("Pronto per giocare", "Ready to play"), c.x + 132 * k, c.y + 86 * k, 16, rgb(0xFFE3EC));
            y += 152 * k;
        } else {
            scrivi(nome_scheda(scheda), x, y + 16 * k, 28, kBianco, true);
            y += 54 * k;
        }
        const float fondo = H - 104 * k;
        zona_righe = {x - 4 * k, y - 4 * k, largo + 8 * k, fondo - y};
        const float alto = zona_righe.h / k, tutto = r.size() * kPasso;
        scorri = std::clamp(scorri, 0.0f, std::max(0.0f, tutto - alto + 4));
        const SDL_Rect taglio{(int)zona_righe.x, (int)zona_righe.y, (int)zona_righe.w, (int)zona_righe.h};
        SDL_SetRenderClipRect(ren, &taglio);
        for (size_t i = 0; i < r.size(); i++) {
            const SDL_FRect z{x, y + (i * kPasso - scorri) * k, largo, kRiga * k};
            zone.push_back(z);
            if (z.y + z.h > zona_righe.y && z.y < zona_righe.y + zona_righe.h) disegna_riga(r[i], z, !su_gioca && (int)i == scelta);
        }
        SDL_SetRenderClipRect(ren, nullptr);
        if (tutto > alto) {
            const float h = zona_righe.h * alto / tutto;
            riquadro({W - 18 * k, zona_righe.y + (zona_righe.h - h) * scorri / (tutto - alto + 4), 5 * k, h}, 2.5f * k, rgb(0xFFFFFF, 0.3f));
        }
        zona_gioca = {W - 32 * k - 210 * k, H - 82 * k, 210 * k, 56 * k};
        pulsante(zona_gioca, T("GIOCA", "PLAY"), su_gioca, 23);
        const std::string nota = su_gioca ? "" : r.empty() ? "" : r[scelta].nota;
        const auto linee = a_capo(nota, 14.5f, zona_gioca.x - x - 24 * k);
        const float y0 = zona_gioca.y + zona_gioca.h / 2 - (linee.size() - 1) * 10 * k;
        for (size_t i = 0; i < linee.size() && i < 3; i++) scrivi(linee[i], x, y0 + i * 20 * k, 14.5f, kGrigio);
    }
};

// ---- primo avvio: il file scelto nella finestra del sistema (risponde da un altro thread)
std::mutex scelto_mtx;
std::string scelto;
void SDLCALL file_scelto(void *, const char *const *file, int) {
    std::lock_guard l(scelto_mtx);
    if (file && file[0]) scelto = file[0];
}

}  // namespace

// un tasto per il comando che si sta assegnando; vero se l'evento è suo
bool assegna_evento(const SDL_Event &ev) {
    if (assegno < 0) return false;
    Settings &s = g_settings;
    auto fatto = [&] {
        assegno = -1;
        settings_save();
        return true;
    };
    if (ev.type == SDL_EVENT_KEY_DOWN) {
        const SDL_Scancode sc = ev.key.scancode;
        if (sc == SDL_SCANCODE_ESCAPE) return assegno = -1, true;
        // (quelli che il gioco usa per sé: Tab scambia gli schermi, i tasti funzione)
        if (sc == SDL_SCANCODE_TAB || (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12)) return true;
        assegna(s.key, assegno, sc);
        return fatto();
    }
    const bool levetta = assegno >= BIND_BUTTONS;  // (le direzioni di Kirby: sul controller è sempre la levetta)
    if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE || levetta) return true;
        assegna(s.pad, assegno, ev.gbutton.button);
        return fatto();
    }
    if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        const bool sx = ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER, dx = ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        if ((!sx && !dx) || ev.gaxis.value < 16000 || levetta) return true;
        assegna(s.pad, assegno, sx ? kBindLeftTrigger : kBindRightTrigger);
        return fatto();
    }
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) assegno = -1;
    return false;
}

bool assegna_in_corso() {
    if (assegno >= 0 && SDL_GetTicks() > assegno_fino) assegno = -1;
    return assegno >= 0;
}
void annulla_assegna() { assegno = -1; }

static std::string in_attesa() { return assegno >= 0 ? nome_comando(assegno) : ""; }

std::vector<Voce> voci(Pagina p, SDL_Window *finestra) {
    // (qui il launcher è chiuso: la finestra e i controller sono quelli del gioco)
    fin = finestra;
    pad.clear();
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++)
        if (SDL_Gamepad *g = SDL_GetGamepadFromID(ids[i])) pad.push_back(g);
    SDL_free(ids);
    assegna_in_corso();
    std::vector<Voce> v;
    for (Riga &r : righe(p == PAGINA_GRAFICA ? GRAFICA : p == PAGINA_SCHERMI ? SCHERMI : CONTROLLER)) {
        if (r.acceso >= 0) r.valore = r.acceso ? T("Acceso", "On") : T("Spento", "Off");  // (il launcher disegna un interruttore)
        if (r.tasto && v.size() && !v.back().attiva)
            v.push_back({T("Tasti: scegli un comando, poi premi il tasto che vuoi", "Buttons: choose one, then press the key you want"), "", "", nullptr, nullptr, true});
        if (r.tasto && r.nome != in_attesa()) r.nota.clear();  // (uguale per tutti: la dice già il titolo)
        v.push_back({r.nome, r.valore, r.nota, r.cambia, r.attiva, r.titolo, r.riavvio});
    }
    fin = nullptr;
    pad.clear();
    return v;
}

bool forzato(int argc, char **argv) {
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--launcher")) return !getenv("PLANETPORT_NO_LAUNCHER");
    return false;
}
bool richiesto(int argc, char **argv) {
    if (getenv("PLANETPORT_NO_LAUNCHER")) return false;
    if (forzato(argc, argv)) return true;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--play")) return false;
    for (const char *v : {"RECOMP_FRAMES", "RECOMP_INPUT", "RECOMP_DETERMINISTIC", "RECOMP_LIVE", "RECOMP_STATS"})
        if (getenv(v)) return false;
    const char *video = getenv("SDL_VIDEO_DRIVER");
    return !video || (strcmp(video, "dummy") && strcmp(video, "offscreen"));
}


bool prepara(const std::string &cartella, const std::string &mancanti) {
    using preparazione::Fase;
    apri_finestra();
    // solo il codice da rifare (un aggiornamento, o una preparazione interrotta): si parte senza chiedere niente
    bool serve_dump = preparazione::serve(cartella, mancanti) == preparazione::Serve::Dump;
    if (!serve_dump) preparazione::avvia("", cartella, mancanti);
    bool fatto = false, esci = false;
    std::string avviso;
    SDL_FRect zona{};
    auto premuto = [&] {
        avviso.clear();
        if (preparazione::in_corso()) {
            preparazione::annulla();
            serve_dump = preparazione::serve(cartella, mancanti) == preparazione::Serve::Dump;
        } else if (!serve_dump) {
            preparazione::avvia("", cartella, mancanti);
        } else {
            static const SDL_DialogFileFilter filtri[] = {{"Nintendo 3DS", "3ds;cci;cxi;app;cia"}, {"*", "*"}};
            SDL_ShowOpenFileDialog(file_scelto, nullptr, fin, filtri, 2, nullptr, false);
        }
    };
    while (!fatto && !esci) {
        std::string dump;
        for (SDL_Event ev; SDL_PollEvent(&ev);) {
            collega_controller(ev);
            if (ev.type == SDL_EVENT_QUIT) esci = true;
            if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data) dump = ev.drop.data;
            const float d = SDL_GetWindowPixelDensity(fin);
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && dentro(zona, ev.button.x * d, ev.button.y * d)) premuto();
            // (Annulla solo con il mouse: un tasto premuto per sbaglio non deve fermare tutto)
            if (const Azione a = azione(ev); (a == CONFERMA || a == GIOCA_ORA) && !preparazione::in_corso()) premuto();
        }
        {
            std::lock_guard l(scelto_mtx);
            if (!scelto.empty()) dump.swap(scelto), scelto.clear();
        }
        if (!dump.empty() && !preparazione::in_corso()) preparazione::avvia(dump, cartella, mancanti);
        const preparazione::Vista v = preparazione::aggiorna();
        if (v.fase == Fase::Errore) {
            // i file letti restano buoni anche se la parte dopo si è fermata
            serve_dump = preparazione::serve(cartella, mancanti) == preparazione::Serve::Dump;
            avviso = v.errore;
        }
        fatto = v.fase == Fase::Fatto;
        const bool lavora = preparazione::in_corso();

        inizia_fotogramma();
        disegna_logo(W / 2 - 60 * k, H / 2 - 270 * k, 120 * k);
        scrivi(T("Prepariamo il gioco", "Let's set the game up"), W / 2, H / 2 - 110 * k, 34, kBianco, true, CENTRO);
        float y = H / 2 - 62 * k;
        const char *testo =
            lavora ? T("Si fa una volta sola e può richiedere qualche minuto. Intanto puoi usare il computer.",
                       "This is done only once and can take a few minutes. You can use the computer meanwhile.")
            : serve_dump ? T("PlanetPort non contiene il gioco. Scegli la copia fatta dalla tua cartuccia (.3ds, .cci, .cxi, .app o .cia), oppure trascinala qui. Il file non viene modificato e niente lascia il computer.",
                             "PlanetPort does not contain the game. Choose the copy made from your own cartridge (.3ds, .cci, .cxi, .app or .cia), or drop it here. The file is not changed and nothing leaves this computer.")
                         : T("I file del gioco ci sono già: manca solo l'ultima parte, che riprende da dove era arrivata.",
                             "The game files are already here: only the last part is missing, and it goes on from where it was.");
        for (const std::string &l : a_capo(testo, 17, 760 * k)) {
            scrivi(l, W / 2, y, 17, kGrigio, false, CENTRO);
            y += 25 * k;
        }
        if (lavora) {
            const char *passo = v.fase == Fase::Lettura        ? T("1 di 3: leggo il gioco", "1 of 3: reading the game")
                                : v.fase == Fase::Traduzione   ? T("2 di 3: traduco il gioco per il PC", "2 of 3: translating the game for the PC")
                                                               : T("3 di 3: costruisco il programma", "3 of 3: building the program");
            char percento[8];
            snprintf(percento, sizeof percento, "%d%%", (int)(v.avanzamento * 100));
            const SDL_FRect barra{W / 2 - 300 * k, H / 2 + 34 * k, 600 * k, 14 * k};
            scrivi(passo, barra.x, barra.y - 14 * k, 16, kBianco);
            scrivi(percento, barra.x + barra.w, barra.y - 14 * k, 16, kBianco, true, DX);
            riquadro(barra, 7 * k, rgb(0xFFFFFF, 0.14f));
            riquadro({barra.x, barra.y, std::max(barra.h, barra.w * v.avanzamento), barra.h}, 7 * k, rgb(0xF5568F), rgb(0xFFB199));
        }
        zona = {W / 2 - 150 * k, H / 2 + (lavora ? 84 : 50) * k, 300 * k, 58 * k};
        pulsante(zona, lavora ? T("Annulla", "Cancel") : serve_dump ? T("Scegli il file", "Choose the file") : T("Riprendi", "Continue"),
                 !lavora, 20, !lavora);
        y = H / 2 + 150 * k;
        if (!lavora)
            for (const std::string &l : a_capo(avviso, 15, 860 * k)) {
                scrivi(l, W / 2, y, 15, kPesca, false, CENTRO);
                y += 22 * k;
            }
        mostra();
    }
    preparazione::annulla();
    chiudi_finestra();
    return fatto;
}

bool apri() {
    apri_finestra();
    if (aggiorna::disponibile()) {
        aggiorna::pulisci();
        if (g_settings.updates) aggiorna::avvia(g_settings.updates == 2);
    }
    const bool gioca = Launcher{}.ciclo();
    settings_save();
    chiudi_finestra();
    return gioca;
}

}  // namespace launcher_pc
