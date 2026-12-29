"""Scrive i pesi di una rete di Real-ESRGAN (BSD-3-Clause) dove li legge il motore (runtime/gpu/vk_texai.cpp).

python importa.py <cartella>/realesr-animevideov3-x4 ../../engine/third_party/realesrgan/animevideov3_x4.bin
python importa.py <cartella>/realesrgan-x4plus-anime ../../engine/third_party/realesrgan/x4plus_anime.bin

Legge i file .param e .bin della versione ncnn. Scrive numeri a mezza precisione, uno di fila all'altro nell'ordine degli
strati: pesi (uscita, ingresso, riga, colonna), poi le costanti e, se ci sono, le pendenze delle PReLU.
"""

import sys, numpy as np

base, uscita = sys.argv[1:3]
dati = open(base + '.bin', 'rb').read()
at = 0


def prendi(n, tipo):
    global at
    v = np.frombuffer(dati, tipo, n, at)
    at += (v.nbytes + 3) // 4 * 4
    return v.astype('<f2')


pezzi = []
for riga in open(base + '.param').read().split('\n')[2:]:
    c = riga.split()
    if not c:
        continue
    p = dict(x.split('=') for x in c[4 + int(c[2]) + int(c[3]):])
    if c[0] == 'Convolution':
        segno = int.from_bytes(dati[at:at + 4], 'little')
        at += 4
        pezzi.append(prendi(int(p['6']), '<f2' if segno == 0x01306B47 else '<f4'))
        pezzi.append(prendi(int(p['0']), '<f4'))
    elif c[0] == 'PReLU':
        pezzi.append(prendi(int(p['0']), '<f4'))
assert at == len(dati)
tutto = np.concatenate(pezzi)
tutto.tofile(uscita)
print(tutto.size, 'pesi')
