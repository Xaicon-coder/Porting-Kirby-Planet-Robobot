// Launcher di PlanetPort per computer (vedi launcher_pc.h). Si disegna con il renderer di SDL e con lo stesso testo
// del menu in gioco (runtime/text.h); si usa con mouse, tastiera o controller.
#include "launcher_pc.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <vector>

#include <unistd.h>

#include "aggiorna.h"
#include "mods_stato.h"
#include "gpu/texpack.h"
#include "gpu_iface.h"
#include "scena.h"
#include "scritte.h"
#include "suoni.h"
#include "../prepara/prepara.h"
#include "coop.h"
#include "goals.h"
#include "kernel.h"
#include "lang.h"
#include "loader.h"
#include "menu_stick.h"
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
bool in_gioco = false;  // le righe sono per il menu del gioco (voci)
std::vector<SDL_Gamepad *> pad;
using namespace scritte;  // (ren, k, W, H e tutte le lettere)

Uint64 aperto_da;  // (il tempo dello sfondo)

void apri_finestra() {
    if (fin) return;
    SDL_SetHint(SDL_HINT_APP_NAME, "PlanetPort");
#ifdef _WIN32
    // (come frontend_init: la ricerca dei controller DirectInput può fermare l'avvio per 30 secondi)
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) FATAL("SDL_Init: %s\n", SDL_GetError());
    fin = SDL_CreateWindow("PlanetPort", 1280, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!fin) FATAL("SDL_CreateWindow: %s\n", SDL_GetError());
    SDL_SetWindowMinimumSize(fin, 854, 480);
    ren = SDL_CreateRenderer(fin, nullptr);
    if (!ren) FATAL("SDL_CreateRenderer: %s\n", SDL_GetError());
    SDL_SetRenderVSync(ren, 1);
    if (SDL_Surface *s = SDL_LoadPNG_IO(SDL_IOFromConstMem(kIcona, sizeof kIcona), true)) {
        SDL_SetWindowIcon(fin, s);
        SDL_DestroySurface(s);
    }
    scena::carattere(true);
    aperto_da = SDL_GetTicksNS();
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
    scena::libera();
    scena::carattere(false);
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
    k = std::max(0.4f, std::min(W / 1280, H / 720));
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
}

// ---- comandi: gli eventi di mouse, tastiera e controller come poche azioni
enum Azione { NIENTE, SU, GIU, SINISTRA, DESTRA, CONFERMA, INDIETRO, SCHEDA_PRIMA, SCHEDA_DOPO, GIOCA_ORA };
// Conferma è il tasto che il controller chiama A. Su PlayStation è Cerchio, come nel gioco e dove sta la A di Nintendo,
// oppure Croce per chi ha messo lì la A di Kirby
bool e_conferma(SDL_Gamepad *g, SDL_GamepadButton b) {
    const SDL_GamepadButtonLabel l = SDL_GetGamepadButtonLabel(g, b);
    if (l == SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) return b == SDL_GAMEPAD_BUTTON_SOUTH;
    if (l == SDL_GAMEPAD_BUTTON_LABEL_CROSS || l == SDL_GAMEPAD_BUTTON_LABEL_CIRCLE)
        return (l == SDL_GAMEPAD_BUTTON_LABEL_CROSS) == (g_settings.pad[BIND_A] == SDL_GAMEPAD_BUTTON_SOUTH);
    return l == SDL_GAMEPAD_BUTTON_LABEL_A;
}
MenuStick levetta;
Azione della_levetta(MenuStick::Way v) {
    static constexpr Azione a[] = {NIENTE, SU, GIU, SINISTRA, DESTRA};
    return a[v];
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
    return della_levetta(levetta.event(ev, SDL_GetTicks()));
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
// clic:<x>/<y> (unità della finestra 1280x720), finestra:<l>/<a> (la sua misura), foto:<file.png>, aspetta:<fotogrammi>, esiste:<file> (lo aspetta), esci; un controller finto con
// trascina:<file> (sulla finestra), pad:<vendor>:<product> (esadecimali), che resta collegato anche nel gioco,
// premi:<tasto SDL> o lascia:<tasto SDL>, e asse:<asse SDL>/<valore>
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
        } else if (p.rfind("asse:", 0) == 0) {
            int g = 0, v = 0;
            sscanf(a.c_str(), "%d/%d", &g, &v);
            SDL_SetJoystickVirtualAxis(finto, g, (Sint16)v);
        } else if (p.rfind("finestra:", 0) == 0) {
            int w = 0, h = 0;
            sscanf(a.c_str(), "%d/%d", &w, &h);
            SDL_SetWindowSize(fin, w, h);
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
    bool acceso_prima = false;  // (un obiettivo raggiunto)
    bool titolo = false;
    bool tasto = false;    // un comando da assegnare
    bool riavvio = false;  // (nel menu in gioco: vale dal prossimo avvio)
    bool scelta() const { return !titolo && (cambia || attiva); }
};
enum Scheda { GRAFICA, SCHERMI, AUDIO, CONTROLLER, LAUNCHER, MOD, SCHEDE };
const char *nome_scheda(int s) {
    switch (s) {
    case GRAFICA: return T("Grafica", "Graphics");
    case SCHERMI: return T("Schermi", "Screens");
    case AUDIO: return T("Audio e velocità", "Audio & speed");
    case CONTROLLER: return T("Comandi", "Controls");
    case MOD: return T("Mod", "Mods");
    default: return "Launcher";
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
    int scale, msaa, aniso;
};
constexpr Qualita kQualita[] = {{"Leggera", "Light", 2, 1, 4},
                                {"Equilibrata", "Balanced", 0, 4, 16},
                                {"Alta", "High", 6, 4, 16},
                                {"Massima", "Maximum", 9, 4, 16}};
constexpr int kNQualita = sizeof kQualita / sizeof kQualita[0];
int qualita() {
    const Settings &s = g_settings;
    for (int i = 0; i < kNQualita; i++)
        if (s.scale == kQualita[i].scale && s.msaa == kQualita[i].msaa && s.aniso == kQualita[i].aniso)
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
    switch (sc) {
    case 0: return "-";
    case SDL_SCANCODE_UP: return T("Su", "Up");
    case SDL_SCANCODE_DOWN: return T("Giù", "Down");
    case SDL_SCANCODE_LEFT: return T("Sinistra", "Left");
    case SDL_SCANCODE_RIGHT: return T("Destra", "Right");
    }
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

void righe_aggiornamenti(std::vector<Riga> &r) {
    using aggiorna::Fase;
    Settings &s = g_settings;
    r.push_back(titolo(T("Versione installata", "Installed version"), aggiorna::versione_attuale()));
    if (!aggiorna::disponibile()) {
#ifdef __APPLE__
        r.push_back(titolo(T("Su Mac si aggiorna dai sorgenti", "On a Mac, update from the source")));
#else
        r.push_back(titolo(T("Lo aggiorna Recomp Launcher", "Updated by Recomp Launcher")));
#endif
        return;
    }
    const char *const modi[] = {T("Mai", "Never"), T("Avvisami", "Tell me"), T("Installa da solo", "Install by itself")};
    Riga a;
    a.nome = T("Cerca aggiornamenti all'avvio", "Look for updates at start");
    a.valore = modi[s.updates];
    a.nota = T("Il controllo chiede a GitHub l'elenco delle versioni. Senza il tuo consenso non parte nessuna richiesta.",
               "The check asks GitHub for the list of versions. Nothing is sent unless you turn it on.");
    a.cambia = [](int d) { ruota(g_settings.updates, {0, 1, 2}, d); };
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
}

// ---- l'immagine di sfondo scelta da chi gioca: una copia PNG accanto alle impostazioni, solo su questo computer
SDL_Texture *immagine_sfondo;
// (la stessa di open_texture_pack in frontend.cpp)
std::string cartella_texture() {
    const char *altra = getenv("PLANETPORT_TEXTURES");
    return altra ? altra : kernel::config_root() + "/textures";
}
std::string file_sfondo() { return kernel::config_root() + "/launcher-background.png"; }
void carica_sfondo() {
    SDL_DestroyTexture(immagine_sfondo);
    immagine_sfondo = nullptr;
    std::error_code e;
    if (!std::filesystem::exists(file_sfondo(), e)) return;
    if (SDL_Surface *s = SDL_LoadPNG(file_sfondo().c_str())) {
        immagine_sfondo = SDL_CreateTextureFromSurface(ren, s);
        SDL_DestroySurface(s);
        if (immagine_sfondo) SDL_SetTextureBlendMode(immagine_sfondo, SDL_BLENDMODE_NONE);
    }
}
bool metti_sfondo(const std::string &da) {
    SDL_Surface *s = SDL_LoadPNG(da.c_str());
    if (!s) return false;
    // (non più grande di quanto serva: le schede video vecchie hanno poca memoria. Serve lo schermo più grande, più il 6%
    // di quando lo sfondo si avvicina. Si dimezza finché si può: in un colpo solo i contorni verrebbero seghettati)
    float larga = 1920, alta = 1080;
    int quanti = 0;
    if (SDL_DisplayID *schermi = SDL_GetDisplays(&quanti)) {
        for (int i = 0; i < quanti; i++)
            if (const SDL_DisplayMode *m = SDL_GetDesktopDisplayMode(schermi[i]))
                larga = std::max(larga, m->w * m->pixel_density), alta = std::max(alta, m->h * m->pixel_density);
        SDL_free(schermi);
    }
    // l'immagine riempie la finestra, quindi conta il lato che avanza di meno
    const float q = std::min({1.0f, std::max(larga * 1.06f / s->w, alta * 1.06f / s->h), 4096.0f / std::max(s->w, s->h)});
    const int w = std::max(1, (int)std::lround(s->w * q)), h = std::max(1, (int)std::lround(s->h * q));
    while (s->w != w || s->h != h) {
        SDL_Surface *p = SDL_ScaleSurface(s, std::max(w, (s->w + 1) / 2), std::max(h, (s->h + 1) / 2), SDL_SCALEMODE_LINEAR);
        if (!p) break;
        SDL_DestroySurface(s), s = p;
    }
    const std::string nuovo = file_sfondo() + ".tmp";
    std::error_code e;
    const bool ok = SDL_SavePNG(s, nuovo.c_str());
    SDL_DestroySurface(s);
    if (ok) std::filesystem::rename(nuovo, file_sfondo(), e);
    if (ok && !e) carica_sfondo();
    return ok && !e;
}
// la risposta della finestra del sistema arriva da un altro thread
std::mutex sfondo_mtx;
std::string sfondo_scelto;
bool sfondo_rifiutato;
void SDLCALL sfondo_dal_sistema(void *, const char *const *file, int) {
    std::lock_guard l(sfondo_mtx);
    if (file && file[0]) sfondo_scelto = file[0];
}
void sfondo_da_mettere() {  // (a ogni fotogramma)
    std::string f;
    {
        std::lock_guard l(sfondo_mtx);
        f.swap(sfondo_scelto);
    }
    if (!f.empty()) sfondo_rifiutato = !metti_sfondo(f);
}

// il programma di chi entra nella partita di un altro (planetport/rete), se c'è
std::string secondo_giocatore() {
    std::error_code e;
#ifdef _WIN32
    const char *const nomi[] = {"PlanetPort Player 2.exe", "rete/planetport-player2.exe"};
#else
    const char *const nomi[] = {"PlanetPort Player 2", "rete/planetport-player2"};
#endif
    const auto qui = std::filesystem::path(platform::exe_path()).parent_path();
    for (const char *n : nomi)
        if (const auto p = qui / n; std::filesystem::is_regular_file(p, e)) return p.string();
    return "";
}
void apri_programma(const std::string &p) {
    const char *const arg[] = {p.c_str(), nullptr};
    SDL_Process *q = SDL_CreateProcess(arg, false);
    if (!q) LOG("launcher: %s\n", SDL_GetError());
    SDL_DestroyProcess(q);  // (continua da solo)
}

// La scheda delle mod: quelle nella cartella (le legge e le accende il motore, settings.h) e, nel launcher, quelle di
// GameBanana. In rete non va niente finché il giocatore non preme.
std::filesystem::path da_utf8(const std::string &s) { return std::filesystem::path(std::u8string(s.begin(), s.end())); }
std::string risultato(const gbmods::Risultato &r) {
    if (r.esito == gbmods::Esito::Installata) return T("Installata: ", "Installed: ") + r.cartella;
    return (r.esito == gbmods::Esito::NonCompatibile ? T("Non compatibile: ", "Not compatible: ") : T("Non installata: ", "Not installed: ")) + r.motivo;
}
void prepara_mod() { gbmods::stato::cartelle(da_utf8(mods_folder()), da_utf8(kernel::config_root() + "/mods-copia")); }
std::vector<Riga> righe_mod() {
    static std::vector<mods::Mod> ci_sono;
    static Uint64 lette = 0;  // (leggere la cartella vuol dire guardare ogni file: non a ogni fotogramma)
    if (!lette || SDL_GetTicks() - lette > 2000) ci_sono = mods_list(), lette = SDL_GetTicks();
    std::vector<Riga> r;
    r.push_back(titolo(ci_sono.empty() ? T("Nessuna mod installata", "No mods installed") : T("Le tue mod", "Your mods")));
    for (const mods::Mod &m : ci_sono) {
        Riga q;
        q.nome = m.name;
        q.acceso = m.on;
        q.nota = !m.warnings.empty() ? T(m.warnings[0].it.c_str(), m.warnings[0].en.c_str())
                                     : std::to_string(m.files) + T(" file del gioco sostituiti o aggiunti.", " game files replaced or added.");
        q.cambia = [nome = m.name, accesa = m.on](int) { mods_turn(nome, !accesa), lette = 0; };
        q.riavvio = true;
        r.push_back(q);
    }
    Riga c;
    c.nome = T("Apri la cartella delle mod", "Open the mods folder");
    c.nota = T("Una cartella per mod, con dentro romfs. PlanetPort non ne include.", "One folder per mod, with romfs inside. PlanetPort includes none.");
    c.attiva = [] {
        std::error_code e;
        std::filesystem::create_directories(da_utf8(mods_folder()), e);
        platform::open_folder(mods_folder());
    };
    r.push_back(c);
    if (in_gioco) return r;

    const gbmods::stato::Vista v = gbmods::stato::vista();
    r.push_back(titolo("GameBanana", v.lavora ? T("Un momento…", "One moment…") : v.elenco.dalla_copia ? T("Senza rete: elenco salvato", "Offline: saved list") : ""));
    if (v.elenco.voci.empty()) {
        Riga a;
        a.nome = T("Mostra le mod di GameBanana", "Show the mods on GameBanana");
        a.nota = !v.elenco.errore.empty() ? T("Non riesco a raggiungere GameBanana.", "Can't reach GameBanana.")
                                          : T("Chiede l'elenco a gamebanana.com. Puoi anche trascinare qui l'archivio di una mod.", "Asks gamebanana.com for the list. You can also drop a mod's archive here.");
        a.attiva = [] { prepara_mod(), gbmods::stato::apri(); };
        r.push_back(a);
    }
    if (v.fatto && !v.scelta) r.push_back(titolo(risultato(v.esito)));
    for (const gbmods::Voce &voce : v.elenco.voci) {
        Riga q;
        q.nome = voce.nome;
        q.valore = voce.autore;
        q.nota = voce.categoria;
        q.attiva = [id = voce.id] { gbmods::stato::scegli(id); };
        r.push_back(q);
        if (v.scelta != voce.id) continue;
        if (!v.scheda.errore.empty()) r.push_back(titolo(T("Non riesco a raggiungere GameBanana.", "Can't reach GameBanana.")));
        if (!v.scheda.file.empty())
            r.push_back(titolo(T("Licenza", "Licence"), v.scheda.licenza.empty() ? T("non dichiarata", "not stated") : v.scheda.licenza.substr(0, v.scheda.licenza.find('\n'))));
        for (const gbmods::File &f : v.scheda.file) {
            const std::string peso = std::to_string((f.byte + 999999) / 1000000) + " MB";
            if (!f.approvato) {
                r.push_back(titolo(f.nome, T("non controllato", "not checked")));
                continue;
            }
            Riga i;
            i.nome = T("Installa ", "Install ") + f.nome;
            i.valore = peso;
            i.nota = v.lavora  ? T("Un momento…", "One moment…")
                     : v.fatto ? risultato(v.esito)  // (nella nota: la riga scelta non si sposta)
                               : T("Si scarica da GameBanana e si controlla prima di installarla.", "Downloaded from GameBanana and checked before it is installed.");
            i.attiva = [file = f.id] { gbmods::stato::installa(file); };
            r.push_back(i);
        }
        if (voce.pagina.rfind("https://gamebanana.com/", 0) == 0) {
            Riga p;
            p.nome = T("Apri la sua pagina", "Open its page");
            p.nota = T("Descrizione, immagini e crediti, nel browser.", "Description, pictures and credits, in the browser.");
            p.attiva = [pagina = voce.pagina] { SDL_OpenURL(pagina.c_str()); };
            r.push_back(p);
        }
    }
    return r;
}

std::vector<Riga> righe(int scheda) {
    std::vector<Riga> r;
    Settings &s = g_settings;
    switch (scheda) {
    case GRAFICA: {
        r.push_back(riga_qualita());
        r.push_back(riga_fotogrammi());
        Riga ris;
        ris.nome = T("Risoluzione interna", "Internal resolution");
        // (i nomi dei monitor con la stessa altezza: 720, 1440 e 2160 righe; per il Full HD il multiplo intero subito sopra.
        // Le altre misure restano a chi le aveva scelte)
        const char *nome = s.scale == 1 ? "3DS" : s.scale == 3 ? "HD" : s.scale == 5 ? "Full HD" : s.scale == 6 ? "2K" : s.scale == 9 ? "4K" : "";
        const std::string misura = std::to_string(400 * s.scale) + " × " + std::to_string(240 * s.scale);
        ris.valore = !s.scale ? T("Automatica", "Automatic") : *nome ? nome + ("  (" + misura + ")") : misura;
        ris.nota = s.scale ? T("La misura dello schermo sopra, adattata alla finestra. È più stretto di un monitor: 5:3, non 16:9.",
                               "The top screen's size, fitted to the window. It is narrower than a monitor: 5:3, not 16:9.")
                           : T("Disegna al doppio della finestra e poi riduce. Scende da sola se la scheda video non ce la fa.",
                               "Draws at twice the window's size, then shrinks. Goes down by itself when the graphics card can't keep up.");
        ris.cambia = [](int d) {
            std::vector<int> scelte{0, 1, 2, 3, 5, 6, 9};
            if (std::find(scelte.begin(), scelte.end(), s.scale) == scelte.end())
                scelte.insert(std::upper_bound(scelte.begin(), scelte.end(), s.scale), s.scale);
            ruota(s.scale, scelte, d);
        };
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
        // (nel launcher la scheda video non è ancora aperta, e il numero dei modi è 1: l'AI si può scegliere comunque)
        const int modi = gpu::texture_filter_count();
        const bool ai = modi == 1 || modi > 3;
        Riga tf;
        // (in gioco vale il pacchetto letto all'avvio; nel launcher si guarda la cartella, ogni due secondi)
        static bool c_e = false;
        static Uint64 guardata = 0;
        if (in_gioco) {
            c_e = gpu::texpack_count() > 0;
        } else if (!guardata || SDL_GetTicks() - guardata > 2000) {
            c_e = gpu::texpack_there(cartella_texture());
            guardata = SDL_GetTicks();
        }
        const bool pacchetto = c_e;
        const int scelta = shown_texture_choice(s, pacchetto);
        const char *const scelte[] = {T("Originali", "Original"), "Full HD", "4K", T("Pacchetto", "Pack")};
        tf.nome = T("Texture", "Textures");
        tf.valore = scelte[scelta];
        tf.nota = scelta && !ai
                      ? T("Questa scheda video non regge l'upscaling AI: al suo posto c'è un filtro più semplice.",
                          "This graphics card can't do AI upscaling: a simpler filter takes its place.")
                  : scelta == 3
                      ? T("Usa i file PNG che metti nella cartella textures; quelli che mancano sono ridisegnati in 4K. PlanetPort non ne include.",
                          "Uses the PNG files you put in the textures folder; what is missing is redrawn in 4K. PlanetPort includes none.")
                  : pacchetto
                      ? T("Full HD e 4K ridisegnano le immagini del gioco mentre giochi. Serve una buona scheda video.",
                          "Full HD and 4K redraw the game's pictures while you play. They need a good graphics card.")
                      : T("Full HD e 4K ridisegnano le immagini del gioco. Pacchetto è spento: nessun file PNG nella cartella textures.",
                          "Full HD and 4K redraw the game's pictures. Pack is off: no PNG files in the textures folder.");
        tf.cambia = [pacchetto](int d) { turn_texture_choice(g_settings, d, pacchetto); };
        r.push_back(tf);
        if (s.tex_filter || filmati_convertiti()) {
            r.push_back(interruttore(filmati_convertiti() ? T("Filmati in Full HD", "Full HD videos") : T("Upscaling dei filmati", "Video upscaling"), s.video_upscaling,
                                     filmati_convertiti() ? T("Le copie in Full HD che hai convertito prendono il posto dei filmati originali.",
                                                              "The Full HD copies you converted take the place of the original videos.")
                                                          : T("Un filtro delicato, che non accentua i difetti della compressione. Spento: come sul 3DS.",
                                                              "A gentle filter that does not bring out compression artefacts. Off: as on the 3DS.")));
            r.back().riavvio = true;
        }
        {
            const char *const livelli[] = {T("Spenta", "Off"), T("Molto bassa", "Very low"), T("Bassa", "Low"), T("Media", "Medium"), T("Alta", "High"), "Ultra"};
            Riga n;
            n.nome = T("Grafica nuova (sperimentale)", "New graphics (experimental)");
            n.valore = livelli[std::clamp(s.new_graphics, 0, 5)];
            n.nota = T("Per ora funziona solo nel livello 1-1. Richiede una scheda video potente.",
                       "For now it only works in level 1-1. It needs a powerful graphics card.");
            n.cambia = [](int d) { ruota(g_settings.new_graphics, {0, 1, 2, 3, 4, 5}, d); };
            n.riavvio = true;
            r.push_back(n);
        }
        r.push_back(interruttore(T("Sincronia verticale", "Vertical sync"), s.vsync,
                                 T("Accesa evita le righe spezzate. Spenta riduce un po' il ritardo dei comandi.",
                                   "On avoids tearing. Off takes a little delay off the controls.")));
        r.push_back(interruttore(T("Ritardo minimo", "Lowest delay"), s.low_delay,
                                 T("I comandi rispondono prima. In cambio l'immagine può spezzarsi e i fotogrammi restano 60.",
                                   "The controls answer sooner. In exchange the picture may tear and the frame rate stays at 60.")));
        r.push_back(interruttore(T("Schermo intero", "Fullscreen"), s.fullscreen, T("Anche in gioco, con F11.", "In the game too, with F11.")));
        r.push_back(interruttore(T("Mostra i fotogrammi al secondo", "Show the frame rate"), s.show_fps,
                                 T("Un contatore in alto a sinistra.", "A counter in the top left corner.")));
        break;
    }
    case SCHERMI: {
        const char *const disposizioni[] = {T("Uno sopra l'altro", "Stacked"),
                                            T("Solo quello superiore", "Top screen only"),
                                            T("Affiancati", "Side by side"),
                                            T("Superiore in grande", "Large top screen"),
                                            T("Solo quello inferiore", "Bottom screen only"),
                                            T("Uno sopra l'altro, invertiti", "Stacked, bottom first")};
        Riga d;
        d.nome = T("Disposizione", "Layout");
        d.valore = disposizioni[std::clamp(s.layout, 0, 5)];
        d.nota = T("I due schermi del 3DS nella finestra. In gioco si cambia con F2. Se se ne vede uno solo, Tab li scambia.",
                   "The 3DS's two screens in the window. F2 changes it in the game. With one screen in view, Tab swaps them.");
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
        r.push_back(interruttore(T("Giroscopio del controller", "Controller gyro"), s.motion,
                                 T("Dove si inclina il 3DS, muovi un controller PS4, PS5 o Switch. O usa la levetta destra, T F G H, o il mouse con il tasto destro.",
                                   "Where you tilt the 3DS, move a PS4, PS5 or Switch controller. Or use the right stick, T F G H, or drag with the right mouse button.")));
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
            s.deadzone = nuove.deadzone, s.motion = nuove.motion;
        };
        r.push_back(z);
        break;
    }
    case MOD: return righe_mod();
    case LAUNCHER:
        righe_aggiornamenti(r);
        if (story::available())
            r.push_back(interruttore(T("Scegli la storia nel gioco", "Choose the story in the game"), s.story_choice,
                                     T("Dopo la schermata del titolo il gioco ti chiede quale storia giocare, l'originale o la difficile.",
                                       "After the title screen the game asks which story to play, the original or the hard one.")));
        r.push_back(interruttore(T("Apri il launcher all'avvio", "Open the launcher at start"), s.launcher,
                                 T("Se lo spegni il gioco parte subito. Lo ritrovi dal menu in gioco (F1), alla voce Torna al launcher.",
                                   "Off: the game starts right away. The in-game menu (F1) brings it back.")));
        r.push_back(interruttore(T("Suoni del launcher", "Launcher sounds"), s.launcher_sounds, T("Le note quando scegli e confermi.", "The notes when you choose and confirm.")));
        r.push_back(interruttore(T("Sfondo animato", "Moving background"), s.launcher_motion,
                                 T("Spento, il launcher lavora solo quando premi qualcosa: utile sui computer vecchi e a batteria.",
                                   "Off: the launcher only works when you press something, for old computers and laptops on battery.")));
        {
            Riga i;
            i.nome = T("Immagine di sfondo", "Background picture");
            i.valore = sfondo_rifiutato ? T("Non è un PNG leggibile", "Not a readable PNG") : immagine_sfondo ? T("La tua", "Yours") : T("Stelle e ingranaggi", "Stars and gears");
            i.nota = immagine_sfondo ? T("Premi per tornare alle stelle e agli ingranaggi.", "Press to go back to the stars and gears.")
                                     : T("Scegli un PNG, per esempio una foto del tuo gioco, o trascinalo qui. Resta su questo computer.", "Choose a PNG, such as a picture of your game, or drop it here. It stays on this computer.");
            i.attiva = [] {
                sfondo_rifiutato = false;
                if (immagine_sfondo) {
                    std::error_code e;
                    std::filesystem::remove(file_sfondo(), e);
                    return carica_sfondo();
                }
                static const SDL_DialogFileFilter filtri[] = {{"PNG", "png"}};
                SDL_ShowOpenFileDialog(sfondo_dal_sistema, nullptr, fin, filtri, 1, nullptr, false);
            };
            r.push_back(i);
        }
        if (const std::string p = secondo_giocatore(); !p.empty()) {
            Riga u;
            u.nome = T("Unisciti a un amico", "Join a friend");
            u.nota = T("Apre PlanetPort Player 2: serve solo l'invito che ti ha mandato chi ospita la partita.", "Opens PlanetPort Player 2: all it needs is the invite from the friend who hosts.");
            u.attiva = [p] { apri_programma(p); };
            r.push_back(u);
        }
        break;
    }
    return r;
}

bool dentro(const SDL_FRect &r, float x, float y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

// ---- pezzi comuni alle schermate. Il disegno è di 1280x720 unità, centrato in altezza; a destra segue la finestra
float Y(float y) { return H / 2 + (y - 360) * k; }
float destra(float x) { return W - (1280 - x) * k; }
bool ferma_la_prova() {
    static const bool f = getenv("PLANETPORT_PROVA_LAUNCHER") && !getenv("PLANETPORT_PROVA_ANIMAZIONI");
    return f;
}
bool si_muove() { return g_settings.launcher_motion && !ferma_la_prova(); }
scena::Vista vista() { return {W, H, k, H / 2, si_muove() ? (SDL_GetTicksNS() - aperto_da) / 1e9f : 0}; }

// la barra di quello che è scelto (la sua riga comincia a y)
void barra(float x, float y, float fino_a = 1) {
    if (fino_a < 1) {
        const SDL_Rect r{(int)((x - 2) * k), 0, (int)(694 * k * std::max(0.0f, fino_a)), (int)H};
        SDL_SetRenderClipRect(ren, &r);
    }
    scena::disegna(ren, scena::BARRA, vista(), x * k, Y(y - 2));
    if (fino_a < 1) SDL_SetRenderClipRect(ren, nullptr);
}
std::string tasto_si() {
    if (pad.empty()) return T("Invio", "Enter");
    return nome_bottone(e_conferma(pad[0], SDL_GAMEPAD_BUTTON_SOUTH) ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST);
}
std::string tasto_no() {
    if (pad.empty()) return "Esc";
    return nome_bottone(e_conferma(pad[0], SDL_GAMEPAD_BUTTON_SOUTH) ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH);
}

// ---- storie e copie dei salvataggi
bool due_storie() {
    static const bool prova = getenv("PLANETPORT_PROVA_STORIE");  // (nelle prove, con un programma che non è Robobot)
    return story::available() || prova;
}
int quante_storie() { return due_storie() ? (int)story::MODES : 1; }
// i salvataggi di una storia per volta (prima di story::boot, che poi sceglie quella da giocare)
struct Guarda {
    explicit Guarda(int storia) { story::look_at(storia); }
    ~Guarda() { story::look_at(story::ORIGINAL); }
};
std::string quando(tm t) {  // (una copia: localtime, qui sotto, riscrive la sua)
    const time_t ora = time(nullptr), ieri = ora - 86400;
    auto stesso = [&](time_t g) {
        const tm *q = localtime(&g);
        return q->tm_year == t.tm_year && q->tm_yday == t.tm_yday;
    };
    return stesso(ora) ? lang::date(T("oggi, %H:%M", "today, %H:%M"), t) : stesso(ieri) ? lang::date(T("ieri, %H:%M", "yesterday, %H:%M"), t)
                                                                           : lang::date("%d %B, %H:%M", t);
}
std::string maiuscola(std::string s) {
    if (!s.empty()) s[0] = (char)toupper((unsigned char)s[0]);
    return s;
}
std::string nome_copia(const SaveBackup &b) {
    tm t{};
    if (sscanf(b.name.c_str(), "%d-%d-%d %d.%d.%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return b.name;
    t.tm_year -= 1900, t.tm_mon -= 1, t.tm_isdst = -1;
    mktime(&t);
    return maiuscola(quando(t));
}

struct Launcher {
    enum Pagina { PRINCIPALE, SALVATAGGI, OBIETTIVI, IMPOSTAZIONI } pagina = PRINCIPALE;
    enum Tipo { STORIA, IN_DUE, V_OBIETTIVI, V_SALVATAGGI, V_IMPOSTAZIONI, ESCI };
    struct Scelta {
        Tipo tipo;
        int storia;
        std::string nome, sotto;
    };
    struct Storia {
        bool c_e = false;
        time_t scritto = 0;
        std::vector<SaveBackup> copie;
        SDL_Texture *foto[2] = {};  // gli schermi come erano quando si è smesso
    };
    std::vector<Storia> storie;
    std::vector<Scelta> menu;
    int scelto = 0;        // nel menu principale
    float da_scelta = 9;   // secondi da quando la voce è cambiata
    // salvataggi: su un disco (riga -1) o su una riga (0: fai una copia; poi le copie della storia)
    int disco = 0, riga = -1, conferma = -1, prima_copia = 0;
    std::string detto;
    int scheda = GRAFICA, scelta = 0, prima_riga = 0;
    std::vector<Riga> r;
    float passo = 0, dentro_campo = 0, giro = 0, giro_a = 0;  // l'ingranaggio delle pagine fa uno scatto a ogni scelta
    SDL_Texture *icona = nullptr;                              // quella del gioco, dalla copia di chi gioca
    SDL_FRect zona_si{}, zona_no{}, zone_schede[SCHEDE]{};
    std::vector<SDL_FRect> zone, zone_dischi;

    static constexpr int kRighe = 10, kCopie = 3;

    Launcher() {
        for (int s = 0; s < quante_storie(); s++) {
            storie.emplace_back();
            leggi(s);
            for (int i = 0; i < 2; i++) {
                const std::string f = kernel::config_root() + (s == story::HARD ? "/story-hard" : "") + (i ? "/last-bottom.png" : "/last-top.png");
                if (SDL_Surface *im = SDL_LoadPNG(f.c_str())) {
                    storie[s].foto[i] = SDL_CreateTextureFromSurface(ren, im);
                    SDL_DestroySurface(im);
                }
            }
        }
        if (std::vector<Uint32> px = smdh_icon(g_game.dir + "/exefs/icon.bin"); px.size() == 48 * 48) {
            px = scena::ingrandita(px, 48);
            icona = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, 192, 192);
            SDL_UpdateTexture(icona, nullptr, px.data(), 192 * 4);
            SDL_SetTextureBlendMode(icona, SDL_BLENDMODE_BLEND);
        }
        carica_sfondo();
        fai_menu();
        for (int i = 0; i < (int)menu.size(); i++)
            if (menu[i].tipo == STORIA && menu[i].storia == g_settings.story) scelto = i;
    }
    ~Launcher() {
        SDL_DestroyTexture(icona);
        SDL_DestroyTexture(immagine_sfondo);
        immagine_sfondo = nullptr;
        for (Storia &s : storie)
            for (SDL_Texture *t : s.foto) SDL_DestroyTexture(t);
    }
    void leggi(int s) {
        const Guarda g(s);
        storie[s].c_e = save_exists();
        storie[s].scritto = save_written();
        storie[s].copie = save_backups();
    }
    std::string ultimo(const Storia &s, const char *se_no) const {
        return s.c_e && s.scritto ? T("Ultimo salvataggio: ", "Last save: ") + quando(*localtime(&s.scritto)) : se_no;
    }
    static std::string quanti_obiettivi() { return std::to_string(goals::earned_count()) + T(" raggiunti su ", " earned of ") + std::to_string(goals::kGoals.size()); }
    static std::vector<Riga> righe_obiettivi() {
        std::vector<Riga> v;
        for (const goals::Goal &g : goals::kGoals) {
            const time_t t = goals::earned(g);
            Riga q;
            q.nome = T(g.it, g.en), q.nota = T(g.how_it, g.how_en);
            q.valore = t ? lang::date("%d %b %Y", *localtime(&t)) : std::to_string(g.points) + T(" punti", " points");
            q.acceso_prima = t != 0;
            q.attiva = [] {};
            v.push_back(std::move(q));
        }
        return v;
    }
    bool con_righe() const { return pagina == IMPOSTAZIONI || pagina == OBIETTIVI; }
    std::vector<Riga> le_righe() const { return pagina == OBIETTIVI ? righe_obiettivi() : righe(scheda); }
    void fai_menu() {
        menu.clear();
        menu.push_back({STORIA, story::ORIGINAL, storie[0].c_e ? T("Continua", "Continue") : T("Inizia", "Start"), ultimo(storie[0], T("Una partita nuova", "A new game"))});
        if (due_storie())
            menu.push_back({STORIA, story::HARD, T("Storia difficile", "Hard story"), ultimo(storie[1], T("Colpi doppi, cure dimezzate", "Double damage, half healing"))});
        if (coop::available()) menu.push_back({IN_DUE, 0, T("Gioca in due", "Play together"), T("In gioco, con Esc copi l'invito", "In the game, Esc copies the invite")});
        if (goals::available()) menu.push_back({V_OBIETTIVI, 0, T("Obiettivi", "Achievements"), quanti_obiettivi()});
        menu.push_back({V_SALVATAGGI, 0, T("Salvataggi", "Saves"), due_storie() ? T("Due storie e le loro copie", "Two stories and their copies") : T("Il tuo salvataggio e le copie", "Your save and its copies")});
        const auto fase = aggiorna::vista().fase;
        const bool nuova = fase == aggiorna::Fase::Disponibile || fase == aggiorna::Fase::Installato;
        menu.push_back({V_IMPOSTAZIONI, 0, T("Impostazioni", "Settings"), nuova ? T("C'è una versione nuova", "There is a new version") : T("Grafica, schermi, audio, comandi", "Graphics, screens, audio, controls")});
        menu.push_back({ESCI, 0, T("Esci", "Quit"), T("Chiudi PlanetPort", "Close PlanetPort")});
    }

    // ---- scelte. Quelle che chiudono il launcher danno 1 (gioca) o 0 (esci); le altre -1
    void scatto(int verso) { giro_a += verso * 4.5f; }
    void vai(int i) {
        i = (i + (int)menu.size()) % (int)menu.size();
        if (i == scelto) return;
        scelto = i, da_scelta = 0;
        suoni::suona(suoni::SCELTA, i);
    }
    void vai_scheda(int s) {
        scheda = (s + SCHEDE) % SCHEDE;
        annulla_assegna();
        r = righe(scheda);
        prima_riga = 0;
        scelta = std::max(0, prossima(-1, 1));
        scatto(1);
    }
    void apri(Pagina p) {
        pagina = p;
        riga = conferma = -1, disco = 0, prima_copia = 0;
        detto.clear();
        if (p == IMPOSTAZIONI) vai_scheda(scheda);
        if (p == OBIETTIVI) r = le_righe(), prima_riga = scelta = 0;
        suoni::suona(suoni::CONFERMA);
    }
    int prossima(int da, int d) const {
        for (int i = da + d; i >= 0 && i < (int)r.size(); i += d)
            if (r[i].scelta()) return i;
        return -1;
    }
    void usa(int i, int d) {  // d 0: conferma
        if (pagina == OBIETTIVI || i < 0 || i >= (int)r.size() || !r[i].scelta()) return;
        const Riga q = r[i];
        if (q.attiva) {
            if (d != 0) return;
            q.attiva();
            if (pagina == IMPOSTAZIONI && scheda == MOD) {  // (si apre una mod e se ne chiude un'altra: la scelta resta sua)
                r = le_righe();
                for (int j = 0; j < (int)r.size(); j++)
                    if (r[j].scelta() && r[j].nome == q.nome && r[j].valore == q.valore) scelta = j;
            }
        } else {
            q.cambia(d ? d : 1);
        }
        settings_save();
        suoni::suona(suoni::CAMBIO);
    }
    int gioca(int storia, bool in_due) {
        if (due_storie()) g_settings.story = storia;
        if (in_due) setenv("PLANETPORT_COOP", "1", 1);  // (il gioco apre la stanza da solo)
        else unsetenv("PLANETPORT_COOP");
        settings_save();
        return 1;
    }
    int usa_menu() {
        const Scelta &s = menu[scelto];
        switch (s.tipo) {
        case STORIA: return gioca(s.storia, false);
        case IN_DUE: return gioca(g_settings.story, true);
        case V_OBIETTIVI: apri(OBIETTIVI); return -1;
        case V_SALVATAGGI: apri(SALVATAGGI); return -1;
        case V_IMPOSTAZIONI: apri(IMPOSTAZIONI); return -1;
        case ESCI: return 0;
        }
        return -1;
    }
    void vai_disco(int d) {
        d = std::clamp(d, 0, (int)storie.size() - 1);
        if (d == disco && riga < 0) return;
        if (d != disco) prima_copia = 0;
        scatto(d < disco ? -1 : 1);
        disco = d, riga = conferma = -1;
        detto.clear();
        suoni::suona(suoni::SCELTA, d);
    }
    void vai_copia(int i) {
        i = std::clamp(i, -1, (int)storie[disco].copie.size());
        if (i == riga) return;
        scatto(i < riga ? -1 : 1);
        riga = i, conferma = -1;
        detto.clear();
        if (i >= 0) prima_copia = std::clamp(prima_copia, std::max(0, i - kCopie + 1), i);
        suoni::suona(suoni::CAMBIO);
    }
    int usa_salvataggi() {
        if (riga < 0) return gioca(disco, false);
        const Guarda g(disco);
        if (riga == 0) {
            detto = !save_exists() ? T("Non c'è ancora niente da copiare.", "There is nothing to copy yet.")
                    : save_backup_now() ? T("Copia fatta.", "Copy made.") : T("La copia non è riuscita.", "The copy failed.");
        } else if (conferma != riga) {
            conferma = riga;
            suoni::suona(suoni::CAMBIO);
            return -1;
        } else {
            const SaveBackup b = storie[disco].copie[riga - 1];
            detto = save_restore(b) ? T("Fatto: si riparte da quella copia. Il salvataggio di prima è tra le copie.", "Done: you will play on from that copy. The save from before is among the copies.")
                                    : T("Non è riuscito. Il salvataggio di prima è tra le copie.", "It failed. The save from before is among the copies.");
            riga = 0, prima_copia = 0, conferma = -1;
        }
        leggi(disco);
        fai_menu();
        suoni::suona(suoni::CONFERMA);
        return -1;
    }
    int conferma_qui() {
        if (pagina == PRINCIPALE) return usa_menu();
        if (pagina == SALVATAGGI) return usa_salvataggi();
        usa(scelta, 0);
        return -1;
    }
    void indietro() {
        if (pagina == PRINCIPALE) return vai((int)menu.size() - 1);
        if (conferma >= 0) conferma = -1;
        else pagina = PRINCIPALE, annulla_assegna(), fai_menu();
        suoni::suona(suoni::INDIETRO);
    }

    int clic(float x, float y) {
        if (dentro(zona_no, x, y)) return pagina == PRINCIPALE ? 0 : (indietro(), -1);
        if (dentro(zona_si, x, y)) return conferma_qui();
        for (int i = 0; i < (int)zone.size(); i++) {
            const SDL_FRect &z = zone[i];
            if (!dentro(z, x, y)) continue;
            if (pagina == PRINCIPALE) return vai(i), usa_menu();
            if (pagina == SALVATAGGI) return vai_copia(prima_copia + i), usa_salvataggi();
            const int q = prima_riga + i;
            if (q >= (int)r.size() || !r[q].scelta()) return -1;
            scelta = q;
            if (r[q].attiva) usa(q, 0);
            else usa(q, x > z.x + 382 * k && x < z.x + 517 * k ? -1 : 1);  // (la metà del valore dalla parte della freccia)
            return -1;
        }
        for (int i = 0; i < (int)zone_dischi.size(); i++)
            if (dentro(zone_dischi[i], x, y)) {
                if (i == disco && riga < 0) return usa_salvataggi();
                return vai_disco(i), -1;
            }
        if (pagina == IMPOSTAZIONI)
            for (int i = 0; i < SCHEDE; i++)
                if (dentro(zone_schede[i], x, y)) return vai_scheda(i), suoni::suona(suoni::SCELTA, i), -1;
        return -1;
    }
    void passa(float x, float y) {  // il mouse si muove: sceglie quello che ha sotto
        for (int i = 0; i < (int)zone.size(); i++)
            if (dentro(zone[i], x, y)) {
                if (pagina == PRINCIPALE) vai(i);
                else if (pagina == SALVATAGGI) vai_copia(prima_copia + i);
                else if (const int q = prima_riga + i; q != scelta && q < (int)r.size() && r[q].scelta()) scatto(q < scelta ? -1 : 1), scelta = q;
                return;
            }
    }
    void rotella(float d) {
        const int n = d > 0 ? -1 : 1;
        if (con_righe()) prima_riga = std::clamp(prima_riga + n, 0, std::max(0, (int)r.size() - kRighe));
        else if (pagina == SALVATAGGI) prima_copia = std::clamp(prima_copia + n, 0, std::max(0, (int)storie[disco].copie.size() + 1 - kCopie));
    }
    int tasto(Azione a, int verso) {
        if (a == GIOCA_ORA) return gioca(pagina == PRINCIPALE && menu[scelto].tipo == STORIA ? menu[scelto].storia : pagina == SALVATAGGI ? disco : g_settings.story, false);
        if (a == INDIETRO) return indietro(), -1;
        if (a == SCHEDA_PRIMA || a == SCHEDA_DOPO) {
            if (pagina != IMPOSTAZIONI) scheda = a == SCHEDA_DOPO ? 0 : SCHEDE - 1, apri(IMPOSTAZIONI);
            else vai_scheda(scheda + (a == SCHEDA_DOPO ? 1 : -1)), suoni::suona(suoni::SCELTA, scheda);
            return -1;
        }
        if (a == CONFERMA) return conferma_qui();
        const int su_giu = a == SU ? -1 : a == GIU ? 1 : 0;
        if (pagina == PRINCIPALE) {
            if (su_giu) vai(scelto + su_giu);
        } else if (pagina == SALVATAGGI) {
            if (su_giu) vai_copia(riga + su_giu);
            else if (riga < 0) vai_disco(disco + verso);
        } else if (su_giu) {
            int i = prossima(scelta, su_giu);
            if (i < 0) i = su_giu > 0 ? prossima(-1, 1) : prossima((int)r.size(), -1);
            if (i >= 0 && i != scelta) {
                scatto(su_giu), scelta = i;
                prima_riga = std::clamp(prima_riga, std::max(0, i - kRighe + 1), i == prossima(-1, 1) ? 0 : i);
                suoni::suona(suoni::CAMBIO);
            }
        } else {
            usa(scelta, verso);
        }
        return -1;
    }

    // vero: gioca; falso: esci
    bool ciclo() {
        Uint64 prima = SDL_GetTicksNS();
        int esito = -1, uguali = 0;
        Uint64 ultimo_evento = prima;
        while (esito < 0) {
            bool mosso = false;
            for (SDL_Event ev; SDL_PollEvent(&ev);) {
                mosso = true;
                collega_controller(ev);
                if (con_righe()) r = le_righe();
                if (ev.type == SDL_EVENT_QUIT) esito = 0;
                if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data) {  // nella scheda Mod è l'archivio di una mod, altrove lo sfondo
                    if (pagina == IMPOSTAZIONI && scheda == MOD) prepara_mod(), gbmods::stato::trascina(da_utf8(ev.drop.data));
                    else sfondo_rifiutato = !metti_sfondo(ev.drop.data);
                }
                if (assegna_evento(ev) || esito >= 0) continue;
                const float d = SDL_GetWindowPixelDensity(fin);
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) esito = clic(ev.button.x * d, ev.button.y * d);
                if (ev.type == SDL_EVENT_MOUSE_MOTION) passa(ev.motion.x * d, ev.motion.y * d);
                if (ev.type == SDL_EVENT_MOUSE_WHEEL && ev.wheel.y) rotella(ev.wheel.y);
                if (const Azione a = azione(ev); a != NIENTE && esito < 0) esito = tasto(a, a == SINISTRA ? -1 : a == DESTRA);
            }
            sfondo_da_mettere();
            if (!assegna_in_corso() && esito < 0) {
                if (const Azione a = della_levetta(levetta.held(SDL_GetTicks())); a != NIENTE) esito = tasto(a, a == SINISTRA ? -1 : a == DESTRA);
            }
            if (levetta.pushed()) mosso = true;
            if (con_righe()) {
                r = le_righe();
                scelta = std::clamp(scelta, 0, std::max(0, (int)r.size() - 1));
                if (!r.empty() && !r[scelta].scelta()) scelta = std::max({0, prossima(scelta, 1), prossima(scelta, -1)});
                prima_riga = std::clamp(prima_riga, 0, std::max(0, (int)r.size() - kRighe));
            }
            const Uint64 ora = SDL_GetTicksNS();
            passo = ferma_la_prova() ? -1 : std::min(0.1f, (ora - prima) / 1e9f);
            prima = ora;
            avanza();
            disegna();
            mostra();
            if (!suonato) suonato = true, suoni::apri(), suoni::suona(suoni::APERTURA);  // (dopo la prima immagine: aprire l'audio non la ritarda)
            // con lo sfondo fermo non serve ridisegnare di continuo: si aspetta il prossimo evento
            uguali = mosso ? 0 : uguali + 1;
            if (mosso) ultimo_evento = ora;
            if (ferma_la_prova()) continue;
            if (!g_settings.launcher_motion) {
                if (uguali > 40) SDL_WaitEventTimeout(nullptr, 250);
            } else if (ora - ultimo_evento > 1500000000) {
                // si muove solo lo sfondo, piano: 30 immagini al secondo bastano e un computer vecchio resta libero. Un tasto
                // interrompe l'attesa
                const int passati = (int)((SDL_GetTicksNS() - ora) / 1000000);
                if (passati < 33) SDL_WaitEventTimeout(nullptr, 33 - passati);
            }
        }
        if (esito == 1) {
            suoni::suona(suoni::PARTENZA);
            for (float t = ferma_la_prova() ? 1 : 0; t < 1;) {
                const Uint64 ora = SDL_GetTicksNS();
                passo = std::min(0.05f, (ora - prima) / 1e9f), prima = ora;
                t += passo / 0.45f;
                SDL_PumpEvents();
                disegna();
                scena::cerchio(ren, vista(), 1 - std::min(1.0f, t * t));
                mostra();
            }
        }
        return esito == 1;
    }
    bool suonato = false;
    void avanza() {
        const float a = pagina == PRINCIPALE ? 0 : 1;
        if (passo < 0) return void((da_scelta = 9, dentro_campo = a, giro = giro_a));
        da_scelta += passo;
        dentro_campo += (a - dentro_campo) * (1 - std::exp(-passo * 16));
        if (std::abs(a - dentro_campo) < 0.002f) dentro_campo = a;
        // (a scatti, come una ruota vera)
        const float manca = giro_a - giro, q = 90 * passo;
        giro = std::abs(manca) <= q ? giro_a : giro + (manca > 0 ? q : -q);
    }
    // ---- disegno
    void figura(float x, float y, float raggio, bool gioco, float stella, unsigned colore) {
        if (gioco && icona) scena::tonda(ren, icona, x, y, raggio * k);
        else scena::disegna(ren, scena::STELLA, vista(), x, y, stella, rgb(colore));
    }
    void disegna_menu() {
        // (con molte voci il menu parte più in alto, per restare sopra le linguette)
        float y = 118 - std::max(0.0f, (float)menu.size() * 72 + 76 - 520) / 2;
        for (int i = 0; i < (int)menu.size(); i++) {
            const Scelta &s = menu[i];
            const float alta = i == scelto ? 148 : 72;
            zone.push_back({60 * k, Y(y), 560 * k, alta * k});
            if (i != scelto) {
                lettere(s.nome, 94 * k, Y(y + 36), 36, kTitolo);
            } else {
                const float t = std::min(1.0f, da_scelta / 0.12f), x = 38 - 16 * (1 - t) * (1 - t), cima = y + 4;
                scena::disegna(ren, scena::TARGA, vista(), x * k, Y(cima));
                figura((x + 68) * k, Y(cima + 66), 41, s.tipo == STORIA && s.storia == story::ORIGINAL, 1, 0x3BC8BF);
                lettere(s.nome, (x + 148) * k, Y(cima + 44.5f), 42, kScelto, SX, 330);
                lettere(s.sotto, (x + 148) * k, Y(cima + 99), 19, kBuio, SX, 336);
            }
            y += alta;
        }
        // gli schermi come li si è lasciati
        const Scelta &s = menu[scelto];
        if (s.tipo != STORIA) return;
        const SDL_FRect dove[2] = {{destra(816), Y(88), 400 * k, 240 * k}, {destra(856), Y(337), 320 * k, 240 * k}};
        for (int i = 0; i < 2; i++) {
            SDL_Texture *t = storie[s.storia].foto[i];
            if (!t) continue;
            const SDL_FRect b{dove[i].x - 3 * k, dove[i].y - 3 * k, dove[i].w + 6 * k, dove[i].h + 6 * k};
            SDL_SetRenderDrawColorFloat(ren, 0x08 / 255.0f, 0x20 / 255.0f, 0x4A / 255.0f, 1);
            SDL_RenderFillRect(ren, &b);
            SDL_RenderTexture(ren, t, nullptr, &dove[i]);
        }
    }
    void disegna_nota(const std::string &testo, float y) {
        for (const std::string &l : a_capo(testo, 19, kNota, 650 * k)) lettere(l, 60 * k, Y(y + 13), 19, kNota), y += 25.7f;
    }
    void disegna_salvataggi() {
        lettere(T("Salvataggi", "Saves"), 60 * k, Y(49), 36, kTitolo);
        for (int i = 0; i < (int)storie.size(); i++) {
            const float x = (178 + i * 290) * k, y = Y(230);
            const bool su = i == disco && riga < 0;
            zone_dischi.push_back({x - 112 * k, y - 112 * k, 224 * k, 224 * k});
            scena::disco(ren, vista(), x, y, rgb(su ? 0xFF8A00 : i == disco ? 0x73DAF9 : 0x6F86E0), su ? 16 : 8);
            figura(x, Y(174), 30, i == 0, 0.85f, 0x077480);
            lettere(i ? T("Difficile", "Hard") : due_storie() ? T("Originale", "Original") : T("Partita", "Game"), x, Y(237), 31, kScelto, CENTRO, 180);
            const Storia &s = storie[i];
            lettere(s.c_e && s.scritto ? maiuscola(quando(*localtime(&s.scritto))) : T("Da iniziare", "Not started"), x, Y(276), 16, kBuio, CENTRO, 150);
        }
        const Storia &s = storie[disco];
        lettere(!due_storie() ? T("Le copie", "The copies") : disco ? T("Copie della storia difficile", "Copies of the hard story") : T("Copie della storia originale", "Copies of the original story"),
                60 * k, Y(390), 21, kNota);
        for (int i = prima_copia; i <= (int)s.copie.size() && i < prima_copia + kCopie; i++) {
            const float y = 414 + (i - prima_copia) * 42;
            const bool su = i == riga;
            zone.push_back({0, Y(y), 740 * k, 42 * k});
            if (su) barra(36, y);
            const Stile &st = su ? kRigaScelta : kRiga;
            lettere(i ? nome_copia(s.copie[i - 1]) : T("Fai una copia adesso", "Make a copy now"), 60 * k, Y(y + 21), 21, st, SX, 370);
            if (i) {
                const std::string &n = s.copie[i - 1].name;
                lettere(conferma == i ? T("Premi ancora per confermare", "Press again to confirm") : n.find(" before ") != std::string::npos ? T("Prima di un cambio", "Before a change")
                        : n.find(" auto") != std::string::npos ? T("Automatica", "Automatic") : T("Fatta da te", "Made by you"),
                        577 * k, Y(y + 21), 21, st, CENTRO, 260);
            }
        }
        barra_scorri(prima_copia, kCopie, (int)s.copie.size() + 1, 414);
        disegna_nota(!detto.empty() ? detto
                     : riga > 0 ? T("Rimette la storia com'era in quel momento. Prima di farlo salva una copia di quella attuale.", "Puts the story back as it was then. It makes a copy of the current one first.")
                     : riga == 0 ? T("Mette da parte la storia com'è adesso.", "Sets the story aside as it is now.")
                     : disco ? T("La stessa storia, molto più dura. Ha un salvataggio suo e non tocca quello originale.", "The same story, much harder. It has its own save and leaves the original alone.")
                             : T("Il gioco com'è nato. PlanetPort ne fa una copia da solo a ogni partita.", "The game as it was made. PlanetPort makes a copy by itself each time you play."),
                     566);
    }
    void barra_scorri(int prima, int viste, int tutte, float y) {
        if (tutte <= viste) return;
        const float h = viste * 42.0f, a = h * viste / tutte;
        riquadro({738 * k, Y(y), 6 * k, h * k}, 0, rgb(0x08275E));
        riquadro({738 * k, Y(y + (h - a) * prima / (tutte - viste)), 6 * k, a * k}, 0, rgb(0x8FE9E0));
    }
    void disegna_impostazioni() {
        lettere(T("Impostazioni", "Settings"), 60 * k, Y(49), 36, kTitolo);
        lettere(pad.empty() ? T("Tab: cambia pagina", "Tab: next page")
                            : nome_bottone(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) + "  " + nome_bottone(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) + T(": cambia pagina", ": change page"),
                690 * k, Y(52), 16, kChiaro, DX);
        float x = 60 * k;
        for (int i = 0; i < SCHEDE; i++) {
            const float w = lettere(nome_scheda(i), x, Y(92), 18, i == scheda ? kRiga : kChiaro);
            zone_schede[i] = {x - 8 * k, Y(76), w + 16 * k, 36 * k};
            if (i == scheda) riquadro({x, Y(104), w, 4 * k}, 0, rgb(0xFF8A00));
            x += w + 22 * k;
        }
        for (int i = prima_riga; i < (int)r.size() && i < prima_riga + kRighe; i++) {
            const float y = 126 + (i - prima_riga) * 42, cy = Y(y + 21);
            const Riga &q = r[i];
            const bool su = i == scelta && q.scelta();
            zone.push_back({0, Y(y), 740 * k, 42 * k});
            if (su) barra(36, y);
            const Stile &st = su ? kRigaScelta : q.titolo ? kChiaro : kRiga;
            const std::string valore = q.acceso >= 0 ? q.acceso ? T("Acceso", "On") : T("Spento", "Off") : q.valore;
            lettere(q.nome, 60 * k, cy, 21, st, SX, valore.empty() ? 640 : 372);
            scritte::valore(valore, 577 * k, cy, 21, st, su && q.cambia ? 216 : 262);
            if (su && q.cambia) freccia(442 * k, cy, -1), freccia(712 * k, cy, 1);
        }
        barra_scorri(prima_riga, kRighe, (int)r.size(), 126);
        if (scelta < (int)r.size()) disegna_nota(r[scelta].nota, 566);
    }
    void disegna_obiettivi() {
        lettere(T("Obiettivi", "Achievements"), 60 * k, Y(49), 36, kTitolo);
        lettere(quanti_obiettivi(), 690 * k, Y(52), 18, kChiaro, DX);
        for (int i = prima_riga; i < (int)r.size() && i < prima_riga + kRighe; i++) {
            const float y = 126 + (i - prima_riga) * 42, cy = Y(y + 21);
            const Riga &q = r[i];
            zone.push_back({0, Y(y), 740 * k, 42 * k});
            if (i == scelta) barra(36, y);
            const Stile &st = i == scelta ? kRigaScelta : q.acceso_prima ? kRiga : kChiaro;
            scena::disegna(ren, q.acceso_prima ? scena::STELLA : scena::STELLA_VUOTA, vista(), 76 * k, cy, 0.4f, rgb(i == scelta ? 0xFFFFFF : q.acceso_prima ? 0xFFD933 : 0x8FB4F5));
            lettere(q.nome, 100 * k, cy, 21, st, SX, 400);
            lettere(q.valore, 690 * k, cy, 21, st, DX, 170);
        }
        barra_scorri(prima_riga, kRighe, (int)r.size(), 126);
        if (scelta < (int)r.size()) disegna_nota(r[scelta].nota, 566);
    }
    void disegna() {
        inizia_fotogramma();
        zone.clear();
        zone_dischi.clear();
        for (SDL_FRect &z : zone_schede) z = {};
        scena::sfondo(ren, vista(), immagine_sfondo);
        if (dentro_campo > 0) scena::campo(ren, vista(), giro, dentro_campo);
        if (pagina == PRINCIPALE) disegna_menu();
        else if (dentro_campo > 0.6f && pagina == SALVATAGGI) disegna_salvataggi();
        else if (dentro_campo > 0.6f && pagina == OBIETTIVI) disegna_obiettivi();
        else if (dentro_campo > 0.6f) disegna_impostazioni();
        zona_no = linguetta(false, tasto_no(), pagina == PRINCIPALE ? T("Esci", "Quit") : conferma >= 0 ? T("Annulla", "Cancel") : T("Indietro", "Back"));
        const Tipo t = menu[scelto].tipo;
        zona_si = {};
        if (pagina == OBIETTIVI) return;  // (solo da leggere)
        zona_si = linguetta(true, tasto_si(),
                            pagina == PRINCIPALE ? t == STORIA || t == IN_DUE ? T("Gioca", "Play") : t == ESCI ? T("Esci", "Quit") : T("Apri", "Open")
                            : pagina == IMPOSTAZIONI ? T("Cambia", "Change")
                            : riga < 0 ? T("Gioca", "Play") : riga == 0 ? T("Copia", "Copy") : conferma == riga ? T("Conferma", "Confirm") : T("Rimetti", "Put back"));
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

// (qui il launcher è chiuso: la finestra e i controller sono quelli del gioco)
static void controller_del_gioco() {
    pad.clear();
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++)
        if (SDL_Gamepad *g = SDL_GetGamepadFromID(ids[i])) pad.push_back(g);
    SDL_free(ids);
}
std::string nome_del_bottone(int b) {
    controller_del_gioco();
    const std::string nome = nome_bottone(b);
    pad.clear();
    return nome;
}

std::vector<Voce> voci(Pagina p, SDL_Window *finestra) {
    fin = finestra;
    in_gioco = true;
    controller_del_gioco();
    assegna_in_corso();
    std::vector<Voce> v;
    for (Riga &r : righe(p == PAGINA_GRAFICA ? GRAFICA : p == PAGINA_SCHERMI ? SCHERMI : p == PAGINA_MOD ? MOD : CONTROLLER)) {
        if (r.acceso >= 0) r.valore = r.acceso ? T("Acceso", "On") : T("Spento", "Off");  // (il launcher disegna un interruttore)
        if (r.tasto && v.size() && !v.back().attiva)
            v.push_back({T("Tasti: scegli un comando, poi premi il tasto che vuoi", "Buttons: choose one, then press the key you want"), "", "", nullptr, nullptr, true});
        if (r.tasto && r.nome != in_attesa()) r.nota.clear();  // (uguale per tutti: la dice già il titolo)
        v.push_back({r.nome, r.valore, r.nota, r.cambia, r.attiva, r.titolo, r.riavvio});
    }
    fin = nullptr;
    in_gioco = false;
    pad.clear();
    return v;
}

bool forzato(int argc, char **argv) {
    if (getenv("PLANETPORT_TORNA_AL_LAUNCHER")) return !getenv("PLANETPORT_NO_LAUNCHER");  // (la voce del menu durante la partita)
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--launcher")) return !getenv("PLANETPORT_NO_LAUNCHER");
    return false;
}
bool richiesto(int argc, char **argv) {
    if (platform::other_launcher()) return false;  // (chi arriva da RecompLauncher ne ha già uno)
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
    SDL_FRect zona{}, zona_no{};
    std::vector<SDL_FRect> zone;
    int scelta = 0;
    const std::string altro = secondo_giocatore();  // (chi entra nella partita di un amico non ha bisogno del gioco)
    auto premuto = [&] {
        if (scelta == 1 && !preparazione::in_corso()) return apri_programma(altro);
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
            const bool in_corso = preparazione::in_corso();
            if (ev.type == SDL_EVENT_MOUSE_MOTION || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                const float mx = (ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.x : ev.button.x) * d, my = (ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.y : ev.button.y) * d;
                const bool giu = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                for (int i = 0; i < (int)zone.size(); i++)
                    if (dentro(zone[i], mx, my)) scelta = i, giu ? premuto() : void();
                if (giu && dentro(zona, mx, my)) premuto();
                // (Annulla solo con il mouse: un tasto premuto per sbaglio non deve fermare tutto)
                if (giu && dentro(zona_no, mx, my)) in_corso ? premuto() : void(esci = true);
            }
            const Azione a = in_corso ? NIENTE : azione(ev);
            if (a == CONFERMA || a == GIOCA_ORA) premuto();
            if (a == INDIETRO) esci = true;
            if ((a == SU || a == GIU) && zone.size() > 1) scelta ^= 1;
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
            if (!v.file_sbagliato && avviso.find(preparazione::registro()) == std::string::npos)
                avviso += std::string(T(" Registro: ", " Log: ")) + preparazione::registro();
            fprintf(stderr, "%s\n", avviso.c_str());
            // (una prova senza schermo e senza passi non ha nessuno che chiuda la finestra)
            const char *video = getenv("SDL_VIDEO_DRIVER");
            if (video && (!strcmp(video, "dummy") || !strcmp(video, "offscreen")) && !getenv("PLANETPORT_PROVA_LAUNCHER")) esci = true;
        }
        fatto = v.fase == Fase::Fatto;
        const bool lavora = preparazione::in_corso();
        std::vector<std::string> voci{serve_dump ? T("Scegli il file", "Choose the file") : T("Riprendi", "Continue")};
        if (!altro.empty()) voci.push_back(T("Entra nella partita di un amico", "Join a friend's game"));

        inizia_fotogramma();
        scena::sfondo(ren, vista());
        scena::campo(ren, vista(), scelta * 4.5f, 1);
        lettere(T("Prepariamo il gioco", "Let's set the game up"), 60 * k, Y(108), 42, kScelto);
        const char *testo =
            lavora ? T("Si fa una volta sola e può richiedere qualche minuto. Intanto puoi usare il computer.",
                       "This is done only once and can take a few minutes. You can use the computer meanwhile.")
            : serve_dump ? T("PlanetPort non contiene il gioco. Scegli la copia fatta dalla tua cartuccia (.3ds, .cci, .cxi, .app o .cia), oppure trascinala qui. Il file non viene modificato e niente lascia il computer.",
                             "PlanetPort does not contain the game. Choose the copy made from your own cartridge (.3ds, .cci, .cxi, .app or .cia), or drop it here. The file is not changed and nothing leaves this computer.")
                         : T("I file del gioco ci sono già: manca solo l'ultima parte, che riprende da dove era arrivata.",
                             "The game files are already here: only the last part is missing, and it goes on from where it was.");
        float y = 160;
        for (const std::string &l : a_capo(testo, 21, kNota, 650 * k)) lettere(l, 60 * k, Y(y + 14), 21, kNota), y += 30;
        y = std::max(y + 30, 320.0f);
        zone.clear();
        if (lavora) {
            lettere(v.fase == Fase::Attesa       ? T("Aspetto l'altra preparazione", "Waiting for the other setup")
                    : v.fase == Fase::Lettura    ? T("1 di 3: leggo il gioco", "1 of 3: reading the game")
                    : v.fase == Fase::Traduzione ? T("2 di 3: traduco il gioco per il PC", "2 of 3: translating the game for the PC")
                                                 : T("3 di 3: costruisco il programma", "3 of 3: building the program"),
                    60 * k, Y(y), 21, kNota);
            y += 26;
            riquadro({36 * k, Y(y - 2), 690 * k, 46 * k}, 0, rgb(0x08275E));
            barra(36, y, v.avanzamento);
            char pc[8];
            snprintf(pc, sizeof pc, "%d%%", (int)(v.avanzamento * 100));
            lettere(pc, 381 * k, Y(y + 21), 21, kRigaScelta, CENTRO);
            y += 62;
        } else {
            for (int i = 0; i < (int)voci.size(); i++, y += 48) {
                zone.push_back({0, Y(y), 740 * k, 46 * k});
                if (i == scelta) barra(36, y);
                lettere(voci[i], 60 * k, Y(y + 21), 21, i == scelta ? kRigaScelta : kRiga, SX, 640);
            }
        }
        if (!lavora && !avviso.empty())  // l'errore
            for (const std::string &l : a_capo(avviso, 18, kAvviso, 650 * k)) lettere(l, 60 * k, Y(y + 26), 18, kAvviso), y += 25;
        zona_no = linguetta(false, lavora ? "" : tasto_no(), lavora ? T("Annulla", "Cancel") : T("Esci", "Quit"));
        zona = lavora ? SDL_FRect{} : linguetta(true, tasto_si(), T("Scegli", "Choose"));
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
    const bool gioca = Launcher().ciclo();
    settings_save();
    chiudi_finestra();
    suoni::chiudi();
    return gioca;
}

}  // namespace launcher_pc
