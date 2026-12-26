#include "canale.h"
#include "lang.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

#include <algorithm>
#include <cstring>
#include <random>

namespace rete {

namespace {
constexpr uint8_t kVersione = 1;
enum Tipo : uint8_t { ENTRO = 1, BENVENUTO = 2, DATI = 3 };
constexpr size_t kSigillo = 16, kNonce = 12;

#ifdef _WIN32
void chiudi_socket(intptr_t s) { closesocket((SOCKET)s); }
void avvia_rete() {
    static const int r = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d); }();
    (void)r;
}
#else
void chiudi_socket(intptr_t s) { close((int)s); }
void avvia_rete() {}
#endif

sockaddr_in sock_addr(const Indirizzo &a) {
    sockaddr_in s{};
    s.sin_family = AF_INET;
    s.sin_addr.s_addr = htonl(a.ip);
    s.sin_port = htons(a.porta);
    return s;
}

struct Cifra {  // un contesto per thread: crearne uno per pacchetto costa più della cifratura
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
    ~Cifra() { EVP_CIPHER_CTX_free(c); }
};

// out = testo cifrato + sigillo; aad: l'intestazione, autenticata ma in chiaro
bool chiudi_busta(const uint8_t *k, const uint8_t *nonce, const uint8_t *aad, size_t na, const uint8_t *p, size_t n,
                  uint8_t *out) {
    thread_local Cifra x;
    int l = 0, l2 = 0;
    return EVP_EncryptInit_ex(x.c, EVP_chacha20_poly1305(), nullptr, k, nonce) == 1 &&
           EVP_EncryptUpdate(x.c, nullptr, &l, aad, (int)na) == 1 && EVP_EncryptUpdate(x.c, out, &l, p, (int)n) == 1 &&
           EVP_EncryptFinal_ex(x.c, out + l, &l2) == 1 &&
           EVP_CIPHER_CTX_ctrl(x.c, EVP_CTRL_AEAD_GET_TAG, kSigillo, out + n) == 1;
}
bool apri_busta(const uint8_t *k, const uint8_t *nonce, const uint8_t *aad, size_t na, const uint8_t *p, size_t n,
                Byte &out) {
    if (n < kSigillo) return false;
    n -= kSigillo;
    out.resize(n);
    thread_local Cifra x;
    int l = 0, l2 = 0;
    uint8_t vuoto[1];
    return EVP_DecryptInit_ex(x.c, EVP_chacha20_poly1305(), nullptr, k, nonce) == 1 &&
           EVP_DecryptUpdate(x.c, nullptr, &l, aad, (int)na) == 1 &&
           EVP_DecryptUpdate(x.c, n ? out.data() : vuoto, &l, p, (int)n) == 1 &&
           EVP_CIPHER_CTX_ctrl(x.c, EVP_CTRL_AEAD_SET_TAG, kSigillo, const_cast<uint8_t *>(p + n)) == 1 &&
           EVP_DecryptFinal_ex(x.c, n ? out.data() + l : vuoto, &l2) == 1;
}

std::array<uint8_t, 32> impasta(const Chiave &k, const char *uso, const Chiave *a = nullptr, const Chiave *b = nullptr) {
    Byte d(uso, uso + strlen(uso));
    if (a) d.insert(d.end(), a->begin(), a->end());
    if (b) d.insert(d.end(), b->begin(), b->end());
    std::array<uint8_t, 32> r{};
    unsigned n = 0;
    HMAC(EVP_sha256(), k.data(), (int)k.size(), d.data(), d.size(), r.data(), &n);
    return r;
}
}  // namespace

std::vector<Indirizzo> indirizzi_locali(uint16_t porta) {
    avvia_rete();
    std::vector<Indirizzo> r;
    auto aggiungi = [&](uint32_t ip) {
        const Indirizzo a{ip, porta};
        if (ip >> 24 == 127 || ip >> 16 == 0xA9FE || !ip) return;  // questo computer, o una rete senza indirizzo
        if (std::find(r.begin(), r.end(), a) == r.end()) r.push_back(a);
    };
    // Per prima la rete verso Internet: "connect" su UDP sceglie la strada senza spedire nulla.
    if (const auto s = socket(AF_INET, SOCK_DGRAM, 0); (intptr_t)s != -1) {
        sockaddr_in a = sock_addr({0x08080808, 53});
        socklen_t n = sizeof a;
        if (!connect(s, (sockaddr *)&a, sizeof a) && !getsockname(s, (sockaddr *)&a, &n)) aggiungi(ntohl(a.sin_addr.s_addr));
        chiudi_socket((intptr_t)s);
    }
#ifdef _WIN32
    ULONG n = 32768;
    std::vector<uint64_t> b;
    ULONG esito = ERROR_BUFFER_OVERFLOW;
    for (int i = 0; i < 3 && esito == ERROR_BUFFER_OVERFLOW; i++) {
        b.resize(n / 8 + 1);
        esito = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                     nullptr, (IP_ADAPTER_ADDRESSES *)b.data(), &n);
    }
    if (esito == NO_ERROR)
        for (auto *p = (IP_ADAPTER_ADDRESSES *)b.data(); p; p = p->Next)
            if (p->OperStatus == IfOperStatusUp)
                for (auto *u = p->FirstUnicastAddress; u; u = u->Next)
                    aggiungi(ntohl(((sockaddr_in *)u->Address.lpSockaddr)->sin_addr.s_addr));
#else
    ifaddrs *l = nullptr;
    if (!getifaddrs(&l)) {
        for (auto *p = l; p; p = p->ifa_next)
            if (p->ifa_addr && p->ifa_addr->sa_family == AF_INET && (p->ifa_flags & IFF_UP))
                aggiungi(ntohl(((sockaddr_in *)p->ifa_addr)->sin_addr.s_addr));
        freeifaddrs(l);
    }
#endif
    return r;
}

bool chiave_casuale(Chiave &k) { return RAND_bytes(k.data(), (int)k.size()) == 1; }

Canale::~Canale() { chiudi(); }

bool Canale::apri(const Chiave &chiave, bool ospitante, uint16_t porta, std::string *errore) {
    avvia_rete();
    chiudi();
    chiave_ = chiave;
    ospitante_ = ospitante;
    chiave_saluti_ = impasta(chiave, "saluti");
    const auto s = socket(AF_INET, SOCK_DGRAM, 0);
    if ((intptr_t)s == -1) {
        if (errore) *errore = lang::T("La rete non è disponibile.", "The network is not available.");
        return false;
    }
    int grande = 1 << 20;  // un'immagine intera arriva tutta insieme
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, (const char *)&grande, sizeof grande);
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, (const char *)&grande, sizeof grande);
#ifdef _WIN32
    u_long si = 1;
    ioctlsocket(s, FIONBIO, &si);
    // senza questo, un "porta chiusa" dall'altro lato farebbe fallire le letture successive
    BOOL no = FALSE;
    DWORD nb = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &no, sizeof no, nullptr, 0, &nb, nullptr, nullptr);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    sockaddr_in a = sock_addr({0, porta});
    socklen_t n = sizeof a;
    if (bind(s, (sockaddr *)&a, sizeof a) || getsockname(s, (sockaddr *)&a, &n)) {
        chiudi_socket((intptr_t)s);
        if (errore) *errore = "Port " + std::to_string(porta) + " is already in use.";
        return false;
    }
    porta_ = ntohs(a.sin_port);
    sock_ = (intptr_t)s;
    if (!ospitante) RAND_bytes(in_attesa_.mio_caso.data(), 16);
    return true;
}

void Canale::chiudi() {
    std::lock_guard lk(m_);
    if (sock_ != -1) chiudi_socket(sock_);
    sock_ = -1;
    collegato_ = attesa_ = false;
}

void Canale::scollega() {
    std::lock_guard lk(m_);
    collegato_ = attesa_ = false;
    if (!ospitante_) RAND_bytes(in_attesa_.mio_caso.data(), 16);
}

Indirizzo Canale::altro() {
    std::lock_guard lk(m_);
    return attiva_.da;
}

void Canale::deriva(Sessione &s) const {
    const Chiave &entra = ospitante_ ? s.suo_caso : s.mio_caso, &ospita = ospitante_ ? s.mio_caso : s.suo_caso;
    const auto andata = impasta(chiave_, "dal secondo", &entra, &ospita), ritorno = impasta(chiave_, "dal primo", &entra, &ospita);
    s.invio = ospitante_ ? ritorno : andata;
    s.arrivo = ospitante_ ? andata : ritorno;
    s.contatore = s.massimo = 0;
    s.visti.reset();
}

bool Canale::spedisci(const Indirizzo &a, const uint8_t *p, size_t n) {
    if (const int persi = prova_perdita) {
        thread_local std::minstd_rand g{1};
        if ((int)(g() % 1000) < persi) return true;
    }
    if (sock_ == -1) return false;
    if (prova_intercetta) prova_intercetta(p, n);
    const sockaddr_in s = sock_addr(a);
    return sendto((decltype(socket(0, 0, 0)))sock_, (const char *)p, (int)n, 0, (const sockaddr *)&s, sizeof s) == (int)n;
}

void Canale::prova_grezzo(const Byte &b) {
    std::lock_guard lk(m_);
    spedisci(attiva_.da, b.data(), b.size());
}

// Saluti: tipo, nonce casuale, corpo cifrato con la chiave dell'invito.
void Canale::saluto(const Indirizzo &a, uint8_t tipo, const Byte &corpo) {
    Byte b(1 + kNonce + corpo.size() + kSigillo);
    b[0] = tipo;
    RAND_bytes(&b[1], kNonce);
    if (chiudi_busta(chiave_saluti_.data(), &b[1], b.data(), 1, corpo.data(), corpo.size(), &b[1 + kNonce]))
        spedisci(a, b.data(), b.size());
}

void Canale::saluta(const std::vector<Indirizzo> &a) {
    std::lock_guard lk(m_);
    Byte c{kVersione};
    c.insert(c.end(), in_attesa_.mio_caso.begin(), in_attesa_.mio_caso.end());
    for (const Indirizzo &i : a) saluto(i, ENTRO, c);
}

Esito Canale::su_saluto(const uint8_t *p, size_t n, const Indirizzo &da) {
    Byte c;
    if (n < 1 + kNonce || !apri_busta(chiave_saluti_.data(), p + 1, p, 1, p + 1 + kNonce, n - 1 - kNonce, c))
        return Esito::NIENTE;
    if (ospitante_ && p[0] == ENTRO && c.size() >= 17) {
        Byte r{(uint8_t)Esito::COLLEGATO};
        r.insert(r.end(), c.begin() + 1, c.begin() + 17);  // a chi sto rispondendo
        if (c[0] != kVersione) {
            r[0] = (uint8_t)Esito::VERSIONE;
        } else if (collegato_) {
            // (un benvenuto perso si ripete; chiunque altro trova occupato)
            if (memcmp(&c[1], attiva_.suo_caso.data(), 16)) r[0] = (uint8_t)Esito::OCCUPATO;
            else r.insert(r.end(), attiva_.mio_caso.begin(), attiva_.mio_caso.end());
        } else {
            if (!attesa_ || memcmp(&c[1], in_attesa_.suo_caso.data(), 16)) {
                std::copy_n(c.begin() + 1, 16, in_attesa_.suo_caso.begin());
                RAND_bytes(in_attesa_.mio_caso.data(), 16);
                deriva(in_attesa_);
                attesa_ = true;
            }
            in_attesa_.da = da;
            r.insert(r.end(), in_attesa_.mio_caso.begin(), in_attesa_.mio_caso.end());
        }
        saluto(da, BENVENUTO, r);
        return Esito::NIENTE;
    }
    if (!ospitante_ && p[0] == BENVENUTO && !collegato_ && c.size() >= 17 &&
        !memcmp(&c[1], in_attesa_.mio_caso.data(), 16)) {
        if (c[0] == (uint8_t)Esito::OCCUPATO || c[0] == (uint8_t)Esito::VERSIONE) return (Esito)c[0];
        if (c.size() < 33) return Esito::NIENTE;
        std::copy_n(c.begin() + 17, 16, in_attesa_.suo_caso.begin());
        in_attesa_.da = da;
        deriva(in_attesa_);
        attiva_ = in_attesa_;
        collegato_ = true;
        return Esito::COLLEGATO;
    }
    return Esito::NIENTE;
}

// Dati: tipo, contatore (è anche il nonce: le due direzioni hanno chiavi diverse), corpo cifrato.
bool Canale::invia(const uint8_t *p, size_t n) {
    if (n > kMaxDati) return false;
    uint8_t b[1 + 8 + kMaxDati + kSigillo], nonce[kNonce] = {};
    std::lock_guard lk(m_);
    if (!collegato_) return false;
    b[0] = DATI;
    const uint64_t c = ++attiva_.contatore;
    for (int i = 0; i < 8; i++) nonce[i] = b[1 + i] = (uint8_t)(c >> (8 * i));
    return chiudi_busta(attiva_.invio.data(), nonce, b, 9, p, n, b + 9) && spedisci(attiva_.da, b, 9 + n + kSigillo);
}

bool Canale::apri_dati(Sessione &s, const uint8_t *p, size_t n, Byte &out) {
    if (n < 9 + kSigillo) return false;
    uint8_t nonce[kNonce] = {};
    uint64_t c = 0;
    for (int i = 0; i < 8; i++) {
        nonce[i] = p[1 + i];
        c |= (uint64_t)p[1 + i] << (8 * i);
    }
    constexpr uint64_t kFinestra = 1024;
    if (!c || (c <= s.massimo && (s.massimo - c >= kFinestra || s.visti[c % kFinestra]))) return false;  // già visto
    if (!apri_busta(s.arrivo.data(), nonce, p, 9, p + 9, n - 9, out)) return false;
    if (c > s.massimo) {
        if (c - s.massimo >= kFinestra) s.visti.reset();
        else
            for (uint64_t i = s.massimo + 1; i < c; i++) s.visti[i % kFinestra] = false;
        s.massimo = c;
    }
    s.visti[c % kFinestra] = true;
    return true;
}

Esito Canale::ricevi(Byte &out, int ms) {
    if (sock_ == -1) return Esito::NIENTE;
#ifdef _WIN32
    WSAPOLLFD f{(SOCKET)sock_, POLLRDNORM, 0};
    if (WSAPoll(&f, 1, ms) <= 0) return Esito::NIENTE;
#else
    pollfd f{(int)sock_, POLLIN, 0};
    if (poll(&f, 1, ms) <= 0) return Esito::NIENTE;
#endif
    uint8_t b[2048];
    sockaddr_in s{};
    socklen_t ns = sizeof s;
    const int n = (int)recvfrom((decltype(socket(0, 0, 0)))sock_, (char *)b, sizeof b, 0, (sockaddr *)&s, &ns);
    if (n < 1) return Esito::NIENTE;
    const Indirizzo da{ntohl(s.sin_addr.s_addr), ntohs(s.sin_port)};
    std::lock_guard lk(m_);
    if (b[0] == ENTRO || b[0] == BENVENUTO) return su_saluto(b, (size_t)n, da);
    if (b[0] != DATI) return Esito::NIENTE;
    if (collegato_) {
        const uint64_t prima = attiva_.massimo;
        if (!apri_dati(attiva_, b, (size_t)n, out)) return Esito::NIENTE;
        if (attiva_.massimo > prima) attiva_.da = da;  // (l'altro ha cambiato rete)
        return Esito::DATI;
    }
    if (ospitante_ && attesa_ && apri_dati(in_attesa_, b, (size_t)n, out)) {  // ha davvero la chiave: è entrato
        in_attesa_.da = da;
        attiva_ = in_attesa_;
        attesa_ = false;
        collegato_ = true;
        return Esito::COLLEGATO;
    }
    return Esito::NIENTE;
}

}  // namespace rete
