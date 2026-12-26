#include "router.h"
#include "lang.h"

#ifdef RETE_UPNP
#include <miniupnpc/miniupnpc.h>
#include <miniupnpc/upnpcommands.h>
#include <miniupnpc/upnperrors.h>

#include <cstdio>
#include <cstdlib>
#endif

namespace rete {

#ifdef RETE_UPNP
struct Router::Dentro {
    UPNPDev *lista = nullptr;
    UPNPUrls url{};
    IGDdatas dati{};
    char qui[64] = {};
    int trovato = 0;
    uint16_t aperta = 0;
    void cerca() {
        int errore = 0;
        lista = upnpDiscover(2000, nullptr, nullptr, 0, 0, 2, &errore);
        if (!lista) return;
#if MINIUPNPC_API_VERSION >= 18
        char fuori[64] = {};
        trovato = UPNP_GetValidIGD(lista, &url, &dati, qui, sizeof qui, fuori, sizeof fuori);
#else
        trovato = UPNP_GetValidIGD(lista, &url, &dati, qui, sizeof qui);
#endif
    }
    void lascia() {
        if (aperta)
            UPNP_DeletePortMapping(url.controlURL, dati.first.servicetype, std::to_string(aperta).c_str(), "UDP", nullptr);
        if (trovato) FreeUPNPUrls(&url);
        if (lista) freeUPNPDevlist(lista);
        lista = nullptr;
        trovato = aperta = 0;
    }
    bool ok() const { return trovato == 1; }
};

namespace {
// Indirizzi che da Internet non si raggiungono: reti private e reti condivise dell'operatore (CGNAT).
bool raggiungibile(uint32_t ip) {
    return ip && ip >> 24 != 10 && ip >> 24 != 127 && ip >> 20 != 0xAC1 && ip >> 16 != 0xC0A8 && ip >> 22 != 0x191 &&
           ip >> 16 != 0xA9FE;
}
}  // namespace

Router::Router() : d(std::make_unique<Dentro>()) {}
Router::~Router() { d->lascia(); }

Passaggio Router::apri(uint16_t porta) {
    Passaggio r;
    Dentro &u = *d;
    if (!u.ok()) {
        u.lascia();
        u.cerca();
    }
    if (!u.ok()) {
        r.messaggio = lang::T("Il router non apre le porte da solo (UPnP è spento).", "The router does not open ports by itself (UPnP is off).");
        return r;
    }
    char ip[64] = {};
    unsigned a, b, c, e;
    if (UPNP_GetExternalIPAddress(u.url.controlURL, u.dati.first.servicetype, ip) != UPNPCOMMAND_SUCCESS ||
        sscanf(ip, "%u.%u.%u.%u", &a, &b, &c, &e) != 4 || (a | b | c | e) > 255) {
        r.messaggio = lang::T("Il router non dice il suo indirizzo Internet.", "The router does not say its Internet address.");
        return r;
    }
    r.pubblico = {a << 24 | b << 16 | c << 8 | e, porta};
    if (!raggiungibile(r.pubblico.ip)) {
        r.messaggio = lang::T("Il tuo operatore usa un solo indirizzo per più case: serve una VPN, per esempio Tailscale.", "Your Internet provider shares one address among several homes: use a VPN such as Tailscale.");
        return r;
    }
    const std::string p = std::to_string(porta);
    // Per un'ora, così non resta aperta se il gioco si chiude male; alcuni router accettano solo "per sempre".
    int esito = 0;
    for (const char *durata : {"3600", "0"}) {
        esito = UPNP_AddPortMapping(u.url.controlURL, u.dati.first.servicetype, p.c_str(), p.c_str(), u.qui, "PlanetPort",
                                    "UDP", nullptr, durata);
        if (esito == UPNPCOMMAND_SUCCESS) {
            u.aperta = porta;
            r.aperto = true;
            return r;
        }
    }
    r.messaggio = lang::T("Il router non ha aperto la porta ", "The router refused to open port ") + p + ".";
    return r;
}
#else
struct Router::Dentro {};
Router::Router() = default;
Router::~Router() = default;
Passaggio Router::apri(uint16_t) {
    Passaggio r;
    r.messaggio = lang::T("Questa versione non può chiedere al router di aprire una porta.", "This build cannot ask the router to open a port.");
    return r;
}
#endif

}  // namespace rete
