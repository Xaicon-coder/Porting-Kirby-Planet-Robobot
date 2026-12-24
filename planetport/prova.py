#!/usr/bin/env python3
"""Prova di PlanetPort senza il gioco: ricompila il programma di prova per 3DS e controlla che cosa mostra.

    python3 planetport/prova.py <prova3ds.3dsx> [--gpu sw|vulkan|metal] [--immagini <cartella>]

Controlla lo sfondo blu, la piramide disegnata e in movimento, il tasto A (sfondo verde) e che due esecuzioni
diano le stesse immagini, byte per byte.

    python3 planetport/prova.py --controlla <cartella 1> <cartella 2>

controlla le immagini di due esecuzioni fatte altrove (planetport/prova_android.sh).
"""
import argparse
import os
import subprocess
import sys
import tempfile

RADICE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MOTORE = os.path.join(RADICE, 'engine')
NOME = 'prova3ds'
BLU, VERDE = (0x20, 0x40, 0xA0), (0x20, 0xA0, 0x40)


def leggi_ppm(percorso):
    with open(percorso, 'rb') as f:
        dati = f.read()
    tipo, larghezza, altezza, massimo = dati.split(maxsplit=4)[:4]
    if tipo != b'P6' or massimo != b'255':
        raise ValueError('%s: non è un PPM a 8 bit' % percorso)
    larghezza, altezza = int(larghezza), int(altezza)
    return larghezza, altezza, dati[-larghezza * altezza * 3:]


def vicino(a, b, tolleranza=3):
    return all(abs(x - y) <= tolleranza for x, y in zip(a, b))


def salvataggi_separati(programma, dati, cartella):
    """La storia difficile ha una cartella dei salvataggi sua, e l'originale non la crea."""
    ambiente = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'GPU_'))}
    ambiente.update(SDL_VIDEO_DRIVER='dummy' if sys.platform == 'darwin' else 'offscreen', SDL_AUDIO_DRIVER='dummy',
                    RECOMP_DETERMINISTIC='1', RECOMP_FRAMES='10', GPU_BACKEND='sw')
    trovate = {}
    for storia in ('original', 'hard'):
        qui = os.path.join(cartella, storia)
        os.makedirs(qui)
        subprocess.run([programma, dati], cwd=qui, env=dict(ambiente, RECOMP_STORY=storia), check=True, timeout=240,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        trovate[storia] = any('story-hard' in cartelle for _, cartelle, _ in os.walk(qui))
    return trovate == {'original': False, 'hard': True}


def esegui(programma, dati, cartella, gpu):
    ambiente = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'GPU_'))}
    ambiente.update(SDL_VIDEO_DRIVER='dummy' if sys.platform == 'darwin' else 'offscreen', SDL_AUDIO_DRIVER='dummy',
                    RECOMP_DETERMINISTIC='1', RECOMP_FRAMES='180', RECOMP_SHOT='60', RECOMP_INPUT='150:A:60')
    if gpu:
        ambiente['GPU_BACKEND'] = gpu
    os.makedirs(cartella)
    r = subprocess.run([programma, dati], cwd=cartella, env=ambiente, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=240, text=True, errors='replace')
    print(r.stdout)
    if r.returncode:
        sys.exit('ERRORE: il programma è uscito con codice %d' % r.returncode)
    if '[lazy]' in r.stdout:
        sys.exit('ERRORE: il traduttore non ha trovato una parte del codice')
    if gpu and gpu != 'sw' and gpu not in r.stdout.lower():
        sys.exit('ERRORE: la grafica %s non è stata usata' % gpu)
    return leggi(cartella)


def leggi(cartella):
    immagini = {}
    for n in (60, 120, 180):
        percorso = os.path.join(cartella, 'shot_top_%06d.ppm' % n)
        immagini[n] = leggi_ppm(percorso)
    return immagini


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('programma', nargs='?')
    a.add_argument('--controlla', nargs=2, metavar='CARTELLA')
    a.add_argument('--gpu', choices=('sw', 'vulkan', 'metal'))
    a.add_argument('--immagini', help='cartella nuova in cui lasciare immagini e salvataggi')
    arg = a.parse_args()
    if arg.controlla:
        base = os.path.dirname(os.path.abspath(arg.controlla[0]))
        prima, seconda = (leggi(c) for c in arg.controlla)
    elif arg.programma:
        subprocess.run([sys.executable, os.path.join(MOTORE, 'tools', 'port.py'), os.path.abspath(arg.programma), NOME,
                        '--force'], check=True)
        eseguibile = os.path.join(MOTORE, 'build-' + NOME, NOME + ('.exe' if os.name == 'nt' else ''))
        dati = os.path.join(MOTORE, 'data', NOME)
        base = os.path.abspath(arg.immagini) if arg.immagini else tempfile.mkdtemp(prefix='planetport-')
        prima = esegui(eseguibile, dati, os.path.join(base, '1'), arg.gpu)
        seconda = esegui(eseguibile, dati, os.path.join(base, '2'), arg.gpu)
    else:
        a.error('manca il programma')

    errori = []
    for n, sfondo in ((60, BLU), (120, BLU), (180, VERDE)):
        larghezza, altezza, pixel = prima[n]
        punti = [tuple(pixel[i:i + 3]) for i in range(0, len(pixel), 3)]
        if (larghezza, altezza) != (400, 240):
            errori.append('immagine %d: misura %dx%d' % (n, larghezza, altezza))
        if not vicino(punti[0], sfondo):
            errori.append('immagine %d: sfondo %s, atteso %s' % (n, punti[0], sfondo))
        disegnati = sum(not vicino(p, sfondo) for p in punti)
        if not 4000 < disegnati < 60000:
            errori.append('immagine %d: la piramide copre %d pixel' % (n, disegnati))
        if prima[n] != seconda[n]:
            errori.append('immagine %d: due esecuzioni danno immagini diverse' % n)
    if prima[60] == prima[120]:
        errori.append('la piramide non si muove')
    if arg.programma and not salvataggi_separati(eseguibile, dati, os.path.join(base, 'storie')):
        errori.append('le due storie non hanno salvataggi separati')
    print('Immagini: %s' % base)
    if errori:
        sys.exit('ERRORE:\n  ' + '\n  '.join(errori))
    print('PROVA SUPERATA')


if __name__ == '__main__':
    main()
