#!/usr/bin/env python3
"""Prova le mod con un RomFS e file inventati: python3 planetport/prova_mods.py (serve clang++)"""
import os
import struct
import subprocess
import tempfile

QUI = os.path.dirname(os.path.abspath(__file__))
MOTORE = os.path.join(os.path.dirname(QUI), 'engine', 'runtime')
TITOLO = '0004000000183600'
NESSUNO = 0xFFFFFFFF


def controlla(va, cosa):
    print('  %s %s' % ('ok ' if va else 'NO ', cosa))
    if not va:
        raise SystemExit('prova fallita: ' + cosa)


def secchio(padre, nome, quanti):
    h = padre ^ 123456789
    for c, in struct.iter_unpack('<H', nome):
        h = ((h >> 5) | (h << 27)) & 0xFFFFFFFF
        h ^= c
    return h % quanti


def allinea(n, a):
    return (n + a - 1) // a * a


def romfs(file):
    """Un RomFS di livello 3, come quello che il motore legge: {percorso: dati}."""
    cartelle = ['']
    for p in sorted(file):
        pezzi = p.strip('/').split('/')
        for i in range(1, len(pezzi)):
            c = '/' + '/'.join(pezzi[:i])
            if c not in cartelle:
                cartelle.append(c)
    nome = lambda p: p.rsplit('/', 1)[-1].encode('utf-16-le')
    padre = lambda p: p.rsplit('/', 1)[0]
    dove_c, dove_f, fine_c, fine_f = {}, {}, 0, 0
    for c in cartelle:
        dove_c[c], fine_c = fine_c, fine_c + 24 + allinea(len(nome(c)), 4)
    for f in sorted(file):
        dove_f[f], fine_f = fine_f, fine_f + 32 + allinea(len(nome(f)), 4)
    dm, fm, dati = bytearray(fine_c), bytearray(fine_f), bytearray()
    hc, hf = [NESSUNO] * 3, [NESSUNO] * 3

    def fratello(p, elenco):
        dopo = [x for x in elenco if x and padre(x) == padre(p) and x > p]
        return min(dopo) if dopo else None

    for c in cartelle:
        figli = sorted(x for x in cartelle if x and padre(x) == c)
        dentro = sorted(x for x in file if padre(x) == c)
        sopra = dove_c[padre(c)] if c else 0
        s = fratello(c, cartelle) if c else None
        b = secchio(sopra, nome(c), 3)
        struct.pack_into('<6I', dm, dove_c[c], sopra, dove_c[s] if s else NESSUNO, dove_c[figli[0]] if figli else NESSUNO,
                         dove_f[dentro[0]] if dentro else NESSUNO, hc[b], len(nome(c)))
        dm[dove_c[c] + 24:dove_c[c] + 24 + len(nome(c))] = nome(c)
        hc[b] = dove_c[c]
    for f in sorted(file):
        sopra = dove_c[padre(f)]
        s = fratello(f, list(file))
        b = secchio(sopra, nome(f), 3)
        struct.pack_into('<2I2Q2I', fm, dove_f[f], sopra, dove_f[s] if s else NESSUNO, len(dati), len(file[f]), hf[b], len(nome(f)))
        fm[dove_f[f] + 32:dove_f[f] + 32 + len(nome(f))] = nome(f)
        hf[b] = dove_f[f]
        dati += file[f]
        dati += bytes(allinea(len(dati), 16) - len(dati))
    parti = [struct.pack('<3I', *hc), bytes(dm), struct.pack('<3I', *hf), bytes(fm)]
    testa, pos = [0x28], 0x28
    for p in parti:
        testa += [pos, len(p)]
        pos += len(p)
    inizio = allinea(pos, 16)
    testa.append(inizio)
    return struct.pack('<10I', *testa) + b''.join(parti) + bytes(inizio - pos) + bytes(dati)


class Gioco:
    """Legge l'immagine come il gioco: per nome con le tabelle hash, oppure scorrendo le cartelle."""

    def __init__(self, b):
        self.b = b
        (_, self.hc, self.lhc, self.dm, _, self.hf, self.lhf, self.fm, _, self.dati) = struct.unpack_from('<10I', b)

    def u(self, o):
        return struct.unpack_from('<I', self.b, o)[0]

    def nome(self, o):
        return self.b[o + 4:o + 4 + self.u(o)]

    def cerca(self, padre, nome, tabella, lunga, meta, dopo, dove_nome):
        e = self.u(tabella + 4 * secchio(padre, nome, lunga // 4))
        while e != NESSUNO:
            if self.u(meta + e) == padre and self.nome(meta + e + dove_nome) == nome:
                return e
            e = self.u(meta + e + dopo)
        return None

    def leggi(self, percorso):
        pezzi = [p.encode('utf-16-le') for p in percorso.strip('/').split('/')]
        c = 0
        for p in pezzi[:-1]:
            c = self.cerca(c, p, self.hc, self.lhc, self.dm, 16, 20)
            if c is None:
                return None
        f = self.cerca(c, pezzi[-1], self.hf, self.lhf, self.fm, 24, 28)
        if f is None:
            return None
        o, n = struct.unpack_from('<2Q', self.b, self.fm + f + 8)
        return self.b[self.dati + o:self.dati + o + n]

    def elenco(self, c=0, qui=''):
        f = self.u(self.dm + c + 12)
        while f != NESSUNO:
            yield qui + '/' + self.nome(self.fm + f + 28).decode('utf-16-le')
            f = self.u(self.fm + f + 4)
        d = self.u(self.dm + c + 8)
        while d != NESSUNO:
            yield from self.elenco(d, qui + '/' + self.nome(self.dm + d + 20).decode('utf-16-le'))
            d = self.u(self.dm + d + 4)


def scrivi(radice, percorso, dati=b'x'):
    p = os.path.join(radice, *percorso.split('/'))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'wb') as f:
        f.write(dati)


GIOCO = {'/a.bin': b'A' * 100, '/dati/b.bin': b'B' * 50, '/dati/c.bin': b'C' * 10, '/dati/sotto/d.bin': b'D' * 33}


def main():
    with tempfile.TemporaryDirectory(prefix='planetport-') as t:
        programma = os.path.join(t, 'prova')
        subprocess.run(['clang++', '-std=c++20', '-O1', '-Wall', '-I' + MOTORE, os.path.join(QUI, 'prova_mods.cpp'),
                        os.path.join(MOTORE, 'mods.cpp'), '-o', programma], check=True)
        originale = romfs(GIOCO)
        base = os.path.join(t, 'romfs.bin')
        with open(base, 'wb') as f:
            f.write(originale)
        assert Gioco(originale).leggi('/dati/b.bin') == GIOCO['/dati/b.bin']

        def lancia(cartella, *spente):
            fuori = os.path.join(t, 'immagine.bin')
            r = subprocess.run([programma, base, cartella, TITOLO, fuori, *spente], stdout=subprocess.PIPE, check=True)
            righe = r.stdout.decode('utf-8', 'replace').splitlines()
            with open(fuori, 'rb') as f:
                return righe, f.read()

        def mod(righe, nome):
            return next((r.split()[2:] for r in righe if r.startswith('mod %s ' % nome)), None)

        def dice(righe, *pezzi):
            return any(all(p.lower() in r.lower() for p in pezzi) for r in righe)

        print('Senza mod:')
        righe, img = lancia(os.path.join(t, 'manca'))
        controlla(img == originale, 'senza cartella mods il RomFS resta identico')

        m = os.path.join(t, 'mods')
        grande = bytes(range(256)) * 40
        scrivi(m, 'alfa/romfs/a.bin', grande)
        scrivi(m, 'alfa/romfs/dati/b.bin', b'alfa')
        scrivi(m, 'beta/%s/romfs/dati/b.bin' % TITOLO, b'beta')
        scrivi(m, 'beta/%s/romfs/DATI/C.BIN' % TITOLO, b'maiuscole')

        print('Accese e spente:')
        righe, img = lancia(m)
        controlla(mod(righe, 'alfa') == ['1', '2'] and Gioco(img).leggi('/a.bin') == grande, 'una mod messa nella cartella è accesa')
        controlla(dice(righe, 'log', 'alfa', 'mod.alfa=0'), 'il log dice come spegnerla')
        righe, img = lancia(m, 'alfa', 'beta')
        controlla(img == originale, 'spente non cambiano niente')
        controlla(mod(righe, 'alfa') == ['0', '2'] and mod(righe, 'beta') == ['0', '2'], "l'elenco dice nome, spento e quanti file")

        print('Sostituzioni:')
        righe, img = lancia(m, 'beta')
        g = Gioco(img)
        controlla(g.leggi('/a.bin') == grande, 'un file più grande dell\'originale arriva intero')
        controlla(g.leggi('/dati/b.bin') == b'alfa' and g.leggi('/dati/c.bin') == GIOCO['/dati/c.bin'], 'solo i file della mod cambiano')

        print('Due mod:')
        righe, img = lancia(m)
        g = Gioco(img)
        controlla(g.leggi('/dati/b.bin') == b'beta', "sullo stesso file vince l'ultima in ordine alfabetico")
        controlla(dice(righe, 'log', '/dati/b.bin', 'alfa', 'beta'), 'il conflitto è scritto nel log')
        controlla(dice(righe, 'warning alfa', 'b.bin') and dice(righe, 'warning beta', 'b.bin'), "ed è fra gli avvisi di tutte e due")
        controlla(g.leggi('/dati/c.bin') == b'maiuscole' and sorted(g.elenco()) == sorted(GIOCO), 'la cartella col title id vale, anche con maiuscole diverse')

        print('File nuovi:')
        nuovi = {'/nuovo.bin': b'N' * 5000, '/dati/altro.bin': b'O' * 3, '/nuova/più giù/e.bin': 'è'.encode() * 9}
        for p, d in nuovi.items():
            scrivi(m, 'gamma/luma/titles/%s/romfs%s' % (TITOLO, p), d)
        for i in range(300):
            scrivi(m, 'gamma/luma/titles/%s/romfs/tanti/%03d.bin' % (TITOLO, i), b'%03d' % i)
        righe, img = lancia(m, 'beta')
        g = Gioco(img)
        controlla(all(g.leggi(p) == d for p, d in nuovi.items()), 'file e cartelle nuovi si trovano per nome')
        controlla(all(g.leggi('/tanti/%03d.bin' % i) == b'%03d' % i for i in range(300)), 'anche a centinaia')
        controlla(g.leggi('/a.bin') == grande and g.leggi('/dati/sotto/d.bin') == GIOCO['/dati/sotto/d.bin'], 'quelli di prima ci sono ancora')
        tutti = set(GIOCO) | set(nuovi) | {'/tanti/%03d.bin' % i for i in range(300)}
        elenco = list(g.elenco())
        controlla(sorted(elenco) == sorted(tutti), 'scorrendo le cartelle si vedono tutti, una volta sola')

        print('Cose che non possono funzionare:')
        scrivi(m, 'codice/code.ips')
        scrivi(m, 'codice/%s/code.bin' % TITOLO)
        scrivi(m, 'codice/romfs/a.bin', b'codice')
        scrivi(m, 'vuota/leggimi.txt')
        scrivi(m, 'altro_gioco/0004000000055D00/romfs/a.bin')
        scrivi(m, 'x=y/romfs/x.bin', b'uguale')
        scrivi(m, 'muro/romfs/dati')
        righe, img = lancia(m, 'alfa', 'beta', 'gamma')
        controlla(dice(righe, 'warning codice', 'code.ips') and dice(righe, 'warning codice', 'code.bin') and dice(righe, 'log', 'code.ips'),
                  'code.ips e code.bin sono segnalati')
        controlla(Gioco(img).leggi('/a.bin') == b'codice', 'il resto di quella mod funziona')
        controlla(dice(righe, 'warning vuota', 'romfs'), 'una mod senza romfs è segnalata')
        controlla(dice(righe, 'warning altro_gioco', 'another game') and mod(righe, 'altro_gioco') == ['1', '0'], 'una mod per un altro gioco non si applica')
        controlla(Gioco(img).leggi('/x.bin') == b'uguale' and Gioco(lancia(m, 'x=y')[1]).leggi('/x.bin') is None, 'anche un nome con = si accende e si spegne')
        controlla(dice(righe, 'log', '/dati', 'folder') and Gioco(img).leggi('/dati/b.bin') == GIOCO['/dati/b.bin'],
                  'un file non può prendere il posto di una cartella')

        print('Percorsi che escono:')
        fuori = os.path.join(t, 'fuori')
        scrivi(fuori, 'segreto.bin', b'segreto')
        os.makedirs(os.path.join(m, 'scappa', 'romfs'))
        collegamento = os.path.join(m, 'scappa', 'romfs', 'via')
        if os.name == 'nt':  # a junction needs no special rights, a symlink does
            subprocess.run(['cmd', '/c', 'mklink', '/J', collegamento.replace('/', '\\'), fuori.replace('/', '\\')], check=True, stdout=subprocess.DEVNULL)
        else:
            os.symlink(fuori, collegamento)
        righe, img = lancia(m)
        controlla(Gioco(img).leggi('/via/segreto.bin') is None and b'segreto' not in img, 'un collegamento verso fuori è rifiutato')
        controlla(dice(righe, 'warning scappa', 'outside'), 'e segnalato')
        if os.name == 'nt':
            os.rmdir(collegamento)
    print('Tutto a posto.')


if __name__ == '__main__':
    main()
