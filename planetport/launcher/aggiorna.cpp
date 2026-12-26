// Aggiornamenti dalle release di GitHub (vedi aggiorna.h).
#include "aggiorna.h"

#include <cstdio>
#include <mutex>

#ifndef PLANETPORT_VERSION
#define PLANETPORT_VERSION "0.0.0"
#endif

namespace aggiorna {

const char *versione_attuale() { return PLANETPORT_VERSION; }

bool piu_recente(const std::string &a, const std::string &b) {
    unsigned va[3] = {}, vb[3] = {};
    std::sscanf(a.c_str(), "%u.%u.%u", &va[0], &va[1], &va[2]);
    std::sscanf(b.c_str(), "%u.%u.%u", &vb[0], &vb[1], &vb[2]);
    for (int i = 0; i < 3; i++)
        if (va[i] != vb[i]) return va[i] > vb[i];
    return false;
}

}  // namespace aggiorna

#ifdef __APPLE__

namespace aggiorna {
bool disponibile() { return false; }
bool installabile() { return false; }
void avvia(bool) {}
Vista vista() { return {}; }
void pulisci() {}
int da_riga_di_comando(bool) { return 1; }
}  // namespace aggiorna

#else

#include <SDL3/SDL.h>
#include <curl/curl.h>
#include <openssl/evp.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <system_error>
#include <thread>
#include <vector>

#include "lang.h"
#include "platform.h"

namespace fs = std::filesystem;
using lang::T;

namespace aggiorna {
namespace {

constexpr const char *kReleases = "https://api.github.com/repos/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases?per_page=30";
constexpr const char *kTag = "pc-v";
#ifdef _WIN32
constexpr const char *kPacchetto = "PlanetPort-windows-x64.tar.gz";
#else
constexpr const char *kPacchetto = "PlanetPort-linux-x64.tar.gz";
#endif
constexpr const char *kSegno = "planetport-pacchetto.txt";
constexpr const char *kNuovi = "aggiornamento", *kVecchi = "aggiornamento-precedente";
constexpr size_t kMaxElenco = 8u << 20;
constexpr curl_off_t kMaxPacchetto = 1024ll << 20;

std::mutex m;
Vista stato;
bool in_corso = false;

void segna(const std::function<void(Vista &)> &f) {
    std::lock_guard<std::mutex> lk(m);
    f(stato);
}

// ---- JSON, quanto basta per l'elenco delle release
struct Json {
    enum { Nullo, Vero, Falso, Numero, Testo, Lista, Oggetto } tipo = Nullo;
    std::string testo;  // anche il numero, com'è scritto
    std::vector<Json> lista;
    std::map<std::string, Json> campi;
    const Json &operator[](const char *k) const {
        static const Json niente;
        auto it = campi.find(k);
        return it == campi.end() ? niente : it->second;
    }
};
struct Lettore {
    const char *p, *fine;
    int livello = 0;
    bool ok = true;
    void spazi() {
        while (p < fine && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
    }
    bool prendi(char c) {
        spazi();
        if (p >= fine || *p != c) return false;
        p++;
        return true;
    }
    std::string stringa() {
        std::string s;
        if (!prendi('"')) return ok = false, s;
        while (p < fine && *p != '"') {
            if (*p != '\\') {
                s += *p++;
                continue;
            }
            if (++p >= fine) break;
            const char c = *p++;
            if (c == 'u') {  // (le emoji delle note non servono qui: un punto interrogativo)
                p = fine - p < 4 ? fine : p + 4;
                s += '?';
            } else {
                s += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' || c == 'f' ? ' ' : c;
            }
        }
        if (p < fine) p++;
        else ok = false;
        return s;
    }
    Json valore() {
        Json j;
        spazi();
        if (p >= fine || livello > 32) return ok = false, j;
        livello++;
        if (*p == '{') {
            p++;
            j.tipo = Json::Oggetto;
            if (!prendi('}')) {
                do {
                    const std::string k = stringa();
                    if (!prendi(':')) ok = false;
                    if (ok) j.campi[k] = valore();
                } while (ok && prendi(','));
                if (ok && !prendi('}')) ok = false;
            }
        } else if (*p == '[') {
            p++;
            j.tipo = Json::Lista;
            if (!prendi(']')) {
                do j.lista.push_back(valore());
                while (ok && prendi(','));
                if (ok && !prendi(']')) ok = false;
            }
        } else if (*p == '"') {
            j.tipo = Json::Testo;
            j.testo = stringa();
        } else {
            while (p < fine && !strchr(",]} \n\r\t", *p)) j.testo += *p++;
            j.tipo = j.testo == "true" ? Json::Vero : j.testo == "false" ? Json::Falso : j.testo == "null" ? Json::Nullo : Json::Numero;
            if (j.testo.empty()) ok = false;
        }
        livello--;
        return j;
    }
};

// ---- rete
// PLANETPORT_PROVA_AGGIORNA=http://127.0.0.1:<porta>/... : l'elenco da un server di prova su questo computer
std::string elenco_url() {
    const char *e = getenv("PLANETPORT_PROVA_AGGIORNA");
    return e && !strncmp(e, "http://127.0.0.1:", 17) ? e : kReleases;
}
bool in_prova() { return elenco_url() != kReleases; }

struct Scarico {
    std::string *testo = nullptr;
    std::ofstream *file = nullptr;
    EVP_MD_CTX *impronta = nullptr;
};
size_t ricevi(char *d, size_t a, size_t b, void *u) {
    Scarico &s = *(Scarico *)u;
    const size_t n = a * b;
    if (s.testo) {
        if (s.testo->size() + n > kMaxElenco) return 0;
        s.testo->append(d, n);
        return n;
    }
    if (EVP_DigestUpdate(s.impronta, d, n) != 1) return 0;
    s.file->write(d, (std::streamsize)n);
    return *s.file ? n : 0;
}
int progresso(void *, curl_off_t totale, curl_off_t fatto, curl_off_t, curl_off_t) {
    if (totale > 0) segna([&](Vista &v) { if (v.fase == Fase::Scarico) v.avanzamento = (float)fatto / (float)totale; });
    return fatto > kMaxPacchetto;
}
// "" se è andata, altrimenti il motivo
std::string prendi_da_rete(const std::string &url, Scarico &s) {
    static std::once_flag una;
    std::call_once(una, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    std::unique_ptr<CURL, void (*)(CURL *)> c(curl_easy_init(), curl_easy_cleanup);
    if (!c) return "libcurl";
    const char *protocolli = in_prova() ? "http" : "https";
    curl_easy_setopt(c.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(c.get(), CURLOPT_PROTOCOLS_STR, protocolli);
    curl_easy_setopt(c.get(), CURLOPT_REDIR_PROTOCOLS_STR, protocolli);
    if (in_prova()) curl_easy_setopt(c.get(), CURLOPT_NOPROXY, "*");
    curl_easy_setopt(c.get(), CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c.get(), CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c.get(), CURLOPT_USERAGENT, "PlanetPort/" PLANETPORT_VERSION);
    curl_easy_setopt(c.get(), CURLOPT_WRITEFUNCTION, ricevi);
    curl_easy_setopt(c.get(), CURLOPT_WRITEDATA, &s);
    curl_easy_setopt(c.get(), CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c.get(), CURLOPT_XFERINFOFUNCTION, progresso);
    curl_easy_setopt(c.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c.get(), CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c.get(), CURLOPT_LOW_SPEED_LIMIT, 100L);
    curl_easy_setopt(c.get(), CURLOPT_LOW_SPEED_TIME, 30L);
#ifdef _WIN32
    curl_easy_setopt(c.get(), CURLOPT_SSL_OPTIONS, (long)CURLSSLOPT_NATIVE_CA);  // (i certificati di Windows)
#endif
    if (const CURLcode r = curl_easy_perform(c.get()); r != CURLE_OK) return curl_easy_strerror(r);
    long codice = 0;
    curl_easy_getinfo(c.get(), CURLINFO_RESPONSE_CODE, &codice);
    if (codice == 403 || codice == 429) return T("GitHub: troppe richieste, riprova tra un'ora", "GitHub: too many requests, try again in an hour");
    if (codice != 200) return "HTTP " + std::to_string(codice);
    return "";
}

// ---- installazione
fs::path cartella() {
    const std::string e = platform::exe_path();
    return e.empty() ? fs::path() : fs::path(e).parent_path();
}

struct Trovata {
    std::string versione, pagina, url, sha256;
};

// la versione pubblicata più recente di quella in uso ("" se non c'è); errore: perché non si sa
Trovata cerca(std::string &errore) {
    Trovata t;
    std::string testo;
    Scarico s;
    s.testo = &testo;
    if (errore = prendi_da_rete(elenco_url(), s); !errore.empty()) return t;
    Lettore l{testo.data(), testo.data() + testo.size()};
    const Json elenco = l.valore();
    if (!l.ok || elenco.tipo != Json::Lista) {
        errore = T("risposta di GitHub non valida", "GitHub's answer is not valid");
        return t;
    }
    for (const Json &r : elenco.lista) {
        const std::string tag = r["tag_name"].testo;
        if (r["draft"].tipo != Json::Falso || r["prerelease"].tipo != Json::Falso || tag.rfind(kTag, 0) != 0) continue;
        const std::string v = tag.substr(strlen(kTag));
        if (v.empty() || v.find_first_not_of("0123456789.") != std::string::npos) continue;
        if (!piu_recente(v, t.versione.empty() ? versione_attuale() : t.versione)) continue;
        for (const Json &f : r["assets"].lista) {
            if (f["name"].testo != kPacchetto) continue;
            const std::string d = f["digest"].testo;
            t = {v, r["html_url"].testo, f["browser_download_url"].testo, d.rfind("sha256:", 0) == 0 ? d.substr(7) : ""};
        }
    }
    return t;
}

bool estrai(const fs::path &archivio, const fs::path &dove) {
#ifdef _WIN32
    const char *radice = getenv("SystemRoot");
    const std::string tar = std::string(radice ? radice : "C:\\Windows") + "\\System32\\tar.exe";
#else
    const std::string tar = "tar";
#endif
    const std::string a = archivio.string(), d = dove.string();
    const char *argomenti[] = {tar.c_str(), "-xzf", a.c_str(), "-C", d.c_str(), nullptr};
    SDL_Process *p = SDL_CreateProcess(argomenti, false);
    if (!p) return false;
    int codice = -1;
    const bool ok = SDL_WaitProcess(p, true, &codice) && codice == 0;
    SDL_DestroyProcess(p);
    return ok;
}

// i dati del giocatore: un pacchetto che li contiene non è nostro
bool del_giocatore(const fs::path &relativo) {
    const std::string s = relativo.generic_string();
    return s.rfind("resources/game", 0) == 0 || s.rfind("save", 0) == 0;
}

// Mette i file di `nuovi` al posto di quelli in `qui`; i vecchi vanno in `vecchi` (un programma aperto si può
// spostare, non sovrascrivere). Se qualcosa non riesce, tutto torna com'era.
std::string sostituisci(const fs::path &nuovi, const fs::path &qui, const fs::path &vecchi) {
    std::error_code ec;
    std::vector<fs::path> file;
    for (fs::recursive_directory_iterator it(nuovi, ec), f; !ec && it != f; it.increment(ec)) {
        if (it->is_symlink(ec)) return T("il pacchetto contiene un collegamento", "the package contains a link");
        if (!it->is_regular_file(ec)) continue;
        file.push_back(it->path().lexically_relative(nuovi));
        if (del_giocatore(file.back())) return T("il pacchetto contiene dati di gioco", "the package contains game data");
    }
    if (ec || file.empty()) return T("pacchetto illeggibile", "the package cannot be read");
    const std::string programma = fs::path(platform::exe_path()).filename().string();
    if (!fs::exists(nuovi / programma, ec) || !fs::exists(nuovi / kSegno, ec)) return T("pacchetto incompleto", "the package is incomplete");
    fs::remove_all(vecchi, ec);
    std::vector<fs::path> messi, spostati;
    std::string errore;
    for (const fs::path &f : file) {
        fs::create_directories((qui / f).parent_path(), ec);
        if (fs::exists(qui / f, ec)) {
            fs::create_directories((vecchi / f).parent_path(), ec);
            fs::rename(qui / f, vecchi / f, ec);
            if (ec) {
                errore = f.string() + ": " + ec.message();
                break;
            }
            spostati.push_back(f);
        }
        fs::rename(nuovi / f, qui / f, ec);
        if (ec) {
            errore = f.string() + ": " + ec.message();
            break;
        }
        messi.push_back(f);
    }
    if (errore.empty()) return "";
    for (const fs::path &f : messi) fs::remove(qui / f, ec);
    for (const fs::path &f : spostati) fs::rename(vecchi / f, qui / f, ec);
    return errore;
}

std::string installa(const Trovata &t) {
    if (t.sha256.size() != 64) return T("il pacchetto non ha l'impronta SHA-256", "the package has no SHA-256 checksum");
    const fs::path qui = cartella(), nuovi = qui / kNuovi;
    std::error_code ec;
    fs::remove_all(nuovi, ec);
    fs::create_directories(nuovi / "file", ec);
    if (ec) return std::string(T("non posso scrivere in ", "cannot write in ")) + qui.string();
    const fs::path archivio = nuovi / "pacchetto.tar.gz";
    std::unique_ptr<EVP_MD_CTX, void (*)(EVP_MD_CTX *)> md(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!md || EVP_DigestInit_ex(md.get(), EVP_sha256(), nullptr) != 1) return "SHA-256";
    {
        std::ofstream f(archivio, std::ios::binary);
        Scarico s;
        s.file = &f;
        s.impronta = md.get();
        if (const std::string e = prendi_da_rete(t.url, s); !e.empty()) return e;
        f.close();
        if (!f) return T("disco pieno o non scrivibile", "the disk is full or cannot be written");
    }
    unsigned char h[EVP_MAX_MD_SIZE];
    unsigned n = 0;
    if (EVP_DigestFinal_ex(md.get(), h, &n) != 1) return "SHA-256";
    std::string esa;
    for (unsigned i = 0; i < n; i++) {
        char b[3];
        snprintf(b, sizeof b, "%02x", h[i]);
        esa += b;
    }
    if (esa != t.sha256) return T("il file scaricato non corrisponde a quello pubblicato", "the downloaded file is not the published one");
    if (!estrai(archivio, nuovi / "file")) return T("pacchetto illeggibile", "the package cannot be read");
    // (il pacchetto ha una sola cartella, PlanetPort/)
    const std::string e = sostituisci(nuovi / "file" / "PlanetPort", qui, qui / kVecchi);
    fs::remove_all(nuovi, ec);
    return e;
}

void lavora(bool installa_anche) {
    std::string errore;
    const Trovata t = cerca(errore);
    if (!errore.empty()) return segna([&](Vista &v) { v.fase = Fase::Errore, v.errore = errore; });
    if (t.versione.empty()) return segna([](Vista &v) { v.fase = Fase::Aggiornato; });
    segna([&](Vista &v) {
        v.versione = t.versione, v.pagina = t.pagina, v.avanzamento = 0;
        v.fase = installa_anche && installabile() ? Fase::Scarico : Fase::Disponibile;
    });
    if (!installa_anche || !installabile()) return;
    errore = installa(t);
    segna([&](Vista &v) { v.fase = errore.empty() ? Fase::Installato : Fase::Errore, v.errore = errore; });
}

}  // namespace

// (avviato da Recomp Launcher, che aggiorna lui i programmi e lo chiede: niente ricerca né installazione)
bool disponibile() {
    const char *r = getenv("RECOMPLAUNCHER");
    return !r || !*r || !strcmp(r, "0");
}

bool installabile() {
    std::error_code ec;
    const fs::path q = cartella();
    return !q.empty() && fs::exists(q / kSegno, ec);
}

void avvia(bool installa_anche) {
    if (!disponibile()) return;
    {
        std::lock_guard<std::mutex> lk(m);
        if (in_corso || stato.fase == Fase::Installato) return;
        in_corso = true;
        stato = Vista{};
        stato.fase = Fase::Cerco;
    }
    std::thread([installa_anche] {
        lavora(installa_anche);
        std::lock_guard<std::mutex> lk(m);
        in_corso = false;
    }).detach();
}

Vista vista() {
    std::lock_guard<std::mutex> lk(m);
    return stato;
}

void pulisci() {
    if (!installabile()) return;
    std::error_code ec;
    fs::remove_all(cartella() / kVecchi, ec);
    fs::remove_all(cartella() / kNuovi, ec);
}

int da_riga_di_comando(bool installa_anche) {
    if (!disponibile()) return puts(T("Lo aggiorna Recomp Launcher", "Updated by Recomp Launcher")), 1;
    lavora(installa_anche);
    const Vista v = vista();
    switch (v.fase) {
    case Fase::Aggiornato: printf(T("PlanetPort %s: nessuna versione più recente\n", "PlanetPort %s: no newer version\n"), versione_attuale()); return 0;
    case Fase::Disponibile: printf(T("PlanetPort %s: c'è la %s (%s)\n", "PlanetPort %s: version %s is out (%s)\n"), versione_attuale(), v.versione.c_str(), v.pagina.c_str()); return 0;
    case Fase::Installato: printf(T("PlanetPort aggiornato alla %s\n", "PlanetPort updated to %s\n"), v.versione.c_str()); return 0;
    default: printf(T("Aggiornamento non riuscito: %s\n", "Update failed: %s\n"), v.errore.c_str()); return 1;
    }
}

}  // namespace aggiorna

#endif
