#!/usr/bin/env python3
"""Prova le attese brevi del kernel: python3 planetport/prova_attese.py [vecchia] (serve clang++)"""
import os
import subprocess
import sys
import tempfile

QUI = os.path.dirname(os.path.abspath(__file__))
MOTORE = os.path.join(os.path.dirname(QUI), 'engine', 'runtime')

with tempfile.TemporaryDirectory(prefix='planetport-') as t:
    programma = os.path.join(t, 'prova.exe')
    subprocess.run(['clang++', '-std=c++20', '-O2', '-Wall', '-I' + MOTORE, os.path.join(QUI, 'prova_attese.cpp'),
                    os.path.join(MOTORE, 'alarm.cpp'), *(['-lwinmm'] if os.name == 'nt' else ['-pthread']), '-o', programma], check=True)
    sys.exit(subprocess.run([programma, *sys.argv[1:]]).returncode)
