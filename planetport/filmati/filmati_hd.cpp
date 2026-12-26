// Filmati in Full HD (vedi filmati_hd.h).
#include "filmati_hd.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#endif

namespace fs = std::filesystem;

namespace filmati {
namespace {

constexpr int kColonne = 20, kRighe = 12, kCelle = kColonne * kRighe;  // l'impronta di un fotogramma dritto, 400x240
constexpr int kW = 1080, kH = 1800;  // il fotogramma convertito, ruotato come nella memoria del gioco
constexpr int kTolleranza = 4;       // differenza media di luminosità per riquadro, su 255
constexpr size_t kPronti = 8;        // fotogrammi letti in anticipo
constexpr int kPiuChiaro = 1;        // la texture del gioco è più chiara della copia di circa un livello su 255
constexpr int kVantaggio = kCelle / 4;  // quanto può essere meno simile il fotogramma atteso e vincere lo stesso
constexpr int kTenuta = 6;           // fotogrammi non ancora letti per cui resta l'ultimo mostrato
constexpr auto kInattivo = std::chrono::seconds(5);  // senza richieste per tanto, il filmato è stato saltato

struct Filmato {
    std::string file;
    int fotogrammi = 0;
    std::vector<uint8_t> impronte;
};
std::vector<Filmato> elenco;
std::string ffmpeg;

// ---- lettura della copia, in un thread
struct Lettore {
    std::thread t;
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::pair<int, Immagine>> coda;
    int voluto = 0;  // i fotogrammi prima di questo non servono più
    bool fine = false, ferma = false;
    SDL_Process *p = nullptr;

    ~Lettore() { chiudi(); }
    void chiudi() {
        {
            std::lock_guard<std::mutex> l(m);
            ferma = true;
            if (p) SDL_KillProcess(p, true);  // (sveglia anche una lettura in attesa)
        }
        cv.notify_all();
        if (t.joinable()) t.join();
        if (p) {
            SDL_WaitProcess(p, true, nullptr);
            SDL_DestroyProcess(p);
        }
        p = nullptr;
    }
    bool avvia(const std::string &file, int da) {
        // mezzo fotogramma prima, così l'arrotondamento non ne salta uno
        char inizio[32];
        snprintf(inizio, sizeof inizio, "%.4f", std::max(0.0, (da - 0.5) / 30.0));
        const char *a[] = {ffmpeg.c_str(), "-v", "error", "-nostdin", "-threads", "4", "-ss", inizio, "-i", file.c_str(), "-an",
                           "-vf", "transpose=1", "-fps_mode", "passthrough", "-f", "rawvideo", "-pix_fmt", "yuv420p", "-", nullptr};
        const SDL_PropertiesID q = SDL_CreateProperties();
        SDL_SetPointerProperty(q, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)a);
        SDL_SetNumberProperty(q, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetNumberProperty(q, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
        p = SDL_CreateProcessWithProperties(q);
        SDL_DestroyProperties(q);
        if (!p) return false;
        voluto = da;
        t = std::thread([this, da] { leggi(da); });
        return true;
    }

    // SDL apre i tubi senza attesa: qui un thread può aspettare i dati, invece di chiederli di continuo
    static void con_attesa(SDL_IOStream *io) {
        const SDL_PropertiesID q = SDL_GetIOProperties(io);
#ifdef _WIN32
        DWORD modo = PIPE_READMODE_BYTE | PIPE_WAIT;
        if (HANDLE h = (HANDLE)SDL_GetPointerProperty(q, SDL_PROP_IOSTREAM_WINDOWS_HANDLE_POINTER, nullptr))
            SetNamedPipeHandleState(h, &modo, nullptr, nullptr);
#else
        const int fd = (int)SDL_GetNumberProperty(q, SDL_PROP_IOSTREAM_FILE_DESCRIPTOR_NUMBER, -1);
        if (fd >= 0) fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
#endif
    }
    void leggi(int n) {
        SDL_IOStream *io = SDL_GetProcessOutput(p);
        if (io) con_attesa(io);
        std::vector<uint8_t> yuv((size_t)kW * kH * 3 / 2);
        for (; io; n++) {
            for (size_t fatto = 0; fatto < yuv.size();) {
                const size_t r = SDL_ReadIO(io, yuv.data() + fatto, yuv.size() - fatto);
                fatto += r;
                if (r) continue;
                if (SDL_GetIOStatus(io) != SDL_IO_STATUS_NOT_READY || ferma_ora()) return finito();
                SDL_DelayNS(500000);
            }
            {
                std::unique_lock<std::mutex> l(m);
                if (n < voluto) continue;  // in ritardo: si salta
                if (!cv.wait_for(l, kInattivo, [&] { return ferma || coda.size() < kPronti; })) {
                    // saltato, o in pausa: ffmpeg non resta aperto; se il filmato riprende si riapre da lì
                    SDL_KillProcess(p, true);
                    coda.clear();
                    fine = true;
                    return;
                }
                if (ferma) break;
            }
            Immagine i = converti(yuv.data());
            std::lock_guard<std::mutex> l(m);
            coda.emplace_back(n, std::move(i));
        }
        finito();
    }
    bool ferma_ora() {
        std::lock_guard<std::mutex> l(m);
        return ferma;
    }
    void finito() {
        std::lock_guard<std::mutex> l(m);
        fine = true;
    }

    // da YUV (BT.709, 16-235) alla texture: l'immagine nelle colonne 0-1079 e nelle righe più alte, capovolta; i
    // bordi si ripetono di fianco e sotto, dove il filtro della scheda video può arrivare
    static Immagine converti(const uint8_t *yuv) {
        auto v = std::make_shared<std::vector<uint32_t>>((size_t)kLargaHd * kAltaHd, 0xFF000000u);
        const uint8_t *y = yuv, *u = y + (size_t)kW * kH, *w = u + (size_t)kW * kH / 4;
        for (int r = 0; r < kH; r++) {
            uint32_t *d = v->data() + (size_t)(kAltaHd - 1 - r) * kLargaHd;
            const uint8_t *ry = y + (size_t)r * kW, *ru = u + (size_t)(r / 2) * (kW / 2), *rv = w + (size_t)(r / 2) * (kW / 2);
            for (int x = 0; x < kW; x++) {
                const int c = 298 * (ry[x] - 16) + 128, cb = ru[x / 2] - 128, cr = rv[x / 2] - 128;
                const int R = std::clamp((c + 459 * cr) >> 8, 0, 255), G = std::clamp((c - 55 * cb - 136 * cr) >> 8, 0, 255),
                          B = std::clamp((c + 541 * cb) >> 8, 0, 255);
                d[x] = (uint32_t)R | (uint32_t)G << 8 | (uint32_t)B << 16 | 0xFF000000u;
            }
            std::fill(d + kW, d + kLargaHd, d[kW - 1]);
        }
        const uint32_t *ultima = v->data() + (size_t)(kAltaHd - kH) * kLargaHd;
        for (int r = kAltaHd - kH - 8; r < kAltaHd - kH; r++) std::copy(ultima, ultima + kLargaHd, v->data() + (size_t)r * kLargaHd);
        return v;
    }

    // il fotogramma n, se è già letto
    Immagine prendi(int n) {
        Immagine i;
        {
            std::lock_guard<std::mutex> l(m);
            voluto = n;
            while (!coda.empty() && coda.front().first < n) coda.pop_front();
            if (!coda.empty() && coda.front().first == n) i = coda.front().second;
        }
        cv.notify_all();
        return i;
    }
};

std::unique_ptr<Lettore> lettore;
int in_corso = -1, ultimo = -1;  // il filmato e il suo ultimo fotogramma riconosciuto
int sconosciuti = 0;             // texture di fila che non sono di nessun filmato
Immagine mostrata;               // l'ultimo fotogramma dato, e quanti ne sono mancati da allora
int mancati = 0;

// La texture tiene il fotogramma ruotato di 90 gradi e capovolto: il punto dritto (x, y) è alla riga 511 - x e alla
// colonna 239 - y
void impronta(const uint32_t *t, uint8_t *celle) {
    for (int r = 0; r < kRighe; r++)
        for (int c = 0; c < kColonne; c++) {
            uint32_t somma = 0;
            for (int x = c * 20; x < c * 20 + 20; x++) {
                const uint32_t *riga = t + (size_t)(kAlta - 1 - x) * kLarga;
                for (int y = r * 20; y < r * 20 + 20; y++) {
                    const uint32_t p = riga[239 - y];
                    somma += 77 * (p & 255) + 150 * (p >> 8 & 255) + 29 * (p >> 16 & 255);
                }
            }
            celle[r * kColonne + c] = (uint8_t)std::max(0, (int)(somma / 400 >> 8) - kPiuChiaro);
        }
}
int distanza(const uint8_t *a, const uint8_t *b, int limite) {
    int d = 0;
    for (int i = 0; i < kCelle && d < limite; i++) d += std::abs(a[i] - b[i]);
    return d;
}
// il fotogramma più simile tra da e a; a parità, il più vicino a `atteso`. `atteso` stesso vince anche se è un poco
// meno simile: nelle scene quasi ferme i fotogrammi vicini si distinguono appena
int cerca(const Filmato &f, const uint8_t *q, int da, int a, int atteso, int &migliore) {
    int n = -1;
    for (int i = std::max(0, da); i < std::min(a, f.fotogrammi); i++) {
        const int d = distanza(q, &f.impronte[(size_t)i * kCelle], migliore + 1);
        if (d < migliore || (d == migliore && (n < 0 || std::abs(i - atteso) < std::abs(n - atteso)))) migliore = d, n = i;
    }
    if (n >= 0 && n != atteso && atteso >= da && atteso < std::min(a, f.fotogrammi) &&
        distanza(q, &f.impronte[(size_t)atteso * kCelle], INT_MAX) <= migliore + kVantaggio)
        return atteso;
    return n;
}

}  // namespace

void apri(const std::string &cartella) {
    std::error_code ec;
    for (fs::directory_iterator it(cartella, ec), f; !ec && it != f; it.increment(ec)) {
        if (it->path().extension() != ".impronte") continue;
        std::ifstream i(it->path(), std::ios::binary);
        const std::vector<char> d((std::istreambuf_iterator<char>(i)), std::istreambuf_iterator<char>());
        fs::path video = it->path();
        video.replace_extension(".mp4");
        if (d.size() < 8 || memcmp(d.data(), "PPF1", 4) || (d.size() - 8) % kCelle || !fs::exists(video, ec)) continue;
        Filmato m;
        m.file = video.string();
        m.fotogrammi = (int)((d.size() - 8) / kCelle);
        m.impronte.assign(d.begin() + 8, d.end());
        elenco.push_back(std::move(m));
    }
    if (elenco.empty()) return;
#ifdef _WIN32
    const fs::path suo = fs::path(cartella) / "ffmpeg.exe";
#else
    const fs::path suo = fs::path(cartella) / "ffmpeg";
#endif
    ffmpeg = fs::exists(suo, ec) ? suo.string() : "ffmpeg";
    const char *a[] = {ffmpeg.c_str(), "-version", nullptr};
    const SDL_PropertiesID q = SDL_CreateProperties();
    SDL_SetPointerProperty(q, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)a);
    SDL_SetNumberProperty(q, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(q, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_Process *p = SDL_CreateProcessWithProperties(q);
    SDL_DestroyProperties(q);
    int codice = -1;
    if (p) {
        SDL_WaitProcess(p, true, &codice);
        SDL_DestroyProcess(p);
    }
    if (codice != 0) elenco.clear();
    fprintf(stderr, "filmati: %zu in Full HD%s\n", elenco.size(), codice ? ", ma manca ffmpeg" : "");
}
bool pronti() { return !elenco.empty(); }

namespace {

Immagine riconosci(const uint32_t *texture) {
    if (elenco.empty()) return nullptr;
    uint8_t q[kCelle];
    impronta(texture, q);
    int d = kTolleranza * kCelle, n = -1;
    if (in_corso >= 0) n = cerca(elenco[in_corso], q, ultimo - 15, ultimo + 30, ultimo + 1, d);
    if (n < 0) {
        // un'immagine quasi uniforme (nero, dissolvenze) sta in troppi posti per dire quale filmato è
        const auto [lo, hi] = std::minmax_element(q, q + kCelle);
        if (*hi - *lo >= 24)
            for (int i = 0; i < (int)elenco.size(); i++)
                if (const int k = cerca(elenco[i], q, 0, INT_MAX, -1, d); k >= 0) n = k, in_corso = i;
        mostrata.reset();
        if (n < 0) {
            if (lettore && ++sconosciuti > 30) lettore.reset(), in_corso = -1;
            return nullptr;
        }
        lettore.reset();  // un altro punto o un altro filmato: si ricomincia da poco più avanti, il tempo di aprirlo
    }
    sconosciuti = 0;
    ultimo = n;
    if (lettore) {
        std::unique_lock<std::mutex> l(lettore->m);
        const bool vuoto = lettore->fine && lettore->coda.empty();
        l.unlock();
        if (vuoto && n + 30 < elenco[in_corso].fotogrammi) lettore.reset(), mostrata.reset();
    }
    if (!lettore) {
        lettore = std::make_unique<Lettore>();
        const int da = n < 3 ? n : n + 10;
        if (da >= elenco[in_corso].fotogrammi || !lettore->avvia(elenco[in_corso].file, da)) return nullptr;
        return nullptr;
    }
    if (Immagine i = lettore->prendi(n)) {
        mancati = 0;
        return mostrata = std::move(i);
    }
    if (++mancati > kTenuta) mostrata.reset();
    return mostrata;
}

}  // namespace

Immagine fotogramma(const uint32_t *texture) {
    Immagine i = riconosci(texture);
    static const bool registro = getenv("PLANETPORT_FILMATI_LOG") != nullptr;
    if (registro && !elenco.empty())
        fprintf(stderr, "filmati: filmato %d fotogramma %d %s\n", in_corso, ultimo, i ? "Full HD" : "originale");
    return i;
}

}  // namespace filmati
