"""Draws romfs/icons/whitelily, the white icon pack: solid shapes with the
details cut out. Our own drawings; one colour, so the menu inks them to suit
the theme. Run again after a change: it redraws them all.

    pip install pillow opencv-python numpy
    python scripts/white_icons.py
"""
import json
import math
import os

import cv2
import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(__file__), "..", "romfs", "icons", "whitelily")
K = 4  # drawn this much larger
N = 256 * K
YY, XX = np.mgrid[0:N, 0:N].astype(np.float32) / K
FIT = 228  # the longest side of every icon, of 256


# Every shape is a mask over a 256x256 square, y down; a | b joins, a & ~b cuts.
def circle(x, y, r):
    return (XX - x) ** 2 + (YY - y) ** 2 <= r * r


def ellipse(x, y, a, b, deg=0):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    u, v = (XX - x) * c + (YY - y) * s, -(XX - x) * s + (YY - y) * c
    return (u / a) ** 2 + (v / b) ** 2 <= 1


def rect(x0, y0, x1, y1, r=0):
    dx = np.maximum(np.maximum(x0 + r - XX, XX - x1 + r), 0)
    dy = np.maximum(np.maximum(y0 + r - YY, YY - y1 + r), 0)
    return (dx * dx + dy * dy <= r * r) if r else ((XX >= x0) & (XX <= x1) & (YY >= y0) & (YY <= y1))


def line(w, *pts):
    """Round-ended strokes through pts."""
    m = np.zeros((N, N), bool)
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        dx, dy = bx - ax, by - ay
        t = np.clip(((XX - ax) * dx + (YY - ay) * dy) / (dx * dx + dy * dy or 1), 0, 1)
        m |= (XX - ax - t * dx) ** 2 + (YY - ay - t * dy) ** 2 <= (w / 2) ** 2
    return m


def arc(x, y, r, w, a0, a1):
    """A round-ended arc; degrees clockwise from the right."""
    n = 40
    return line(w, *[(x + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
                      y + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)])


def grow(m, r):
    """Fatter by r (thinner if negative)."""
    k = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * round(abs(r) * K) + 1,) * 2)
    return (cv2.dilate if r > 0 else cv2.erode)(m.astype(np.uint8), k).astype(bool)


def poly(r, *pts):
    """A polygon with its corners rounded to r."""
    m = np.zeros((N, N), np.uint8)
    cv2.fillPoly(m, [np.round(np.array(pts) * K).astype(np.int32)], 1)
    return grow(grow(m, -r), r) if r else m.astype(bool)


def petal(x, y, length, width, deg):
    """A petal from (x, y) outwards; degrees clockwise from up."""
    # Two circles crossing: pointed at both ends.
    h = length / 2
    rad = (h * h + (width / 2) ** 2) / width
    c, s = math.sin(math.radians(deg)), -math.cos(math.radians(deg))
    mx, my, off = x + c * h, y + s * h, rad - width / 2
    return circle(mx - s * off, my + c * off, rad) & circle(mx + s * off, my - c * off, rad)


def turn(m, deg):
    M = cv2.getRotationMatrix2D((N / 2, N / 2), -deg, 1)
    return cv2.warpAffine(m.astype(np.uint8) * 255, M, (N, N)) > 127


def lily(x, y, s, gap=5):
    """A water lily seen from the side, s wide, its foot at (x, y)."""
    m = np.zeros((N, N), bool)
    for d, l, w in ((-78, .5, .2), (78, .5, .2), (-46, .56, .25), (46, .56, .25), (0, .62, .3)):
        p = petal(x, y, s * l, s * w, d)
        m = (m & ~grow(p, gap)) | p
    return m


def pad(x, y, r, deg=-45, open_=26):
    """A lily pad from above, with its notch."""
    a = np.degrees(np.arctan2(YY - y, XX - x))
    d = np.abs((a - deg + 180) % 360 - 180)
    m = circle(x, y, r) & ~((d < open_) & ~circle(x, y, r * .12))
    return grow(grow(m, -5), 5)


def frog(x, y, s):
    """The frog's head, s wide."""
    u = s / 200
    m = ellipse(x, y + 16 * u, 100 * u, 66 * u) | circle(x - 52 * u, y - 44 * u, 34 * u) | circle(x + 52 * u, y - 44 * u, 34 * u)
    m &= ~(circle(x - 52 * u, y - 44 * u, 15 * u) | circle(x + 52 * u, y - 44 * u, 15 * u))
    return m & ~arc(x, y - 18 * u, 66 * u, 13 * u, 38, 142)


def star(x, y, R, r, n=5, round_=6):
    return poly(round_, *[(x + (R if i % 2 == 0 else r) * math.sin(math.pi * i / n),
                           y - (R if i % 2 == 0 else r) * math.cos(math.pi * i / n)) for i in range(2 * n)])


def spark(x, y, r):
    m = (abs(XX - x) / r) ** .55 + (abs(YY - y) / r) ** .55 <= 1
    return grow(m, 2.5)


def settings():
    m = circle(128, 128, 72)
    for i in range(8):
        a = i * math.pi / 4
        c, s = math.cos(a), math.sin(a)
        m |= poly(12, *[(128 + x * c - y * s, 128 + x * s + y * c) for x, y in ((-25, -60), (-21, -98), (21, -98), (25, -60), (25, 0), (-25, 0))])
    m = ~grow(grow(~m, -5), 5)  # the valleys, round too
    return m & ~(circle(128, 128, 41) & ~circle(128, 128, 21))


def controller():
    m = poly(0, (39, 18), (97, 18), (107, 26), (151, 26), (161, 18), (219, 18), (240, 151), (18, 151))
    m = grow(grow(m & ~poly(0, (103, 111), (155, 111), (185, 160), (73, 160)), -23), 23) | rect(80, 26, 178, 100)
    m = ~grow(grow(~m, -14), 14) & (YY > 18) | m
    m &= ~(line(14, (64, 69), (92, 69)) | line(14, (78, 55), (78, 83)))
    return m & ~(circle(164, 81, 11) | circle(189, 58, 11))


def album():  # photos in a pile, a pond in the first
    back = turn(rect(52, 34, 214, 170, 20), 9)
    front = rect(22, 76, 204, 222, 22)
    land = poly(5, (40, 204), (88, 140), (118, 176), (142, 150), (186, 204)) | circle(156, 116, 14)
    return (back & ~grow(front, 10)) | (front & ~land)


def covers():  # box art, one behind the other
    a, b, c = turn(rect(30, 62, 120, 194, 14), -10), turn(rect(136, 62, 226, 194, 14), 10), rect(74, 40, 182, 210, 16)
    c_ = c & ~(lily(128, 142, 78, 4) | rect(94, 170, 162, 182, 6))
    return ((a | b) & ~grow(c, 10)) | c_


def cartridge():
    m = rect(42, 22, 214, 214, 24) | rect(66, 200, 190, 236, 10)
    m &= ~(rect(64, 62, 192, 178, 14) | rect(92, 36, 164, 46, 5))
    for x in (88, 114, 140, 166):
        m &= ~rect(x - 5, 212, x + 5, 240)
    return m | frog(128, 122, 88)


def carousel():
    side = rect(12, 74, 64, 182, 14) | rect(192, 74, 244, 182, 14)
    return side | (rect(78, 36, 178, 220, 20) & ~(rect(95, 54, 161, 150, 9) | rect(106, 176, 150, 188, 6)))


def grid():
    m = np.zeros((N, N), bool)
    for i in range(9):
        m |= rect(24 + i % 3 * 74, 24 + i // 3 * 74, 84 + i % 3 * 74, 84 + i // 3 * 74, 18)
    return m


def picture():
    m = rect(24, 34, 232, 222, 26) & ~rect(44, 54, 212, 202, 12)
    return m | poly(6, (58, 190), (104, 122), (134, 162), (158, 134), (198, 190)) | circle(164, 92, 16)


def folder():  # with the lily on it
    m = rect(20, 72, 236, 218, 24) | rect(20, 42, 118, 150, 22) | poly(0, (100, 42), (134, 74), (90, 90))
    return m & ~lily(128, 178, 110, 5)


def home():
    m = poly(11, (120, 8), (229, 104), (213, 114), (27, 114), (11, 104)) | rect(165, 23, 194, 90, 8)
    door = rect(96, 146, 144, 200) | circle(120, 146, 24)
    return m | poly(11, (45, 90), (195, 90), (195, 193), (45, 193)) & ~door


def lock():  # a drop for a keyhole
    m = rect(40, 108, 216, 236, 30) | (rect(68, 20, 188, 190, 60) & ~rect(94, 46, 162, 190, 34))
    drop = circle(128, 180, 20) | poly(3, (128, 134), (147, 174), (109, 174))
    return (m | rect(40, 108, 216, 236, 30)) & ~drop


def medal():
    rib = poly(6, (74, 130), (40, 226), (76, 214), (98, 242), (128, 160)) | poly(6, (182, 130), (216, 226), (180, 214), (158, 242), (128, 160))
    disc = circle(128, 98, 82)
    return (rib & ~grow(disc, 9)) | (disc & ~star(128, 98, 50, 24))


def person():
    m = circle(128, 46, 27) | line(30, (36, 92), (104, 106), (152, 106), (220, 92))
    return m | poly(8, (92, 94), (164, 94), (158, 160), (98, 160)) | line(30, (110, 150), (84, 226)) | line(30, (146, 150), (172, 226))


def storage():  # a memory card
    m = poly(16, (46, 60), (92, 16), (210, 16), (210, 240), (46, 240))
    for x in (102, 132, 162):
        m &= ~rect(x - 2, 34, x + 13, 74, 6)
    return m & ~(line(17, (128, 110), (128, 182)) | line(17, (94, 152), (128, 186), (162, 152)))


def sound():
    m = poly(10, (18, 92), (62, 92), (126, 36), (126, 220), (62, 164), (18, 164))
    return m | arc(122, 128, 46, 20, -44, 44) | arc(122, 128, 90, 20, -46, 46)


def screen():  # the sun coming up in it: brightness and themes
    m = rect(16, 36, 240, 186, 24) | rect(106, 180, 150, 216) | rect(76, 206, 180, 228, 11)
    sun = (circle(128, 160, 32) & (YY < 156)) | line(11, (128, 72), (128, 100))
    for s in (-1, 1):
        sun |= line(11, (128 + s * 58, 92), (128 + s * 42, 110)) | line(11, (128 + s * 84, 136), (128 + s * 60, 143))
    return m & ~(sun & rect(36, 56, 220, 156))


def wifi(): # ripples; the last is a drop
    m = circle(128, 204, 20) | poly(3, (128, 160), (146, 198), (110, 198))
    return m | arc(128, 200, 78, 24, -134, -46) | arc(128, 200, 130, 24, -134, -46) | (arc(128, 200, 178, 0, -90, -90))


def bluetooth():
    m = ellipse(128, 128, 82, 114)
    return m & ~line(17, (92, 94), (162, 164), (128, 198), (128, 58), (162, 92), (92, 162))


def moon():
    m = circle(120, 134, 104) & ~circle(168, 92, 84)
    return grow(grow(m, -5), 5) | spark(182, 92, 44)


def about():  # an i on a lily pad
    return pad(128, 128, 112, -42, 15) & ~(circle(110, 82, 14) | line(24, (110, 122), (110, 178)))


def palette():
    m = circle(118, 108, 93) & ~poly(17, (103, 98), (250, 147), (190, 240))
    m = grow(grow(m, -8), 8)
    for x, y, r in ((110, 52, 14), (161, 67, 14), (68, 83, 15), (60, 127, 7), (94, 160, 15)):
        m &= ~circle(x, y, r)
    return m


def shop():
    m = poly(17, (43, 62), (189, 62), (208, 195), (24, 195))
    return m | (circle(116, 57, 45) | rect(71, 57, 161, 70)) & ~(circle(116, 57, 30) | rect(86, 57, 146, 80)) & (YY < 70)


def shapes():
    heart = circle(168, 170, 24) | circle(206, 170, 24) | poly(0, (147, 183), (227, 183), (187, 230))
    heart = grow(grow(heart, 4), -4)
    flower = circle(188, 70, 16)
    for i in range(6):
        flower |= circle(188 + 29 * math.sin(i * math.pi / 3), 70 - 29 * math.cos(i * math.pi / 3), 19)
    drop = circle(70, 84, 37) | poly(4, (70, 18), (104, 72), (36, 72))
    return drop | (flower & ~circle(188, 70, 12)) | rect(32, 148, 108, 224, 20) | heart


def change():
    m = arc(128, 128, 84, 28, 200, 318) | arc(128, 128, 84, 28, 20, 138)
    tip = poly(5, (222, 26), (222, 112), (140, 100))
    return m & ~grow(tip | turn(tip, 180), 0) | tip | turn(tip, 180)


def sparkles():
    return spark(100, 148, 104) | spark(200, 62, 56) | spark(204, 206, 42)


def rocket():  # a game that starts
    hull = grow(grow(circle(228, 128, 150) & circle(28, 128, 150) & (YY < 176), -5), 5)
    fins = poly(8, (84, 120), (44, 160), (44, 204), (96, 180)) | poly(8, (172, 120), (212, 160), (212, 204), (160, 180))
    flame = poly(8, (104, 190), (152, 190), (128, 250))
    return turn((hull & ~circle(128, 102, 20)) | ((fins | flame) & ~grow(hull, 9)), 45)


def size():
    m = rect(22, 22, 234, 234, 44)
    a = line(18, (92, 164), (164, 92)) | line(18, (118, 78), (178, 78), (178, 138)) | line(18, (78, 118), (78, 178), (138, 178))
    return m & ~a


def widget():
    clock = circle(180, 76, 54) & ~line(13, (180, 46), (180, 78), (200, 90))
    return rect(22, 22, 112, 234, 24) & ~(rect(42, 48, 92, 62, 7) | rect(42, 78, 78, 92, 7)) | clock | rect(128, 146, 234, 234, 24)


def power():
    return line(28, (128, 26), (128, 116)) | arc(128, 138, 88, 28, -52, 232)


def bolt():
    return poly(9, (152, 10), (50, 146), (118, 146), (100, 246), (206, 104), (138, 104))


def music():
    m = line(24, (100, 192), (100, 46), (206, 28), (206, 170)) | poly(4, (90, 40), (216, 18), (216, 74), (90, 98))
    return m | ellipse(74, 196, 40, 31, -18) | ellipse(180, 174, 40, 31, -18)


def spotify():
    m = circle(128, 128, 114)
    return m & ~(arc(118, 246, 158, 20, -118, -54) | arc(118, 246, 122, 17, -116, -55) | arc(118, 246, 90, 14, -114, -56))


def youtube():
    return rect(14, 48, 242, 208, 46) & ~poly(7, (102, 86), (102, 170), (176, 128))


def profile():  # who plays
    head = circle(128, 62, 47)
    return head | (poly(8, *[(128 + 92 * math.cos(math.pi * i / 60), 190 - 76 * math.sin(math.pi * i / 60)) for i in range(61)]) & ~grow(head, 11))


def battery(level):
    m = rect(14, 66, 222, 190, 30) & ~rect(32, 84, 204, 172, 14) | rect(228, 104, 244, 152, 7)
    for i in range(level):
        m |= rect(43 + i * 39, 95, 74 + i * 39, 161, 8)
    return m


ICONS = {
    "settings": settings, "controller": controller, "album": album, "mii_editor": profile, "power": power, "themes": palette,
    "music": music, "spotify": spotify, "youtube": youtube, "wifi": wifi, "charging": bolt, "bluetooth": bluetooth,
    "grid": grid, "covers": covers, "cartridge": cartridge, "carousel": carousel, "picture": picture, "folder": folder,
    "home": home, "lock": lock, "medal": medal, "person": person, "storage": storage, "sound": sound, "screen": screen,
    "moon": moon, "about": about, "shop": shop, "shapes": shapes, "change": change, "sparkles": sparkles, "rocket": rocket, "size": size,
    "widget": widget, "frog": lambda: frog(128, 128, 224), "lily": lambda: lily(128, 200, 210, 8),
    "battery100": lambda: battery(4), "battery75": lambda: battery(3), "battery50": lambda: battery(2),
    "battery25": lambda: battery(1), "battery0": lambda: battery(0),
}
# What the menu asks for, where the file isn't called the same.
SLOTS = {
    "change_view": "grid", "change_view_grid": "grid", "change_view_cover": "carousel", "change_view_cartridges": "cartridge",
    "customize_change": "change", "customize_effects": "sparkles", "customize_folders": "folder", "customize_home": "home",
    "customize_icons": "shapes", "customize_launch": "rocket", "customize_lock": "lock", "customize_row": "carousel", "customize_shop": "shop",
    "customize_themes": "themes", "options_frame": "picture", "options_game": "controller", "options_medals": "medal",
    "options_size": "size", "options_widget": "widget", "screen_rotate": "change", "settings_about": "about",
    "settings_accessibility": "person", "settings_audio": "sound", "settings_bluetooth": "bluetooth",
    "settings_controllers": "controller", "settings_display": "screen", "settings_internet": "wifi", "settings_sleep": "moon",
    "settings_steamgriddb": "covers", "settings_storage": "storage", "settings_system": "settings",
}


def render(mask):
    """Centred by what is drawn, its longest side FIT."""
    ys, xs = np.where(mask)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    a = Image.fromarray(mask.astype(np.uint8) * 255).crop((x0, y0, x1, y1))
    s = FIT / max(x1 - x0, y1 - y0)
    a = a.resize((max(1, round((x1 - x0) * s)), max(1, round((y1 - y0) * s))), Image.LANCZOS)
    alpha = Image.new("L", (256, 256))
    alpha.paste(a, ((256 - a.width) // 2, (256 - a.height) // 2))
    im = Image.new("RGBA", (256, 256), (255, 255, 255, 0))
    im.putalpha(alpha)
    return im


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    assert set(SLOTS.values()) <= set(ICONS)
    done = {name: render(draw()) for name, draw in ICONS.items()}
    for name, im in done.items():
        im.save(os.path.join(OUT, name + ".png"), optimize=True)
    cover = Image.new("RGBA", (384, 256), (255, 255, 255, 0))
    for i, name in enumerate(("frog", "settings", "themes", "controller", "shop", "lily")):
        cover.alpha_composite(done[name].resize((84, 84), Image.LANCZOS), (22 + i % 3 * 128, 22 + i // 3 * 128))
    cover.save(os.path.join(OUT, "preview.png"), optimize=True)
    pack = {
        "author": "cristowo", "builtin": False, "colour": False,
        "description": "White shapes for every corner of the menu, with a frog and a water lily here and there. "
                       "They darken by themselves on light themes.",
        "glyphs": sorted(name + ".png" for name in ICONS),
        "id": "whitelily", "name": "White Lily", "preview": "preview.png",
        "slots": {slot: name + ".png" for slot, name in sorted(SLOTS.items())}, "version": "1.1.0",
    }
    with open(os.path.join(OUT, "pack.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(pack, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(len(done), "icons")
