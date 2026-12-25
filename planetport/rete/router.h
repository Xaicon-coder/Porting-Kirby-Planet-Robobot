// Chiede al router di casa di far passare una porta (UPnP), per giocare via Internet senza configurarlo a mano.
#pragma once
#include <memory>
#include <string>

#include "invito.h"

namespace rete {

struct Passaggio {
    bool aperto = false;
    Indirizzo pubblico;
    std::string messaggio;  // perché non è aperto
};
class Router {
public:
    Router();
    ~Router();                       // richiude la porta
    Passaggio apri(uint16_t porta);  // la prima volta cerca il router: può impiegare alcuni secondi

private:
    struct Dentro;
    std::unique_ptr<Dentro> d;
};

}  // namespace rete
