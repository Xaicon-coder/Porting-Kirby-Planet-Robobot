// Prove del gioco a distanza, senza il gioco: due giocatori nello stesso programma, con una rete che perde pacchetti.
#include <SDL3/SDL.h>

#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <atomic>
#include <cmath>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

#include "canale.h"
#include "partita.h"

using namespace rete;
using namespace std::chrono;

static int errori = 0;
#define CONTROLLA(c, ...) \
    do { if (!(c)) { errori++; printf("ERRORE riga %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

template <class F> static bool aspetta(F f, int ms) {
    for (const auto fine = Orologio::now() + milliseconds(ms); Orologio::now() < fine;) {
        if (f()) return true;
        std::this_thread::sleep_for(milliseconds(5));
    }
    return f();
}

static void prova_invito() {
    Invito a, b;
    CONTROLLA(chiave_casuale(a.chiave), "nessuna chiave");
    a.indirizzi = {{0xC0A8010A, 27316}, {0x64400102, 1}, {0x01020304, 65535}};
    const std::string c = a.codice();
    CONTROLLA(Invito::leggi(c, b) && b.chiave == a.chiave && b.indirizzi == a.indirizzi, "l'invito non si rilegge: %s", c.c_str());
    std::string m = " " + c + "\r\n";
    for (char &x : m) x = (char)tolower(x);
    CONTROLLA(Invito::leggi(m, b), "minuscole e spazi non accettati");
    for (size_t i = 0; i < c.size(); i++) {
        std::string g = c;
        g[i] = g[i] == '7' ? '8' : '7';
        CONTROLLA(!Invito::leggi(g, b), "accettato un errore di copiatura al posto %zu", i);
        CONTROLLA(!Invito::leggi(c.substr(0, i), b), "accettato un invito tagliato a %zu", i);
    }
}

static void prova_canale() {
    Chiave k{1, 2, 3}, altra{1, 2, 4};
    Canale o, i, estraneo;
    Byte b;
    CONTROLLA(o.apri(k, true, 0, nullptr) && i.apri(k, false, 0, nullptr) && estraneo.apri(altra, false, 0, nullptr), "socket");
    const std::vector<Indirizzo> qui{{0x7F000001, o.porta()}};
    estraneo.saluta(qui);
    CONTROLLA(o.ricevi(b, 200) == Esito::NIENTE && estraneo.ricevi(b, 100) == Esito::NIENTE, "risposta a chi non ha l'invito");
    i.saluta(qui);
    o.ricevi(b, 200);
    CONTROLLA(i.ricevi(b, 200) == Esito::COLLEGATO, "nessun benvenuto");
    CONTROLLA(!o.collegato(), "collegato prima di aver visto la chiave della partita");
    const uint8_t uno[] = {42};
    i.invia(uno, 1);
    CONTROLLA(o.ricevi(b, 200) == Esito::COLLEGATO && b == Byte{42}, "primo messaggio");
    o.invia(uno, 1);
    CONTROLLA(i.ricevi(b, 200) == Esito::DATI && b == Byte{42}, "risposta");

    Canale terzo;
    terzo.apri(k, false, 0, nullptr);
    terzo.saluta(qui);
    o.ricevi(b, 200);
    CONTROLLA(terzo.ricevi(b, 200) == Esito::OCCUPATO, "entrato un terzo giocatore");
}

// Un pacchetto intercettato: identico due volte vale una volta, cambiato non vale mai.
static void prova_pacchetti_falsi() {
    Chiave k{9};
    Canale o, i;
    Byte b;
    o.apri(k, true, 0, nullptr);
    i.apri(k, false, 0, nullptr);
    i.saluta({{0x7F000001, o.porta()}});
    o.ricevi(b, 200);
    i.ricevi(b, 200);
    std::vector<uint8_t> grezzo;
    i.prova_intercetta = [&](const uint8_t *p, size_t n) { grezzo.assign(p, p + n); };
    const uint8_t uno[] = {7, 8, 9};
    i.invia(uno, 3);
    CONTROLLA(o.ricevi(b, 200) == Esito::COLLEGATO, "ingresso");
    i.prova_grezzo(grezzo);
    CONTROLLA(o.ricevi(b, 200) == Esito::NIENTE, "accettato un pacchetto ripetuto");
    i.invia(uno, 3);
    CONTROLLA(o.ricevi(b, 200) == Esito::DATI, "messaggio buono");
    for (size_t j = 0; j < grezzo.size(); j++) {
        auto g = grezzo;
        g[j] ^= 1;
        i.prova_grezzo(g);
        CONTROLLA(o.ricevi(b, 200) == Esito::NIENTE, "accettato un pacchetto cambiato al posto %zu", j);
    }
}

// Una rete lontana: tiene ogni pacchetto per un po' prima di consegnarlo. (Le prove su Windows ne fanno a meno.)
struct Lontano {
    uint16_t porta = 0;
#ifndef _WIN32
    int s = -1;
    std::atomic<bool> vivo{true};
    std::thread t;
    Lontano(uint16_t verso, int ms) {
        s = socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t n = sizeof a;
        int grande = 1 << 21;
        setsockopt(s, SOL_SOCKET, SO_RCVBUF, &grande, sizeof grande);
        bind(s, (sockaddr *)&a, sizeof a);
        getsockname(s, (sockaddr *)&a, &n);
        porta = ntohs(a.sin_port);
        t = std::thread([this, verso, ms] {
            struct P { Orologio::time_point quando; std::vector<uint8_t> b; sockaddr_in a; };
            std::deque<P> coda;
            sockaddr_in primo{}, secondo{};
            primo.sin_family = AF_INET;
            primo.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            primo.sin_port = htons(verso);
            while (vivo) {
                pollfd f{s, POLLIN, 0};
                if (poll(&f, 1, 1) > 0) {
                    uint8_t b[2048];
                    sockaddr_in da{};
                    socklen_t l = sizeof da;
                    const ssize_t k = recvfrom(s, b, sizeof b, 0, (sockaddr *)&da, &l);
                    if (k > 0) {
                        const bool ritorno = da.sin_port == primo.sin_port;
                        if (!ritorno) secondo = da;
                        coda.push_back({Orologio::now() + milliseconds(ms), {b, b + k}, ritorno ? secondo : primo});
                    }
                }
                for (; !coda.empty() && coda.front().quando <= Orologio::now(); coda.pop_front())
                    sendto(s, coda.front().b.data(), coda.front().b.size(), 0, (sockaddr *)&coda.front().a, sizeof(sockaddr_in));
            }
        });
    }
    ~Lontano() {
        vivo = false;
        t.join();
        close(s);
    }
#else
    Lontano(uint16_t, int) {}
#endif
};

static uint32_t colore(int x, int y, int t) {  // sfumature e un riquadro che si muove
    if (std::abs(x - (t * 5) % 400) < 30 && std::abs(y - 120) < 30) return 0xFF20C0F0;
    return 0xFF000000u | (uint32_t)(x * 255 / 400) | (uint32_t)(y * 255 / 240) << 8 | (uint32_t)((t * 2) & 255) << 16;
}

static void prova_partita(int perdita, int ritardo = 0) {
    Ospitante o;
    Invitato i;
    if (!o.apri(0, false)) {
        CONTROLLA(false, "non si apre: %s", o.stato().messaggio.c_str());
        return;
    }
    // Su questo computer si gioca anche senza una rete: l'invito della prova usa 127.0.0.1.
    Invito inv;
    CONTROLLA(o.invito().empty() || Invito::leggi(o.invito(), inv), "invito");
    o.prova_perdita(perdita);
    i.prova_perdita(perdita);
    std::mutex m;
    std::vector<int16_t> suono;
    i.su_audio = [&](const int16_t *p, size_t n) {
        std::lock_guard lk(m);
        suono.insert(suono.end(), p, p + n * 2);
    };
    Invito qui;
    Invito::leggi(o.invito_locale(), qui);
    std::unique_ptr<Lontano> rete;
    if (ritardo) rete = std::make_unique<Lontano>(qui.indirizzi[0].porta, ritardo);
    const std::string codice = o.invito_locale(rete ? rete->porta : 0);
    CONTROLLA(i.entra(codice), "non entra");
    CONTROLLA(aspetta([&] { return o.stato().fase == Fase::COLLEGATI && i.stato().fase == Fase::COLLEGATI; }, 5000), "non si collegano");

    // 6 secondi di gioco a 60 al secondo. I tasti cambiano spesso, anche per un solo fotogramma.
    std::vector<Comandi> premuti, arrivati;
    std::vector<uint32_t> sopra(400 * 240), sotto(320 * 240, 0xFF4020A0u);
    int viste = 0, t_visto = -1, buco = 0;
    double errore = 0, fase = 0;
    auto prossimo = Orologio::now();
    Comandi c;
    for (int t = 0; t < 400; t++) {
        for (int y = 0; y < 240; y++)
            for (int x = 0; x < 400; x++) sopra[(size_t)y * 400 + x] = colore(x, y, t);
        o.schermo(0, sopra.data(), 400, 240, 400);
        o.schermo(1, sotto.data(), 320, 240, 320);
        o.fotogramma();
        int16_t pcm[546 * 2];
        for (int n = 0; n < 546; n++, fase += 2 * M_PI * 440 / kFrequenza) pcm[n * 2] = pcm[n * 2 + 1] = (int16_t)(8000 * std::sin(fase));
        o.audio(pcm, 546);
        if (t < 360) {
            c.tasti = (t * 7 % 5 == 0) ? 1u << (t / 5 % 12) : 0;
            c.cx = (int16_t)(t % 50 < 25 ? 155 : -155);
            if (premuti.empty() || !(premuti.back() == c)) premuti.push_back(c);
        }
        i.comandi(c);
        const Comandi r = o.comandi();
        if (!(r == Comandi{}) || !arrivati.empty())
            if (arrivati.empty() || !(arrivati.back() == r)) arrivati.push_back(r);
        i.immagine([&](const uint8_t *const p[3], const int q[3]) {
            viste++;
            if (t_visto >= 0) buco = std::max(buco, t - t_visto);
            t_visto = t;
            const uint8_t ys = p[0][(480 + 120) * q[0] + 160];
            if (viste == 60) errore = std::abs(ys - 79);  // la luminanza di quel colore
        });
        prossimo += microseconds(16715);
        std::this_thread::sleep_until(prossimo);
    }
    const Stato si = i.stato();
    for (int n = 0; n < 60 && ritardo; n++) {  // quelli ancora in viaggio
        std::this_thread::sleep_for(milliseconds(10));
        const Comandi r = o.comandi();
        if (!(arrivati.back() == r)) arrivati.push_back(r);
    }
    printf("perdita %d%%: %d immagini su 400, pausa massima %d fotogrammi, %d kbit/s, %d cambi di tasti su %zu, ritardo %d ms\n",
           perdita / 10, viste, buco, si.kbit, (int)arrivati.size(), premuti.size(), si.ritardo_ms);
    // (il numero dipende anche da quanto è occupato il computer: qui si controlla solo che il video scorra)
    CONTROLLA(viste > 150, "poche immagini");
    CONTROLLA(buco < 40, "immagine ferma per %d fotogrammi", buco);
    CONTROLLA(errore < 12, "colore dello schermo inferiore sbagliato di %.0f", errore);
    CONTROLLA(arrivati == premuti, "i comandi arrivati non sono quelli premuti (%zu e %zu)", arrivati.size(), premuti.size());
    // Il suono: un 440 Hz, contato dai passaggi per lo zero.
    {
        std::lock_guard lk(m);
        int passaggi = 0;
        for (size_t n = 2; n < suono.size(); n += 2) passaggi += suono[n - 2] < 0 && suono[n] >= 0;
        const double sec = (double)suono.size() / 2 / 48000, hz = passaggi / std::max(sec, 0.01);
        printf("    audio: %.1f s, %.0f Hz\n", sec, hz);
        CONTROLLA(sec > 5.5 && sec < 7.5 && std::abs(hz - 440) < 25, "audio sbagliato");
    }
    // Se il secondo sparisce, i suoi tasti si lasciano; e può rientrare con lo stesso invito.
    Comandi giu;
    giu.tasti = 1;
    for (int n = 0; n < 5; n++) i.comandi(giu);
    CONTROLLA(aspetta([&] { return o.comandi().tasti == 1; }, 1000), "tasto non arrivato");
    i.esci();
    CONTROLLA(aspetta([&] { return o.stato().fase == Fase::IN_ATTESA && o.comandi() == Comandi{}; }, 7000), "tasto rimasto premuto");
    CONTROLLA(i.entra(codice) && aspetta([&] { return i.stato().fase == Fase::COLLEGATI; }, 7000), "non rientra");
    o.chiudi();
    CONTROLLA(aspetta([&] { return i.stato().fase != Fase::COLLEGATI; }, 7000), "la chiusura non si vede");
}

int main() {
    prova_invito();
    prova_canale();
    prova_pacchetti_falsi();
    prova_partita(0);
    prova_partita(100);
#ifndef _WIN32
    prova_partita(20, 40);  // due città lontane: 80 ms tra andata e ritorno, 2% perso
#endif
    puts(errori ? "PROVA NON SUPERATA" : "PROVA SUPERATA");
    return errori != 0;
}
