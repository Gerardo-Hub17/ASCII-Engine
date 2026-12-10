#!/usr/bin/env python3
"""Genera assets/maps/plaza.aemap: el nivel 1 de la campaña (plaza de toros soleada).

    python tools/make_plaza.py assets/maps/plaza.aemap

Recorrido lineal hacia -Z: calle -> plaza del mercado -> callejon -> patio ->
corrales -> el ruedo (jefe) -> salida. Cada combate cierra rejas a tu espalda y las
abre al terminar. Edita este script o el .aemap resultante a mano; ambos son validos.
"""
import sys

out = []


def line(s=''):
    out.append(s)


def box(x0, y0, z0, x1, y1, z1, mat, solid=True):
    line('box %g %g %g  %g %g %g  %s%s' % (x0, y0, z0, x1, y1, z1, mat, '' if solid else ' nosolid'))


def wall_x(x, z0, z1, h, mat='whitewall', t=1.0):
    """Muro a lo largo de Z en la posicion x (ocupa de x a x+t)."""
    box(x, 0, z0, x + t, h, z1, mat)


def wall_z(z, x0, x1, h, mat='whitewall', t=1.0):
    box(x0, 0, z, x1, h, z + t, mat)


def cornice(x0, z0, x1, z1, y):
    box(x0, y, z0, x1, y + 0.5, z1, 'terracotta', False)


def ring(x0, z0, x1, z1, y, mat='terracotta', t=1.6, h=0.5):
    """Moldura que rodea una zona (cuatro tiras sobre los muros, sin tapar el cielo)."""
    box(x0, y, z0, x1, y + h, z0 + t, mat, False)
    box(x0, y, z1 - t, x1, y + h, z1, mat, False)
    box(x0, y, z0, x0 + t, y + h, z1, mat, False)
    box(x1 - t, y, z0, x1, y + h, z1, mat, False)


line('# Nivel 1: La Plaza. Generado por tools/make_plaza.py (puedes editarlo a mano).')
line('mtllib maps/plaza.mtl')
line('include maps/common.aemap')
line()
line('title La Plaza')
line('spawn 0 0 19 0')
line('ambient 0.62 0.58 0.54')
line('sun 0.45 0.85 0.30   1.0 0.90 0.68')
line('sky 0.22 0.50 0.95   0.95 0.88 0.74 braille')
line('fog 0.93 0.86 0.72  60 190')
line('embers 0')
line('sundisc 1')
line('clouds 1')
line()

# ------------------------------------------------------------ suelos
line('# --- suelos ---')
box(-8, -1, -14, 8, 0, 24, 'cobble')                    # calle
box(-26, -1, -52, 26, 0, -12, 'cobble')                 # plaza
box(-7, -1, -86, 7, 0, -50, 'cobble')                   # callejon
box(-22, -1, -130, 22, 0, -84, 'cobble')                # patio
box(-7, -1, -150, 7, 0, -128, 'cobble')                 # corrales
box(-28, -1, -202, 28, 0, -148, 'sand')                 # ruedo
box(-7, -1, -218, 7, 0, -200, 'sand')                   # salida
box(-6, 0, -34, 6, 0.03, -22, 'tile', False)            # mosaico de la fuente
box(-11, 0, -178, 11, 0.03, -158, 'sand_dark', False)   # circulo del ruedo
box(-6, 0, -192, 6, 0.03, -184, 'sand_dark', False)

# ------------------------------------------------------------ calle (z 24..-12)
line('# --- calle ---')
wall_x(-8, -13, 24, 9)
wall_x(7, -13, 24, 9)
wall_z(24, -8, 8, 9)
cornice(-8.6, -13, -6.4, 24, 8.8)
cornice(6.4, -13, 8.6, 24, 8.8)
for z in (16, 8, 0, -6):
    box(-7, 3.2, z, -6.5, 3.7, z + 2.4, 'flower', False)     # jardineras en las ventanas
    box(6.5, 3.2, z, 7, 3.7, z + 2.4, 'flower', False)
    box(-7, 4.0, z + 0.2, -6.6, 6.4, z + 2.2, 'window', False)
    box(6.6, 4.0, z + 0.2, 7, 6.4, z + 2.2, 'window', False)
for z in (12, -2):
    box(-6, 7.2, z, 6, 7.5, z + 0.3, 'bunting', False)       # banderines
box(-6, 0, 3, -4.6, 0.9, 5, 'terracotta')                    # macetones (cobertura)
box(4.6, 0, -4, 6, 0.9, -2, 'terracotta')
box(-6, 0, -9, -4.6, 0.9, -7.4, 'terracotta')
line('light  0 5  14   1.0 0.85 0.55  14')
line('light  0 5   0   1.0 0.85 0.55  14')
line('light  0 5 -10   1.0 0.80 0.50  12')
line('checkpoint 0 0 -8 0')
line('ammopack Revolver -4.8 0.3 10')
line('ammopack Escopeta  4.8 0.3 2')
line()

# ------------------------------------------------------------ plaza del mercado
line('# --- plaza del mercado ---')
wall_z(-13, -26, -8, 10)                 # fachada con la calle
wall_z(-13, 8, 26, 10)
wall_x(-27, -53, -12, 10)
wall_x(26, -53, -12, 10)
wall_z(-53, -27, -7, 10)
wall_z(-53, 7, 27, 10)
ring(-27.4, -53.4, 27.4, -11.6, 9.8)
for x in (-24, -16, -8, 8, 16, 24):
    box(x - 1.2, 0, -52, x + 1.2, 6, -50, 'whitewall')               # soportales del fondo
    box(x - 1.2, 6, -52.2, x + 1.2, 6.6, -49.8, 'terracotta', False)
for z in (-20, -30, -40, -48):
    for x in (-24.4, 24.4):
        box(x - 0.9, 0, z - 0.9, x + 0.9, 5.5, z + 0.9, 'whitewall')
        box(x - 1.1, 5.5, z - 1.1, x + 1.1, 6.0, z + 1.1, 'trim', False)
# fuente central
box(-3.4, 0, -34.4, 3.4, 1.0, -27.6, 'whitewall')
box(-2.8, 1.0, -33.8, 2.8, 1.12, -28.2, 'water', False)
box(-0.5, 1.0, -31.5, 0.5, 3.2, -30.5, 'whitewall')
box(-1.1, 3.2, -32.1, 1.1, 3.5, -29.9, 'trim')
line('flame 0 4.2 -31   0.6 0.8 1.0  10 3')
# puestos del mercado (cobertura) con toldos a rayas
for x, z in ((-19, -21), (15, -21), (-19, -41), (15, -41), (-9, -44), (6, -44)):
    box(x, 0, z, x + 4, 1.0, z + 1.4, 'wood')
    box(x - 0.3, 2.7, z - 0.8, x + 4.3, 3.0, z + 2.2, 'awning', False)
    box(x, 1.0, z + 0.2, x + 4, 1.5, z + 1.2, 'melon', False)
line('light  0 6 -20   1.0 0.9 0.6 16')
line('light -16 5 -40  1.0 0.8 0.5 14')
line('light  16 5 -40  1.0 0.8 0.5 14')
line()

# ------------------------------------------------------------ callejon
line('# --- callejon ---')
wall_x(-8, -87, -50, 8)
wall_x(7, -87, -50, 8)
cornice(-8.6, -87, -6.4, -50, 7.8)
cornice(6.4, -87, 8.6, -50, 7.8)
box(-7, 0, -64, -1.5, 1.1, -62.6, 'terracotta')       # muretes para zigzaguear
box(1.5, 0, -71, 7, 1.1, -69.6, 'terracotta')
for z in (-58, -66, -74, -82):
    box(-7, 3.4, z, -6.5, 3.9, z + 2.4, 'flower', False)
    box(6.5, 3.4, z, 7, 3.9, z + 2.4, 'flower', False)
line('light 0 5 -58  1.0 0.8 0.5 12')
line('light 0 5 -76  1.0 0.8 0.5 12')
line('checkpoint 0 0 -53 0')
line()

# ------------------------------------------------------------ patio
line('# --- patio de la iglesia ---')
wall_x(-23, -131, -83, 11)
wall_x(22, -131, -83, 11)
wall_z(-131, -23, -7, 11)
wall_z(-131, 7, 23, 11)
wall_z(-84, -23, -7, 11)
wall_z(-84, 7, 23, 11)
ring(-23.4, -131.4, 23.4, -83.6, 10.8)
# arcada de pilares (cobertura contra embestidas)
for x in (-12, 12):
    for z in (-96, -108, -120):
        box(x - 1, 0, z - 1, x + 1, 6.0, z + 1, 'whitewall')
        box(x - 1.3, 6.0, z - 1.3, x + 1.3, 6.5, z + 1.3, 'trim', False)
# plataformas laterales y de salto
box(-22, 0, -124, -15, 1.3, -114, 'cobble')
box(15, 0, -124, 22, 1.3, -114, 'cobble')
box(-22, 0, -100, -17, 2.9, -90, 'cobble')
box(17, 0, -100, 22, 2.9, -90, 'cobble')
box(-20, 0, -111, -18, 0.08, -109, 'pad', False)
line('jumppad -19 0 -110   13.5')
box(18, 0, -111, 20, 0.08, -109, 'pad', False)
line('jumppad 19 0 -110   13.5')
box(-6, 0, -113, 6, 1.0, -111, 'wood')                 # barrera central
box(-1.5, 0, -104, 1.5, 0.9, -101, 'whitewall')        # pozo
# la iglesia al fondo (decorativa)
box(-8, 0, -130.4, 8, 14, -130, 'whitewall', False)
box(-3, 0, -130.6, 3, 7, -130.4, 'door', False)
box(-1.2, 14, -130.6, 1.2, 18, -130.2, 'trim', False)
line('light 0 7 -100   1.0 0.85 0.55 16')
line('light -14 4 -118 1.0 0.7 0.4 12')
line('light 14 4 -118  1.0 0.7 0.4 12')
line('checkpoint 0 0 -87 0')
line('ammopack Escopeta -5 0.3 -86')
line()

# ------------------------------------------------------------ corrales
line('# --- corrales ---')
wall_x(-8, -150, -127, 7, 'stone_light')
wall_x(7, -150, -127, 7, 'stone_light')
wall_z(-127, -8, -7, 7, 'stone_light')
wall_z(-127, 7, 8, 7, 'stone_light')
for z in range(-132, -148, -3):
    box(-7, 0.4, z, -6.8, 4, z + 0.2, 'iron', False)         # barrotes decorativos
    box(6.8, 0.4, z, 7, 4, z + 0.2, 'iron', False)
box(-6.9, 0, -140, -4.4, 0.9, -137, 'hay')
box(4.4, 0, -134, 6.9, 0.9, -131, 'hay')
line('light 0 4 -134  1.0 0.75 0.45 12')
line('light 0 4 -144  1.0 0.6  0.3 12')
line('checkpoint 0 0 -135 0')
line('ammopack Revolver -3 0.3 -143')
line('ammopack Escopeta  3 0.3 -143')
line('ammopack Revolver  0 0.3 -146')
line()

# ------------------------------------------------------------ ruedo
line('# --- el ruedo ---')
box(-30, 0, -149, -7, 6, -148, 'whitewall')
box(7, 0, -149, 30, 6, -148, 'whitewall')
box(-30, 0, -203, -7, 6, -202, 'whitewall')
box(7, 0, -203, 30, 6, -202, 'whitewall')
box(-7, 5.2, -203, 7, 6, -202, 'whitewall')      # dintel de la puerta de toriles
box(-29, 0, -203, -28, 6, -148, 'whitewall')
box(28, 0, -203, 29, 6, -148, 'whitewall')
for x in (-28.4, 28.4):
    box(x - 0.5, 0, -202, x + 0.5, 1.5, -149, 'barrera', False)
ring(-29.2, -203.2, 29.2, -147.8, 5.9, 'trim', 1.4, 0.4)
# graderias de piedra con el publico
for i in range(5):
    y = 6.0 + i * 1.5
    d = 2.0 + i * 3.0
    box(29 + i * 3.0, 0, -203 - i * 3.0, 32 + i * 3.0, y, -148 + i * 3.0, 'stone_light', False)
    box(-32 - i * 3.0, 0, -203 - i * 3.0, -29 - i * 3.0, y, -148 + i * 3.0, 'stone_light', False)
    box(29 + i * 3.0, y, -203 - i * 3.0, 31.5 + i * 3.0, y + 0.8, -148 + i * 3.0, 'crowd', False)
    box(-31.5 - i * 3.0, y, -203 - i * 3.0, -29 - i * 3.0, y + 0.8, -148 + i * 3.0, 'crowd', False)
    box(-30 - i * 3.0, 0, -206 - i * 3.0, 30 + i * 3.0, y, -203 - i * 3.0, 'stone_light', False)
    box(-30 - i * 3.0, y, -205.5 - i * 3.0, 30 + i * 3.0, y + 0.8, -203 - i * 3.0, 'crowd', False)
# pilares (cobertura contra la onda de choque)
for x, z in ((-12, -166), (12, -166), (-12, -184), (12, -184)):
    box(x - 1.2, 0, z - 1.2, x + 1.2, 5.0, z + 1.2, 'whitewall')
    box(x - 1.5, 5.0, z - 1.5, x + 1.5, 5.5, z + 1.5, 'trim', False)
line('light 0 7 -165   1.0 0.95 0.75 24')
line('light 0 7 -185   1.0 0.9 0.65 24')
line('light -20 4 -175 1.0 0.7 0.4 14')
line('light 20 4 -175  1.0 0.7 0.4 14')
line('ammopack Revolver -24 0.3 -154')
line('ammopack Escopeta  24 0.3 -154')
line('ammopack Escopeta -24 0.3 -196')
line('ammopack Revolver  24 0.3 -196')
line()

# ------------------------------------------------------------ salida
line('# --- salida ---')
wall_x(-8, -219, -201, 7, 'stone_light')
wall_x(7, -219, -201, 7, 'stone_light')
wall_z(-219, -8, 8, 7, 'stone_light')
box(-7, 0.01, -214, 7, 5, -213, 'trim', False)
line('light 0 4 -208  1.0 0.9 0.6 12')
line('flame 0 3 -214   1.0 0.75 0.3 8 4')
line()

# ------------------------------------------------------------ rejas y combates
line('# --- rejas: nombre x0 y0 z0 x1 y1 z1 material [closed] ---')
line('gate g_plaza_in    -7 0 -13.8  7 6 -13.2   iron')
line('gate g_plaza_out   -6 0 -51.4  6 7 -50.8   iron closed')
line('gate g_calle_in    -7 0 -57.4  7 7 -56.8   iron')
line('gate g_calle_out   -7 0 -85.4  7 7 -84.8   iron closed')
line('gate g_patio_in    -7 0 -91.4  7 7 -90.8   iron')
line('gate g_patio_out   -7 0 -129.4 7 7 -128.8  iron closed')
line('gate g_ruedo_in    -7 0 -150.4 7 6 -149.8  iron')
line('gate g_ruedo_out   -7 0 -203 7 5.2 -202.3  iron closed')
line()
line('# --- combates: encounter nombre area [lock=] [open=] [banner=] [boss=1]; foe oleada tipo x y z ---')
line('encounter plaza   -25 0 -49  25 9 -16   lock=g_plaza_in,g_plaza_out banner=PLAZA_DEL_MERCADO')
for p in ((-14, -43), (0, -46), (14, -43)):
    line('foe 1 novillo %g 0 %g' % p)
line('foe 2 toro 0 0 -46')
line('foe 2 novillo -15 0 -42')
line('foe 2 novillo 15 0 -42')
line()
line('encounter callejon  -6 0 -82  6 8 -60   lock=g_calle_in,g_calle_out banner=EL_CALLEJON')
line('foe 1 toro 0 0 -80')
line('foe 1 novillo -4 0 -82')
line('foe 1 novillo 4 0 -82')
line()
line('encounter patio   -21 0 -127  21 10 -94   lock=g_patio_in,g_patio_out banner=PATIO_DE_LA_IGLESIA')
for p in ((-8, -122), (-4, -124), (4, -124), (8, -122)):
    line('foe 1 novillo %g 0 %g' % p)
line("foe 2 toro -8 0 -120")
line("foe 2 toro 8 0 -120")
line('foe 3 toro 0 0 -124')
for p in ((-8, -116), (8, -116), (0, -117)):
    line('foe 3 novillo %g 0 %g' % p)
line()
line('encounter ruedo   -27 0 -200  27 9 -154   lock=g_ruedo_in,g_ruedo_out banner=EL_RUEDO boss=1')
line('foe 1 minotauro 0 0 -190')
line()
line('# salida del nivel (solo se abre al derrotar al jefe)')
line('exit -5 0 -216  5 5 -208')
open(sys.argv[1] if len(sys.argv) > 1 else 'assets/maps/plaza.aemap', 'w').write('\n'.join(out) + '\n')
