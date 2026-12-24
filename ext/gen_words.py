#!/usr/bin/env python3
"""Nocturne's large italic words as pictures (writes gen_words.h).  usage: gen_words.py fraunces-italic.ttf"""
import sys, numpy as np
from PIL import Image, ImageDraw, ImageFont
F = ImageFont.truetype(sys.argv[1], 23); H, BASE = 30, 21
W = [('AM', 'am'), ('PM', 'pm'), ('PLAYING', 'Playing'), ('PCT', '%'), ('GBFREE', 'GB free'), ('UNPLUG', 'to unplug'), ('DONE', 'done')]
o = open('gen_words.h', 'w'); o.write('/* made by gen_words.py */\n#define WORD_H %d\n#define WORD_BASE %d\nenum { %s };\n' % (H, BASE, ', '.join('W_' + n for n, _ in W)))
ws = []
for n, t in W:
    w = int(F.getlength(t)) + 6; i = Image.new('L', (w, H)); ImageDraw.Draw(i).text((2, BASE), t, font=F, fill=255, anchor='ls'); a = np.asarray(i).flatten(); ws.append(w)
    o.write('static const unsigned char w_%s[] = {%s};\n' % (n, ','.join(map(str, a))))
o.write('static const struct { short w; const unsigned char *m; } words[] = { %s };\n' % ', '.join('{%d, w_%s}' % (w, n) for w, (n, _) in zip(ws, W)))
