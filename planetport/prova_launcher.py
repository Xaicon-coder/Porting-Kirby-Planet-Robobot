#!/usr/bin/env python3
"""Prova il launcher e gli aggiornamenti, senza nessun gioco. Va eseguita dopo prova.py, che compila il programma.

    python3 planetport/prova_launcher.py [--immagini <cartella>]

Controlla che i sei controller (finti, con gli identificativi di quelli veri) comandino il gioco, che le scelte fatte
nel launcher restino salvate, che un file sbagliato al primo avvio dia un errore e che un aggiornamento, preso da un
server su questo computer, sostituisca solo i file giusti o lasci tutto com'era.
"""
import argparse
import hashlib
import http.server
import io
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import threading

from prova import BLU, MOTORE, NOME, VERDE, leggi_ppm, vicino

EXE = NOME + ('.exe' if os.name == 'nt' else '')
PROGRAMMA = os.path.join(MOTORE, 'build-' + NOME, EXE)
DATI = os.path.join(MOTORE, 'data', NOME)
CONTROLLER = {'PS4': '054c:09cc', 'PS5': '054c:0ce6', 'Xbox One': '045e:02ea', 'Xbox Series X': '045e:0b12',
              'Switch Pro': '057e:2009', 'Switch 2 Pro': '057e:2069'}
errori = []


def controlla(vero, cosa):
    print(('  ok      ' if vero else '  ERRORE  ') + cosa)
    if not vero:
        errori.append(cosa)


def lancia(cartella, argomenti, programma=PROGRAMMA, **altro):
    os.makedirs(cartella, exist_ok=True)
    ambiente = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'GPU_', 'PLANETPORT_'))}
    ambiente.update({'SDL_VIDEO_DRIVER': 'dummy' if sys.platform == 'darwin' else 'offscreen', 'SDL_AUDIO_DRIVER': 'dummy',
                     'PLANETPORT_LINGUA': 'it', 'GPU_BACKEND': 'sw', **altro})
    r = subprocess.run([programma, *argomenti], cwd=cartella, env=ambiente, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=120, text=True, encoding='utf-8', errors='replace')
    return r.returncode, r.stdout


def launcher(cartella, passi, *argomenti, **altro):
    codice, testo = lancia(cartella, [DATI, '--launcher', '--save-dir=' + os.path.join(cartella, 'dati'), *argomenti],
                           PLANETPORT_PROVA_LAUNCHER=','.join(passi), **altro)
    if codice:
        print(testo)
    return codice


def impostazioni(cartella):
    for radice, _, file in os.walk(os.path.join(cartella, 'dati')):
        if 'settings.ini' in file:
            with open(os.path.join(radice, 'settings.ini')) as f:
                return dict(r.strip().split('=', 1) for r in f if '=' in r)
    return {}


def prova_controller(base):
    print('Controller:')
    for nome, ids in CONTROLLER.items():
        c = os.path.join(base, 'controller-' + nome.replace(' ', '-'))
        # il tasto a destra è la A del 3DS: resta premuto mentre parte il gioco, che diventa verde
        codice = launcher(c, ['pad:' + ids, 'aspetta:6', 'premi:1', 'aspetta:3', 'tasto:F5'], RECOMP_FRAMES='120', RECOMP_SHOT='120')
        foto = os.path.join(c, 'shot_top_000120.ppm')
        controlla(codice == 0 and os.path.exists(foto) and vicino(leggi_ppm(foto)[2][:3], VERDE), nome + ' comanda il gioco')
        # nei menu: A di Nintendo e di Xbox, Cerchio su PlayStation (1 è il tasto a destra, 0 quello in basso)
        for tasto, atteso in ((1, '120'), (0, None)) if 'Xbox' not in nome else ((0, '120'), (1, None)):
            m = os.path.join(base, 'menu-%s-%d' % (nome.replace(' ', '-'), tasto))
            launcher(m, ['pad:' + ids, 'aspetta:6', 'tasto:Tab', 'tasto:Down', 'premi:%d' % tasto, 'aspetta:3', 'lascia:%d' % tasto, 'aspetta:3', 'esci'])
            controlla((impostazioni(m).get('fps') == '120') == bool(atteso), nome + (': conferma con il tasto giusto' if atteso else ": l'altro tasto torna indietro"))
    # la levetta tenuta in giù, con l'altro asse che trema come in un controller vero: una voce sola
    c = os.path.join(base, 'levetta')
    tremolio = [p for i in range(4) for p in ('asse:0/%d' % (900 + i * 300), 'asse:1/%d' % (30000 - i * 200))]
    launcher(c, ['pad:' + ids, 'aspetta:6', 'tasto:Tab'] + tremolio + ['asse:1/0', 'aspetta:2', 'tasto:Right', 'aspetta:2', 'esci'])
    controlla(impostazioni(c).get('fps') == '120', 'una spinta della levetta sposta di una voce sola')


def prova_impostazioni(base):
    print('Impostazioni:')
    c = os.path.join(base, 'impostazioni')
    codice = launcher(c, ['aspetta:2', 'foto:gioca.png', 'tasto:Tab', 'tasto:Down', 'tasto:Right', 'aspetta:2', 'foto:grafica.png',
                          'tasto:Tab', 'tasto:Tab', 'tasto:Tab', 'tasto:Down', 'tasto:Down', 'tasto:Down', 'tasto:Return', 'tasto:Z',
                          'aspetta:2', 'foto:comandi.png', 'esci'])
    s = impostazioni(c)
    controlla(codice == 0, 'il launcher si apre e si chiude')
    controlla(s.get('fps') == '120', 'i 120 fotogrammi restano salvati')
    controlla(s.get('key_a') == '29' and s.get('key_b') == '27', 'un tasto già in uso si scambia con quello nuovo')
    launcher(c, ['trascina:' + os.path.join(c, 'grafica.png'), 'aspetta:2', 'foto:sfondo.png', 'esci'])
    controlla(any('launcher-background.png' in f for _, _, f in os.walk(os.path.join(c, 'dati'))), "un'immagine trascinata diventa lo sfondo")
    codice = launcher(c, ['tasto:F5'], RECOMP_FRAMES='60', RECOMP_SHOT='60')
    controlla(codice == 0 and vicino(leggi_ppm(os.path.join(c, 'shot_top_000060.ppm'))[2][:3], BLU), 'GIOCA fa partire il gioco')


def prova_storie_e_salvataggi(base):
    print('Storie e salvataggi:')
    c = os.path.join(base, 'salvataggi')
    storie = {'PLANETPORT_PROVA_STORIE': '1'}
    launcher(c, ['aspetta:2', 'foto:originale.png', 'tasto:Down', 'aspetta:2', 'foto:difficile.png', 'tasto:Return'], RECOMP_FRAMES='5', **storie)
    controlla(impostazioni(c).get('story') == '1', 'la voce della storia difficile fa partire quella')
    radice = next(r for r, _, file in os.walk(os.path.join(c, 'dati')) if 'settings.ini' in file)

    def scrivi(testo, *dove):
        p = os.path.join(radice, *dove, 'savedata')
        os.makedirs(p, exist_ok=True)
        with open(os.path.join(p, 'partita'), 'w') as f:
            f.write(testo)

    def leggi(*dove):
        with open(os.path.join(radice, *dove, 'savedata', 'partita')) as f:
            return f.read()
    scrivi('originale di oggi')
    scrivi('difficile di oggi', 'story-hard')
    scrivi('originale di prima', 'backups', '2026-01-02 10.00.00 auto')
    scrivi('difficile di prima', 'story-hard', 'backups', '2026-01-01 10.00.00 auto')
    # dalla storia difficile (l'ultima giocata) ai salvataggi; il suo disco, poi la sua copia: sceglierla e confermarla
    # (dal fondo del menu: "Gioca in due" c'è solo con le librerie di rete)
    copia = ['aspetta:2', *['tasto:Up'] * 4, 'tasto:Return', 'aspetta:2', 'tasto:Right', 'tasto:Down', 'tasto:Down', 'tasto:Return']
    codice = launcher(c, [*copia, 'aspetta:2',
                          'foto:conferma.png', 'esci'], **storie)
    controlla(codice == 0 and leggi('story-hard') == 'difficile di oggi', 'senza conferma il salvataggio non cambia')
    launcher(c, [*copia, 'tasto:Return', 'aspetta:2',
                 'foto:ripreso.png', 'esci'], **storie)
    controlla(leggi('story-hard') == 'difficile di prima' and leggi() == 'originale di oggi', 'una copia torna al suo posto, e solo nella sua storia')
    prima = [n for n in os.listdir(os.path.join(radice, 'story-hard', 'backups')) if n.endswith('before restore')]
    controlla(len(prima) == 1 and leggi('story-hard', 'backups', prima[0]) == 'difficile di oggi', 'il salvataggio di prima resta tra le copie')


def prova_ultimi_schermi(base):
    print('Ultimi schermi:')
    c = os.path.join(base, 'ultimi-schermi')
    # dal menu durante la partita: l'ultima voce è Esci, poi Conferma
    passi = ','.join('%d:KEY_%s:1' % (330 + 10 * i, n) for i, n in enumerate(('Escape', 'Up', 'Return', 'Down', 'Return')))
    codice, _ = lancia(c, [DATI, '--save-dir=' + os.path.join(c, 'dati')], RECOMP_DETERMINISTIC='1', RECOMP_FRAMES='460', RECOMP_INPUT=passi)
    trovati = sorted(n for _, _, file in os.walk(os.path.join(c, 'dati')) for n in file if n.startswith('last-'))
    controlla(codice == 0 and trovati == ['last-bottom.png', 'last-top.png'], 'uscendo restano i due schermi per il launcher')
    controlla(launcher(c, ['aspetta:2', 'foto:continua.png', 'esci']) == 0, 'il launcher li mostra')


def prova_menu(base):
    print('Menu durante la partita:')
    c = os.path.join(base, 'menu')

    def tasti(*nomi):  # un tasto ogni 3 fotogrammi, dal 40
        return ','.join('%d:KEY_%s:1' % (40 + 3 * i, n) for i, n in enumerate(nomi))
    # Grafica: 120 fotogrammi; indietro; Comandi: X sul tasto K; indietro, e il gioco riprende e finisce la prova
    passi = tasti('Escape', 'Down', 'Return', 'Down', 'Right', 'Escape', 'Down', 'Down', 'Return', 'Down', 'Down', 'Down', 'Down', 'Down', 'Return',
                  'K', 'Escape', 'Escape')
    codice, testo = lancia(c, [DATI, '--save-dir=' + os.path.join(c, 'dati')], RECOMP_DETERMINISTIC='1', RECOMP_FRAMES='120', RECOMP_SHOT='120', RECOMP_WINSHOT='83,120', RECOMP_INPUT=passi)
    s = impostazioni(c)
    controlla(codice == 0 and s.get('fps') == '120', 'la grafica si cambia senza uscire dal gioco')
    controlla(s.get('key_x') == '14', 'un comando prende un tasto nuovo')
    menu, gioco = (leggi_ppm(os.path.join(c, 'window_%06d.ppm' % n))[2] for n in (83, 120))
    controlla(menu != gioco, 'il menu si apre e si chiude')
    # "Torna al launcher" (la penultima voce) lo apre anche quando all'avvio non si vuole
    for radice, _, file in os.walk(os.path.join(c, 'dati')):
        if 'settings.ini' in file:
            with open(os.path.join(radice, 'settings.ini'), 'r+') as f:
                righe = [r for r in f if not r.startswith('launcher=')]
                f.seek(0), f.truncate()
                f.writelines(righe + ['launcher=0\n'])
    lancia(c, [DATI, '--save-dir=' + os.path.join(c, 'dati')], RECOMP_DETERMINISTIC='1', RECOMP_FRAMES='300',
           RECOMP_INPUT=tasti('Escape', 'Up', 'Up', 'Return', 'Up', 'Return'), PLANETPORT_PROVA_LAUNCHER='aspetta:2,foto:tornato.png,esci')
    controlla(os.path.exists(os.path.join(c, 'tornato.png')), 'dal menu si torna al launcher anche se all\'avvio è spento')


def prova_chiusura(base):
    print('Chiusura improvvisa:')
    c = os.path.join(base, 'chiusura')
    lancia(c, [DATI, '--play', '--save-dir=' + os.path.join(c, 'dati')], PLANETPORT_PROVA_CHIUSURA='1')
    testi = []
    for radice, _, file in os.walk(os.path.join(c, 'dati')):
        for f in file:
            if f.startswith('crash-'):
                with open(os.path.join(radice, f), encoding='utf-8', errors='replace') as aperto:
                    testi.append(aperto.read())
    print(''.join(testi))
    controlla(len(testi) == 1 and '0xc0000005' in testi[0] and testi[0].lower().count(EXE.lower() + '+0x') >= 3 and ':' not in testi[0],
              'resta un file con il punto dell\'errore, senza percorsi del computer')


def prova_lingua(base):
    print('Lingua:')

    def foto(nome, **ambiente):
        c = os.path.join(base, 'lingua-' + nome)
        launcher(c, ['aspetta:2', 'foto:lingua.png', 'esci'], **ambiente)
        with open(os.path.join(c, 'lingua.png'), 'rb') as f:
            return f.read()
    inglese, italiano = foto('en', PLANETPORT_LINGUA='en'), foto('it')
    # (PLANETPORT_LINGUA vuota: decide il sistema)
    per_sistema = {s: foto(s, PLANETPORT_LINGUA='', LANG=s, LC_ALL=s, LANGUAGE='') for s in ('it_IT.UTF-8', 'de_DE.UTF-8', 'C')}
    controlla(inglese != italiano and per_sistema == {'it_IT.UTF-8': italiano, 'de_DE.UTF-8': inglese, 'C': inglese},
              'italiano se il sistema è in italiano, altrimenti inglese')


def prova_primo_avvio(base):
    print('Primo avvio:')
    c = os.path.join(base, 'primo-avvio')
    os.makedirs(c)
    falso = os.path.join(c, 'falso.3ds')
    with open(falso, 'wb') as f:
        f.write(b'non e un gioco' * 1000)
    codice, testo = lancia(c, [os.path.join(c, 'vuota'), '--launcher'],
                           PLANETPORT_PROVA_LAUNCHER='aspetta:2,foto:prima.png,trascina:%s,aspetta:150,foto:dopo.png,esci' % falso)
    controlla(codice == 0 and os.path.exists(os.path.join(c, 'dopo.png')), 'un file che non è un gioco non chiude il launcher')
    prima, dopo = (open(os.path.join(c, n), 'rb').read() for n in ('prima.png', 'dopo.png'))
    controlla(prima != dopo, "l'errore compare nella finestra")


class Server(http.server.BaseHTTPRequestHandler):
    risposte = {}

    def do_GET(self):
        corpo = self.risposte.get(self.path)
        self.send_response(200 if corpo is not None else 404)
        self.send_header('Content-Length', str(len(corpo or b'')))
        self.end_headers()
        self.wfile.write(corpo or b'')

    def log_message(self, *a):
        pass


def pacchetto(file):
    b = io.BytesIO()
    with tarfile.open(fileobj=b, mode='w:gz') as t:
        for nome, dati in file.items():
            i = tarfile.TarInfo('PlanetPort/' + nome)
            i.size, i.mode = len(dati), 0o755
            t.addfile(i, io.BytesIO(dati))
    return b.getvalue()


def contenuto(cartella):
    r = {}
    for radice, _, file in os.walk(cartella):
        for f in file:
            p = os.path.join(radice, f)
            with open(p, 'rb') as x:
                r[os.path.relpath(p, cartella).replace(os.sep, '/')] = hashlib.sha256(x.read()).hexdigest()
    return {k: v for k, v in r.items() if not k.startswith('aggiornamento')}


def prova_aggiornamenti(base):
    print('Aggiornamenti:')
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Server)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    radice = 'http://127.0.0.1:%d' % server.server_port
    asset = 'PlanetPort-%s-x64.tar.gz' % ('windows' if os.name == 'nt' else 'linux')
    with open(PROGRAMMA, 'rb') as f:
        exe = f.read()
    buono = {EXE: exe + b'nuovo', 'planetport-pacchetto.txt': b'9.0.0', 'licenses/nuova.txt': b'licenza'}

    def pubblica(file, tag='pc-v9.0.0', impronta=None, **campi):
        p = pacchetto(file)
        Server.risposte['/pacchetto'] = p
        r = {'tag_name': tag, 'draft': False, 'prerelease': False, 'html_url': 'https://github.com/', 'assets': [
            {'name': asset, 'browser_download_url': radice + '/pacchetto',
             'digest': 'sha256:' + (impronta or hashlib.sha256(p).hexdigest())}], **campi}
        Server.risposte['/elenco'] = json.dumps([r]).encode()

    numero = 0

    def copia(segno=True):
        nonlocal numero
        numero += 1
        c = os.path.join(base, 'aggiornamento-%d' % numero)
        os.makedirs(os.path.join(c, 'resources', 'game'))
        shutil.copy2(PROGRAMMA, c)
        for nome, dati in {'resources/game/code.bin': b'gioco', 'save/partita': b'salvataggio',
                           **({'planetport-pacchetto.txt': b'0.1.0'} if segno else {})}.items():
            os.makedirs(os.path.dirname(os.path.join(c, nome)), exist_ok=True)
            with open(os.path.join(c, nome), 'wb') as f:
                f.write(dati)
        return c

    def aggiorna(c, comando='--aggiorna'):
        return lancia(c, [comando], programma=os.path.join(c, EXE), PLANETPORT_PROVA_AGGIORNA=radice + '/elenco')

    def invariata(cosa, atteso, c=None, comando='--aggiorna'):
        c = c or copia()
        prima = contenuto(c)
        codice, testo = aggiorna(c, comando)
        ok = codice == (0 if atteso in ('nessuna', "c'è la 9.0.0") else 1) and atteso in testo and contenuto(c) == prima
        controlla(ok, cosa)
        if not ok:
            print(codice, testo)

    pubblica(buono, tag='pc-v0.0.9')
    invariata('una versione più vecchia non si installa', 'nessuna')
    pubblica(buono, draft=True)
    invariata('una bozza non conta', 'nessuna')
    pubblica(buono, tag='windows-v9.0')
    invariata('le versioni del vecchio progetto non contano', 'nessuna')
    pubblica(buono)
    invariata('la ricerca da sola non installa', "c'è la 9.0.0", comando='--cerca-aggiornamenti')
    invariata('una copia compilata dai sorgenti viene solo avvisata', "c'è la 9.0.0", copia(segno=False))
    c = copia()
    prima = contenuto(c)
    codice, testo = lancia(c, ['--aggiorna'], programma=os.path.join(c, EXE), PLANETPORT_PROVA_AGGIORNA=radice + '/elenco', RECOMPLAUNCHER='1')
    controlla(codice == 1 and 'Lo aggiorna Recomp Launcher' in testo and contenuto(c) == prima, 'da Recomp Launcher non si aggiorna da solo')
    pubblica(buono, impronta='0' * 64)
    invariata("un pacchetto con l'impronta sbagliata è rifiutato", 'non corrisponde')
    pubblica({**buono, 'resources/game/code.bin': b'x'})
    invariata('un pacchetto con file del gioco è rifiutato', 'dati di gioco')
    pubblica({**buono, 'blocco/file.txt': b'x'})
    c = copia()
    with open(os.path.join(c, 'blocco'), 'wb') as f:  # un file dove servirebbe una cartella
        f.write(b'blocco')
    invariata('se un file non si può mettere tornano quelli di prima', 'non riuscito', c)

    pubblica(buono)
    c = copia()
    prima = contenuto(c)
    codice, testo = aggiorna(c)
    dopo = contenuto(c)
    controlla(codice == 0 and dopo[EXE] == hashlib.sha256(buono[EXE]).hexdigest() and 'licenses/nuova.txt' in dopo,
              'la versione nuova prende il posto della vecchia')
    controlla(all(dopo.get(k) == prima[k] for k in ('resources/game/code.bin', 'save/partita')),
              'gioco e salvataggi restano come erano')
    if codice:
        print(testo)

    # dal launcher, con l'installazione automatica
    c = copia()
    d = os.path.join(base, 'automatico')
    passi = ['aspetta:2'] + ['tasto:Tab'] * 5 + ['tasto:Right', 'tasto:Right', 'esci']
    launcher(d, passi)
    controlla(impostazioni(d).get('updates') == '2', "l'installazione automatica si sceglie dal launcher")
    lancia(d, [DATI, '--launcher', '--save-dir=' + os.path.join(d, 'dati')], programma=os.path.join(c, EXE),
           PLANETPORT_PROVA_LAUNCHER=','.join(['aspetta:400'] + ['tasto:Tab'] * 5 + ['aspetta:2', 'foto:installato.png', 'esci']),
           PLANETPORT_PROVA_AGGIORNA=radice + '/elenco')
    controlla(contenuto(c)[EXE] == hashlib.sha256(buono[EXE]).hexdigest(), 'il launcher installa da solo la versione nuova')
    server.shutdown()


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--immagini', help='cartella nuova in cui lasciare immagini e file di prova')
    arg = a.parse_args()
    base = os.path.abspath(arg.immagini) if arg.immagini else tempfile.mkdtemp(prefix='planetport-')
    prova_controller(base)
    prova_impostazioni(base)
    prova_storie_e_salvataggi(base)
    prova_menu(base)
    prova_ultimi_schermi(base)
    if os.name == 'nt':
        prova_chiusura(base)
    if sys.platform.startswith('linux'):  # (su Windows e Mac la lingua non si cambia da qui)
        prova_lingua(base)
    if sys.platform != 'darwin':  # (su Mac niente preparazione del dump né aggiornamenti)
        prova_primo_avvio(base)
        prova_aggiornamenti(base)
    print('Immagini: %s' % base)
    if errori:
        sys.exit('ERRORE: %d controlli non riusciti' % len(errori))
    print('PROVA SUPERATA')


if __name__ == '__main__':
    main()
