#!/usr/bin/env python3
"""Genera los modelos (.obj con partes) y sus animaciones (.aeanim) de ejemplo.

    python tools/make_models.py assets/models

Cada parte del modelo es un objeto "o" del .obj; el .aeanim define el pivote
de cada parte y los clips. Puedes hacer lo mismo en Blender: nombra cada objeto
(torso, head, arm_l...) y exporta a Wavefront.
"""
import math
import os
import sys


class Obj:
    def __init__(self):
        self.v = []
        self.f = []          # (parte, material, ids)

    def poly(self, part, mat, pts, center):
        a, b, c = pts[0], pts[1], pts[2]
        u = [b[i] - a[i] for i in range(3)]
        w = [c[i] - a[i] for i in range(3)]
        n = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]]
        mid = [sum(p[i] for p in pts) / len(pts) - center[i] for i in range(3)]
        if sum(n[i] * mid[i] for i in range(3)) < 0:
            pts = pts[::-1]
        ids = []
        for p in pts:
            self.v.append(p)
            ids.append(len(self.v))
        self.f.append((part, mat, ids))

    def box(self, part, mat, x0, y0, z0, x1, y1, z1, top=1.0):
        cx, cz = (x0 + x1) / 2, (z0 + z1) / 2

        def P(x, y, z):
            if y == y1:
                x = cx + (x - cx) * top
                z = cz + (z - cz) * top
            return (x, y, z)

        c = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
        for q in [[(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)],
                  [(x1, y0, z0), (x1, y0, z1), (x1, y1, z1), (x1, y1, z0)],
                  [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
                  [(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)],
                  [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)],
                  [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]]:
            self.poly(part, mat, [P(*p) for p in q], c)

    def spike(self, part, mat, base, tip, r):
        x, y, z = base
        ring = [(x - r, y, z - r), (x + r, y, z - r), (x + r, y, z + r), (x - r, y, z + r)]
        c = ((x + tip[0]) / 2, (y + tip[1]) / 2, (z + tip[2]) / 2)
        for i in range(4):
            self.poly(part, mat, [ring[i], ring[(i + 1) % 4], tip], c)


    # ---- formas redondeadas -------------------------------------------
    def ellipsoid(self, part, mat, c, r, seg=7, rings=4, squash=None):
        """Esfera escalada (radios rx, ry, rz). `squash` = rotacion simple opcional."""
        rx, ry, rz = r if isinstance(r, tuple) else (r, r, r)
        rows = []
        for i in range(rings + 1):
            phi = math.pi * i / rings
            if i in (0, rings):
                rows.append([(c[0], c[1] + ry * math.cos(phi), c[2])])
                continue
            ring = []
            for j in range(seg):
                th = 2 * math.pi * j / seg
                ring.append((c[0] + rx * math.sin(phi) * math.cos(th),
                             c[1] + ry * math.cos(phi),
                             c[2] + rz * math.sin(phi) * math.sin(th)))
            rows.append(ring)
        for i in range(rings):
            a, b = rows[i], rows[i + 1]
            for j in range(seg):
                k = (j + 1) % seg
                if len(a) == 1:
                    self.poly(part, mat, [a[0], b[k], b[j]], c)
                elif len(b) == 1:
                    self.poly(part, mat, [a[j], a[k], b[0]], c)
                else:
                    self.poly(part, mat, [a[j], a[k], b[k], b[j]], c)

    def tube(self, part, mat, path, sides=5, caps=True):
        """Tubo que sigue una linea. path = [(x, y, z, radio), ...]; radio 0 = punta."""
        def norm(v):
            l = math.sqrt(sum(x * x for x in v)) or 1.0
            return [x / l for x in v]

        def cross(a, b):
            return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]

        rings = []
        for i, p in enumerate(path):
            a = path[max(0, i - 1)]
            b = path[min(len(path) - 1, i + 1)]
            t = norm([b[0] - a[0], b[1] - a[1], b[2] - a[2]])
            ref = [0, 1, 0] if abs(t[1]) < 0.9 else [1, 0, 0]
            u = norm(cross(t, ref))
            v = cross(t, u)
            r = p[3]
            if r <= 0:
                rings.append([(p[0], p[1], p[2])])
            else:
                rings.append([(p[0] + (u[0] * math.cos(2 * math.pi * j / sides) + v[0] * math.sin(2 * math.pi * j / sides)) * r,
                               p[1] + (u[1] * math.cos(2 * math.pi * j / sides) + v[1] * math.sin(2 * math.pi * j / sides)) * r,
                               p[2] + (u[2] * math.cos(2 * math.pi * j / sides) + v[2] * math.sin(2 * math.pi * j / sides)) * r)
                              for j in range(sides)])
        for i in range(len(path) - 1):
            a, b = rings[i], rings[i + 1]
            mid = tuple((path[i][k] + path[i + 1][k]) / 2 for k in range(3))
            for j in range(sides):
                k = (j + 1) % sides
                if len(b) == 1:
                    self.poly(part, mat, [a[j], a[k], b[0]], mid)
                elif len(a) == 1:
                    self.poly(part, mat, [a[0], b[k], b[j]], mid)
                else:
                    self.poly(part, mat, [a[j], a[k], b[k], b[j]], mid)
        if caps:
            for idx, ring in ((0, rings[0]), (len(path) - 1, rings[-1])):
                if len(ring) < 3:
                    continue
                c = path[idx][:3]
                inner = path[1][:3] if idx == 0 else path[-2][:3]
                for j in range(sides):
                    self.poly(part, mat, [c, ring[j], ring[(j + 1) % sides]], inner)

    def horn(self, part, mat, base, tip, bend, r, sides=5, steps=3):
        """Cuerno/puas curvos: del punto base a la punta, doblados hacia `bend`."""
        path = []
        for i in range(steps + 1):
            t = i / steps
            curve = math.sin(t * math.pi * 0.5) ** 2 if False else (t * t)
            path.append((base[0] + (tip[0] - base[0]) * t + bend[0] * curve,
                         base[1] + (tip[1] - base[1]) * t + bend[1] * curve,
                         base[2] + (tip[2] - base[2]) * t + bend[2] * curve,
                         r * (1 - t) if i < steps else 0))
        self.tube(part, mat, path, sides)

    def save(self, path, comment):
        out = ['# ' + comment, 'mtllib models.mtl']
        out += ['v %.3f %.3f %.3f' % p for p in self.v]
        part = mat = None
        for p, m, ids in sorted(self.f, key=lambda f: f[0]):
            if p != part:
                out.append('o ' + p)
                part = p
                mat = None
            if m != mat:
                out.append('usemtl ' + m)
                mat = m
            out.append('f ' + ' '.join(map(str, ids)))
        open(path, 'w').write('\n'.join(out) + '\n')


class Anim:
    def __init__(self, comment):
        self.lines = ['AEANIM 1', '# ' + comment]

    def part(self, name, x, y, z, parent=None):
        self.lines.append('part %s %g %g %g%s' % (name, x, y, z, (' parent ' + parent) if parent else ''))

    def muzzle(self, x, y, z):
        self.lines.append('muzzle %g %g %g' % (x, y, z))

    def clip(self, name, loop, duration):
        self.lines.append('')
        self.lines.append('clip %s %s %g' % (name, 'loop' if loop else 'once', duration))

    def key(self, t, part, rx=0, ry=0, rz=0, px=0, py=0, pz=0):
        self.lines.append('  key %g %s %g %g %g %g %g %g' % (t, part, rx, ry, rz, px, py, pz))

    def save(self, path):
        open(path, 'w').write('\n'.join(self.lines) + '\n')


def demon(out):
    """Husk: cazador ligero y encorvado, patas de ave, cuernos curvos y dos lanzas
    de hueso en las manos. Embiste como un toro."""
    d = Obj()

    # Tronco: pelvis, vientre, pecho de toro con joroba y espinas dorsales.
    d.ellipsoid('torso', 'flesh_dark', (0, 0.98, 0.12), (0.27, 0.23, 0.30), 6, 3)
    d.ellipsoid('torso', 'flesh_dark', (0, 1.13, -0.06), (0.25, 0.26, 0.30), 6, 3)
    d.ellipsoid('torso', 'flesh', (0, 1.34, -0.30), (0.40, 0.34, 0.37), 7, 4)
    d.ellipsoid('torso', 'flesh', (0, 1.54, -0.16), (0.25, 0.17, 0.29), 6, 3)
    d.tube('torso', 'flesh_dark', [(0, 1.40, -0.52, 0.19), (0, 1.36, -0.74, 0.14)], 5)
    d.ellipsoid('torso', 'eye', (0, 1.30, -0.64), (0.07, 0.10, 0.04), 5, 2)
    for y, z in ((1.66, -0.06), (1.58, 0.12), (1.40, 0.28)):
        d.horn('torso', 'bone', (0, y, z), (0, y + 0.30, z + 0.24), (0, 0.04, 0.08), 0.06, 4, 2)

    # Cola con punta de hueso.
    d.tube('tail', 'flesh_dark', [(0, 1.0, 0.3, 0.10), (0, 0.9, 0.62, 0.075), (0, 0.97, 0.94, 0.05)], 5)
    d.horn('tail', 'bone', (0, 0.97, 0.94), (0, 1.12, 1.3), (0, 0.06, 0.1), 0.06, 4, 2)

    # Cabeza con hocico y cuernos largos hacia adelante.
    d.ellipsoid('head', 'flesh_dark', (0, 1.25, -0.93), (0.17, 0.16, 0.22), 6, 3)
    d.ellipsoid('head', 'flesh', (0, 1.16, -1.12), (0.10, 0.08, 0.14), 5, 3)
    for sx in (-1, 1):
        d.ellipsoid('head', 'eye', (sx * 0.10, 1.30, -1.04), (0.04, 0.03, 0.03), 4, 2)
        d.tube('head', 'bone', [(sx * 0.12, 1.33, -0.88, 0.065), (sx * 0.25, 1.43, -0.96, 0.055),
                                (sx * 0.34, 1.40, -1.16, 0.04), (sx * 0.29, 1.30, -1.40, 0.0)], 5)

    for sx, side in ((-1, 'l'), (1, 'r')):
        arm, leg = 'arm_' + side, 'leg_' + side
        # Brazo corto con una lanza de hueso en la punta (cuelga hacia abajo y
        # al embestir se levanta hacia adelante).
        d.ellipsoid(arm, 'flesh', (sx * 0.45, 1.38, -0.30), (0.13, 0.13, 0.14), 5, 3)
        d.tube(arm, 'flesh', [(sx * 0.45, 1.38, -0.30, 0.10), (sx * 0.52, 1.06, -0.32, 0.085),
                              (sx * 0.50, 0.78, -0.42, 0.07)], 5)
        d.tube(arm, 'bone', [(sx * 0.50, 0.78, -0.42, 0.075), (sx * 0.49, 0.50, -0.50, 0.05),
                             (sx * 0.48, 0.14, -0.58, 0.0)], 5)

        # Pata de ave: el muslo va hacia adelante, la canilla hacia atras.
        d.tube(leg, 'flesh_dark', [(sx * 0.20, 0.98, 0.12, 0.14), (sx * 0.23, 0.66, -0.06, 0.105)], 5)
        d.tube(leg, 'flesh_dark', [(sx * 0.23, 0.66, -0.06, 0.10), (sx * 0.23, 0.28, 0.16, 0.06)], 5)
        d.ellipsoid(leg, 'flesh_dark', (sx * 0.23, 0.06, 0.0), (0.08, 0.06, 0.2), 5, 3)
        d.tube(leg, 'bone', [(sx * 0.23, 0.07, -0.16, 0.05), (sx * 0.23, 0.03, -0.42, 0.0)], 4)
    d.save(os.path.join(out, 'demon.obj'), 'Husk: cazador encorvado con cuernos y lanzas (mira hacia -Z)')

    a = Anim('Husk: idle, walk, windup, charge, recover')
    a.part('torso', 0, 1.0, 0.1)
    a.part('head', 0, 1.35, -0.7, 'torso')
    a.part('arm_l', -0.45, 1.38, -0.3, 'torso')
    a.part('arm_r', 0.45, 1.38, -0.3, 'torso')
    a.part('tail', 0, 1.0, 0.3, 'torso')
    a.part('leg_l', -0.2, 0.98, 0.12)
    a.part('leg_r', 0.2, 0.98, 0.12)

    a.clip('idle', True, 2.2)
    for t, b in ((0, 0), (1.1, 1), (2.2, 0)):
        a.key(t, 'torso', -4 - b * 2.5, 0, 0, 0, 0.012 * b, 0)
        a.key(t, 'head', -6 + b * 3, -8 + 16 * b, 0)
        a.key(t, 'arm_l', 16 + b * 6, 0, -5)
        a.key(t, 'arm_r', 16 + b * 6, 0, 5)
        a.key(t, 'tail', 0, -14 + 28 * b, 0)

    # Trote rapido, inclinado hacia adelante.
    a.clip('walk', True, 0.4)
    n = 8
    for i in range(n + 1):
        t = 0.4 * i / n
        ph = 2 * math.pi * i / n
        s_, c2 = math.sin(ph), math.cos(2 * ph)
        a.key(t, 'torso', -18, 7 * s_, 3 * s_, 0, 0.05 * c2, 0)
        a.key(t, 'head', 14, -6 * s_, 0)
        a.key(t, 'leg_l', 52 * s_, 0, 0, 0, max(0, 0.08 * math.cos(ph)), 0)
        a.key(t, 'leg_r', -52 * s_, 0, 0, 0, max(0, -0.08 * math.cos(ph)), 0)
        a.key(t, 'arm_l', 28 - 42 * s_, 0, -4)
        a.key(t, 'arm_r', 28 + 42 * s_, 0, 4)
        a.key(t, 'tail', -10, 22 * s_, 0)

    # Preparacion: se agacha como un corredor en la salida y rasca el suelo.
    a.clip('windup', False, 0.75)
    a.key(0.0, 'torso', -6); a.key(0.0, 'head', -6); a.key(0.0, 'arm_l', 16); a.key(0.0, 'arm_r', 16)
    a.key(0.22, 'torso', -30, 0, 0, 0, -0.24, -0.04)
    a.key(0.22, 'head', 10, 0, 0)
    a.key(0.22, 'arm_l', -28, 0, -10); a.key(0.22, 'arm_r', -28, 0, 10)
    a.key(0.22, 'leg_l', -52, 0, 0, 0, -0.22, 0); a.key(0.22, 'leg_r', 38, 0, 0, 0, -0.22, 0)
    a.key(0.22, 'tail', 28, 0, 0)
    for t, ll, hy, tz in ((0.34, -22, -7, 2), (0.46, -58, 7, -2), (0.58, -22, -7, 2), (0.68, -56, 4, -2)):
        a.key(t, 'torso', -31, 0, tz, 0, -0.25, -0.04)
        a.key(t, 'head', 10, hy, 0)
        a.key(t, 'arm_l', -26, 0, -10); a.key(t, 'arm_r', -26, 0, 10)
        a.key(t, 'leg_l', ll, 0, 0, 0, -0.22, 0); a.key(t, 'leg_r', 38, 0, 0, 0, -0.22, 0)
        a.key(t, 'tail', 28, 10 * hy / 7, 0)
    a.key(0.75, 'torso', -40, 0, 0, 0, -0.30, -0.06)
    a.key(0.75, 'head', 14, 0, 0)
    a.key(0.75, 'arm_l', 18, 0, -6); a.key(0.75, 'arm_r', 18, 0, 6)
    a.key(0.75, 'leg_l', -50, 0, 0, 0, -0.26, 0); a.key(0.75, 'leg_r', 44, 0, 0, 0, -0.26, 0)
    a.key(0.75, 'tail', 40, 0, 0)

    # Embestida: cuerpo horizontal, cabeza gacha y las dos lanzas al frente.
    a.clip('charge', True, 0.34)
    n = 6
    for i in range(n + 1):
        t = 0.34 * i / n
        ph = 2 * math.pi * i / n
        a.key(t, 'torso', -58, 0, 0, 0, -0.28 + 0.04 * math.cos(2 * ph), -0.1)
        a.key(t, 'head', 24, 0, 0)
        a.key(t, 'arm_l', 96 + 2 * math.sin(ph), 0, -4); a.key(t, 'arm_r', 96 - 2 * math.sin(ph), 0, 4)
        a.key(t, 'leg_l', 58 * math.sin(ph), 0, 0, 0, -0.3, 0)
        a.key(t, 'leg_r', 58 * math.sin(ph + 0.7), 0, 0, 0, -0.3, 0)
        a.key(t, 'tail', 58, 0, 8 * math.sin(ph))

    # Frenada: derrapa con las patas por delante y recupera el aire.
    a.clip('recover', False, 0.9)
    a.key(0.0, 'torso', -58, 0, 0, 0, -0.28, -0.1); a.key(0.0, 'head', 24)
    a.key(0.0, 'arm_l', 96); a.key(0.0, 'arm_r', 96)
    a.key(0.0, 'leg_l', 40, 0, 0, 0, -0.3, 0); a.key(0.0, 'leg_r', -40, 0, 0, 0, -0.3, 0); a.key(0.0, 'tail', 58)
    a.key(0.12, 'torso', 8, 0, 0, 0, -0.14, 0.08); a.key(0.12, 'head', -12)
    a.key(0.12, 'arm_l', 62); a.key(0.12, 'arm_r', 62)
    a.key(0.12, 'leg_l', -62, 0, 0, 0, -0.14, 0); a.key(0.12, 'leg_r', -58, 0, 0, 0, -0.14, 0); a.key(0.12, 'tail', -8)
    a.key(0.38, 'torso', -12, 0, 0, 0, -0.10, 0); a.key(0.38, 'head', -8, 12, 0)
    a.key(0.38, 'arm_l', 32); a.key(0.38, 'arm_r', 32)
    a.key(0.38, 'leg_l', -30, 0, 0, 0, -0.08, 0); a.key(0.38, 'leg_r', -12, 0, 0, 0, -0.08, 0); a.key(0.38, 'tail', 10)
    a.key(0.66, 'torso', -20, 0, 0, 0, -0.03, 0); a.key(0.66, 'head', 10, -10, 4)
    a.key(0.66, 'arm_l', 18); a.key(0.66, 'arm_r', 18)
    a.key(0.66, 'leg_l'); a.key(0.66, 'leg_r'); a.key(0.66, 'tail', 0, 8)
    a.key(0.9, 'torso', -6); a.key(0.9, 'head', -6); a.key(0.9, 'arm_l', 16); a.key(0.9, 'arm_r', 16)
    a.key(0.9, 'leg_l'); a.key(0.9, 'leg_r'); a.key(0.9, 'tail')
    a.save(os.path.join(out, 'demon.aeanim'))


def brute(out):
    """Brute: gorila acorazado, redondeado y macizo, con hombreras de puas."""
    b = Obj()

    # Tronco enorme: pelvis, barril, joroba, placa de pecho con nucleo azul.
    b.ellipsoid('torso', 'flesh_dark', (0, 1.0, 0.0), (0.44, 0.28, 0.34), 7, 3)
    b.ellipsoid('torso', 'armor', (0, 1.46, -0.06), (0.66, 0.50, 0.46), 8, 4)
    b.ellipsoid('torso', 'armor', (0, 1.80, 0.14), (0.54, 0.28, 0.38), 7, 3)
    b.ellipsoid('torso', 'flesh_dark', (0, 1.52, -0.44), (0.42, 0.36, 0.14), 7, 3)
    b.ellipsoid('torso', 'eye_blue', (0, 1.52, -0.56), (0.12, 0.15, 0.05), 6, 3)
    for x in (-0.3, 0, 0.3):
        b.horn('torso', 'bone', (x, 1.98, 0.22), (x * 1.5, 2.46, 0.52), (0, 0.1, 0.18), 0.12, 5, 2)

    # Cabeza pequena hundida entre los hombros, con mandibula y cuernitos.
    b.ellipsoid('head', 'flesh_dark', (0, 1.98, -0.36), (0.21, 0.19, 0.23), 6, 3)
    b.ellipsoid('head', 'flesh', (0, 1.84, -0.48), (0.17, 0.09, 0.15), 6, 3)
    for sx in (-1, 1):
        b.ellipsoid('head', 'eye_blue', (sx * 0.09, 2.02, -0.55), (0.05, 0.025, 0.03), 4, 2)
        b.horn('head', 'bone', (sx * 0.15, 2.10, -0.34), (sx * 0.30, 2.40, -0.40), (sx * 0.06, 0.0, -0.1), 0.07, 5, 2)

    for sx, side in ((-1, 'l'), (1, 'r')):
        arm, leg = 'arm_' + side, 'leg_' + side
        # Hombrera redonda con puas, brazo grueso y punos enormes.
        b.ellipsoid(arm, 'armor', (sx * 0.88, 1.84, -0.04), (0.30, 0.24, 0.30), 6, 3)
        b.horn(arm, 'bone', (sx * 0.90, 2.02, -0.04), (sx * 1.08, 2.46, -0.04), (sx * 0.1, 0, 0), 0.10, 5, 2)
        b.tube(arm, 'flesh_dark', [(sx * 0.86, 1.78, -0.04, 0.22), (sx * 0.98, 1.24, -0.06, 0.2),
                                  (sx * 0.94, 0.86, -0.14, 0.24)], 6)
        b.ellipsoid(arm, 'armor', (sx * 0.94, 0.66, -0.18), (0.27, 0.24, 0.27), 6, 3)
        for k in (-1, 0, 1):
            b.horn(arm, 'bone', (sx * 0.94 + k * 0.12, 0.58, -0.40), (sx * 0.94 + k * 0.14, 0.52, -0.62),
                   (0, -0.03, 0), 0.06, 4, 1)

        # Patas cortas y gruesas con botas.
        b.tube(leg, 'armor', [(sx * 0.34, 1.0, 0.0, 0.27), (sx * 0.37, 0.52, -0.02, 0.22),
                             (sx * 0.37, 0.18, -0.02, 0.24)], 6)
        b.ellipsoid(leg, 'armor', (sx * 0.37, 0.1, -0.1), (0.27, 0.11, 0.34), 6, 3)

    b.save(os.path.join(out, 'brute.obj'), 'Brute: gorila acorazado (mira hacia -Z)')

    a = Anim('Brute: idle, walk, attack')
    a.part('torso', 0, 1.0, 0)
    a.part('head', 0, 1.9, -0.3, 'torso')
    a.part('arm_l', -0.88, 1.8, -0.04, 'torso')
    a.part('arm_r', 0.88, 1.8, -0.04, 'torso')
    a.part('leg_l', -0.34, 1.0, 0)
    a.part('leg_r', 0.34, 1.0, 0)

    a.clip('idle', True, 3.2)
    for t, br in ((0, 0), (1.6, 1), (3.2, 0)):
        a.key(t, 'torso', br * 2.5, 0, 0, 0, 0.025 * br, 0)
        a.key(t, 'head', 3 - br * 6, br * 7, 0)
        a.key(t, 'arm_l', 2 + br * 3, 0, -3 - br * 5)
        a.key(t, 'arm_r', 2 + br * 3, 0, 3 + br * 5)

    a.clip('walk', True, 1.0)
    n = 8
    for i in range(n + 1):
        t = 1.0 * i / n
        ph = 2 * math.pi * i / n
        s_ = math.sin(ph)
        a.key(t, 'leg_l', 26 * s_, 0, 0, 0, max(0, 0.05 * math.cos(ph)), 0)
        a.key(t, 'leg_r', -26 * s_, 0, 0, 0, max(0, -0.05 * math.cos(ph)), 0)
        a.key(t, 'arm_l', -18 * s_, 0, -6)
        a.key(t, 'arm_r', 18 * s_, 0, 6)
        a.key(t, 'torso', -4, 7 * s_, 5 * s_, 0, 0.06 * math.cos(2 * ph), 0)
        a.key(t, 'head', 4, -8 * s_, -4 * s_)

    # Golpe de martillo con las dos manos: sube lento (aviso) y cae de golpe.
    a.clip('attack', False, 1.25)
    a.key(0.0, 'torso', 0)
    a.key(0.0, 'arm_l', 2, 0, -3); a.key(0.0, 'arm_r', 2, 0, 3)
    a.key(0.58, 'torso', 18, 0, 0, 0, 0, 0.1)
    a.key(0.58, 'arm_l', 172, 0, -10); a.key(0.58, 'arm_r', 172, 0, 10)
    a.key(0.58, 'head', -14)
    a.key(0.58, 'leg_l', -10); a.key(0.58, 'leg_r', 8)
    a.key(0.71, 'torso', -36, 0, 0, 0, -0.16, -0.46)
    a.key(0.71, 'arm_l', 24, 0, -4); a.key(0.71, 'arm_r', 24, 0, 4)
    a.key(0.71, 'head', 22)
    a.key(0.71, 'leg_l', 26); a.key(0.71, 'leg_r', -12)
    a.key(0.92, 'torso', -32, 0, 0, 0, -0.14, -0.42)
    a.key(0.92, 'arm_l', 22, 0, -4); a.key(0.92, 'arm_r', 22, 0, 4)
    a.key(0.92, 'head', 20)
    a.key(0.92, 'leg_l', 24); a.key(0.92, 'leg_r', -10)
    a.key(1.25, 'torso', 0)
    a.key(1.25, 'arm_l', 2, 0, -3); a.key(1.25, 'arm_r', 2, 0, 3)
    a.save(os.path.join(out, 'brute.aeanim'))


def common_weapon_clips(a, idle_dur, walk_dur, hammer=None, heavy=1.0):
    """idle, walk, swap_out y swap_in iguales para todas las armas."""
    def hm(t):
        if hammer is not None:
            a.key(t, 'hammer', hammer)

    a.clip('idle', True, idle_dur)
    for t, k in ((0, 0), (idle_dur / 2, 1), (idle_dur, 0)):
        a.key(t, 'root', -0.6 * k, 0, 0.8 * k, 0.003 * k, 0.004 * k, 0)
        hm(t)

    a.clip('walk', True, walk_dur)
    n = 8
    for i in range(n + 1):
        t = walk_dur * i / n
        ph = 2 * math.pi * i / n
        a.key(t, 'root', 1.5 * math.cos(2 * ph), 0, 2.2 * math.sin(ph),
              0.011 * math.sin(ph), -0.008 * abs(math.sin(ph)) + 0.004, 0.004 * math.cos(2 * ph))
        hm(t)

    a.clip('swap_out', False, 0.2 * heavy)
    a.key(0, 'root', 0, 0, 0)
    a.key(0.2 * heavy, 'root', -42, 0, 26, 0.07, -0.44, 0.12)
    hm(0); hm(0.2 * heavy)

    a.clip('swap_in', False, 0.36 * heavy)
    a.key(0, 'root', -42, 0, 26, 0.07, -0.44, 0.12)
    a.key(0.22 * heavy, 'root', 7, 0, -2, 0, 0.02, 0.01)
    a.key(0.36 * heavy, 'root', 0, 0, 0)
    hm(0); hm(0.36 * heavy)


def revolver(out):
    r = Obj()
    r.box('barrel', 'gun_metal', -0.03, 0.0, -0.52, 0.03, 0.07, -0.115)
    r.box('barrel', 'gun_dark', -0.012, 0.07, -0.5, 0.012, 0.105, -0.46)
    r.box('body', 'gun_metal', -0.035, 0.05, -0.14, 0.035, 0.075, 0.07)
    r.box('body', 'gun_dark', -0.035, -0.055, -0.10, 0.035, -0.015, 0.07)
    r.box('body', 'gun_dark', -0.045, -0.055, 0.04, 0.045, 0.075, 0.075)
    r.box('body', 'gun_wood', -0.035, -0.26, 0.07, 0.035, -0.04, 0.17)
    r.box('cylinder', 'gun_dark', -0.052, -0.018, -0.115, 0.052, 0.052, 0.035)
    r.box('cylinder', 'gun_glow', -0.056, 0.012, -0.08, 0.056, 0.026, -0.03)
    r.box('hammer', 'gun_metal', -0.012, 0.075, 0.05, 0.012, 0.115, 0.085)
    r.save(os.path.join(out, 'revolver.obj'), 'Revolver en primera persona (canon hacia -Z) con partes')

    a = Anim('Revolver')
    a.muzzle(0, 0.035, -0.53)
    a.part('barrel', 0, 0.035, -0.3)
    a.part('body', 0, 0, 0)
    a.part('cylinder', 0, 0.017, -0.04)
    a.part('hammer', 0, 0.075, 0.07)
    common_weapon_clips(a, 3.0, 0.62, hammer=34)

    a.clip('fire', False, 0.34)
    a.key(0.00, 'root'); a.key(0.00, 'hammer', 34)
    a.key(0.02, 'hammer', -6)
    a.key(0.05, 'root', 17, 0, 1.5, 0, 0.012, 0.075)
    a.key(0.05, 'barrel', 3)
    a.key(0.10, 'root', 9, 0, 0.5, 0, 0.006, 0.04)
    a.key(0.10, 'hammer', 20)
    a.key(0.10, 'cylinder', 0, 0, 12)
    a.key(0.20, 'root', 3, 0, 0, 0, 0.002, 0.01)
    a.key(0.20, 'hammer', 34)
    a.key(0.20, 'cylinder', 0, 0, 24)
    a.key(0.34, 'root'); a.key(0.34, 'hammer', 34)
    a.key(0.34, 'cylinder', 0, 0, 0)
    a.key(0.34, 'barrel')

    a.clip('reload', False, 1.6)
    a.key(0.00, 'root'); a.key(0.00, 'hammer', 34)
    a.key(0.20, 'root', -10, 0, -22, -0.04, -0.03, 0.04)
    a.key(0.20, 'hammer', 34)
    a.key(0.38, 'root', -8, 0, -24, -0.045, -0.035, 0.04)
    a.key(0.38, 'cylinder', 0, 0, 0, 0, 0, 0)
    a.key(0.46, 'cylinder', 0, -35, 12, -0.085, -0.02, 0.02)
    a.key(0.62, 'root', 34, 0, -26, -0.04, -0.01, 0.05)
    a.key(0.62, 'cylinder', 0, -40, 14, -0.09, -0.02, 0.02)
    a.key(0.72, 'root', 28, 0, -24, -0.04, -0.01, 0.05)
    a.key(0.72, 'cylinder', 0, -40, 14, -0.09, -0.02, 0.02)
    a.key(0.90, 'root', -10, 0, -22, -0.04, -0.045, 0.04)
    a.key(0.90, 'cylinder', 0, -40, 14, -0.09, -0.02, 0.02)
    a.key(1.12, 'root', -8, 0, -22, -0.04, -0.045, 0.04)
    a.key(1.12, 'cylinder', 0, -40, 160, -0.09, -0.02, 0.02)
    a.key(1.24, 'cylinder', 0, 0, 180, 0, 0, 0)
    a.key(1.28, 'root', 9, 0, -8, -0.01, -0.01, 0.03)
    a.key(1.28, 'cylinder', 0, 0, 180, 0, 0, 0)
    a.key(1.28, 'hammer', 34)
    a.key(1.42, 'root', -5, 0, 2, 0, 0, 0)
    a.key(1.42, 'cylinder', 0, 0, 180)
    a.key(1.60, 'root'); a.key(1.60, 'hammer', 34)
    a.key(1.60, 'cylinder', 0, 0, 180)
    a.save(os.path.join(out, 'revolver.aeanim'))


def shotgun(out):
    s = Obj()
    for sx in (-0.042, 0.042):
        s.box('barrels', 'gun_metal', sx - 0.038, 0.0, -0.62, sx + 0.038, 0.075, -0.05)
        s.box('barrels', 'gun_dark', sx - 0.025, 0.015, -0.635, sx + 0.025, 0.06, -0.62)
    s.box('forend', 'gun_wood', -0.075, -0.075, -0.4, 0.075, 0.0, -0.18)
    s.box('body', 'gun_dark', -0.09, -0.07, -0.1, 0.09, 0.08, 0.1)
    s.box('body', 'gun_wood', -0.05, -0.2, 0.1, 0.05, 0.0, 0.3)
    s.box('body', 'gun_glow', -0.093, 0.0, -0.06, 0.093, 0.03, 0.06)
    s.save(os.path.join(out, 'shotgun.obj'), 'Escopeta en primera persona (canon hacia -Z) con partes')

    a = Anim('Escopeta de dos canones')
    a.muzzle(0, 0.04, -0.64)
    a.part('body', 0, 0, 0)
    a.part('barrels', 0, 0.0, -0.1)
    a.part('forend', 0, -0.04, -0.3, 'barrels')
    common_weapon_clips(a, 3.4, 0.7, heavy=1.2)

    a.clip('fire', False, 0.55)
    a.key(0.00, 'root')
    a.key(0.04, 'root', 26, 0, 2, 0, 0.03, 0.15)
    a.key(0.04, 'barrels', 3)
    a.key(0.14, 'root', 15, 0, 1, 0, 0.015, 0.09)
    a.key(0.14, 'barrels', 1)
    a.key(0.32, 'root', 4, 0, 0, 0, 0.004, 0.02)
    a.key(0.32, 'barrels', 0)
    a.key(0.55, 'root'); a.key(0.55, 'barrels', 0)

    a.clip('reload', False, 1.9)
    a.key(0.00, 'root'); a.key(0.00, 'barrels', 0)
    a.key(0.22, 'root', -8, 0, -14, -0.03, -0.03, 0.05)
    a.key(0.22, 'barrels', 0)
    a.key(0.38, 'root', -8, 0, -14, -0.03, -0.03, 0.05)
    a.key(0.38, 'barrels', -30)
    a.key(0.62, 'root', 24, 0, -16, -0.03, -0.01, 0.06)
    a.key(0.62, 'barrels', -30)
    a.key(0.80, 'root', 6, 0, -14, -0.03, -0.03, 0.05)
    a.key(0.80, 'barrels', -30)
    a.key(1.00, 'root', -16, 0, -16, -0.03, -0.06, 0.05)
    a.key(1.00, 'barrels', -30)
    a.key(1.30, 'root', -14, 0, -15, -0.03, -0.06, 0.05)
    a.key(1.30, 'barrels', -30)
    a.key(1.42, 'root', 6, 0, -6, -0.01, -0.01, 0.05)
    a.key(1.42, 'barrels', 2)
    a.key(1.55, 'root', -3, 0, 2, 0, 0, 0.01)
    a.key(1.55, 'barrels', 0)
    a.key(1.90, 'root'); a.key(1.90, 'barrels', 0)
    a.save(os.path.join(out, 'shotgun.aeanim'))


def statics(out):
    p = Obj()
    p.box('root', 'stone', -0.9, 0.0, -0.9, 0.9, 0.4, 0.9)
    p.box('root', 'rune_stone', -0.6, 0.4, -0.6, 0.6, 5.2, 0.6, top=0.85)
    p.box('root', 'stone', -0.8, 5.2, -0.8, 0.8, 5.6, 0.8)
    p.box('root', 'rune_glow', -0.63, 2.4, -0.63, 0.63, 2.55, 0.63, top=0.99)
    p.save(os.path.join(out, 'pillar.obj'), 'Pilar')

    o = Obj()
    o.box('root', 'stone', -1.4, 0.0, -1.4, 1.4, 0.5, 1.4, top=0.85)
    o.spike('root', 'rune_stone', (0, 0.5, 0), (0, 5.5, 0), 0.7)
    o.spike('root', 'rune_glow', (0, 6.6, 0), (0, 7.8, 0), 0.5)
    o.spike('root', 'rune_glow', (0, 6.6, 0), (0, 5.9, 0), 0.5)
    o.save(os.path.join(out, 'obelisk.obj'), 'Obelisco central')


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'assets/models'
    os.makedirs(out, exist_ok=True)
    for make in (demon, brute, revolver, shotgun, statics):
        make(out)
    print('modelos escritos en', out)
