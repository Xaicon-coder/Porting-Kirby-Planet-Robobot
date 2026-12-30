// Dall'archivio di una mod a mods/<nome>/romfs/ (vedi mods.h).
//
// Gli archivi li apre il tar del sistema, quello di libarchive (Windows e Mac lo hanno; su Linux è `bsdtar`): nessuna
// libreria in più nel programma. Si elenca prima, si rifiuta tutto ciò che esce dalla cartella o è un collegamento,
// si estrae in una cartella d'appoggio e di lì si tengono solo i file sotto romfs.
#include <SDL3/SDL.h>

#include <algorithm>
#include <map>
#include <system_error>

#include "lang.h"
#include "mods.h"

namespace fs = std::filesystem;
using lang::T;

namespace mods {
namespace {

constexpr long long kMaxEstratto = 1024ll << 20;
constexpr size_t kMaxFile = 20000;
constexpr const char *kSpenta = "disattivata";

std::string tar() {
#ifdef _WIN32
    const char *radice = std::getenv("SystemRoot");
    return std::string(radice ? radice : "C:\\Windows") + "\\System32\\tar.exe";
#elif defined(__APPLE__)
    return "/usr/bin/tar";
#else
    return "bsdtar";
#endif
}

// esegue tar e ne raccoglie le righe; false se non parte o non va a buon fine
bool esegui(const std::vector<std::string> &argomenti, std::vector<std::string> *righe) {
    const std::string programma = tar();
    std::vector<const char *> a{programma.c_str()};
    for (const std::string &s : argomenti) a.push_back(s.c_str());
    a.push_back(nullptr);
    SDL_Process *p = SDL_CreateProcess(a.data(), true);
    if (!p) return false;
    size_t n = 0;
    int codice = -1;
    char *uscita = (char *)SDL_ReadProcess(p, &n, &codice);
    SDL_DestroyProcess(p);
    if (uscita && righe) {
        std::string riga;
        for (size_t i = 0; i < n; i++) {
            if (uscita[i] == '\n') righe->push_back(riga), riga.clear();
            else if (uscita[i] != '\r') riga += uscita[i];
        }
        if (!riga.empty()) righe->push_back(riga);
    }
    SDL_free(uscita);
    return uscita && codice == 0;
}

std::string minuscole(std::string s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

std::vector<std::string> pezzi(const std::string &percorso) {
    std::vector<std::string> v{""};
    for (char c : percorso)
        if (c == '/') v.emplace_back();
        else v.back() += c;
    if (v.back().empty()) v.pop_back();  // (una cartella: "a/b/")
    return v;
}

// un percorso che resta dentro la cartella in cui si estrae, su tutti i sistemi
bool sicuro(const std::string &percorso) {
    if (percorso.empty() || percorso[0] == '/' || percorso.find_first_of("\\:*?\"<>|") != std::string::npos) return false;
    for (const std::string &p : pezzi(percorso))
        if (p == ".." || (p != "." && !p.empty() && (p.back() == '.' || p.back() == ' '))) return false;
    return true;
}

// codice del gioco cambiato: il gioco qui è ricompilato, e non lo leggerebbe
bool codice(const std::string &nome) {
    const std::string n = minuscole(nome);
    return n == "code.ips" || n == "code.bps" || n == "code.bin";
}

}  // namespace

std::string nome_cartella(const std::string &nome) {
    // (solo ASCII: su Windows un nome di percorso scritto in UTF-8 arriverebbe sul disco guasto)
    std::string s;
    for (unsigned char c : nome) {
        if (c < 0x80 && (SDL_isalnum(c) || c == ' ' || c == '-' || c == '_' || c == '(' || c == ')')) s += (char)c;
        if (s.size() >= 60) break;
    }
    const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    s = a == std::string::npos ? "mod" : s.substr(a, b - a + 1);
    const std::string m = minuscole(s);
    if (m == "con" || m == "prn" || m == "aux" || m == "nul" || (m.size() == 4 && (m.rfind("com", 0) == 0 || m.rfind("lpt", 0) == 0)))
        s += " mod";  // (nomi che Windows non accetta)
    return s;
}

Risultato installa_archivio(const fs::path &archivio, const std::string &nome, const fs::path &cartella_mods) {
    Risultato r;
    const std::string a = archivio.string();
    std::vector<std::string> nomi, dettagli;
    if (!esegui({"-tf", a}, &nomi) || !esegui({"-tvf", a}, &dettagli) || nomi.empty() || nomi.size() != dettagli.size()) {
        r.motivo = T("archivio illeggibile", "the archive cannot be read");
        return r;
    }
    if (nomi.size() > kMaxFile) return r.motivo = T("troppi file", "too many files"), r;
    long long totale = 0;
    bool romfs = false;
    for (size_t i = 0; i < nomi.size(); i++) {
        if (!sicuro(nomi[i])) return r.motivo = T("l'archivio esce dalla sua cartella", "the archive reaches outside its folder"), r;
        const std::string &d = dettagli[i];
        if (d.empty() || (d[0] != '-' && d[0] != 'd') || d.find(" link to ") != std::string::npos)
            return r.motivo = T("l'archivio contiene un collegamento", "the archive contains a link"), r;
        // "-rw-rw-r--  0 0 0  123 Jan 01 12:00 nome": la misura è la quinta colonna
        std::string colonna;
        for (size_t k = 0, c = 0; k < d.size() && c < 5; k++) {
            if (d[k] != ' ') colonna += d[k];
            else if (!colonna.empty()) {
                if (++c < 5) colonna.clear();
            }
        }
        const long long misura = std::atoll(colonna.c_str());
        if (misura < 0 || (totale += misura) > kMaxEstratto) return r.motivo = T("troppo grande da estrarre", "too large to unpack"), r;
        const std::vector<std::string> p = pezzi(nomi[i]);
        if (d[0] == '-' && !p.empty()) {
            if (codice(p.back())) {
                r.esito = Esito::NonCompatibile;
                r.motivo = T("cambia il codice del gioco, che qui è ricompilato", "it changes the game's code, which is recompiled here");
                return r;
            }
            for (size_t k = 0; k + 1 < p.size(); k++) romfs |= minuscole(p[k]) == "romfs";
        }
    }
    if (!romfs) return r.motivo = T("non ha una cartella romfs", "it has no romfs folder"), r;

    std::error_code ec;
    r.cartella = nome_cartella(nome);
    const fs::path meta = cartella_mods / r.cartella, appoggio = cartella_mods / ".appoggio";
    fs::remove_all(appoggio, ec);
    fs::create_directories(appoggio / "tutto", ec);
    if (ec || !esegui({"-xf", a, "-C", (appoggio / "tutto").string()}, nullptr)) {
        fs::remove_all(appoggio, ec);
        return r.motivo = T("estrazione non riuscita", "unpacking failed"), r;
    }
    std::map<std::string, fs::path> file;  // destinazione (in minuscolo) -> file estratto
    std::vector<std::pair<fs::path, fs::path>> scelti;
    for (fs::recursive_directory_iterator it(appoggio / "tutto", ec), f; !ec && it != f && r.motivo.empty(); it.increment(ec)) {
        if (it->is_symlink(ec)) r.motivo = T("l'archivio contiene un collegamento", "the archive contains a link");
        if (!r.motivo.empty() || !it->is_regular_file(ec)) continue;
        fs::path dentro;
        bool preso = false;
        for (const fs::path &p : it->path().lexically_relative(appoggio / "tutto")) {
            if (preso) dentro /= p;
            else preso = minuscole(p.string()) == "romfs";
        }
        if (dentro.empty()) continue;
        if (!file.emplace(minuscole(dentro.generic_string()), it->path()).second)
            r.motivo = T("contiene più versioni degli stessi file: scegline una a mano", "it holds several versions of the same files: pick one by hand");
        scelti.emplace_back(it->path(), dentro);
    }
    if (r.motivo.empty() && (ec || scelti.empty())) r.motivo = T("estrazione non riuscita", "unpacking failed");
    for (const auto &[da, dentro] : scelti) {
        if (!r.motivo.empty()) break;
        const fs::path dove = appoggio / "pronta" / "romfs" / dentro;
        fs::create_directories(dove.parent_path(), ec);
        fs::rename(da, dove, ec);
        if (ec) r.motivo = ec.message();
    }
    if (r.motivo.empty()) {
        // (la versione di prima si toglie solo quando quella nuova è pronta)
        const bool spenta = fs::exists(meta / kSpenta, ec);
        fs::remove_all(meta, ec);
        fs::rename(appoggio / "pronta", meta, ec);
        if (ec) r.motivo = ec.message();
        else {
            r.esito = Esito::Installata;
            if (spenta) attiva(cartella_mods, r.cartella, false);
        }
    }
    fs::remove_all(appoggio, ec);
    return r;
}

std::vector<Installata> installate(const fs::path &cartella_mods) {
    std::vector<Installata> v;
    std::error_code ec;
    for (fs::directory_iterator it(cartella_mods, ec), f; !ec && it != f; it.increment(ec))
        if (fs::is_directory(it->path() / "romfs", ec) && it->path().filename().string()[0] != '.')
            v.push_back({it->path().filename().string(), !fs::exists(it->path() / kSpenta, ec)});
    std::sort(v.begin(), v.end(), [](const Installata &a, const Installata &b) { return a.cartella < b.cartella; });
    return v;
}

bool attiva(const fs::path &cartella_mods, const std::string &cartella, bool si) {
    std::error_code ec;
    const fs::path segno = cartella_mods / cartella / kSpenta;
    if (si) return fs::remove(segno, ec), !ec;
    SDL_IOStream *f = SDL_IOFromFile(segno.string().c_str(), "w");
    return f && SDL_CloseIO(f);
}

}  // namespace mods
