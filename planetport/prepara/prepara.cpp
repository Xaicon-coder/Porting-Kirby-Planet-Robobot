// La preparazione guidata (prepara.h).
#include "prepara.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include "../launcher/launcher_pc.h"
#include "platform.h"
#ifdef PLANETPORT_SENZA_GIOCO
#include "gioco.h"
#endif

namespace fs = std::filesystem;

namespace preparazione {
namespace {

using launcher_pc::T;

struct Lavoro {
    std::string dump, cartella, nuova, mancanti, riga, ultima, codice, dettagli;
    SDL_Process *figlio = nullptr;
    std::ofstream registro;
    double byte_attesi = 0;
    bool attesa = false;    // sta preparando un altro programma
    bool riuscito = false;  // l'ha detto il processo: l'esito, per quelli senza finestra, SDL lo dà sempre come 0
    Vista vista;
} g;

fs::path strumenti() { return fs::path(platform::exe_path()).parent_path() / "preparazione"; }

std::string leggi_riga(const fs::path &p) {
    std::ifstream f(p);
    std::string s;
    std::getline(f, s);
    while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
    return s;
}

// Un file tenuto per tutta la preparazione: il sistema lo libera anche se il programma muore. false: lo tiene un altro.
// (Se il file non si può proprio creare si va avanti: l'errore di scrittura esce subito dopo, spiegato.)
#ifdef _WIN32
HANDLE blocco = INVALID_HANDLE_VALUE;
bool blocca(const std::string &cartella) {
    if (blocco != INVALID_HANDLE_VALUE) return true;
    blocco = CreateFileW(fs::path(cartella + "-blocco").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (blocco != INVALID_HANDLE_VALUE) return true;
    const DWORD perche = GetLastError();  // (negato: il file di un altro che si sta cancellando)
    return perche != ERROR_SHARING_VIOLATION && perche != ERROR_ACCESS_DENIED;
}
void sblocca() {
    if (blocco != INVALID_HANDLE_VALUE) CloseHandle(blocco), blocco = INVALID_HANDLE_VALUE;
}
#else
int blocco = -1;
bool blocca(const std::string &cartella) {
    if (blocco >= 0) return true;
    const int f = open((cartella + "-blocco").c_str(), O_CREAT | O_WRONLY | O_CLOEXEC, 0644);
    if (f < 0) return true;
    if (flock(f, LOCK_EX | LOCK_NB) && errno == EWOULDBLOCK) return close(f), false;
    blocco = f;
    return true;
}
void sblocca() {
    if (blocco >= 0) close(blocco), blocco = -1;
}
#endif

bool lancia(const std::vector<std::string> &comando) {
    std::vector<const char *> args;
    for (const std::string &s : comando) args.push_back(s.c_str());
    args.push_back(nullptr);
    const SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args.data());
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
#ifdef _WIN32
    // (senza una finestra nera)
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
#endif
    g.figlio = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p);
    g.riga.clear(), g.ultima.clear(), g.codice.clear(), g.dettagli.clear();
    g.riuscito = false;
    return g.figlio != nullptr;
}

void fallisci(const std::string &perche) {
    g.vista.fase = Fase::Errore;
    g.vista.errore = perche;
    if (g.registro) g.registro << "\n== " << perche << std::endl;
    std::error_code ec;
    if (!g.nuova.empty()) fs::remove_all(g.nuova, ec);
    sblocca();
}

// Quello che il motore dice in inglese a chi programma, detto a chi gioca
std::string spiega_lettura(const std::string &riga) {
    auto c = [&](const char *s) { return riga.find(s) != std::string::npos; };
    g.vista.file_sbagliato = !c("cannot write") && !c("cannot make");
    if (c("needs KeyX") || c("ticket uses common key") || c("uses seed crypto"))
        return T("Questo dump è cifrato. Ripeti la copia dalla tua console scegliendo il formato decifrato, oppure metti accanto al file le chiavi della tua console (boot9.bin, aes_keys.txt o seeddb.bin).",
                 "This dump is encrypted. Copy the game from your console again as a decrypted file, or put your console's own keys (boot9.bin, aes_keys.txt or seeddb.bin) next to it.");
    if (c("bad IVFC") || c("does not match the one its NCCH"))
        return T("Le chiavi accanto al file non corrispondono a questo dump.", "The keys next to the file do not fit this dump.");
    if (c("this program was made for the title"))
        return T("Questo file è di un altro gioco. Serve Kirby: Planet Robobot.", "This file is another game. Kirby: Planet Robobot is needed.");
    if (c("not an NCCH/NCSD/CIA image") || c("homebrew"))
        return T("Questo file non è una copia di un gioco per Nintendo 3DS.", "This file is not a copy of a Nintendo 3DS game.");
    if (c("the dump ends inside") || c("runs past its end") || c("short "))
        return T("Il file è incompleto. Copialo di nuovo dalla console.", "The file is incomplete. Copy it from the console again.");
    if (c("cannot open")) return T("Il file non si può aprire.", "The file cannot be opened.");
    if (c("cannot write") || c("cannot make"))
        return T("Non riesco a scrivere nella cartella di PlanetPort. Controlla lo spazio libero e spostala, per esempio, in Documenti.",
                 "The PlanetPort folder cannot be written to. Check the free space, and move it to Documents, for example.");
    return T("Il file non è stato letto: ", "The file could not be read: ") + riga;
}

std::string spiega_codice() {
    if (g.codice == "disco") return T("Lo spazio sul disco è finito. Libera almeno 1 GB e riprova.", "The disk is full. Free at least 1 GB and try again.");
    if (g.codice == "memoria")
        return T("La memoria non è bastata. Chiudi gli altri programmi e riprova: si riparte da qui.",
                 "There was not enough memory. Close other programs and try again: it goes on from here.");
    if (g.codice == "compilatore" && g.dettagli.find("clang non trovato") != std::string::npos)
        return T("Manca il compilatore. Estrai tutto il pacchetto di PlanetPort, non solo il programma; se lo hai fatto, controlla che l'antivirus non lo abbia rimosso.",
                 "The compiler is missing. Extract the whole PlanetPort package, not only the program; if you did, check that your antivirus has not removed it.");
    return T("La preparazione si è fermata. Il motivo è nel file ", "The setup stopped. The reason is in the file ") + registro();
}

void leggi_uscita() {
    char b[4096];
    SDL_IOStream *io = SDL_GetProcessOutput(g.figlio);
    for (size_t n; io && (n = SDL_ReadIO(io, b, sizeof b)) > 0;) {
        g.registro.write(b, (std::streamsize)n);
        for (size_t i = 0; i < n; i++) {
            if (b[i] != '\n') {
                if (b[i] != '\r') g.riga += b[i];
                continue;
            }
            char fase[32];
            float quanto = 0;
            if (sscanf(g.riga.c_str(), "AVANZAMENTO %31s %f", fase, &quanto) == 2) {
                const std::string f = fase;
                // (le parti sono pesate sui tempi misurati con Kirby: lettura breve, traduzione e compilazione simili)
                if (f == "traduzione") g.vista.fase = Fase::Traduzione, quanto = 0.08f + 0.42f * quanto;
                else if (f == "compilazione") g.vista.fase = Fase::Compilazione, quanto = 0.50f + 0.48f * quanto;
                else g.vista.fase = Fase::Unione, quanto = 0.98f + 0.02f * quanto;
                g.vista.avanzamento = std::max(g.vista.avanzamento, std::clamp(quanto, 0.0f, 1.0f));
            } else if (g.riga == "FATTO") {
                g.riuscito = true;
            } else if (g.riga.rfind("ERRORE ", 0) == 0) {
                const size_t s = g.riga.find(' ', 7);
                g.codice = g.riga.substr(7, s == std::string::npos ? s : s - 7);
                g.dettagli = s == std::string::npos ? "" : g.riga.substr(s + 1);
            } else if (g.riga.find_first_not_of(" \t") != std::string::npos) {
                g.ultima = g.riga;
            }
            g.riga.clear();
        }
    }
}

bool traduci() {
#ifdef _WIN32
    const std::string python = (strumenti() / "python" / "python.exe").string();
    std::error_code ec;
    if (!fs::exists(python, ec)) {
        g.codice = "compilatore", g.dettagli = "clang non trovato";
        return fallisci(spiega_codice()), false;
    }
#else
    const std::string python = "python3";
#endif
    std::vector<std::string> comando = {python, "-X", "utf8", (strumenti() / "prepara.py").string(), g.cartella};
    if (!g.mancanti.empty()) comando.insert(comando.end(), {"--mancanti", g.mancanti});
    g.vista.fase = Fase::Traduzione;
    if (lancia(comando)) return true;
    fallisci(std::string(T("La preparazione non parte: ", "The setup does not start: ")) + SDL_GetError());
    return false;
}

// i file appena letti prendono il posto di quelli di prima, tutti insieme
bool scambia() {
    std::error_code ec;
    const fs::path qui = g.cartella, vecchia = g.cartella + "-vecchia";
    fs::remove_all(vecchia, ec);
    if (fs::exists(qui, ec)) {
        // un antivirus può tenere aperto un file per qualche istante
        for (int i = 0; i < 20 && (fs::rename(qui, vecchia, ec), ec); i++) SDL_Delay(100);
        if (ec) return false;
    }
    for (int i = 0; i < 20 && (fs::rename(g.nuova, qui, ec), ec); i++) SDL_Delay(100);
    if (ec) {
        std::error_code e2;
        fs::rename(vecchia, qui, e2);
        return false;
    }
    fs::remove_all(vecchia, ec);
    g.nuova.clear();
    return true;
}

}  // namespace

Serve serve(const std::string &cartella, const std::string &mancanti) {
    std::error_code ec;
    const fs::path qui = cartella;
    // (exheader.bin è il primo a essere scritto, info.json l'ultimo)
    for (const char *n : {"exheader.bin", "code.bin", "info.json"})
        if (!fs::exists(qui / n, ec)) return Serve::Dump;
#ifdef PLANETPORT_SENZA_GIOCO
    const std::string pacchetto = leggi_riga(strumenti() / "versione.txt");
    if (!fs::exists(gioco::libreria(cartella), ec)) return Serve::Codice;
    if (!pacchetto.empty() && leggi_riga(qui / "gioco.txt") != pacchetto) return Serve::Codice;
    if (fs::exists(mancanti, ec) && !pacchetto.empty()) return Serve::Codice;
#else
    (void)mancanti;
#endif
    return Serve::Niente;
}

std::string registro() { return fs::path(g.cartella + "-preparazione.txt").lexically_normal().make_preferred().string(); }

bool in_corso() { return g.figlio != nullptr || g.attesa; }

void avvia(const std::string &dump, const std::string &cartella, const std::string &mancanti) {
    if (g.figlio) return;
    std::error_code ec;
    g.dump = dump, g.cartella = cartella, g.mancanti = mancanti;
    g.nuova.clear();
    g.vista = Vista{};
    fs::create_directories(fs::path(cartella).parent_path(), ec);
    // (prima del registro, che si svuota: è di chi sta preparando)
    g.attesa = !blocca(cartella);
    if (g.attesa) return void(g.vista.fase = Fase::Attesa);
    g.registro = std::ofstream(registro(), std::ios::binary | std::ios::trunc);
    if (!g.registro) return fallisci(spiega_lettura("cannot write"));
    if (dump.empty()) return void(traduci());

    g.byte_attesi = (double)fs::file_size(dump, ec);
    if (ec) return fallisci(spiega_lettura("cannot open"));
    // i file letti occupano al massimo quanto il dump; il resto serve alla compilazione
    const fs::space_info spazio = fs::space(fs::path(cartella).parent_path(), ec);
    const double servono = g.byte_attesi * 1.05 + (512 << 20);
    if (!ec && (double)spazio.available < servono) {
        char s[16];
        snprintf(s, sizeof s, "%.1f GB", servono / (1 << 30));
        return fallisci(std::string(T("Non c'è abbastanza spazio sul disco. Servono ", "There is not enough free space on the disk. Needed: ")) + s + ".");
    }
    g.nuova = cartella + "-nuova";
    fs::remove_all(g.nuova, ec);
    g.vista.fase = Fase::Lettura;
    if (!lancia({platform::exe_path(), "--setup", dump, "--out", g.nuova}))
        fallisci(std::string(T("La preparazione non parte: ", "The setup does not start: ")) + SDL_GetError());
}

Vista aggiorna() {
    if (g.attesa) {
        if (!blocca(g.cartella)) return g.vista;
        g.attesa = false;
        if (serve(g.cartella, g.mancanti) == Serve::Niente) {  // l'ha fatto l'altro
            sblocca();
            g.vista.fase = Fase::Fatto, g.vista.avanzamento = 1;
        } else {
            const std::string dump = g.dump, cartella = g.cartella, mancanti = g.mancanti;
            avvia(serve(cartella, mancanti) == Serve::Dump ? dump : "", cartella, mancanti);
        }
        return g.vista;
    }
    if (!g.figlio) return g.vista;
    // (prima l'esito, poi l'uscita: quello che il processo ha scritto alla fine non va perso)
    int esito = 0;
    const bool finito = SDL_WaitProcess(g.figlio, false, &esito);
    leggi_uscita();
    if (g.vista.fase == Fase::Lettura && g.byte_attesi > 0) {
        std::error_code ec;
        const auto letti = fs::file_size(fs::path(g.nuova) / "romfs.bin", ec);
        if (!ec) g.vista.avanzamento = 0.08f * (float)std::min(1.0, (double)letti / g.byte_attesi);
    }
    if (!finito) return g.vista;
    if (!g.riga.empty()) g.ultima = g.riga;
    SDL_DestroyProcess(g.figlio);
    g.figlio = nullptr;
    if (g.vista.fase == Fase::Lettura) {
        std::error_code ec;
        if (esito || !fs::exists(fs::path(g.nuova) / "info.json", ec)) {  // (l'ultimo file che la lettura scrive)
            fallisci(spiega_lettura(g.ultima));
        } else if (!scambia()) {
            fallisci(spiega_lettura("cannot write"));
        } else {
#ifdef PLANETPORT_SENZA_GIOCO
            traduci();
#else
            g.vista.fase = Fase::Fatto;
            sblocca();
#endif
        }
    } else if (esito || !g.riuscito) {
        fallisci(spiega_codice());
    } else {
        g.vista.fase = Fase::Fatto;
        g.vista.avanzamento = 1;
        g.registro.close();  // (il programma sta per riavviarsi)
        sblocca();
    }
    return g.vista;
}

void annulla() {
    if (g.attesa) g.attesa = false, g.vista = Vista{};
    if (!g.figlio) return;
    SDL_KillProcess(g.figlio, true);
    SDL_WaitProcess(g.figlio, true, nullptr);
    SDL_DestroyProcess(g.figlio);
    g.figlio = nullptr;
    g.vista = Vista{};
    std::error_code ec;
    if (!g.nuova.empty()) fs::remove_all(g.nuova, ec);
    sblocca();
}

int senza_finestra(const std::string &dump, const std::string &cartella, const std::string &mancanti) {
    // (una riga alla volta: chi legge l'uscita la vuole subito, e non deve spezzarsi)
    auto riga = [](std::string s) {
        std::replace(s.begin(), s.end(), '\n', ' ');
        printf("%s\n", s.c_str());
        fflush(stdout);
    };
    const Serve manca = serve(cartella, mancanti);
    if (manca == Serve::Niente) return riga("progress 1 Already built"), 0;
    if (manca == Serve::Dump && dump.empty())
        return riga(T("Serve la tua copia di Kirby: Planet Robobot.", "Your copy of Kirby: Planet Robobot is needed.")), 1;
    avvia(manca == Serve::Dump ? dump : "", cartella, mancanti);
    Vista v = aggiorna();
    for (int scritto = -1; v.fase != Fase::Fatto && v.fase != Fase::Errore; v = aggiorna()) {
        if (const int ora = (int)(v.avanzamento * 100); ora > scritto) {
            char s[32];
            snprintf(s, sizeof s, "progress 0.%02d ", std::min(ora, 99));
            riga(std::string(s) + (v.fase == Fase::Attesa       ? T("Aspetto l'altra preparazione", "Waiting for the other setup")
                                   : v.fase == Fase::Lettura    ? T("Leggo il gioco", "Reading the game")
                                   : v.fase == Fase::Traduzione ? T("Traduco il gioco per il PC", "Translating the game for the PC")
                                                                : T("Costruisco il programma", "Building the program")));
            scritto = ora;
        }
        SDL_Delay(50);
    }
    if (v.fase == Fase::Fatto) return riga(std::string("progress 1 ") + T("Pronto", "Ready")), 0;
    if (!v.file_sbagliato && v.errore.find(registro()) == std::string::npos) v.errore += std::string(T(" Registro: ", " Log: ")) + registro();
    riga((v.file_sbagliato ? "wrong-input game " : "") + v.errore);
    return 1;
}

}  // namespace preparazione
