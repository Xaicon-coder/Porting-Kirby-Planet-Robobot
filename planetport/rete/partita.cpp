#include "partita.h"

#include <SDL3/SDL.h>
#include <opus/opus.h>
#include <vpx/vp8cx.h>
#include <vpx/vp8dx.h>
#include <vpx/vpx_decoder.h>
#include <vpx/vpx_encoder.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

#include "canale.h"
#include "router.h"
#include "lang.h"

namespace rete {

namespace {
using namespace std::chrono;

enum Messaggio : uint8_t {
    COMANDI = 1,    // u32 numero dell'ultimo stato, u8 quanti, poi gli stati dal più vecchio (u32, s16, s16)
    RICHIESTA = 2,  // (u32 immagine, u16 pezzo) che mancano; pezzo 0xFFFF: tutta l'immagine
    DA_CAPO = 3,    // serve un'immagine completa, che non dipenda dalle precedenti
    IMMAGINE = 4,   // u32 numero, u16 pezzo, u16 pezzi, u8 completa, dati
    AUDIO = 5,      // u32 numero, u8 lunghezza del pacchetto precedente, il precedente, l'attuale
    PING = 6,       // u32 ora di chi lo manda
    PONG = 7,
    CIAO = 8,
};
constexpr size_t kPezzo = 1100;
constexpr uint16_t kTutta = 0xFFFF;
constexpr int kStati = 12;              // stati dei comandi ripetuti in ogni pacchetto: se ne possono perdere 11 di fila
constexpr auto kSilenzio = seconds(5);  // senza notizie: l'altro non c'è più
constexpr int kOpus = 480;              // campioni per pacchetto audio (10 ms a 48 kHz)
constexpr int kKbitMin = 500, kKbitMax = 8000, kKbitInizio = 3500;

struct Scrivi {
    Byte b;
    Scrivi &u8(uint32_t v) { b.push_back((uint8_t)v); return *this; }
    Scrivi &u16(uint32_t v) { return u8(v).u8(v >> 8); }
    Scrivi &u32(uint32_t v) { return u16(v).u16(v >> 16); }
    Scrivi &dati(const uint8_t *p, size_t n) { b.insert(b.end(), p, p + n); return *this; }
};
struct Leggi {  // oltre la fine: zeri, e ok diventa falso
    const uint8_t *p, *fine;
    bool ok = true;
    explicit Leggi(const Byte &b) : p(b.data()), fine(b.data() + b.size()) {}
    size_t resto() const { return (size_t)(fine - p); }
    uint32_t u8() { return p < fine ? *p++ : (ok = false, 0u); }
    uint32_t u16() { const uint32_t a = u8(); return a | u8() << 8; }
    uint32_t u32() { const uint32_t a = u16(); return a | u16() << 16; }
};
bool manda(Canale &c, const Scrivi &s) { return c.invia(s.b.data(), s.b.size()); }
uint32_t adesso_ms() { return (uint32_t)duration_cast<milliseconds>(Orologio::now().time_since_epoch()).count(); }

// Il tempo di andata e ritorno: l'ultimo misurato, e il minimo della partita (la rete scarica).
struct Ritardo {
    std::atomic<int> ultimo{-1}, minimo{1 << 30};
    void misura(uint32_t inviato) {
        const int ms = (int)(adesso_ms() - inviato);
        if (ms < 0 || ms > 10000) return;
        ultimo = ultimo < 0 ? ms : (ultimo * 3 + ms) / 4;
        minimo = std::min<int>(minimo, ms);
    }
    void azzera() { ultimo = -1, minimo = 1 << 30; }
};
}  // namespace

// ---------------------------------------------------------------------------------------------- primo giocatore

struct Ospitante::Dentro {
    Canale canale;
    std::atomic<bool> vivo{false};
    std::thread t_rete, t_video, t_router;

    mutable std::mutex m;  // invito e stato
    Invito inv;
    std::string messaggio, errore;
    std::atomic<bool> aperta{false};
    std::mutex m_router;
    std::condition_variable cv_router;

    Ritardo ritardo;
    std::atomic<int> kbit{kKbitInizio};
    std::atomic<uint64_t> immagini{0}, byte_video{0};
    std::atomic<int> kbit_veri{0};

    // l'immagine da spedire: solo l'ultima conta
    std::vector<uint32_t> tela = std::vector<uint32_t>((size_t)kLarghezza * kAltezza, 0xFF000000u);  // (thread del gioco)
    std::mutex m_tela;
    std::condition_variable cv_tela;
    std::vector<uint32_t> pronta;
    bool nuova = false;
    std::atomic<bool> da_capo{false};

    struct Spedita { uint32_t id; bool completa; std::vector<Byte> pezzi; };
    std::mutex m_storia;
    std::deque<Spedita> storia;  // per rispedire i pezzi persi
    std::atomic<uint32_t> pezzi_spediti{0}, pezzi_persi{0};

    std::mutex m_audio;
    SDL_AudioStream *conversione = nullptr;
    OpusEncoder *opus = nullptr;
    uint32_t audio_id = 0;
    Byte audio_prima;

    std::mutex m_comandi;
    std::deque<Comandi> coda;
    Comandi ultimo;
    uint32_t stati_visti = 0;

    void nuovo_arrivo() {
        ritardo.azzera();
        kbit = kKbitInizio;
        da_capo = true;
        {
            std::lock_guard lk(m_storia);
            storia.clear();
        }
        {
            std::lock_guard lk(m_audio);
            opus_encoder_ctl(opus, OPUS_RESET_STATE);
            SDL_ClearAudioStream(conversione);
            audio_prima.clear();
        }
        std::lock_guard lk(m_comandi);
        coda.clear();
        ultimo = {};
        stati_visti = 0;
    }

    void su_comandi(Leggi &l) {
        const uint32_t id = l.u32();
        const uint32_t n = l.u8();
        if (n > kStati || l.resto() < n * 8 || id < n) return;
        std::lock_guard lk(m_comandi);
        for (uint32_t i = id - n + 1; n && i <= id; i++) {
            Comandi c;
            c.tasti = l.u32();
            c.cx = std::clamp<int16_t>((int16_t)l.u16(), -156, 156);
            c.cy = std::clamp<int16_t>((int16_t)l.u16(), -156, 156);
            if (i <= stati_visti) continue;
            stati_visti = i;
            coda.push_back(c);
        }
    }

    void su_richiesta(Leggi &l) {
        std::vector<Byte> da_rispedire;
        {
            std::lock_guard lk(m_storia);
            while (l.resto() >= 6 && da_rispedire.size() < 200) {
                const uint32_t id = l.u32(), pezzo = l.u16();
                auto s = std::find_if(storia.begin(), storia.end(), [&](const Spedita &x) { return x.id == id; });
                if (s == storia.end()) continue;
                if (pezzo == kTutta) da_rispedire.insert(da_rispedire.end(), s->pezzi.begin(), s->pezzi.end());
                else if (pezzo < s->pezzi.size()) da_rispedire.push_back(s->pezzi[pezzo]);
            }
        }
        pezzi_persi += (uint32_t)da_rispedire.size();
        for (const Byte &b : da_rispedire) canale.invia(b.data(), b.size());
    }

    void lavoro_rete() {
        Byte b;
        auto sentito = Orologio::now(), ping = sentito, conto = sentito;
        bool c_era = false;
        while (vivo) {
            const Esito e = canale.ricevi(b, 20);
            const auto ora = Orologio::now();
            if (e == Esito::COLLEGATO) nuovo_arrivo();
            if (e == Esito::DATI || e == Esito::COLLEGATO) {
                sentito = ora;
                Leggi l(b);
                switch (l.u8()) {
                case COMANDI: su_comandi(l); break;
                case RICHIESTA: su_richiesta(l); break;
                case DA_CAPO: da_capo = true; break;
                case PING: manda(canale, Scrivi().u8(PONG).u32(l.u32())); break;
                case PONG: ritardo.misura(l.u32()); break;
                case CIAO: sentito = {}; break;
                }
            }
            if (canale.collegato() && ora - sentito > kSilenzio) canale.scollega();
            if (c_era && !canale.collegato()) {  // i suoi tasti si lasciano
                std::lock_guard lk(m_comandi);
                coda.clear();
                ultimo = {};
            }
            c_era = canale.collegato();
            if (c_era && ora - ping > milliseconds(500)) {
                ping = ora;
                manda(canale, Scrivi().u8(PING).u32(adesso_ms()));
            }
            if (ora - conto >= seconds(1)) {
                kbit_veri = (int)(byte_video.exchange(0) * 8 / (uint64_t)duration_cast<milliseconds>(ora - conto).count());
                conto = ora;
                adatta();
            }
        }
        manda(canale, Scrivi().u8(CIAO));
    }

    // Quanto spedire: scende quando la rete perde pacchetti o li mette in coda, risale piano quando regge.
    void adatta() {
        const uint32_t s = pezzi_spediti.exchange(0), p = pezzi_persi.exchange(0);
        const bool coda_lunga = ritardo.ultimo > ritardo.minimo + 80;
        int k = kbit;
        if (coda_lunga || (s > 20 && p * 20 > s)) k = k * 3 / 4;  // oltre il 5% perso
        else if (p * 100 <= s) k += k / 20;
        kbit = std::clamp(k, kKbitMin, kKbitMax);
    }

    void lavoro_video() {
        vpx_codec_ctx_t cod{};
        vpx_codec_enc_cfg_t cfg{};
        vpx_codec_enc_config_default(vpx_codec_vp8_cx(), &cfg, 0);
        cfg.g_w = kLarghezza;
        cfg.g_h = kAltezza;
        cfg.g_timebase = {1, 1000};
        cfg.g_threads = 2;
        cfg.g_lag_in_frames = 0;  // niente attese: ogni immagine esce subito
        cfg.rc_end_usage = VPX_CBR;
        cfg.rc_target_bitrate = (unsigned)kbit;
        cfg.rc_buf_sz = 400;
        cfg.rc_buf_initial_sz = 200;
        cfg.rc_buf_optimal_sz = 250;
        cfg.rc_min_quantizer = 4;
        cfg.rc_max_quantizer = 56;
        cfg.kf_mode = VPX_KF_DISABLED;  // complete solo su richiesta: pesano molto di più
        if (vpx_codec_enc_init(&cod, vpx_codec_vp8_cx(), &cfg, 0)) {
            std::lock_guard lk(m);
            errore = lang::T("La codifica del video non parte.", "The video encoder does not start.");
            return;
        }
        vpx_codec_control(&cod, VP8E_SET_CPUUSED, -8);
        vpx_codec_control(&cod, VP8E_SET_STATIC_THRESHOLD, 1);
        vpx_codec_control(&cod, VP8E_SET_MAX_INTRA_BITRATE_PCT, 600);
        vpx_image_t img;
        vpx_img_alloc(&img, VPX_IMG_FMT_I420, kLarghezza, kAltezza, 16);

        std::vector<uint32_t> px, prima;
        uint32_t id = 0;
        const auto inizio = Orologio::now();
        auto spedita = inizio, completa = inizio - seconds(10);
        int64_t pts = -1;
        while (vivo) {
            {
                std::unique_lock lk(m_tela);
                cv_tela.wait_for(lk, milliseconds(100), [&] { return nuova || !vivo; });
                if (!nuova) continue;
                nuova = false;
                std::swap(px, pronta);
            }
            if (!canale.collegato()) continue;
            const auto ora = Orologio::now();
            const bool intera = da_capo && ora - completa > milliseconds(250);
            // Un'immagine ferma si ripete di rado: basta a far scoprire un pezzo perso.
            if (!intera && ora - spedita < milliseconds(100) && px == prima) continue;
            if (intera) {
                da_capo = false;
                completa = ora;
            }
            SDL_ConvertPixels(kLarghezza, kAltezza, SDL_PIXELFORMAT_ABGR8888, px.data(), kLarghezza * 4,
                              SDL_PIXELFORMAT_IYUV, i420.data(), kLarghezza);
            const uint8_t *s = i420.data();
            for (int p = 0; p < 3; p++) {
                const int w = p ? kLarghezza / 2 : kLarghezza, h = p ? kAltezza / 2 : kAltezza;
                for (int y = 0; y < h; y++, s += w) memcpy(img.planes[p] + (size_t)y * img.stride[p], s, (size_t)w);
            }
            std::swap(px, prima);
            if ((int)cfg.rc_target_bitrate != kbit) {
                cfg.rc_target_bitrate = (unsigned)kbit;
                vpx_codec_enc_config_set(&cod, &cfg);
            }
            const int64_t t = std::max<int64_t>(pts + 1, duration_cast<milliseconds>(ora - inizio).count());
            if (vpx_codec_encode(&cod, &img, t, 16, intera ? VPX_EFLAG_FORCE_KF : 0, VPX_DL_REALTIME)) continue;
            pts = t;
            spedita = ora;
            vpx_codec_iter_t it = nullptr;
            while (const vpx_codec_cx_pkt_t *k = vpx_codec_get_cx_data(&cod, &it))
                if (k->kind == VPX_CODEC_CX_FRAME_PKT)
                    spedisci(++id, (const uint8_t *)k->data.frame.buf, k->data.frame.sz, k->data.frame.flags & VPX_FRAME_IS_KEY);
        }
        vpx_img_free(&img);
        vpx_codec_destroy(&cod);
    }
    Byte i420 = Byte((size_t)kLarghezza * kAltezza * 3 / 2);

    void spedisci(uint32_t id, const uint8_t *p, size_t n, bool completa) {
        Spedita s{id, completa, {}};
        const size_t pezzi = std::max<size_t>(1, (n + kPezzo - 1) / kPezzo);
        for (size_t i = 0; i < pezzi; i++) {
            const size_t da = i * kPezzo, q = std::min(kPezzo, n - da);
            s.pezzi.push_back(Scrivi().u8(IMMAGINE).u32(id).u16((uint32_t)i).u16((uint32_t)pezzi).u8(completa).dati(p + da, q).b);
        }
        const std::vector<Byte> copia = s.pezzi;
        {
            std::lock_guard lk(m_storia);
            storia.push_back(std::move(s));
            if (storia.size() > 90) storia.pop_front();
        }
        // Un'immagine completa sono decine di pacchetti: a piccoli gruppi, o i router di casa ne buttano una parte.
        for (size_t i = 0; i < copia.size(); i++) {
            if (i && i % 12 == 0) std::this_thread::sleep_for(milliseconds(1));
            canale.invia(copia[i].data(), copia[i].size());
        }
        pezzi_spediti += (uint32_t)copia.size();
        byte_video += n;
        immagini++;
    }

    void lavoro_router() {
        const uint16_t porta = canale.porta();
        Router router;  // (richiude la porta quando la partita finisce)
        while (vivo) {
            const Passaggio p = router.apri(porta);
            {
                std::lock_guard lk(m);
                messaggio = p.messaggio;
                if (p.aperto && std::find(inv.indirizzi.begin(), inv.indirizzi.end(), p.pubblico) == inv.indirizzi.end()) {
                    if (inv.indirizzi.size() >= Invito::kMaxIndirizzi) inv.indirizzi.pop_back();
                    inv.indirizzi.push_back(p.pubblico);
                }
            }
            std::unique_lock lk(m_router);
            if (cv_router.wait_for(lk, p.aperto ? minutes(30) : minutes(5), [&] { return !vivo; })) break;
        }
    }
};

Ospitante::Ospitante() : d(std::make_unique<Dentro>()) {}
Ospitante::~Ospitante() { chiudi(); }

bool Ospitante::apri(uint16_t porta, bool internet) {
    chiudi();
    Invito inv;
    {
        std::lock_guard lk(d->m);
        d->errore.clear();
        d->messaggio.clear();
    }
    if (!chiave_casuale(inv.chiave)) return false;
    std::string e;
    if (!d->canale.apri(inv.chiave, true, porta, &e)) {
        std::lock_guard lk(d->m);
        d->errore = e;
        return false;
    }
    inv.indirizzi = indirizzi_locali(d->canale.porta());
    if (inv.indirizzi.size() > Invito::kMaxIndirizzi - 1) inv.indirizzi.resize(Invito::kMaxIndirizzi - 1);  // (e quello pubblico)
    const SDL_AudioSpec da{SDL_AUDIO_S16, 2, kFrequenza}, a{SDL_AUDIO_S16, 2, 48000};
    int err = 0;
    {
        std::lock_guard lk(d->m_audio);
        d->conversione = SDL_CreateAudioStream(&da, &a);
        d->opus = opus_encoder_create(48000, 2, OPUS_APPLICATION_AUDIO, &err);
        if (!d->conversione || !d->opus) {
            std::lock_guard lk2(d->m);
            d->errore = lang::T("La codifica del suono non parte.", "The audio encoder does not start.");
            return false;
        }
        opus_encoder_ctl(d->opus, OPUS_SET_BITRATE(112000));
    }
    {
        std::lock_guard lk(d->m);
        d->inv = inv;
    }
    d->vivo = d->aperta = true;
    d->t_rete = std::thread([this] { d->lavoro_rete(); });
    d->t_video = std::thread([this] { d->lavoro_video(); });
    if (internet) d->t_router = std::thread([this] { d->lavoro_router(); });
    return true;
}

void Ospitante::chiudi() {
    {
        std::scoped_lock lk(d->m_tela, d->m_router);
        d->vivo = false;
    }
    d->cv_tela.notify_all();
    d->cv_router.notify_all();
    for (std::thread *t : {&d->t_rete, &d->t_video, &d->t_router})
        if (t->joinable()) t->join();
    d->aperta = false;
    d->canale.chiudi();
    std::lock_guard lk(d->m_audio);
    if (d->conversione) SDL_DestroyAudioStream(d->conversione);
    if (d->opus) opus_encoder_destroy(d->opus);
    d->conversione = nullptr;
    d->opus = nullptr;
}

std::string Ospitante::invito() const {
    std::lock_guard lk(d->m);
    return d->aperta && !d->inv.indirizzi.empty() ? d->inv.codice() : "";
}

std::string Ospitante::invito_locale(uint16_t porta) const {
    std::lock_guard lk(d->m);
    Invito i = d->inv;
    i.indirizzi = {{0x7F000001, porta ? porta : d->canale.porta()}};
    return d->aperta ? i.codice() : "";
}

Stato Ospitante::stato() const {
    Stato s;
    std::lock_guard lk(d->m);
    s.fase = !d->errore.empty() ? Fase::ERRORE : !d->aperta ? Fase::CHIUSA : d->canale.collegato() ? Fase::COLLEGATI : Fase::IN_ATTESA;
    s.messaggio = d->errore.empty() ? d->messaggio : d->errore;
    s.ritardo_ms = d->ritardo.ultimo;
    s.kbit = d->kbit_veri;
    s.immagini = d->immagini;
    return s;
}

void Ospitante::schermo(int quale, const uint32_t *px, int w, int h, int passo) {
    if (!d->canale.collegato() || !px || w <= 0 || h <= 0) return;
    const int dw = quale ? kLarghezzaSotto : kLarghezza, dh = quale ? kAltezzaSotto : kAltezzaSopra;
    uint32_t *dst = d->tela.data() + (quale ? (size_t)kAltezzaSopra * kLarghezza : 0);
    if (w == dw && h == dh) {
        for (int y = 0; y < h; y++) memcpy(dst + (size_t)y * kLarghezza, px + (size_t)y * passo, (size_t)w * 4);
        return;
    }
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XBGR8888, const_cast<uint32_t *>(px), passo * 4);
    SDL_Surface *t = SDL_CreateSurfaceFrom(dw, dh, SDL_PIXELFORMAT_XBGR8888, dst, kLarghezza * 4);
    if (s && t) SDL_BlitSurfaceScaled(s, nullptr, t, nullptr, SDL_SCALEMODE_LINEAR);
    SDL_DestroySurface(s);
    SDL_DestroySurface(t);
}

void Ospitante::fotogramma() {
    if (!d->canale.collegato()) return;
    {
        std::lock_guard lk(d->m_tela);
        d->pronta = d->tela;
        d->nuova = true;
    }
    d->cv_tela.notify_one();
}

void Ospitante::audio(const int16_t *stereo, size_t campioni) {
    if (!d->canale.collegato()) return;
    std::lock_guard lk(d->m_audio);
    if (!d->opus) return;
    SDL_PutAudioStreamData(d->conversione, stereo, (int)(campioni * 4));
    int16_t pcm[kOpus * 2];
    while (SDL_GetAudioStreamAvailable(d->conversione) >= (int)sizeof pcm) {
        SDL_GetAudioStreamData(d->conversione, pcm, sizeof pcm);
        uint8_t b[255];
        const int n = opus_encode(d->opus, pcm, kOpus, b, sizeof b);
        if (n <= 0) continue;
        manda(d->canale, Scrivi().u8(AUDIO).u32(++d->audio_id).u8((uint32_t)d->audio_prima.size())
                             .dati(d->audio_prima.data(), d->audio_prima.size()).dati(b, (size_t)n));
        d->audio_prima.assign(b, b + n);
    }
}

Comandi Ospitante::comandi() {
    std::lock_guard lk(d->m_comandi);
    if (d->coda.empty()) return d->ultimo;
    // La coda assorbe i pacchetti che arrivano a gruppi; se si allunga, gli stati uguali di fila si saltano: sono
    // solo ritardo. Quelli diversi restano, così nessuna pressione va persa.
    while (d->coda.size() > 3 && (d->coda[0] == d->coda[1] || d->coda.size() > 30)) d->coda.pop_front();
    d->ultimo = d->coda.front();
    d->coda.pop_front();
    return d->ultimo;
}

void Ospitante::prova_perdita(int su_mille) { d->canale.prova_perdita = su_mille; }

// -------------------------------------------------------------------------------------------- secondo giocatore

struct Invitato::Dentro {
    Canale canale;
    std::atomic<bool> vivo{false};
    std::thread t;
    Invito inv;
    std::function<void(const int16_t *, size_t)> su_audio;

    mutable std::mutex m;
    Fase fase = Fase::CHIUSA;
    std::string messaggio;
    Ritardo ritardo;
    std::atomic<int> kbit{0};
    std::atomic<uint64_t> immagini{0}, byte_video{0};

    std::mutex m_comandi;
    std::deque<Comandi> stati;
    uint32_t stato_id = 0;

    struct Arrivo {
        std::vector<Byte> pezzi;
        size_t mancano = 0;
        bool completa = false;
        Orologio::time_point visto{}, chiesto{};
    };
    std::map<uint32_t, Arrivo> arrivi;  // immagini non ancora mostrate, anche solo annunciate da una successiva
    uint32_t mostrata = 0, massima = 0;
    bool partito = false;  // ho già avuto un'immagine completa
    Orologio::time_point chiesto_da_capo{};
    vpx_codec_ctx_t dec{};
    bool dec_ok = false;
    std::mutex m_img;
    Byte piani[3];
    bool nuova = false;

    OpusDecoder *opus = nullptr;
    uint32_t audio_id = 0;

    void di(Fase f, const std::string &s) {
        std::lock_guard lk(m);
        fase = f;
        messaggio = s;
    }

    void su_immagine(Leggi &l) {
        const uint32_t id = l.u32(), pezzo = l.u16(), pezzi = l.u16(), completa = l.u8();
        if (!l.ok || !pezzi || pezzo >= pezzi || pezzi > 2000 || id <= mostrata) return;
        const auto ora = Orologio::now();
        if (!partito && !completa) {
            chiedi_da_capo(ora);
            return;
        }
        if (id > massima) {
            if (partito)
                for (uint32_t i = std::max(massima, mostrata) + 1; i < id && id - i < 60; i++) arrivi[i].visto = ora;  // saltate: da chiedere
            massima = id;
        }
        Arrivo &a = arrivi[id];
        if (a.pezzi.empty()) {
            a.pezzi.resize(pezzi);
            a.mancano = pezzi;
            a.completa = completa;
        }
        a.visto = ora;
        if (pezzi != a.pezzi.size() || !a.pezzi[pezzo].empty() || !l.resto()) return;
        a.pezzi[pezzo].assign(l.p, l.fine);
        byte_video += l.resto();
        if (--a.mancano) return;
        // Una completa e intera rende inutili le precedenti; le altre si decodificano solo in ordine.
        if (a.completa) {
            arrivi.erase(arrivi.begin(), arrivi.find(id));
            mostrata = id - 1;
            partito = true;
        }
        while (!arrivi.empty()) {
            auto it = arrivi.begin();
            if (it->first != mostrata + 1 || it->second.pezzi.empty() || it->second.mancano) break;
            decodifica(it->second);
            mostrata = it->first;
            arrivi.erase(it);
        }
    }

    void decodifica(const Arrivo &a) {
        Byte b;
        for (const Byte &p : a.pezzi) b.insert(b.end(), p.begin(), p.end());
        if (vpx_codec_decode(&dec, b.data(), (unsigned)b.size(), nullptr, 0)) {
            partito = false;  // si riparte dalla prossima completa
            return;
        }
        vpx_codec_iter_t it = nullptr;
        while (const vpx_image_t *i = vpx_codec_get_frame(&dec, &it)) {
            if (i->fmt != VPX_IMG_FMT_I420 || i->d_w != (unsigned)kLarghezza || i->d_h != (unsigned)kAltezza) continue;
            std::lock_guard lk(m_img);
            for (int p = 0; p < 3; p++) {
                const int w = p ? kLarghezza / 2 : kLarghezza, h = p ? kAltezza / 2 : kAltezza;
                piani[p].resize((size_t)w * h);
                for (int y = 0; y < h; y++) memcpy(&piani[p][(size_t)y * w], i->planes[p] + (size_t)y * i->stride[p], (size_t)w);
            }
            nuova = true;
            immagini++;
        }
    }

    void chiedi_da_capo(Orologio::time_point ora) {
        if (ora - chiesto_da_capo < milliseconds(300)) return;
        chiesto_da_capo = ora;
        manda(canale, Scrivi().u8(DA_CAPO));
    }

    // Chiede i pezzi che mancano; se ci vuole troppo, un'immagine completa costa meno dell'attesa.
    void recupera(Orologio::time_point ora) {
        if (!partito) {
            chiedi_da_capo(ora);
            return;
        }
        if (arrivi.empty()) return;
        const milliseconds ripeti(std::clamp(ritardo.ultimo.load() + 10, 25, 250));
        Scrivi s;
        s.u8(RICHIESTA);
        for (auto &[id, a] : arrivi) {
            if (s.b.size() > kMaxDati - 100) break;
            // (l'ultima sta ancora arrivando: le si lascia qualche millisecondo)
            if (ora - a.chiesto < ripeti || (id == massima && ora - a.visto < milliseconds(12))) continue;
            if (!a.pezzi.empty() && !a.mancano) continue;
            a.chiesto = ora;
            if (a.pezzi.empty()) s.u32(id).u16(kTutta);
            for (size_t i = 0; i < a.pezzi.size() && s.b.size() < kMaxDati - 6; i++)
                if (a.pezzi[i].empty()) s.u32(id).u16((uint32_t)i);
        }
        if (s.b.size() > 1) manda(canale, s);
        if (arrivi.size() > 30) chiedi_da_capo(ora);
        if (arrivi.size() > 200) arrivi.clear(), partito = false;
    }

    void suona(const uint8_t *p, size_t n) {
        int16_t pcm[kOpus * 2];
        const int r = opus_decode(opus, p, (opus_int32)n, pcm, kOpus, 0);
        if (r > 0 && su_audio) su_audio(pcm, (size_t)r);
    }
    void su_audio_arrivato(Leggi &l) {
        const uint32_t id = l.u32(), n = l.u8();
        if (!l.ok || n > l.resto() || id <= audio_id) return;
        const uint8_t *prima = l.p, *ora = l.p + n;
        const uint32_t persi = audio_id ? id - audio_id - 1 : 0;
        // Il pacchetto prima è ripetuto in questo; i buchi più lunghi li sfuma Opus, oltre 50 ms si salta.
        if (persi > 1 && persi <= 5)
            for (uint32_t i = 1; i < persi; i++) suona(nullptr, 0);
        if (persi && n) suona(prima, n);
        if (l.fine > ora) suona(ora, (size_t)(l.fine - ora));
        audio_id = id;
    }

    void manda_comandi() {
        std::lock_guard lk(m_comandi);
        if (stati.empty()) return;
        Scrivi s;
        s.u8(COMANDI).u32(stato_id).u8((uint32_t)stati.size());
        for (const Comandi &c : stati) s.u32(c.tasti).u16((uint16_t)c.cx).u16((uint16_t)c.cy);
        manda(canale, s);
    }

    void azzera() {
        arrivi.clear();
        mostrata = massima = audio_id = 0;
        partito = false;
        chiesto_da_capo = {};
        ritardo.azzera();
        opus_decoder_ctl(opus, OPUS_RESET_STATE);
        std::lock_guard lk(m_comandi);
        stati.clear();
        stato_id = 0;
    }

    void lavoro() {
        Byte b;
        auto sentito = Orologio::now(), saluto = sentito - seconds(1), ping = saluto, conto = sentito;
        const auto inizio = sentito;
        bool mai = true;
        while (vivo) {
            const Esito e = canale.ricevi(b, 5);
            const auto ora = Orologio::now();
            if (e == Esito::COLLEGATO) {
                azzera();
                mai = false;
                sentito = ora;
                di(Fase::COLLEGATI, "");
                chiedi_da_capo(ora);
            } else if (e == Esito::OCCUPATO) {
                di(Fase::IN_ATTESA, lang::T("Qualcuno sta già giocando: riprovo.", "Someone is already playing: trying again."));
            } else if (e == Esito::VERSIONE) {
                di(Fase::ERRORE, lang::T("Le due versioni di PlanetPort sono diverse: aggiornatele tutte e due.", "The two PlanetPort versions are different: update both."));
                return;
            } else if (e == Esito::DATI) {
                sentito = ora;
                Leggi l(b);
                switch (l.u8()) {
                case IMMAGINE: su_immagine(l); break;
                case AUDIO: su_audio_arrivato(l); break;
                case PING: manda(canale, Scrivi().u8(PONG).u32(l.u32())); break;
                case PONG: ritardo.misura(l.u32()); break;
                case CIAO:
                    di(Fase::CHIUSA, lang::T("L'altro giocatore ha chiuso la partita.", "The other player closed the game."));
                    return;
                }
            }
            if (ora - conto >= seconds(1)) {
                kbit = (int)(byte_video.exchange(0) * 8 / (uint64_t)duration_cast<milliseconds>(ora - conto).count());
                conto = ora;
            }
            if (!canale.collegato()) {
                if (ora - saluto > milliseconds(300)) {
                    saluto = ora;
                    canale.saluta(inv.indirizzi);
                }
                if (mai && ora - inizio > seconds(10)) {
                    std::lock_guard lk(m);
                    if (messaggio.empty())
                        messaggio = lang::T("Ancora nessuna risposta: controlla che la partita dell'altro sia aperta, e il suo firewall e router.", "No answer yet: check that the other player's game is open, and its firewall and router.");
                }
                continue;
            }
            if (ora - sentito > kSilenzio) {
                canale.scollega();
                di(Fase::IN_ATTESA, lang::T("Collegamento perso: riprovo.", "Connection lost: trying again."));
                continue;
            }
            recupera(ora);
            if (ora - ping > milliseconds(500)) {
                ping = ora;
                manda(canale, Scrivi().u8(PING).u32(adesso_ms()));
            }
        }
        for (int i = 0; i < 3; i++) manda(canale, Scrivi().u8(CIAO));  // (uno può perdersi)
    }
};

Invitato::Invitato() : d(std::make_unique<Dentro>()) {}
Invitato::~Invitato() { esci(); }

bool Invitato::entra(const std::string &codice) {
    esci();
    if (!Invito::leggi(codice, d->inv)) {
        d->di(Fase::ERRORE, lang::T("L'invito non è completo: copialo di nuovo.", "The invite is not complete: copy it again."));
        return false;
    }
    std::string e;
    int err = 0;
    if (!d->canale.apri(d->inv.chiave, false, 0, &e)) {
        d->di(Fase::ERRORE, e);
        return false;
    }
    vpx_codec_dec_cfg_t cfg{2, 0, 0};
    d->dec_ok = !vpx_codec_dec_init(&d->dec, vpx_codec_vp8_dx(), &cfg, 0);
    d->opus = opus_decoder_create(48000, 2, &err);
    if (!d->dec_ok || !d->opus) {
        d->di(Fase::ERRORE, lang::T("La lettura del video o del suono non parte.", "The video or audio decoder does not start."));
        return false;
    }
    d->su_audio = su_audio;
    d->di(Fase::IN_ATTESA, "");
    d->vivo = true;
    d->t = std::thread([this] { d->lavoro(); });
    return true;
}

void Invitato::esci() {
    d->vivo = false;
    if (d->t.joinable()) d->t.join();
    d->canale.chiudi();
    if (d->dec_ok) vpx_codec_destroy(&d->dec);
    if (d->opus) opus_decoder_destroy(d->opus);
    d->dec_ok = false;
    d->opus = nullptr;
    std::lock_guard lk(d->m);
    if (d->fase != Fase::ERRORE) d->fase = Fase::CHIUSA;
}

Stato Invitato::stato() const {
    std::lock_guard lk(d->m);
    return {d->fase, d->messaggio, d->ritardo.ultimo, d->kbit, d->immagini};
}

void Invitato::comandi(const Comandi &c) {
    if (!d->canale.collegato()) return;
    {
        std::lock_guard lk(d->m_comandi);
        d->stati.push_back(c);
        if (d->stati.size() > kStati) d->stati.pop_front();
        d->stato_id++;
    }
    d->manda_comandi();
}

bool Invitato::immagine(const std::function<void(const uint8_t *const[3], const int[3])> &f) {
    std::lock_guard lk(d->m_img);
    if (!d->nuova) return false;
    d->nuova = false;
    const uint8_t *const p[3] = {d->piani[0].data(), d->piani[1].data(), d->piani[2].data()};
    const int passi[3] = {kLarghezza, kLarghezza / 2, kLarghezza / 2};
    f(p, passi);
    return true;
}

void Invitato::prova_perdita(int su_mille) { d->canale.prova_perdita = su_mille; }

}  // namespace rete
