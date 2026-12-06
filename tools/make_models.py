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
    d = Obj()
    for sx, side in ((-1, 'l'), (1, 'r')):
        d.box('leg_' + side, 'flesh_dark', sx * 0.28 - 0.11, 0.0, -0.12, sx * 0.28 + 0.11, 0.75, 0.12)
        d.box('arm_' + side, 'flesh', sx * 0.55 - 0.1, 0.7, -0.5, sx * 0.55 + 0.1, 0.92, 0.05)
        d.box('arm_' + side, 'flesh', sx * 0.55 - 0.1, 0.85, -0.1, sx * 0.55 + 0.1, 1.42, 0.1)
        d.spike('arm_' + side, 'bone', (sx * 0.55, 0.8, -0.5), (sx * 0.55, 0.72, -0.78), 0.08)
        d.spike('head', 'bone', (sx * 0.17, 1.86, 0), (sx * 0.42, 2.18, -0.05), 0.08)
        d.box('head', 'eye', sx * 0.11 - 0.055, 1.66, -0.245, sx * 0.11 + 0.055, 1.74, -0.22)
    d.box('torso', 'flesh_dark', -0.3, 0.72, -0.18, 0.3, 0.95, 0.18)
    d.box('torso', 'flesh', -0.32, 0.95, -0.2, 0.32, 1.45, 0.2, top=1.35)
    d.box('head', 'flesh_dark', -0.22, 1.45, -0.22, 0.22, 1.9, 0.22)
    d.box('head', 'bone', -0.12, 1.5, -0.24, 0.12, 1.56, -0.22)
    d.box('torso', 'eye', -0.07, 1.12, -0.275, 0.07, 1.28, -0.2)
    d.save(os.path.join(out, 'demon.obj'), 'Demonio basico (mira hacia -Z) con partes')

    a = Anim('Demonio: idle, walk, attack')
    a.part('torso', 0, 0.8, 0)
    a.part('head', 0, 1.5, 0, 'torso')
    a.part('arm_l', -0.55, 1.38, 0, 'torso')
    a.part('arm_r', 0.55, 1.38, 0, 'torso')
    a.part('leg_l', -0.28, 0.75, 0)
    a.part('leg_r', 0.28, 0.75, 0)

    a.clip('idle', True, 2.4)
    for t, br, look in ((0, 0, 0), (1.2, 1, 10), (2.4, 0, 0)):
        a.key(t, 'torso', -4 + br * 2, 0, 0, 0, 0.014 * br, 0)
        a.key(t, 'head', -2 * br, look, 0)
        a.key(t, 'arm_l', 5 - br * 8, 0, -4 + br * 2)
        a.key(t, 'arm_r', 5 - br * 8, 0, 4 - br * 2)

    a.clip('walk', True, 0.56)
    n = 8
    for i in range(n + 1):
        t = 0.56 * i / n
        ph = 2 * math.pi * i / n
        s = math.sin(ph)
        a.key(t, 'leg_l', 40 * s)
        a.key(t, 'leg_r', -40 * s)
        a.key(t, 'arm_l', -32 * s, 0, -5)
        a.key(t, 'arm_r', 32 * s, 0, 5)
        a.key(t, 'torso', -12, 7 * s, 0, 0, 0.035 * math.cos(2 * ph), 0)
        a.key(t, 'head', 8, -5 * s, 0)

    a.clip('attack', False, 0.75)
    a.key(0.0, 'torso', -4)
    a.key(0.0, 'arm_l', 5); a.key(0.0, 'arm_r', 5)
    a.key(0.30, 'torso', 14, 0, 0, 0, 0, 0.06)
    a.key(0.30, 'arm_l', 85, 0, 12); a.key(0.30, 'arm_r', 85, 0, -12)
    a.key(0.30, 'head', -14)
    a.key(0.30, 'leg_l', -12); a.key(0.30, 'leg_r', 10)
    a.key(0.40, 'torso', -30, 0, 0, 0, -0.03, -0.32)
    a.key(0.40, 'arm_l', -35, 0, -4); a.key(0.40, 'arm_r', -35, 0, 4)
    a.key(0.40, 'head', 18)
    a.key(0.40, 'leg_l', 28); a.key(0.40, 'leg_r', -20)
    a.key(0.52, 'torso', -26, 0, 0, 0, -0.02, -0.28)
    a.key(0.52, 'arm_l', -30); a.key(0.52, 'arm_r', -30)
    a.key(0.52, 'head', 14)
    a.key(0.52, 'leg_l', 24); a.key(0.52, 'leg_r', -18)
    a.key(0.75, 'torso', -4)
    a.key(0.75, 'arm_l', 5); a.key(0.75, 'arm_r', 5)
    a.save(os.path.join(out, 'demon.aeanim'))


def brute(out):
    b = Obj()
    for sx, side in ((-1, 'l'), (1, 'r')):
        b.box('leg_' + side, 'armor', sx * 0.34 - 0.18, 0.0, -0.18, sx * 0.34 + 0.18, 0.7, 0.18)
        b.box('arm_' + side, 'armor', sx * 0.78 - 0.2, 0.55, -0.28, sx * 0.78 + 0.2, 1.1, 0.12, top=0.75)
        b.box('arm_' + side, 'flesh_dark', sx * 0.72 - 0.14, 1.05, -0.14, sx * 0.72 + 0.14, 1.55, 0.14)
        b.spike('arm_' + side, 'bone', (sx * 0.62, 1.7, 0), (sx * 0.86, 2.12, 0), 0.14)
    b.box('torso', 'armor', -0.55, 0.68, -0.3, 0.55, 1.7, 0.3, top=1.15)
    b.box('head', 'flesh_dark', -0.2, 1.7, -0.28, 0.2, 2.0, 0.05)
    b.box('head', 'eye_blue', -0.14, 1.8, -0.3, 0.14, 1.88, -0.28)
    b.box('torso', 'eye_blue', -0.2, 1.05, -0.35, 0.2, 1.35, -0.28)
    b.save(os.path.join(out, 'brute.obj'), 'Bruto acorazado (mira hacia -Z) con partes')

    a = Anim('Bruto: idle, walk, attack')
    a.part('torso', 0, 0.7, 0)
    a.part('head', 0, 1.72, 0, 'torso')
    a.part('arm_l', -0.72, 1.55, 0, 'torso')
    a.part('arm_r', 0.72, 1.55, 0, 'torso')
    a.part('leg_l', -0.34, 0.7, 0)
    a.part('leg_r', 0.34, 0.7, 0)

    a.clip('idle', True, 3.2)
    for t, br in ((0, 0), (1.6, 1), (3.2, 0)):
        a.key(t, 'torso', br * 2, 0, 0, 0, 0.02 * br, 0)
        a.key(t, 'head', 3 - br * 5, br * 6, 0)
        a.key(t, 'arm_l', 0, 0, -3 - br * 5)
        a.key(t, 'arm_r', 0, 0, 3 + br * 5)

    a.clip('walk', True, 0.95)
    n = 8
    for i in range(n + 1):
        t = 0.95 * i / n
        ph = 2 * math.pi * i / n
        s = math.sin(ph)
        a.key(t, 'leg_l', 28 * s)
        a.key(t, 'leg_r', -28 * s)
        a.key(t, 'arm_l', -16 * s, 0, -5)
        a.key(t, 'arm_r', 16 * s, 0, 5)
        a.key(t, 'torso', -4, 6 * s, 4 * s, 0, 0.05 * math.cos(2 * ph), 0)
        a.key(t, 'head', 4, -6 * s, -3 * s)

    a.clip('attack', False, 1.2)
    a.key(0.0, 'torso', 0)
    a.key(0.0, 'arm_l', 0, 0, -3); a.key(0.0, 'arm_r', 0, 0, 3)
    a.key(0.55, 'torso', 16, 0, 0, 0, 0, 0.08)
    a.key(0.55, 'arm_l', 172, 0, -8); a.key(0.55, 'arm_r', 172, 0, 8)
    a.key(0.55, 'head', -14)
    a.key(0.55, 'leg_l', -10); a.key(0.55, 'leg_r', 8)
    a.key(0.68, 'torso', -34, 0, 0, 0, -0.14, -0.42)
    a.key(0.68, 'arm_l', 22, 0, -4); a.key(0.68, 'arm_r', 22, 0, 4)
    a.key(0.68, 'head', 20)
    a.key(0.68, 'leg_l', 26); a.key(0.68, 'leg_r', -12)
    a.key(0.88, 'torso', -30, 0, 0, 0, -0.12, -0.38)
    a.key(0.88, 'arm_l', 20, 0, -4); a.key(0.88, 'arm_r', 20, 0, 4)
    a.key(0.88, 'head', 18)
    a.key(0.88, 'leg_l', 24); a.key(0.88, 'leg_r', -10)
    a.key(1.2, 'torso', 0)
    a.key(1.2, 'arm_l', 0, 0, -3); a.key(1.2, 'arm_r', 0, 0, 3)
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
