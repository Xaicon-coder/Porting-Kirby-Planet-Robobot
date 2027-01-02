// Lo stato delle schermate delle mod (vedi mods_stato.h).
#include "mods_stato.h"

#include <functional>
#include <mutex>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace gbmods::stato {
namespace {

std::mutex m;
Vista v;
fs::path cartella_mods, cartella_copia;

std::string minuscole(std::string s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

// (chi chiama tiene `m`) `lavoro` gira senza il lucchetto, e torna che cosa scrivere nella vista
bool parti(std::function<std::function<void(Vista &)>()> lavoro) {
    if (v.lavora) return false;
    v.lavora = true;
    std::thread([lavoro = std::move(lavoro)] {
        const std::function<void(Vista &)> scrivi = lavoro();
        std::lock_guard<std::mutex> lk(m);
        scrivi(v);
        v.lavora = false;
    }).detach();
    return true;
}

bool installa_con(std::function<Risultato()> come) {
    v.fatto = false;
    return parti([come = std::move(come)] {
        Risultato r = come();
        return [r = std::move(r)](Vista &x) {
            x.esito = r, x.fatto = true;
            x.da_riavviare |= r.esito == Esito::Installata;
        };
    });
}

}  // namespace

void cartelle(const fs::path &mods, const fs::path &copia) {
    std::lock_guard<std::mutex> lk(m);
    cartella_mods = mods, cartella_copia = copia;
}

Vista vista() {
    std::lock_guard<std::mutex> lk(m);
    return v;
}

bool apri() {
    std::lock_guard<std::mutex> lk(m);
    return parti([copia = cartella_copia] {
        Elenco e = elenco(copia);
        return [e = std::move(e)](Vista &x) { x.elenco = e; };
    });
}

bool scegli(long long id) {
    std::lock_guard<std::mutex> lk(m);
    if (v.lavora) return false;
    v.scelta = id, v.scheda = {}, v.fatto = false;
    return parti([id] {
        Scheda s = scheda(id);
        return [s = std::move(s)](Vista &x) { x.scheda = s; };
    });
}

bool installa(long long file) {
    std::lock_guard<std::mutex> lk(m);
    if (v.lavora) return false;
    for (const Voce &voce : v.elenco.voci)
        for (const File &f : v.scheda.file)
            if (voce.id == v.scelta && f.id == file)
                return installa_con([voce, f, dove = cartella_mods, copia = cartella_copia] {
                    return scarica_e_installa(voce, f, dove, copia);
                });
    return false;
}

static std::string nome_utf8(const fs::path &p) {
    const std::u8string s = p.u8string();
    return {s.begin(), s.end()};
}

bool trascina(const fs::path &archivio) {
    std::lock_guard<std::mutex> lk(m);
    if (v.lavora) return false;
    return installa_con([archivio, dove = cartella_mods] {
        return installa_archivio(archivio, nome_utf8(archivio.stem()), dove);
    });
}

std::vector<Voce> cerca(const std::vector<Voce> &voci, const std::string &testo) {
    std::vector<Voce> trovate;
    for (const Voce &voce : voci) {
        const std::string dove = minuscole(voce.nome + " " + voce.autore + " " + voce.categoria);
        std::istringstream parole(minuscole(testo));
        std::string p;
        bool tutte = true;
        while (parole >> p) tutte &= dove.find(p) != std::string::npos;
        if (tutte) trovate.push_back(voce);
    }
    return trovate;
}

}  // namespace gbmods::stato
