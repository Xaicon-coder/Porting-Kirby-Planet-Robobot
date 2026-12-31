#!/usr/bin/env python3
"""Ritardo dei comandi, dal tasto all'immagine consegnata al sistema, con un nostro programma per 3DS e senza il gioco.

    python3 planetport/prova_ritardo.py [--lettura <ms>] [--pressioni <n>] [--programma <eseguibile>] [NOME=valore ...]

Serve clang con lld (su Windows quello di MSYS2 CLANG64). Apre la finestra vera per circa mezzo secondo a pressione.
NOME=valore: variabili d'ambiente, per esempio RECOMP_NOVSYNC=1, o impostazioni con la minuscola, per esempio vsync=0.
Il programma misurato legge i tasti <ms> millisecondi dopo il VBlank. L'originale mostrerebbe l'immagine al VBlank dopo.
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile

QUI = os.path.dirname(os.path.abspath(__file__))
MOTORE = os.path.join(os.path.dirname(QUI), 'engine')
BASE = 0x100000


def pagina(n):
    return (n + 0xFFF) & ~0xFFF


def compila(lettura, cartella):
    """Il 3dsx: una sola parte con codice e costanti, già all'indirizzo giusto, e una pagina vuota per i dati."""
    elf, binario = os.path.join(cartella, 'ritardo.elf'), os.path.join(cartella, 'ritardo.bin')
    legame = os.path.join(cartella, 'ritardo.ld')
    with open(legame, 'w') as f:
        f.write('SECTIONS { . = 0x%x; .text : { *(.text._start) *(.text*) } . = 0x%x; .rodata : { *(.rodata*) LONG(0) }\n'
                '. = 0x%x; .data : { *(.data*) *(.bss*) *(COMMON) LONG(0) } /DISCARD/ : { *(.ARM*) *(.comment) } }\n'
                % (BASE, BASE + 0x1000, BASE + 0x2000))
    subprocess.run(['clang', '--target=arm-none-eabi', '-mcpu=mpcore', '-marm', '-mfloat-abi=soft', '-O1', '-ffreestanding',
                    '-fno-builtin', '-fno-pic', '-ffunction-sections', '-nostdlib', '-fuse-ld=lld', '-Wno-return-type',
                    '-DLETTURA=%d' % lettura, '-Wl,-T,' + legame, '-Wl,-e,_start', '-o', elf,
                    os.path.join(QUI, 'prova_ritardo', 'main.c')], check=True)
    subprocess.run(['llvm-objcopy', '-O', 'binary', elf, binario], check=True)
    with open(binario, 'rb') as f:
        tutto = f.read().ljust(0x3000, b'\0')
    dove = os.path.join(cartella, 'ritardo%d.3dsx' % lettura)
    with open(dove, 'wb') as f:
        f.write(b'3DSX' + struct.pack('<HHIIIIII', 32, 8, 0, 0, 0x1000, 0x800, 0x1000, 0) + bytes(24))
        f.write(tutto[:0x1000] + tutto[0x1000:0x1800] + tutto[0x2000:0x3000])
    return dove


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--lettura', type=int, default=0)
    a.add_argument('--pressioni', type=int, default=60)
    a.add_argument('--programma', help='un eseguibile già compilato, invece di ricompilare')
    a.add_argument('altre', nargs='*', metavar='NOME=valore')
    arg = a.parse_args()
    nome = 'ritardo%d' % arg.lettura
    eseguibile = os.path.abspath(arg.programma) if arg.programma else os.path.join(MOTORE, 'build-' + nome, nome + ('.exe' if os.name == 'nt' else ''))
    with tempfile.TemporaryDirectory(prefix='planetport-', ignore_cleanup_errors=True) as c:
        if not arg.programma:
            subprocess.run([sys.executable, os.path.join(MOTORE, 'tools', 'port.py'), compila(arg.lettura, c), nome, '--force'],
                           check=True, stdout=subprocess.DEVNULL)
        ambiente = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'GPU_'))}
        ambiente.update(SDL_AUDIO_DRIVER='dummy', RECOMP_LAG='A@200/120:%d' % arg.pressioni, RECOMP_LAG_EXIT='1',
                        RECOMP_FRAMES='1000000')  # (senza, si apre il launcher)
        opzioni = {}
        for v in arg.altre:
            chiave, valore = v.split('=', 1)
            (opzioni if chiave.islower() else ambiente)[chiave] = valore
        dati = os.path.join(MOTORE, 'data', nome)
        if opzioni:
            with open(os.path.join(dati, 'info.json')) as f:
                titolo = f.read()
            import json
            import re
            salvataggi = os.path.join(c, 'save', re.sub('^0x', '', str(json.loads(titolo).get('program_id', '0'))))
            os.makedirs(salvataggi)
            with open(os.path.join(salvataggi, 'settings.ini'), 'w') as f:
                f.writelines('%s=%s\n' % v for v in opzioni.items())
        r = subprocess.run([eseguibile, dati], cwd=c, env=ambiente, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                           errors='replace', timeout=60 + arg.pressioni * 2)
    righe = [x for x in r.stdout.splitlines() if '[lag]' in x or 'vsync' in x]
    print('\n'.join(righe) or r.stdout)
    if r.returncode or not any('handed over' in x for x in righe):
        sys.exit('ERRORE: nessuna misura (codice %d)' % r.returncode)


if __name__ == '__main__':
    main()
