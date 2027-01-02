// JSON, quanto basta per le risposte di GameBanana. (aggiorna.cpp ne ha uno simile, chiuso nel suo file: si possono
// unire quando quel file si può toccare.)
#pragma once
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace gbmods {

struct Json {
    enum Tipo { Nullo, Vero, Falso, Numero, Testo, Lista, Oggetto } tipo = Nullo;
    std::string testo;  // anche il numero, com'è scritto
    std::vector<Json> lista;
    std::map<std::string, Json> campi;
    const Json &operator[](const char *k) const {
        static const Json niente;
        const auto it = campi.find(k);
        return it == campi.end() ? niente : it->second;
    }
    long long numero() const { return tipo == Numero ? std::atoll(testo.c_str()) : 0; }
};

class Lettore {
    const char *p, *fine;
    int livello = 0;
    bool ok = true;

    void spazi() {
        while (p < fine && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
    }
    bool prendi(char c) {
        spazi();
        if (p >= fine || *p != c) return false;
        p++;
        return true;
    }
    void utf8(std::string &s, unsigned c) {
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) s += (char)(0xC0 | c >> 6), s += (char)(0x80 | (c & 63));
        else if (c >= 0xD800 && c < 0xE000) s += '?';  // (le coppie, cioè le emoji, qui non servono)
        else s += (char)(0xE0 | c >> 12), s += (char)(0x80 | (c >> 6 & 63)), s += (char)(0x80 | (c & 63));
    }
    std::string stringa() {
        std::string s;
        if (!prendi('"')) return ok = false, s;
        while (p < fine && *p != '"') {
            if (*p != '\\') {
                s += *p++;
                continue;
            }
            if (++p >= fine) break;
            const char c = *p++;
            if (c == 'u' && fine - p >= 4) {
                utf8(s, (unsigned)std::strtoul(std::string(p, 4).c_str(), nullptr, 16));
                p += 4;
            } else {
                s += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' || c == 'f' ? ' ' : c;
            }
        }
        if (p < fine) p++;
        else ok = false;
        return s;
    }
    Json valore() {
        Json j;
        spazi();
        if (p >= fine || livello > 32) return ok = false, j;
        livello++;
        if (*p == '{') {
            p++;
            j.tipo = Json::Oggetto;
            if (!prendi('}')) {
                do {
                    const std::string k = stringa();
                    if (!prendi(':')) ok = false;
                    if (ok) j.campi[k] = valore();
                } while (ok && prendi(','));
                if (ok && !prendi('}')) ok = false;
            }
        } else if (*p == '[') {
            p++;
            j.tipo = Json::Lista;
            if (!prendi(']')) {
                do j.lista.push_back(valore());
                while (ok && prendi(','));
                if (ok && !prendi(']')) ok = false;
            }
        } else if (*p == '"') {
            j.tipo = Json::Testo;
            j.testo = stringa();
        } else {
            while (p < fine && !std::strchr(",]} \n\r\t", *p)) j.testo += *p++;
            j.tipo = j.testo == "true" ? Json::Vero : j.testo == "false" ? Json::Falso : j.testo == "null" ? Json::Nullo : Json::Numero;
            if (j.testo.empty()) ok = false;
        }
        livello--;
        return j;
    }

public:
    // false se il testo non è JSON intero
    static bool leggi(const std::string &testo, Json &j) {
        Lettore l;
        l.p = testo.data(), l.fine = testo.data() + testo.size();
        j = l.valore();
        return l.ok;
    }
};

}  // namespace gbmods
