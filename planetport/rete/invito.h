// L'invito: la riga di testo che il primo giocatore manda al secondo. Contiene la chiave della partita, che cambia
// ogni volta che si apre una partita, e gli indirizzi a cui provare a collegarsi.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace rete {

struct Indirizzo {
    uint32_t ip = 0;  // IPv4, primo numero nel byte alto
    uint16_t porta = 0;
    bool operator==(const Indirizzo &) const = default;
};
std::string testo(const Indirizzo &a);

using Chiave = std::array<uint8_t, 16>;

struct Invito {
    static constexpr size_t kMaxIndirizzi = 6;
    Chiave chiave{};
    std::vector<Indirizzo> indirizzi;

    std::string codice() const;
    // Accetta spazi, trattini, a capo e minuscole; falso se il codice è incompleto o ha un errore di copiatura.
    static bool leggi(const std::string &codice, Invito &out);
};

}  // namespace rete
