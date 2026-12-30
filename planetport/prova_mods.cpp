// Programma di prova di planetport/launcher/mods_*: lo compila e lo guida prova_mods.py.
#include <cstdio>
#include <string>

#include <chrono>
#include <thread>

#include "mods.h"
#include "mods_stato.h"

namespace lang {
const char *T(const char *it, const char *) { return it; }
}  // namespace lang

static mods::stato::Vista aspetta() {
    while (mods::stato::vista().lavora) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    return mods::stato::vista();
}

int main(int argc, char **argv) {
    const std::string c = argc > 1 ? argv[1] : "";
    if (c == "elenco" && argc > 2) {
        const mods::Elenco e = mods::elenco(argv[2]);
        std::printf("errore=%s copia=%d\n", e.errore.empty() ? "" : "si", e.dalla_copia);
        for (const mods::Voce &v : e.voci) {
            const bool foto = !mods::miniatura(v, argv[2]).empty();
            std::printf("%lld|%s|%s|%s|%d\n", v.id, v.nome.c_str(), v.autore.c_str(), v.categoria.c_str(), foto);
        }
    } else if (c == "scarica" && argc > 3) {  // scarica <mods> <copia>: ogni file della mod 1
        const mods::Scheda s = mods::scheda(1);
        std::printf("licenza=%s\n", s.licenza.c_str());
        for (const mods::File &f : s.file) {
            const mods::Risultato r = mods::scarica_e_installa({1, "Mod di prova"}, f, argv[2], argv[3]);
            std::printf("%s|%d|%s\n", f.nome.c_str(), (int)r.esito, r.motivo.c_str());
        }
    } else if (c == "installa" && argc > 4) {  // installa <archivio> <nome> <mods>
        const mods::Risultato r = mods::installa_archivio(argv[2], argv[3], argv[4]);
        std::printf("%d|%s|%s\n", (int)r.esito, r.cartella.c_str(), r.motivo.c_str());
    } else if (c == "stato" && argc > 2) {
        if (argc > 4) mods::attiva(argv[2], argv[3], std::string(argv[4]) == "1");
        for (const mods::Installata &i : mods::installate(argv[2])) std::printf("%s|%d\n", i.cartella.c_str(), i.attiva);
    } else if (c == "schermata" && argc > 4) {  // schermata <mods> <copia> <archivio da trascinare>
        namespace s = mods::stato;
        s::cartelle(argv[2], argv[3]);
        s::apri();
        const s::Vista e = aspetta();
        std::printf("trovate=%zu,%zu,%zu\n", s::cerca(e.elenco.voci, "").size(), s::cerca(e.elenco.voci, "PROVA qualc").size(),
                    s::cerca(e.elenco.voci, "niente").size());
        s::scegli(1);
        const s::Vista d = aspetta();
        std::printf("scheda=%zu\n", d.scheda.file.size());
        const bool partita = !d.scheda.file.empty() && s::installa(d.scheda.file[0].id);
        const s::Vista i = aspetta();
        std::printf("installa=%d,%d,%d\n", partita, (int)i.esito.esito, i.da_riavviare);
        s::trascina(argv[4]);
        const s::Vista t = aspetta();
        std::printf("trascina=%d,%s,%zu\n", (int)t.esito.esito, t.esito.cartella.c_str(), t.installate.size());
        const bool spenta = s::accendi(t.esito.cartella, false);
        for (const mods::Installata &m : s::vista().installate)
            if (m.cartella == t.esito.cartella) std::printf("spenta=%d,%d\n", spenta, m.attiva);
    } else {
        return 2;
    }
    return 0;
}
