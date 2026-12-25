#!/usr/bin/env python3
"""Prova i filmati in Full HD con un filmato finto, generato da ffmpeg: python3 planetport/filmati/prova_filmati.py

Servono ffmpeg con libx264, clang++ e SDL 3. Non serve nessun file del gioco.
"""
import os
import re
import subprocess
import sys
import tempfile

QUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, QUI)
from converti import impronte  # noqa: E402


def ffmpeg(*argomenti):
    subprocess.run(['ffmpeg', '-v', 'error', '-y', *argomenti], check=True)


def main():
    with tempfile.TemporaryDirectory(prefix='planetport-') as t:
        hd = os.path.join(t, 'filmati-hd')
        os.makedirs(hd)
        programma, piccolo, crudo = (os.path.join(t, n) for n in ('prova', 'piccolo.mkv', 'crudo.rgb'))
        flag = subprocess.run(['pkg-config', '--cflags', '--libs', 'sdl3'], stdout=subprocess.PIPE, text=True, check=True).stdout.split()
        subprocess.run(['clang++', '-std=c++20', '-O2', '-Wall', '-I' + QUI, os.path.join(QUI, 'prova_filmati.cpp'),
                        os.path.join(QUI, 'filmati_hd.cpp'), *flag, '-o', programma], check=True)
        # 5 secondi: il filmato "del gioco" ruotato e un po' diverso nei colori, e la sua copia in Full HD
        ffmpeg('-f', 'lavfi', '-i', 'testsrc2=size=1800x1080:rate=30:duration=5', '-c:v', 'libx264', '-preset', 'veryfast', '-g', '30',
               '-vf', 'scale=out_color_matrix=bt709:out_range=tv,format=yuv420p', '-colorspace', 'bt709', '-color_range', 'tv',
               os.path.join(hd, 'prova.mp4'))
        ffmpeg('-i', os.path.join(hd, 'prova.mp4'), '-vf', 'scale=400:240:flags=area:in_color_matrix=bt709,format=rgb24', '-c:v', 'ffv1', piccolo)
        ffmpeg('-i', piccolo, '-vf', 'transpose=1,format=rgb24,eq=brightness=0.004', '-pix_fmt', 'rgb24', '-f', 'rawvideo', crudo)
        fotogrammi = impronte('ffmpeg', piccolo, os.path.join(hd, 'prova.impronte'), 'null')
        errori = []
        if fotogrammi != 150:
            errori.append('impronte: %d fotogrammi su 150' % fotogrammi)
        for primo, attesi in ((0, 120), (60, 60)):  # dall'inizio, e da metà filmato
            r = subprocess.run([programma, hd, crudo, str(primo), '33'], stdout=subprocess.PIPE, text=True, check=True).stdout.split()
            print('dal fotogramma %d: %s mostrati, %s in Full HD, differenza massima %s' % (primo, *r[:3]))
            if int(r[1]) < attesi or float(r[2]) > 12:
                errori.append('dal fotogramma %d i fotogrammi in Full HD non sono quelli giusti' % primo)
        # una pausa a metà: ffmpeg si chiude da sé, e alla ripresa i fotogrammi tornano in Full HD
        with subprocess.Popen([programma, hd, crudo, '0', '33', '60'], stdout=subprocess.PIPE, text=True) as p:
            p.stdout.readline()
            aperti = [s for s in subprocess.run(['ps', '-o', 'stat=', '--ppid', str(p.pid)], stdout=subprocess.PIPE, text=True)
                      .stdout.split() if not s.startswith('Z')]
            r = p.stdout.readline().split()
        print('con una pausa: %d ffmpeg aperti, %s fotogrammi su 90 in Full HD dopo, differenza massima %s' % (len(aperti), r[3], r[2]))
        # (quanti, dipende dal computer: conta che tornino)
        if aperti or int(r[3]) < 20 or float(r[2]) > 12:
            errori.append('la pausa del filmato')
        # una scena quasi ferma: il fotogramma atteso somiglia un poco meno (50 livelli in tutto) di uno più avanti, e deve vincere
        file = os.path.join(hd, 'prova.impronte')
        with open(file, 'rb') as f:
            dati = bytearray(f.read())
        celle, giusto, sosia = 240, 8 + 60 * 240, 8 + 80 * 240
        dati[sosia:sosia + celle] = dati[giusto:giusto + celle]
        for i in range(giusto, giusto + 100, 10):
            dati[i] += 5 if dati[i] < 128 else -5
        with open(file, 'wb') as f:
            f.write(dati)
        registro = subprocess.run([programma, hd, crudo, '0', '10'], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True,
                                  check=True, env=dict(os.environ, PLANETPORT_FILMATI_LOG='1')).stderr
        visti = [int(n) for n in re.findall(r'filmato 0 fotogramma (\d+)', registro)]
        print('con un sosia: al fotogramma 60 riconosciuto il %d' % visti[60])
        if visti[60] != 60:
            errori.append('un fotogramma quasi uguale prende il posto di quello atteso')
        if errori:
            sys.exit('ERRORE:\n  ' + '\n  '.join(errori))
        print('PROVA SUPERATA')


if __name__ == '__main__':
    main()
