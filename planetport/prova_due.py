#!/usr/bin/env python3
"""Prova del gioco a distanza senza il gioco: il programma di prova per 3DS dal primo giocatore, PlanetPort Player 2
dal secondo, collegati tra loro su questo computer.

    python3 planetport/prova_due.py [--immagini <cartella>]

Va eseguita dopo prova.py, che traduce e compila il programma. Controlla che il secondo veda la piramide, su sfondo
blu, e che premendo A il primo passi allo sfondo verde.
"""
import argparse
import os
import subprocess
import sys
import tempfile
import time

from prova import BLU, MOTORE, NOME, VERDE, vicino

EXE = '.exe' if os.name == 'nt' else ''


def leggi_bmp(percorso):
    """(larghezza, altezza, funzione (x, y) -> (r, g, b))"""
    with open(percorso, 'rb') as f:
        d = f.read()
    n = lambda p, q=4: int.from_bytes(d[p:p + q], 'little', signed=q == 4)
    inizio, larghezza, altezza, bit = n(10), n(18), n(22), n(28, 2)
    passo, byte = (larghezza * bit // 8 + 3) // 4 * 4, bit // 8

    def punto(x, y):
        riga = altezza - 1 - y if altezza > 0 else y
        p = inizio + riga * passo + x * byte
        return d[p + 2], d[p + 1], d[p]
    return larghezza, abs(altezza), punto


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--immagini', help='cartella nuova in cui lasciare le immagini')
    base = os.path.abspath(a.parse_args().immagini or tempfile.mkdtemp(prefix='planetport-due-'))
    build = os.path.join(MOTORE, 'build-' + NOME)
    pulito = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'GPU_', 'PLANETPORT_'))}
    pulito.update(SDL_VIDEO_DRIVER='dummy' if sys.platform == 'darwin' else 'offscreen', SDL_AUDIO_DRIVER='dummy')
    errori = []
    for nome, tasti, sfondo in (('fermo', '', BLU), ('tasto-a', '1', VERDE)):
        cartella = os.path.join(base, nome)
        os.makedirs(cartella)
        invito = os.path.join(cartella, 'invito.txt')
        primo = subprocess.Popen(
            [os.path.join(build, NOME + EXE), os.path.join(MOTORE, 'data', NOME)], cwd=cartella,
            env=dict(pulito, GPU_BACKEND='sw', PLANETPORT_COOP='1', PLANETPORT_COOP_LOCAL='1', PLANETPORT_COOP_PORT='27399',
                     PLANETPORT_COOP_SHARED='1', PLANETPORT_COOP_INVITE=invito))
        try:
            fine = time.time() + 60
            while not (os.path.exists(invito) and os.path.getsize(invito)):
                if primo.poll() is not None or time.time() > fine:
                    sys.exit('ERRORE: il primo giocatore non apre la partita')
                time.sleep(0.1)
            with open(invito) as f:
                codice = f.read().strip()
            r = subprocess.run([os.path.join(build, 'rete', 'planetport-player2' + EXE), codice], cwd=cartella, timeout=60,
                               env=dict(pulito, PLANETPORT_PROVA_SECONDI='6', PLANETPORT_PROVA_TASTI=tasti),
                               stdout=subprocess.PIPE, text=True)
            print('%s: %s' % (nome, r.stdout.strip()))
        finally:
            primo.kill()
            primo.wait()
        larghezza, altezza, punto = leggi_bmp(os.path.join(cartella, 'secondo.bmp'))
        # Lo schermo superiore prende i tre quarti di sinistra; l'angolo è sfondo, la piramide sta al centro.
        alto = larghezza * 3 // 4 * 240 // 400
        cima = (altezza - alto) // 2
        angolo = punto(20, cima + 20)
        if not vicino(angolo, sfondo, 12):
            errori.append('%s: sfondo %s, atteso %s' % (nome, angolo, sfondo))
        griglia = [punto(x, y) for x in range(0, larghezza * 3 // 4, 8) for y in range(cima + 4, cima + alto - 4, 8)]
        disegnati = sum(not vicino(p, sfondo, 24) for p in griglia) / len(griglia)
        if not 0.04 < disegnati < 0.65:
            errori.append('%s: la piramide copre il %.0f%% dello schermo' % (nome, disegnati * 100))
    print('Immagini: %s' % base)
    if errori:
        sys.exit('ERRORE:\n  ' + '\n  '.join(errori))
    print('PROVA SUPERATA')


if __name__ == '__main__':
    main()
