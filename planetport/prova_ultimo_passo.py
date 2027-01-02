#!/usr/bin/env python3
"""Prova l'avvio da RecompLauncher quando al gioco manca solo il codice, senza nessun gioco.

    python3 planetport/prova_ultimo_passo.py <pacchetto> <prova3ds.3dsx> [--immagini <cartella nuova>]

Il programma deve completare il gioco da solo e partire: dopo un aggiornamento (anche se ha lasciato un file vecchio,
il caso che faceva ricostruire per sempre), con del codice mancante, senza la libreria e mentre --prepare sta già
lavorando. Se la costruzione fallisce deve dire dove è il registro; se manca la copia del gioco, che cosa fare.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time

from prova_preparazione import EXE, LIBRERIA, Banco, controlla, crea_3ds, errori


def parti(b, voce, copia=None):
    """Lancia il programma come fa RecompLauncher con quella voce di recomplauncher.json, senza aspettarlo."""
    argomenti, altro = b.da_recomplauncher(voce, copia)
    if voce == 'start':
        altro.update(RECOMP_FRAMES='30', RECOMP_SHOT='30')
    uscita = open(b.foto(voce + '.txt'), 'wb')
    return subprocess.Popen([os.path.join(b.qui, EXE)] + argomenti, cwd=b.base, env=b.ambiente(**altro), stdout=uscita,
                            stderr=subprocess.STDOUT)


def gioco(b, prima=None):
    """Preme Gioca: (esito, il gioco è partito, che cosa ha scritto)."""
    immagine = b.foto('shot_top_000030.ppm')
    if os.path.exists(immagine):
        os.remove(immagine)
    p = prima or parti(b, 'start')
    try:
        esito = p.wait(timeout=300)
    except subprocess.TimeoutExpired:
        p.kill()
        esito = None
    for _ in range(100 if esito == 0 else 0):  # (su Windows il gioco riavviato può essere un altro processo)
        if os.path.exists(immagine):
            break
        time.sleep(0.2)
    with open(b.foto('start.txt'), encoding='utf-8', errors='replace') as f:
        return esito, os.path.exists(immagine), f.read()


def leva(file):
    for i in range(100):  # (su Windows il gioco avviato prima può essere ancora aperto)
        try:
            return os.remove(file)
        except PermissionError:
            time.sleep(0.2)
    os.remove(file)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('pacchetto')
    a.add_argument('programma')
    a.add_argument('--immagini')
    arg = a.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    base = os.path.abspath(arg.immagini) if arg.immagini else tempfile.mkdtemp(prefix='planetport-')
    os.makedirs(base, exist_ok=True)
    b = Banco(base, arg.pacchetto, 'sw')
    dump = b.foto('Il mio gioco.3ds')
    crea_3ds(arg.programma, dump)
    segno, libreria = os.path.join(b.gioco, 'gioco.txt'), os.path.join(b.gioco, LIBRERIA)
    attrezzi = os.path.join(b.qui, 'preparazione')
    with open(os.path.join(attrezzi, 'versione.txt')) as f:
        versione = f.read().strip()

    def vecchio():
        with open(segno, 'w') as f:
            f.write('versione vecchia\n')

    def completo():
        return os.path.exists(segno) and open(segno).read().strip() == versione

    print("L'ultimo passo, da RecompLauncher:")
    controlla(b.prepara(dump)[0] == 0 and completo(), 'la preparazione dal dump')

    vecchio()
    esito, partito, testo = gioco(b)
    controlla(esito == 0 and partito and completo(), 'dopo un aggiornamento completa da solo e parte')

    with open(os.path.join(attrezzi, 'tools', 'recomp', 'rimasto.py'), 'w') as f:
        f.write('# un file di una versione di prima\n')
    vecchio()
    esito, partito, testo = gioco(b)
    controlla(esito == 0 and partito and completo(), 'con un file vecchio rimasto, segna la versione del pacchetto')
    data = os.path.getmtime(libreria)
    esito, partito, testo = gioco(b)
    controlla(esito == 0 and partito and os.path.getmtime(libreria) == data, 'e la volta dopo non ricostruisce')

    mancanti = os.path.join(b.dati, 'missing_functions.txt')
    with open(mancanti, 'w') as f:
        f.write('0x00100004\n')
    esito, partito, testo = gioco(b)
    controlla(esito == 0 and partito and not os.path.exists(mancanti), 'con del codice mancante lo aggiunge e parte')

    leva(libreria)
    esito, partito, testo = gioco(b)
    controlla(esito == 0 and partito and os.path.exists(libreria), 'senza la libreria la rifà e parte')

    vecchio()
    altro = parti(b, 'prepare', dump)
    time.sleep(0.5)
    os.remove(b.foto('shot_top_000030.ppm'))
    esito, partito, testo = gioco(b, parti(b, 'start'))
    controlla(altro.wait(timeout=300) == 0 and esito == 0 and partito and completo(), 'Gioca mentre --prepare lavora: uno aspetta l\'altro')

    collega = os.path.join(attrezzi, 'collega.c')
    shutil.copy(collega, collega + '.buono')
    with open(collega, 'w') as f:
        f.write('questo non si compila\n')
    vecchio()
    esito, partito, testo = gioco(b)
    controlla(esito == 0 and not partito and not os.path.exists(segno) and 'game-preparazione.txt' in testo,
              'se la costruzione fallisce dice dove è il registro')
    os.replace(collega + '.buono', collega)
    esito, partito, testo = gioco(b)
    controlla(esito == 0 and partito and completo(), 'e al Gioca dopo riprende')

    os.remove(os.path.join(b.gioco, 'exheader.bin'))
    esito, partito, testo = gioco(b)
    controlla(esito == 1 and not partito and not os.path.exists(segno) and 'scegli di nuovo' in testo,
              'senza la copia del gioco dice che cosa fare')

    print('Immagini: %s' % base)
    if errori:
        print(testo[-2000:])
        print(b.registro()[-2000:])
        sys.exit('ERRORE:\n  ' + '\n  '.join(errori))
    print('PROVA SUPERATA')


if __name__ == '__main__':
    main()
