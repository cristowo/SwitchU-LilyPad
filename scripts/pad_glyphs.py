"""Adds the PlayStation and Xbox buttons to romfs/fonts/switch_icons.ttf, at
U+E200 on, in the same cut-out style as its own. Our own drawings; the letters
are DejaVu Sans Bold's (free licence). Safe to run again: it redraws them.

    pip install fonttools pillow opencv-python matplotlib
    python scripts/pad_glyphs.py
"""
import os

import cv2
import matplotlib
import numpy as np
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

FONT = os.path.join(os.path.dirname(__file__), "..", "romfs", "fonts", "switch_icons.ttf")
BOLD = os.path.join(matplotlib.get_data_path(), "fonts/ttf/DejaVuSans-Bold.ttf")
K = 4  # drawn this much larger, then traced
CX, CY, R = 512, 389, 488  # where the font's own A, B, X, Y sit


class Pen:
    """Shapes in font units, y up; ink=0 cuts."""

    def __init__(self):
        self.im = Image.new("L", (1024 * K, 1100 * K))
        self.d = ImageDraw.Draw(self.im)

    def p(self, x, y):
        return x * K, (900 - y) * K

    def rect(self, x0, y0, x1, y1, r=0, ink=255):
        self.d.rounded_rectangle([self.p(x0, y1), self.p(x1, y0)], r * K, fill=ink)

    def circle(self, x, y, r, ink=255):
        self.d.ellipse([self.p(x - r, y + r), self.p(x + r, y - r)], fill=ink)

    def line(self, *pts, w, ink=0):
        self.d.line([self.p(*q) for q in pts], fill=ink, width=round(w * K))
        for q in pts:
            self.circle(*q, w / 2, ink)

    def text(self, s, height, ink=0):
        f = ImageFont.truetype(BOLD, round(height * K / 0.73))
        self.d.text(self.p(CX, CY), s, font=f, fill=ink, anchor="mm")

    def glyph(self):
        found, tree = cv2.findContours(np.asarray(self.im), cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
        pen = TTGlyphPen(None)
        for c, (_, _, _, parent) in zip(found, tree[0]):
            c = cv2.approxPolyDP(c, 1.6, True)[:, 0]
            if len(c) < 3:
                continue
            pts = [(round(x / K), round(900 - y / K)) for x, y in c]
            area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(pts, pts[1:] + pts[:1]))
            if (area > 0) == (parent < 0):  # outside clockwise, holes the other way
                pts.reverse()
            pen.moveTo(pts[0])
            for q in pts[1:]:
                pen.lineTo(q)
            pen.closePath()
        return pen.glyph()


def disc():
    g = Pen()
    g.circle(CX, CY, R)
    return g


def pill():
    g = Pen()
    g.rect(10, 89, 1014, 689, 300)
    return g


def named(s, trigger):
    g = Pen()
    if trigger:  # taller and rounder on top
        g.rect(10, -40, 1014, 818, 290)
        g.rect(10, -40, 1014, 440, 110)
    else:
        g.rect(10, 49, 1014, 729, 170)
    g.text(s, 400)
    return g


W = 92
circle, cross, triangle, square = disc(), disc(), disc(), disc()
circle.circle(CX, CY, 268, 0)
circle.circle(CX, CY, 268 - W, 255)
cross.line((CX - 195, CY - 195), (CX + 195, CY + 195), w=W)
cross.line((CX - 195, CY + 195), (CX + 195, CY - 195), w=W)
tri = [(CX, CY + 300), (CX + 268, CY - 165), (CX - 268, CY - 165), (CX, CY + 300)]
triangle.line(*tri, w=W)
sq = [(CX - 200, CY - 200), (CX - 200, CY + 200), (CX + 200, CY + 200), (CX + 200, CY - 200), (CX - 200, CY - 200)]
square.line(*sq, w=W)

menu, share, view = pill(), pill(), pill()
for dy in (-125, 0, 125):
    menu.line((CX - 190, CY + dy), (CX + 190, CY + dy), w=64)
share.line((CX, CY - 40), (CX, CY + 170), w=60)
share.line((CX - 95, CY + 85), (CX, CY + 180), (CX + 95, CY + 85), w=60)
share.line((CX - 190, CY + 10), (CX - 190, CY - 170), (CX + 190, CY - 170), (CX + 190, CY + 10), w=60)
view.rect(CX - 230, CY - 60, CX + 90, CY + 195, 40, 0)
view.rect(CX - 172, CY - 2, CX + 32, CY + 137, 8, 255)
view.rect(CX - 130, CY - 235, CX + 270, CY + 100, 60, 255)
view.rect(CX - 90, CY - 195, CX + 230, CY + 60, 40, 0)
view.rect(CX - 32, CY - 137, CX + 172, CY + 2, 8, 255)

GLYPHS = {0xE200: circle, 0xE201: cross, 0xE202: triangle, 0xE203: square,
          0xE20C: menu, 0xE20D: share, 0xE20E: view}
for i, (ps, xbox) in enumerate((("L1", "LB"), ("R1", "RB"), ("L2", "LT"), ("R2", "RT"))):
    GLYPHS[0xE204 + i] = named(ps, i >= 2)
    GLYPHS[0xE208 + i] = named(xbox, i >= 2)

font = TTFont(FONT)
order = font.getGlyphOrder()
for code, drawn in sorted(GLYPHS.items()):
    name = f"uni{code:04X}"
    if name not in order:
        order.append(name)
    font["glyf"][name] = g = drawn.glyph()
    g.recalcBounds(font["glyf"])
    font["hmtx"][name] = (1024, g.xMin)
    for t in font["cmap"].tables:
        if t.isUnicode():
            t.cmap[code] = name
font.setGlyphOrder(order)
font.save(FONT)
print(len(GLYPHS), "glyphs")
