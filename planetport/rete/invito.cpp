#include "invito.h"

#include <openssl/evp.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace rete {

namespace {
constexpr char kPrefisso[] = "PP1";
constexpr char kAlfabeto[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";  // base 32 di Crockford: senza I, L, O, U

void controllo(const uint8_t *p, size_t n, uint8_t out[2]) {
    uint8_t h[EVP_MAX_MD_SIZE];
    unsigned len = 0;
    EVP_Digest(p, n, h, &len, EVP_sha256(), nullptr);
    out[0] = h[0];
    out[1] = h[1];
}
}  // namespace

std::string testo(const Indirizzo &a) {
    char b[32];
    snprintf(b, sizeof b, "%u.%u.%u.%u:%u", a.ip >> 24, a.ip >> 16 & 255, a.ip >> 8 & 255, a.ip & 255, a.porta);
    return b;
}

std::string Invito::codice() const {
    std::vector<uint8_t> d(chiave.begin(), chiave.end());
    const size_t n = std::min(indirizzi.size(), kMaxIndirizzi);
    d.push_back((uint8_t)n);
    for (size_t i = 0; i < n; i++) {
        const Indirizzo &a = indirizzi[i];
        for (int s = 24; s >= 0; s -= 8) d.push_back((uint8_t)(a.ip >> s));
        d.push_back((uint8_t)(a.porta >> 8));
        d.push_back((uint8_t)a.porta);
    }
    uint8_t c[2];
    controllo(d.data(), d.size(), c);
    d.insert(d.end(), c, c + 2);
    std::string r = kPrefisso;
    uint32_t acc = 0;
    int bit = 0, scritti = 0;
    auto metti = [&](uint32_t v) {
        if (scritti++ % 6 == 0) r += '-';
        r += kAlfabeto[v & 31];
    };
    for (uint8_t b : d) {
        acc = acc << 8 | b;
        for (bit += 8; bit >= 5; bit -= 5) metti(acc >> (bit - 5));
    }
    if (bit) metti(acc << (5 - bit));
    return r;
}

bool Invito::leggi(const std::string &codice, Invito &out) {
    std::string s;
    for (char c : codice) {
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) s += c;
        else if (!strchr("- \t\r\n", c)) return false;
        if (s.size() > 200) return false;
    }
    if (s.rfind(kPrefisso, 0) != 0) return false;
    std::vector<uint8_t> d;
    uint32_t acc = 0;
    int bit = 0;
    for (size_t i = sizeof kPrefisso - 1; i < s.size(); i++) {
        const char *p = strchr(kAlfabeto, s[i]);
        if (!p) return false;
        acc = acc << 5 | (uint32_t)(p - kAlfabeto);
        if ((bit += 5) >= 8) d.push_back((uint8_t)(acc >> (bit -= 8)));
    }
    if (d.size() < 19 || bit >= 5 || (acc & ((1u << bit) - 1))) return false;
    const size_t n = d[16];
    if (!n || n > kMaxIndirizzi || d.size() != 17 + n * 6 + 2) return false;
    uint8_t c[2];
    controllo(d.data(), d.size() - 2, c);
    if (c[0] != d[d.size() - 2] || c[1] != d[d.size() - 1]) return false;
    Invito r;
    std::copy_n(d.begin(), 16, r.chiave.begin());
    for (size_t i = 0; i < n; i++) {
        const uint8_t *p = &d[17 + i * 6];
        r.indirizzi.push_back({(uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3], (uint16_t)(p[4] << 8 | p[5])});
    }
    out = std::move(r);
    return true;
}

}  // namespace rete
