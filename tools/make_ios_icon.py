#!/usr/bin/env python3
"""The app's icon: the mirror ball over the outrun road, as on the FM-1's boot screen."""
import math
import cairocffi as c
S = 1024
s = c.ImageSurface(c.FORMAT_RGB24, S, S); g = c.Context(s)
def rgb(h, a=1): g.set_source_rgba((h >> 16) / 255, (h >> 8 & 255) / 255, (h & 255) / 255, a)
rgb(0x07060C); g.paint()
rgb(0xA58BFF, .85); g.set_line_width(7)
for x in range(-9, 10): g.move_to(512 + x * 46, 690); g.line_to(512 + x * 230, S); g.stroke()
for k in range(7): y = 690 + 334 * (k / 6.4) ** 1.9; g.move_to(0, y); g.line_to(S, y); g.stroke()
R, X, Y = 215, 512, 420
for i in range(8):
    a = i * math.pi / 4 + .2; rgb(0xFF5FB8 if i % 2 else 0xFFD23F); g.set_line_width(20 if i % 2 else 15)
    g.move_to(X + math.cos(a) * R * 1.25, Y + math.sin(a) * R * 1.25); g.line_to(X + math.cos(a) * R * 1.6, Y + math.sin(a) * R * 1.6); g.stroke()
def ell(y, rx, ry): g.save(); g.translate(X, Y + y); g.scale(rx, ry); g.new_path(); g.arc(0, 0, 1, 0, 2 * math.pi); g.restore()
ell(0, R, R); rgb(0x07060C); g.fill_preserve(); rgb(0x3FE3D0); g.set_line_width(20); g.stroke(); g.set_line_width(12); rgb(0x3FE3D0, .8)
for y in (-.62, -.22, .22, .62): ell(R * y, R * math.sqrt(1 - y * y), R * .15); g.stroke()
for k in (.35, .75): ell(0, R * k, R); g.stroke()
s.write_to_png("ios/Notturno/Risorse/Assets.xcassets/AppIcon.appiconset/icona.png")
