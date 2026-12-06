#!/usr/bin/env python3
"""Genera tipografias .aefont (8x12) para ASCII Engine.

Desde un TTF/OTF (necesita Pillow):
    python tools/make_font.py ttf MiFuente.ttf assets/fonts/mia.aefont
    python tools/make_font.py ttf MiFuente.ttf mia.aefont --chars "ABC123"

Conjuntos dibujados por codigo (sin dependencias):
    python tools/make_font.py builtin assets/fonts

Formato: cabecera 'AEFONT 1 8 12' y una linea por glifo:
    g <codepoint hex> <96 digitos hex de opacidad, fila por fila>
"""
import argparse
import math
import os
import random

W, H, SS = 8, 12, 4


def write(path, glyphs, comment):
    with open(path, "w") as f:
        f.write("AEFONT 1 8 12\n# %s\n" % comment)
        for code, px in glyphs:
            f.write("g %x %s\n" % (code, "".join("%x" % v for v in px)))
    print("%s: %d glifos" % (path, len(glyphs)))


def raster(inside):
    """inside(x, y) en coordenadas de pixel -> bool. Devuelve 96 valores 0..15."""
    out = []
    for y in range(H):
        for x in range(W):
            hits = sum(inside(x + (i + 0.5) / SS, y + (j + 0.5) / SS)
                       for j in range(SS) for i in range(SS))
            out.append(round(hits * 15 / (SS * SS)))
    return out


def segment(x1, y1, x2, y2, r=0.8):
    def f(x, y):
        dx, dy = x2 - x1, y2 - y1
        t = max(0.0, min(1.0, ((x - x1) * dx + (y - y1) * dy) / (dx * dx + dy * dy or 1)))
        return math.hypot(x - x1 - t * dx, y - y1 - t * dy) <= r
    return f


def rect(x1, y1, x2, y2):
    return lambda x, y: x1 <= x < x2 and y1 <= y < y2


def union(*shapes):
    return lambda x, y: any(s(x, y) for s in shapes)


BLANK = (0x20, [0] * (W * H))


def blocks():
    g = [BLANK]
    g.append((0x2591, raster(lambda x, y: int(x // 2) % 2 == 0 and int(y // 2) % 2 == 0)))
    g.append((0x2592, raster(lambda x, y: (int(x // 2) + int(y // 2)) % 2 == 0)))
    g.append((0x2593, raster(lambda x, y: not (int(x // 2) % 2 == 1 and int(y // 2) % 2 == 1))))
    g.append((0x2588, raster(lambda x, y: True)))
    for code, area in [(0x2580, (0, 0, 8, 6)), (0x2584, (0, 6, 8, 12)),
                       (0x258C, (0, 0, 4, 12)), (0x2590, (4, 0, 8, 12)),
                       (0x2582, (0, 8, 8, 12)), (0x2586, (0, 3, 8, 12)),
                       (0x258E, (0, 0, 2, 12)), (0x258A, (0, 0, 6, 12))]:
        g.append((code, raster(rect(*area))))
    # Cuadrantes: bits 1=arriba izq, 2=arriba der, 4=abajo izq, 8=abajo der
    quads = {1: 0x2598, 2: 0x259D, 4: 0x2596, 8: 0x2597, 7: 0x259B,
             11: 0x259C, 13: 0x2599, 14: 0x259F, 9: 0x259A, 6: 0x259E}
    areas = [(0, 0, 4, 6), (4, 0, 8, 6), (0, 6, 4, 12), (4, 6, 8, 12)]
    for bits, code in quads.items():
        shapes = [rect(*areas[i]) for i in range(4) if bits >> i & 1]
        g.append((code, raster(union(*shapes))))
    return g


def lines():
    h = segment(0, 6, 8, 6)
    v = segment(4, 0, 4, 12)
    d1 = segment(0, 12, 8, 0, 0.9)
    d2 = segment(0, 0, 8, 12, 0.9)
    table = [
        ("-", h), ("_", segment(0, 11, 8, 11)),
        ("═", union(segment(0, 4, 8, 4), segment(0, 8, 8, 8))),
        ("|", v), ("║", union(segment(2, 0, 2, 12), segment(6, 0, 6, 12))),
        ("/", d1), ("\\", d2), ("+", union(h, v)), ("x", union(d1, d2)),
        ("▔", segment(0, 1, 8, 1)), ("▏", segment(1, 0, 1, 12)),
        ("▕", segment(7, 0, 7, 12)),
        ("▤", union(*[segment(0, y, 8, y, 0.7) for y in (1.5, 4.5, 7.5, 10.5)])),
        ("▥", union(*[segment(x, 0, x, 12, 0.7) for x in (1, 4, 7)])),
        ("▦", union(*([segment(0, y, 8, y, 0.6) for y in (2, 6, 10)] +
                           [segment(x, 0, x, 12, 0.6) for x in (2, 6)]))),
        ("▨", lambda x, y: (x + y) % 4 < 1.5),
        ("▧", lambda x, y: (x - y) % 4 < 1.5),
        ("▩", lambda x, y: (x + y) % 4 < 1.2 or (x - y) % 4 < 1.2),
        ("┐", union(segment(0, 6, 4, 6), segment(4, 6, 4, 12))),
        ("┘", union(segment(0, 6, 4, 6), segment(4, 0, 4, 6))),
        ("└", union(segment(4, 6, 8, 6), segment(4, 0, 4, 6))),
        ("┌", union(segment(4, 6, 8, 6), segment(4, 6, 4, 12))),
        ("┴", union(h, segment(4, 0, 4, 6))),
        ("┬", union(h, segment(4, 6, 4, 12))),
        ("┤", union(v, segment(0, 6, 4, 6))),
        ("├", union(v, segment(4, 6, 8, 6))),
    ]
    return [BLANK] + [(ord(c), raster(s)) for c, s in table]


def braille():
    dots = [(0, 0), (0, 1), (0, 2), (1, 0), (1, 1), (1, 2), (0, 3), (1, 3)]
    g = [BLANK]
    for bits in range(1, 256):
        centers = [(2 + 4 * dots[i][0], 1.5 + 3 * dots[i][1])
                   for i in range(8) if bits >> i & 1]
        g.append((0x2800 + bits, raster(
            lambda x, y: any((x - a) ** 2 + (y - b) ** 2 <= 2.1 for a, b in centers))))
    return g


def shapes():
    def disc(r, cy=6.0):
        return lambda x, y: math.hypot(x - 4, y - cy) <= r

    def ring(r, t=1.3):
        return lambda x, y: r - t <= math.hypot(x - 4, y - 6) <= r

    def diamond(r):
        return lambda x, y: abs(x - 4) + abs(y - 6) * 0.8 <= r

    table = [
        (".", disc(1.1, 10)), ("·", disc(1.1)), ("•", disc(2.0)),
        ("●", disc(3.5)), ("⬤", disc(4.6)), ("○", ring(3.4)),
        ("◎", union(ring(4.2, 1.1), disc(1.4))), ("◆", diamond(4.2)),
        ("◇", lambda x, y: 2.6 <= abs(x - 4) + abs(y - 6) * 0.8 <= 4.2),
        ("▲", lambda x, y: 2 <= y <= 10 and abs(x - 4) <= (y - 2) / 2),
        ("▼", lambda x, y: 2 <= y <= 10 and abs(x - 4) <= (10 - y) / 2),
        ("■", rect(1, 3, 7, 9)),
        ("□", lambda x, y: rect(1, 3, 7, 9)(x, y) and not rect(2.3, 4.3, 5.7, 7.7)(x, y)),
        ("*", union(segment(4, 2, 4, 10), segment(1, 4, 7, 8), segment(1, 8, 7, 4))),
        ("'", segment(4, 1, 3, 4)), (",", segment(4, 9, 3, 11)),
        ("o", lambda x, y: 1.1 <= math.hypot(x - 4, y - 7.5) <= 2.6),
        ("█", rect(0, 0, 8, 12)),
        ("%", union(disc(2.2, 3), disc(2.2, 9), segment(1, 11, 7, 1, 0.6))),
    ]
    return [BLANK] + [(ord(c), raster(s)) for c, s in table]


def runes():
    """Runas inventadas: un asta y trazos entre puntos de una rejilla."""
    rng = random.Random(1666)
    points = [(x, y) for x in (1.2, 4, 6.8) for y in (1.2, 4, 6, 8, 10.8)]
    ascii_like = "YKFRTNMPBXAHVWZEL4795<>{}[]?$&"
    g = [BLANK]
    for i in range(48):
        stem = rng.choice([1.5, 4, 6.5])
        strokes = [segment(stem, 1, stem, 11)] if i % 6 else []
        for _ in range(1 + i % 4):
            a, b = rng.sample(points, 2)
            strokes.append(segment(a[0], a[1], b[0], b[1], 0.75))
        g.append((ord(ascii_like[i % len(ascii_like)]), raster(union(*strokes))))
    return g


def from_ttf(path, chars):
    from PIL import Image, ImageDraw, ImageFont

    size = 56
    while size > 8:
        font = ImageFont.truetype(path, size)
        ascent, descent = font.getmetrics()
        widest = max(font.getlength(c) for c in "ABEHNOR08")
        top = font.getbbox("Mh")[1]
        bottom = font.getbbox("gp")[3]
        if widest <= W * SS * 1.04 and bottom - top <= H * SS * 1.04:
            break
        size -= 1

    offset = (H * SS - (bottom - top)) / 2 - top
    glyphs = [BLANK]
    for c in chars:
        if c == " ":
            continue
        advance = max(1.0, font.getlength(c))
        canvas = Image.new("L", (max(W * SS, int(advance + 0.5)), H * SS), 0)
        ImageDraw.Draw(canvas).text(((canvas.width - advance) / 2, offset), c, 255, font=font)
        if canvas.width > W * SS:
            canvas = canvas.resize((W * SS, H * SS), Image.BOX)
        small = canvas.resize((W, H), Image.BOX)
        data = small.get_flattened_data() if hasattr(small, "get_flattened_data") else small.getdata()
        px = [min(15, round(v * 1.25 * 15 / 255)) for v in data]
        if any(px):
            glyphs.append((ord(c), px))
    return glyphs


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="mode", required=True)
    t = sub.add_parser("ttf")
    t.add_argument("font")
    t.add_argument("output")
    t.add_argument("--chars", default="".join(chr(c) for c in range(32, 127)))
    t.add_argument("--comment", default="generado con make_font.py")
    b = sub.add_parser("builtin")
    b.add_argument("directory")
    args = ap.parse_args()

    if args.mode == "ttf":
        write(args.output, from_ttf(args.font, args.chars), args.comment)
        return

    for name, make in [("blocks", blocks), ("lines", lines), ("braille", braille),
                       ("shapes", shapes), ("runes", runes)]:
        write(os.path.join(args.directory, name + ".aefont"), make(),
              "dibujado por make_font.py")


if __name__ == "__main__":
    main()
