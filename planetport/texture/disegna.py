"""Disegna le lettere da cui impara la rete che ingrandisce le scritte (engine/runtime/gpu/vk_texnet.cpp).

  python disegna.py <seme> <quante> <cartella>

Usa i caratteri liberi installati (su Ubuntu: fonts-mplus fonts-quicksand fonts-comfortaa fonts-dosis). Niente viene da
un gioco: è una regola del progetto. Servono numpy e pillow.
"""

import numpy as np, sys, os, random, subprocess
from PIL import Image, ImageDraw, ImageFont, ImageFilter

FN = [
    f
    for f in subprocess.check_output("fc-list : file | cut -d: -f1", shell=True, text=True).split('\n')
    if f.endswith(('otf', 'ttf')) and 'Thin' not in f and 'ExtraLight' not in f and 'Fantasma' not in f
]
BOLD = [f for f in FN if any(k in f for k in ('Bold', 'Black', 'Heavy'))]
CH = 'aaabcdeeefghiiijklmnooopqrsstttuuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789àèéìòùäöüßñçêâ!?&%.,:;()+-/'
R = random


def font(px):
    for _ in range(9):
        try:
            return ImageFont.truetype(R.choice(BOLD if R.random() < 0.75 else FN), max(4, int(px)))
        except Exception:
            pass


SS = 2
N = 256


def textmask(M, lr, rounded=None):
    """coverage mask M x M; lr: letter size in low-res texels (4 output px each); returns mask, outline mask"""
    k = M // N * 4
    m = Image.new('L', (M, M))
    o = Image.new('L', (M, M))
    d = ImageDraw.Draw(m)
    e = ImageDraw.Draw(o)
    f = font(lr * k)
    sw = int(R.uniform(1, 3.2) * k)
    y = R.uniform(-lr, 0) * k
    while y < M:
        x = R.uniform(-lr, 0) * k
        while x < M:
            t = R.choice(CH)
            p = (x, y)
            d.text(p, t, 255, font=f)
            e.text(p, t, 255, font=f, stroke_width=sw)
            x += f.getlength(t) + R.uniform(1, 5) * k * (1 if R.random() < 0.8 else 0)
        y += lr * k * R.uniform(1.1, 1.5)
    return m, o


def letters():
    M = N * SS
    m, o = textmask(M, R.uniform(9, 24))
    im = o if R.random() < 0.35 else m
    if R.random() < 0.3:  # rounded corners like the round game faces
        im = im.filter(ImageFilter.GaussianBlur(R.uniform(2, 6)))
        im = im.point(lambda v: max(0, min(255, (v - 128) * 6 + 128)))
    if R.random() < 0.08:
        im = im.filter(ImageFilter.GaussianBlur(R.uniform(3, 20)))
    return np.asarray(im.resize((N, N), Image.BOX))[..., None]


if __name__ == '__main__':
    seed, n = int(sys.argv[1]), int(sys.argv[2])
    R.seed(seed)
    np.random.seed(seed)
    np.save(os.path.join(sys.argv[3], f'letters_{seed}.npy'), np.stack([letters() for _ in range(n)]))
