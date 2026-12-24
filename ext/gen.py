#!/usr/bin/env python3
"""Draws the icon masks and tables for ext.c (writes gen.h).  Needs cairocffi, Pillow, numpy."""
import math, sys
import cairocffi as cairo, numpy as np
from PIL import Image, ImageFilter
out = open('gen.h', 'w'); out.write('/* made by gen.py */\n')
def mask(w, h, f, S=1):
    s = cairo.ImageSurface(cairo.FORMAT_A8, w, h); c = cairo.Context(s); c.set_source_rgba(1, 1, 1, 1)
    c.set_line_join(cairo.LINE_JOIN_MITER); c.set_line_cap(cairo.LINE_CAP_SQUARE); f(c)
    s.flush(); st = s.get_stride(); return np.frombuffer(bytes(s.get_data()), 'u1').reshape(h, st)[:, :w].copy()
def emit(n, a, t='unsigned char'):
    a = np.asarray(a).flatten(); out.write('static const %s %s[%d] = {\n' % (t, n, len(a)))
    for i in range(0, len(a), 24): out.write(','.join(str(int(x)) for x in a[i:i + 24]) + ',\n')
    out.write('};\n')
def poly(c, p, close=True):
    c.move_to(*p[0]); [c.line_to(*q) for q in p[1:]]
    if close: c.close_path()
N = 46
def music(c):                                   # an angular pair of notes
    c.set_line_width(3.4)
    poly(c, [(15.5, 34), (15.5, 11.5), (21, 6.5), (38.5, 6.5), (38.5, 28.5)], False); c.stroke()
    c.rectangle(17, 13.2, 20, 4); c.fill()
    for x, y in ((5, 30), (28, 24.5)):
        poly(c, [(x + 4, y), (x + 12.2, y), (x + 12.2, y + 6), (x + 8, y + 10), (x, y + 10), (x, y + 4)]); c.fill()
def settings(c):                                # hex nut with sliders cut out
    m = N / 2
    def hexa(r): poly(c, [(m + r * math.cos(math.radians(60 * i)), m + r * math.sin(math.radians(60 * i))) for i in range(6)])
    c.set_line_width(3.2); hexa(20); c.stroke()
    c.set_line_width(2.6)
    for y, k in ((15.5, 28), (23, 18), (30.5, 26)):
        c.move_to(13.5, y); c.line_to(32.5, y); c.stroke()
        c.rectangle(k - 2.6, y - 3.6, 5.2, 7.2); c.fill()
def stats(c):                                   # rising blocks and a pulse
    for i, h in enumerate((8, 14, 11, 21)):
        x = 6 + i * 9.2
        n = int(h // 4) + 1
        for j in range(n): c.rectangle(x, 38 - j * 4.4 - 3, 6.6, 3)
        c.fill()
    c.set_line_width(2.4); poly(c, [(3, 14), (12, 14), (16, 6), (22, 18), (26, 10), (29, 14), (43, 14)], False); c.stroke()
    c.rectangle(4, 41, 38, 1.8); c.fill()
def play(c):                                    # cut-corner play with an echo
    c.set_line_width(3)
    poly(c, [(9, 7), (14, 7), (36, 21), (36, 25), (14, 39), (9, 39)]); c.fill()
    c.set_line_width(2.6); poly(c, [(24, 6), (42, 18.5), (42, 27.5), (24, 40)], False); c.stroke()
for n, f in (('ic_music', music), ('ic_settings', settings), ('ic_stats', stats), ('ic_play', play)):
    a = mask(N, N, f); emit(n, a)
    b = Image.new('L', (N + 18, N + 18)); b.paste(Image.fromarray(a), (9, 9)); b = np.asarray(b.filter(ImageFilter.GaussianBlur(4.2))).astype(float)
    emit(n + '_g', np.clip(b * 1.5, 0, 255)[::2, ::2])
def moon(c):
    c.arc(48, 48, 40, 0, 7); c.fill(); c.set_operator(cairo.OPERATOR_CLEAR); c.arc(63, 38, 36, 0, 7); c.fill()
emit('ic_moon', mask(96, 96, moon))
def pod(c):                                     # an iPod, outline
    c.set_line_width(2.4); r = 6
    def rr(x, y, w, h, r):
        c.new_sub_path(); c.arc(x + w - r, y + r, r, -math.pi / 2, 0); c.arc(x + w - r, y + h - r, r, 0, math.pi / 2); c.arc(x + r, y + h - r, r, math.pi / 2, math.pi); c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi); c.close_path()
    rr(1.5, 1.5, 43, 69, 7); c.stroke(); rr(8, 8, 30, 22, 2); c.stroke()
    c.arc(23, 50, 13, 0, 7); c.stroke(); c.arc(23, 50, 4.4, 0, 7); c.fill()
emit('ic_pod', mask(46, 72, pod))
def pc(c):                                      # a computer screen, outline
    c.set_line_width(2.4)
    def rr(x, y, w, h, r):
        c.new_sub_path(); c.arc(x + w - r, y + r, r, -math.pi / 2, 0); c.arc(x + w - r, y + h - r, r, 0, math.pi / 2); c.arc(x + r, y + h - r, r, math.pi / 2, math.pi); c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi); c.close_path()
    rr(1.5, 1.5, 73, 49, 5); c.stroke(); c.rectangle(31, 52, 14, 9); c.fill(); rr(20, 60, 36, 5, 2.4); c.fill()
    for i, w in enumerate((30, 44, 22, 36)): c.rectangle(12, 12 + i * 8.4, w, 2.6)
    c.fill()
emit('ic_pc', mask(76, 68, pc))
emit('sin_t', [round(16384 * math.sin(2 * math.pi * i / 256)) for i in range(256)], 'short')
out.close()
