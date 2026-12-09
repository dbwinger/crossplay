#!/usr/bin/env python3
"""Write CAMP TO EMPIRE's line art to assets_local/empire/*.svg.

    python3 tools_local/empire/draw_empire_svgs.py

Every drawing shares one 96x96 canvas and one isometric tile: the ground
diamond's corners are (48,64) top, (80,80) right, (48,96) bottom, (16,80)
left, so a sprite drawn at a tile's screen position sits on it with no
per-sprite offset. See assets_local/empire/README.md for the rules.

World coordinates: u runs down-right, v down-left, both 0..1 across one tile,
z is height in canvas units. The two faces a viewer sees are the one at the
largest u (the right face, shaded with hatching) and the one at the largest v
(the left face, lit, where doors, windows and signs go).

The SVGs this writes are the source gen_empire_art.sh rasterizes; edit this
script and rerun it rather than hand-editing one file, so the set stays on
the same geometry.
"""

import math
import os
import sys

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets_local", "empire")

LINE = 2.2  # outlines
HATCH = 1.5  # shading and detail; thinner drops out at the generator's threshold
SIGN = (10, 52, 28, 66)  # x0, y0, x1, y1 of the blade sign every shop and restaurant hangs out on its left


def iso(u, v, z=0.0):
    return (48 + (u - v) * 32, 64 + (u + v) * 16 - z)


def pts(points):
    return " ".join(f"{x:.1f},{y:.1f}" for x, y in points)


class Svg:
    def __init__(self):
        self.parts = []

    def poly(self, points, fill="white", width=LINE):
        self.parts.append(f'<polygon points="{pts(points)}" fill="{fill}" stroke="black" stroke-width="{width}"/>')

    def line(self, a, b, width=HATCH):
        self.parts.append(
            f'<line x1="{a[0]:.1f}" y1="{a[1]:.1f}" x2="{b[0]:.1f}" y2="{b[1]:.1f}" stroke="black" stroke-width="{width}"/>'
        )

    def path(self, d, fill="none", width=LINE):
        self.parts.append(f'<path d="{d}" fill="{fill}" stroke="black" stroke-width="{width}"/>')

    def circle(self, c, r, fill="white", width=HATCH):
        self.parts.append(
            f'<circle cx="{c[0]:.1f}" cy="{c[1]:.1f}" r="{r:.1f}" fill="{fill}" stroke="black" stroke-width="{width}"/>'
        )

    def text(self):
        body = "\n  ".join(self.parts)
        return (
            '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 96" width="96" height="96" '
            'stroke-linecap="round" stroke-linejoin="round">\n  ' + body + "\n</svg>\n"
        )


# --- Faces -------------------------------------------------------------------------


def hatch(s, quad, step=3.2):
    """Parallel strokes across a quad (a, b, c, d) from edge a-d toward b-c."""
    a, b, c, d = quad
    n = max(1, int(math.dist(a, b) / step))
    for i in range(1, n):
        t = i / n
        p = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
        q = (d[0] + (c[0] - d[0]) * t, d[1] + (c[1] - d[1]) * t)
        s.line(p, q)


def box(s, u0, v0, u1, v1, h, z=0.0, shade=True, top=True):
    """A block from (u0,v0) to (u1,v1), h tall, standing at height z."""
    left = [iso(u0, v1, z), iso(u1, v1, z), iso(u1, v1, z + h), iso(u0, v1, z + h)]
    right = [iso(u1, v1, z), iso(u1, v0, z), iso(u1, v0, z + h), iso(u1, v1, z + h)]
    s.poly(left)
    s.poly(right)
    if shade:
        hatch(s, [right[0], right[1], right[2], right[3]][::1] and [right[3], right[2], right[1], right[0]])
    if top:
        s.poly([iso(u0, v0, z + h), iso(u1, v0, z + h), iso(u1, v1, z + h), iso(u0, v1, z + h)])


def gable(s, u0, v0, u1, v1, h, rise, overhang=0.04):
    """A pitched roof on a block of height h, ridge running along u."""
    vm = (v0 + v1) / 2
    u0o, u1o, v0o, v1o = u0 - overhang, u1 + overhang, v0 - overhang, v1 + overhang
    front = [iso(u0o, v1o, h), iso(u1o, v1o, h), iso(u1o, vm, h + rise), iso(u0o, vm, h + rise)]
    end = [iso(u1, v1, h), iso(u1, v0, h), iso(u1, vm, h + rise)]
    s.poly(end)
    hatch_tri(s, end)
    s.poly(front)
    # Thatch or tile courses along the slope.
    for i in range(1, 4):
        t = i / 4
        a = (front[0][0] + (front[3][0] - front[0][0]) * t, front[0][1] + (front[3][1] - front[0][1]) * t)
        b = (front[1][0] + (front[2][0] - front[1][0]) * t, front[1][1] + (front[2][1] - front[1][1]) * t)
        s.line(a, b)


def hatch_tri(s, tri, step=3.2):
    a, b, apex = tri
    n = max(1, int(math.dist(a, b) / step))
    for i in range(1, n):
        t = i / n
        p = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
        # Toward the apex, stopping where the triangle narrows.
        k = 1 - abs(2 * t - 1)
        q = (p[0] + (apex[0] - p[0]) * k, p[1] + (apex[1] - p[1]) * k)
        s.line(p, q)


def pyramid(s, u0, v0, u1, v1, h, rise, overhang=0.05):
    uc, vc = (u0 + u1) / 2, (v0 + v1) / 2
    u0o, u1o, v0o, v1o = u0 - overhang, u1 + overhang, v0 - overhang, v1 + overhang
    apex = iso(uc, vc, h + rise)
    rightf = [iso(u1o, v1o, h), iso(u1o, v0o, h), apex]
    leftf = [iso(u0o, v1o, h), iso(u1o, v1o, h), apex]
    s.poly(rightf)
    hatch_tri(s, rightf)
    s.poly(leftf)
    for i in range(1, 4):
        t = i / 4
        s.line(
            (leftf[0][0] + (apex[0] - leftf[0][0]) * t, leftf[0][1] + (apex[1] - leftf[0][1]) * t),
            (leftf[1][0] + (apex[0] - leftf[1][0]) * t, leftf[1][1] + (apex[1] - leftf[1][1]) * t),
        )


def door(s, u, v1, w=0.14, h=11):
    s.poly([iso(u, v1, 0), iso(u + w, v1, 0), iso(u + w, v1, h), iso(u, v1, h)], width=HATCH)


def window(s, u, v1, z, w=0.12, h=6):
    s.poly([iso(u, v1, z), iso(u + w, v1, z), iso(u + w, v1, z + h), iso(u, v1, z + h)], width=HATCH)
    s.line(iso(u + w / 2, v1, z), iso(u + w / 2, v1, z + h))


def right_window(s, v, u1, z, w=0.12, h=6):
    s.poly([iso(u1, v + w, z), iso(u1, v, z), iso(u1, v, z + h), iso(u1, v + w, z + h)], width=HATCH)


def sign_board(s):
    x0, y0, x1, y1 = SIGN
    s.line((x0 + 2, y0 - 3), (x1 + 4, y0 - 3), width=LINE)  # the bracket
    s.line((x0 + 4, y0 - 3), (x0 + 4, y0), width=HATCH)
    s.line((x1 - 3, y0 - 3), (x1 - 3, y0), width=HATCH)
    s.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)])


def awning(s, u0, u1, v1, z, depth=0.12, stripes=5):
    a, b = iso(u0, v1, z), iso(u1, v1, z)
    c, d = iso(u1, v1 + depth, z - 6), iso(u0, v1 + depth, z - 6)
    s.poly([a, b, c, d], width=HATCH)
    for i in range(1, stripes):
        t = i / stripes
        p = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
        q = (d[0] + (c[0] - d[0]) * t, d[1] + (c[1] - d[1]) * t)
        if i % 2:
            s.poly([p, (p[0] + 3.2, p[1] - 1.6), (q[0] + 3.2, q[1] - 1.6), q], fill="black", width=0.6)


# --- Buildings -----------------------------------------------------------------------


def campfire():
    s = Svg()
    c = iso(0.5, 0.5)
    for k in range(7):
        a = k / 7 * 2 * math.pi
        s.circle((c[0] + 11 * math.cos(a), c[1] + 5.5 * math.sin(a)), 2.4)
    s.line((c[0] - 9, c[1] + 2), (c[0] + 9, c[1] - 4), width=3)
    s.line((c[0] - 9, c[1] - 4), (c[0] + 9, c[1] + 2), width=3)
    s.path(
        f"M{c[0]-6},{c[1]-2} C{c[0]-8},{c[1]-10} {c[0]-2},{c[1]-12} {c[0]-1},{c[1]-20} "
        f"C{c[0]+3},{c[1]-13} {c[0]+8},{c[1]-10} {c[0]+6},{c[1]-2} Z",
        fill="white",
    )
    s.path(f"M{c[0]-2},{c[1]-3} C{c[0]-3},{c[1]-8} {c[0]+1},{c[1]-9} {c[0]+1},{c[1]-13} C{c[0]+3},{c[1]-8} {c[0]+3},{c[1]-6} {c[0]+2},{c[1]-3}", width=HATCH)
    s.path(f"M{c[0]+1},{c[1]-24} C{c[0]+6},{c[1]-28} {c[0]-4},{c[1]-32} {c[0]+2},{c[1]-38}", width=HATCH)
    return s


def hut():
    s = Svg()
    box(s, 0.25, 0.25, 0.75, 0.75, 9, top=False)
    door(s, 0.42, 0.75, h=8)
    pyramid(s, 0.25, 0.25, 0.75, 0.75, 9, 18, overhang=0.08)
    return s


def house():
    s = Svg()
    box(s, 0.18, 0.28, 0.82, 0.78, 16, top=False)
    door(s, 0.26, 0.78)
    window(s, 0.5, 0.78, 6)
    right_window(s, 0.42, 0.82, 6)
    # Chimney behind the ridge.
    box(s, 0.62, 0.4, 0.7, 0.48, 12, z=24)
    gable(s, 0.18, 0.28, 0.82, 0.78, 16, 14)
    return s


def farm():
    s = Svg()
    # Furrows across the front of the plot.
    for i in range(5):
        v = 0.62 + i * 0.07
        s.line(iso(0.08, v), iso(0.5, v))
    box(s, 0.45, 0.12, 0.92, 0.6, 13, top=False)
    s.poly([iso(0.55, 0.6, 0), iso(0.75, 0.6, 0), iso(0.75, 0.6, 10), iso(0.55, 0.6, 10)], width=HATCH)
    s.line(iso(0.55, 0.6, 0), iso(0.75, 0.6, 10))
    s.line(iso(0.75, 0.6, 0), iso(0.55, 0.6, 10))
    gable(s, 0.45, 0.12, 0.92, 0.6, 13, 13)
    # A haystack.
    h = iso(0.2, 0.3)
    s.path(f"M{h[0]-7},{h[1]} Q{h[0]},{h[1]-18} {h[0]+7},{h[1]} Z", fill="white", width=HATCH)
    s.line((h[0] - 3, h[1] - 6), (h[0] + 3, h[1] - 6))
    return s


def market():
    s = Svg()
    # Three stalls on posts, striped canopies, crates in front.
    for u0, v0 in ((0.12, 0.15), (0.52, 0.15), (0.32, 0.5)):
        u1, v1 = u0 + 0.36, v0 + 0.32
        for (pu, pv) in ((u0, v1), (u1, v1), (u1, v0)):
            s.line(iso(pu, pv, 0), iso(pu, pv, 14), width=LINE)
        box(s, u0 + 0.04, v0 + 0.04, u1 - 0.04, v1 - 0.04, 6, shade=True)
        canopy = [iso(u0 - 0.04, v1 + 0.04, 14), iso(u1 + 0.04, v1 + 0.04, 14), iso(u1 + 0.04, v0 - 0.04, 20),
                  iso(u0 - 0.04, v0 - 0.04, 20)]
        s.poly(canopy, width=HATCH)
        for i in range(1, 6, 2):
            t, t2 = i / 6, (i + 1) / 6
            a = (canopy[0][0] + (canopy[1][0] - canopy[0][0]) * t, canopy[0][1] + (canopy[1][1] - canopy[0][1]) * t)
            b = (canopy[0][0] + (canopy[1][0] - canopy[0][0]) * t2, canopy[0][1] + (canopy[1][1] - canopy[0][1]) * t2)
            c = (canopy[3][0] + (canopy[2][0] - canopy[3][0]) * t2, canopy[3][1] + (canopy[2][1] - canopy[3][1]) * t2)
            d = (canopy[3][0] + (canopy[2][0] - canopy[3][0]) * t, canopy[3][1] + (canopy[2][1] - canopy[3][1]) * t)
            s.poly([a, b, c, d], fill="black", width=0.6)
    return s


def shop_body(variant):
    s = Svg()
    if variant == "a":
        box(s, 0.2, 0.3, 0.8, 0.8, 26, top=True)
        s.line(iso(0.2, 0.8, 26), iso(0.8, 0.8, 26), width=3)
        window(s, 0.24, 0.8, 4, w=0.16, h=9)
        door(s, 0.62, 0.8)
        right_window(s, 0.4, 0.8, 14)
        awning(s, 0.22, 0.6, 0.8, 15)
    else:
        box(s, 0.22, 0.25, 0.8, 0.8, 22, top=False)
        window(s, 0.26, 0.8, 4, w=0.18, h=9)
        door(s, 0.62, 0.8)
        right_window(s, 0.38, 0.8, 8)
        awning(s, 0.24, 0.6, 0.8, 15)
        gable(s, 0.22, 0.25, 0.8, 0.8, 22, 12)
    sign_board(s)
    return s


def restaurant_body(variant):
    s = Svg()
    if variant == "a":
        box(s, 0.15, 0.25, 0.85, 0.8, 24, top=False)
        for u in (0.2, 0.36):
            window(s, u, 0.8, 4, w=0.12, h=11)
        door(s, 0.66, 0.8)
        right_window(s, 0.35, 0.85, 8)
        gable(s, 0.15, 0.25, 0.85, 0.8, 24, 10)
        # A table with a parasol out front.
        t = iso(0.5, 0.95)
        s.line(t, (t[0], t[1] - 12), width=HATCH)
        s.path(f"M{t[0]-8},{t[1]-10} Q{t[0]},{t[1]-18} {t[0]+8},{t[1]-10} Z", fill="white", width=HATCH)
    else:
        box(s, 0.18, 0.28, 0.82, 0.8, 28, top=True)
        for u in (0.22, 0.38):
            window(s, u, 0.8, 4, w=0.12, h=10)
        door(s, 0.64, 0.8)
        right_window(s, 0.4, 0.82, 16)
        awning(s, 0.2, 0.6, 0.8, 16, stripes=7)
    sign_board(s)
    return s


def barracks():
    s = Svg()
    box(s, 0.1, 0.25, 0.9, 0.8, 18)
    # Battlements along the front edge.
    for i in range(5):
        u = 0.12 + i * 0.16
        box(s, u, 0.72, u + 0.08, 0.8, 4, z=18, shade=False)
    door(s, 0.44, 0.8, w=0.14, h=12)
    for u in (0.18, 0.66):
        s.line(iso(u, 0.8, 8), iso(u, 0.8, 13), width=LINE)
    f = iso(0.5, 0.5, 18)
    s.line(f, (f[0], f[1] - 26), width=LINE)
    s.poly([(f[0], f[1] - 26), (f[0] + 13, f[1] - 22), (f[0], f[1] - 18)], fill="black", width=HATCH)
    return s


def library():
    s = Svg()
    box(s, 0.12, 0.2, 0.88, 0.78, 4)  # steps
    box(s, 0.16, 0.24, 0.84, 0.7, 20, z=4, top=False)
    for i in range(5):
        u = 0.2 + i * 0.15
        s.poly([iso(u, 0.78, 4), iso(u + 0.05, 0.78, 4), iso(u + 0.05, 0.78, 24), iso(u, 0.78, 24)], width=HATCH)
    # Pediment and roof.
    box(s, 0.14, 0.22, 0.86, 0.8, 4, z=24)
    a, b, apex = iso(0.14, 0.8, 28), iso(0.86, 0.8, 28), iso(0.5, 0.8, 40)
    s.poly([a, b, apex])
    s.circle(iso(0.5, 0.8, 32), 2.2)
    s.poly([iso(0.86, 0.8, 28), iso(0.86, 0.22, 28), iso(0.5, 0.22, 40), apex])
    hatch(s, [iso(0.86, 0.8, 28), iso(0.86, 0.22, 28), iso(0.5, 0.22, 40), apex][::-1])
    return s


def mine():
    s = Svg()
    # A hill with a timbered mouth and a rail running out of it.
    s.path("M14,82 C22,52 38,40 52,44 C66,46 78,60 84,80 L48,96 Z", fill="white")
    for i in range(6):
        x = 58 + i * 4
        s.line((x, 52 + i * 4), (x + 6, 58 + i * 4))
    m = iso(0.45, 0.75)
    s.path(f"M{m[0]-10},{m[1]} L{m[0]-10},{m[1]-16} L{m[0]+10},{m[1]-16} L{m[0]+10},{m[1]}", width=3)
    s.poly([(m[0] - 7, m[1]), (m[0] - 7, m[1] - 13), (m[0] + 7, m[1] - 13), (m[0] + 7, m[1])], fill="black", width=HATCH)
    s.line(iso(0.48, 0.8), iso(0.48, 1.0), width=HATCH)
    s.line(iso(0.58, 0.8), iso(0.58, 1.0), width=HATCH)
    for t in (0.84, 0.9, 0.96):
        s.line(iso(0.45, t), iso(0.61, t), width=HATCH)
    return s


def busdepot():
    s = Svg()
    box(s, 0.08, 0.2, 0.92, 0.8, 20, top=True)
    for u in (0.14, 0.42):
        a = [iso(u, 0.8, 0), iso(u + 0.22, 0.8, 0), iso(u + 0.22, 0.8, 14), iso(u, 0.8, 14)]
        s.poly(a, width=HATCH)
        for k in range(1, 4):
            s.line(iso(u, 0.8, k * 3.5), iso(u + 0.22, 0.8, k * 3.5))
    door(s, 0.74, 0.8, w=0.1, h=10)
    s.line(iso(0.08, 0.8, 20), iso(0.92, 0.8, 20), width=3)
    return s


def bus():
    s = Svg()
    box(s, 0.25, 0.4, 0.75, 0.6, 10, z=2)
    for u in (0.3, 0.42, 0.54):
        s.poly([iso(u, 0.6, 7), iso(u + 0.08, 0.6, 7), iso(u + 0.08, 0.6, 10), iso(u, 0.6, 10)], fill="black", width=0.6)
    for u in (0.33, 0.66):
        s.circle(iso(u, 0.6, 2), 2.2, fill="black")
    return s


def damage():
    s = Svg()
    # Cracks down the walls, a scorched patch, a fallen beam and smoke: low
    # enough to land on the walls of the smallest building that can be hit.
    s.path("M32,62 L37,68 L33,73 L40,80", width=LINE)
    s.path("M62,60 L58,67 L63,72 L59,80", width=LINE)
    for i in range(6):
        s.line((42 + i * 2.6, 62), (38 + i * 2.6, 74), width=HATCH)
    s.line((28, 84), (58, 70), width=3)
    s.line((54, 86), (70, 74), width=3)
    s.path("M50,58 C54,52 46,48 50,42", width=HATCH)
    s.path("M44,56 C40,50 46,46 42,40", width=HATCH)
    return s


def water():
    s = Svg()
    for u, v in ((0.15, 0.2), (0.5, 0.15), (0.15, 0.55), (0.5, 0.5), (0.2, 0.85), (0.55, 0.85)):
        a = iso(u, v)
        s.path(f"M{a[0]-6},{a[1]} q3,-3 6,0 t6,0", width=HATCH)
    return s


def coast():
    s = Svg()
    for (u, v) in ((0.2, 0.3), (0.5, 0.2), (0.7, 0.6), (0.3, 0.7), (0.55, 0.5), (0.8, 0.3), (0.4, 0.45)):
        p = iso(u, v)
        s.circle(p, 0.9, fill="black", width=0.8)
    a = iso(0.15, 0.95)
    s.path(f"M{a[0]},{a[1]-4} q4,-3 8,0 t8,0 t8,0 t8,0", width=HATCH)
    return s


# --- Stage 2: the coast, the rails and the big buildings ------------------------------


def harbor():
    s = Svg()
    # A pier running out over the water in front, a warehouse and a crane.
    pier = [iso(0.35, 0.55, 3), iso(0.65, 0.55, 3), iso(0.65, 1.35, 3), iso(0.35, 1.35, 3)]
    s.poly(pier)
    for t in (0.7, 0.85, 1.0, 1.15, 1.3):
        s.line(iso(0.35, t, 3), iso(0.65, t, 3))
    for (u, v) in ((0.35, 1.35), (0.65, 1.35), (0.35, 1.0), (0.65, 1.0)):
        s.line(iso(u, v, 3), iso(u, v, -4), width=LINE)
    box(s, 0.1, 0.1, 0.55, 0.5, 14)
    door(s, 0.2, 0.5, w=0.18, h=10)
    base = iso(0.78, 0.3, 0)
    s.line(base, (base[0], base[1] - 40), width=3)
    s.line((base[0], base[1] - 40), (base[0] + 18, base[1] - 30), width=LINE)
    s.line((base[0] + 18, base[1] - 30), (base[0] + 18, base[1] - 16), width=HATCH)
    s.poly([(base[0] + 15, base[1] - 16), (base[0] + 21, base[1] - 16), (base[0] + 21, base[1] - 12), (base[0] + 15, base[1] - 12)],
           fill="black", width=0.8)
    return s


def hull(s, long_u):
    """A boat's hull on its water tile, bow pointing along u (or v)."""
    if long_u:
        pts_ = [iso(0.15, 0.4, 4), iso(0.75, 0.4, 4), iso(0.92, 0.5, 4), iso(0.75, 0.6, 4), iso(0.15, 0.6, 4)]
        low = [iso(0.15, 0.6, 4), iso(0.75, 0.6, 4), iso(0.92, 0.5, 4), iso(0.92, 0.5, 0), iso(0.75, 0.6, -2),
               iso(0.15, 0.6, -2)]
    else:
        pts_ = [iso(0.4, 0.15, 4), iso(0.4, 0.75, 4), iso(0.5, 0.92, 4), iso(0.6, 0.75, 4), iso(0.6, 0.15, 4)]
        low = [iso(0.6, 0.15, 4), iso(0.6, 0.75, 4), iso(0.5, 0.92, 4), iso(0.5, 0.92, 0), iso(0.6, 0.75, -2),
               iso(0.6, 0.15, -2)]
    s.poly(low)
    hatch(s, [low[0], low[1], low[4], low[5]])
    s.poly(pts_)


def cargo_ship():
    s = Svg()
    hull(s, True)
    for u in (0.22, 0.36, 0.5):
        box(s, u, 0.43, u + 0.12, 0.57, 6, z=4)
    box(s, 0.64, 0.44, 0.74, 0.56, 12, z=4)
    s.line(iso(0.69, 0.5, 16), iso(0.69, 0.5, 26), width=HATCH)
    return s


def fishing_boat():
    s = Svg()
    hull(s, False)
    box(s, 0.43, 0.3, 0.57, 0.45, 7, z=4)
    m = iso(0.5, 0.6, 4)
    s.line(m, (m[0], m[1] - 28), width=LINE)
    s.line((m[0], m[1] - 26), (m[0] + 14, m[1] - 4), width=HATCH)
    s.line((m[0], m[1] - 26), (m[0] - 12, m[1] - 2), width=HATCH)
    return s


def trainstation():
    s = Svg()
    # A platform under a long canopy, and a station house with a clock.
    box(s, 0.05, 0.55, 0.95, 0.8, 3)
    for u in (0.12, 0.5, 0.88):
        s.line(iso(u, 0.78, 3), iso(u, 0.78, 15), width=LINE)
    canopy = [iso(0.02, 0.82, 15), iso(0.98, 0.82, 15), iso(0.98, 0.55, 20), iso(0.02, 0.55, 20)]
    s.poly(canopy)
    hatch(s, [canopy[0], canopy[3], canopy[2], canopy[1]], step=4)
    box(s, 0.2, 0.08, 0.8, 0.5, 20, top=False)
    gable(s, 0.2, 0.08, 0.8, 0.5, 20, 12)
    s.circle(iso(0.5, 0.5, 14), 3.2)
    s.line(iso(0.5, 0.5, 14), iso(0.5, 0.5, 16.5), width=1.2)
    return s


def train(long_u):
    s = Svg()
    if long_u:
        box(s, 0.15, 0.38, 0.85, 0.62, 9, z=2)
        box(s, 0.62, 0.4, 0.82, 0.6, 7, z=11)
        box(s, 0.2, 0.45, 0.28, 0.55, 6, z=11, shade=False)
        wheels = [iso(u, 0.62, 2) for u in (0.25, 0.45, 0.7)]
    else:
        box(s, 0.38, 0.15, 0.62, 0.85, 9, z=2)
        box(s, 0.4, 0.62, 0.6, 0.82, 7, z=11)
        box(s, 0.45, 0.2, 0.55, 0.28, 6, z=11, shade=False)
        wheels = [iso(0.62, v, 2) for v in (0.25, 0.45, 0.7)]
    for w in wheels:
        s.circle(w, 2.4, fill="black")
    return s


def track(mask):
    """Rails from the tile's middle to each edge whose bit is set (N 1, E 2, S 4, W 8)."""
    s = Svg()
    ends = {1: (0.5, 0.0), 2: (1.0, 0.5), 4: (0.5, 1.0), 8: (0.0, 0.5)}
    dirs = [b for b in (1, 2, 4, 8) if mask & b] or [1, 4]
    for b in dirs:
        eu, ev = ends[b]
        along_v = b in (1, 4)
        # Sleepers across the line, then the two rails.
        for k in range(4):
            t = 0.5 + (k + 0.5) / 4 * ((ev if along_v else eu) - 0.5)
            if along_v:
                s.line(iso(0.36, t), iso(0.64, t), width=HATCH)
            else:
                s.line(iso(t, 0.36), iso(t, 0.64), width=HATCH)
        for off in (-0.1, 0.1):
            if along_v:
                s.line(iso(0.5 + off, 0.5), iso(0.5 + off, ev), width=LINE)
            else:
                s.line(iso(0.5, 0.5 + off), iso(eu, 0.5 + off), width=LINE)
    return s


def university():
    s = Svg()
    box(s, 0.05, 0.1, 0.95, 0.85, 4)
    box(s, 0.08, 0.14, 0.92, 0.78, 26, z=4, top=False)
    for i in range(7):
        u = 0.12 + i * 0.115
        s.poly([iso(u, 0.85, 4), iso(u + 0.04, 0.85, 4), iso(u + 0.04, 0.85, 28), iso(u, 0.85, 28)], width=HATCH)
    for i in range(3):
        right_window(s, 0.25 + i * 0.18, 0.92, 12, w=0.1, h=8)
    box(s, 0.06, 0.12, 0.94, 0.86, 4, z=28)
    # The dome on a drum, with a lantern.
    box(s, 0.32, 0.3, 0.68, 0.66, 8, z=32, top=False)
    d = iso(0.5, 0.48, 40)
    s.path(f"M{d[0]-14},{d[1]+6} C{d[0]-14},{d[1]-14} {d[0]+14},{d[1]-14} {d[0]+14},{d[1]+6} Z", fill="white")
    for k in (-8, -3, 3, 8):
        s.path(f"M{d[0]+k*0.4},{d[1]-9} Q{d[0]+k},{d[1]-2} {d[0]+k*1.4},{d[1]+5}", width=HATCH)
    s.line((d[0], d[1] - 10), (d[0], d[1] - 20), width=LINE)
    s.poly([(d[0], d[1] - 20), (d[0] + 9, d[1] - 17), (d[0], d[1] - 14)], fill="black", width=HATCH)
    return s


def iso2(u, v, z=0.0):
    """The airport's canvas: 192 units, the 2x2 footprint's top vertex at (96,96)."""
    return (96 + (u - v) * 32, 96 + (u + v) * 16 - z)


def airport():
    s = Svg192()
    # A runway along u with its centre line, a terminal, a tower and a plane.
    rw = [iso2(0.05, 1.2), iso2(1.95, 1.2), iso2(1.95, 1.75), iso2(0.05, 1.75)]
    s.poly(rw)
    for k in range(8):
        u = 0.15 + k * 0.23
        s.line(iso2(u, 1.475), iso2(u + 0.12, 1.475), width=LINE)
    term_left = [iso2(0.15, 0.95), iso2(1.25, 0.95), iso2(1.25, 0.95, 14), iso2(0.15, 0.95, 14)]
    term_right = [iso2(1.25, 0.95), iso2(1.25, 0.25), iso2(1.25, 0.25, 14), iso2(1.25, 0.95, 14)]
    s.poly(term_left)
    for k in range(1, 8):
        u = 0.15 + k * 0.137
        s.line(iso2(u, 0.95, 4), iso2(u, 0.95, 11))
    s.poly(term_right)
    hatch(s, [term_right[3], term_right[2], term_right[1], term_right[0]])
    s.poly([iso2(0.15, 0.25, 14), iso2(1.25, 0.25, 14), iso2(1.25, 0.95, 14), iso2(0.15, 0.95, 14)])
    t0 = iso2(1.6, 0.5)
    s.poly([(t0[0] - 4, t0[1]), (t0[0] + 4, t0[1]), (t0[0] + 4, t0[1] - 34), (t0[0] - 4, t0[1] - 34)])
    s.poly([(t0[0] - 9, t0[1] - 34), (t0[0] + 9, t0[1] - 34), (t0[0] + 7, t0[1] - 44), (t0[0] - 7, t0[1] - 44)],
           fill="black", width=HATCH)
    p = iso2(1.0, 1.47, 2)
    s.path(f"M{p[0]-26},{p[1]+5} L{p[0]+24},{p[1]-6} Q{p[0]+30},{p[1]-8} {p[0]+26},{p[1]-2} L{p[0]-24},{p[1]+9} Z",
           fill="white")
    s.path(f"M{p[0]-2},{p[1]} L{p[0]+8},{p[1]+12} L{p[0]+13},{p[1]+11} L{p[0]+8},{p[1]-2} Z", fill="white", width=HATCH)
    s.path(f"M{p[0]-2},{p[1]} L{p[0]-12},{p[1]-10} L{p[0]-7},{p[1]-11} L{p[0]+6},{p[1]-3} Z", fill="white", width=HATCH)
    s.path(f"M{p[0]-22},{p[1]+5} L{p[0]-26},{p[1]-3} L{p[0]-22},{p[1]-3} L{p[0]-17},{p[1]+3} Z", fill="black", width=0.8)
    return s


class Svg192(Svg):
    def text(self):
        return super().text().replace('viewBox="0 0 96 96" width="96" height="96"', 'viewBox="0 0 192 192" width="192" height="192"')


# --- Signs: one symbol each, inside the board at SIGN_* ---------------------------------


def sign(draw):
    s = Svg()
    x0, y0, x1, y1 = SIGN
    draw(s, (x0 + x1) / 2, (y0 + y1) / 2)
    return s


def sym_bread(s, x, y):
    s.path(f"M{x-6},{y+2} C{x-6},{y-4} {x+6},{y-4} {x+6},{y+2} Z", fill="white", width=HATCH)
    for k in (-2, 1, 4):
        s.line((x + k - 1, y - 2), (x + k + 1, y + 1), width=1.2)


def sym_cheese(s, x, y):
    s.poly([(x - 6, y + 3), (x + 6, y + 3), (x + 6, y - 1), (x - 6, y - 3)], width=HATCH)
    s.circle((x + 1, y + 1), 1.0, fill="black", width=0.6)


def sym_scissors(s, x, y):
    s.circle((x - 4, y + 3), 1.8)
    s.circle((x + 4, y + 3), 1.8)
    s.line((x - 3, y + 1.5), (x + 4, y - 4), width=1.4)
    s.line((x + 3, y + 1.5), (x - 4, y - 4), width=1.4)


def sym_anvil(s, x, y):
    s.poly([(x - 7, y - 3), (x + 5, y - 3), (x + 3, y), (x + 1, y), (x + 2, y + 3), (x - 4, y + 3), (x - 3, y), (x - 5, y)],
           fill="black", width=0.8)


def sym_book(s, x, y):
    s.poly([(x - 6, y - 3), (x, y - 1), (x, y + 4), (x - 6, y + 2)], width=1.3)
    s.poly([(x + 6, y - 3), (x, y - 1), (x, y + 4), (x + 6, y + 2)], width=1.3)


def sym_toy(s, x, y):
    s.circle((x, y), 4.5, width=1.4)
    s.path(f"M{x-4.5},{y} Q{x},{y-3} {x+4.5},{y}", width=1.2)
    s.line((x, y - 4.5), (x, y + 4.5), width=1.2)


def sym_flower(s, x, y):
    for k in range(5):
        a = k / 5 * 2 * math.pi
        s.circle((x + 2.8 * math.cos(a), y - 1 + 2.8 * math.sin(a)), 1.6, width=1.0)
    s.circle((x, y - 1), 1.0, fill="black", width=0.6)


def sym_butcher(s, x, y):
    s.poly([(x - 6, y - 3), (x + 3, y - 3), (x + 3, y + 2), (x - 6, y + 2)], fill="black", width=0.8)
    s.line((x + 3, y - 1), (x + 7, y - 1), width=1.6)


def sym_cup(s, x, y):
    s.path(f"M{x-5},{y-3} L{x+3},{y-3} L{x+2},{y+3} L{x-4},{y+3} Z", fill="white", width=1.3)
    s.path(f"M{x+3},{y-2} q3,1 0,3", width=1.2)
    s.path(f"M{x-2},{y-5} q1,-2 0,-3", width=1.0)


def sym_pancakes(s, x, y):
    for k in range(3):
        s.path(f"M{x-6},{y+3-k*2.5} q6,2 12,0", width=1.3)
    s.poly([(x - 1, y - 5), (x + 2, y - 5), (x + 2, y - 3), (x - 1, y - 3)], fill="black", width=0.6)


def sym_crepe(s, x, y):
    s.poly([(x - 6, y - 3), (x + 6, y - 3), (x, y + 4)], width=1.3)
    s.line((x - 3, y - 1), (x + 3, y - 1), width=1.0)


def sym_pizza(s, x, y):
    s.poly([(x - 6, y - 4), (x + 6, y - 4), (x, y + 5)], width=1.3)
    for p in ((x - 2, y - 2), (x + 2, y - 1), (x, y + 2)):
        s.circle(p, 0.9, fill="black", width=0.6)


def sym_fish(s, x, y):
    s.path(f"M{x-5},{y} Q{x},{y-5} {x+4},{y} Q{x},{y+5} {x-5},{y} Z", fill="white", width=1.3)
    s.poly([(x + 4, y), (x + 7, y - 3), (x + 7, y + 3)], width=1.2)


def sym_noodles(s, x, y):
    s.path(f"M{x-6},{y-1} Q{x},{y+8} {x+6},{y-1} Z", fill="white", width=1.3)
    s.line((x - 1, y - 2), (x + 5, y - 7), width=1.1)
    s.line((x + 1, y - 2), (x + 7, y - 6), width=1.1)


def sym_icecream(s, x, y):
    s.poly([(x - 3, y - 1), (x + 3, y - 1), (x, y + 6)], width=1.3)
    s.circle((x, y - 3), 3.2, width=1.3)


def sym_wine(s, x, y):
    s.path(f"M{x-3},{y-5} L{x+3},{y-5} Q{x+3},{y} {x},{y} Q{x-3},{y} {x-3},{y-5} Z", fill="white", width=1.3)
    s.line((x, y), (x, y + 4), width=1.2)
    s.line((x - 2.5, y + 4), (x + 2.5, y + 4), width=1.2)


SHOP_SIGNS = [
    ("bakery", sym_bread),
    ("cheese", sym_cheese),
    ("tailor", sym_scissors),
    ("blacksmith", sym_anvil),
    ("bookshop", sym_book),
    ("toyshop", sym_toy),
    ("florist", sym_flower),
    ("butcher", sym_butcher),
]
RESTAURANT_SIGNS = [
    ("cafe", sym_cup),
    ("pancakes", sym_pancakes),
    ("creperie", sym_crepe),
    ("pizzeria", sym_pizza),
    ("fishchips", sym_fish),
    ("noodles", sym_noodles),
    ("icecream", sym_icecream),
    ("bistro", sym_wine),
]

# Sprites with a white body, which get a _mask so they hide what is behind them.
BUILDINGS = {
    "campfire": campfire,
    "hut": hut,
    "house": house,
    "farm": farm,
    "market": market,
    "shop_a": lambda: shop_body("a"),
    "shop_b": lambda: shop_body("b"),
    "restaurant_a": lambda: restaurant_body("a"),
    "restaurant_b": lambda: restaurant_body("b"),
    "barracks": barracks,
    "library": library,
    "mine": mine,
    "busdepot": busdepot,
    "bus": bus,
    "harbor": harbor,
    "cargo_ship": cargo_ship,
    "fishing_boat": fishing_boat,
    "trainstation": trainstation,
    "train_u": lambda: train(True),
    "train_v": lambda: train(False),
    "university": university,
    "airport": airport,
}
# Overlays and ground, drawn black-only.
OVERLAYS = {"damage": damage, "water": water, "coast": coast}


def main():
    os.makedirs(OUT, exist_ok=True)
    written = 0
    for name, draw in {**BUILDINGS, **OVERLAYS}.items():
        open(os.path.join(OUT, name + ".svg"), "w").write(draw().text())
        written += 1
    for mask in range(16):
        open(os.path.join(OUT, f"track_{mask:02d}.svg"), "w").write(track(mask).text())
        written += 1
    for name, sym in SHOP_SIGNS + RESTAURANT_SIGNS:
        open(os.path.join(OUT, "sign_" + name + ".svg"), "w").write(sign(sym).text())
        written += 1
    print(f"wrote {written} svgs to {os.path.relpath(OUT)}")


if __name__ == "__main__":
    sys.exit(main())
