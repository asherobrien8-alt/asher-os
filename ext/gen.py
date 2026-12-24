#!/usr/bin/env python3
"""Draws the icon masks and tables for ext.c (writes gen.h).  Needs cairocffi, Pillow, numpy."""
import math, sys
import cairocffi as cairo, numpy as np
from PIL import Image, ImageFilter
out = open('gen.h', 'w'); wheel = open('gen_wheel.h', 'w'); out.write('/* made by gen.py */\n')
def mask(w, h, f, S=1):
    s = cairo.ImageSurface(cairo.FORMAT_A8, w, h); c = cairo.Context(s); c.set_source_rgba(1, 1, 1, 1)
    c.set_line_join(cairo.LINE_JOIN_MITER); c.set_line_cap(cairo.LINE_CAP_SQUARE); f(c)
    s.flush(); st = s.get_stride(); return np.frombuffer(bytes(s.get_data()), 'u1').reshape(h, st)[:, :w].copy()
def emit(n, a, t='unsigned char', out=out):
    a = np.asarray(a).flatten(); out.write('static const %s %s[%d] = {\n' % (t, n, len(a)))
    for i in range(0, len(a), 24): out.write(','.join(str(int(x)) for x in a[i:i + 24]) + ',\n')
    out.write('};\n')
def poly(c, p, close=True):
    c.move_to(*p[0]); [c.line_to(*q) for q in p[1:]]
    if close: c.close_path()
N = 34                                          # Retro V2's main screen: solid, soft corners
def rr(c, x, y, w, h, r):
    c.new_sub_path(); c.arc(x + w - r, y + r, r, -math.pi / 2, 0); c.arc(x + w - r, y + h - r, r, 0, math.pi / 2); c.arc(x + r, y + h - r, r, math.pi / 2, math.pi); c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi); c.close_path()
def soft(c): c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_cap(cairo.LINE_CAP_ROUND)
def music(c):
    soft(c); c.set_line_width(3)
    poly(c, [(11.5, 25), (11.5, 7.5), (27.5, 4.5), (27.5, 21.5)], False); c.stroke()
    c.set_line_width(5); c.move_to(12.5, 9.4); c.line_to(26.5, 6.8); c.stroke()
    for x, y in ((8.2, 25.6), (24.2, 22.2)): c.save(); c.translate(x, y); c.rotate(-.3); c.scale(5.2, 4.2); c.arc(0, 0, 1, 0, 7); c.fill(); c.restore()
def settings(c):
    m = N / 2; p = []
    for i in range(8):
        for d, r in ((-15, 11), (-9, 15), (9, 15), (15, 11)): a = math.radians(i * 45 + d); p.append((m + r * math.cos(a), m + r * math.sin(a)))
    soft(c); c.set_line_width(1.6); poly(c, p); c.fill_preserve(); c.stroke()
    c.set_operator(cairo.OPERATOR_CLEAR); c.arc(m, m, 5.2, 0, 7); c.fill()
def stats(c):
    for x, h in ((3.5, 11), (11, 19), (18.5, 15), (26, 26)): rr(c, x, 30.5 - h, 5, h, 2); c.fill()
def play(c):
    soft(c); c.set_line_width(5); poly(c, [(10, 7), (27, 17), (10, 27)]); c.fill_preserve(); c.stroke()
for n, f in (('ic_music', music), ('ic_settings', settings), ('ic_stats', stats), ('ic_play', play)): emit(n, mask(N, N, f))
yy, xx = np.mgrid[0:72, 0:72] - 35.5             # the loading wheel: how far out and which way each dot is
emit('wh_dist', np.clip(np.hypot(xx, yy) * 5, 0, 255).round(), out=wheel)
emit('wh_ang', (np.arctan2(xx, -yy) / (2 * math.pi) * 256).round() % 256, out=wheel)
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
out.close(); wheel.close()
