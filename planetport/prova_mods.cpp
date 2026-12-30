// Programma di prova di planetport/launcher/mods_*: lo compila e lo guida prova_mods.py.
#include <cstdio>
#include <string>

#include "mods.h"

namespace lang {
const char *T(const char *it, const char *) { return it; }
}  // namespace lang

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
    } else {
        return 2;
    }
    return 0;
}
