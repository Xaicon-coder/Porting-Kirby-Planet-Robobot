#!/usr/bin/env python3
"""Aggiunge il gioco all'app per telefono, sul computer di chi gioca.

    telefono.py android <cartella del gioco> gioco.planetport
    telefono.py iphone  <cartella del gioco> PlanetPort-gioco.ipa --ipa PlanetPort.ipa

Le app pubblicate non contengono il gioco. Questo programma parte dai file estratti dal dump (prepara.py), traduce e
compila il codice in una libreria ARM64 e la mette insieme ai file del gioco:
- android: un pacchetto che l'app importa al primo avvio;
- iphone: una copia dell'app con il gioco dentro, da firmare e installare (iOS non carica codice aggiunto dopo la firma).
Il risultato contiene il gioco: è per chi l'ha preparato e non va condiviso.

Bastano clang e lld, su Windows, Linux o Mac: niente SDK di Android o di Apple. Scrive l'avanzamento come prepara.py.
"""
import argparse
import concurrent.futures
import os
import plistlib
import shutil
import sys
import tempfile
import zipfile

QUI = os.path.dirname(os.path.abspath(__file__))
# prepara.py è nella cartella accanto (repository) o nella stessa (pacchetto)
sys.path[:0] = [os.path.join(os.path.dirname(QUI), 'prepara'), QUI]
import prepara  # noqa: E402

BERSAGLIO = {
    'android': 'aarch64-linux-android33',
    'android-x86_64': 'x86_64-linux-android33',  # (l'emulatore)
    'iphone': 'arm64-apple-ios16.0',
    'iphone-simulatore': 'arm64-apple-ios16.0-simulator',
}
OBBLIGATORI = ['exheader.bin', 'code.bin', 'info.json']
FACOLTATIVI = ['romfs.bin', 'exefs/icon.bin', 'exefs/banner.bin', 'exefs/logo.bin', 'pipelines.bin', 'profile.txt',
               'vsprograms.bin']


class Errore(Exception):
    pass


def esegui(comando, cartella=None):
    r, testo = prepara.esegui(comando, cartella)
    if r:
        raise Errore('command failed: %s\n%s' % (' '.join(comando), testo.strip()[-4000:]))


def opzioni(sistema):
    """Quelle del computer (prepara.py), per un altro processore."""
    comuni = [o for o in prepara.OPZIONI if not o.startswith('-march=') and o != '-fPIC']
    return ['--target=' + BERSAGLIO[sistema], '-fPIC', *comuni]


def compila(sistema, sorgenti, uscita, clang, processi):
    """La libreria del gioco per un telefono, dal C lasciato da prepara.scrivi_codice. Non usa nessuna libreria del
    telefono: ciò che le serve lo riceve dall'app (engine/runtime/modulo.h)."""
    codice, includi = os.path.join(sorgenti, 'codice'), os.path.join(sorgenti, 'include')
    nomi = sorted((n for n in os.listdir(codice) if n.endswith('.c')),
                  key=lambda n: os.path.getsize(os.path.join(codice, n)), reverse=True)
    oggetti = os.path.join(sorgenti, 'oggetti-' + sistema)
    os.makedirs(oggetti)

    def uno(nome):
        senza_libreria = ['-fno-builtin'] if nome == 'collega.c' else []
        esegui([clang, *opzioni(sistema), *senza_libreria, '-I' + includi, '-I' + codice, '-c',
                os.path.join(codice, nome), '-o', os.path.join(oggetti, nome[:-2] + '.o')])
        return os.path.getsize(os.path.join(codice, nome))

    totale, fatto = sum(os.path.getsize(os.path.join(codice, n)) for n in nomi), 0
    prepara.avanza('compilazione', 0)
    with concurrent.futures.ThreadPoolExecutor(processi) as gruppo:
        attese = [gruppo.submit(uno, n) for n in nomi]
        try:
            for a in concurrent.futures.as_completed(attese):
                fatto += a.result()
                prepara.avanza('compilazione', fatto / totale)
        except Errore:
            gruppo.shutdown(cancel_futures=True)
            raise
    prepara.avanza('unione', 0)
    prepara.scrivi(os.path.join(oggetti, 'oggetti.txt'), ''.join(n[:-2] + '.o\n' for n in sorted(nomi)))
    if sistema.startswith('android'):
        # (pagine da 16 KiB: i telefoni recenti le chiedono)
        esegui([collegatore(clang, 'ld.lld'), '-shared', '-m', 'aarch64linux' if sistema == 'android' else 'elf_x86_64',
                '-z', 'defs', '-z', 'max-page-size=16384', '--hash-style=gnu', '-soname', 'gioco.so', '-s', '@oggetti.txt',
                '-o', os.path.abspath(uscita)], oggetti)
    else:
        # iOS vuole che ogni libreria nomini quella di sistema, anche se non ne usa niente
        prepara.scrivi(os.path.join(oggetti, 'libSystem.tbd'),
                       '--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-ios, arm64-ios-simulator ]\n'
                       "install-name: '/usr/lib/libSystem.B.dylib'\nexports:\n"
                       '  - targets: [ arm64-ios, arm64-ios-simulator ]\n    symbols: [ dyld_stub_binder ]\n...\n')
        esegui([collegatore(clang, 'ld64.lld'), '-dylib', '-arch', 'arm64', '-platform_version',
                'ios' if sistema == 'iphone' else 'ios-simulator', '16.0', '16.0', '-install_name', '@rpath/gioco.dylib',
                '-adhoc_codesign', '-S', '-x', '-filelist', 'oggetti.txt', 'libSystem.tbd', '-o', os.path.abspath(uscita)],
               oggetti)


def collegatore(clang, nome):
    """lld accanto a clang (nel pacchetto), o quello del sistema."""
    accanto = os.path.join(os.path.dirname(clang), nome + ('.exe' if prepara.WINDOWS else ''))
    trovato = accanto if os.path.exists(accanto) else shutil.which(nome)
    if not trovato:
        # (Ubuntu installa ld64.lld solo nella cartella di LLVM)
        trovato = os.path.join(os.path.dirname(os.path.realpath(clang)), nome)
        if not os.path.exists(trovato):
            raise Errore('%s not found' % nome)
    return trovato


def file_del_gioco(dati, archivi):
    """(percorso sul disco, percorso dentro game/) di tutto ciò che serve al motore"""
    trovati = []
    for nome in OBBLIGATORI + FACOLTATIVI:
        f = os.path.join(dati, *nome.split('/'))
        if os.path.isfile(f):
            trovati.append((f, nome))
        elif nome in OBBLIGATORI:
            raise Errore('%s is missing from %s' % (nome, dati))
    if archivi and os.path.isdir(archivi):
        for nome in sorted(os.listdir(archivi)):
            if nome.endswith('.romfs'):
                trovati.append((os.path.join(archivi, nome), 'system_archives/' + nome))
    return trovati


def aggiungi(z, sorgente, nome):
    voce = zipfile.ZipInfo(nome)
    voce.external_attr = 0o100644 << 16
    voce.create_system = 3
    voce.file_size = os.path.getsize(sorgente)
    with open(sorgente, 'rb') as f, z.open(voce, 'w') as g:
        shutil.copyfileobj(f, g, 1 << 20)


def pacchetto_android(librerie, file, uscita):
    """librerie: {abi: percorso}. Tutto senza compressione: i file del gioco sono già compressi."""
    with zipfile.ZipFile(uscita, 'w', zipfile.ZIP_STORED, allowZip64=True) as z:
        z.writestr('planetport-gioco.txt', '1\n')  # (il formato, controllato dall'app)
        for abi, f in librerie.items():
            aggiungi(z, f, 'lib/%s/gioco.so' % abi)
        for f, nome in file:
            aggiungi(z, f, 'game/' + nome)


def app_iphone(ipa, libreria, file, uscita):
    with zipfile.ZipFile(ipa) as origine:
        app = {n.split('/')[1] for n in origine.namelist() if n.startswith('Payload/') and n.count('/') >= 2}
        app = [a for a in app if a.endswith('.app')]
        if len(app) != 1:
            raise Errore('%s is not the PlanetPort app' % ipa)
        base = 'Payload/%s/' % app[0]
        info = plistlib.loads(origine.read(base + 'Info.plist'))
        if not info.get('PlanetPortSenzaGioco'):
            raise Errore('%s is not the PlanetPort app without the game' % ipa)
        with zipfile.ZipFile(uscita, 'w', zipfile.ZIP_STORED, allowZip64=True) as z:
            for voce in origine.infolist():
                nuova = zipfile.ZipInfo(voce.filename, voce.date_time)
                nuova.external_attr, nuova.create_system = voce.external_attr, voce.create_system
                nuova.compress_type = zipfile.ZIP_DEFLATED
                if voce.is_dir():
                    z.writestr(nuova, b'')
                    continue
                with origine.open(voce) as f, z.open(nuova, 'w') as g:
                    shutil.copyfileobj(f, g, 1 << 20)
            aggiungi(z, libreria, base + 'Frameworks/gioco.dylib')
            for f, nome in file:
                aggiungi(z, f, base + 'game/' + nome)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('telefono', choices=['android', 'iphone'])
    p.add_argument('gioco', help='cartella con i file estratti dal dump (resources/game)')
    p.add_argument('uscita')
    p.add_argument('--ipa', help='iphone: l\'app pubblicata, senza gioco')
    p.add_argument('--processi', type=int)
    p.add_argument('--emulatore', action='store_true', help='per l\'emulatore Android o il simulatore iPhone')
    a = p.parse_args()
    for flusso in (sys.stdout, sys.stderr):
        flusso.reconfigure(encoding='utf-8', errors='replace')
    if a.telefono == 'iphone' and not a.ipa:
        p.error('con iphone serve --ipa')
    libera = prepara.memoria_libera()
    processi = a.processi or max(1, min(os.cpu_count() or 1, libera // prepara.MEMORIA_PER_PROCESSO if libera else 4, 60))
    sistema = a.telefono
    if a.emulatore:
        sistema = {'android': 'android-x86_64', 'iphone': 'iphone-simulatore'}[sistema]
    gioco, uscita = os.path.abspath(a.gioco), os.path.abspath(a.uscita)
    provvisorio = uscita + '.parziale'
    try:
        prepara.muori_insieme()
        # nel pacchetto per computer sono accanto alla cartella del gioco
        archivi = [os.path.join(os.path.dirname(gioco), 'system_archives'), os.path.join(prepara.RADICE, 'system_archives')]
        file = file_del_gioco(gioco, next(filter(os.path.isdir, archivi), None))
        # accanto al risultato: lì lo spazio serve comunque
        with tempfile.TemporaryDirectory(dir=os.path.dirname(uscita), prefix='planetport-') as t:
            prepara.scrivi_codice(gioco, t, os.path.join(gioco, 'funzioni.txt'))
            libreria = os.path.join(t, 'libreria')
            compila(sistema, t, libreria, prepara.compilatore(), processi)
            if a.telefono == 'android':
                pacchetto_android({'x86_64' if a.emulatore else 'arm64-v8a': libreria}, file, provvisorio)
            else:
                app_iphone(a.ipa, libreria, file, provvisorio)
        os.replace(provvisorio, uscita)
    except (Errore, prepara.Errore, OSError, zipfile.BadZipFile) as e:
        prepara.di('ERRORE', getattr(e, 'codice', 'interno'), ' '.join(str(e).split()))
        sys.exit(1)
    finally:
        if os.path.exists(provvisorio):
            os.remove(provvisorio)
    prepara.avanza('unione', 1)
    prepara.di('Created %s. It contains the game: do not share it. / Contiene il gioco: non condividerlo.' % uscita)
    prepara.di('FATTO')


if __name__ == '__main__':
    main()
