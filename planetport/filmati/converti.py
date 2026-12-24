#!/usr/bin/env python3
"""Converte in Full HD i filmati del gioco, sul computer di chi lo possiede e dai file estratti dal suo dump.

    python3 planetport/filmati/converti.py <cartella del gioco> --realesrgan <realesrgan-ncnn-vulkan> [--ffmpeg <ffmpeg>]
                                           [--gpu 0] [--solo-impronte]

La cartella del gioco è quella creata da tools/extract.py (engine/data/<nome>): i filmati sono in romfs/mov/*.moflex.
Il risultato va in <cartella del gioco>/filmati-hd, dove il gioco lo trova da solo. Non va distribuito: è il filmato
del gioco. Servono circa 10 GB liberi durante la conversione.

Ogni fotogramma viene ingrandito 4 volte con Real-ESRGAN (https://github.com/xinntao/Real-ESRGAN, modello
realesr-animevideov3) e mescolato a metà con un ingrandimento Lanczos: contorni puliti, trame fedeli all'originale.
--solo-impronte crea solo gli indici, per filmati .mp4 già convertiti.
"""
import argparse
import glob
import os
import shutil
import subprocess
import sys
import tempfile

COLONNE, RIGHE = 20, 12
SINISTRO = "select='not(mod(n,2))',transpose=2"  # il filmato alterna i due occhi, ruotati di 90 gradi


def impronte(ffmpeg, sorgente, uscita, filtro=SINISTRO):
    """Luminosità media di 20x12 riquadri per ogni fotogramma: con queste il gioco sa a che punto è (filmati_hd.cpp)."""
    r = subprocess.run([ffmpeg, '-v', 'error', '-i', sorgente, '-vf', filtro + ',format=rgb24,scale=%d:%d:flags=area' % (COLONNE, RIGHE),
                        '-fps_mode', 'passthrough', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE, check=True).stdout
    luci = bytes((77 * r[i] + 150 * r[i + 1] + 29 * r[i + 2]) >> 8 for i in range(0, len(r), 3))
    with open(uscita, 'wb') as f:
        f.write(b'PPF1' + bytes([COLONNE, RIGHE, 0, 0]) + luci)
    return len(luci) // (COLONNE * RIGHE)


def converti(arg, sorgente, video):
    with tempfile.TemporaryDirectory(dir=os.path.dirname(video)) as t:
        piccoli, grandi = os.path.join(t, 'piccoli'), os.path.join(t, 'grandi')
        os.makedirs(piccoli)
        os.makedirs(grandi)
        subprocess.run([arg.ffmpeg, '-v', 'error', '-i', sorgente, '-vf', SINISTRO, '-fps_mode', 'passthrough',
                        os.path.join(piccoli, '%05d.png')], check=True)
        subprocess.run([arg.realesrgan, '-i', piccoli, '-o', grandi, '-n', 'realesr-animevideov3', '-s', '4', '-g', str(arg.gpu),
                        '-f', 'png'], check=True)
        if len(os.listdir(grandi)) != len(os.listdir(piccoli)):
            sys.exit('ERRORE: Real-ESRGAN non ha convertito tutti i fotogrammi')
        scala = 'scale=1800:1080:flags=lanczos,format=gbrp'
        subprocess.run([arg.ffmpeg, '-v', 'error', '-y', '-framerate', '30', '-i', os.path.join(piccoli, '%05d.png'),
                        '-framerate', '30', '-i', os.path.join(grandi, '%05d.png'), '-filter_complex',
                        '[0]%s[l];[1]%s[a];[l][a]blend=all_mode=average,scale=out_color_matrix=bt709:out_range=tv,format=yuv420p[v]'
                        % (scala, scala), '-map', '[v]', '-an', '-c:v', 'libx264', '-preset', 'medium', '-crf', '17', '-g', '30',
                        '-keyint_min', '30', '-sc_threshold', '0', '-colorspace', 'bt709', '-color_primaries', 'bt709',
                        '-color_trc', 'bt709', '-color_range', 'tv', '-movflags', '+faststart', video], check=True)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('gioco')
    a.add_argument('--realesrgan')
    a.add_argument('--ffmpeg', default='ffmpeg')
    a.add_argument('--gpu', type=int, default=0)
    a.add_argument('--solo-impronte', action='store_true')
    arg = a.parse_args()
    filmati = sorted(glob.glob(os.path.join(arg.gioco, 'romfs', 'mov', '*.moflex')))
    if not filmati:
        sys.exit('ERRORE: nessun filmato in %s' % os.path.join(arg.gioco, 'romfs', 'mov'))
    if not arg.solo_impronte and not (arg.realesrgan and shutil.which(arg.realesrgan)):
        sys.exit('ERRORE: serve il programma realesrgan-ncnn-vulkan (--realesrgan)')
    dove = os.path.join(os.path.abspath(arg.gioco), 'filmati-hd')
    os.makedirs(dove, exist_ok=True)
    for f in filmati:
        base = os.path.join(dove, os.path.splitext(os.path.basename(f))[0])
        print('%s: %d fotogrammi' % (os.path.basename(f), impronte(arg.ffmpeg, f, base + '.impronte')), flush=True)
        if not arg.solo_impronte:
            converti(arg, f, base + '.mp4')
    print('Fatto: %s' % dove)


if __name__ == '__main__':
    main()
