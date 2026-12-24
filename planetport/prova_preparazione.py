#!/usr/bin/env python3
"""Prova la preparazione guidata come la vede chi gioca, senza nessun gioco.

    python3 planetport/prova_preparazione.py <pacchetto> <prova3ds.3dsx> [--immagini <cartella nuova>] [--gpu sw|vulkan]

Copia il pacchetto in una cartella con spazi e lettere accentate, mette il nostro programma di prova in un file .3ds con
il titolo di Robobot e lo trascina sulla finestra del launcher. Controlla che il programma parta, che gli errori siano
spiegati, che una preparazione interrotta riprenda, che un aggiornamento rifaccia solo la libreria e che il codice
mancante venga aggiunto.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time

from prova import BLU, MOTORE, leggi_ppm, vicino

TITOLO = 0x0004000000183600
EXE = 'PlanetPort' + ('.exe' if os.name == 'nt' else '')
LIBRERIA = 'gioco' + ('.dll' if os.name == 'nt' else '.so')
MU = 0x200
errori = []


def controlla(vero, cosa):
    print(('  ok      ' if vero else '  ERRORE  ') + cosa, flush=True)
    if not vero:
        errori.append(cosa)


def crea_3ds(programma, uscita, titolo=TITOLO):
    """Un .3ds decifrato (NCSD con un NCCH) dal programma .3dsx, con un RomFS vuoto di 8 MB."""
    with tempfile.TemporaryDirectory() as t:
        subprocess.run([sys.executable, os.path.join(MOTORE, 'tools', 'extract.py'), programma, t, '--no-unpack'], check=True,
                       stdout=subprocess.DEVNULL)
        with open(os.path.join(t, 'code.bin'), 'rb') as f:
            codice = f.read()
        with open(os.path.join(t, 'exheader.bin'), 'rb') as f:
            exheader = bytearray(f.read())
    struct.pack_into('<Q', exheader, 0x1C8, titolo)
    struct.pack_into('<Q', exheader, 0x200, titolo)
    pari = lambda b: b + bytes(-len(b) % MU)
    exefs = bytearray(0x200)
    exefs[:16] = struct.pack('<8sII', b'.code', 0, len(codice))
    exefs = pari(bytes(exefs) + codice)
    # RomFS: intestazione IVFC, poi il livello 3 con la sola cartella principale
    livello3 = struct.pack('<10I', 0x28, 0x28, 4, 0x2C, 0x18, 0x44, 4, 0x48, 0, 0x48) + b'\xff' * 4 + \
        struct.pack('<6I', 0, *[0xFFFFFFFF] * 4, 0) + b'\xff' * 4 + bytes(8 << 20)
    ivfc = bytearray(0x1000)
    ivfc[:12] = struct.pack('<4sII', b'IVFC', 0x10000, 0)
    struct.pack_into('<QI', ivfc, 0x44, len(livello3), 12)
    romfs = pari(bytes(ivfc) + livello3)
    o_exefs, o_romfs = 0x200 + 0x800, 0x200 + 0x800 + len(exefs)
    ncch = bytearray(0x200)
    ncch[0x100:0x104] = b'NCCH'
    struct.pack_into('<I', ncch, 0x104, (o_romfs + len(romfs)) // MU)
    struct.pack_into('<Q', ncch, 0x118, titolo)
    ncch[0x150:0x15A] = b'CTR-P-PROV'
    struct.pack_into('<I', ncch, 0x180, 0x400)
    ncch[0x18F] = 4  # non cifrato
    struct.pack_into('<II', ncch, 0x1A0, o_exefs // MU, len(exefs) // MU)
    struct.pack_into('<II', ncch, 0x1B0, o_romfs // MU, len(romfs) // MU)
    ncsd = bytearray(0x4000)
    ncsd[0x100:0x104] = b'NCSD'
    struct.pack_into('<II', ncsd, 0x120, 0x4000 // MU, (o_romfs + len(romfs)) // MU)
    with open(uscita, 'wb') as f:
        f.write(bytes(ncsd) + bytes(ncch) + bytes(exheader) + exefs + romfs)


class Banco:
    def __init__(self, base, pacchetto, gpu):
        self.base, self.gpu = base, gpu
        self.qui = os.path.join(base, 'Nicolò e i giochi', 'PlanetPort')
        shutil.copytree(pacchetto, self.qui)
        self.gioco = os.path.join(self.qui, 'resources', 'game')
        self.dati = os.path.join(base, 'dati è')

    def apri(self, passi, foto=None, **altro):
        """Apre il launcher con questi passi. Con `foto`, il gioco deve partire e lasciare quell'immagine."""
        tolte = ('RECOMP_', 'GPU_', 'PLANETPORT_', 'MSYS', 'PYTHON')
        ambiente = {k: v for k, v in os.environ.items() if not k.upper().startswith(tolte)}
        if os.name == 'nt':  # come su un PC senza MSYS2
            w = os.environ['SYSTEMROOT']
            ambiente['PATH'] = os.pathsep.join((os.path.join(w, 'System32'), w))
        ambiente.update(SDL_VIDEO_DRIVER='offscreen', SDL_AUDIO_DRIVER='dummy', PLANETPORT_LINGUA='it',
                        GPU_BACKEND=self.gpu, PLANETPORT_PROVA_LAUNCHER=','.join(passi), **altro)
        if foto:
            ambiente.update(RECOMP_FRAMES='60', RECOMP_SHOT='60')
        inizio = time.time()
        with open(self.foto('uscita.txt'), 'wb') as uscita:
            try:
                codice = subprocess.run([os.path.join(self.qui, EXE), '--launcher', '--save-dir=' + self.dati], cwd=self.base,
                                        env=ambiente, timeout=90, stdout=uscita, stderr=subprocess.STDOUT).returncode
            except subprocess.TimeoutExpired:
                codice = None
        self.ultima = 'codice %s dopo %.1f s' % (codice, time.time() - inizio)
        if codice is None:
            return False
        if not foto:
            return codice
        # (su Windows il programma riavviato è un altro processo)
        immagine = os.path.join(self.base, 'shot_top_000060.ppm')
        for _ in range(200):
            if os.path.exists(immagine):
                time.sleep(0.5)
                buona = vicino(leggi_ppm(immagine)[2][:3], BLU)
                os.replace(immagine, os.path.join(self.base, foto))
                return buona
            time.sleep(0.2)
        return False

    def foto(self, nome):
        return os.path.join(self.base, nome)

    def spiega(self):
        """Che cosa è successo nell'ultima apertura, per una prova fallita."""
        with open(self.foto('uscita.txt'), encoding='utf-8', errors='replace') as f:
            return '%s\n--- programma:\n%s\n--- preparazione:\n%s' % (self.ultima, f.read()[-1500:], self.registro()[-1500:])

    def togli_gioco(self):
        for i in range(50):  # (su Windows il gioco avviato prima può essere ancora aperto)
            try:
                return shutil.rmtree(self.gioco)
            except PermissionError:
                time.sleep(0.2)
        shutil.rmtree(self.gioco)

    def registro(self):
        with open(os.path.join(self.qui, 'resources', 'game-preparazione.txt'), encoding='utf-8', errors='replace') as f:
            return f.read()


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('pacchetto')
    a.add_argument('programma')
    a.add_argument('--immagini')
    a.add_argument('--gpu', default='sw')
    arg = a.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    base = os.path.abspath(arg.immagini) if arg.immagini else tempfile.mkdtemp(prefix='planetport-')
    os.makedirs(base, exist_ok=True)
    b = Banco(base, arg.pacchetto, arg.gpu)
    dump, altro, rotto, corto = (b.foto(n) for n in ('Il mio gioco è qui.3ds', 'altro.3ds', 'rotto.3ds', 'corto.3ds'))
    crea_3ds(arg.programma, dump)
    crea_3ds(arg.programma, altro, 0x0004000000030800)
    with open(rotto, 'wb') as f:
        f.write(b'non e un gioco' * 1000)
    with open(dump, 'rb') as da, open(corto, 'wb') as f:
        f.write(da.read()[:-(4 << 20)])
    with open(dump, 'rb') as f:
        originale = f.read()

    print('File sbagliati:')
    for file, atteso in ((altro, 'di un altro gioco'), (rotto, 'non è una copia di un gioco'), (corto, 'è incompleto')):
        nome = os.path.basename(file)[:-4]
        b.apri(['aspetta:2', 'trascina:' + file, 'aspetta:200', 'foto:%s.png' % nome, 'esci'])
        spiegato = atteso in b.registro()
        controlla(spiegato, '%s: "%s"' % (nome, atteso))
        if not spiegato:
            print(b.spiega(), flush=True)
        controlla(not os.path.exists(b.gioco) and not os.path.exists(b.gioco + '-nuova'), nome + ': non resta niente a metà')

    with open(b.foto('uscita.txt'), encoding='utf-8', errors='replace') as f:
        testo = f.read()
        controlla('Fontconfig error' not in testo, 'i caratteri del launcher: ' + ' '.join(r.strip() for r in testo.splitlines() if ' text: ' in r))

    print('Annullare e riprendere:')
    b.apri(['aspetta:2', 'foto:scelta.png', 'trascina:' + dump, 'esiste:' + os.path.join(b.gioco, 'lavoro', 'codice'),
            'foto:avanzamento.png', 'esci'])
    controlla(os.path.exists(os.path.join(b.gioco, 'code.bin')) and not os.path.exists(os.path.join(b.gioco, LIBRERIA)),
              'chiusa a metà, i file letti restano')
    controlla(b.apri(['aspetta:20', 'tasto:F5'], 'ripresa.ppm'), 'riaperto, finisce da solo e il gioco parte')

    print('Pacchetto incompleto:')
    collega = os.path.join(b.qui, 'preparazione', 'collega.c')
    os.rename(collega, collega + '.via')
    b.togli_gioco()
    b.apri(['aspetta:2', 'trascina:' + dump, 'aspetta:900', 'foto:incompleto.png', 'esci'])
    controlla('ERRORE' in b.registro() and 'La preparazione si è fermata' in b.registro(), 'se manca un pezzo, il launcher lo dice')
    os.rename(collega + '.via', collega)

    print('Tutto in una volta:')
    b.togli_gioco()
    controlla(b.apri(['aspetta:2', 'trascina:' + dump, 'aspetta:20', 'tasto:F5'], 'gioco.ppm'), 'dal dump al gioco avviato')
    controlla(b.registro().rstrip().endswith('FATTO'), 'il registro è completo')
    controlla(not os.path.exists(os.path.join(b.gioco, 'lavoro')), 'i file intermedi sono stati tolti')
    with open(dump, 'rb') as f:
        controlla(f.read() == originale, 'il dump non è cambiato')
    libreria = os.path.join(b.gioco, LIBRERIA)
    prima = os.path.getmtime(libreria)
    controlla(b.apri(['aspetta:5', 'tasto:F5'], 'seconda.ppm') and os.path.getmtime(libreria) == prima, 'la seconda volta parte subito')

    print('Aggiornamento e codice mancante:')
    with open(os.path.join(b.gioco, 'gioco.txt'), 'w') as f:
        f.write('versione vecchia\n')
    controlla(b.apri(['aspetta:20', 'tasto:F5'], 'aggiornato.ppm') and os.path.getmtime(libreria) != prima,
              'dopo un aggiornamento la libreria si rifà senza dump')
    os.makedirs(b.dati, exist_ok=True)
    mancanti = os.path.join(b.dati, 'missing_functions.txt')
    prima = os.path.getmtime(libreria)
    with open(mancanti, 'w') as f:
        f.write('0x00000000\n')
    controlla(b.apri(['aspetta:20', 'tasto:F5'], 'nullo.ppm') and os.path.getmtime(libreria) == prima and not os.path.exists(mancanti),
              'un indirizzo che non è codice non fa rifare la libreria')
    with open(mancanti, 'w') as f:
        f.write('0x00100010\n')
    controlla(b.apri(['aspetta:20', 'tasto:F5'], 'mancante.ppm') and not os.path.exists(mancanti) and
              open(os.path.join(b.gioco, 'funzioni.txt')).read() == '100010\n', 'il codice mancante viene aggiunto')

    print('Immagini: %s' % base)
    if errori:
        print(b.spiega())
        sys.exit('ERRORE:\n  ' + '\n  '.join(errori))
    print('PROVA SUPERATA')


if __name__ == '__main__':
    main()
