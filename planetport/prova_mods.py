#!/usr/bin/env python3
"""Prova l'elenco e l'installazione delle mod con un GameBanana finto su questo computer e archivi inventati.

    python3 planetport/prova_mods.py

Servono clang++, SDL3, libcurl, OpenSSL (su Windows: la finestra MSYS2 CLANG64) e il tar di libarchive.
"""
import hashlib
import http.server
import io
import json
import os
import shlex
import subprocess
import sys
import tarfile
import tempfile
import threading
import zipfile

QUI = os.path.dirname(os.path.abspath(__file__))
RADICE = os.path.dirname(QUI)
errori = []


def controlla(vero, cosa):
    print(('  ok      ' if vero else '  ERRORE  ') + cosa)
    if not vero:
        errori.append(cosa)


def compila(cartella):
    exe = os.path.join(cartella, 'prova_mods' + ('.exe' if os.name == 'nt' else ''))
    lib = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'sdl3', 'libcurl', 'libcrypto'], text=True)
    sorgenti = [os.path.join(QUI, 'prova_mods.cpp')] + [os.path.join(QUI, 'launcher', f) for f in ('mods_rete.cpp', 'mods_installa.cpp', 'mods_stato.cpp')]
    subprocess.run(['clang++', '-std=c++20', '-Wall', '-Wextra', '-Wno-missing-field-initializers', '-o', exe, *sorgenti,
                    '-I', os.path.join(QUI, 'launcher'), '-I', os.path.join(RADICE, 'engine', 'runtime'), *shlex.split(lib)], check=True)
    return exe


def zip_di(nomi):
    b = io.BytesIO()
    with zipfile.ZipFile(b, 'w') as z:
        for n in nomi:
            z.writestr(n, 'finto ' + n)
    return b.getvalue()


def collegamento():
    b = io.BytesIO()
    with tarfile.open(fileobj=b, mode='w') as t:
        i = tarfile.TarInfo('Mod/romfs/fuori')
        i.type, i.linkname = tarfile.SYMTYPE, '../../..'
        t.addfile(i)
    return b.getvalue()


def main():
    with tempfile.TemporaryDirectory() as base:
        exe = compila(base)
        risposte = {}

        class Server(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                corpo = risposte.get(self.path.split('?')[0])
                self.send_response(200 if corpo is not None else 404)
                self.end_headers()
                self.wfile.write(corpo or b'')

            def log_message(self, *a):
                pass

        server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Server)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = 'http://127.0.0.1:%d' % server.server_port
        ambiente = dict(os.environ, PLANETPORT_PROVA_MODS=url)

        def lancia(*argomenti):
            return subprocess.run([exe, *argomenti], env=ambiente, capture_output=True, text=True, encoding='utf-8',
                                  errors='replace', timeout=120, check=True).stdout.splitlines()

        copia, mods = os.path.join(base, 'copia'), os.path.join(base, 'mods')
        voce = {'_idRow': 1, '_sName': 'Mod è prova', '_sProfileUrl': 'https://gamebanana.com/mods/1',
                '_aSubmitter': {'_sName': 'Qualcuno'}, '_aRootCategory': {'_sName': 'Other'},
                '_aPreviewMedia': {'_aImages': [{'_sBaseUrl': url + '/img', '_sFile220': 'a.jpg'}]}}
        risposte['/Mod/Index'] = json.dumps({'_aMetadata': {'_bIsComplete': True}, '_aRecords': [
            voce, dict(voce, _idRow=2, _bHasContentRatings=True)]}).encode()
        risposte['/img/a.jpg'] = b'finta immagine'

        print('Elenco:')
        u = lancia('elenco', copia)
        controlla(u == ['errore= copia=0', '1|Mod è prova|Qualcuno|Other|1'], 'nome, autore, categoria, miniatura: %s' % u)
        ambiente['PLANETPORT_PROVA_MODS'] = 'http://127.0.0.1:9'
        u = lancia('elenco', copia)
        controlla(u[0] == 'errore=si copia=1' and len(u) == 2, 'senza rete resta la copia: %s' % u)
        u = lancia('elenco', os.path.join(base, 'vuota'))
        controlla(u == ['errore=si copia=0'], 'senza rete e senza copia resta l\'errore: %s' % u)
        ambiente['PLANETPORT_PROVA_MODS'] = url

        print('Scaricamento:')
        buono = zip_di(['Mod/romfs/a/b.bin', 'Mod/leggimi.txt'])
        risposte['/dl/1'] = buono

        def file(nome, **cambi):
            return dict({'_idRow': 1, '_sFile': nome, '_nFilesize': len(buono), '_sDownloadUrl': url + '/dl/1',
                         '_sMd5Checksum': hashlib.md5(buono).hexdigest(), '_sAnalysisState': 'done',
                         '_sAnalysisResult': 'ok', '_sAvState': 'done', '_sAvResult': 'clean'}, **cambi)

        risposte['/Mod/1/ProfilePage'] = json.dumps({'_sLicense': '<a href="x">CC BY</a>', '_aFiles': [
            file('buono'), file('md5', _sMd5Checksum='0' * 32), file('virus', _sAvResult='infected'),
            file('altrove', _sDownloadUrl='http://example.invalid/x')]}).encode()
        u = lancia('scarica', mods, copia)
        esiti = {r.split('|')[0]: r.split('|')[1] for r in u[1:]}
        controlla(u[0] == 'licenza=CC BY', 'licenza senza HTML: ' + u[0])
        controlla(esiti == {'buono': '0', 'md5': '2', 'virus': '2', 'altrove': '2'}, 'solo il file giusto: %s' % u[1:])
        dentro = os.path.join(mods, 'Mod di prova')
        controlla(os.path.isfile(os.path.join(dentro, 'romfs', 'a', 'b.bin')), 'estratto sotto romfs')
        controlla(sorted(os.listdir(dentro)) == ['romfs'], 'niente fuori da romfs: %s' % os.listdir(dentro))

        print('Archivi:')

        def installa(contenuto, nome):
            a = os.path.join(base, 'archivio')
            with open(a, 'wb') as f:
                f.write(contenuto)
            return lancia('installa', a, nome, mods)[0].split('|')

        for cosa, contenuto, atteso in [
                ('code.ips', zip_di(['romfs/a', 'code.ips']), '1'),
                ('code.bin in una sottocartella', zip_di(['m/romfs/a', 'm/exefs/code.bin']), '1'),
                ('percorso che risale', zip_di(['romfs/a', 'romfs/../../fuori']), '2'),
                ('percorso assoluto', zip_di(['/romfs/a']), '2'),
                ('percorso con lettera di unità', zip_di(['C:/romfs/a']), '2'),
                ('collegamento', collegamento(), '2'),
                ('senza romfs', zip_di(['mint/a.bin']), '2'),
                ('due varianti', zip_di(['uno/romfs/a', 'due/romfs/a']), '2'),
                ('non è un archivio', b'non lo e', '2')]:
            r = installa(contenuto, 'Rifiutata')
            controlla(r[0] == atteso, '%s: %s' % (cosa, r))
        controlla(not os.path.exists(os.path.join(mods, 'Rifiutata')), 'le rifiutate non lasciano cartelle')
        controlla(not os.path.exists(os.path.join(base, 'fuori')), 'niente fuori da mods/')
        r = installa(zip_di(['RomFS/x']), '../../CON')
        controlla(r[:2] == ['0', 'CON mod'], 'nome ripulito: %s' % r)

        # 7z: lo scrive lo stesso tar che poi lo legge
        tar = os.path.join(os.environ.get('SystemRoot', ''), 'System32', 'tar.exe') if os.name == 'nt' else 'bsdtar'
        os.makedirs(os.path.join(base, 'sette', 'romfs'))
        open(os.path.join(base, 'sette', 'romfs', 'y'), 'w').close()
        a7 = os.path.join(base, 'mod.7z')
        subprocess.run([tar, '-cf', a7, '--format', '7zip', '-C', os.path.join(base, 'sette'), 'romfs'], check=True)
        r = lancia('installa', a7, 'Sette', mods)[0].split('|')
        controlla(r[0] == '0', 'archivio .7z: %s' % r)

        print('Acceso e spento:')
        controlla(lancia('stato', mods, 'Sette', '0') == ['CON mod|1', 'Mod di prova|1', 'Sette|0'], 'si spegne')
        lancia('installa', a7, 'Sette', mods)
        controlla('Sette|0' in lancia('stato', mods), 'resta spenta dopo una nuova installazione')
        controlla('Sette|1' in lancia('stato', mods, 'Sette', '1'), 'si riaccende')

        print('Schermata:')
        trascinato = os.path.join(base, 'Trascinata.zip')
        with open(trascinato, 'wb') as f:
            f.write(zip_di(['romfs/z']))
        u = lancia('schermata', os.path.join(base, 'mods2'), copia, trascinato)
        controlla(u == ['trovate=1,1,0', 'scheda=4', 'installa=1,0,1', 'trascina=0,Trascinata,2', 'spenta=1,0'],
                  'elenco, ricerca, installa, trascina, spegni: %s' % u)
        server.shutdown()
    print('%d errori' % len(errori))
    sys.exit(1 if errori else 0)


if __name__ == '__main__':
    main()
