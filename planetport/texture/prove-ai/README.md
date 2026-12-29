# Prove in Python dell'upscaling AI

Appunti di lavoro, non fanno parte del gioco. I percorsi `/tmp/ai` e `/tmp/d` sono quelli della macchina di prova.

- `ncnn.py`: legge in PyTorch i modelli ncnn di Real-ESRGAN (non inclusi).
- `up.py`: calcolo di riferimento della rete. Il bordo `P=96` serve a x4plus-anime: con 8 il risultato è sbagliato ai bordi.
- `mix.py`: come si mescola il disegno della rete con quello del gioco. `cmp3.py` e `sheet.py` affiancano i risultati.

## Correzione dei difetti, ora nel motore

`SL=0 IT=1 K2=.12,.35,.5 python mix.py <fotogramma> 1 1 Z6 .15 .35 realesrgan-x4plus-anime`

1. Dopo la mescolanza (`kMix` in `engine/runtime/gpu/vk_texai.cpp`), limitare ogni pixel tra il minimo e il massimo dei 9
   texel vicini del gioco: toglie i contorni neri e attenua le macchioline.
2. In `kBack`, ridare tutta la differenza dove il contrasto dei 9 texel è sotto 0,12 e metà sopra 0,35: le righe sottili
   tornano più regolari.
3. Cambiare il numero di versione in `ai_ask` (`vulkan.cpp`), altrimenti si rileggono i disegni vecchi da `texturecache`.

Aggiunte fatte direttamente nel motore, senza prova in Python: le texture grigie salvate in un formato a colori (ombre,
maschere) hanno la tolleranza delle maschere; nei disegni a colori poco contrastati l'errore pesa di più (fino a 5 volte).

Nel motore il punto 2 vale solo per x4plus-anime; la rete leggera ridà sempre un quarto.
Provata con Kirby nei menu, nella mappa e all'inizio del primo livello (RTX 5070 Ti).
