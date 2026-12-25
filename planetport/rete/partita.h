// Una partita a due a distanza. Il gioco gira solo dal primo giocatore (Ospitante), che manda immagini e audio; il
// secondo (Invitato) li mostra e manda i suoi comandi. Così non servono due copie del gioco in perfetta sincronia, e
// il secondo giocatore non ha bisogno del gioco.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "invito.h"

namespace rete {

struct Comandi {
    uint32_t tasti = 0;     // i bit del 3DS (A = 1, B = 2, SELECT = 4, START = 8, ...)
    int16_t cx = 0, cy = 0;  // la leva, da -156 a 156
    bool operator==(const Comandi &) const = default;
};

// L'immagine trasmessa: lo schermo superiore al doppio della sua misura e, sotto, quello inferiore.
constexpr int kLarghezza = 800, kAltezza = 720;
constexpr int kAltezzaSopra = 480, kLarghezzaSotto = 320, kAltezzaSotto = 240;
constexpr int kFrequenza = 32728;  // campioni audio al secondo del 3DS
constexpr uint16_t kPortaPredefinita = 27316;

enum class Fase { CHIUSA, IN_ATTESA, COLLEGATI, ERRORE };

struct Stato {
    Fase fase = Fase::CHIUSA;
    std::string messaggio;  // errori e avvisi, per chi gioca
    int ritardo_ms = -1;    // andata e ritorno della rete
    int kbit = 0;           // immagini, al secondo
    uint64_t immagini = 0;  // spedite, oppure mostrate
};

class Ospitante {
public:
    Ospitante();
    ~Ospitante();
    // internet: chiede al router di aprire la porta (UPnP); senza, si gioca nella stessa rete o con una VPN
    bool apri(uint16_t porta = kPortaPredefinita, bool internet = true);
    void chiudi();
    std::string invito() const;  // cambia quando il router risponde: rileggerlo quando serve
    Stato stato() const;

    // Uno schermo (0 sopra, 1 sotto), RGBA con `passo` pixel da una riga all'altra; poi fotogramma() lo spedisce.
    void schermo(int quale, const uint32_t *px, int w, int h, int passo);
    void fotogramma();
    void audio(const int16_t *stereo, size_t campioni);
    // Da chiamare una volta per fotogramma del gioco. Una pressione breve non si perde: gli stati arrivano tutti, in
    // ordine. Senza nessuno collegato: nessun tasto.
    Comandi comandi();

    // Per le prove: un invito che vale solo su questo computer, e pacchetti buttati di proposito.
    std::string invito_locale(uint16_t porta = 0) const;
    void prova_perdita(int su_mille);

private:
    struct Dentro;
    std::unique_ptr<Dentro> d;
};

class Invitato {
public:
    Invitato();
    ~Invitato();
    bool entra(const std::string &codice);
    void esci();
    Stato stato() const;
    void comandi(const Comandi &c);  // circa 60 volte al secondo, anche se non cambiano
    // L'ultima immagine, se è nuova (I420: piani y, u, v con i loro passi). La funzione deve essere breve.
    bool immagine(const std::function<void(const uint8_t *const piani[3], const int passi[3])> &f);
    // Chi riceve l'audio (stereo, 48 kHz), dal thread della rete. Da impostare prima di entrare.
    std::function<void(const int16_t *stereo, size_t campioni)> su_audio;

    void prova_perdita(int su_mille);

private:
    struct Dentro;
    std::unique_ptr<Dentro> d;
};

}  // namespace rete
