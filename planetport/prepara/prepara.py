#!/usr/bin/env python3
"""Traduce e compila il gioco sul computer di chi gioca, dai file già estratti dal suo dump.

    prepara.py <cartella del gioco> [--mancanti <missing_functions.txt>] [--processi N]
    prepara.py <cartella del gioco> --codice <cartella nuova>
    prepara.py --versione

Con --codice traduce soltanto: lascia nella cartella il C (codice/) e gli header (include/), da compilare per un altro
sistema con le stesse OPZIONI.

La avvia il launcher (prepara.cpp), che legge lo standard output, una riga per volta:

    AVANZAMENTO <fase> <da 0 a 1>    fase: traduzione, compilazione, unione
    ERRORE <codice> <dettagli>       codice: dati, compilatore, memoria, disco, interno
    FATTO                            l'ultima riga, solo se è riuscita

Lascia nella cartella gioco.dll (o .so, .dylib) e gioco.txt, che dice con quale versione degli strumenti è fatta: se
un aggiornamento la cambia, il launcher ripete questa parte senza chiedere il dump. I file intermedi stanno in lavoro/
e servono a riprendere una preparazione interrotta; alla fine vengono tolti.

Serve solo la libreria standard di Python. Il compilatore è quello del pacchetto (clang/ qui accanto) o, senza, il
clang del sistema.
"""
import argparse
import concurrent.futures
import ctypes
import glob
import hashlib
import os
import platform
import shutil
import subprocess
import sys

QUI = os.path.dirname(os.path.abspath(__file__))
WINDOWS = os.name == 'nt'
SUFFISSO = '.dll' if WINDOWS else '.dylib' if sys.platform == 'darwin' else '.so'
TITOLO = '0004000000183600'
OPZIONI = ['-O2', '-w', '-ffp-contract=off', '-fno-strict-aliasing', '-fno-math-errno', '-std=gnu11', '-DRECOMP_MODULO',
           '-fvisibility=hidden', '-nostdlibinc'] + ([] if WINDOWS else ['-fPIC']) + \
          (['-march=x86-64-v2'] if platform.machine().lower() in ('amd64', 'x86_64') else [])
MEMORIA_PER_PROCESSO = 700 << 20


def radice():
    """La cartella con tools/ e runtime/: accanto a questo file nel pacchetto, engine/ nel repository."""
    if os.path.isdir(os.path.join(QUI, 'tools', 'recomp')):
        return QUI
    return os.path.join(os.path.dirname(os.path.dirname(QUI)), 'engine')


RADICE = radice()
sys.path.insert(0, RADICE)


class Errore(Exception):
    def __init__(self, codice, dettagli):
        super().__init__(dettagli)
        self.codice = codice


def di(*parole):
    print(*parole, flush=True)


def avanza(fase, quanto):
    di('AVANZAMENTO', fase, '%.4f' % quanto)


def elenco(nome):
    """functions.txt o dispatched.txt, che PlanetPort fornisce per il gioco."""
    return os.path.join(RADICE, 'games', TITOLO, nome)


def versione():
    """L'impronta di tutto ciò che decide il contenuto della libreria, a parte il gioco."""
    h = hashlib.sha256(repr(OPZIONI).encode())
    file = sorted(glob.glob(os.path.join(RADICE, 'tools', 'recomp', '*.py')))
    file += [os.path.join(RADICE, 'runtime', n) for n in ('cpu.h', 'modulo.h')]
    file += [os.path.join(QUI, 'collega.c'), *sorted(glob.glob(os.path.join(QUI, 'include', '*.h')))]
    file += [f for f in (elenco('functions.txt'), elenco('dispatched.txt')) if os.path.exists(f)]
    for f in file:
        with open(f, 'rb') as c:
            h.update(os.path.basename(f).encode() + b'\0' + c.read().replace(b'\r\n', b'\n') + b'\0')
    return h.hexdigest()[:32]


def versione_pacchetto():
    """Quella che finisce in gioco.txt: nel pacchetto è versione.txt, la stessa che il programma confronta. Calcolata dai
    file presenti sarebbe un'altra se un aggiornamento ne ha lasciato uno vecchio, e il gioco si rifarebbe per sempre."""
    try:
        with open(os.path.join(QUI, 'versione.txt')) as f:
            return f.read().strip() or versione()
    except OSError:
        return versione()


def compilatore():
    nel_pacchetto = os.path.join(QUI, 'clang', 'bin', 'clang' + ('.exe' if WINDOWS else ''))
    trovato = nel_pacchetto if os.path.exists(nel_pacchetto) else shutil.which('clang')
    if not trovato:
        raise Errore('compilatore', 'clang non trovato')
    return trovato


def memoria_libera():
    try:
        if WINDOWS:
            class Stato(ctypes.Structure):
                _fields_ = [('lunghezza', ctypes.c_ulong), ('carico', ctypes.c_ulong)] + \
                           [(n, ctypes.c_ulonglong) for n in ('fisica', 'libera', 'pagine', 'pagine_libere', 'virtuale',
                                                              'virtuale_libera', 'estesa')]
            s = Stato(lunghezza=ctypes.sizeof(Stato))
            return s.libera if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(s)) else None
        with open('/proc/meminfo') as f:
            return next(int(r.split()[1]) << 10 for r in f if r.startswith('MemAvailable:'))
    except (OSError, StopIteration, AttributeError):
        return None


def muori_insieme():
    """Su Windows, chiudere questo processo chiude anche i compilatori avviati da lui."""
    if not WINDOWS:
        return
    from ctypes import wintypes as w

    class Limiti(ctypes.Structure):  # JOBOBJECT_EXTENDED_LIMIT_INFORMATION
        _fields_ = [('t1', ctypes.c_int64), ('t2', ctypes.c_int64), ('bandiere', w.DWORD), ('min', ctypes.c_size_t),
                    ('max', ctypes.c_size_t), ('attivi', w.DWORD), ('affinita', ctypes.c_size_t), ('priorita', w.DWORD),
                    ('classe', w.DWORD), ('io', ctypes.c_uint64 * 6), ('memoria', ctypes.c_size_t * 4)]
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.CreateJobObjectW.restype = k.GetCurrentProcess.restype = w.HANDLE
    k.CreateJobObjectW.argtypes = [w.LPVOID, w.LPCWSTR]
    k.SetInformationJobObject.argtypes = [w.HANDLE, ctypes.c_int, w.LPVOID, w.DWORD]
    k.AssignProcessToJobObject.argtypes = [w.HANDLE, w.HANDLE]
    lavoro = k.CreateJobObjectW(None, None)
    limiti = Limiti(bandiere=0x2000)  # JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
    if lavoro and k.SetInformationJobObject(lavoro, 9, ctypes.byref(limiti), ctypes.sizeof(limiti)):
        k.AssignProcessToJobObject(lavoro, k.GetCurrentProcess())  # (la maniglia resta aperta fino alla fine)


def esegui(comando, cartella):
    altro = {'creationflags': subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS} if WINDOWS else {}
    r = subprocess.run(comando, cwd=cartella, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       text=True, encoding='utf-8', errors='replace', **altro)
    return r.returncode, r.stdout


def leggi_indirizzi(percorso):
    trovati = set()
    if percorso and os.path.exists(percorso):
        with open(percorso) as f:
            for riga in f:
                try:
                    trovati.add(int(riga.split('#')[0].strip(), 16))
                except ValueError:
                    pass
    return trovati


def scrivi(percorso, testo):
    with open(percorso + '.nuovo', 'w', encoding='utf-8', newline='\n') as f:
        f.write(testo)
    os.replace(percorso + '.nuovo', percorso)


def traduci(gioco, uscita, extra):
    from tools.recomp import gen
    fase = {'fatte': 0, 'tutte': 0}
    vera_run, vera_funzione = gen.Emitter.run, gen.Emitter.emit_function

    def run(self, chiavi):
        fase['tutte'] = len(chiavi)
        return vera_run(self, chiavi)

    def funzione(self, k):
        testo = vera_funzione(self, k)
        fase['fatte'] += 1
        if fase['fatte'] % 200 == 0:
            avanza('traduzione', min(1, 0.4 + 0.6 * fase['fatte'] / fase['tutte']))
        return testo

    gen.Emitter.run, gen.Emitter.emit_function = run, funzione
    argomenti = [gioco, uscita, '--extra', elenco('functions.txt'), '--extra', extra, '--dispatched', elenco('dispatched.txt')]
    vecchi, sys.argv = sys.argv, ['gen', *argomenti]
    avanza('traduzione', 0)
    try:
        gen.main()
    finally:
        sys.argv = vecchi
        gen.Emitter.run, gen.Emitter.emit_function = vera_run, vera_funzione


def scrivi_codice(gioco, cartella, funzioni):
    """Il C tradotto in codice/ e gli header in include/: tutto ciò che serve per compilare la libreria."""
    codice, includi = os.path.join(cartella, 'codice'), os.path.join(cartella, 'include')
    os.makedirs(codice)
    traduci(gioco, codice, funzioni)
    os.makedirs(includi)
    for f in (os.path.join(RADICE, 'runtime', 'cpu.h'), os.path.join(RADICE, 'runtime', 'modulo.h'),
              *glob.glob(os.path.join(QUI, 'include', '*.h'))):
        shutil.copy(f, includi)
    shutil.copy(os.path.join(QUI, 'collega.c'), codice)


def compila(clang, lavoro, processi):
    """Compila i file di lavoro/codice. Ogni oggetto porta nel nome l'impronta del sorgente: quelli già fatti restano."""
    codice, oggetti = os.path.join(lavoro, 'codice'), os.path.join(lavoro, 'oggetti')
    os.makedirs(oggetti, exist_ok=True)
    includi = ['-I../include', '-I../codice']
    base = hashlib.sha256()
    with open(os.path.join(codice, 'guest.h'), 'rb') as f:
        base.update(f.read())
    da_fare, tutti = [], []
    for nome in sorted(n for n in os.listdir(codice) if n.endswith('.c')):
        with open(os.path.join(codice, nome), 'rb') as f:
            testo = f.read()
        h = base.copy()
        h.update(testo)
        oggetto = '%s-%s.o' % (nome[:-2], h.hexdigest()[:16])
        tutti.append(oggetto)
        da_fare.append((len(testo), nome, oggetto))
    totale, fatto = sum(d for d, _, _ in da_fare), 0
    avanza('compilazione', 0)
    # prima i file grandi: alla fine non resta un solo processo al lavoro
    da_fare.sort(reverse=True)

    def uno(voce):
        dimensione, nome, oggetto = voce
        if not os.path.exists(os.path.join(oggetti, oggetto)):
            parziale = oggetto + '.parziale'
            opzioni = OPZIONI + (['-fno-builtin'] if nome == 'collega.c' else [])
            r, testo = esegui([clang, *opzioni, *includi, '-c', '../codice/' + nome, '-o', parziale], oggetti)
            if r:
                return nome, testo
            os.replace(os.path.join(oggetti, parziale), os.path.join(oggetti, oggetto))
        return dimensione, None

    falliti = []
    with concurrent.futures.ThreadPoolExecutor(processi) as gruppo:
        for attesa in concurrent.futures.as_completed([gruppo.submit(uno, v) for v in da_fare]):
            chi, testo = attesa.result()
            if testo is not None:
                falliti.append((chi, testo))
                if len(falliti) > 8 and processi == 1:
                    gruppo.shutdown(cancel_futures=True)
                    break
                continue
            fatto += chi
            avanza('compilazione', fatto / totale)
    return tutti, falliti


def unisci(clang, lavoro, oggetti, destinazione):
    avanza('unione', 0)
    cartella = os.path.join(lavoro, 'oggetti')
    scrivi(os.path.join(cartella, 'oggetti.txt'), '\n'.join(oggetti) + '\n')
    provvisoria = 'gioco' + SUFFISSO
    comando = [clang, '-shared', '-nostdlib', '@oggetti.txt', '-o', provvisoria]
    if WINDOWS:
        # __chkstk_ms, che il compilatore chiama nelle funzioni con molte variabili
        aiuto = sorted(glob.glob(os.path.join(os.path.dirname(os.path.dirname(clang)), 'lib', 'clang', '*', 'lib', '**',
                                              'libclang_rt.builtins*x86_64.a'), recursive=True))
        if not aiuto:
            raise Errore('compilatore', 'libclang_rt.builtins non trovata')
        comando += [aiuto[-1], '-fuse-ld=lld', '-Wl,--no-insert-timestamp', '-Wl,-s']
    elif sys.platform != 'darwin':
        comando += ['-Wl,-z,defs', '-Wl,-s']
    r, testo = esegui(comando, cartella)
    if r:
        raise Errore('compilatore', testo.strip()[-1500:])
    os.replace(os.path.join(cartella, provvisoria), destinazione)
    avanza('unione', 1)


def prepara(gioco, mancanti, processi):
    for nome in ('exheader.bin', 'code.bin', 'info.json'):
        if not os.path.exists(os.path.join(gioco, nome)):
            raise Errore('dati', nome)
    clang = compilatore()
    questa = versione_pacchetto()
    lavoro = os.path.join(gioco, 'lavoro')
    # il codice che una partita ha trovato mancante si aggiunge a quello delle volte precedenti
    funzioni = os.path.join(gioco, 'funzioni.txt')
    note = leggi_indirizzi(funzioni)
    from tools.recomp.image import Image
    immagine = Image(gioco)
    nuove = {a for a in leggi_indirizzi(mancanti) if immagine.in_text(a & ~1)}
    if nuove - note:
        scrivi(funzioni, ''.join('%x\n' % a for a in sorted(nuove | note)))
    libreria, segno_finale = os.path.join(gioco, 'gioco' + SUFFISSO), os.path.join(gioco, 'gioco.txt')
    if not nuove - note and os.path.exists(libreria) and os.path.exists(segno_finale) and \
            open(segno_finale).read().strip() == questa:
        # la partita si è fermata su un indirizzo senza codice: rifare la libreria non cambierebbe nulla
        if mancanti and os.path.exists(mancanti):
            os.remove(mancanti)
        return avanza('unione', 1)
    # (l'impronta dei file intermedi segue i file veri, non versione.txt: uno riparato fa ritradurre)
    with open(os.path.join(gioco, 'code.bin'), 'rb') as f:
        impronta = hashlib.sha256(versione().encode() + f.read() + repr(sorted(nuove | note)).encode()).hexdigest()

    segno = os.path.join(lavoro, 'tradotto.txt')
    if not os.path.exists(segno) or open(segno).read().strip() != impronta:
        shutil.rmtree(lavoro, ignore_errors=True)
        scrivi_codice(gioco, lavoro, funzioni)
        scrivi(segno, impronta)
    avanza('traduzione', 1)

    oggetti, falliti = compila(clang, lavoro, processi)
    if falliti and processi > 1:
        # quasi sempre è la memoria: si riprova un file per volta
        oggetti, falliti = compila(clang, lavoro, 1)
    if falliti:
        testo = ' | '.join('%s: %s' % (n, t.strip()[-600:]) for n, t in falliti[:3])
        raise Errore('memoria' if 'out of memory' in testo.lower() else 'compilatore', testo)
    unisci(clang, lavoro, oggetti, libreria)
    scrivi(segno_finale, questa + '\n')
    if mancanti and os.path.exists(mancanti):
        os.remove(mancanti)
    shutil.rmtree(lavoro, ignore_errors=True)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('gioco', nargs='?')
    a.add_argument('--mancanti')
    a.add_argument('--processi', type=int)
    a.add_argument('--codice')
    a.add_argument('--versione', action='store_true')
    arg = a.parse_args()
    for flusso in (sys.stdout, sys.stderr):
        flusso.reconfigure(encoding='utf-8', errors='replace')
    if arg.versione:
        return print(versione())
    if not arg.gioco:
        a.error('manca la cartella del gioco')
    processi = arg.processi
    if not processi:
        libera = memoria_libera()
        processi = max(1, min(os.cpu_count() or 1, libera // MEMORIA_PER_PROCESSO if libera else 4, 60))
    try:
        muori_insieme()
        if arg.codice:
            gioco = os.path.abspath(arg.gioco)
            return scrivi_codice(gioco, os.path.abspath(arg.codice), os.path.join(gioco, 'funzioni.txt'))
        prepara(os.path.abspath(arg.gioco), arg.mancanti and os.path.abspath(arg.mancanti), processi)
        di('FATTO')
    except Errore as e:
        di('ERRORE', e.codice, ' '.join(str(e).split()))
        sys.exit(1)
    except MemoryError:
        di('ERRORE memoria')
        sys.exit(1)
    except OSError as e:
        # 28: disco pieno (112 e 39 su Windows)
        pieno = e.errno == 28 or getattr(e, 'winerror', None) in (39, 112)
        di('ERRORE', 'disco' if pieno else 'interno', ' '.join(str(e).split()))
        sys.exit(1)
    except Exception as e:  # il launcher mostra il motivo, il registro tiene il resto
        import traceback
        traceback.print_exc()
        di('ERRORE interno', type(e).__name__, ' '.join(str(e).split()))
        sys.exit(1)


if __name__ == '__main__':
    main()
