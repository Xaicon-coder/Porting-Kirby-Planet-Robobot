#!/usr/bin/env python3
"""Mette insieme PlanetPort come lo riceve chi gioca: il programma senza gioco e ciò che serve a prepararlo.

    python3 planetport/pacchetto.py <programma> <cartella nuova> [--archivi] [--comprimi]

<programma> è quello compilato con cmake -DSENZA_GIOCO=ON. Su Windows va eseguito nella finestra MSYS2 CLANG64: aggiunge
le librerie, clang con lld e un Python autonomo, scaricato da python.org e controllato. Su Linux usa quelli del
sistema, e serve per le prove.

--archivi: scarica e aggiunge i sostituti liberi degli archivi di sistema del 3DS. Robobot non parte senza quello dei Mii.
--comprimi: anche PlanetPort-windows-x64.zip, da scaricare a mano, e .tar.gz, per gli aggiornamenti automatici.

Si ferma se nella cartella finisce qualcosa che deriva da un gioco.
"""
import argparse
import glob
import hashlib
import http.client
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.error
import urllib.request
import zipfile

QUI = os.path.dirname(os.path.abspath(__file__))
RADICE = os.path.dirname(QUI)
MOTORE = os.path.join(RADICE, 'engine')
TITOLO = '0004000000183600'
WINDOWS = os.name == 'nt'
PYTHON = 'https://www.python.org/ftp/python/3.13.17/python-3.13.17-embed-amd64.zip'
PYTHON_SHA256 = '9e35319bffedab8b36ad44d8f377cb4f1733bcec257a0b6d04d94f01486ddb38'
# I sostituti liberi degli archivi di sistema del 3DS, nella copia di Azahar. Li genera citra_system_archives, GPL 2.0.
AZAHAR = 'https://raw.githubusercontent.com/azahar-emu/azahar/254ac1800a2c1995523eb6dfb7fa255b549e9e80/' \
         'externals/open_source_archives/include/'
ARCHIVI = {
    'mii.app.romfs.h': '4538bb4964ce4449732adc0bbf0faf69d7c054a0eee6d5f1dafce17bad409ad1',
    'country_list.app.romfs.h': 'bd1c384c9788f99ed2cf9157727820c4c0000f6bbc01843ff8642a32e6f90651',
    'shared_font.app.romfs.h': '316a05284c0746bcd1b5623c54ff770f2db736bdb90a592c2eda176e2c3ac6c1',
    'bad_word_list.app.romfs.h': 'fe040590fa035e2602c9ce25ba3cf6a208fcb72cb9d53945cbc5747610ad4e15',
}
GPL2 = ('https://raw.githubusercontent.com/B3n30/citra_system_archives/5e6b5df2f58811b75f62a526f6602732e2ad26db/license.txt',
        'ab15fd526bd8dd18a9e77ebc139656bf4d33e97fc7238cd11bf60e2b9b8666c6')
VIETATI = ('code.bin', 'exheader.bin', 'romfs.bin', 'gioco.dll', 'gioco.so', 'guest.h', 'table.c', 'boot9.bin',
           'aes_keys.txt', 'seeddb.bin')

LEGGIMI = """PlanetPort {versione}
Kirby: Planet Robobot come programma per PC, dalla copia della tua cartuccia.

COME SI USA
1. Estrai tutta la cartella, per esempio in Documenti. Non serve installare niente.
2. Apri PlanetPort.exe. Se Windows avvisa che il programma non è riconosciuto, è perché non ha una firma a pagamento.
3. Scegli il file del gioco copiato dalla tua cartuccia. PlanetPort fa il resto: la prima volta servono alcuni minuti.

Il gioco non è incluso e non viene scaricato. Il tuo file non viene modificato e resta sul computer. Se giochi
in due, all'amico arrivano solo le immagini, il suono e lo stato della partita.
La cartella resources\\game contiene dati del gioco: non condividerla.
I salvataggi stanno in %APPDATA%\\3dsrecomp.

GIOCARE IN DUE A DISTANZA (in prova)
1. Durante la partita apri il menu con Esc, scegli "Gioca con un amico" e apri la partita. Il gioco si riavvia.
2. Se Windows chiede se consentire l'uso della rete, consenti: altrimenti l'amico non riesce a entrare.
3. Torna nella stessa pagina, copia l'invito e mandalo solo al tuo amico.
4. L'amico copia l'invito, scarica PlanetPort, apre PlanetPort Player 2 e preme Invio. Non gli serve il gioco.
Non dargli la tua cartella: contiene dati del gioco.

IN ENGLISH
Extract the whole folder, open PlanetPort.exe and choose the copy of the game made from your own cartridge. The game is
not included. Do not share resources\\game: it holds game data.
Two players (experimental): in the menu (Esc) choose "Play with a friend" and send the invite. Your friend opens
PlanetPort Player 2 from their own download and needs no copy of the game.

Codice e licenze: https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot e la cartella licenses.
PlanetPort non è legato a Nintendo o HAL Laboratory.
"""


def copia(da, a):
    os.makedirs(os.path.dirname(a), exist_ok=True)
    shutil.copy(da, a)


def comando(*parole):
    # (in inglese anche su un PC in un'altra lingua: scrivi_licenze legge i campi di pacman)
    ambiente = {**os.environ, 'LC_ALL': 'C.UTF-8', 'LANGUAGE': ''}
    return subprocess.run(parole, check=True, stdout=subprocess.PIPE, encoding='utf-8', env=ambiente).stdout


def scarica(url, impronta):
    for attesa in (2, 5, 15, 30, None):
        try:
            with urllib.request.urlopen(url, timeout=120) as r:
                dati = r.read()
            break
        except (OSError, http.client.HTTPException) as e:
            # (il server occupato o la rete che cade passano da soli; un file che non c'è, no)
            passeggero = not isinstance(e, urllib.error.HTTPError) or e.code == 429 or e.code >= 500
            if attesa is None or not passeggero:
                raise
            print('%s: %s, riprovo tra %d secondi' % (url, e, attesa), flush=True)
            time.sleep(attesa)
    if hashlib.sha256(dati).hexdigest() != impronta:
        sys.exit("ERRORE: %s non ha l'impronta attesa: %s" % (url, hashlib.sha256(dati).hexdigest()))
    return dati


def percorso_windows(p):
    return comando('cygpath', '-w', p).strip()


class Msys:
    """Le librerie di MSYS2 e le loro licenze."""

    def __init__(self, licenze):
        self.licenze, self.pacchetti = licenze, set()

    def librerie(self, programma):
        """Le DLL di clang64 che il programma carica, come percorsi di MSYS2."""
        return sorted({r.split('=>')[1].split(' (')[0].strip() for r in comando('ldd', programma).splitlines()
                       if '=>' in r and '/clang64/' in r.lower()})

    def prendi(self, file, cartella):
        a = os.path.join(cartella, os.path.basename(file))
        copia(percorso_windows(file), a)
        self.pacchetti.add(comando('pacman', '-Qoq', file).strip())
        return a

    def scrivi_licenze(self):
        prefisso, elenco = 'mingw-w64-clang-x86_64-', []
        for p in sorted(self.pacchetti):
            versione = comando('pacman', '-Q', p).split()[1]
            nome = p.replace(prefisso, '')
            elenco.append('%s %s: https://packages.msys2.org/package/%s' % (nome, versione, p))
            file = [f for f in comando('pacman', '-Qlq', p).splitlines()
                    if '/share/licenses/' in f and not f.endswith('/')]
            if not file:
                info = comando('pacman', '-Qi', p)
                elenco[-1] += ' (%s)' % re.search(r'Licenses\s*:\s*(.*)', info).group(1)
            for f in file:
                copia(percorso_windows(f), os.path.join(self.licenze, nome, f.split('/share/licenses/')[1].split('/', 1)[1]))
        with open(os.path.join(self.licenze, 'librerie.txt'), 'w', encoding='utf-8') as f:
            f.write('Librerie e strumenti presi da MSYS2, con versione, sorgenti e licenza:\n\n' + '\n'.join(elenco) + '\n')


def metti_compilatore(msys, dentro):
    bin_ = os.path.join(dentro, 'bin')
    for p in ('/clang64/bin/clang.exe', '/clang64/bin/ld.lld.exe'):
        for libreria in msys.librerie(p):
            if not os.path.exists(os.path.join(bin_, os.path.basename(libreria))):
                msys.prendi(libreria, bin_)
        msys.prendi(p, bin_)
    # lo stesso programma, che dal nome capisce di dover unire librerie per iPhone
    copia(os.path.join(bin_, 'ld.lld.exe'), os.path.join(bin_, 'ld64.lld.exe'))
    risorse = comando('clang', '-print-resource-dir').strip()
    versione = os.path.basename(risorse.replace('\\', '/'))
    qui = os.path.join(dentro, 'lib', 'clang', versione)
    for nome in ['stdint.h', 'stddef.h'] + [os.path.basename(f) for f in glob.glob(os.path.join(risorse, 'include', '__stddef*.h'))]:
        copia(os.path.join(risorse, 'include', nome), os.path.join(qui, 'include', nome))
    aiuto = glob.glob(os.path.join(risorse, 'lib', '**', 'libclang_rt.builtins*x86_64.a'), recursive=True)
    if not aiuto:
        sys.exit('ERRORE: libclang_rt.builtins non trovata in ' + risorse)
    copia(aiuto[0], os.path.join(qui, 'lib', 'windows', 'libclang_rt.builtins-x86_64.a'))
    msys.pacchetti.add('mingw-w64-clang-x86_64-compiler-rt')


def metti_python(dentro, licenze):
    with zipfile.ZipFile(io.BytesIO(scarica(PYTHON, PYTHON_SHA256))) as z:
        z.extractall(dentro)
    copia(os.path.join(dentro, 'LICENSE.txt'), os.path.join(licenze, 'python', 'LICENSE.txt'))
    # (quello che prepara.py non usa)
    for nome in ('_ssl.pyd', 'libssl-3.dll', 'sqlite3.dll', '_sqlite3.pyd', '_msi.pyd', 'winsound.pyd'):
        if os.path.exists(os.path.join(dentro, nome)):
            os.remove(os.path.join(dentro, nome))


def metti_archivi(dentro, licenze):
    with tempfile.TemporaryDirectory() as t:
        includi = os.path.join(t, 'externals', 'open_source_archives', 'include')
        os.makedirs(includi)
        for nome, impronta in ARCHIVI.items():
            with open(os.path.join(includi, nome), 'wb') as f:
                f.write(scarica(AZAHAR + nome, impronta))
        subprocess.run([sys.executable, os.path.join(MOTORE, 'tools', 'import_system_archives.py'), t, dentro], check=True)
    if len(os.listdir(dentro)) != len(ARCHIVI):
        sys.exit('ERRORE: mancano archivi di sistema')
    os.makedirs(os.path.join(licenze, 'system_archives'))
    with open(os.path.join(licenze, 'system_archives', 'GPL-2.0.txt'), 'wb') as f:
        f.write(scarica(*GPL2))
    with open(os.path.join(licenze, 'system_archives', 'LEGGIMI.txt'), 'w', encoding='utf-8') as f:
        f.write('resources/system_archives: sostituti liberi degli archivi di sistema del 3DS, non file di Nintendo.\n'
                'Autore: B3n30. Licenza: GNU GPL 2.0. Sorgenti: https://github.com/B3n30/citra_system_archives\n'
                'Presi dalla copia inclusa in Azahar: https://github.com/azahar-emu/azahar\n')


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('programma')
    a.add_argument('uscita')
    a.add_argument('--archivi', action='store_true')
    a.add_argument('--comprimi', action='store_true')
    arg = a.parse_args()
    qui = os.path.abspath(arg.uscita)
    if os.path.exists(qui):
        sys.exit('ERRORE: %s esiste già' % qui)
    with open(os.path.join(QUI, 'VERSION')) as f:
        versione = f.read().strip()
    licenze, attrezzi = os.path.join(qui, 'licenses'), os.path.join(qui, 'preparazione')
    programma = os.path.join(qui, 'PlanetPort' + ('.exe' if WINDOWS else ''))
    copia(arg.programma, programma)
    # il programma del secondo giocatore (planetport/rete), per l'amico che riceve questo stesso pacchetto
    secondo = os.path.join(os.path.dirname(os.path.abspath(arg.programma)), 'rete', 'planetport-player2' + ('.exe' if WINDOWS else ''))
    if not os.path.exists(secondo):
        sys.exit('ERRORE: manca %s: servono libvpx, Opus e OpenSSL' % secondo)
    programma_due = os.path.join(qui, 'PlanetPort Player 2' + ('.exe' if WINDOWS else ''))
    copia(secondo, programma_due)

    # la preparazione guidata
    for nome in ('prepara.py', 'collega.c'):
        copia(os.path.join(QUI, 'prepara', nome), os.path.join(attrezzi, nome))
    copia(os.path.join(QUI, 'telefono', 'telefono.py'), os.path.join(attrezzi, 'telefono.py'))
    for f in glob.glob(os.path.join(QUI, 'prepara', 'include', '*.h')):
        copia(f, os.path.join(attrezzi, 'include', os.path.basename(f)))
    for f in glob.glob(os.path.join(MOTORE, 'tools', 'recomp', '*.py')):
        copia(f, os.path.join(attrezzi, 'tools', 'recomp', os.path.basename(f)))
    for nome in ('cpu.h', 'modulo.h'):
        copia(os.path.join(MOTORE, 'runtime', nome), os.path.join(attrezzi, 'runtime', nome))
    # i file di PlanetPort per questo gioco: indirizzi, pipeline e profilo, non dati del gioco
    for f in glob.glob(os.path.join(MOTORE, 'games', TITOLO, '*')):
        copia(f, os.path.join(attrezzi, 'games', TITOLO, os.path.basename(f)))
    with open(os.path.join(attrezzi, 'versione.txt'), 'w') as f:
        f.write(comando(sys.executable, os.path.join(attrezzi, 'prepara.py'), '--versione').strip() + '\n')
    shutil.rmtree(os.path.join(attrezzi, 'tools', 'recomp', '__pycache__'), ignore_errors=True)

    copia(os.path.join(RADICE, 'LICENSE'), os.path.join(licenze, 'PlanetPort-EUPL-1.2.txt'))
    copia(os.path.join(RADICE, 'THIRD_PARTY_NOTICES.md'), os.path.join(licenze, 'THIRD_PARTY_NOTICES.md'))
    copia(os.path.join(QUI, 'launcher', 'arte', 'OFL.txt'), os.path.join(licenze, 'MPLUS1p-OFL.txt'))
    copia(os.path.join(RADICE, 'engine', 'third_party', 'nanosvg', 'LICENSE.txt'), os.path.join(licenze, 'nanosvg.txt'))
    if arg.archivi:
        metti_archivi(os.path.join(qui, 'resources', 'system_archives'), licenze)
    if WINDOWS:
        subprocess.run(['llvm-strip', programma, programma_due], check=True)
        msys = Msys(licenze)
        for libreria in sorted({*msys.librerie(arg.programma), *msys.librerie(secondo)}):
            msys.prendi(libreria, qui)
        # (SDL la carica da sé per i controller Switch 2: ldd non la vede)
        msys.prendi('/clang64/bin/libusb-1.0.dll', qui)
        copia(os.path.join(QUI, 'windows', 'fonts.conf'), os.path.join(qui, 'etc', 'fonts', 'fonts.conf'))
        metti_compilatore(msys, os.path.join(attrezzi, 'clang'))
        metti_python(os.path.join(attrezzi, 'python'), licenze)
        msys.scrivi_licenze()
    with open(os.path.join(qui, 'LEGGIMI.txt'), 'w', encoding='utf-8-sig', newline='\r\n') as f:
        f.write(LEGGIMI.format(versione=versione))
    with open(os.path.join(qui, 'planetport-pacchetto.txt'), 'w') as f:  # (launcher/aggiorna.cpp)
        f.write(versione + '\n')

    tutti = [os.path.join(r, n) for r, _, nomi in os.walk(qui) for n in nomi]
    del_gioco = [f for f in tutti if os.path.basename(f).lower() in VIETATI or f.lower().endswith(('.3ds', '.cci', '.cxi', '.cia', '.3dsx'))]
    if del_gioco:
        sys.exit('ERRORE: nel pacchetto ci sono file di un gioco:\n' + '\n'.join(del_gioco))
    print('%s: %d file, %.0f MB' % (qui, len(tutti), sum(map(os.path.getsize, tutti)) / 1e6))
    if arg.comprimi:
        base = os.path.join(os.path.dirname(qui), 'PlanetPort-%s-x64' % ('windows' if WINDOWS else 'linux'))
        with zipfile.ZipFile(base + '.zip', 'w', zipfile.ZIP_DEFLATED) as z:
            for f in tutti:
                z.write(f, 'PlanetPort/' + os.path.relpath(f, qui).replace(os.sep, '/'))
        with tarfile.open(base + '.tar.gz', 'w:gz') as t:
            t.add(qui, 'PlanetPort')
        for f in (base + '.zip', base + '.tar.gz'):
            print('%s: %.0f MB' % (f, os.path.getsize(f) / 1e6))


if __name__ == '__main__':
    main()
