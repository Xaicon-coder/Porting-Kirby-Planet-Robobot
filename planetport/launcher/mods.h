// Le mod di Kirby: Planet Robobot prese da GameBanana (gioco 6912), e quelle trascinate dal giocatore.
// Nessuna richiesta parte da sola: l'elenco si chiede quando il giocatore apre la schermata, un file si scarica solo
// su un suo clic. Le funzioni aspettano la risposta: vanno chiamate da un thread a parte.
// Dove si agganciano: docs/MOD.md.
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace mods {

struct Voce {
    long long id = 0;
    std::string nome, autore, categoria, pagina, miniatura;  // miniatura: l'indirizzo del .jpg largo 220
};
struct Elenco {
    std::vector<Voce> voci;
    std::string errore;       // perché la rete non ha risposto ("" se ha risposto)
    bool dalla_copia = false;  // le voci sono quelle salvate l'ultima volta
};
struct File {
    long long id = 0, byte = 0;
    std::string nome, md5, url;
    bool approvato = false;  // GameBanana: analisi "ok" e antivirus "clean"
};
struct Scheda {
    std::string licenza;  // testo semplice; "" se l'autore non ne dichiara una
    std::vector<File> file;
    std::string errore;
};
enum class Esito { Installata, NonCompatibile, Rifiutata };
struct Risultato {
    Esito esito = Esito::Rifiutata;
    std::string cartella, motivo;
};
struct Installata {
    std::string cartella;
    bool attiva = true;
};

// `copia`: dove tenere elenco e miniature
Elenco elenco(const std::filesystem::path &copia);
Scheda scheda(long long id);
// "" se la miniatura non c'è e non si può avere
std::filesystem::path miniatura(const Voce &v, const std::filesystem::path &copia);

// `mods`: la cartella che contiene <nome>/romfs/
Risultato scarica_e_installa(const Voce &v, const File &f, const std::filesystem::path &mods, const std::filesystem::path &copia);
Risultato installa_archivio(const std::filesystem::path &archivio, const std::string &nome, const std::filesystem::path &mods);
std::vector<Installata> installate(const std::filesystem::path &mods);
bool attiva(const std::filesystem::path &mods, const std::string &cartella, bool si);

std::string nome_cartella(const std::string &nome);  // il nome di una mod, ridotto a un nome di cartella sicuro

}  // namespace mods
