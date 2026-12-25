// Il canale tra i due giocatori: pacchetti UDP cifrati e autenticati (ChaCha20-Poly1305) con chiavi ricavate
// dall'invito e nuove a ogni collegamento. Un pacchetto falso, ripetuto o di un'altra partita viene scartato, e a chi
// non ha l'invito non si risponde. Il canale non rispedisce ciò che si perde: lo fa chi lo usa (partita.cpp).
#pragma once
#include <atomic>
#include <bitset>
#include <chrono>
#include <functional>
#include <mutex>
#include <vector>

#include "invito.h"

namespace rete {

using Orologio = std::chrono::steady_clock;
using Byte = std::vector<uint8_t>;

std::vector<Indirizzo> indirizzi_locali(uint16_t porta);  // le reti di questo computer, VPN comprese

bool chiave_casuale(Chiave &k);

constexpr size_t kMaxDati = 1200;  // per pacchetto: passa ovunque senza essere spezzato

enum class Esito { NIENTE, DATI, COLLEGATO, OCCUPATO, VERSIONE };

class Canale {
public:
    Canale() = default;
    ~Canale();
    Canale(const Canale &) = delete;
    Canale &operator=(const Canale &) = delete;

    bool apri(const Chiave &chiave, bool ospitante, uint16_t porta, std::string *errore);  // porta 0: una libera
    void chiudi();
    uint16_t porta() const { return porta_; }

    void saluta(const std::vector<Indirizzo> &a);  // (secondo giocatore) chiede di entrare: da ripetere finché serve
    bool invia(const uint8_t *p, size_t n);        // da qualsiasi thread
    // Aspetta un pacchetto fino a ms millisecondi. DATI: il contenuto è in out. COLLEGATO: l'altro è entrato.
    Esito ricevi(Byte &out, int ms);
    bool collegato() const { return collegato_; }
    void scollega();                // l'altro non risponde più: si può entrare di nuovo
    Indirizzo altro();

    // Solo per le prove: pacchetti buttati (su mille), copia di ciò che parte, spedizione di un pacchetto qualsiasi.
    std::atomic<int> prova_perdita{0};
    std::function<void(const uint8_t *, size_t)> prova_intercetta;
    void prova_grezzo(const Byte &b);

private:
    struct Sessione {
        Chiave mio_caso{}, suo_caso{};
        std::array<uint8_t, 32> invio{}, arrivo{};
        uint64_t contatore = 0, massimo = 0;
        std::bitset<1024> visti;
        Indirizzo da;
    };
    void deriva(Sessione &s) const;
    bool spedisci(const Indirizzo &a, const uint8_t *p, size_t n);
    void saluto(const Indirizzo &a, uint8_t tipo, const Byte &corpo);
    bool apri_dati(Sessione &s, const uint8_t *p, size_t n, Byte &out);
    Esito su_saluto(const uint8_t *p, size_t n, const Indirizzo &da);

    intptr_t sock_ = -1;
    uint16_t porta_ = 0;
    bool ospitante_ = false;
    Chiave chiave_{};
    std::array<uint8_t, 32> chiave_saluti_{};
    std::mutex m_;
    Sessione attiva_, in_attesa_;
    bool attesa_ = false;
    std::atomic<bool> collegato_{false};
};

}  // namespace rete
