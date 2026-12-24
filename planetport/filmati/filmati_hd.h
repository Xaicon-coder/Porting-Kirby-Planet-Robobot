// I filmati del gioco in Full HD: al posto della texture 240x400 di un fotogramma, lo stesso fotogramma di una copia
// convertita dal giocatore, sul suo computer e dal suo dump (converti.py). Le copie stanno nella cartella filmati-hd
// accanto ai file del gioco e non vengono mai distribuite; senza, i filmati restano quelli originali.
//
// Il gioco continua a decodificare il suo filmato, che dà il tempo e l'audio: ogni suo fotogramma viene riconosciuto
// dalle luminosità medie di 20x12 riquadri, e un ffmpeg in un processo a parte legge la copia un po' in anticipo.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace filmati {

// la texture del gioco (256x512, righe dal basso, come la decodifica il motore) e quella che la sostituisce
constexpr int kLarga = 256, kAlta = 512;
constexpr int kLargaHd = 1152, kAltaHd = 2304;
using Immagine = std::shared_ptr<const std::vector<uint32_t>>;  // RGBA, kLargaHd x kAltaHd, righe dal basso

void apri(const std::string &cartella);  // legge gli indici; senza file non succede niente
bool pronti();                           // c'è almeno un filmato convertito e un ffmpeg per leggerlo
Immagine fotogramma(const uint32_t *texture);  // vuota: non è un filmato conosciuto, o non è ancora pronto

}  // namespace filmati
