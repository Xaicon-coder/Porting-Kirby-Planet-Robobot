#!/usr/bin/env python3
"""Prova i comandi di movimento con sensori finti: python3 planetport/prova_movimento.py (servono clang++ e SDL 3)"""
import os
import subprocess
import tempfile

QUI = os.path.dirname(os.path.abspath(__file__))
MOTORE = os.path.join(os.path.dirname(QUI), 'engine', 'runtime')

with tempfile.TemporaryDirectory(prefix='planetport-') as t:
    flag = subprocess.run(['pkg-config', '--cflags', '--libs', 'sdl3'], stdout=subprocess.PIPE, text=True, check=True).stdout.split()
    programma = os.path.join(t, 'prova')
    subprocess.run(['clang++', '-std=c++20', '-O2', '-Wall', '-I' + MOTORE, os.path.join(QUI, 'prova_movimento.cpp'),
                    os.path.join(MOTORE, 'motion.cpp'), *flag, '-o', programma], check=True)
    subprocess.run([programma], check=True)
