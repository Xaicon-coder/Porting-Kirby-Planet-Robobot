#!/usr/bin/env python3
"""Prova gli obiettivi, senza nessun gioco. Va eseguita dopo prova.py, che compila il programma.

    python3 planetport/prova_obiettivi.py [--immagini <cartella>] [--scrivi]

Raggiunge obiettivi a comando nel programma di prova e controlla che restino salvati, che l'avviso compaia, che il menu
e il launcher li mostrino e che un finto RecompLauncher riceva i messaggi giusti. Controlla anche che l'elenco per
RecompLauncher (planetport/obiettivi/recomp-achievements.json) sia quello del programma; --scrivi lo aggiorna.
"""
import argparse
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading

from prova import leggi_ppm
from prova_launcher import DATI, PROGRAMMA, controlla, errori, lancia, launcher

ELENCO = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'obiettivi', 'recomp-achievements.json')
ICONE = set('''trophy star crown medal award flag done skull ghost swords sword shield heart target crosshair bomb flame bolt
timer hourglass fast slow gem coins key unlock secret map compass mountain steps castle anchor rocket car controller puzzle
book music fish leaf bug sparkles magic gift dice together build sun moon endless'''.split())
COLORI = {'gold', 'orange', 'red', 'pink', 'purple', 'blue', 'cyan', 'green', 'gray'}


def prova_elenco(scrivi):
    print('Elenco:')
    testo = subprocess.run([PROGRAMMA, '--achievements'], stdout=subprocess.PIPE, check=True).stdout.decode('utf-8').replace('\r\n', '\n')
    if scrivi:
        with open(ELENCO, 'w', encoding='utf-8', newline='\n') as f:
            f.write(testo)
    with open(ELENCO, encoding='utf-8') as f:
        controlla(f.read() == testo, "il file per RecompLauncher è quello del programma")
    a = json.loads(testo)['achievements']
    controlla(len({x['id'] for x in a}) == len({x['event'] for x in a}) == len({x['title'] for x in a}) == len(a), 'numeri, eventi e titoli tutti diversi')
    controlla(all(x['points'] in (5, 10, 25, 50) for x in a), 'i punti sono quelli ammessi')
    controlla(all(x['icon'].split(':')[0] in ICONE and x['icon'].split(':')[1] in COLORI for x in a), 'le icone esistono')
    controlla(any(x.get('type') == 'win' for x in a), "c'è un obiettivo che finisce il gioco")
    return [x['event'] for x in a]


def salvati(c):
    for radice, _, file in os.walk(os.path.join(c, 'dati')):
        if 'achievements.txt' in file:
            with open(os.path.join(radice, 'achievements.txt')) as f:
                return dict(r.strip().split('=', 1) for r in f if '=' in r and r[0] != '#')
    return {}


def gioca(c, passi, fotogrammi=150, **altro):
    codice, testo = lancia(c, [DATI, '--save-dir=' + os.path.join(c, 'dati')], RECOMP_DETERMINISTIC='1', RECOMP_FRAMES=str(fotogrammi),
                           PLANETPORT_PROVA_OBIETTIVI=passi, **altro)
    if codice:
        print(testo)
    return codice, testo


def prova_partita(base, eventi):
    print('Partita:')
    c = os.path.join(base, 'partita')
    codice, _ = gioca(c, '60:%s,100:%s' % (eventi[0], eventi[0]), RECOMP_WINSHOT='50,75')
    prima = salvati(c)
    controlla(codice == 0 and list(prima) == [eventi[0]] and int(prima[eventi[0]]) > 1, 'un obiettivo raggiunto resta salvato, una volta sola')
    senza, con = (leggi_ppm(os.path.join(c, 'window_%06d.ppm' % n)) for n in (50, 75))
    larga = senza[0]
    alto = lambda i: i[2][:larga * 3 * 35]
    controlla(alto(senza) != alto(con), "l'avviso compare in alto")
    gioca(c, '60:%s,70:-%s' % (eventi[0], eventi[1]))
    dopo = salvati(c)
    controlla(dopo.get(eventi[0]) == prima[eventi[0]] and set(dopo) == set(eventi[:2]), 'la data non cambia e gli altri si aggiungono')
    # dal menu: Obiettivi è la sesta voce dal fondo
    tasti = ['Escape', *['Up'] * 6, 'Return', 'Down', 'Down', 'Down']
    gioca(c, '', RECOMP_WINSHOT='110', RECOMP_INPUT=','.join('%d:KEY_%s:1' % (40 + 3 * i, n) for i, n in enumerate(tasti)))
    codice = launcher(c, ['aspetta:2', 'tasto:Up', 'tasto:Up', 'tasto:Up', 'tasto:Up', 'aspetta:2', 'foto:menu.png', 'tasto:Return', 'aspetta:2', 'foto:pagina.png',
                          'tasto:Up', 'tasto:Down', 'tasto:Down', 'tasto:Return', 'aspetta:2', 'foto:pagina2.png', 'tasto:Escape', 'aspetta:2', 'foto:chiusa.png',
                          'esci'], PLANETPORT_PROVA_OBIETTIVI='-')
    foto = [open(os.path.join(c, n + '.png'), 'rb').read() for n in ('menu', 'pagina', 'pagina2', 'chiusa')]
    controlla(codice == 0 and foto[0] != foto[1] and foto[1] != foto[2] and foto[0] == foto[3], 'la pagina del launcher si apre, si scorre e si chiude')


def salvataggio(aree=(), finita=False, cubi=0, ex=(), adesivi=0, modi=False, partita=1):
    """Un savedata.dat finto, con i progressi dove li tiene il gioco (engine/runtime/goals_robobot.cpp)."""
    d = bytearray(0x5b98)
    s = 0x2738 + partita * 0x1174
    d[s], d[s + 1] = 1, int(finita)
    for a in aree:
        d[s + 0x15d + 2 * (a - 1)] = 1
    for n in range(cubi):
        d[s + 5 + 8 * (n // 5) + 3 + n % 5] = 1
    for i in ex:
        d[s + 5 + 8 * i + 2] = 1
    for k in range(1, adesivi + 1):
        d[s + 0xad4 + 2 * k] = 3
    for p in (0xa1a, 0xa2e, 0xa42, 0xa64, 0xa70, 0xa7c, 0xa88, 0xa94, 0xaa0, *range(0xd58, 0xd5e), 0xd10, 0xd30) if modi else ():
        d[s + p] = 1
    return bytes(d)


def prova_progressi(base):
    print('Progressi del gioco:')
    c = os.path.join(base, 'progressi')

    def gira(nome, prima, dopo, storia='original', altra=None):
        qui = os.path.join(c, nome)
        radice = os.path.join(qui, 'dati', '000400000fa15000', *(['story-hard'] if storia == 'hard' else []), 'savedata')
        os.makedirs(radice)
        if prima:
            with open(os.path.join(radice, 'savedata.dat'), 'wb') as f:
                f.write(prima)
        # la memoria: prima quella di un'altra storia, se c'è, poi il salvataggio caricato, poi i progressi nuovi
        passi = [(50, altra), (110, prima or salvataggio()), (170, dopo)]
        for n, dati in passi:
            if dati:
                with open(os.path.join(qui, 'memoria%d' % n), 'wb') as f:
                    f.write(dati)
        _, testo = gioca(qui, '', fotogrammi=310, RECOMP_STORY=storia,
                         PLANETPORT_PROVA_SALVATAGGIO=','.join('%d:memoria%d' % (n, n) for n, dati in passi if dati))
        vecchi = {r.split()[-5] for r in testo.splitlines() if '[goals]' in r and '(already in the save)' in r}
        return vecchi, set(salvati(qui)) - vecchi
    area1 = salvataggio(aree=[1])
    controlla(gira('nuova', None, area1) == (set(), {'area1_clear'}), 'un boss battuto adesso è un obiettivo nuovo')
    controlla(gira('vecchia', area1, area1) == ({'area1_clear'}, set()), 'quello che il salvataggio aveva già non è nuovo')
    controlla(gira('altra', None, salvataggio(cubi=10), 'hard', altra=area1) == (set(), {'cubes_10'}), "i progressi dell'altra storia, ancora in memoria, non contano")
    controlla(gira('vuota', None, salvataggio(cubi=9, adesivi=49)) == (set(), set()), 'sotto la soglia non succede niente')
    controlla(gira('soglie', salvataggio(cubi=49, adesivi=99, ex=[5]), salvataggio(cubi=50, adesivi=100, ex=[5, 11]))
              == ({'cubes_10', 'stickers_50', 'ex_first'}, {'cubes_50', 'stickers_100'}), 'cubi, adesivi e livelli EX si contano')
    tutto = dict(aree=range(1, 7), finita=True, cubi=100, ex=[5, 11, 18, 25, 32, 39, 40], adesivi=200, modi=True, partita=2)
    base_, difficili = {e for e in ELENCO_EVENTI if not e.startswith('hard_')}, {e for e in ELENCO_EVENTI if e.startswith('hard_')}
    controlla(gira('finita', None, salvataggio(**tutto)) == (set(), base_), 'una partita completa li raggiunge tutti')
    controlla(gira('quasi', None, salvataggio(**{**tutto, 'adesivi': 199})) == (set(), base_ - {'stickers_all', 'complete'}), 'il 100% vuole tutto')
    controlla(gira('ex', None, salvataggio(**{**tutto, 'ex': [5, 11, 18, 25, 32, 39]})) == (set(), base_ - {'ex_all'}), "il 100% del gioco non conta l'ultimo livello EX")
    controlla('complete' not in gira('ex2', None, salvataggio(**{**tutto, 'ex': [11, 18, 25, 32, 39, 40]}))[1], 'ma vuole gli altri sei')
    controlla(gira('difficile', None, salvataggio(**tutto), 'hard') == (set(), base_ | difficili), 'nella storia difficile anche i suoi')


ELENCO_EVENTI = []


class Finto:
    """La parte di RecompLauncher: un oggetto JSON per riga, su un socket o, su Windows, su una pipe."""

    def __init__(self):
        self.avuti = []
        if os.name == 'nt':
            import _winapi
            self.nome = r'\\.\pipe\RecompLauncher-prova%d' % os.getpid()
            self.pipe = _winapi.CreateNamedPipe(self.nome, 3, 0, 1, 65536, 65536, 0, 0)  # (duplex, byte)
            segue = self.windows
        else:
            self.nome = os.path.join(tempfile.mkdtemp(), 'rl.sock')
            self.porta = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            self.porta.bind(self.nome)
            self.porta.listen(1)
            segue = self.unix
        self.filo = threading.Thread(target=segue, daemon=True)
        self.filo.start()

    def riga(self, riga, rispondi):
        m = json.loads(riga)
        self.avuti.append(m)
        if m['t'] == 'hello':
            rispondi(b'{"t":"quiet"}\n{"t":"list","achievements":[],"unlocked":[]}\n')

    def unix(self):
        c, _ = self.porta.accept()
        for riga in c.makefile('rb'):
            self.riga(riga, c.sendall)

    def windows(self):
        import _winapi
        try:
            _winapi.ConnectNamedPipe(self.pipe)
        except OSError as e:
            if e.winerror != 535:  # (già collegato)
                raise
        resto = b''
        try:
            while True:
                dati, _ = _winapi.ReadFile(self.pipe, 65536)
                *righe, resto = (resto + dati).split(b'\n')
                for r in righe:
                    self.riga(r, lambda b: _winapi.WriteFile(self.pipe, b))
        except OSError:  # (il gioco ha chiuso)
            pass


def prova_recomplauncher(base, eventi):
    print('RecompLauncher:')
    c = os.path.join(base, 'recomplauncher')
    gioca(c, '30:' + eventi[0])
    f = Finto()
    codice, _ = gioca(c, '60:-%s,80:%s' % (eventi[1], eventi[2]), RECOMP_WINSHOT='50,95', RL_SESSION=f.nome)
    f.filo.join(10)
    print('  ricevuti: ' + json.dumps(f.avuti))
    tipi = [m['t'] for m in f.avuti]
    controlla(codice == 0 and tipi[:1] == ['hello'], 'il gioco si presenta')
    nomi = [(m['name'], m.get('earlier', False)) for m in f.avuti if m['t'] == 'event']
    controlla(nomi == [(eventi[0], True), (eventi[1], True), (eventi[2], False)], 'riceve quelli di prima, quelli del salvataggio e quello nuovo')
    controlla('save_loaded' in tipi and tipi.index('save_loaded') < tipi.index('event', 2), 'sa che è stato caricato un salvataggio')
    controlla(set(salvati(c)) == set(eventi[:3]), 'gli obiettivi restano anche qui')
    # (la piramide si muove: si confronta la striscia sopra, dove starebbe l'avviso)
    larga, _, a = leggi_ppm(os.path.join(c, 'window_%06d.ppm' % 50))
    _, _, b = leggi_ppm(os.path.join(c, 'window_%06d.ppm' % 95))
    controlla(a[:larga * 3 * 35] == b[:larga * 3 * 35], "l'avviso lo mostra il launcher, non il gioco")


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--immagini', help='cartella nuova in cui lasciare immagini e file di prova')
    a.add_argument('--scrivi', action='store_true', help="aggiorna l'elenco per RecompLauncher")
    arg = a.parse_args()
    base = os.path.abspath(arg.immagini) if arg.immagini else tempfile.mkdtemp(prefix='planetport-')
    eventi = prova_elenco(arg.scrivi)
    ELENCO_EVENTI.extend(eventi)
    prova_progressi(base)
    prova_partita(base, eventi)
    prova_recomplauncher(base, eventi)
    print('Immagini: %s' % base)
    if errori:
        sys.exit('ERRORE: %d controlli non riusciti' % len(errori))
    print('PROVA SUPERATA')


if __name__ == '__main__':
    main()
