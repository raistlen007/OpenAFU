# SPDX-License-Identifier: GPL-3.0-or-later
# Makes communications relay 543 of the viewscreen (vwrelay.spr, vwrebrok.spr) from scratch. Needs numpy, scipy and Pillow.
#
#   python build_relay.py <out cinematic.glb>             the whole one
#   python build_relay.py <out cinematic.glb> damaged     the other way round, as the game shows it, with torn sail and hull
#
# The plan is in units of METRES, solved from marks in the game's own picture: x along the main boom towards the dome,
# z along the cross boom towards the sail, y up, the booms' crossing at the origin.
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd
from build_spacedock import Model, Paint, lathe
from build_mertens import Parts

METRES = 6.0
BOOM = (-4.44, 10.0)
CASE = (-12.7, -4.3)
DOME, WIDE = 14.2, 4.35
POD = (-5.0, -12.4)
SAIL = 4.93
rng = np.random.default_rng(543)


def hull(points, faces):  # flat faces of a solid, as triangles that look away from its middle
    p = np.asarray(points, float)
    mid, out = p.mean(0), []
    for f in faces:
        q = p[list(f)]
        n = sum(np.cross(q[i] - q[0], q[i + 1] - q[0]) for i in range(1, len(q) - 1))
        if n @ (q.mean(0) - mid) < 0:
            q = q[::-1]
        out += [[q[0], q[i], q[i + 1]] for i in range(1, len(q) - 1)]
    return np.array(out)


def box(lo, hi, bevel=.03):  # with bevelled edges, so that they catch the light
    lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float)
    b = min(bevel, *((hi - lo) * .45))
    mid, half = (lo + hi) / 2, (hi - lo) / 2
    out = []
    signs = np.array([(a, c) for a in (-1, 1) for c in (-1, 1)])
    for k in range(3):
        i, j = (k + 1) % 3, (k + 2) % 3
        for s in (-1, 1):  # the six sides
            q = np.zeros((4, 3))
            q[:, k] = s * half[k]
            for m, (a, c) in enumerate(((-1, -1), (1, -1), (1, 1), (-1, 1))):
                q[m, i], q[m, j] = a * (half[i] - b), c * (half[j] - b)
            out.append(q if s > 0 else q[::-1])
        for a, c in signs:  # the edges along k
            q = np.zeros((4, 3))
            q[:, k] = np.array([-1, 1, 1, -1]) * (half[k] - b)
            q[:2, i], q[:2, j] = a * half[i], c * (half[j] - b)
            q[2:, i], q[2:, j] = a * (half[i] - b), c * half[j]
            n = np.cross(q[1] - q[0], q[2] - q[0])
            out.append(q if n[i] * a + n[j] * c > 0 else q[::-1])
    tri = [t for q in out for t in ((q[0], q[1], q[2]), (q[0], q[2], q[3]))]
    for sx in (-1, 1):  # the corners
        for sy in (-1, 1):
            for sz in (-1, 1):
                s = np.array([sx, sy, sz])
                q = np.array([(half - b * (np.arange(3) != k)) * s for k in range(3)])
                tri.append(tuple(q if np.cross(q[1] - q[0], q[2] - q[0]) @ s > 0 else q[::-1]))
    return np.array(tri) + mid


def ring(profile, scale=1., shift=(0, 0)):
    return np.asarray(profile, float) * scale + shift


def loft(rings, ways, axis=0, caps=True):  # closed outlines (a, b) set at places along an axis; a, b: the two other axes in order
    rows = []
    for r, w in zip(rings, ways):
        q = np.zeros((len(r), 3))
        i, j = [k for k in range(3) if k != axis]
        q[:, i], q[:, j], q[:, axis] = r[:, 0], r[:, 1], w
        rows.append(q)
    out = []
    for p, q in zip(rows[:-1], rows[1:]):
        p1, q1 = np.roll(p, -1, 0), np.roll(q, -1, 0)
        out += [np.stack([p, q, q1], 1), np.stack([p, q1, p1], 1)]
    if caps:
        for q, turn in ((rows[0], 1), (rows[-1], -1)):
            m = np.broadcast_to(q.mean(0), q.shape)
            out.append(np.stack([m, q, np.roll(q, -1, 0)][::turn], 1))
    tri = np.concatenate(out)
    tri = tri[np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1) > 1e-9]
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    return tri if (n * tri.mean(1)).sum() - n.sum(0) @ tri.reshape(-1, 3).mean(0) > 0 else tri[:, ::-1]


def soft(points, r, n=4):  # an outline with rounded corners
    p, out = np.asarray(points, float), []
    for a, b, c in zip(np.roll(p, 1, 0), p, np.roll(p, -1, 0)):
        u, v = (a - b) / np.linalg.norm(a - b), (c - b) / np.linalg.norm(c - b)
        s, e = b + u * r, b + v * r
        for t in np.linspace(0, 1, n):
            out.append(s * (1 - t) ** 2 + 2 * b * t * (1 - t) + e * t ** 2)
    return np.array(out)


def greeble(parts, lo, hi, up, count, tall=.10, size=(.08, .5), skin='Works'):  # small housings on the side `up` (axis, sign) of a box
    k, s = up
    lo, hi = np.asarray(lo, float), np.asarray(hi, float)
    for _ in range(count):
        d = rng.uniform(*size, 3) * rng.choice([.35, .7, 1], 3)
        d = np.minimum(d, (hi - lo) * .9)
        a = lo + rng.random(3) * (hi - lo - d)
        b = a + d
        t = tall * rng.uniform(.25, 1)
        base = (hi if s > 0 else lo)[k]
        a[k], b[k] = sorted((base - s * .02, base + s * t))
        parts.add(skin if rng.random() < .6 else 'Hull', box(a, b, .012))


# ---- the parts ---------------------------------------------------------------------------------------------------------

def boom(parts, lo, hi, half, axis, count):  # a square beam in lengths with dark joints; its sides are framed trays with machinery
    ends = np.linspace(lo, hi, count + 1)
    o = [k for k in range(3) if k != axis]

    def put(skin, a0, a1, u, v, bevel=.03):
        p, q = np.zeros(3), np.zeros(3)
        p[axis], q[axis] = a0, a1
        p[o[0]], q[o[0]] = u
        p[o[1]], q[o[1]] = v
        parts.add(skin, box(p, q, bevel))
        return np.minimum(p, q), np.maximum(p, q)

    put('Dark', lo, hi, (-half * .86, half * .86), (-half * .86, half * .86))
    rail = half * .30
    for a, b in zip(ends[:-1], ends[1:]):
        a, b = a + .055, b - .055
        for u in (-1, 1):
            for w in (-1, 1):  # the four rails
                put('Hull', a, b, (u * half, u * (half - rail)), (w * half, w * (half - rail)))
        for e in (a, b):  # the frames at the ends
            t = .16 if e == a else -.16
            put('Hull', e, e + t, (-half * .985, half * .985), (-half * .985, half * .985))
        inner = half * .88
        for k in range(3):
            if k == axis:
                continue
            for s in (-1, 1):
                p, q = np.zeros(3), np.zeros(3)
                other = [j for j in o if j != k][0]
                p[axis], q[axis] = a + .2, b - .2
                p[other], q[other] = -(half - rail), half - rail
                p[k], q[k] = -inner, inner
                greeble(parts, p, q, (k, s), int(9 * (b - a) / .5 ** 1), half * .12, (half * .12, half * .7))


CASING = [(1.35, 1.30), (3.00, -.50), (2.88, -.92), (2.2, -1.30), (-2.2, -1.30), (-2.88, -.92), (-3.00, -.50), (-1.35, 1.30)]
CASING = np.array(CASING)[:, ::-1] * [.92, .86]  # as (y, z)


def casing(parts, damaged):  # five shells over a dark core
    x0, x1 = CASE
    core = loft([soft(CASING * .90, .1)] * 2, (x0 + .3, x1 - .1))
    parts.add('Dark', core)
    ways = np.linspace(x0, x1, 6)
    for i, (a, b) in enumerate(zip(ways[:-1], ways[1:])):
        a, b = a + (.15 if i else 0), b - .15
        k = 1. if i else .97
        r = soft(CASING * k, .10)
        parts.add('Scorched' if damaged and i == 2 else 'Hull', shell(r, a, b, hole=damaged and i == 2))
        for s in (-1, 1):  # low plates and housings on the slopes
            for _ in range(7):
                plate(parts, a, b, s, damaged and i == 2)
        for _ in range(3):
            c, d = np.sort(rng.uniform(a + .1, b - .1, 2))
            if d - c > .15:
                z = rng.uniform(-1.1, .4)
                parts.add('Hull', box((c, 1.17, z), (d, 1.17 + rng.uniform(.02, .05), z + rng.uniform(.3, .8)), .012))
    # the front: a dark recess, and in it a faceted snout with a round window in it
    parts.add('Dark', loft([soft(CASING * .84, .1), soft(CASING * .84, .1)], (x0 + .02, x0 + .4)))
    lip = soft(CASING * .97, .10)
    inside = soft(CASING * .86, .10)
    parts.add('Hull', loft([lip, inside, inside], (x0, x0 - .10, x0 + .35), caps=False))
    nose = soft(np.array([(.50, -.7), (.50, .7), (-.12, 1.5), (-.58, 1.25), (-.66, -1.25), (-.12, -1.5)]), .08)
    parts.add('Pale', loft([nose, nose, nose * .84], (x0 + .3, x0 - .28, x0 - .48)))
    eye = lathe(np.array([(0, .50), (.18, .48), (.34, .40), (.45, .26), (.5, .06), (.56, .05), (.58, 0), (.58, -.2)]), 40)[0]
    parts.add('Hull', eye[..., [1, 0, 2]] * [-1, 1, 1] * [1, .8, 1.3] + [x0 - .46, -.10, 0])
    greeble(parts, (x0 + .02, -.95, -2.1), (x0 + .3, -.7, 2.1), (0, -1), 60, .22, (.1, .5))
    # the back, where the boom goes in
    parts.add('Hull', loft([soft(CASING * .80, .1), soft(CASING * .45, .1)], (x1 - .12, x1 + .35)))


def slope(s, t):  # a place on the casing's sloping side s, t from the top edge (0) to the lower one (1): y, z and the way out
    (y0, z0), (y1, z1) = CASING[0], CASING[1]
    n = np.array([z1 - z0, y0 - y1]) / np.hypot(z1 - z0, y0 - y1)
    return y0 + (y1 - y0) * t, s * (z0 + (z1 - z0) * t), n[0], s * n[1]


def plate(parts, a, b, s, hole, skin='Hull', at=None, tall=None):  # a flat plate on a slope
    if at is None:
        c, d = np.sort(rng.uniform(a + .06, b - .06, 2))
        t0, t1 = np.sort(rng.uniform(.04, .96, 2))
        if d - c < .15 or t1 - t0 < .08 or (hole and s > 0):
            return
    else:
        c, d, t0, t1 = at
    h = tall or rng.uniform(.02, .07)
    p = []
    for x in (c, d):
        for t in (t0, t1):
            y, z, ny, nz = slope(s, t)
            for e in (-.03, h):
                p.append((x, y + ny * e, z + nz * e))
    parts.add(skin, hull(p, [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)]))


GASH = None


def shell(r, a, b, hole=False):  # one shell with thickness; `hole`: torn open on the side towards the viewer
    if not hole:
        return loft([r * .965, r, r, r * .965], (a, a + .05, b - .05, b))
    m, n = 90, 40
    way = np.r_[0, np.cumsum(np.linalg.norm(np.diff(np.r_[r, r[:1]], axis=0), axis=1))]
    s = np.linspace(0, way[-1], 6 * m)
    out = np.stack([np.interp(s, way, np.r_[r, r[:1]][:, k]) for k in (0, 1)], 1)
    x = np.linspace(a, b, n)
    g = np.zeros((n, len(s), 3))
    g[..., 0], g[..., 1], g[..., 2] = x[:, None], out[None, :, 0], out[None, :, 1]
    keep = ~torn(g)
    cell = keep[:-1, :-1] & keep[1:, :-1] & keep[:-1, 1:] & keep[1:, 1:]
    noise = nd.gaussian_filter(np.random.default_rng(9).normal(0, 1, (n, len(s))), 1.4)
    near = nd.distance_transform_edt(keep)
    curl = np.exp(-near / 2.2) * noise * .45  # plates bent at the edge of the hole
    c = g.copy()
    c[..., 1:] *= (1 + curl * .10)[..., None]
    p, q, u, v = c[:-1, :-1][cell], c[1:, :-1][cell], c[1:, 1:][cell], c[:-1, 1:][cell]
    tri = np.concatenate([np.stack([p, q, u], 1), np.stack([p, u, v], 1)])
    k = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    if (k[:, 1:] * tri.mean(1)[:, 1:]).sum() < 0:
        tri = tri[:, ::-1]
    inner = tri[:, ::-1] * [1, .965, .965]
    ends = loft([r * .9, r], (a, a), caps=False), loft([r * .9, r], (b, b), caps=False)
    return np.concatenate([tri, inner, *ends])


def torn(p):  # the jagged gash down the third shell's slope: it widens towards the lower edge
    x, y, z = p[..., 0], p[..., 1], p[..., 2]
    t = np.clip((1.20 - y) / 2.0, 0, 1.2)
    mid = CASE[0] + 4.20 + .55 * np.sin(t * 4.) * .5 - .35 * t + .16 * np.sin(t * 23) + .08 * np.sin(t * 61)
    wide = .07 + .42 * t ** 1.5 + .10 * np.abs(np.sin(t * 17 + 1)) + .05 * np.sin(t * 47)
    return (np.abs(x - mid) < wide) & (z > .7) & (t > .10) & (y > -.95)


def gash(parts):  # what glows and hangs in the hole
    for i in range(46):
        t = rng.uniform(.12, 1.02)
        y, z, ny, nz = slope(1, t)
        x = CASE[0] + 4.20 - .35 * t + rng.normal(0, .22)
        d = rng.uniform(.10, .34)
        p = np.array([x, y - ny * d, z - nz * d])
        size = rng.uniform(.03, .22, 3) * [2.2, 1, 1]
        parts.add('Ember' if rng.random() < .55 else 'Dark', box(p - size / 2, p + size / 2, .01))
    p = []
    for x in (CASE[0] + 3.5, CASE[0] + 4.9):
        for t in (.1, 1.0):
            y, z, ny, nz = slope(1, t)
            p.append((x, y - ny * .33, z - nz * .33))
    p = np.array(p)
    parts.add('Ember', np.array([[p[0], p[2], p[3]], [p[0], p[3], p[1]]]), np.array([[(0, 0), (1, 0), (1, 1)], [(0, 0), (1, 1), (0, 1)]], float))


def dome(parts):
    # its plan: round, with five flat sides towards the boom
    a = np.radians(np.linspace(-128, 128, 65))
    round_ = np.stack([np.cos(a), np.sin(a)], 1)
    flat = np.array([(-.86, .52), (-.93, .16), (-.93, -.16), (-.86, -.52)])[:, :]
    plan = np.concatenate([round_, flat]) * WIDE

    def level(k, y, top=None):
        q = np.zeros((len(plan), 3))
        q[:, 0], q[:, 2], q[:, 1] = plan[:, 0] * k + DOME, plan[:, 1] * k, y
        return q

    def stack(levels):
        out = []
        for p, q in zip(levels[:-1], levels[1:]):
            p1, q1 = np.roll(p, -1, 0), np.roll(q, -1, 0)
            out += [np.stack([p, q1, q], 1), np.stack([p, p1, q1], 1)]
        tri = np.concatenate(out)
        return tri[np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1) > 1e-9]

    steps = [(.0, 1.30), (.36, 1.30), (.37, 1.25), (.55, 1.12), (.56, 1.09), (.76, .80), (.77, .77), (.97, .32), (1., .24), (1., .04), (.965, 0)]
    parts.add('Hull', stack([level(k, y) for k, y in steps]))
    parts.add('Dark', stack([level(.965, 0), level(.93, -.03), level(.93, -.14)]))
    parts.add('Hull', stack([level(.93, -.14), level(.975, -.18), level(.975, -.86), level(.93, -.96), level(.6, -1.12), level(.0, -1.12)]))
    for ang in np.arange(-125, 126, 12.5):  # ribs down the roof
        c, s = np.cos(np.radians(ang)), np.sin(np.radians(ang))
        p = []
        for k, y in ((.40, 1.225), (.985, .30)):
            for w in (-.025, .025):
                for e in (-.03, .035):
                    p.append((DOME + WIDE * k * c - w * s, y + e, WIDE * k * s + w * c))
        parts.add('Pale', hull(p, [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)]))
    for ang in np.linspace(-118, 118, 21):  # round hatches in the drum
        c, s = np.cos(np.radians(ang)), np.sin(np.radians(ang))
        d = lathe(np.array([(0, .05), (.17, .05), (.19, .02), (.20, .07), (.25, .07), (.27, 0)]), 20)[0]
        out, side = np.array([c, 0, s]), np.array([-s, 0, c])
        q = d[..., [1]] * out + d[..., [0]] * side + d[..., [2]] * np.array([0, 1, 0])
        if np.linalg.det(np.stack([side, out, [0, 1, 0]])) < 0:
            q = q[:, ::-1]
        parts.add('Works' if rng.random() < .4 else 'Hull', q + [DOME + WIDE * .972 * c, -.52, WIDE * .972 * s])
    # panels let into the roof
    for _ in range(60):
        ang, k = np.radians(rng.uniform(-120, 120)), rng.choice([.46, .66, .87])
        c, s = np.cos(ang), np.sin(ang)
        y = np.interp(k, [q[0] for q in steps[1:]], [q[1] for q in steps[1:]])
        l, w = rng.uniform(.1, .3), rng.uniform(.1, .5)
        tilt = .52 if k > .5 else .3
        p = []
        for i in (-l, l):
            for j in (-w, w):
                for e in (-.03, rng.uniform(.02, .05)):
                    r = WIDE * k + i
                    p.append((DOME + r * c - j * s, y - i * tilt + e, r * s + j * c))
        parts.add('Hull', hull(p, [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)]))
    # on top: a ring with two balls in it, and a housing towards the boom
    turn = lambda r, n=48: lathe(np.array(r, float), n)[0]
    at = np.array([DOME, 1.28, 0])
    parts.add('Pale', turn([(1.12, 0), (1.18, .0), (1.18, .16), (1.12, .21), (1.0, .21), (.96, .16), (.96, 0)][::-1]) + at)
    parts.add('Dark', turn([(0, .03), (.97, .03)]) + at)
    for x, z, r in ((.38, .32, .43), (-.42, -.28, .36)):
        t = np.radians(np.linspace(90, 0, 12))
        parts.add('Hull', turn(np.r_[np.stack([r * np.cos(t), r * np.sin(t)], 1), [(r, -.0), (r * 1.18, -.0), (r * 1.18, -.08)]], 36) + at + [x, .10, z])
    greeble(parts, (DOME - .7, 1.2, -.7), (DOME + .7, 1.31, .7), (1, 1), 40, .16, (.06, .3))
    parts.add('Hull', box((DOME - 2.35, .9, -.42), (DOME - 1.0, 1.42, .42), .05))
    parts.add('Hull', box((DOME - 3.2, .4, -.30), (DOME - 2.2, 1.10, .30), .05))
    greeble(parts, (DOME - 2.3, 1.2, -.4), (DOME - 1.1, 1.42, .4), (1, 1), 14, .08, (.06, .35))
    parts.add('Hull', box((9.75, -.62, -.72), (10.55, .62, .72), .08))


def pod(parts):  # the long housing on the far end of the cross boom
    z0, z1 = POD
    out = soft([(1.38, .80), (1.38, -.62), (-1.38, -.62), (-1.38, .80)], .34, 7)
    o = lambda k: ring(out, k)
    parts.add('Hull', loft([o(.93), o(1.), o(1.0), o(1.10)], (z0 - .02, z0 - .16, z0 - .5, -9.85), axis=2, caps=False))
    parts.add('Dark', loft([o(1.0), o(1.0)], (-9.7, -10.2), axis=2))
    parts.add('Hull', loft([o(1.10), o(1.14), o(1.15), o(1.08), o(.8)], (-10.0, -10.06, -12.1, z1 + .06, z1 - .02), axis=2))
    inner = o(.80)
    parts.add('Pale', loft([o(.93), inner, inner], (z0 - .02, z0 + .02, z0 - .55), axis=2, caps=False))
    parts.add('Lamp', loft([inner, ring(out, .02)], (z0 - .5, z0 - .5), axis=2, caps=False))
    parts.add('Hull', box((-.42, -.42, z0 - .6), (.42, .42, z0 + .35), .05))
    for _ in range(40):
        a = rng.uniform(-1., .6)
        c, d = np.sort(rng.uniform(-9.8, z0 - .3, 2))
        k = 1.0 + .10 * (z0 - (c + d) / 2 - .5) / 4.35
        if d - c > .2:
            parts.add('Hull', box((a, .80 * k - .06, c), (a + rng.uniform(.15, .5), .80 * k + rng.uniform(.0, .035), d), .012))
    greeble(parts, (-1.3, -.3, -9.6), (1.30, .4, z0 - .6), (0, 1), 26, .16, (.08, .6), 'Hull')


PANEL = np.array([(-2.45, SAIL), (2.0, SAIL), (4.75, 7.45), (.05, 11.75), (-4.5, 7.5)])  # its corners (x, z), as measured


def inset(plan, d):  # the outline with every side moved inwards
    out = []
    for a, b, c in zip(np.roll(plan, 1, 0), plan, np.roll(plan, -1, 0)):
        u, v = (b - a) / np.linalg.norm(b - a), (c - b) / np.linalg.norm(c - b)
        m, n = np.array([-u[1], u[0]]), np.array([-v[1], v[0]])  # to the inside
        out.append(np.linalg.solve(np.array([m, n]), [m @ (b + m * d), n @ (b + n * d)]))
    return np.array(out)


def sail(parts, damaged):  # a five-sided tray: a deep, smooth frame round a sunk field of slats along x
    # the frame's section: how far inwards, how high
    section = [(.05, -.30), (0, -.24), (0, .16), (.035, .25), (.10, .30), (.22, .30), (.27, .28), (.34, .16), (.36, .08), (.36, -.30)]
    fine, rows = 22, []
    for d, y in section:
        line = soft(inset(PANEL, d), max(.42 - d * .7, .13), 9)
        n = len(line)
        q = np.stack([np.interp(np.arange(0, n, 1 / fine), np.arange(n + 1), np.r_[line[:, c], line[:1, c]]) for c in (0, 1)], 1)
        rows.append(np.stack([q[:, 0], 0 * q[:, 0] + y, q[:, 1]], 1))
    tri = []
    for p, q in zip(rows, rows[1:] + rows[:1]):
        p1, q1 = np.roll(p, -1, 0), np.roll(q, -1, 0)
        tri.append(np.stack([np.stack([p, q, q1], 1), np.stack([p, q1, p1], 1)], 1).reshape(-1, 3, 3))  # two by two
    tri = np.concatenate(tri)
    normal = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    top = tri[:, :, 1].min(1) > .29
    if normal[top, 1].sum() < 0:
        tri = tri[:, ::-1]
    if damaged:
        mid = tri.reshape(-1, 6, 3).mean(1).repeat(2, 0)
        way, far = along(mid)
        rough = .03 * np.sin(mid[:, 1] * 23) + .02 * np.sin(mid[:, 1] * 61 + 1)
        here = far < .6
        whole = ~here | (way + rough < .10) | (way + rough > .80)
        black = here & ((way < .20) | (way + rough < .90)) | (mid[:, 0] > 3.6 + 7 * rough) & (mid[:, 2] < 7.6)
        parts.add('Burnt', tri[whole & black])
        tri = tri[whole & ~black]
        a, b = PANEL[2], PANEL[3]  # what still hangs where the frame was: bent rods
        for w0, w1, bend in ((.08, .30, .34), (.12, .42, -.20), (.60, .84, .30), (.70, .83, -.25), (.40, .55, .1)):
            n = 7
            w = np.linspace(w0, w1, n)
            c = a + (b - a) * w[:, None] + np.stack([-(b - a)[1], (b - a)[0]]) / np.linalg.norm(b - a) * (.2 + bend * np.sin((w - w0) / (w1 - w0) * 2.6))[:, None]
            c = np.stack([c[:, 0], .08 + .25 * bend * np.linspace(0, 1, n) ** 2 + rng.normal(0, .03, n), c[:, 1]], 1)
            for e, f in zip(c[:-1], c[1:]):
                parts.add('Burnt', rod(e, f, .028))
    parts.add('Hull', tri)
    # slats: broad boards, each a little tilted, with a dark gap between
    poly, count = inset(PANEL, .36), 14
    zs = np.linspace(poly[:, 1].min(), poly[:, 1].max(), count + 1)

    def reach(z):
        x = [p[0] + (q[0] - p[0]) * (z - p[1]) / (q[1] - p[1]) for p, q in zip(poly, np.roll(poly, -1, 0)) if (p[1] - z) * (q[1] - z) < 0]
        return min(x), max(x)

    def board(x0, x1, z0, z1, y=.03, thick=.05, tilt=.022):  # its ends follow the frame
        (a0, a1), (b0, b1) = reach(z0 + 1e-3), reach(z1 - 1e-3)
        a0, b0, a1, b1 = max(a0, x0), max(b0, x0), min(a1, x1), min(b1, x1)
        if a1 - a0 < .02 and b1 - b0 < .02:
            return None
        t = np.array([(a0, y - tilt, z0), (a1, y - tilt, z0), (b1, y + tilt, z1), (b0, y + tilt, z1)])
        return hull(np.r_[t, t - [0, thick, 0]], [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])

    for z0, z1 in zip(zs[:-1], zs[1:]):
        g = (z1 - z0) * .045
        if not damaged:
            t = board(-9, 9, z0 + g, z1 - g)
            if t is not None:
                parts.add('Slat', t)
            continue
        m = 5  # each board has split lengthwise
        for w0, w1 in zip(np.linspace(z0 + g, z1 - g, m + 1)[:-1], np.linspace(z0 + g, z1 - g, m + 1)[1:]):
            zc = (w0 + w1) / 2
            x0, x1 = reach(zc)
            end = edge_of(zc) + rng.normal(0, .28) + (rng.random() < .12) * rng.uniform(.3, 1.6)
            y = .03 + (zc - (z0 + z1) / 2) / (z1 - z0) * .04
            t = board(-9, end - .5, w0, w1, y, tilt=.003) if end - .5 > x0 else None
            if t is not None:
                parts.add('Slat', t)
            a, b = max(end - .52, x0), min(end + rng.uniform(.0, .3), x1)
            if b - a > .06 and rng.random() < .85:
                t = box((a, y - .04, w0 + .008), (b, y, w1 - .008), .008)
                f = (t[..., 0] - a) / (b - a)
                t[..., 1] += f ** 2 * rng.normal(-.03, .09)
                t[..., 2] += f ** 2 * rng.normal(0, .05)
                parts.add('Burnt', t)
            if zc > 9.2 and rng.random() < .55 or rng.random() < .07:  # stumps on the far side
                a = x1 - rng.uniform(.15, .8)
                if a > end + .1:
                    parts.add('Burnt', box((a, y - .04, w0 + .01), (x1, y, w1 - .01), .008))
    if damaged:
        for _ in range(9):  # torn strips across the hole
            z = rng.uniform(5.6, 10.4)
            e = np.array([edge_of(z) + rng.uniform(.0, .5), -.05, z])
            for _ in range(4):
                f = e + [rng.uniform(.15, .42), rng.normal(0, .07), rng.normal(0, .12)]
                if along(f[None])[1][0] < .1 or f[2] > 11:
                    break
                parts.add('Burnt', rod(e, f, .016))
                e = f
    for x in np.arange(-3.6, 3.7, 1.2):  # bearers below
        lo, hi = SAIL + .3 + max(x - 1.7, -x - 2.15, 0) * 1.0, 11.4 - max((x - .05) * .93, (.05 - x) * .93)
        if damaged:
            z = np.arange(lo, hi, .1)
            z = z[x < np.array([edge_of(v) for v in z]) - .25]
            if len(z) < 3:
                continue
            lo, hi = z[0], z[-1]
        if hi - lo > .2:
            parts.add('Dark', box((x - .06, -.27, lo), (x + .06, -.14, hi), .01))
    if not damaged:
        q = inset(PANEL, .3)
        parts.add('Dark', loft([ring(q, 1.), ring(q, 1.)], (-.30, -.28), axis=1))
    parts.add('Hull', box((-.50, -.32, SAIL - .25), (.50, .27, SAIL + .06), .06))


def along(p):  # beside the outer side that was hit: the way along it (0 to 1), and how far from it
    a, b = PANEL[2], PANEL[3]
    d = b - a
    q = p[:, [0, 2]] - a
    return q @ d / (d @ d), abs(q @ np.array([-d[1], d[0]])) / np.linalg.norm(d)


def edge_of(z):  # where the slats end in the damaged sail
    return float(np.interp(z, [5.0, 5.4, 6.4, 7.7, 9.4, 10.9], [2.6, 1.9, 1.2, .55, .35, .1]))


def rod(a, b, r):  # a thin four-sided piece from a to b
    d = (b - a) / np.linalg.norm(b - a)
    u = np.cross(d, [0, 1, .01])
    u /= np.linalg.norm(u)
    v = np.cross(d, u)
    c = [u * r, v * r, -u * r, -v * r]
    return hull(np.array([a + e for e in c] + [b + e for e in c]), [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])


def scraps(parts):  # loose pieces that still drift by the torn sail
    for i in range(60):
        d = abs(rng.normal(0, 1.2))
        p = np.array([rng.uniform(1.4, 4.6), rng.normal(0, .3), rng.uniform(5.8, 10.2)]) + [d * .4, 0, 0]
        size = rng.uniform(.02, .13, 3) * [2.6, .3, .7]
        t = box(-size / 2, size / 2, .005)
        q = np.linalg.qr(rng.normal(0, 1, (3, 3)))[0]
        q *= np.sign(np.linalg.det(q))
        parts.add('Slat' if i % 3 else 'Hull', t @ q.T + p)


# ---- the paint --------------------------------------------------------------------------------------------------------

def paint_hull(seed=4, colour=(134, 126, 123)):
    p = Paint(2048, 2048, colour, seed)
    p.plates(0, 2048, 0, 2048, (150, 420), (110, 260), .055, .66, 3)
    p.plates(0, 2048, 0, 2048, (40, 170), (34, 110), .03, .86, 2)
    p.ribs(0, 2048, 0, 2048, 160, .75, 3)
    for _ in range(420):  # small fittings
        x, y = p.rng.uniform(0, 2048, 2)
        p.box(x, x + p.rng.uniform(5, 40), y, y + p.rng.uniform(4, 16), tone=p.rng.uniform(.6, 1.25), high=p.rng.uniform(-4, 4))
    p.weather(.09, .015)
    return p


def paint_works():
    p = Paint(1024, 1024, (118, 111, 108), 21)
    p.plates(0, 1024, 0, 1024, (24, 110), (20, 80), .25, .5, 3)
    for _ in range(420):
        x, y, a, b = p.rng.uniform(0, 1024), p.rng.uniform(0, 1024), p.rng.uniform(6, 70), p.rng.uniform(4, 40)
        p.box(x, x + a, y, y + b, tone=p.rng.uniform(.5, 1.7), high=p.rng.uniform(-6, 8))
    p.weather(.08, .06)
    return p


def paint_slats():
    p = Paint(1024, 1024, (112, 107, 106), 31)
    p.plates(0, 1024, 0, 1024, (60, 240), (30, 90), .09, .7, 2)
    p.weather(.10, .02)
    return p


def paint_ember():
    p = Paint(512, 512, (30, 16, 13), 5)
    n = sum(nd.gaussian_filter(p.rng.normal(0, 1, (512, 512)), s, mode='wrap') * s for s in (3, 9, 25))
    n = np.clip((n - n.min()) / (n.max() - n.min()) * 2.2 - .75, 0, 1)
    p.glow[...] = np.stack([255 * n ** .8, 46 * n ** 1.6, 14 * n ** 2.2], -1)
    return p


def paint_sign(text):  # a name plate in the hull's colour; text None: the Starfleet arrowhead in a ring
    w, h = 768, 256
    p = Paint(w if text else h, h, (140, 132, 129), 7, False)
    big = Image.new('L', (p.w * 4, h * 4), 0)
    d = ImageDraw.Draw(big)
    if text:
        font = ImageFont.truetype(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../src/platform/assets/Antonio-Bold.ttf'), 660)
        b = d.textbbox((0, 0), text, font=font)
        d.text(((p.w * 4 - b[2] - b[0]) / 2, (h * 4 - b[3] - b[1]) / 2), text, font=font, fill=255)
    else:
        c = h * 2
        d.ellipse((c - 440, c - 440, c + 440, c + 440), outline=255, width=44)
        top, side, notch = (c + 30, c - 400), 250, (c + 10, c + 90)

        def bow(a, b, m):
            t = np.linspace(0, 1, 30)[:, None]
            return list(map(tuple, (np.array(a) * (1 - t) ** 2 + 2 * np.array(m) * t * (1 - t) + np.array(b) * t ** 2)))
        left, right = (c - side, c + 370), (c + side - 10, c + 330)
        d.polygon(bow(top, left, (c - 150, c - 60)) + bow(left, right, notch) + bow(right, top, (c + 150, c - 90)), fill=255)
    m = np.asarray(big.resize((p.w, h), Image.LANCZOS), np.float32)[..., None] / 255
    p.weather(.05, .03)
    worn = np.clip(1.15 - .5 * nd.gaussian_filter(p.rng.random((h, p.w)), 2)[..., None], 0, 1)
    p.base = p.base * (1 - m * worn) + np.array([168, 30, 18], np.float32) * m * worn
    return p


def sign(parts, skin, x, t0, t1, s, wide, mirrored):  # a plate on the casing's slope with its picture upright and readable
    p, uv = [], []
    for c, u in ((x - wide / 2, 0), (x + wide / 2, 1)):
        for t, v in ((t0, 0), (t1, 1)):
            y, z, ny, nz = slope(s, t)
            p.append((c, y + ny * .075, z + nz * .075))
            uv.append((1 - u if mirrored else u, v))
    p, uv = np.array(p), np.array(uv, float)
    tri, st = p[[[0, 1, 3], [0, 3, 2]]], uv[[[0, 1, 3], [0, 3, 2]]]
    n = np.cross(tri[0, 1] - tri[0, 0], tri[0, 2] - tri[0, 0])
    y, z, ny, nz = slope(s, .5)
    if n[1] * ny + n[2] * nz < 0:
        tri, st = tri[:, ::-1], st[:, ::-1]
    parts.add(skin, tri, st)
    plate(parts, 0, 0, s, False, 'Hull', (x - wide / 2 - .04, x + wide / 2 + .04, t0 - .02, t1 + .02), .07)


def main(path, damaged):
    parts = Parts()
    boom(parts, *BOOM, .47, 0, 6)
    boom(parts, POD[0] + .1, -.5, .31, 2, 3)
    boom(parts, .5, SAIL, .31, 2, 3)
    casing(parts, damaged)
    dome(parts)
    pod(parts)
    sail(parts, damaged)
    ways = np.linspace(*CASE, 6)
    for i, skin in ((1, 'Badge'), (2, 'Sign_a'), (3, 'Sign_b')):
        if damaged and i == 2:
            continue
        x = (ways[i] + ways[i + 1]) / 2
        sign(parts, skin, x, .05, .05 + (.27 if i == 1 else .20), 1, .92 if i == 1 else 1.36, damaged)
    if damaged:
        gash(parts)
        scraps(parts)
    m = Model()
    skins = {'Hull': m.painted('Hull', paint_hull(), 'Lamps'), 'Works': m.painted('Works', paint_works(), 'Lamps'),
             'Slat': m.painted('Slat', paint_slats(), 'Lamps'), 'Pale': m.plain('Pale', (.24, .215, .21)), 'Dark': m.plain('Dark', (.022, .021, .021), rough=.8),
             'Lamp': m.plain('Lamp', (.5, .47, .44), (.42, .36, .32), 'Lamp'), 'Badge': m.painted('Badge', paint_sign(None), 'Lamps'),
             'Sign_a': m.painted('Sign_a', paint_sign('RELAY'), 'Lamps'), 'Sign_b': m.painted('Sign_b', paint_sign('543'), 'Lamps')}
    if damaged:
        skins['Scorched'] = m.painted('Scorched', paint_hull(6, (62, 55, 53)), 'Lamps')
        skins['Burnt'] = m.painted('Burnt', paint_hull(8, (44, 40, 39)), 'Lamps')
        skins['Ember'] = m.painted('Ember', paint_ember(), 'Ember')
    out = []
    for tri, uv, skin in Parts.list(scaled(parts), skins):
        tri = tri * METRES
        if damaged:  # seen from the other side in the game: the picture was turned over
            tri, uv = tri[:, ::-1] * [-1, 1, 1], uv[:, ::-1]
        out.append((tri, uv, skin))
    m.mesh('Relay', out)
    m.save(path, 'Relay-543', 'Made for OpenAFU from formulas (no pictures or models of others).', 'build_relay.py')


def scaled(parts):  # the plating's maps by size: 6 units a map on the hull
    from build_mertens import box_map
    size = {'Hull': 6., 'Scorched': 6., 'Burnt': 6., 'Works': 2.4, 'Slat': 3.2}
    done = Parts()
    for skin, list_ in parts.of.items():
        for k, (tri, uv) in enumerate(list_):
            done.add(skin, tri, box_map(tri, size[skin]) + (k * .377) % 1 if skin in size else uv)
    return done


if __name__ == '__main__':
    main(sys.argv[1], 'damaged' in sys.argv[2:])
