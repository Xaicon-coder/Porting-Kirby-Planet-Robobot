// Elenco, schede e scaricamento da GameBanana (vedi mods_gb.h).
#include <curl/curl.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/evp.h>
#endif

#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <system_error>

#include "lang.h"
#include "mods_gb.h"
#include "mods_json.h"

#ifndef PLANETPORT_VERSION
#define PLANETPORT_VERSION "0.0.0"
#endif

namespace fs = std::filesystem;
using lang::T;

namespace gbmods {
namespace {

constexpr const char *kApi = "https://gamebanana.com/apiv11";
constexpr const char *kGioco = "6912";
constexpr long long kMaxRisposta = 8ll << 20, kMaxMiniatura = 2ll << 20, kMaxArchivio = 512ll << 20;

// PLANETPORT_PROVA_MODS=http://127.0.0.1:<porta> : un GameBanana finto su questo computer, per le prove
std::string prova() {
    const char *e = std::getenv("PLANETPORT_PROVA_MODS");
    return e && !std::strncmp(e, "http://127.0.0.1:", 17) ? e : "";
}
std::string api() { return prova().empty() ? kApi : prova(); }

// gli indirizzi che arrivano dalle risposte: solo di GameBanana
bool suo(const std::string &url) {
    if (!prova().empty()) return url.rfind(prova() + "/", 0) == 0;
    for (const char *h : {"https://gamebanana.com/", "https://images.gamebanana.com/", "https://files.gamebanana.com/"})
        if (url.rfind(h, 0) == 0) return true;
    return false;
}

struct Arrivo {
    std::string *testo = nullptr;
    std::ofstream *file = nullptr;
    long long fatto = 0, massimo = 0;
};
size_t ricevi(char *d, size_t a, size_t b, void *u) {
    Arrivo &r = *(Arrivo *)u;
    const size_t n = a * b;
    if ((r.fatto += (long long)n) > r.massimo) return 0;
    if (r.testo) return r.testo->append(d, n), n;
    r.file->write(d, (std::streamsize)n);
    return *r.file ? n : 0;
}
// "" se è andata, altrimenti il motivo
std::string da_rete(const std::string &url, Arrivo &a) {
    if (!suo(url)) return T("indirizzo non di GameBanana", "not a GameBanana address");
    static std::once_flag una;
    std::call_once(una, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    std::unique_ptr<CURL, void (*)(CURL *)> c(curl_easy_init(), curl_easy_cleanup);
    if (!c) return "libcurl";
    const char *protocolli = prova().empty() ? "https" : "http";
    curl_easy_setopt(c.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(c.get(), CURLOPT_PROTOCOLS_STR, protocolli);
    curl_easy_setopt(c.get(), CURLOPT_REDIR_PROTOCOLS_STR, protocolli);
    if (!prova().empty()) curl_easy_setopt(c.get(), CURLOPT_NOPROXY, "*");
    curl_easy_setopt(c.get(), CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c.get(), CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c.get(), CURLOPT_USERAGENT, "PlanetPort/" PLANETPORT_VERSION);
    curl_easy_setopt(c.get(), CURLOPT_WRITEFUNCTION, ricevi);
    curl_easy_setopt(c.get(), CURLOPT_WRITEDATA, &a);
    curl_easy_setopt(c.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c.get(), CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c.get(), CURLOPT_LOW_SPEED_LIMIT, 100L);
    curl_easy_setopt(c.get(), CURLOPT_LOW_SPEED_TIME, 30L);
#ifdef _WIN32
    curl_easy_setopt(c.get(), CURLOPT_SSL_OPTIONS, (long)CURLSSLOPT_NATIVE_CA);  // (i certificati di Windows)
#endif
    if (const CURLcode r = curl_easy_perform(c.get()); r != CURLE_OK) return curl_easy_strerror(r);
    long codice = 0;
    curl_easy_getinfo(c.get(), CURLINFO_RESPONSE_CODE, &codice);
    return codice == 200 ? "" : "HTTP " + std::to_string(codice);
}
std::string testo_da(const std::string &url, std::string &testo) {
    Arrivo a;
    a.testo = &testo, a.massimo = kMaxRisposta;
    return da_rete(url, a);
}

// scrive in un file a parte e poi lo mette al suo posto: la copia di prima resta se qualcosa va storto
std::string file_da(const std::string &url, const fs::path &dove, long long massimo) {
    std::error_code ec;
    fs::create_directories(dove.parent_path(), ec);
    const fs::path parte = fs::path(dove) += ".parte";
    std::string errore;
    {
        std::ofstream f(parte, std::ios::binary);
        if (!f) return T("disco non scrivibile", "the disk cannot be written");
        Arrivo a;
        a.file = &f, a.massimo = massimo;
        errore = da_rete(url, a);
    }
    if (errore.empty()) fs::rename(parte, dove, ec);
    if (ec) errore = ec.message();
    fs::remove(parte, ec);
    return errore;
}

// una pagina dell'elenco; false se non è quello che ci si aspetta
bool voci_di(const std::string &testo, std::vector<Voce> &voci, bool &ultima) {
    Json j;
    if (!Lettore::leggi(testo, j) || j["_aRecords"].tipo != Json::Lista) return false;
    ultima = j["_aMetadata"]["_bIsComplete"].tipo != Json::Falso;
    for (const Json &r : j["_aRecords"].lista) {
        Voce v;
        v.id = r["_idRow"].numero();
        v.nome = r["_sName"].testo;
        // (quelle che il sito nasconde o segnala per i contenuti non si mostrano)
        if (v.id <= 0 || v.nome.empty() || r["_sInitialVisibility"].testo == "hide" || r["_bHasContentRatings"].tipo == Json::Vero) continue;
        v.autore = r["_aSubmitter"]["_sName"].testo;
        v.categoria = r["_aRootCategory"]["_sName"].testo;
        v.pagina = r["_sProfileUrl"].testo;
        if (v.pagina.rfind("https://gamebanana.com/", 0) != 0) v.pagina = "https://gamebanana.com/mods/" + std::to_string(v.id);
        const Json &immagini = r["_aPreviewMedia"]["_aImages"];
        if (!immagini.lista.empty()) {
            const Json &i = immagini.lista[0];
            if (!i["_sFile220"].testo.empty()) v.miniatura = i["_sBaseUrl"].testo + "/" + i["_sFile220"].testo;
        }
        voci.push_back(std::move(v));
    }
    return true;
}

std::string senza_html(const std::string &h) {
    std::string s;
    bool dentro = false;
    for (char c : h) {
        if (c == '<') dentro = true;
        else if (c == '>') dentro = false;
        else if (!dentro) s += c == '\n' || c == '\r' || c == '\t' ? ' ' : c;
    }
    const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

std::string md5_di(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
#ifdef __APPLE__  // (the system's own: the Mac program does not link OpenSSL)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CC_MD5_CTX md;
    if (!f || CC_MD5_Init(&md) != 1) return "";
    char b[1 << 16];
    while (f.read(b, sizeof b), f.gcount() > 0) CC_MD5_Update(&md, b, (CC_LONG)f.gcount());
    unsigned char h[CC_MD5_DIGEST_LENGTH];
    const unsigned n = sizeof h;
    if (CC_MD5_Final(h, &md) != 1) return "";
#pragma clang diagnostic pop
#else
    std::unique_ptr<EVP_MD_CTX, void (*)(EVP_MD_CTX *)> md(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!f || !md || EVP_DigestInit_ex(md.get(), EVP_md5(), nullptr) != 1) return "";
    char b[1 << 16];
    while (f.read(b, sizeof b), f.gcount() > 0) EVP_DigestUpdate(md.get(), b, (size_t)f.gcount());
    unsigned char h[EVP_MAX_MD_SIZE];
    unsigned n = 0;
    if (EVP_DigestFinal_ex(md.get(), h, &n) != 1) return "";
#endif
    std::string s;
    for (unsigned i = 0; i < n; i++) s += "0123456789abcdef"[h[i] >> 4], s += "0123456789abcdef"[h[i] & 15];
    return s;
}

}  // namespace

Elenco elenco(const fs::path &copia) {
    Elenco e;
    std::vector<std::string> pagine;
    bool ultima = false;
    for (int n = 1; !ultima && n <= 10 && e.errore.empty(); n++) {
        std::string testo;
        const std::string url = api() + "/Mod/Index?_nPage=" + std::to_string(n) + "&_nPerpage=50&_aFilters%5BGeneric_Game%5D=" + kGioco;
        if (e.errore = testo_da(url, testo); !e.errore.empty()) break;
        if (!voci_di(testo, e.voci, ultima)) e.errore = T("risposta di GameBanana non valida", "GameBanana's answer is not valid");
        pagine.push_back(std::move(testo));
    }
    std::error_code ec;
    if (e.errore.empty()) {
        fs::create_directories(copia, ec);
        for (int n = 1; n <= 10; n++) fs::remove(copia / ("elenco-" + std::to_string(n) + ".json"), ec);
        for (size_t n = 0; n < pagine.size(); n++)
            std::ofstream(copia / ("elenco-" + std::to_string(n + 1) + ".json"), std::ios::binary) << pagine[n];
        return e;
    }
    e.voci.clear();
    for (int n = 1; n <= 10; n++) {
        std::ifstream f(copia / ("elenco-" + std::to_string(n) + ".json"), std::ios::binary);
        if (!f) break;
        const std::string testo((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (!voci_di(testo, e.voci, ultima)) break;
        e.dalla_copia = true;
    }
    return e;
}

Scheda scheda(long long id) {
    Scheda s;
    std::string testo;
    if (s.errore = testo_da(api() + "/Mod/" + std::to_string(id) + "/ProfilePage", testo); !s.errore.empty()) return s;
    Json j;
    if (!Lettore::leggi(testo, j) || j["_aFiles"].tipo != Json::Lista) {
        s.errore = T("risposta di GameBanana non valida", "GameBanana's answer is not valid");
        return s;
    }
    s.licenza = senza_html(j["_sLicense"].testo);
    for (const Json &r : j["_aFiles"].lista) {
        File f;
        f.id = r["_idRow"].numero();
        f.byte = r["_nFilesize"].numero();
        f.nome = r["_sFile"].testo;
        f.md5 = r["_sMd5Checksum"].testo;
        f.url = r["_sDownloadUrl"].testo;
        f.approvato = r["_sAnalysisState"].testo == "done" && r["_sAnalysisResult"].testo == "ok" &&
                      r["_sAvState"].testo == "done" && r["_sAvResult"].testo == "clean";
        s.file.push_back(std::move(f));
    }
    return s;
}

fs::path miniatura(const Voce &v, const fs::path &copia) {
    if (v.miniatura.empty()) return {};
    const fs::path p = copia / "miniature" / (std::to_string(v.id) + ".jpg");
    std::error_code ec;
    if (fs::exists(p, ec) || file_da(v.miniatura, p, kMaxMiniatura).empty()) return p;
    return {};
}

Risultato scarica_e_installa(const Voce &v, const File &f, const fs::path &cartella_mods, const fs::path &copia) {
    Risultato r;
    if (!f.approvato) return r.motivo = T("GameBanana non ha approvato questo file", "GameBanana has not cleared this file"), r;
    if (f.md5.size() != 32) return r.motivo = T("il file non ha l'impronta MD5", "the file has no MD5 checksum"), r;
    if (f.byte <= 0 || f.byte > kMaxArchivio) return r.motivo = T("file troppo grande", "the file is too large"), r;
    // (il nome arriva da fuori: sul disco se ne usa uno nostro; il tipo di archivio lo riconosce chi lo apre)
    const fs::path archivio = copia / "scaricati" / (std::to_string(f.id) + ".archivio");
    std::error_code ec;
    if (r.motivo = file_da(f.url, archivio, kMaxArchivio); !r.motivo.empty()) return r;
    if (md5_di(archivio) != f.md5) r.motivo = T("il file scaricato non corrisponde a quello pubblicato", "the downloaded file is not the published one");
    else r = installa_archivio(archivio, v.nome, cartella_mods);
    fs::remove(archivio, ec);
    return r;
}

}  // namespace gbmods
