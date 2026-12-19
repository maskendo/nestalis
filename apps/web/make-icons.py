#!/usr/bin/env python3
"""Draws Nestalis's icon (the same as theme/logo.png, as shapes) at the sizes a web app needs.

    python3 apps/web/make-icons.py apps/web/icons      (needs: pip install cairocffi)
"""
import math, sys, cairocffi as cairo

def path_octagon(c, k, cut=53, r=5):
    pts = [(61, 8), (195, 8), (248, 61), (248, 195), (195, 248), (61, 248), (8, 195), (8, 61)]
    pts = [(x * k, y * k) for x, y in pts]
    n = len(pts)
    c.new_path()
    for i in range(n):
        p0, p1, p2 = pts[i - 1], pts[i], pts[(i + 1) % n]
        def toward(a, b, d):
            l = math.hypot(b[0] - a[0], b[1] - a[1]); return (a[0] + (b[0] - a[0]) * d / l, a[1] + (b[1] - a[1]) * d / l)
        a = toward(p1, p0, r * k); b = toward(p1, p2, r * k)
        c.line_to(*a) if i else c.move_to(*a)
        c.curve_to(p1[0], p1[1], p1[0], p1[1], *b)
    c.close_path()

def rounded(c, x, y, w, h, r):
    c.new_sub_path()
    c.arc(x + w - r, y + r, r, -math.pi / 2, 0); c.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    c.arc(x + r, y + h - r, r, math.pi / 2, math.pi); c.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2); c.close_path()

def gradient(size):
    g = cairo.LinearGradient(0, 0, size, size)
    g.add_color_stop_rgb(0, 82 / 255, 148 / 255, 239 / 255)
    g.add_color_stop_rgb(1, 146 / 255, 86 / 255, 247 / 255)
    return g

def glyph(c, k, ox=0, oy=0):
    c.save(); c.translate(ox, oy)
    c.set_source_rgb(1, 1, 1)
    c.rectangle(60 * k, 60 * k, 40 * k, 136 * k); c.rectangle(60 * k, 60 * k, 136 * k, 40 * k); c.fill()
    c.set_source_rgb(225 / 255, 225 / 255, 253 / 255); rounded(c, 122 * k, 122 * k, 74 * k, 74 * k, 12 * k); c.fill()
    c.set_source_rgb(111 / 255, 127 / 255, 242 / 255); c.arc(159 * k, 159 * k, 18 * k, 0, 2 * math.pi); c.fill()
    c.restore()

def icon(size, out, maskable=False, background=None):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size); c = cairo.Context(s)
    if maskable:   # the whole square coloured, the drawing inside the safe circle
        c.set_source(gradient(size)); c.paint()
        k = size / 256; off = 0   # the drawing (60…196) sits inside the safe circle (80 %)
        glyph(c, k, off, off)
    else:
        if background:
            c.set_source_rgb(*background); c.paint()
        pad = 0.0 if not background else 0.12
        k = size * (1 - 2 * pad) / 256; c.translate(size * pad, size * pad)
        path_octagon(c, k); c.set_source(gradient(256 * k)); c.fill()
        glyph(c, k)
    s.write_to_png(out)

if __name__ == '__main__':
    d = sys.argv[1] if len(sys.argv) > 1 else '.'
    for n in (16, 32, 48, 192, 512):
        icon(n, f'{d}/icon-{n}.png')
    icon(512, f'{d}/icon-maskable-512.png', maskable=True)
    icon(192, f'{d}/icon-maskable-192.png', maskable=True)
    icon(180, f'{d}/apple-touch-icon.png', background=(16 / 255, 20 / 255, 28 / 255))
