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
import re
import subprocess
import sys
import tempfile

RADICE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MOTORE = os.path.join(RADICE, 'engine')
NOME = 'prova3ds'
TITOLO = '000400000fa15000'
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


def esegui(programma, dati, cartella, gpu, **altro):
    ambiente = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'GPU_'))}
    ambiente.update(SDL_VIDEO_DRIVER='dummy' if sys.platform == 'darwin' else 'offscreen', SDL_AUDIO_DRIVER='dummy',
                    RECOMP_DETERMINISTIC='1', RECOMP_FRAMES='180', RECOMP_SHOT='60', RECOMP_INPUT='150:A:60')
    ambiente.update(altro)
    if gpu:
        ambiente['GPU_BACKEND'] = gpu
    os.makedirs(cartella, exist_ok=True)
    r = subprocess.run([programma, dati], cwd=cartella, env=ambiente, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=240, text=True, errors='replace')
    print(r.stdout)
    with open(os.path.join(cartella, 'registro.txt'), 'w', encoding='utf-8') as f:
        f.write(r.stdout)
    if r.returncode:
        sys.exit('ERRORE: il programma è uscito con codice %d' % r.returncode)
    if '[lazy]' in r.stdout:
        sys.exit('ERRORE: il traduttore non ha trovato una parte del codice')
    memoria = re.search(r'\[memory\] at most (\d+) MB committed, (\d+) MB in RAM', r.stdout)
    if not memoria:
        sys.exit('ERRORE: il programma non dice quanta memoria ha usato')
    if int(memoria[1]) > 1500:  # (con la grafica del processore: senza i driver della scheda video)
        sys.exit('ERRORE: il programma impegna %s MB di memoria' % memoria[1])
    if gpu and gpu != 'sw' and gpu not in r.stdout.lower():
        sys.exit('ERRORE: la grafica %s non è stata usata' % gpu)
    return leggi(cartella, int(ambiente['RECOMP_FRAMES']))


def prova_schermi(programma, dati, base, errori):
    """Con i due schermi in vista quello superiore resta in alto, anche premendo Tab; con uno solo Tab li scambia."""
    # (gli schermi invertiti da una versione vecchia tornano diritti una volta; quelli scelti dopo restano)
    vecchie, nuove = 'item_stacks=0\n', 'item_stacks=0\nlayout_kept=1\n'
    for i, (prima, dopo, altre) in enumerate(((0, 0, ''), (1, 4, nuove), (5, 0, vecchie), (5, 5, nuove))):
        c = os.path.join(base, 'schermi-%d' % i)
        comandi, opzioni = os.path.join(c, 'comandi.txt'), os.path.join(c, 'save', TITOLO, 'settings.ini')
        os.makedirs(os.path.dirname(opzioni))
        with open(comandi, 'w', newline='\n') as f:
            f.write('KEY F11\nKEY Tab\n')  # (F11 fa scrivere le impostazioni)
        if prima:  # (0 è quella di chi non ha ancora impostazioni)
            with open(opzioni, 'w') as f:
                f.write('layout=%d\n%s' % (prima, altre))
        esegui(programma, dati, c, 'sw', RECOMP_LIVE=comandi)
        with open(opzioni) as f:
            righe = f.read().split()
        if 'fullscreen=1' not in righe or 'layout=%d' % dopo not in righe:
            errori.append('Tab con la disposizione %d (' % prima + ' '.join(altre.split()) + '): attesa %d, impostazioni %s' % (dopo, righe[:12]))


def leggi(cartella, fotogrammi=180):
    immagini = {}
    for n in range(60, fotogrammi + 1, 60):
        percorso = os.path.join(cartella, 'shot_top_%06d.ppm' % n)
        immagini[n] = leggi_ppm(percorso)
    return immagini


def distanza(a, b):
    return sum(abs(x - y) for x, y in zip(a, b))


def grigi(immagine, x0, x1):
    """Quanti pixel del segno sono a metà tra bianco e nero: pochi se i contorni sono netti."""
    larghezza, altezza, pixel = immagine
    s = altezza // 240
    return sum(60 < pixel[3 * (y * larghezza + x)] < 195
               for y in range((240 - 72) * s, (240 - 8) * s) for x in range(x0 * s, x1 * s))


def errore_segno(immagine):
    """Distanza media tra il segno disegnato e la sua forma vera (tratto() in prova3ds/source/main.c), 0-255."""
    larghezza, altezza, pixel = immagine
    s = altezza // 240
    def tratto(x, y):
        r, d = (x - 32) ** 2 + (y - 32) ** 2, x - y
        return 24 ** 2 < r < 27 ** 2 or 13 ** 2 < r < 15 ** 2 or (r < 24 ** 2 and abs(d) < 1.5)
    errori = []
    for verso in (1, -1):  # (la barra obliqua, nei due versi possibili)
        e = 0
        for y in range(64 * s):
            for x in range(64 * s):
                a, b = (x + 0.5) / s, (y + 0.5) / s
                vero = 255 * tratto(a, b if verso > 0 else 64 - b)
                e += (pixel[3 * (((240 - 72) * s + y) * larghezza + 8 * s + x)] - vero) ** 2
        errori.append((e / (64 * s) ** 2) ** 0.5)
    return min(errori)


def prova_vulkan(programma, dati, base, errori):
    """Immagini intermedie dei 120 fotogrammi, upscaling delle texture e schermo inferiore."""
    c = os.path.join(base, '120')
    doppia = esegui(programma, dati, c, 'vulkan', RECOMP_FPS120='1', RECOMP_SHOT='1', RECOMP_FRAMES='60', GPU_SCALE='1', GPU_TEX_FILTER='0')
    normale = esegui(programma, dati, os.path.join(base, '60'), 'vulkan', RECOMP_SHOT='1', RECOMP_FRAMES='60', GPU_SCALE='1', GPU_TEX_FILTER='0')
    if doppia != normale:
        errori.append("a 120 fotogrammi le immagini del gioco cambiano")
    a, meta, b = (leggi_ppm(os.path.join(c, n))[2] for n in
                  ('shot_top_hires_000059.ppm', 'shot_top_halfway_000060.ppm', 'shot_top_hires_000060.ppm'))
    if not 0.3 < distanza(a, meta) / max(1, distanza(a, b)) < 0.7:
        errori.append("l'immagine intermedia non sta a metà: %d su %d" % (distanza(a, meta), distanza(a, b)))
    c = os.path.join(base, '4k')
    esegui(programma, dati, c, 'vulkan', RECOMP_FRAMES='60', GPU_SCALE='9', GPU_MSAA='1', GPU_TEX_FILTER='0')
    if leggi_ppm(os.path.join(c, 'shot_top_hires_000060.ppm'))[:2] != (3600, 2160):
        errori.append('lo schermo sopra non arriva a 4K')
    netti, forma = {}, {}
    for filtro in ('0', '1', '2'):
        c = os.path.join(base, 'texture-' + filtro)
        esegui(programma, dati, c, 'vulkan', RECOMP_FRAMES='60', GPU_SCALE='4', GPU_MSAA='1', GPU_TEX_FILTER=filtro)
        sopra, sotto = (leggi_ppm(os.path.join(c, 'shot_%s_hires_000060.ppm' % n)) for n in ('top', 'bottom'))
        if sopra[:2] != (1600, 960) or sotto[:2] != (1280, 960):
            errori.append('i due schermi non hanno la stessa risoluzione: %s, %s' % (sopra[:2], sotto[:2]))
        netti[filtro] = grigi(sopra, 8, 72)
        forma[filtro] = errore_segno(sopra)
    # le reti dell'upscaling AI: che partano, e che la partita vada avanti mentre lavorano
    for rete, nome in (('strong', 'x4plus-anime'), ('light', 'animevideov3')):
        c = os.path.join(base, 'ai-' + rete)
        esegui(programma, dati, c, 'vulkan', RECOMP_FRAMES='60', GPU_SCALE='4', GPU_MSAA='1', GPU_TEX_FILTER='3',
               GPU_TF_AI='1', GPU_TF_AI_NET=rete)
        if 'image network %s ready' % nome not in open(os.path.join(c, 'registro.txt'), encoding='utf-8').read():
            errori.append("l'upscaling AI (%s) non parte" % nome)
    print('Pixel sfumati nel segno: %d, con upscaling %d' % (netti['0'], max(netti['1'], netti['2'])))
    if max(netti['1'], netti['2']) * 2 > netti['0']:
        errori.append("l'upscaling non rende netti i contorni")
    print('Errore sulla forma del segno: ' + ', '.join('filtro %s %.1f' % v for v in forma.items()))
    if forma['2'] > 20:
        errori.append("l'upscaling cambia la forma del segno: errore %.1f" % forma['2'])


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
    if arg.programma:
        prova_schermi(eseguibile, dati, base, errori)
    if arg.gpu == 'vulkan':
        prova_vulkan(eseguibile, dati, base, errori)
    print('Immagini: %s' % base)
    if errori:
        sys.exit('ERRORE:\n  ' + '\n  '.join(errori))
    print('PROVA SUPERATA')


if __name__ == '__main__':
    main()
