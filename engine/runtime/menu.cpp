// The in-game menu. Pages are lists of rows rebuilt every frame from the current state (an immediate-mode
// layout), drawn with SDL's renderer in window pixels; text is rasterised in the system font (text.h) into cached
// textures. Keyboard, gamepad, mouse and fingers drive it: a finger drags the page to scroll it and
// a tap acts when the finger lifts.
#include "menu.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "audio_iface.h"
#include "cloud.h"
#include "coop.h"
#include "freecam.h"
#include "goals.h"
#include "gpu/texpack.h"
#include "gpu_iface.h"
#include "kirby2.h"
#include "lang.h"
#include "loader.h"
#include "menu_stick.h"
#include "platform.h"
#include "profile.h"
#include "settings.h"
#include "story.h"
#include "swkbd.h"
#include "text.h"
#include "touch.h"
#include "../../planetport/launcher/scena.h"
#include "../../planetport/launcher/scritte.h"
#ifdef PLANETPORT_LAUNCHER
#include "../../planetport/launcher/launcher_pc.h"  // (the computers' settings: the same rows as the launcher's)
#endif

namespace kernel {
std::string save_root();  // (kernel.h clashes with MacTypes.h)
}

namespace menu {
namespace {

using lang::T;

SDL_Window *win;
SDL_Renderer *ren;
bool open_ = false;
// whose clock the 3DS clock follows (a function: on Android the language can only be asked once SDL has started)
const char *device() { return HOST_MOBILE ? T("dispositivo", "device") : TARGET_OS_OSX ? "Mac" : "computer"; }
float fps = 0;
bool by_pad = false;  // the last button was a gamepad's: the hint names its buttons

// ---- text
struct Text {
    SDL_Texture *tex;
    int w, h;
};
std::map<std::string, Text> text_cache;

const Text &text(const std::string &s, float px, SDL_Color c, bool bold = false) {
    char key[64];
    snprintf(key, sizeof key, "|%.1f|%02x%02x%02x%02x|%d", px, c.r, c.g, c.b, c.a, bold);
    auto it = text_cache.find(s + key);
    if (it != text_cache.end()) return it->second;
    if (text_cache.size() > 400) {
        for (auto &[k, t] : text_cache) SDL_DestroyTexture(t.tex);
        text_cache.clear();
    }
    const text::Texture t = text::render(ren, s, px, c, bold);
    return text_cache[s + key] = {t.tex, t.w, t.h};
}

// ---- pages
struct Row {
    std::string label, value, note;
    std::function<void(int)> change;  // value rows: left/right (-1/+1)
    std::function<void()> activate;   // action rows
    bool header = false;              // section title, not selectable
    int star = -1;                    // a star before the label: 1 full, 0 empty
};
enum Page { MAIN, GOALS, SAVES, BACKUP, CLOCK, GRAPHICS, SCREENS, CONTROLS, SPEED, MODS, COOP, CONFIRM };
struct Level {
    Page page;
    int sel = 0;
    float scroll = 0;    // window pixels scrolled down the page
    bool follow = true;  // scroll to keep the selection in view (it moved by keys); a page the mouse or a finger
                         // points at stays put (the rows must not slide under it)
};
std::vector<Level> stack;
std::string confirm_text;
std::function<void()> confirm_yes;
SaveBackup picked;
std::string toast;
Uint64 toast_until;
Settings at_launch;  // (what the GPU backend started with, for the settings it reads only once)

void say(const std::string &s) {
    toast = s;
    toast_until = SDL_GetTicks() + 3000;
}
void push(Page p) { stack.push_back({p, 0}); }
void pop() {
    if (stack.size() > 1) stack.pop_back();
    else toggle();
}
void confirm(const std::string &q, std::function<void()> yes) {
    confirm_text = q;
    confirm_yes = std::move(yes);
    push(CONFIRM);
}
template <class T> void cycle(T &v, const std::vector<T> &opts, int dir) {
    auto it = std::find(opts.begin(), opts.end(), v);
    int i = it == opts.end() ? 0 : (int)(it - opts.begin());
    v = opts[(i + dir + (int)opts.size()) % opts.size()];
}
std::string onoff(bool b) { return b ? T("Acceso", "On") : T("Spento", "Off"); }
std::string when(time_t t) {
    return lang::date("%a %d %b, %H:%M", *localtime(&t));
}
bool cloud_restart;  // a save picked from the cloud: restored (and the game restarted) once it's downloaded

// Cloud saves (runtime/cloud.cpp): the bucket, each device's save of this game
void cloud_rows(std::vector<Row> &r) {
    CloudView v = cloud_view();
    if (cloud_restart && !v.fetched.empty()) {  // (restored as any backup is, then the game restarts)
        cloud_restart = false;
        SaveBackup b{v.fetched.substr(v.fetched.rfind('/') + 1), v.fetched, 0};
        if (save_restore(b)) frontend_restart();
        say(T("Il salvataggio scaricato non si può usare", "Could not use the downloaded save"));
    }
    if (cloud_restart && !v.busy && !v.error.empty()) cloud_restart = false;
    r.push_back({T("Salvataggi nel cloud", "Cloud saves"), "", "", nullptr, nullptr, true});
    if (!v.configured) {
        r.push_back({T("Collega…", "Connect…"), "", T("Prima copia la riga del tuo spazio, s3://<key ID>:<application key>@<endpoint>/<bucket>, poi scegli questa voce. Vale per tutti i giochi su questo ", "Copy your bucket's line first - s3://<key ID>:<application key>@<endpoint>/<bucket> - then select this. Every game on this ") + std::string(device()) + T(".", " uses it."),
                     nullptr, [] {
                         char *str = SDL_GetClipboardText();
                         std::string why;
                         if (cloud_connect(str ? str : "", &why)) say(T("Collegato", "Connected"));
                         else say(T("Collegamento non riuscito: ", "Can't connect: ") + why);
                         SDL_free(str);
                     }});
        return;
    }
    static Uint64 asked;  // (listed again when the page is shown, at most every 2 minutes)
    if (!v.busy && (!asked || SDL_GetTicks() - asked > 120000)) {
        asked = SDL_GetTicks();
        if (!v.listed || time(nullptr) - v.listed > 60) cloud_refresh();
    }
    std::string line = v.error.empty() ? v.status : v.error;
    if (v.progress >= 0) line += " " + std::to_string((int)(v.progress * 100)) + "%";
    r.push_back({T("Sincronizza questo dispositivo", "Sync this device"), onoff(v.sync), v.where, [v](int) { cloud_set_sync(!v.sync); }});
    r.push_back({T("Stato", "Status"), line.empty() ? (v.busy ? T("In corso…", "Working…") : "") : line, "", nullptr, nullptr, true});
    r.push_back({T("Carica adesso", "Upload now"), "", T("Questo dispositivo è \"", "This device is \"") + v.device + T("\" (cloud.ini nella cartella dei salvataggi).", "\" (cloud.ini in the saves folder)."), nullptr, [] {
                     cloud_upload_now();
                 }});
    r.push_back({T("Controlla di nuovo", "Check again"), "", "", nullptr, [] { cloud_refresh(); }});
    for (auto &s : v.slots) {
        std::string note = s.current ? T("È quello in uso qui.", "The save here now.") : !s.same_game ? T("Fatto con un'altra versione del gioco: non si usa.", "Made with other game files (another version): not used.")
                                                                           : T("Sceglilo per usare questo salvataggio.", "Select to use this save instead.");
        std::function<void()> use;
        if (!s.current && s.same_game)
            use = [s] {
                confirm(T("Usare il salvataggio di ", "Use the save from ") + s.device + " (" + when(s.saved) + T(")? Sostituisce quello che hai qui, di cui resta una copia, e il gioco si riavvia.", ")? It replaces the one here, which is backed up first, and the game restarts."),
                        [s] {
                            cloud_fetch(s.key);
                            cloud_restart = true;
                        });
            };
        r.push_back({s.device + (s.mine ? T(" (questo dispositivo)", " (this device)") : ""), when(s.saved), note, nullptr, use});
    }
    if (v.slots.empty() && v.listed) r.push_back({T("Nessun dispositivo ha ancora caricato un salvataggio di questo gioco", "No device has uploaded a save of this game yet"), "", "", nullptr, nullptr, true});
    r.push_back({T("Scollega…", "Disconnect…"), "", "", nullptr, [] {
                     confirm(T("Interrompere la sincronizzazione su questo dispositivo e dimenticare la chiave? I salvataggi nel cloud restano.", "Stop syncing on this device and forget the key? The saves in the bucket stay."), [] { cloud_disconnect(); });
                 }});
}
std::string goals_count() { return std::to_string(goals::earned_count()) + " / " + std::to_string(goals::kGoals.size()); }
bool story_pending() { return story::available() && g_settings.story != story::active(); }
bool restart_pending() {
    const Settings &s = g_settings;
    auto sorted = [](std::vector<std::string> v) { return std::sort(v.begin(), v.end()), v; };
    return sorted(s.mods_off) != sorted(at_launch.mods_off) || s.msaa != at_launch.msaa || s.aniso != at_launch.aniso || s.video_upscaling != at_launch.video_upscaling || s.new_graphics != at_launch.new_graphics;
}

void restart_for_graphics() {
    confirm(T("Riavviare il gioco? Quello che hai fatto dall'ultimo salvataggio si perde.", "Restart the game? Progress since its last save is lost."),
            [] { frontend_restart(); });
}

#ifdef PLANETPORT_LAUNCHER
// the launcher's rows (planetport/launcher), so that a setting reads the same before and during the game
void launcher_rows(std::vector<Row> &r, launcher_pc::Pagina p) {
    for (auto &v : launcher_pc::voci(p, win))
        r.push_back({v.nome, v.valore, v.riavvio ? v.nota + T(" Vale dopo un riavvio.", " Applies after a restart.") : v.nota, v.cambia, v.attiva, v.titolo});
}
#endif

// Puts into effect what changed in the settings since `old`. (Anti-aliasing, texture filtering and the videos' copies
// wait for a restart: the pages say so.)
void apply(const Settings &old) {
    const Settings &s = g_settings;
    if (s.scale != old.scale) frontend_set_scale_mode(s.scale);
    if (s.tex_filter != old.tex_filter) gpu::set_texture_filter(s.tex_filter);
    if (s.texture_size != old.texture_size) gpu::set_texture_size(s.texture_size);
    if (s.texture_packs != old.texture_packs) gpu::texpack_enable(s.texture_packs);
    if (s.layout != old.layout) frontend_set_layout(s.layout);
    if (s.split != old.split) frontend_set_split(s.split);
    if (s.fullscreen != old.fullscreen) frontend_set_fullscreen(s.fullscreen);
    if (s.volume != old.volume) audio::set_volume(s.volume / 100.0f);
}

std::string clock_text(const char *fmt) {
    time_t t = time(nullptr) + (time_t)g_settings.clock_offset;
    return lang::date(fmt, *localtime(&t));
}
// moves one field of the 3DS date (tm_year, tm_mon, ...) and keeps the rest
void shift_clock(int tm::*field, int dir) {
    time_t now = time(nullptr), t = now + (time_t)g_settings.clock_offset;
    tm lt;
    localtime_r(&t, &lt);
    lt.*field += dir;
    lt.tm_isdst = -1;
    g_settings.clock_offset = (s64)(mktime(&lt) - now);
}

std::vector<Row> rows(Page p) {
    std::vector<Row> r;
    Settings &s = g_settings;
    switch (p) {
    case MAIN:
        r.push_back({T("Riprendi", "Resume"), "", "", nullptr, [] { toggle(); }});
        r.push_back({T("Impostazioni", "Settings"), "",
#ifdef PLANETPORT_LAUNCHER
                     T("Grafica, schermi, velocità, audio e comandi.", "Graphics, screens, speed, audio and controls."),
#else
                     T("Grafica, velocità e audio.", "Graphics, speed and audio."),
#endif
                     nullptr, [] { push(GRAPHICS); }});
        if (story::available()) {
            r.push_back({T("Storia", "Story"), s.story == story::HARD ? T("Difficile", "Hard") : T("Originale", "Original"),
                         s.story == story::HARD ? T("La stessa storia, molto più dura, con un salvataggio suo.", "The same story, much harder, with its own save.")
                                                : T("Il gioco com'è nato.", "The game as it was made."),
                         [&s](int d) { s.story = (s.story + d + story::MODES) % story::MODES; }});
            r.push_back({T("Scegli la storia nel gioco", "Choose the story in the game"), onoff(s.story_choice),
                         T("Dopo la schermata del titolo il gioco chiede quale storia giocare. Dal prossimo avvio.",
                           "The game asks which story to play after its title. From the next start."),
                         [&s](int) { s.story_choice = !s.story_choice; }});
            if (story_pending())
                r.push_back({T("Riavvia per cambiare storia", "Restart to change story"), "", "", nullptr, [] {
                                 confirm(T("Riavviare nell'altra storia? Ognuna ha il suo salvataggio. Quello che hai fatto dall'ultimo salvataggio si perde.", "Restart in the other story? Each keeps its own save; progress since the last save is lost."), [] { frontend_restart(); });
                             }});
        }
#if HOST_MOBILE
        r.push_back({T("Inclina il telefono", "Tilt the phone"), onoff(s.motion),
                     T("Dove il gioco chiede di inclinare il 3DS, muovi il telefono o un controller con il giroscopio.", "Where the game asks you to tilt the 3DS, move the phone, or a gamepad with a gyro."),
                     [&s](int) { s.motion = !s.motion; }});
#endif
        if (coop::available()) r.push_back({T("Gioca con un amico", "Play with a friend"), "", "", nullptr, [] { push(COOP); }});
        if (goals::available())
            r.push_back({T("Obiettivi", "Achievements"), goals_count(), "", nullptr, [] { push(GOALS); }});
        r.push_back({T("Salvataggi", "Saves"), "", "", nullptr, [] { push(SAVES); }});
        r.push_back({T("Orologio", "Clock"), clock_text("%d %b %Y %H:%M"), "", nullptr, [] { push(CLOCK); }});
        if (!profile::stacks().kinds.empty())
            r.push_back({T("Raggruppa gli oggetti", "Stack items"), onoff(s.stack_items),
                         T("Più oggetti uguali stanno in una sola tasca. Spento: tornano nelle tasche libere, se c'è posto.", "Several of the same item share one pocket, as in New Horizons. Off: stacks go back to free pockets as room allows."),
                         [&s](int) { s.stack_items = !s.stack_items; }});
        if (freecam::configured()) {
            r.push_back({T("Telecamera libera", "Free camera"), onoff(s.free_camera),
                         T("La levetta destra gira la telecamera intorno a Link. Il puntamento la riporta dietro di lui.", "The right stick turns the camera around Link. Z-targeting puts it back behind him."),
                         [&s](int) { s.free_camera = !s.free_camera; }});
            if (s.free_camera)
                r.push_back({T("Telecamera su e giù", "Camera up/down"), s.camera_invert_y ? T("Invertita", "Inverted") : T("Normale", "Normal"),
                             s.camera_invert_y ? T("Con la levetta in su si guarda in basso.", "Pushing the stick up looks down.") : T("Con la levetta in su si guarda in alto.", "Pushing the stick up looks up."),
                             [&s](int) { s.camera_invert_y = !s.camera_invert_y; }});
        }
        if (restart_pending()) r.push_back({T("Riavvia per applicare la nuova grafica", "Restart to apply the graphics changes"), "", "", nullptr, restart_for_graphics});
        r.push_back({T("Riavvia il gioco", "Restart game"), "", "", nullptr, [] {
                         confirm(T("Riavviare il gioco? Quello che hai fatto dall'ultimo salvataggio si perde.", "Restart the game? Progress since its last save is lost."), [] { frontend_restart(); });
                     }});
#ifdef PLANETPORT_LAUNCHER
        if (!platform::other_launcher()) r.push_back({T("Torna al launcher", "Back to the launcher"), "", "", nullptr, [] {
                         confirm(T("Uscire dal gioco? Quello che hai fatto dall'ultimo salvataggio si perde.", "Leave the game? Progress since its last save is lost."), [] { frontend_open_launcher(); });
                     }});
#endif
#ifdef RECOMP_MODULES
        r.push_back({T("Scegli un altro gioco", "Choose another game"), "", "", nullptr, [] {
                         confirm(T("Lasciare questo gioco? Quello che hai fatto dall'ultimo salvataggio si perde.", "Leave this game? Progress since its last save is lost."), [] { frontend_choose_game(); });
                     }});
#endif
#if !HOST_MOBILE  // (iOS apps are left from the app switcher)
        r.push_back({T("Esci", "Quit"), "", "", nullptr, [] {
                         confirm(T("Uscire? Quello che hai fatto dall'ultimo salvataggio si perde.", "Quit? Progress since the game's last save is lost."), [] { frontend_quit(); });
                     }});
#endif
        break;
    case GOALS:
        r.push_back({T("Raggiunti", "Earned"), goals_count(), "", nullptr, nullptr, true});
        r.push_back({T("Avviso quando ne raggiungi uno", "Notice when you earn one"), onoff(s.goal_notices), "", [&s](int) { s.goal_notices = !s.goal_notices; }});
        for (const goals::Goal &g : goals::kGoals) {
            const time_t t = goals::earned(g);  // (selectable, so that the page scrolls)
            r.push_back({T(g.it, g.en), t ? lang::date("%d %b %Y", *localtime(&t)) : std::to_string(g.points) + T(" punti", " points"), T(g.how_it, g.how_en), nullptr, [] {}, false, t ? 1 : 0});
        }
        break;
    case SAVES: {
        r.push_back({T("Salvataggio attuale", "Current save"), save_summary(), T("Il gioco salva da solo: questi sono i suoi dati.", "The game saves by itself; this is the data it keeps."), nullptr, nullptr, true});
        r.push_back({T("Fai una copia adesso", "Back up now"), "", "", nullptr, [] { say(save_backup_now() ? T("Copia fatta", "Backed up") : T("Non c'è ancora niente da copiare", "Nothing to back up")); }});
        r.push_back({T("Fai una copia a ogni avvio", "Back up at each launch"), onoff(s.auto_backup), T("Tiene le ultime 5 copie automatiche.", "Keeps the last 5 automatic copies."),
                     [&s](int) { s.auto_backup = !s.auto_backup; }});
        if (!profile::unsaved_marks().empty())
            r.push_back({T("Ignora le uscite senza salvare", "Forgive unsaved quits"), onoff(s.forgive_unsaved),
                         T("Dopo una chiusura senza salvare il gioco riparte senza rimproveri. Vale dal prossimo avvio.", "After a crash or closing without saving, the game goes on from what it last wrote without scolding you (Resetti). Applies at the next launch."),
                         [&s](int) { s.forgive_unsaved = !s.forgive_unsaved; }});
#if !HOST_MOBILE
        r.push_back({TARGET_OS_OSX ? T("Mostra nel Finder", "Show in Finder") : T("Apri la cartella", "Show the folder"), "", "", nullptr,
                     [] { platform::open_folder(kernel::save_root()); }});
#endif
        cloud_rows(r);
        if (save_exists())
            r.push_back({T("Elimina il salvataggio…", "Delete save…"), "", "", nullptr, [] {
                             confirm(T("Eliminare il salvataggio attuale e riavviare il gioco? Ne resta una copia.", "Delete the current save and restart the game? A copy is kept in the backups."), [] {
                                 if (save_delete_current()) frontend_restart();
                                 say(T("Il salvataggio non è stato eliminato", "Could not delete the save"));
                             });
                         }});
        auto bs = save_backups();
        r.push_back({bs.empty() ? T("Ancora nessuna copia", "No backups yet") : T("Copie", "Backups"), "", "", nullptr, nullptr, true});
        for (auto &b : bs)
            r.push_back({b.name, std::to_string((b.bytes + 1023) / 1024) + " KB", "", nullptr, [b] {
                             picked = b;
                             push(BACKUP);
                         }});
        break;
    }
    case BACKUP:
        r.push_back({T("Copia ", "Backup ") + picked.name, std::to_string((picked.bytes + 1023) / 1024) + " KB", "", nullptr, nullptr, true});
        r.push_back({T("Ripristina questa copia…", "Restore this backup…"), "", "", nullptr, [] {
                         confirm(T("Sostituire il salvataggio attuale con questa copia e riavviare il gioco? Prima si fa una copia di quello attuale.", "Replace the current save with this backup and restart the game? The current save is backed up first."),
                                 [] {
                                     if (save_restore(picked)) frontend_restart();
                                     say(T("La copia non è stata ripristinata", "Could not restore the backup"));
                                 });
                     }});
        r.push_back({T("Elimina questa copia…", "Delete this backup…"), "", "", nullptr, [] {
                         confirm(T("Eliminare questa copia? Non si può annullare.", "Delete this backup? This cannot be undone."), [] {
                             say(save_delete_backup(picked) ? T("Copia eliminata", "Backup deleted") : T("Non è stata eliminata", "Could not delete it"));
                             stack.pop_back();  // (the confirmation is already closed) leave the backup page
                         });
                     }});
        break;
    case COOP: {  // a second player over the network (coop.h)
        const coop::View v = coop::view();
        if (!v.open) {
            const bool restart = kirby2::needs_restart();
            r.push_back({T("Apri la partita a un amico", "Open the game to a friend"), "",
                         kirby2::ready() ? T("Il gioco gira qui. Il tuo amico entra con PlanetPort Player 2, senza avere il gioco, e guida un secondo Kirby che non può salire sul robot.",
                                             "The game runs here. Your friend joins with PlanetPort Player 2, without the game, and plays a second Kirby, who cannot ride the robot.")
                                         : T("Il gioco gira qui. Il tuo amico entra con PlanetPort Player 2, senza avere il gioco, e può solo guardare.",
                                             "The game runs here. Your friend joins with PlanetPort Player 2, without the game, and can only watch."),
                         nullptr, [restart] {
                             if (!restart) {
                                 if (!coop::open()) say(coop::view().message);
                                 return;
                             }
                             confirm(T("Il gioco si riavvia per fare posto al secondo Kirby. Quello che hai fatto dall'ultimo salvataggio si perde. Poi torna in questa pagina per copiare l'invito.",
                                       "The game restarts to make room for the second Kirby. Progress since its last save is lost. Then come back to this page to copy the invite."),
                                     [] {
                                         setenv("PLANETPORT_COOP", "1", 1);  // (coop::init() opens it)
                                         frontend_restart();
                                     });
                         }});
            if (!v.message.empty()) r.push_back({v.message, "", "", nullptr, nullptr, true});
            break;
        }
        r.push_back({v.connected ? T("Il tuo amico è in partita", "Your friend is in") : T("In attesa del tuo amico", "Waiting for your friend"), v.details, "", nullptr, nullptr, true});
        if (!v.connected) {
            r.push_back({T("Copia l'invito", "Copy the invite"), "",
                         T("Mandalo solo al tuo amico: chi ce l'ha può entrare. Cambia ogni volta che apri la partita.", "Send it to your friend only: whoever has it can come in. It changes every time you open the game."),
                         nullptr, [v] {
                             say(!v.invite.empty() && SDL_SetClipboardText(v.invite.c_str()) ? T("Copiato", "Copied")
                                                                                            : T("Nessun invito: controlla la rete", "No invite: check the network"));
                         }});
            if (!v.message.empty())
                r.push_back({T("Solo stessa rete o VPN", "Same network or VPN only"), "", v.message, nullptr, [] {}});
        }
        r.push_back({T("Smetti di giocare insieme", "Stop playing together"), "", "", nullptr, [] {
                         coop::close();
                         unsetenv("PLANETPORT_COOP");
                     }});
        break;
    }
    case CLOCK: {
        const s64 o = s.clock_offset;
        r.push_back({T("Orologio del 3DS", "3DS clock"), clock_text("%a %d %b %Y, %H:%M:%S"),
                     o == 0 ? std::string(T("Segue l'orologio del ", "Follows the ")) + device() + T(".", "'s clock.")
                            : std::string(T("Diverso dall'orologio del ", "Set apart from the ")) + device() + T(": continua da questa data.", "'s clock; it keeps running from there."),
                     nullptr, nullptr, true});
        r.push_back({T("Anno", "Year"), clock_text("%Y"), "", [](int d) { shift_clock(&tm::tm_year, d); }});
        r.push_back({T("Mese", "Month"), clock_text("%B"), "", [](int d) { shift_clock(&tm::tm_mon, d); }});
        r.push_back({T("Giorno", "Day"), clock_text("%d"), "", [](int d) { shift_clock(&tm::tm_mday, d); }});
        r.push_back({T("Ora", "Hour"), clock_text("%H"), "", [](int d) { shift_clock(&tm::tm_hour, d); }});
        r.push_back({T("Minuto", "Minute"), clock_text("%M"), "", [](int d) { shift_clock(&tm::tm_min, d); }});
        r.push_back({std::string(T("Usa l'orologio del ", "Use the ")) + device() + T("", "'s clock"), "", T("I giochi leggono l'orologio quando serve, e alcuni si accorgono se cambia.", "Games read the clock when they need it; some notice when it moves."),
                     nullptr, [&s] { s.clock_offset = 0; }});
        break;
    }
#ifdef PLANETPORT_LAUNCHER
    case GRAPHICS:
        if (const int cur = frontend_current_scale())
            r.push_back({T("Risoluzione in uso", "Resolution in use"), std::to_string(cur) + "×  (" + std::to_string(400 * cur) + " × " + std::to_string(240 * cur) + ")", "", nullptr, nullptr, true});
        else
            r.push_back({T("La grafica software non usa quasi nessuna di queste impostazioni", "The software renderer ignores most of these settings"), "", "", nullptr, nullptr, true});
        launcher_rows(r, launcher_pc::PAGINA_GRAFICA);
        if (restart_pending()) r.push_back({T("Riavvia ora per applicare", "Restart now to apply"), "", "", nullptr, restart_for_graphics});
        break;
    case SCREENS:
        launcher_rows(r, launcher_pc::PAGINA_SCHERMI);
        break;
    case CONTROLS:
        launcher_rows(r, launcher_pc::PAGINA_COMANDI);
        break;
    case MODS:
        launcher_rows(r, launcher_pc::PAGINA_MOD);
        if (restart_pending()) r.push_back({T("Riavvia ora per applicare", "Restart now to apply"), "", "", nullptr, restart_for_graphics});
        break;
#else
    case MODS: break;
    case SCREENS:
    case CONTROLS: break;  // (computers only: here the layouts are in GRAPHICS, and the controls on the screen)
    case GRAPHICS: {
        const int cur = frontend_current_scale();
        if (!cur) r.push_back({T("La grafica software non usa queste impostazioni", "The software renderer ignores these settings"), "", "", nullptr, nullptr, true});
        r.push_back({T("Risoluzione interna", "Internal resolution"), s.scale ? std::to_string(s.scale) + "×" : T("Automatica (", "Auto (") + std::to_string(cur) + "×)",
                     HOST_MOBILE ? T("Automatica: la stessa della finestra.", "Auto renders at the window's size.") : T("Automatica: il doppio della finestra, o meno se la scheda video non ce la fa.", "Auto renders at twice the window's size, or less when the graphics card can't keep up."), [&s](int d) {
                         std::vector<int> scales{0, 1, 2, 3, 4};
                         if (gpu::max_scale() >= 8) scales.insert(scales.end(), {5, 6, 8});
                         cycle(s.scale, scales, d);
                     }});
        r.push_back({T("Fotogrammi al secondo", "Frame rate"), s.fps > 60 ? "120 fps" : "60 fps",
                     s.fps > 60 ? frontend_fps_note().empty() ? T("Un'immagine intermedia tra quelle del gioco. La velocità del gioco non cambia.", "A picture is drawn in between the game's own ones. The game's speed stays the same.")
                                                              : frontend_fps_note()
                                : T("60 è il ritmo del gioco. 120 aggiunge un'immagine intermedia.", "As the game draws it. 120 draws a picture in between."),
                     [&s](int d) { cycle(s.fps, {60, 120}, d); }});
        r.push_back({T("Sincronia verticale", "Vertical sync"), onoff(s.vsync), T("Spenta: meno ritardo, ma l'immagine può spezzarsi.", "Off: less delay, but the picture may tear."), [&s](int) { s.vsync = !s.vsync; }});
        r.push_back({T("Ritardo minimo", "Lowest delay"), onoff(s.low_delay),
                     T("Comandi più pronti. Costa la sincronia verticale (l'immagine può spezzarsi) e i 120 fps.",
                       "Quicker controls. The price: no vertical sync (the picture may tear) and no 120 fps."),
                     [&s](int) { s.low_delay = !s.low_delay; }});
        r.push_back({T("Bordi levigati", "Anti-aliasing"), s.msaa > 1 ? std::to_string(s.msaa) + "× MSAA" : T("Spento", "Off"),
                     s.msaa != at_launch.msaa ? T("Vale dopo un riavvio.", "Applies after a restart.") : "", [&s](int d) { cycle(s.msaa, {1, 2, 4, 8}, d); }});
        r.push_back({T("Filtro delle texture", "Texture filtering"), s.aniso > 1 ? std::to_string(s.aniso) + T("× anisotropico", "× anisotropic") : T("Normale", "Standard"),
                     s.aniso != at_launch.aniso ? T("Vale dopo un riavvio.", "Applies after a restart.") : "",
                     [&s](int d) { cycle(s.aniso, {1, 2, 4, 8, 16}, d); }});
        if (gpu::texture_filter_count() > 1) {
            static const char *const names[4] = {"Original", "Full HD", "4K", "Pack"};
            const bool pack = gpu::texpack_count() > 0;
            const int c = shown_texture_choice(s, pack);
            r.push_back({T("Texture", "Textures"), c == 0 ? T("Originali", "Original") : c == 3 ? T("Pacchetto", "Pack") : names[c],
                         c == 3 ? T("Le immagini del tuo pacchetto; quelle che mancano sono ridisegnate in 4K.", "Your pack's pictures; what it lacks is redrawn in 4K.")
                         : pack ? T("Full HD e 4K ridisegnano le immagini del gioco mentre giochi. Serve una buona scheda video.", "Full HD and 4K redraw the game's pictures while you play. They need a good graphics card.")
                                : T("Full HD e 4K ridisegnano le immagini del gioco. Pacchetto è spento: nessun file PNG nella cartella textures.", "Full HD and 4K redraw the game's pictures. Pack is off: no PNG files in the textures folder."),
                         [&s, pack](int d) { turn_texture_choice(s, d, pack); }});
        }
#if !HOST_MOBILE
        r.push_back({T("Finestre separate", "Separate windows"), s.split ? T("Una per schermo", "One per screen") : T("Spento", "Off"),
                     T("Per mettere i due schermi su due monitor. F11 porta a schermo intero la finestra in uso.", "Put each screen on its own display; F11 makes the window you are in fullscreen."), [&s](int) {
                         s.split = !s.split;
                     }});
#endif
        r.push_back({T("Disposizione degli schermi", "Screen layout"), frontend_layout_name(s.layout),
                     s.split            ? T("Vale quando gli schermi stanno in una sola finestra.", "Used when the screens share one window.")
                     : touch::enabled() ? T("I comandi a schermo vanno nello spazio libero.", "Touch controls go in the room the screens leave.")
                                        : T("Mentre giochi si cambia con F2.", "F2 cycles the layouts while playing."),
                     [&s](int d) {
                         const int n = frontend_layout_count();
                         s.layout = (s.layout + d + n) % n;
                     }});
        {
            static const std::vector<std::string> pip_names = {T("Spento", "Off"), T("Quando cambia", "When it changes"), T("Sempre", "Always")},
                                                   corners = {T("In alto a destra", "Top right"), T("In alto a sinistra", "Top left"), T("In basso a destra", "Bottom right"), T("In basso a sinistra", "Bottom left")},
                                                   hud_names = {T("Spento", "Off"), T("Quando lo schermo inferiore è nascosto", "When the bottom screen is hidden"), T("Sempre", "Always")};
            r.push_back({T("Altro schermo in un angolo", "Other screen in a corner"), pip_names[s.pip],
                         touch::enabled() ? T("Con un solo schermo in vista. Il tasto di scambio li inverte; tocca l'angolo per usarlo.", "In the single-screen layouts. The swap button swaps the screens; tap the corner one to touch it.")
                                          : T("Con un solo schermo in vista. Tab li inverte; un clic sull'angolo lo tocca.", "In the single-screen layouts. Tab swaps the screens; click the corner to touch it."),
                         [&s](int d) { cycle(s.pip, {0, 1, 2}, d); }});
            if (s.pip) {
                r.push_back({T("Posizione", "Position"), s.pip_x >= 0 ? T("Dove l'hai trascinato", "Where you dragged it") : corners[s.pip_corner],
                             touch::enabled() ? T("Trascina la linguetta per spostarlo; trascina la maniglia o pizzica per ridimensionarlo.", "Drag the tab next to it to move it; drag its handle or pinch it to resize it.")
                                              : T("Trascina la linguetta per spostarlo; trascina la maniglia o usa la rotella per ridimensionarlo.", "Drag the tab next to it to move it; drag its handle or scroll over it to resize it."),
                             [&s](int d) {
                                 if (s.pip_x >= 0) s.pip_x = s.pip_y = -1;  // back to a corner
                                 else cycle(s.pip_corner, {0, 1, 2, 3}, d);
                             }});
                r.push_back({T("Grandezza", "Size"), std::to_string(s.pip_size) + "%", T("Rispetto all'altezza della finestra.", "Of the window's height."),
                             [&s](int d) { s.pip_size = std::clamp(s.pip_size + d * 5, 15, 80); }});
            }
            r.push_back({T("Schermo automatico", "Automatic screen"), profile::has_focus_rules() ? onoff(s.auto_focus) : T("Non per questo gioco", "Not for this game"),
                         profile::has_focus_rules() ? T("Con un solo schermo in vista, mostra quello che serve al gioco.", "In the single-screen layouts, shows the screen the game needs (such as the bottom one on menus that use it).")
                                                    : "",
                         profile::has_focus_rules() ? std::function<void(int)>([&s](int) { s.auto_focus = !s.auto_focus; })
                                                    : nullptr});
            if (profile::has_hud())
                r.push_back({T("Informazioni in più", "Extra HUD"), hud_names[s.hud],
                             T("Quello che lo schermo inferiore mostra in gioco, sopra a quello superiore. E, o la levetta sinistra premuta, usa l'oggetto di riserva.", "What the bottom screen shows during play, over the top screen. E (or a left stick click) uses the stored item."),
                             [&s](int d) { cycle(s.hud, {0, 1, 2}, d); }});
        }
#if !HOST_MOBILE
        r.push_back({T("Schermo intero", "Fullscreen"), onoff(s.fullscreen), "", [&s](int) {
                         s.fullscreen = !s.fullscreen;
                     }});
#endif
        if (restart_pending()) r.push_back({T("Riavvia ora per applicare", "Restart now to apply"), "", "", nullptr, restart_for_graphics});
        break;
    }
#endif
    case SPEED: {
        char f[32];
        snprintf(f, sizeof f, "%.0f fps", fps);
        r.push_back({T("Fotogrammi disegnati dal gioco", "Game frame rate"), f, T("I giochi per 3DS vanno quasi tutti a 30 o 60.", "As the game draws it: most 3DS games run at 30 or 60 fps."), nullptr, nullptr, true});
        r.push_back({T("Velocità del gioco", "Game speed"), std::to_string(s.speed) + "%",
                     s.speed == 100 ? T("Quella del 3DS.", "The 3DS's own pace (60 screen refreshes a second).")
                                    : T("Tutto va a questo ritmo, musica compresa.", "Everything runs at this pace, music included."),
                     [&s](int d) { cycle(s.speed, {50, 75, 100, 150, 200, 300}, d); }});
        r.push_back({T("Contatore dei fotogrammi", "Frame rate counter"), onoff(s.show_fps), "", [&s](int) { s.show_fps = !s.show_fps; }});
        r.push_back({T("Volume", "Volume"), s.volume ? std::to_string(s.volume) + "%" : T("Muto", "Muted"), "", [&s](int d) {
                         s.volume = std::clamp(s.volume + d * 10, 0, 100);
                     }});
        if (profile::aim().cond != -2)
            r.push_back({T("Velocità della mira", "Aim speed"), std::to_string(s.aim_speed) + "%",
                         T("Quanto in fretta la levetta destra e il mouse muovono mirino e telecamera.", "How fast the right stick and the mouse move the reticle and turn the camera."),
                         [&s](int d) { cycle(s.aim_speed, {25, 50, 75, 100, 125, 150, 200, 300, 400}, d); }});
        break;
    }
    case CONFIRM:
        r.push_back({confirm_text, "", "", nullptr, nullptr, true});
        r.push_back({T("Annulla", "Cancel"), "", "", nullptr, [] { pop(); }});
        r.push_back({T("Conferma", "Confirm"), "", "", nullptr, [] {
                         auto yes = confirm_yes;
                         stack.pop_back();
                         yes();
                     }});
        break;
    }
    return r;
}

const char *title(Page p) {
    switch (p) {
    case MAIN: return T("Pausa", "Paused");
    case GOALS: return T("Obiettivi", "Achievements");
    case SAVES: return T("Salvataggi", "Saves");
    case BACKUP: return T("Copia", "Backup");
    case CLOCK: return T("Orologio", "Clock");
    case GRAPHICS: return T("Grafica", "Graphics");
    case SCREENS: return T("Schermi", "Screens");
    case CONTROLS: return T("Comandi", "Controls");
    case MODS: return T("Mod", "Mods");
    case SPEED: return T("Velocità e audio", "Speed & audio");
    case COOP: return T("Gioca con un amico", "Play with a friend");
    case CONFIRM: return T("Confermi?", "Are you sure?");
    }
    return "";
}

// ---- layout, shared by draw() and hit-testing: the launcher's pages (planetport/launcher), 1280 x 720 units of k pixels
// centred in the window's height, over the paused game. A finger needs larger rows, and a narrow window (a phone held
// upright) has each value under its label; the left edge stays clear of a phone's camera cutout.
struct Layout {
    float k, x, w;               // the column of the rows
    float row_h, y, bottom;      // the rows go from y to bottom
    float title, tabs, note;     // the middle of the title's line and of the tabs', the top of the note
    float note_px;               // (units)
    bool narrow;
    float right() const { return x + w; }
    float value_mid() const { return narrow ? x + w / 2 : right() - 113 * k; }
    float value_room() const { return narrow ? w / k - 60 : 216; }  // (units, between the arrows)
};
// the small overlays' unit (frame rate, reminders, keyboard)
float overlay_k() {
    int ow = 0, oh = 0;
    SDL_GetCurrentRenderOutputSize(ren, &ow, &oh);
    return std::clamp(std::min(ow / 640.0f, oh / 560.0f), 0.5f, 4.0f);
}
bool has_tabs();
Layout layout() {
    int ow = 0, oh = 0;
    SDL_GetCurrentRenderOutputSize(ren, &ow, &oh);
    const float W = (float)ow, H = (float)oh, d = SDL_GetWindowPixelDensity(win);
    SDL_Rect sa;
    if (!touch::enabled() || !SDL_GetWindowSafeArea(win, &sa) || sa.w <= 0) sa = {0, 0, (int)(W / d), (int)(H / d)};
    const float left = sa.x * d, top = sa.y * d;
    Layout l;
    l.k = std::max(0.4f, std::min(W / (W > 1.2f * H ? 1280 : 760), H / 720));
    if (touch::enabled()) l.k = std::max(l.k, 0.85f * d);
    const float k = l.k, tall = H / k;
    l.x = left + (touch::enabled() ? 30 : 60) * k;
    l.w = std::min(630 * k, sa.w * d - (touch::enabled() ? 60 : 120) * k);
    l.narrow = l.w < 520 * k;
    l.row_h = (l.narrow ? 70 : touch::enabled() ? 52 : 42) * k;
    if (tall >= 719 && !touch::enabled()) {
        const float o = H / 4 - 180 * k;  // (a tall window has more rows)
        l.title = o + 49 * k, l.tabs = o + 92 * k, l.y = o + (has_tabs() ? 126 : 84) * k, l.note = H / 2 + 206 * k, l.bottom = l.note - 20 * k;
    } else {  // (a low window, or a phone: everything there is)
        l.title = top + 38 * k, l.tabs = top + 76 * k, l.y = top + (has_tabs() ? 104 : 72) * k;
        l.note = H - (54 + 74) * k, l.bottom = l.note - 6 * k;
    }
    l.note_px = 19;
    return l;
}

// how a row is laid out. Most are one line; a header has as many lines as it takes (the questions before something
// that cannot be undone), with its note under it. The note of the row that is chosen has a place of its own.
struct RowBox {
    std::vector<std::string> label, note;
    float h;
};
float header_px() { return stack.back().page == CONFIRM ? 22 : 18; }
RowBox measure(const Row &row, const Layout &l) {
    RowBox b;
    b.h = l.row_h;
    if (!row.header) return b;
    b.label = scritte::a_capo(row.label, header_px(), scritte::kRiga, row.value.empty() ? l.w : l.w * 0.52f);
    if (!row.note.empty()) b.note = scritte::a_capo(row.note, 15, scritte::kChiaro, l.w);
    b.h = std::max(l.row_h, (b.label.size() * header_px() * 1.36f + b.note.size() * 21 + 12) * l.k);
    return b;
}

// each row's place from the last draw (for the mouse and fingers): its top and height, and where its value is
struct RowHit {
    float y, h, vx0, vx1;
};
std::vector<RowHit> row_hits;
float max_scroll = 0;

bool selectable(const Row &r) { return !r.header && (r.change || r.activate); }

float gear, gear_to;  // the page's gear, in degrees: a notch for each choice
void move(int dir) {
    auto r = rows(stack.back().page);
    stack.back().follow = true;
    int &sel = stack.back().sel;
    for (int n = 0; n < (int)r.size(); n++) {
        sel = (sel + dir + (int)r.size()) % (int)r.size();
        if (selectable(r[sel])) return void(gear_to += dir * 4.5f);
    }
}
void fix_sel() {
    auto r = rows(stack.back().page);
    int &sel = stack.back().sel;
    sel = std::clamp(sel, 0, std::max(0, (int)r.size() - 1));
    if (!r.empty() && !selectable(r[sel])) move(1);
}
void act(int dir) {  // dir 0: activate, else change
    auto r = rows(stack.back().page);
    int sel = stack.back().sel;
    if (sel < 0 || sel >= (int)r.size()) return;
    const Settings before = g_settings;
    if (dir && r[sel].change) r[sel].change(dir);
    else if (!dir && r[sel].activate) r[sel].activate();
    else if (!dir && r[sel].change) r[sel].change(1);
    apply(before);
    if (!stack.empty()) fix_sel();
    settings_save();
}

// the settings are one row of pages, as in the launcher
const std::vector<Page> &tabs() {
#ifdef PLANETPORT_LAUNCHER
    static const std::vector<Page> t{GRAPHICS, SCREENS, SPEED, CONTROLS, MODS};
#else
    static const std::vector<Page> t{GRAPHICS, SPEED};
#endif
    return t;
}
bool has_tabs() { return !stack.empty() && std::count(tabs().begin(), tabs().end(), stack.back().page); }
void show_tab(Page p) {
    if (stack.back().page == p) return;
    stack.back() = {p, 0};
    fix_sel();
    gear_to += 9;
}
void next_tab(int dir) {
    if (!has_tabs()) return;
    const auto &t = tabs();
    const int n = (int)t.size(), i = (int)(std::find(t.begin(), t.end(), stack.back().page) - t.begin());
    show_tab(t[(i + dir + n) % n]);
}
SDL_FRect back_zone, yes_zone;  // the two tabs at the bottom corners, and the pages' names, from the last draw
std::vector<SDL_FRect> tab_zones;
bool inside(const SDL_FRect &r, float x, float y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
Uint64 opened_at;

void fill(float x, float y, float w, float h, SDL_Color c) {
    SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
    SDL_FRect rc{x, y, w, h};
    SDL_RenderFillRect(ren, &rc);
}
void put(const Text &t, float x, float y) {
    SDL_FRect d{std::round(x), std::round(y), (float)t.w, (float)t.h};
    SDL_RenderTexture(ren, t.tex, nullptr, &d);
}


// ---- software keyboard (swkbd.h): a text field over the game while it waits for typed text
swkbd::Request kb;
bool kb_open = false;
std::string kb_text, kb_edit;  // the text, and the input method's composition (not typed yet)
SDL_FRect kb_ok_rc, kb_cancel_rc;

std::vector<uint32_t> code_points(const std::string &s) {
    std::vector<uint32_t> o;
    for (size_t i = 0; i < s.size();) {
        const unsigned char b = s[i];
        const int n = b < 0x80 ? 0 : b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : b >= 0xC0 ? 1 : -1;
        if (n < 0 || i + n >= s.size() + (n ? 0 : 1)) {
            i++;
            continue;
        }
        uint32_t c = n ? b & (0x3F >> n) : b;
        for (int k = 1; k <= n; k++) c = c << 6 | (s[i + k] & 0x3F);
        o.push_back(c);
        i += n + 1;
    }
    return o;
}
size_t utf16_len(const std::string &s) {
    size_t n = 0;
    for (uint32_t c : code_points(s)) n += c >= 0x10000 ? 2 : 1;
    return n;
}

void kb_insert(const std::string &in) {
    for (uint32_t c : code_points(in)) {
        if (c == '\r') c = '\n';
        if (c == '\n' && !kb.multiline) c = ' ';
        if (c < 0x20 && c != '\n') continue;
        if (kb.numpad && (c < '0' || c > '9')) continue;
        if ((kb.no_at && c == '@') || (kb.no_percent && c == '%') || (kb.no_backslash && c == '\\')) continue;
        if (kb.digits_limited && c >= '0' && c <= '9') {
            int digits = 0;
            for (char d : kb_text) digits += d >= '0' && d <= '9';
            if (digits >= kb.max_digits) continue;
        }
        const size_t units = c >= 0x10000 ? 2 : 1;
        if (kb.max_len && utf16_len(kb_text) + units > (size_t)kb.max_len) break;
        char u[5] = {};
        if (c < 0x80) u[0] = (char)c;
        else if (c < 0x800) u[0] = (char)(0xC0 | c >> 6), u[1] = (char)(0x80 | (c & 0x3F));
        else if (c < 0x10000) u[0] = (char)(0xE0 | c >> 12), u[1] = (char)(0x80 | (c >> 6 & 0x3F)), u[2] = (char)(0x80 | (c & 0x3F));
        else u[0] = (char)(0xF0 | c >> 18), u[1] = (char)(0x80 | (c >> 12 & 0x3F)), u[2] = (char)(0x80 | (c >> 6 & 0x3F)), u[3] = (char)(0x80 | (c & 0x3F));
        kb_text += u;
    }
}
void kb_backspace() {
    while (!kb_text.empty() && (kb_text.back() & 0xC0) == 0x80) kb_text.pop_back();
    if (!kb_text.empty()) kb_text.pop_back();
}
bool kb_valid() {
    const bool blank = kb_text.find_first_not_of(" \n") == std::string::npos;
    switch (kb.valid) {
    case 1: return !kb_text.empty();
    case 2: return !blank;
    case 3: return kb_text.empty() || !blank;
    case 4: return !kb.max_len || utf16_len(kb_text) == (size_t)kb.max_len;
    default: return true;
    }
}
void kb_close(bool ok) {
    if (ok && !kb_valid()) return;
    if (!ok && !kb.can_cancel) return;
    swkbd::finish(kb_text, ok);
    kb_open = false;
    kb_edit.clear();
    SDL_StopTextInput(win);
}

bool kb_event(const SDL_Event &ev) {
    switch (ev.type) {
    case SDL_EVENT_TEXT_INPUT:
        kb_insert(ev.text.text);
        kb_edit.clear();
        return true;
    case SDL_EVENT_TEXT_EDITING:
        kb_edit = ev.edit.text ? ev.edit.text : "";
        return true;
    case SDL_EVENT_KEY_DOWN: {
        const SDL_Scancode k = ev.key.scancode;
        const bool cmd = ev.key.mod & SDL_KMOD_GUI;
        if (!kb_edit.empty()) return true;  // the input method has the keys
        if (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) {
            if (kb.multiline && (ev.key.mod & SDL_KMOD_SHIFT)) kb_insert("\n");
            else kb_close(true);
        } else if (k == SDL_SCANCODE_ESCAPE) {
            kb_close(false);
        } else if (k == SDL_SCANCODE_BACKSPACE) {
            if (cmd) kb_text.clear();
            else kb_backspace();
        } else if (cmd && k == SDL_SCANCODE_V) {
            if (char *c = SDL_GetClipboardText()) {
                kb_insert(c);
                SDL_free(c);
            }
        } else if (k >= SDL_SCANCODE_F1 && k <= SDL_SCANCODE_F12) {
            return false;  // diagnostics keep working
        }
        return true;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) kb_close(true);  // the 3DS's A position
        if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) kb_close(false);
        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const float d = SDL_GetWindowPixelDensity(win);
        const SDL_FPoint p{ev.button.x * d, ev.button.y * d};
        if (SDL_PointInRectFloat(&p, &kb_ok_rc)) kb_close(true);
        else if (kb.can_cancel && SDL_PointInRectFloat(&p, &kb_cancel_rc)) kb_close(false);
        return true;
    }
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_MOTION:
        return true;
    default:
        return false;
    }
}

void kb_draw() {
    int ow, oh;
    SDL_GetCurrentRenderOutputSize(ren, &ow, &oh);
    const float k = std::clamp(std::min(ow / 640.0f, oh / 560.0f), 0.5f, 4.0f);
    const SDL_Color white{255, 255, 255, 255}, grey{170, 174, 182, 255}, accent{255, 205, 64, 255};
    fill(0, 0, ow, oh, {0, 0, 0, 110});
    const float w = std::min(ow - 24 * k, 520 * k), x = (ow - w) / 2, pad = 18 * k;
    const float field_h = 44 * k, h = pad * 2 + 24 * k + field_h + 14 * k + 34 * k;
    const float y = std::max(8 * k, (oh - h) * 0.4f);
    fill(x, y, w, h, {22, 25, 34, 240});
    fill(x, y, w, 3 * k, accent);
    float cy = y + pad;
    const std::string hint = !kb.hint.empty() ? kb.hint : kb.numpad ? T("Scrivi un numero", "Enter a number") : T("Scrivi un testo", "Enter text");
    put(text(hint, 15 * k, grey), x + pad, cy);
    if (kb.max_len) {
        const Text &c = text(std::to_string(utf16_len(kb_text)) + " / " + std::to_string(kb.max_len), 13 * k, grey);
        put(c, x + w - pad - c.w, cy + 2 * k);
    }
    cy += 24 * k;
    // the field, scrolled to keep the end of the text (where the caret is) in view
    const SDL_FRect field{x + pad, cy, w - 2 * pad, field_h};
    fill(field.x, field.y, field.w, field.h, {255, 255, 255, 22});
    fill(field.x, field.y + field.h - 2 * k, field.w, 2 * k, accent);
    std::string shown;
    if (kb.password) {
        for (size_t i = 0, n = code_points(kb_text).size(); i < n; i++) shown += "\u2022";
    } else {
        for (char c : kb_text) shown += c == '\n' ? std::string(" \u21b5 ") : std::string(1, c);
    }
    const float tx0 = field.x + 10 * k, avail = field.w - 20 * k;
    const Text *t = shown.empty() ? nullptr : &text(shown, 22 * k, white);
    const Text *e = kb_edit.empty() ? nullptr : &text(kb_edit, 22 * k, accent);
    const float tw = (t ? t->w : 0) + (e ? e->w : 0);
    const float tx = tx0 - std::max(0.0f, tw + 4 * k - avail);
    const SDL_Rect clip{(int)field.x, (int)field.y, (int)field.w, (int)field.h};
    SDL_SetRenderClipRect(ren, &clip);
    const float th = 22 * k * 1.3f, ty = field.y + (field.h - th) / 2;
    if (t) put(*t, tx, ty);
    if (e) {
        put(*e, tx + (t ? t->w : 0), ty);
        fill(tx + (t ? t->w : 0), ty + e->h - 2 * k, e->w, 1 * k, accent);
    }
    if (SDL_GetTicks() / 530 % 2 == 0 || !kb_edit.empty()) fill(tx + tw + 1 * k, ty + 3 * k, 2 * k, th - 6 * k, white);
    SDL_SetRenderClipRect(ren, nullptr);
    // the input method's candidate window goes under the field (window coordinates)
    const float d = SDL_GetWindowPixelDensity(win);
    const SDL_Rect area{(int)(field.x / d), (int)(field.y / d), (int)(field.w / d), (int)(field.h / d)};
    SDL_SetTextInputArea(win, &area, (int)((std::min(tx + tw, field.x + field.w) - field.x) / d));
    cy += field_h + 14 * k;
    // buttons: cancel on the left, confirm on the right, as on the 3DS
    auto button = [&](const std::string &key, const std::string &label, float bx, bool right, bool enabled, SDL_FRect &rc) {
        const Text &kt = text(key, 13 * k, grey), &lt = text(label, 17 * k, enabled ? (right ? accent : white) : grey, right);
        const float bw = kt.w + lt.w + 30 * k, bh = 34 * k;
        rc = {right ? bx - bw : bx, cy, bw, bh};
        fill(rc.x, rc.y, rc.w, rc.h, {255, 255, 255, (Uint8)(enabled ? 26 : 10)});
        put(kt, rc.x + 10 * k, rc.y + (bh - kt.h) / 2);
        put(lt, rc.x + 20 * k + kt.w, rc.y + (bh - lt.h) / 2);
    };
    if (kb.can_cancel) button("Esc", kb.cancel.empty() ? T("Annulla", "Cancel") : kb.cancel, x + pad, false, true, kb_cancel_rc);
    else kb_cancel_rc = {};
    button(T("Invio", "Return"), kb.ok.empty() ? "OK" : kb.ok, x + w - pad, true, kb_valid(), kb_ok_rc);
}

}  // namespace

void init(SDL_Window *w, SDL_Renderer *r) {
    win = w;
    ren = r;
    at_launch = g_settings;
}

bool is_open() { return open_; }

namespace {

// the row at (x, y), window pixels (-1: none)
int row_at(float x, float y) {
    const Layout l = layout();
    if (y < l.y || y >= l.bottom || x < l.x - 24 * l.k || x >= l.right() + 40 * l.k) return -1;
    auto r = rows(stack.back().page);
    for (int i = 0; i < (int)row_hits.size() && i < (int)r.size(); i++)
        if (selectable(r[i]) && y >= row_hits[i].y && y < row_hits[i].y + row_hits[i].h) return i;
    return -1;
}

// a click or tap: the corner tabs go back and choose, a page's name shows it, a row is chosen or its value changed; the
// left half of a value steps it back, as the right mouse button does
void click(float x, float y, bool right_button) {
    if (inside(back_zone, x, y)) return pop();
    if (inside(yes_zone, x, y)) return act(0);
    for (size_t t = 0; t < tab_zones.size() && has_tabs(); t++)
        if (inside(tab_zones[t], x, y)) return show_tab(tabs()[t]);
    const int i = row_at(x, y);
    if (i < 0) return;
    stack.back().sel = i;
    stack.back().follow = false;
    auto r = rows(stack.back().page);
    if (i >= (int)row_hits.size()) return;
    const RowHit &h = row_hits[i];
    act(!r[i].change ? 0 : right_button || (x >= h.vx0 && x < (h.vx0 + h.vx1) / 2) ? -1 : 1);
}

// fingers on the menu: each one that moves a few points drags the page, and one that lifts without having moved
// taps where it went down, on the row it went down on. Every finger counts on its own, so a thumb resting on the
// screen while the phone is held blocks nothing.
struct MenuFinger {
    float x, y, last_y;
    int row;       // the row it went down on (-1: none)
    int sel_before;  // the selection before it lit that row (back when the finger turns out to drag)
    bool dragged = false;
};
std::map<SDL_FingerID, MenuFinger> fingers;

void finger_event(const SDL_Event &ev) {
    int ow = 0, oh = 0;
    SDL_GetCurrentRenderOutputSize(ren, &ow, &oh);
    const float x = ev.tfinger.x * ow, y = ev.tfinger.y * oh;
    const SDL_FingerID id = ev.tfinger.fingerID;
    if (ev.type == SDL_EVENT_FINGER_DOWN) {
        const int i = row_at(x, y);
        fingers[id] = {x, y, y, i, stack.back().sel};
        if (i >= 0) {  // (lit while the finger is on it)
            stack.back().sel = i;
            stack.back().follow = false;
        }
        return;
    }
    auto it = fingers.find(id);
    if (it == fingers.end()) return;
    MenuFinger &f = it->second;
    if (ev.type == SDL_EVENT_FINGER_MOTION) {
        if (!f.dragged && std::hypot(x - f.x, y - f.y) > 10 * layout().k) {
            f.dragged = true;
            if (f.row >= 0 && stack.back().sel == f.row) stack.back().sel = f.sel_before;
        }
        if (f.dragged) {
            stack.back().follow = false;
            stack.back().scroll = std::clamp(stack.back().scroll - (y - f.last_y), 0.0f, max_scroll);
        }
        f.last_y = y;
        return;
    }
    const MenuFinger up = f;
    fingers.erase(it);
    // (another finger may have scrolled the page meanwhile: a row that is no longer there is not tapped)
    if (ev.type == SDL_EVENT_FINGER_UP && !up.dragged && (up.row < 0 || row_at(up.x, up.y) == up.row))
        click(up.x, up.y, false);
}

}  // namespace

void toggle() {
    open_ = !open_;
    stack.clear();
    fingers.clear();
#ifdef PLANETPORT_LAUNCHER
    launcher_pc::annulla_assegna();
#endif
    if (!open_) {
        scena::carattere(false);  // (the rest of the program writes with the system's font)
        scritte::svuota_testi();
        scena::libera();
    }
    if (open_) {
        opened_at = SDL_GetTicks();
        gear = gear_to = 0;
        push(MAIN);
        fix_sel();
        cloud_flush();  // (a pause: the save uploaded now if it changed)
    }
    settings_save();
}

void set_fps(float f) { fps = f; }

bool keyboard_open() { return kb_open; }

// Yes and back on a gamepad: the buttons that play A and B in the game (the 3DS's places when those are elsewhere)
int pad_yes() { return g_settings.pad[BIND_A] >= 0 && g_settings.pad[BIND_A] <= SDL_GAMEPAD_BUTTON_NORTH ? g_settings.pad[BIND_A] : SDL_GAMEPAD_BUTTON_EAST; }
int pad_back() { return g_settings.pad[BIND_B] >= 0 && g_settings.pad[BIND_B] <= SDL_GAMEPAD_BUTTON_NORTH ? g_settings.pad[BIND_B] : SDL_GAMEPAD_BUTTON_SOUTH; }

// the left stick moves like the d-pad
static MenuStick stick;
static void stick_step(MenuStick::Way w) {
    if (!w) return;
    by_pad = true;
    if (w == MenuStick::UP || w == MenuStick::DOWN) move(w == MenuStick::DOWN ? 1 : -1);
    else act(w == MenuStick::RIGHT ? 1 : -1);
}

bool handle_event(const SDL_Event &ev) {
    if (kb_open) return kb_event(ev);
#ifdef PLANETPORT_LAUNCHER
    if (open_ && launcher_pc::assegna_in_corso() && launcher_pc::assegna_evento(ev)) return true;
#endif
    const bool key = ev.type == SDL_EVENT_KEY_DOWN, pad = ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    if ((key && ev.key.scancode == SDL_SCANCODE_ESCAPE) || (pad && ev.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE)) {
        if (open_) pop();
        else toggle();
        return true;
    }
    if (key && ev.key.scancode == SDL_SCANCODE_F1 && !ev.key.repeat) return toggle(), true;
    if (!open_) return false;
    stick_step(stick.event(ev, SDL_GetTicks()));
    if (key) {
        by_pad = false;
        switch (ev.key.scancode) {
        case SDL_SCANCODE_UP: move(-1); break;
        case SDL_SCANCODE_DOWN: move(1); break;
        case SDL_SCANCODE_LEFT: act(-1); break;
        case SDL_SCANCODE_RIGHT: act(1); break;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_SPACE:
        case SDL_SCANCODE_X: act(0); break;
        case SDL_SCANCODE_BACKSPACE:
        case SDL_SCANCODE_Z: pop(); break;
        case SDL_SCANCODE_TAB: next_tab(ev.key.mod & SDL_KMOD_SHIFT ? -1 : 1); break;
        default: return false;  // F-keys etc. keep working
        }
        return true;
    }
    if (pad) {
        by_pad = true;
        if (ev.gbutton.button == pad_yes()) act(0);
        else if (ev.gbutton.button == pad_back() || ev.gbutton.button == SDL_GAMEPAD_BUTTON_START) pop();
        else switch (ev.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: move(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: move(1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: act(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: act(1); break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: next_tab(-1); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: next_tab(1); break;
        default: break;
        }
        return true;
    }
    if (ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_FINGER_MOTION || ev.type == SDL_EVENT_FINGER_UP ||
        ev.type == SDL_EVENT_FINGER_CANCELED) {
        if (ev.tfinger.windowID == SDL_GetWindowID(win)) finger_event(ev);
        return true;
    }
    // the mouse events iOS makes from fingers are left out (the finger events above are used), and on a Mac
    // trying the touch controls, where the mouse makes the finger events, the mouse's own
    const bool mouse_finger = !HOST_MOBILE && touch::enabled();
    if ((ev.type == SDL_EVENT_MOUSE_MOTION && (ev.motion.which == SDL_TOUCH_MOUSEID || mouse_finger)) ||
        ((ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
         (ev.button.which == SDL_TOUCH_MOUSEID || mouse_finger)))
        return true;
    if ((ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.windowID != SDL_GetWindowID(win)) ||
        (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.windowID != SDL_GetWindowID(win)))
        return true;  // the bottom screen's window, when the screens have separate windows
    if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
        stack.back().follow = false;
        stack.back().scroll = std::clamp(stack.back().scroll - ev.wheel.y * layout().row_h, 0.0f, max_scroll);
        return true;
    }
    if (ev.type == SDL_EVENT_MOUSE_MOTION) {
        const float d = SDL_GetWindowPixelDensity(win);
        if (const int i = row_at(ev.motion.x * d, ev.motion.y * d); i >= 0 && i != stack.back().sel) {
            stack.back().sel = i;
            stack.back().follow = false;
        }
        return true;
    }
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        const float d = SDL_GetWindowPixelDensity(win);
        click(ev.button.x * d, ev.button.y * d, ev.button.button == SDL_BUTTON_RIGHT);
        return true;
    }
    return ev.type == SDL_EVENT_KEY_UP || ev.type == SDL_EVENT_GAMEPAD_BUTTON_UP || ev.type == SDL_EVENT_MOUSE_BUTTON_UP;
}

void update() {
    swkbd::Request r;
    if (swkbd::pending(&r) && (!kb_open || r.serial != kb.serial)) {
        kb = r;
        kb_open = true;
        kb_text.clear();
        kb_edit.clear();
        kb_insert(r.initial);
        if (open_) toggle();  // the menu would pause the game
        SDL_StartTextInput(win);
    }
    if (!open_) return;
    stick_step(stick.held(SDL_GetTicks()));
}

// a gamepad button's name, as printed on it
static std::string pad_name(int b) {
#ifdef PLANETPORT_LAUNCHER
    return launcher_pc::nome_del_bottone(b);
#else
    return b == pad_yes() ? "A" : b == pad_back() ? "B" : b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ? "L" : "R";
#endif
}

// the page, drawn as the launcher draws its own
static void draw_page() {
    using namespace scritte;
    int ow, oh;
    SDL_GetCurrentRenderOutputSize(ren, &ow, &oh);
    const Layout l = layout();
    if (scritte::ren != menu::ren || W != (float)ow || H != (float)oh || k != l.k) svuota_testi();
    scritte::ren = menu::ren, W = (float)ow, H = (float)oh, k = l.k;
    scena::carattere(true);
    static const bool still = getenv("RECOMP_DETERMINISTIC") || (getenv("PLANETPORT_PROVA_LAUNCHER") && !getenv("PLANETPORT_PROVA_ANIMAZIONI"));  // (tests: the same pictures)
    const bool moving = g_settings.launcher_motion && !still;
    static Uint64 last;
    const Uint64 now = SDL_GetTicks();
    const float step = std::min(0.05f, (now - last) / 1000.0f), t = moving ? std::min(1.0f, (now - opened_at) / 200.0f) : 1;
    last = now;
    gear = !moving || std::abs(gear_to - gear) <= 90 * step ? gear_to : gear + (gear_to > gear ? 90 : -90) * step;
    fill(0, 0, W, H, {8, 20, 48, (Uint8)(120 * t)});  // the game, further back
    const float turning = moving ? (float)std::fmod(SDL_GetTicksNS() / 1e9, 240.0) : 0;  // (240 s: one whole turn)
    scena::campo(menu::ren, {W, H, k, H / 2, turning}, gear, 1 - (1 - t) * (1 - t));
    if (t < 0.6f) return;

    const Page p = stack.back().page;
    auto r = rows(p);
    lettere(has_tabs() ? T("Impostazioni", "Settings") : title(p), l.x, l.title, 36, kTitolo, SX, l.w / k * 0.6f);
    tab_zones.clear();
    if (has_tabs()) {
        if (!touch::enabled())
            lettere(by_pad ? pad_name(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) + "  " + pad_name(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) + T(": cambia pagina", ": change page")
                           : std::string(T("Tab: cambia pagina", "Tab: next page")),
                    l.right(), l.title + 3 * k, 16, kChiaro, DX);
        float x = l.x;
        for (Page q : tabs()) {
            const float w = lettere(title(q), x, l.tabs, 18, q == p ? kRiga : kChiaro);
            tab_zones.push_back({x - 11 * k, l.tabs - 20 * k, w + 22 * k, 42 * k});
            if (q == p) riquadro({x, l.tabs + 12 * k, w, 4 * k}, 0, rgb(0xFF8A00));
            x += w + 22 * k;
        }
    } else {
        lettere(g_game.name, l.right(), l.title + 3 * k, 16, kChiaro, DX, l.w / k * 0.38f);
    }

    // the rows, scrolled when the page is longer than the room it has
    Level &lv = stack.back();
    std::vector<RowBox> boxes;
    std::vector<float> tops;
    float total = 0;
    for (const Row &row : r) {
        boxes.push_back(measure(row, l));
        tops.push_back(total);
        total += boxes.back().h;
    }
    const float view = l.bottom - l.y;
    max_scroll = std::max(0.0f, total - view);
    if (lv.follow && lv.sel < (int)r.size()) {  // the selection in view, with the headers over the first choice
        int above = lv.sel;
        while (above > 0 && !selectable(r[above - 1])) above--;
        if (tops[above] < lv.scroll) lv.scroll = tops[above];
        if (const float end = tops[lv.sel] + boxes[lv.sel].h; end > lv.scroll + view) lv.scroll = end - view;
    }
    lv.scroll = std::clamp(lv.scroll, 0.0f, max_scroll);
    row_hits.assign(r.size(), {});
    const SDL_Rect clip{0, (int)(l.y - 2 * k), ow, (int)(view + 4 * k)};
    SDL_SetRenderClipRect(menu::ren, &clip);
    for (int i = 0; i < (int)r.size(); i++) {
        const Row &row = r[i];
        const RowBox &b = boxes[i];
        const float y = l.y + tops[i] - lv.scroll, vx = l.value_mid(), arrow = (l.narrow ? l.value_room() / 2 + 14 : 135) * k;
        row_hits[i] = {y, b.h, vx - arrow - 16 * k, vx + arrow + 16 * k};
        if (y + b.h < l.y || y > l.bottom) continue;
        if (row.header) {
            const float line = header_px() * 1.36f * k;
            float cy = y + (b.h - b.label.size() * line - b.note.size() * 21 * k) / 2;
            if (!row.value.empty()) lettere(row.value, l.right(), cy + line / 2, header_px(), kChiaro, DX, l.w / k * 0.46f);
            for (const auto &q : b.label) lettere(q, l.x, cy + line / 2, header_px(), p == CONFIRM ? kRiga : kChiaro), cy += line;
            for (const auto &q : b.note) lettere(q, l.x, cy + 10.5f * k, 15, kChiaro), cy += 21 * k;
            continue;
        }
        const bool on = i == lv.sel && selectable(row);
        if (on) {
            const SDL_FRect bar{l.x - 24 * k, y + 1 * k, std::min(l.w + 56 * k, W - 8 * k - (l.x - 24 * k)), b.h - 2 * k};
            if (l.row_h == 42 * k && l.w == 630 * k) {
                scena::disegna(menu::ren, scena::BARRA, {W, H, k, H / 2, 0}, 36 * k, y - 2 * k);
            } else {
                riquadro(bar, 12 * k, rgb(0x08F0F0));
                riquadro({bar.x + 4 * k, bar.y + 4 * k, bar.w - 8 * k, bar.h - 8 * k}, 8 * k, rgb(0xFFB300));
            }
        }
        const Stile &ink = on ? kRigaScelta : kRiga;
        const float cy = y + b.h / 2, first = l.narrow && !row.value.empty() ? cy - 14 * k : cy, second = l.narrow ? cy + 16 * k : cy;
        const float star = row.star < 0 ? 0 : 40 * k;
        if (star) scena::disegna(menu::ren, row.star ? scena::STELLA : scena::STELLA_VUOTA, {W, H, k, H / 2, 0}, l.x + 16 * k, first, 0.4f, rgb(on ? 0xFFFFFF : row.star ? 0xFFD933 : 0x8FB4F5));
        lettere(row.label, l.x + star, first, 21, ink, SX, ((row.value.empty() || l.narrow ? l.w : l.w - 258 * k) - star) / k);
        if (row.change || !star) valore(row.value, vx, second, l.narrow ? 19 : 21, ink, on && row.change ? l.value_room() : l.value_room() + 40);
        else lettere(row.value, l.right(), second, 21, ink, DX, 200);
        if (row.change && (on || touch::enabled())) freccia(vx - arrow, second, -1), freccia(vx + arrow, second, 1);
    }
    SDL_SetRenderClipRect(menu::ren, nullptr);
    if (max_scroll > 0) {  // where the page is scrolled to
        const float bh = std::max(view * view / total, 24 * k), x = std::min(l.right() + 48 * k, W - 8 * k);
        riquadro({x, l.y, 6 * k, view}, 0, rgb(0x08275E));
        riquadro({x, l.y + (view - bh) * lv.scroll / max_scroll, 6 * k, bh}, 0, rgb(0x8FE9E0));
    }
    const Row *chosen = lv.sel < (int)r.size() && selectable(r[lv.sel]) ? &r[lv.sel] : nullptr;
    if (chosen && !chosen->note.empty()) {
        float px = l.note_px;
        auto lines = a_capo(chosen->note, px, kNota, std::min(650 * k, l.w + 20 * k));
        while ((int)lines.size() * px * 1.35f > 78 && px > 12) px -= 1, lines = a_capo(chosen->note, px, kNota, std::min(650 * k, l.w + 20 * k));
        float y = l.note;
        for (const auto &q : lines) lettere(q, l.x, y + px * 0.68f * k, px, kNota), y += px * 1.35f * k;
    }
    back_zone = linguetta(false, touch::enabled() ? "‹" : by_pad ? pad_name(pad_back()) : "Esc",
                          p == CONFIRM ? T("Annulla", "Cancel") : stack.size() > 1 ? T("Indietro", "Back") : T("Riprendi", "Resume"));
    yes_zone = {};
    if (chosen && !touch::enabled() && (chosen->change || p != GOALS))  // (an achievement has nothing to choose)
        yes_zone = linguetta(true, by_pad ? pad_name(pad_yes()) : T("Invio", "Enter"), chosen->change ? T("Cambia", "Change") : T("Scegli", "Choose"));
    if (now < toast_until) {
        const float w = larghezza(toast, 19, kRiga) + 48 * k, x = (W - w) / 2, y = H - 112 * k;
        riquadro({x - 3 * k, y - 3 * k, w + 6 * k, 48 * k}, 24 * k, rgb(0x8FE9E0));
        riquadro({x, y, w, 42 * k}, 21 * k, rgb(0x077480));
        lettere(toast, W / 2, y + 21 * k, 19, kRiga, CENTRO);
    }
}

void draw() {
    const Settings &s = g_settings;
    int lw, lh;
    SDL_RendererLogicalPresentation mode;
    SDL_GetRenderLogicalPresentation(ren, &lw, &lh, &mode);
    SDL_SetRenderLogicalPresentation(ren, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    struct { float k; } l{overlay_k()};
    const SDL_Color white{255, 255, 255, 255};

    if (s.show_fps) {
        char f[32];
        snprintf(f, sizeof f, "%.0f fps", fps);
        const Text &t = text(f, 13 * l.k, white, true);
        fill(8 * l.k, 8 * l.k, t.w + 12 * l.k, t.h + 6 * l.k, {0, 0, 0, 150});
        put(t, 14 * l.k, 11 * l.k);
    }
    if (kb_open) kb_draw();
    // a reminder when the game's own keyboard comes up (profile "keyboard"): the Mac's keyboard types into it
    static Uint64 typing_since;
    if (!frontend_typing()) typing_since = 0;
    else if (!typing_since) typing_since = SDL_GetTicks();
    if (typing_since && SDL_GetTicks() - typing_since < 5000 && !kb_open && !open_) {
        const Text &t = text(T("Scrivi con la tastiera   ·   Invio conferma", "Type with your keyboard   ·   Return confirms"), 14 * l.k, white, true);
        int ow, oh;
        SDL_GetCurrentRenderOutputSize(ren, &ow, &oh);
        fill((ow - t.w) / 2 - 14 * l.k, 12 * l.k, t.w + 28 * l.k, t.h + 12 * l.k, {20, 22, 30, 215});
        put(t, (ow - t.w) / 2, 18 * l.k);
    }
    if (open_) draw_page();
    SDL_SetRenderLogicalPresentation(ren, lw, lh, mode);
}

}  // namespace menu
