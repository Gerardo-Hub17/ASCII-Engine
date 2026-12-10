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
    """Revolver pesado: canon octogonal con costilla y mira de laton, tambor de ocho
    caras con anillos, marco con placas grabadas, gatillo, guardamonte y empunadura."""
    r = Obj()
    by = 0.05   # altura del eje del canon

    # --- canon (parte 'barrel') ---
    r.tube('barrel', 'gun_metal', [(0, by, -0.115, 0.031), (0, by, -0.30, 0.028), (0, by, -0.50, 0.026)], 8)
    r.tube('barrel', 'gun_dark', [(0, by, -0.50, 0.034), (0, by, -0.538, 0.034)], 8)       # boca
    r.tube('barrel', 'gun_brass', [(0, by, -0.30, 0.0305), (0, by, -0.318, 0.0305)], 8)    # anillo de laton
    r.box('barrel', 'gun_metal', -0.011, by + 0.024, -0.50, 0.011, by + 0.040, -0.115)      # costilla superior
    r.box('barrel', 'gun_brass', -0.005, by + 0.040, -0.525, 0.005, by + 0.062, -0.505)     # mira delantera
    r.tube('barrel', 'gun_dark', [(0, by - 0.05, -0.115, 0.013), (0, by - 0.05, -0.44, 0.013)], 6)  # varilla extractora
    r.ellipsoid('barrel', 'gun_dark', (0, by - 0.05, -0.446), (0.017, 0.017, 0.012), 6, 2)
    r.box('barrel', 'gun_dark', -0.02, by - 0.064, -0.30, 0.02, by - 0.026, -0.12)           # soporte inferior
    r.box('barrel', 'gun_glow', -0.0275, by - 0.004, -0.46, 0.0275, by + 0.004, -0.34)       # vena luminosa

    # --- marco (parte 'body') ---
    r.box('body', 'gun_metal', -0.032, 0.027, -0.12, 0.032, 0.083, 0.07)                     # arco superior
    r.box('body', 'gun_dark', -0.014, 0.083, -0.10, 0.014, 0.095, 0.045)                     # cresta del marco
    r.box('body', 'gun_dark', -0.03, -0.06, -0.09, 0.03, -0.005, 0.075)                      # parte baja
    r.box('body', 'gun_metal', -0.042, -0.05, 0.035, 0.042, 0.085, 0.078)                    # escudo trasero
    r.box('body', 'gun_dark', -0.011, 0.095, 0.055, 0.011, 0.108, 0.078)                     # alza trasera
    for sx in (-1, 1):
        r.box('body', 'gun_brass', sx * 0.0325 - 0.0015, 0.043, -0.108, sx * 0.0325 + 0.0015, 0.058, 0.03)   # grabado
        r.box('body', 'gun_glow', sx * 0.043 - 0.0015, 0.0, 0.05, sx * 0.043 + 0.0015, 0.05, 0.062)       # ranura
        r.box('body', 'gun_dark', sx * 0.0335 - 0.0015, -0.04, -0.07, sx * 0.0335 + 0.0015, -0.015, 0.0)   # tornillo/placa
    r.tube('body', 'gun_metal', [(0, -0.012, -0.075, 0.0065), (0, -0.07, -0.07, 0.0065),
                                  (0, -0.088, -0.015, 0.0065), (0, -0.062, 0.062, 0.0065)], 4)   # guardamonte
    r.box('body', 'gun_dark', -0.005, -0.062, -0.026, 0.005, -0.012, -0.012)                 # gatillo
    # empunadura de madera con paneles y culata de laton
    r.tube('body', 'gun_wood', [(0, -0.03, 0.065, 0.03), (0, -0.15, 0.10, 0.036), (0, -0.27, 0.15, 0.040)], 6)
    for sx in (-1, 1):
        r.ellipsoid('body', 'gun_grip', (sx * 0.031, -0.15, 0.105), (0.012, 0.085, 0.042), 5, 3)
    r.ellipsoid('body', 'gun_brass', (0, -0.277, 0.155), (0.046, 0.014, 0.05), 6, 2)

    # --- tambor (parte 'cylinder'): ocho caras, anillos de laton y camaras ---
    cy = 0.017
    r.tube('cylinder', 'gun_metal', [(0, cy, -0.118, 0.052), (0, cy, 0.036, 0.052)], 8)
    r.tube('cylinder', 'gun_brass', [(0, cy, -0.118, 0.0535), (0, cy, -0.104, 0.0535)], 8)
    r.tube('cylinder', 'gun_brass', [(0, cy, 0.022, 0.0535), (0, cy, 0.036, 0.0535)], 8)
    r.tube('cylinder', 'gun_glow', [(0, cy, -0.054, 0.0535), (0, cy, -0.040, 0.0535)], 8)
    for k in range(6):
        a = math.radians(60 * k)
        r.ellipsoid('cylinder', 'gun_dark', (0.031 * math.sin(a), cy + 0.031 * math.cos(a), -0.119),
                    (0.0135, 0.0135, 0.006), 5, 2)

    # --- martillo (parte 'hammer'): curvo, con cresta para el pulgar ---
    r.tube('hammer', 'gun_metal', [(0, 0.075, 0.068, 0.011), (0, 0.10, 0.072, 0.012), (0, 0.122, 0.092, 0.013)], 4)
    r.box('hammer', 'gun_dark', -0.014, 0.114, 0.085, 0.014, 0.13, 0.12)
    r.save(os.path.join(out, 'revolver.obj'), 'Revolver en primera persona (canon hacia -Z) con partes')

    a = Anim('Revolver')
    a.muzzle(0, by, -0.545)
    a.part('barrel', 0, by, -0.3)
    a.part('body', 0, 0, 0)
    a.part('cylinder', 0, cy, -0.04)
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
    """Escopeta de dos canones paralelos: bandas, costilla, mira de laton, caja grabada
    con palanca, guardamonte con dos gatillos y culata de madera con tapa de laton."""
    s = Obj()
    by = 0.04

    # --- canones (parte 'barrels') ---
    for sx in (-0.038, 0.038):
        s.tube('barrels', 'gun_metal', [(sx, by, -0.08, 0.036), (sx, by, -0.35, 0.034), (sx, by, -0.62, 0.032)], 8)
        s.tube('barrels', 'gun_dark', [(sx, by, -0.62, 0.039), (sx, by, -0.66, 0.039)], 8)    # boca
        s.ellipsoid('barrels', 'gun_dark', (sx, by, -0.665), (0.026, 0.026, 0.006), 6, 2)       # hueco
    s.box('barrels', 'gun_brass', -0.014, by + 0.03, -0.62, 0.014, by + 0.052, -0.09)            # costilla entre canones
    s.ellipsoid('barrels', 'gun_brass', (0, by + 0.062, -0.60), (0.012, 0.012, 0.014), 5, 2)     # mira de laton
    for z in (-0.52, -0.30):
        s.box('barrels', 'gun_dark', -0.088, by - 0.046, z - 0.018, 0.088, by + 0.046, z + 0.018)  # bandas
        s.box('barrels', 'gun_brass', -0.09, by - 0.006, z - 0.020, 0.09, by + 0.006, z + 0.020)
    s.box('barrels', 'gun_glow', -0.08, by - 0.002, -0.46, 0.08, by + 0.002, -0.40)               # vena luminosa

    # --- guardamano de madera (parte 'forend', hija de los canones) ---
    s.ellipsoid('forend', 'gun_wood', (0, -0.035, -0.30), (0.082, 0.05, 0.135), 7, 3)
    s.box('forend', 'gun_dark', -0.05, -0.066, -0.44, 0.05, -0.04, -0.405)
    s.box('forend', 'gun_brass', -0.052, -0.045, -0.20, 0.052, -0.035, -0.19)

    # --- caja y culata (parte 'body') ---
    s.ellipsoid('body', 'gun_dark', (0, 0.0, 0.0), (0.105, 0.088, 0.125), 8, 4)
    for sx in (-1, 1):
        s.box('body', 'gun_metal', sx * 0.098 - 0.006, -0.05, -0.085, sx * 0.098 + 0.006, 0.055, 0.075)  # placa lateral
        s.box('body', 'gun_brass', sx * 0.1 - 0.002, 0.0, -0.07, sx * 0.1 + 0.002, 0.014, 0.06)          # grabado
        s.ellipsoid('body', 'gun_glow', (sx * 0.101, -0.02, 0.0), (0.004, 0.016, 0.022), 4, 2)
    s.box('body', 'gun_brass', -0.012, 0.07, -0.02, 0.012, 0.086, 0.13)                                   # palanca superior
    s.ellipsoid('body', 'gun_brass', (0, 0.086, 0.13), (0.018, 0.01, 0.02), 5, 2)
    s.tube('body', 'gun_metal', [(0, -0.07, -0.06, 0.008), (0, -0.14, -0.04, 0.008),
                                  (0, -0.16, 0.05, 0.008), (0, -0.09, 0.115, 0.008)], 4)                 # guardamonte
    for z in (-0.002, 0.045):
        s.box('body', 'gun_dark', -0.006, -0.125, z - 0.006, 0.006, -0.07, z + 0.006)                    # gatillos
    s.tube('body', 'gun_wood', [(0, -0.01, 0.10, 0.052), (0, -0.07, 0.30, 0.056), (0, -0.17, 0.47, 0.06)], 6)
    s.box('body', 'gun_brass', -0.052, -0.245, 0.465, 0.052, -0.095, 0.48)                               # tapa de laton
    s.box('body', 'gun_dark', -0.054, -0.15, 0.2, 0.054, -0.125, 0.225)                                  # tornillo de culata
    s.save(os.path.join(out, 'shotgun.obj'), 'Escopeta en primera persona (canon hacia -Z) con partes')

    a = Anim('Escopeta de dos canones')
    a.muzzle(0, by, -0.67)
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


def fists(out):
    """Puños vendados con nudillera de metal. Dos partes (fist_r / fist_l) para golpear
    con una u otra mano, agarrar, sujetar y lanzar."""
    f = Obj()
    for part, ox in (('fist_r', 0.0), ('fist_l', -0.72)):
        sx = 1 if part == 'fist_r' else -1
        # Mano cerrada: palma, cuatro dedos doblados al frente y el pulgar encima.
        f.ellipsoid(part, 'skin', (ox, 0.0, 0.0), (0.075, 0.068, 0.085), 7, 4)
        for i in range(4):
            x = ox + (i - 1.5) * 0.034
            f.ellipsoid(part, 'skin', (x, 0.012 - 0.002 * abs(i - 1.5), -0.078), (0.019, 0.025, 0.026), 5, 3)
        f.ellipsoid(part, 'skin', (ox - sx * 0.062, 0.016, -0.05), (0.024, 0.024, 0.048), 5, 3)
        # Nudillera de metal con puas cortas.
        f.box(part, 'gun_metal', ox - 0.076, 0.018, -0.103, ox + 0.076, 0.042, -0.066)
        for i in range(4):
            x = ox + (i - 1.5) * 0.034
            f.spike(part, 'gun_brass', (x, 0.03, -0.103), (x, 0.03, -0.138), 0.009)
        # Vendas en la muñeca y antebrazo largo hacia el hombro.
        f.tube(part, 'wrap', [(ox, 0.0, 0.05, 0.072), (ox, -0.005, 0.12, 0.068)], 8)
        f.tube(part, 'wrap', [(ox, 0.0, 0.07, 0.075), (ox, 0.0, 0.083, 0.075)], 8)
        f.tube(part, 'skin', [(ox, -0.005, 0.12, 0.064), (ox + sx * 0.02, -0.06, 0.34, 0.08),
                              (ox + sx * 0.05, -0.15, 0.62, 0.095)], 7)
        f.tube(part, 'wrap', [(ox + sx * 0.003, -0.012, 0.16, 0.07), (ox + sx * 0.007, -0.022, 0.22, 0.07)], 8)
    f.save(os.path.join(out, 'fists.obj'), 'Puños vendados con nudillera (frente hacia -Z)')

    a = Anim('Puños: golpe derecho/izquierdo, agarre, sujetar, lanzar')
    a.part('fist_r', 0.0, 0.0, 0.3)
    a.part('fist_l', -0.72, 0.0, 0.3)

    # Posicion de guardia: las manos suben un poco y se cierran hacia el centro.
    def guard(t, rpz=0.0, lpz=0.0, rpy=0.0, lpy=0.0, rrx=0.0, lrx=0.0):
        a.key(t, 'fist_r', rrx, 6, 0, 0, rpy, rpz)
        a.key(t, 'fist_l', lrx, -6, 0, 0, lpy, lpz)

    a.clip('idle', True, 2.4)
    for t, k in ((0, 0), (1.2, 1), (2.4, 0)):
        a.key(t, 'root', -0.5 * k, 0, 0.6 * k, 0.002 * k, 0.004 * k, 0)
        guard(t, rpy=0.006 * k, lpy=-0.006 * k)

    a.clip('walk', True, 0.62)
    n = 8
    for i in range(n + 1):
        t = 0.62 * i / n
        ph = 2 * math.pi * i / n
        a.key(t, 'root', 1.2 * math.cos(2 * ph), 0, 2.4 * math.sin(ph),
              0.011 * math.sin(ph), -0.008 * abs(math.sin(ph)) + 0.004, 0)
        guard(t, rpy=0.012 * math.sin(ph), lpy=-0.012 * math.sin(ph))

    a.clip('swap_out', False, 0.2)
    guard(0)
    a.key(0, 'root')
    a.key(0.2, 'root', -30, 0, 10, 0, -0.5, 0.1)
    guard(0.2)
    a.clip('swap_in', False, 0.32)
    a.key(0, 'root', -30, 0, 10, 0, -0.5, 0.1)
    a.key(0.2, 'root', 6, 0, -2, 0, 0.02, 0.0)
    a.key(0.32, 'root')
    guard(0); guard(0.32)

    # Golpe derecho: recoge un poco la mano, la lanza hacia el centro y vuelve.
    a.clip('fire', False, 0.34)
    a.key(0.0, 'root')
    a.key(0.04, 'root', 2, 6, 0, 0.02, 0.0, 0.03)
    a.key(0.09, 'root', -3, -7, 0, -0.03, 0.01, -0.02)
    a.key(0.2, 'root', -1, -3, 0, -0.01, 0.005, -0.01)
    a.key(0.34, 'root')
    a.key(0.00, 'fist_r', 0, 6, 0, 0, 0, 0)
    a.key(0.04, 'fist_r', 8, 12, 0, 0.05, -0.02, 0.1)
    a.key(0.09, 'fist_r', -6, 22, 0, -0.29, 0.1, -0.66)
    a.key(0.16, 'fist_r', -4, 20, 0, -0.27, 0.09, -0.6)
    a.key(0.34, 'fist_r', 0, 6, 0, 0, 0, 0)
    guard(0.0); a.key(0.09, 'fist_l', 0, -10, 0, 0.04, 0.02, -0.04)
    a.key(0.34, 'fist_l', 0, -6, 0, 0, 0, 0)

    # Golpe izquierdo: igual por el otro lado.
    a.clip('fire2', False, 0.34)
    a.key(0.0, 'root')
    a.key(0.04, 'root', 2, -6, 0, -0.02, 0.0, 0.03)
    a.key(0.09, 'root', -3, 7, 0, 0.03, 0.01, -0.02)
    a.key(0.2, 'root', -1, 3, 0, 0.01, 0.005, -0.01)
    a.key(0.34, 'root')
    a.key(0.00, 'fist_l', 0, -6, 0, 0, 0, 0)
    a.key(0.04, 'fist_l', 8, -12, 0, -0.05, -0.02, 0.1)
    a.key(0.09, 'fist_l', -6, -22, 0, 0.33, 0.1, -0.66)
    a.key(0.16, 'fist_l', -4, -20, 0, 0.31, 0.09, -0.6)
    a.key(0.34, 'fist_l', 0, -6, 0, 0, 0, 0)
    a.key(0.00, 'fist_r', 0, 6, 0, 0, 0, 0); a.key(0.09, 'fist_r', 0, 10, 0, -0.04, 0.02, -0.04)
    a.key(0.34, 'fist_r', 0, 6, 0, 0, 0, 0)

    # Agarre: las dos manos se lanzan al frente y se cierran sobre el enemigo.
    def clutch(t, shake=0.0):
        a.key(t, 'fist_r', -10, 30, 6, -0.26 + shake, 0.09, -0.52)
        a.key(t, 'fist_l', -10, -30, -6, 0.34 - shake, 0.09, -0.52)

    a.clip('grab', False, 0.3)
    a.key(0.0, 'root'); a.key(0.3, 'root', 0, 0, 0, 0, -0.02, 0.0)
    guard(0.0)
    a.key(0.08, 'fist_r', -4, 16, 0, -0.18, 0.1, -0.62); a.key(0.08, 'fist_l', -4, -16, 0, 0.24, 0.1, -0.62)
    clutch(0.3)

    # Sujetar: temblor mientras forcejea.
    a.clip('hold', True, 0.5)
    for t, s_ in ((0.0, 0.0), (0.125, 0.012), (0.25, 0.0), (0.375, -0.012), (0.5, 0.0)):
        clutch(t, s_)
        a.key(t, 'root', 0.8 * s_ * 80, 0, 0, 0, 0.004 * (1 if s_ else 0), 0)

    # Lanzar: tira hacia atras y arriba y empuja con todo el cuerpo.
    a.clip('throw', False, 0.46)
    a.key(0.0, 'root')
    a.key(0.12, 'root', 14, 0, 0, 0, 0.03, 0.12)
    a.key(0.2, 'root', -18, 0, 0, 0, -0.06, -0.2)
    a.key(0.46, 'root')
    clutch(0.0)
    a.key(0.12, 'fist_r', 28, 20, 10, -0.2, 0.34, 0.14); a.key(0.12, 'fist_l', 28, -20, -10, 0.28, 0.34, 0.14)
    a.key(0.2, 'fist_r', -32, 14, 0, -0.18, -0.04, -0.82); a.key(0.2, 'fist_l', -32, -14, 0, 0.24, -0.04, -0.82)
    guard(0.46)
    a.save(os.path.join(out, 'fists.aeanim'))


def dummy(out):
    """Muñeco de trapo: saco de arpillera cosido con parches, relleno de paja que
    asoma por cuello, muñecas y tobillos, ojos de boton y la boca cosida."""
    d = Obj()

    # Tronco: saco abultado con costura central, parches y soga en el cuello.
    d.ellipsoid('torso', 'cloth', (0, 1.14, 0), (0.34, 0.40, 0.23), 8, 4)
    d.ellipsoid('torso', 'cloth_dark', (0, 0.92, 0.01), (0.30, 0.20, 0.21), 7, 3)
    d.box('torso', 'stitch', -0.012, 0.86, -0.236, 0.012, 1.48, -0.205)
    for y in (0.9, 1.0, 1.1, 1.2, 1.3, 1.4):
        d.box('torso', 'stitch', -0.07, y - 0.008, -0.232, 0.07, y + 0.008, -0.205)
    d.box('torso', 'patch_red', 0.08, 1.14, -0.246, 0.30, 1.36, -0.20)
    d.box('torso', 'patch_blue', -0.30, 0.86, -0.236, -0.1, 1.04, -0.19)
    d.box('torso', 'patch_blue', -0.20, 1.12, 0.185, 0.04, 1.34, 0.235)
    d.tube('torso', 'rope', [(0, 1.50, 0, 0.14), (0, 1.56, 0, 0.14)], 8)
    d.horn('torso', 'straw', (0.05, 1.52, 0.02), (0.14, 1.72, 0.1), (0.04, 0.0, 0.04), 0.03, 4, 2)
    d.horn('torso', 'straw', (-0.06, 1.52, 0.0), (-0.16, 1.7, 0.0), (-0.05, 0.0, 0.03), 0.03, 4, 2)
    d.horn('torso', 'straw', (0.0, 0.72, 0.1), (0.04, 0.6, 0.2), (0, -0.1, 0.0), 0.03, 4, 2)   # relleno que se sale

    # Cabeza: saco redondo con ojos de boton, nariz de trapo y boca cosida; mechones de paja.
    d.ellipsoid('head', 'cloth', (0, 1.78, 0), (0.23, 0.25, 0.23), 8, 4)
    d.ellipsoid('head', 'patch_red', (0.0, 1.64, -0.17), (0.07, 0.06, 0.08), 6, 2)                 # nariz
    for sx in (-1, 1):
        d.ellipsoid('head', 'button', (sx * 0.093, 1.82, -0.195), (0.05, 0.05, 0.03), 6, 3)
        d.box('head', 'stitch', sx * 0.093 - 0.035, 1.82 - 0.006, -0.226, sx * 0.093 + 0.035, 1.82 + 0.006, -0.222)
        d.box('head', 'stitch', sx * 0.093 - 0.006, 1.82 - 0.035, -0.226, sx * 0.093 + 0.006, 1.82 + 0.035, -0.222)
    d.box('head', 'stitch', -0.1, 1.58, -0.21, 0.1, 1.595, -0.2)
    for x in (-0.09, -0.045, 0.0, 0.045, 0.09):
        d.box('head', 'stitch', x - 0.006, 1.55, -0.212, x + 0.006, 1.63, -0.2)
    for i, (x, z, bx, bz) in enumerate(((0.0, 0.0, 0.0, 0.05), (0.1, 0.05, 0.12, 0.08), (-0.1, 0.0, -0.12, 0.04),
                                         (0.0, -0.1, 0.0, -0.08), (0.05, 0.1, 0.1, 0.14))):
        d.horn('head', 'straw', (x, 1.98, z), (x + bx, 2.22, z + bz), (bx * 0.5, 0.02, bz * 0.5), 0.035, 4, 2)

    for sx, side in ((-1, 'l'), (1, 'r')):
        arm, leg = 'arm_' + side, 'leg_' + side
        # Brazos de tela flojos con puño de paja.
        d.ellipsoid(arm, 'cloth', (sx * 0.42, 1.38, 0.0), (0.12, 0.12, 0.12), 6, 3)
        d.tube(arm, 'cloth', [(sx * 0.42, 1.38, 0, 0.1), (sx * 0.5, 1.12, 0.01, 0.092), (sx * 0.54, 0.9, 0.02, 0.08)], 6)
        d.box(arm, 'patch_blue', sx * 0.5 - 0.1, 1.08, -0.11, sx * 0.5 + 0.1, 1.2, 0.07)
        d.tube(arm, 'rope', [(sx * 0.54, 0.88, 0.02, 0.085), (sx * 0.54, 0.84, 0.02, 0.085)], 7)
        d.horn(arm, 'straw', (sx * 0.54, 0.86, 0.02), (sx * 0.62, 0.62, 0.05), (sx * 0.03, 0, 0), 0.04, 4, 2)
        d.horn(arm, 'straw', (sx * 0.54, 0.86, 0.02), (sx * 0.52, 0.6, -0.06), (0, 0, -0.03), 0.04, 4, 2)

        # Piernas cortas y botas de cuero.
        d.tube(leg, 'cloth_dark', [(sx * 0.16, 0.8, 0, 0.12), (sx * 0.16, 0.5, 0.0, 0.1), (sx * 0.16, 0.22, 0.0, 0.092)], 6)
        d.box(leg, 'patch_red', sx * 0.16 - 0.08, 0.46, -0.12, sx * 0.16 + 0.08, 0.6, 0.1)
        d.tube(leg, 'rope', [(sx * 0.16, 0.26, 0, 0.097), (sx * 0.16, 0.22, 0, 0.097)], 7)
        d.ellipsoid(leg, 'leather', (sx * 0.16, 0.1, -0.06), (0.125, 0.1, 0.19), 6, 3)
        d.horn(leg, 'straw', (sx * 0.16, 0.24, 0.02), (sx * 0.16, 0.2, 0.14), (0, -0.04, 0.05), 0.035, 4, 1)
    d.save(os.path.join(out, 'dummy.obj'), 'Muñeco de trapo con paja y parches (mira hacia -Z)')

    a = Anim('Muñeco: idle, salto (walk), cabezazo (attack), caido (recover), agarrado (held)')
    a.part('torso', 0, 0.82, 0)
    a.part('head', 0, 1.55, 0, 'torso')
    a.part('arm_l', -0.42, 1.38, 0, 'torso')
    a.part('arm_r', 0.42, 1.38, 0, 'torso')
    a.part('leg_l', -0.16, 0.8, 0)
    a.part('leg_r', 0.16, 0.8, 0)

    def pose(t, torso=(0, 0, 0), tp=(0, 0, 0), head=(0, 0, 0), al=(0, 0, 0), ar=(0, 0, 0),
             ll=(0, 0, 0), lr=(0, 0, 0), lp=(0, 0, 0), rp=None):
        a.key(t, 'torso', torso[0], torso[1], torso[2], tp[0], tp[1], tp[2])
        a.key(t, 'head', *head)
        a.key(t, 'arm_l', *al)
        a.key(t, 'arm_r', *ar)
        a.key(t, 'leg_l', ll[0], ll[1], ll[2], lp[0], lp[1], lp[2])
        a.key(t, 'leg_r', lr[0], lr[1], lr[2], (rp or lp)[0], (rp or lp)[1], (rp or lp)[2])

    # Quieto: se balancea flojo, la cabeza cuelga de lado.
    a.clip('idle', True, 2.6)
    for t, k in ((0, 0), (1.3, 1), (2.6, 0)):
        pose(t, torso=(2 + 2 * k, 4 * k, -3 + 6 * k), head=(8 - 10 * k, -10 + 20 * k, 6 - 12 * k),
             al=(6 + 4 * k, 0, -8 - 4 * k), ar=(8 - 5 * k, 0, 8 + 4 * k))

    # Salto (walk): el reloj de Game va de 0 (aterrizaje) a ~0.8; se agacha hasta ~0.25,
    # despega, brazos y cabeza flotan arriba, y cae con las piernas estiradas.
    a.clip('walk', True, 0.82)
    pose(0.00, torso=(-6, 0, 0), tp=(0, 0.02, 0), head=(10, 0, 0), al=(150, 0, -26), ar=(150, 0, 26),
         ll=(6, 0, 0), lr=(6, 0, 0))
    pose(0.07, torso=(-26, 0, 0), tp=(0, -0.22, -0.04), head=(34, 0, 0), al=(34, 0, -20), ar=(34, 0, 20),
         ll=(30, 0, 0), lr=(30, 0, 0), lp=(0, -0.2, 0.0))
    pose(0.22, torso=(-30, 0, 0), tp=(0, -0.28, -0.05), head=(-30, 0, 0), al=(-34, 0, -10), ar=(-34, 0, 10),
         ll=(50, 0, 0), lr=(50, 0, 0), lp=(0, -0.26, 0.0))
    pose(0.31, torso=(6, 0, 0), tp=(0, 0.04, 0), head=(-8, 0, 0), al=(150, 0, -30), ar=(150, 0, 30),
         ll=(-8, 0, 0), lr=(-8, 0, 0))
    pose(0.55, torso=(-4, 8, 0), tp=(0, 0.02, 0), head=(14, -14, 8), al=(120, 0, -52), ar=(120, 0, 52),
         ll=(22, 0, 0), lr=(-12, 0, 0))
    pose(0.82, torso=(-6, 0, 0), tp=(0, 0.02, 0), head=(10, 0, 0), al=(150, 0, -26), ar=(150, 0, 26),
         ll=(6, 0, 0), lr=(6, 0, 0))

    # Cabezazo (attack): se echa hacia atras y vibra; golpea hacia 0.41 s y rebota.
    a.clip('attack', False, 0.75)
    pose(0.00, torso=(2, 0, 0), head=(0, 0, 0), al=(6, 0, -8), ar=(6, 0, 8))
    pose(0.12, torso=(14, 0, 0), tp=(0, 0, 0.06), head=(-36, 0, 0), al=(-24, 0, -22), ar=(-24, 0, 22),
         ll=(-10, 0, 0), lr=(-10, 0, 0))
    pose(0.24, torso=(20, 0, 3), tp=(0, -0.04, 0.1), head=(-48, 4, 0), al=(-34, 0, -28), ar=(-34, 0, 28),
         ll=(-14, 0, 0), lr=(-14, 0, 0))
    pose(0.34, torso=(22, 0, -3), tp=(0, -0.05, 0.12), head=(-52, -4, 0), al=(-36, 0, -30), ar=(-36, 0, 30),
         ll=(-16, 0, 0), lr=(-16, 0, 0))
    pose(0.41, torso=(-34, 0, 0), tp=(0, -0.08, -0.34), head=(46, 0, 0), al=(80, 0, -50), ar=(80, 0, 50),
         ll=(14, 0, 0), lr=(14, 0, 0))
    pose(0.52, torso=(-22, 0, 0), tp=(0, -0.04, -0.22), head=(24, 0, 0), al=(40, 0, -30), ar=(40, 0, 30),
         ll=(8, 0, 0), lr=(8, 0, 0))
    pose(0.75, torso=(2, 0, 0), head=(0, 0, 0), al=(6, 0, -8), ar=(6, 0, 8))

    # Caido (recover): vuela, cae de espaldas, se queda tirado y se incorpora mareado.
    a.clip('recover', False, 1.1)
    pose(0.00, torso=(28, 0, 0), tp=(0, 0.0, 0), head=(20, 0, 0), al=(150, 0, -70), ar=(150, 0, 70),
         ll=(-30, 0, 0), lr=(-40, 0, 0))
    pose(0.18, torso=(84, 0, 0), tp=(0, -0.78, 0.2), head=(-20, 14, 0), al=(150, 0, -60), ar=(150, 0, 60),
         ll=(84, 0, 6), lr=(80, 0, -6), lp=(0, -0.76, 0.0))
    pose(0.5, torso=(80, 0, 0), tp=(0, -0.76, 0.2), head=(-14, -16, 6), al=(140, 0, -76), ar=(160, 0, 70),
         ll=(86, 0, 10), lr=(78, 0, -12), lp=(0, -0.76, 0.0))
    pose(0.78, torso=(60, 0, 0), tp=(0, -0.55, 0.15), head=(10, 10, 0), al=(90, 0, -40), ar=(90, 0, 40),
         ll=(70, 0, 4), lr=(66, 0, -4), lp=(0, -0.55, 0.0))
    pose(1.1, torso=(8, 6, 5), tp=(0, 0, 0), head=(18, 12, -10), al=(12, 0, -12), ar=(12, 0, 12),
         ll=(2, 0, 0), lr=(2, 0, 0))

    # Agarrado: patalea y mueve los brazos en el aire.
    a.clip('held', True, 0.6)
    for t, s_ in ((0.0, 1), (0.15, -1), (0.3, 1), (0.45, -1), (0.6, 1)):
        pose(t, torso=(8, 6 * s_, 4 * s_), tp=(0, 0.0, 0), head=(14, 16 * s_, 10 * s_),
             al=(130 - 50 * s_, 0, -45 - 20 * s_), ar=(130 + 50 * s_, 0, 45 - 20 * s_),
             ll=(30 * s_, 0, 0), lr=(-30 * s_, 0, 0))
    a.save(os.path.join(out, 'dummy.aeanim'))


def bull(out, name, k, calf):
    """Toro (k = escala; calf = novillo, mas pequeno y de cuernos cortos). Cuadrupedo
    que mira hacia -Z: cuerpo de joroba, cuernos de marfil, anillo en la nariz y
    banderillas clavadas en el lomo."""
    b = Obj()

    def S(*v):
        return tuple(x * k for x in v)

    # Cuerpo: anca, barril, paleta y morrillo.
    b.ellipsoid('torso', 'hide', S(0, 1.00, 0.55), S(0.46, 0.46, 0.55), 7, 4)
    b.ellipsoid('torso', 'hide', S(0, 1.02, -0.05), S(0.52, 0.50, 0.62), 7, 4)
    b.ellipsoid('torso', 'hide', S(0, 1.16, -0.62), S(0.50, 0.55, 0.52), 7, 4)
    b.ellipsoid('torso', 'hide_dark', S(0, 1.60, -0.58), S(0.34, 0.24, 0.40), 6, 3)
    b.ellipsoid('torso', 'hide_light', S(0, 0.72, -0.10), S(0.40, 0.22, 0.55), 6, 3)
    if not calf:
        # Banderillas con cinta, clavadas en el morrillo.
        for x, z, c in ((-0.12, -0.62, 'cape_red'), (0.14, -0.5, 'patch_blue')):
            b.tube('torso', 'gold', [S(x, 1.76, z, 0.016), S(x + 0.05, 2.12, z + 0.05, 0.012)], 4)
            b.box('torso', c, *S(x + 0.02, 1.98, z + 0.03, x + 0.14, 2.08, z + 0.05))

    # Cola con mechon.
    b.tube('tail', 'hide', [S(0, 1.18, 0.96, 0.06), S(0, 0.92, 1.28, 0.045), S(0, 0.62, 1.36, 0.035)], 5)
    b.ellipsoid('tail', 'hide_dark', S(0, 0.50, 1.36), S(0.07, 0.15, 0.07), 5, 3)

    # Cabeza: craneo, hocico claro, anillo, ojos rojos, orejas y cuernos.
    b.ellipsoid('head', 'hide', S(0, 1.20, -1.25), S(0.27, 0.28, 0.32), 7, 3)
    b.ellipsoid('head', 'hide_light', S(0, 1.02, -1.56), S(0.19, 0.16, 0.22), 6, 3)
    ring = [S(0.075 * math.cos(a * math.pi / 5), 0.90 + 0.075 * math.sin(a * math.pi / 5), -1.74) + (0.012 * k,)
            for a in range(11)]
    b.tube('head', 'gold', ring, 4, caps=False)
    for sx in (-1, 1):
        b.ellipsoid('head', 'eye_red', S(sx * 0.14, 1.28, -1.45), S(0.04, 0.035, 0.03), 4, 2)
        b.ellipsoid('head', 'hide_dark', S(sx * 0.34, 1.32, -1.12), S(0.12, 0.05, 0.08), 5, 2)
        hl = 0.6 if calf else 1.0
        b.tube('head', 'bone', [S(sx * 0.22, 1.33, -1.20, 0.075 * hl), S(sx * (0.22 + 0.22 * hl), 1.38, -1.17, 0.065 * hl),
                                S(sx * (0.22 + 0.34 * hl), 1.38 + 0.14 * hl, -1.24, 0.05 * hl),
                                S(sx * (0.22 + 0.28 * hl), 1.38 + 0.32 * hl, -1.42, 0.028 * hl),
                                S(sx * (0.22 + 0.16 * hl), 1.38 + 0.42 * hl, -1.64, 0.0)], 5)

    # Patas: la delantera cuelga recta, la trasera doblada hacia atras; pezunas oscuras.
    for sx, side in ((-1, 'l'), (1, 'r')):
        for z, tag, back in ((-0.62, 'f', 0.0), (0.62, 'b', 0.18)):
            leg = 'leg_%s%s' % (tag, side)
            x = sx * 0.30
            b.tube(leg, 'hide', [S(x, 1.04, z, 0.17), S(x, 0.56, z + back, 0.12)], 5)
            b.tube(leg, 'hide_dark', [S(x, 0.56, z + back, 0.11), S(x, 0.14, z, 0.07)], 5)
            b.ellipsoid(leg, 'hide_dark', S(x, 0.07, z - 0.03), S(0.10, 0.07, 0.12), 5, 3)
    name_ = name
    b.save(os.path.join(out, name_ + '.obj'), 'Toro %s (mira hacia -Z)' % name_)

    a = Anim('Toro: idle, walk, windup, charge, recover, attack')
    a.part('torso', 0, 1.0 * k, 0.0)
    a.part('head', 0, 1.30 * k, -1.0 * k, 'torso')
    a.part('tail', 0, 1.18 * k, 0.96 * k, 'torso')
    for sx, side in ((-1, 'l'), (1, 'r')):
        a.part('leg_f' + side, sx * 0.30 * k, 1.0 * k, -0.62 * k)
        a.part('leg_b' + side, sx * 0.30 * k, 1.0 * k, 0.62 * k)

    def pose(t, torso=(0, 0, 0), tp=(0, 0, 0), head=(0, 0, 0), tail=(0, 0, 0),
             fl=0, fr=0, bl=0, br=0, fp=0.0):
        a.key(t, 'torso', torso[0], torso[1], torso[2], tp[0] * k, tp[1] * k, tp[2] * k)
        a.key(t, 'head', *head)
        a.key(t, 'tail', *tail)
        a.key(t, 'leg_fl', fl, 0, 0, 0, fp * k, 0)
        a.key(t, 'leg_fr', fr, 0, 0, 0, fp * k, 0)
        a.key(t, 'leg_bl', bl, 0, 0, 0, fp * k, 0)
        a.key(t, 'leg_br', br, 0, 0, 0, fp * k, 0)

    # Quieto: respira, mueve la cabeza y rasca una vez el suelo.
    a.clip('idle', True, 3.2)
    pose(0.0, torso=(0, 0, 0), head=(2, -8, 0), tail=(0, -12, 0))
    pose(0.8, torso=(-1.5, 0, 0), tp=(0, 0.01, 0), head=(-6, 8, 0), tail=(0, 12, 0))
    pose(1.5, torso=(0, 0, 0), head=(-14, 4, 0), tail=(0, -10, 0))
    pose(1.8, torso=(-2, 0, 0), head=(-22, 0, 0), tail=(0, 8, 0), fl=34)
    pose(2.0, torso=(-2, 0, 0), head=(-22, 0, 0), tail=(0, 8, 0), fl=-14)
    pose(2.2, torso=(-2, 0, 0), head=(-22, 0, 0), tail=(0, -8, 0), fl=36)
    pose(2.5, torso=(0, 0, 0), head=(-4, -6, 0), tail=(0, 10, 0))
    pose(3.2, torso=(0, 0, 0), head=(2, -8, 0), tail=(0, -12, 0))

    # Trote: patas en diagonal.
    a.clip('walk', True, 0.7)
    n = 8
    for i in range(n + 1):
        t = 0.7 * i / n
        ph = 2 * math.pi * i / n
        sn = math.sin(ph)
        pose(t, torso=(-2, 3 * sn, 2 * sn), tp=(0, 0.035 * abs(math.cos(ph)), 0), head=(-8 + 4 * sn, -5 * sn, 0),
             tail=(8, 20 * sn, 0), fl=34 * sn, br=34 * sn, fr=-34 * sn, bl=-34 * sn)

    # Preparacion: baja la cabeza y escarba con la pata delantera, cola en alto.
    a.clip('windup', False, 0.8)
    pose(0.0, head=(0, 0, 0))
    pose(0.14, torso=(-9, 0, 0), tp=(0, -0.10, -0.02), head=(-38, 0, 0), tail=(38, 0, 0), fl=48, fp=-0.0)
    pose(0.26, torso=(-9, 0, 0), tp=(0, -0.10, -0.02), head=(-40, 6, 0), tail=(40, 8, 0), fl=-34)
    pose(0.38, torso=(-9, 0, 0), tp=(0, -0.10, -0.02), head=(-38, -6, 0), tail=(40, -8, 0), fl=50)
    pose(0.50, torso=(-9, 0, 0), tp=(0, -0.10, -0.02), head=(-40, 6, 0), tail=(40, 8, 0), fl=-34, fr=40)
    pose(0.62, torso=(-9, 0, 0), tp=(0, -0.10, -0.02), head=(-38, -6, 0), tail=(40, -8, 0), fl=40, fr=-30)
    pose(0.80, torso=(-12, 0, 0), tp=(0, -0.14, -0.03), head=(-46, 0, 0), tail=(48, 0, 0), fl=20, fr=20, bl=-10, br=-10)

    # Embestida: galope con la cabeza gacha y los cuernos al frente.
    a.clip('charge', True, 0.32)
    n = 6
    for i in range(n + 1):
        t = 0.32 * i / n
        ph = 2 * math.pi * i / n
        pose(t, torso=(-5 + 3 * math.sin(ph), 0, 0), tp=(0, 0.06 * math.sin(2 * ph), 0), head=(-48, 0, 0),
             tail=(50, 0, 10 * math.sin(ph)), fl=48 * math.sin(ph), fr=48 * math.sin(ph + 0.5),
             bl=-52 * math.sin(ph + 2.6), br=-52 * math.sin(ph + 3.1))

    # Frenada: patas delanteras clavadas, cabeza arriba, sacude y se recompone.
    a.clip('recover', False, 0.9)
    pose(0.0, torso=(-5, 0, 0), head=(-48, 0, 0), tail=(50, 0, 0), fl=50, fr=50, bl=-30, br=-30)
    pose(0.14, torso=(10, 0, 0), tp=(0, -0.06, 0.06), head=(14, 0, 0), tail=(10, 0, 0), fl=62, fr=62, bl=-20, br=-20)
    pose(0.4, torso=(6, 0, 0), tp=(0, -0.03, 0.04), head=(-6, 24, 0), tail=(0, 14, 0), fl=30, fr=24, bl=-8, br=-8)
    pose(0.65, torso=(2, 0, 0), head=(-4, -22, 0), tail=(0, -14, 0), fl=10, fr=8)
    pose(0.9, torso=(0, 0, 0), head=(2, -8, 0), tail=(0, -12, 0))

    # Cornada (cuerpo a cuerpo): se echa atras, agacha y levanta la cabeza de golpe en ~0.5 s.
    a.clip('attack', False, 0.75)
    pose(0.0, head=(2, -8, 0))
    pose(0.15, torso=(8, 0, 0), tp=(0, -0.02, 0.1), head=(16, 0, 0), tail=(30, 0, 0), fl=26, fr=26)
    pose(0.34, torso=(-10, 0, 0), tp=(0, -0.10, 0.12), head=(-52, 0, 0), tail=(40, 0, 0), fl=18, fr=18, bl=-12, br=-12)
    pose(0.5, torso=(-4, 0, 0), tp=(0, -0.02, -0.42), head=(34, 0, 0), tail=(20, 0, 0), fl=44, fr=44, bl=-30, br=-30)
    pose(0.62, torso=(0, 0, 0), tp=(0, 0, -0.30), head=(20, 0, 0), tail=(10, 0, 0), fl=30, fr=30, bl=-18, br=-18)
    pose(0.75, head=(2, -8, 0))
    a.save(os.path.join(out, name_ + '.aeanim'))


def minotaur(out):
    """Minotauro: cuerpo humano enorme y musculoso, cabeza de toro con cuernos, grilletes
    de oro y un faldon rojo. Mira hacia -Z."""
    m = Obj()

    # Cintura y faldon.
    m.tube('torso', 'cape_red', [(0, 1.66, 0, 0.42), (0, 1.02, 0, 0.52)], 8)
    m.tube('torso', 'gold', [(0, 1.62, 0, 0.44), (0, 1.72, 0, 0.44)], 8, caps=False)
    m.box('torso', 'gold', -0.12, 1.62, -0.47, 0.12, 1.76, -0.40)
    # Abdomen, pecho, espalda, trapecios.
    m.ellipsoid('torso', 'muscle', (0, 1.98, -0.02), (0.40, 0.32, 0.30), 8, 4)
    for y in (1.84, 2.0, 2.16):
        m.box('torso', 'muscle_dark', -0.19, y, -0.32, -0.02, y + 0.12, -0.28)
        m.box('torso', 'muscle_dark', 0.02, y, -0.32, 0.19, y + 0.12, -0.28)
    m.ellipsoid('torso', 'muscle', (0, 2.45, -0.06), (0.70, 0.46, 0.42), 9, 4)
    m.box('torso', 'muscle_dark', -0.015, 2.2, -0.48, 0.015, 2.62, -0.40)
    m.ellipsoid('torso', 'muscle', (0, 2.30, 0.18), (0.64, 0.50, 0.32), 8, 3)
    m.ellipsoid('torso', 'muscle', (0, 2.90, 0.0), (0.40, 0.22, 0.30), 7, 3)

    # Cabeza de toro: craneo oscuro, hocico claro, anillo de oro, ojos rojos, cuernos.
    m.ellipsoid('head', 'hide', (0, 3.14, -0.20), (0.31, 0.33, 0.37), 8, 4)
    m.ellipsoid('head', 'hide_light', (0, 2.98, -0.58), (0.20, 0.17, 0.24), 7, 3)
    ring = [(0.08 * math.cos(a * math.pi / 5), 2.86 + 0.08 * math.sin(a * math.pi / 5), -0.80, 0.014)
            for a in range(11)]
    m.tube('head', 'gold', ring, 4, caps=False)
    m.ellipsoid('head', 'hide_dark', (0, 3.38, 0.05), (0.26, 0.30, 0.22), 7, 3)     # melena
    for sx in (-1, 1):
        m.ellipsoid('head', 'eye_red', (sx * 0.15, 3.22, -0.50), (0.05, 0.04, 0.035), 4, 2)
        m.ellipsoid('head', 'hide_dark', (sx * 0.38, 3.22, -0.12), (0.14, 0.06, 0.09), 5, 2)
        m.tube('head', 'bone', [(sx * 0.26, 3.30, -0.18, 0.10), (sx * 0.52, 3.36, -0.16, 0.09),
                                (sx * 0.76, 3.52, -0.24, 0.07), (sx * 0.80, 3.82, -0.42, 0.045),
                                (sx * 0.66, 4.02, -0.66, 0.0)], 6)

    for sx, side in ((-1, 'l'), (1, 'r')):
        arm, fore, leg = 'arm_' + side, 'fore_' + side, 'leg_' + side
        # Hombro y brazo; brazalete y cadena rota.
        m.ellipsoid(arm, 'muscle', (sx * 0.86, 2.74, 0.0), (0.30, 0.27, 0.30), 7, 3)
        m.tube(arm, 'muscle', [(sx * 0.86, 2.72, 0.0, 0.26), (sx * 0.98, 2.30, -0.04, 0.23)], 7)
        m.tube(arm, 'gold', [(sx * 0.93, 2.50, -0.02, 0.26), (sx * 0.95, 2.40, -0.02, 0.26)], 8, caps=False)
        # Antebrazo y punyo enorme.
        m.tube(fore, 'muscle', [(sx * 0.98, 2.30, -0.04, 0.22), (sx * 1.0, 1.80, -0.12, 0.21),
                                (sx * 1.0, 1.52, -0.2, 0.17)], 7)
        m.tube(fore, 'gold', [(sx * 1.0, 1.66, -0.17, 0.22), (sx * 1.0, 1.52, -0.2, 0.2)], 8, caps=False)
        m.ellipsoid(fore, 'muscle', (sx * 1.0, 1.36, -0.24), (0.23, 0.21, 0.23), 7, 3)
        for i in range(3):
            m.ellipsoid(fore, 'gun_metal', (sx * 1.0, 1.52 - i * 0.12, 0.0 + i * 0.01), (0.04, 0.05, 0.03), 4, 2)
        # Pierna con grebas de oro y pezuna.
        m.tube(leg, 'muscle', [(sx * 0.30, 1.56, 0.0, 0.31), (sx * 0.34, 0.86, -0.04, 0.25),
                              (sx * 0.34, 0.24, 0.0, 0.17)], 7)
        m.tube(leg, 'gold', [(sx * 0.34, 0.62, -0.02, 0.21), (sx * 0.34, 0.40, -0.01, 0.2)], 8, caps=False)
        m.ellipsoid(leg, 'hide_dark', (sx * 0.34, 0.11, -0.09), (0.21, 0.12, 0.3), 6, 3)
    m.save(os.path.join(out, 'minotaur.obj'), 'Minotauro: cuerpo humano, cabeza de toro (mira hacia -Z)')

    a = Anim('Minotauro: idle, walk, windup, charge, recover, attack, slam, roar')
    a.part('torso', 0, 1.62, 0.0)
    a.part('head', 0, 2.95, -0.05, 'torso')
    a.part('arm_l', -0.86, 2.74, 0.0, 'torso')
    a.part('arm_r', 0.86, 2.74, 0.0, 'torso')
    a.part('fore_l', -0.98, 2.30, -0.04, 'arm_l')
    a.part('fore_r', 0.98, 2.30, -0.04, 'arm_r')
    a.part('leg_l', -0.30, 1.56, 0.0)
    a.part('leg_r', 0.30, 1.56, 0.0)

    def pose(t, root=(0, 0, 0), torso=(0, 0, 0), head=(0, 0, 0), al=(0, 0, 0), ar=(0, 0, 0),
             fl=0, fr=0, ll=0, lr=0, tp=(0, 0, 0)):
        a.key(t, 'root', 0, 0, 0, root[0], root[1], root[2])
        a.key(t, 'torso', torso[0], torso[1], torso[2], tp[0], tp[1], tp[2])
        a.key(t, 'head', *head)
        a.key(t, 'arm_l', *al)
        a.key(t, 'arm_r', *ar)
        a.key(t, 'fore_l', fl, 0, 0)
        a.key(t, 'fore_r', fr, 0, 0)
        a.key(t, 'leg_l', ll, 0, 0)
        a.key(t, 'leg_r', lr, 0, 0)

    # Quieto: respira ancho, punyos cerrados, resopla.
    a.clip('idle', True, 3.0)
    for t, v in ((0.0, 0), (1.5, 1), (3.0, 0)):
        pose(t, torso=(-3 - 2 * v, 3 * v, 0), tp=(0, 0.02 * v, 0), head=(4 - 10 * v, -10 + 20 * v, 0),
             al=(6 + 3 * v, 0, -10 - 4 * v), ar=(6 + 3 * v, 0, 10 + 4 * v), fl=-22 - 6 * v, fr=-22 - 6 * v)

    # Paso pesado.
    a.clip('walk', True, 1.05)
    n = 8
    for i in range(n + 1):
        t = 1.05 * i / n
        ph = 2 * math.pi * i / n
        sn = math.sin(ph)
        pose(t, torso=(-8, 6 * sn, 2 * sn), tp=(0, 0.05 * abs(math.cos(ph)), 0), head=(10, -8 * sn, 0),
             al=(-26 * sn, 0, -10), ar=(26 * sn, 0, 10), fl=-35 + 10 * sn, fr=-35 - 10 * sn,
             ll=30 * sn, lr=-30 * sn)

    # Preparacion: se encorva, baja los cuernos y escarba con un pie.
    a.clip('windup', False, 0.95)
    pose(0.0, torso=(-3, 0, 0), head=(4, 0, 0), al=(6, 0, -10), ar=(6, 0, 10), fl=-22, fr=-22)
    for t, ll in ((0.22, 40), (0.4, -34), (0.58, 40), (0.76, -34), (0.95, 20)):
        pose(t, root=(0, -0.22, 0), torso=(-26, 0, 0), tp=(0, 0, -0.1), head=(-34, 0, 0),
             al=(-40, 0, -30), ar=(-40, 0, 30), fl=-40, fr=-40, ll=ll, lr=-28 if t < 0.9 else -10)

    # Embestida: tronco cargado hacia delante, cuernos al frente, brazos atras.
    a.clip('charge', True, 0.42)
    n = 6
    for i in range(n + 1):
        t = 0.42 * i / n
        ph = 2 * math.pi * i / n
        sn = math.sin(ph)
        pose(t, root=(0, 0.06 * abs(math.cos(ph)) - 0.08, 0), torso=(-38, 0, 2 * sn), head=(-30, 0, 0),
             al=(-60 - 8 * sn, 0, -18), ar=(-60 + 8 * sn, 0, 18), fl=-30, fr=-30, ll=52 * sn, lr=-52 * sn)

    # Derrape y vuelta a erguirse.
    a.clip('recover', False, 1.2)
    pose(0.0, root=(0, -0.08, 0), torso=(-38, 0, 0), head=(-30, 0, 0), al=(-60, 0, -18), ar=(-60, 0, 18), fl=-30, fr=-30, ll=30, lr=-30)
    pose(0.16, root=(0, -0.18, 0.1), torso=(14, 0, 0), head=(18, 0, 0), al=(40, 0, -40), ar=(40, 0, 40), fl=-40, fr=-40, ll=-48, lr=-52)
    pose(0.5, root=(0, -0.1, 0.05), torso=(6, 6, 0), head=(-4, 24, 0), al=(20, 0, -20), ar=(20, 0, 20), fl=-30, fr=-30, ll=-18, lr=-20)
    pose(0.85, root=(0, -0.04, 0), torso=(-2, -4, 0), head=(0, -22, 0), al=(8, 0, -12), ar=(8, 0, 12), fl=-24, fr=-24, ll=-4, lr=-4)
    pose(1.2, torso=(-3, 0, 0), head=(4, 0, 0), al=(6, 0, -10), ar=(6, 0, 10), fl=-22, fr=-22)

    # Golpe de puno cruzado con el brazo derecho: pega a ~0.5 s.
    a.clip('attack', False, 1.0)
    pose(0.0, torso=(-3, 0, 0), head=(4, 0, 0), al=(6, 0, -10), ar=(6, 0, 10), fl=-22, fr=-22)
    pose(0.22, root=(0, -0.1, 0.1), torso=(8, 32, 0), head=(10, 20, 0), al=(30, 0, -20), ar=(-70, 0, 40), fl=-30, fr=-80, ll=-12, lr=14)
    pose(0.4, root=(0, -0.12, 0.14), torso=(10, 38, 0), head=(12, 26, 0), al=(30, 0, -20), ar=(-82, 0, 44), fl=-30, fr=-92, ll=-14, lr=18)
    pose(0.5, root=(0, -0.06, -0.5), torso=(-24, -34, 0), head=(-10, -22, 0), al=(40, 0, -20), ar=(96, 0, 12), fl=-30, fr=-6, ll=22, lr=-24)
    pose(0.64, root=(0, -0.04, -0.4), torso=(-18, -26, 0), head=(0, -14, 0), al=(30, 0, -20), ar=(80, 0, 10), fl=-30, fr=-10, ll=16, lr=-16)
    pose(1.0, torso=(-3, 0, 0), head=(4, 0, 0), al=(6, 0, -10), ar=(6, 0, 10), fl=-22, fr=-22)

    # Pisotón: salta con los dos brazos arriba y los estrella contra el suelo (impacto a ~0.55 de la duracion).
    a.clip('slam', False, 1.5)
    pose(0.0, torso=(-3, 0, 0), head=(4, 0, 0), al=(6, 0, -10), ar=(6, 0, 10), fl=-22, fr=-22)
    pose(0.3, root=(0, -0.2, 0), torso=(10, 0, 0), head=(14, 0, 0), al=(-60, 0, -20), ar=(-60, 0, 20), fl=-40, fr=-40, ll=30, lr=30)
    pose(0.55, root=(0, 0.6, 0), torso=(16, 0, 0), head=(22, 0, 0), al=(-168, 0, -14), ar=(-168, 0, 14), fl=-16, fr=-16, ll=-14, lr=-14)
    pose(0.8, root=(0, -0.1, -0.35), torso=(-40, 0, 0), head=(-26, 0, 0), al=(56, 0, -10), ar=(56, 0, 10), fl=-10, fr=-10, ll=20, lr=20)
    pose(1.0, root=(0, -0.2, -0.25), torso=(-36, 0, 0), head=(-20, 0, 0), al=(50, 0, -10), ar=(50, 0, 10), fl=-10, fr=-10, ll=22, lr=22)
    pose(1.5, torso=(-3, 0, 0), head=(4, 0, 0), al=(6, 0, -10), ar=(6, 0, 10), fl=-22, fr=-22)

    # Rugido: echa el pecho atras, hocico al cielo y brazos abiertos, temblando.
    a.clip('roar', False, 1.8)
    pose(0.0, torso=(-3, 0, 0), head=(4, 0, 0), al=(6, 0, -10), ar=(6, 0, 10), fl=-22, fr=-22)
    pose(0.35, root=(0, -0.1, 0), torso=(14, 0, 0), head=(36, 0, 0), al=(10, 0, -64), ar=(10, 0, 64), fl=-50, fr=-50, ll=-6, lr=-6)
    for i in range(1, 17):
        t = 0.35 + 0.075 * i
        s_ = 1 if i % 2 else -1
        pose(t, root=(0, -0.08, 0), torso=(16, 2.5 * s_, 2 * s_), head=(38 + 3 * s_, 3 * s_, 0),
             al=(12, 0, -68 + 4 * s_), ar=(12, 0, 68 - 4 * s_), fl=-54, fr=-54, ll=-6, lr=-6)
    pose(1.8, torso=(-3, 0, 0), head=(4, 0, 0), al=(6, 0, -10), ar=(6, 0, 10), fl=-22, fr=-22)
    a.save(os.path.join(out, 'minotaur.aeanim'))


def ammo(out):
    """Paquetes de balas que sueltan los enemigos (modelos sin animacion)."""
    r = Obj()
    # Seis cartuchos de revolver de pie, atados con una cinta.
    for i, (x, z) in enumerate(((-0.07, -0.04), (0.0, -0.04), (0.07, -0.04), (-0.07, 0.04), (0.0, 0.04), (0.07, 0.04))):
        r.tube('root', 'gun_brass', [(x, 0.0, z, 0.032), (x, 0.13, z, 0.03)], 8)
        r.tube('root', 'ammo_tip', [(x, 0.13, z, 0.028), (x, 0.17, z, 0.018), (x, 0.19, z, 0.0)], 8)
        r.tube('root', 'gun_metal', [(x, 0.0, z, 0.036), (x, 0.012, z, 0.036)], 8)
    r.box('root', 'gun_grip', -0.12, 0.05, -0.085, 0.12, 0.085, 0.085)
    r.box('root', 'gun_glow', -0.1, 0.06, -0.087, 0.1, 0.07, -0.083)
    r.save(os.path.join(out, 'ammo_revolver.obj'), 'Paquete de balas de revolver')

    s = Obj()
    # Tres cartuchos de escopeta rojos con base de laton.
    for x in (-0.07, 0.0, 0.07):
        s.tube('root', 'shell_red', [(x, 0.03, 0.0, 0.04), (x, 0.17, 0.0, 0.039)], 8)
        s.tube('root', 'gun_brass', [(x, 0.0, 0.0, 0.042), (x, 0.045, 0.0, 0.042)], 8)
        s.tube('root', 'gun_dark', [(x, 0.17, 0.0, 0.032), (x, 0.185, 0.0, 0.03)], 8)
    s.box('root', 'gun_grip', -0.13, 0.08, -0.05, 0.13, 0.11, 0.05)
    s.box('root', 'gun_glow', -0.11, 0.09, -0.052, 0.11, 0.1, -0.048)
    s.save(os.path.join(out, 'ammo_shotgun.obj'), 'Paquete de cartuchos de escopeta')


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
    for make in (demon, brute, revolver, shotgun, fists, dummy, ammo, statics):
        make(out)
    bull(out, 'bull', 1.0, False)
    bull(out, 'calf', 0.72, True)
    minotaur(out)
    print('modelos escritos en', out)
