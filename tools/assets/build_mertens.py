# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the Mertens Orbital Station of the film labarriv from scratch. Needs numpy, scipy and Pillow.
#
#   python build_mertens.py <out cinematic.glb>
#
# A unit is a metre. The station's plan is given by r, the way out from its axis, and s, the way down along the axis from
# above its top (y = MIDDLE - s). Four arms curve down from the hub; arm k points along azimuth 90 k (0: +z, 1: +x).
# Arms 0 and 1 and the drums below them are wrecked and glow. The proportions were measured in the game's own pictures of the station.
import sys
import numpy as np
from scipy import ndimage as nd
from scipy.interpolate import PchipInterpolator
from build_spacedock import Model, Paint, lathe

MIDDLE = 930.0
WRECKED = (0, 1)

# an arm from the side: (r, s) of the shell's outside and underside, of the vault's edges and its keel
OUTSIDE = [(66, 150), (100, 146), (140, 157), (180, 184), (212, 224), (238, 285), (254, 360), (263, 450), (266, 540), (265, 640), (261, 715), (256, 790)]
UNDER = [(66, 186), (94, 182), (120, 192), (148, 212), (174, 242), (196, 290), (212, 358), (219, 440), (212, 530), (198, 640), (195, 715), (195, 790)]
EDGE = [(34, 300), (62, 303), (92, 307), (120, 317), (145, 337), (163, 369), (176, 421), (186, 490), (193, 560), (196, 640)]
KEEL = [(34, 368), (62, 372), (86, 380), (120, 405), (148, 441), (163, 471), (173, 507), (180, 545), (185, 580), (190, 640)]
VANE_TOP = [(192, 545), (184, 585), (176, 616), (160, 643), (128, 665), (85, 677), (24, 681)]
VANE_LOW = [(197, 788), (189, 757), (178, 738), (155, 720), (112, 706), (62, 699), (24, 698)]


def curve(points, n):  # smooth through the points, n places
    p = np.array(points, float)
    return PchipInterpolator(np.arange(len(p)), p)(np.linspace(0, len(p) - 1, n))


def place(x, r, s, k):  # x to the arm's side, r out, s down; k: which arm
    a = np.radians(90 * k)
    return np.stack(np.broadcast_arrays(r * np.sin(a) + x * np.cos(a), MIDDLE - s, r * np.cos(a) - x * np.sin(a)), -1)


def sheet(p, uv):  # triangles of a grid of points (n, m, 3)
    out = []
    for a in (p, uv):
        out.append(np.concatenate([np.stack([a[:-1, :-1], a[1:, :-1], a[1:, 1:]], 2).reshape(-1, 3, a.shape[-1]),
                                   np.stack([a[:-1, :-1], a[1:, 1:], a[:-1, 1:]], 2).reshape(-1, 3, a.shape[-1])]))
    tri, uv = out
    good = np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1) > 1e-4
    return tri[good], uv[good]


def box_map(tri, scale):  # a map laid on from the side each triangle faces most
    n = np.abs(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]))
    side = n.argmax(1)
    u = np.where(side == 0, 2, 0)
    v = np.where(side == 1, 2, 1)
    i = np.arange(len(tri))[:, None]
    return np.stack([tri[i, [[0, 1, 2]], u[:, None]], -tri[i, [[0, 1, 2]], v[:, None]]], -1) / scale


def block(x0, x1, r0, r1, s0, s1, k, taper=0.):  # a box in an arm's frame
    def q(x, r, s):
        return place(np.array(x, float), np.array(r, float), np.array(s, float), k)
    c = [q(x, r, s) for s, t in ((s0, 0), (s1, taper)) for x, r in ((x0 + t, r0 + t), (x1 - t, r0 + t), (x1 - t, r1 - t), (x0 + t, r1 - t))]
    f = [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)]
    return np.array([t for a, b, d, e in f for t in ((c[a], c[b], c[d]), (c[a], c[d], c[e]))])


class Parts:  # triangles by material
    def __init__(self):
        self.of = {}

    def add(self, material, tri, uv=None, scale=400.):
        self.of.setdefault(material, []).append((tri, box_map(tri, scale) if uv is None else uv))

    def list(self, skins):
        return [(np.concatenate([t for t, _ in v]), np.concatenate([u for _, u in v]), skins[k]) for k, v in self.of.items()]


# ---- the arms ---------------------------------------------------------------------------------------------------------

STEPS = 120
OUT, IN = curve(OUTSIDE, STEPS), curve(UNDER, STEPS)
WAY = np.r_[0, np.cumsum(np.linalg.norm(np.diff((OUT + IN) / 2, axis=0), axis=1))]
LENGTH = WAY[-1]
HALF = 41.0  # half an arm's width
ACROSS = 41  # places round the shell


def way_of(s):  # the way along the arm at s, on its straight lower part
    return np.interp(s, ((OUT + IN) / 2)[30:, 1], WAY[30:])


def shell_at(way, a, grow=1.):  # a point of the shell: way along, a from -1 to 1 round
    o, i = (np.stack([np.interp(way, WAY, c[:, j]) for j in (0, 1)], -1) for c in (OUT, IN))
    half = np.interp(way, [0, 90], [33, HALF]) * grow
    up = np.cos(a * np.pi / 2) ** .8
    p = i + (o - i) * (up * grow)[..., None]
    return half * np.sin(a * np.pi / 2), p[..., 0], p[..., 1]


def ragged(seed, n, low, high):  # a torn edge: a few long tongues and many short ones
    rng = np.random.default_rng(seed)
    t = np.linspace(0, 1, n)
    e = np.interp(t, np.linspace(0, 1, 9), rng.random(9)) * .65 + np.interp(t, np.linspace(0, 1, 30), rng.random(30)) * .35
    e = np.round(e * 9) / 9 * .7 + e * .3
    return low + (high - low) * (e - e.min()) / (e.max() - e.min())


def arm(parts, k):
    broken = k in WRECKED
    skin = 'Shell_burnt' if broken else 'Shell'
    a = np.linspace(-1, 1, ACROSS)
    end = way_of(694 if broken else 790)
    ways = np.linspace(0, end, 110)
    lip = ragged(5 + k, ACROSS, 0, 16) if broken else np.zeros(ACROSS)
    w = ways[:, None] - lip[None] * np.linspace(0, 1, 110)[:, None] ** 6
    aa = np.broadcast_to(a, w.shape)
    uv = np.stack([(aa + 1) / 2, w / LENGTH], -1)
    parts.add(skin, *sheet(place(*shell_at(w, aa), k), uv))
    if broken:  # what still burns inside the torn end
        b = np.linspace(-1, 1, 81)
        for seed, grow, low, high in ((11, .93, 730, 792), (17, .72, 742, 806), (23, .42, 720, 780)):
            tip = way_of(690) + ragged(seed + k, 81, low - 690, high - 690)
            w2 = way_of(672) + (tip - way_of(672))[None] * np.linspace(0, 1, 26)[:, None]
            bb = np.broadcast_to(b, w2.shape)
            x, r, s = shell_at(np.minimum(w2, LENGTH), bb, grow)
            s = s + np.maximum(w2 - LENGTH, 0)
            parts.add('Ember', *sheet(place(x, r, s, k), np.stack([bb * .5 + seed * .1, w2 / 120], -1)))
        for i in range(3):  # and the floor of it
            tip = ragged(31 + k + 7 * i, 30, 735, 795)
            x = np.linspace(-34, 34, 30)
            ss = 680 + (tip - 680)[None] * np.linspace(0, 1, 12)[:, None]
            parts.add('Ember', *sheet(place(np.broadcast_to(x, ss.shape), 199. + 17 * i, ss, k), np.stack([np.broadcast_to(x, ss.shape) / 90 + i * .3, ss / 120], -1)))
    else:  # the end: a rim, and a recess with machinery
        x, r, s = shell_at(np.full(ACROSS, LENGTH), a)
        ring = lambda f, d: place(x * f, 222 + (r - 222) * f, s + d, k)
        parts.add('Plates', *sheet(np.stack([ring(1, 0), ring(.86, 0), ring(.86, -22)]), np.stack([np.stack([x / 200 + f, r / 200], -1) for f in (0, .05, .15)])))
        parts.add('Works', *sheet(np.stack([ring(.86, -22), ring(.01, -22)]), np.stack([np.stack([x * f / 120, r * f / 120], -1) for f in (.86, .01)])))
    # the shell's underside, wall to wall
    p = curve(UNDER, STEPS)
    q = np.minimum(WAY, end)
    line = np.stack([np.interp(q, WAY, p[:, j]) for j in (0, 1)], -1)
    half = np.interp(q, [0, 90], [33, HALF])
    g = np.stack([place(half * f, line[:, 0], line[:, 1], k) for f in (-1, 1)], 1)
    parts.add('Plates', *sheet(g, np.stack([np.stack([f * half / 200, q / 200], -1) for f in (-1, 1)], 1)))
    # the vault below it: walls full of machinery, and a stepped keel
    e, i = curve(EDGE, 70), curve(UNDER[:10], 70)
    wide = 31.
    for side in (-1, 1):
        g = np.stack([place(np.full(70, wide * side), i[:, 0] + (e[:, 0] - i[:, 0]) * t, i[:, 1] + (e[:, 1] - i[:, 1]) * t, k) for t in (0, .5, 1)], 1)
        t = np.linspace(0, 3.4, 70)
        parts.add('Works', *sheet(g, np.stack([np.stack([t, np.full(70, v * .8)], -1) for v in (0, .5, 1)], 1)))
    keel = curve(KEEL, 70)
    n = 8
    for side in (-1, 1):
        rows, uv = [], []
        t = np.linspace(0, 3, 70)
        for j in range(n):
            c = e + (keel - e) * j / n
            for x in (1 - j / n, 1 - (j + 1) / n):
                rows.append(place(np.full(70, wide * x * side), c[:, 0], c[:, 1], k))
                uv.append(np.stack([t, np.full(70, (len(rows)) * .035)], -1))
        parts.add('Lining', *sheet(np.stack(rows, 1), np.stack(uv, 1)))
    # the vane that ties the arm to the axis
    top, low = curve(VANE_TOP, 40), curve(VANE_LOW, 40)
    half = np.interp((top[:, 0] + low[:, 0]) / 2, [24, 90, 150, 196], [9, 12, 20, 33])
    along = np.linspace(0, 1.1, 40)
    for side in (-1, 1):
        g = np.stack([place(half * side, top[:, 0] + (low[:, 0] - top[:, 0]) * t, top[:, 1] + (low[:, 1] - top[:, 1]) * t, k) for t in np.linspace(0, 1, 5)], 1)
        parts.add('Lining', *sheet(g, np.stack([np.stack([along, np.full(40, t * .4)], -1) for t in np.linspace(0, 1, 5)], 1)))
    for line in (top, low):
        parts.add('Plates', *sheet(np.stack([place(half * f, line[:, 0], line[:, 1], k) for f in (-1, 1)], 1), np.stack([np.stack([along, np.full(40, f * .06)], -1) for f in (-1, 1)], 1)))
    machinery(parts, k)


def machinery(parts, k):  # frames, tanks and the two long ribbed spines on each flank of an arm
    rng = np.random.default_rng(40)  # the same on every arm
    up, down = curve(UNDER[:9], 200), curve(EDGE[:9], 200)
    for side in (-1, 1):
        def put(material, t, d0, d1, x0, x1, long, taper=0.):  # t along the vault, d from the shell (0) to its edge (1)
            i = int(t * 199)
            a, b = up[i], down[i]
            r0, r1 = sorted((a[0] + (b[0] - a[0]) * d0, a[0] + (b[0] - a[0]) * d1))
            s = a[1] + (b[1] - a[1]) * (d0 + d1) / 2
            x = sorted((x0 * side, x1 * side))
            parts.add(material, block(x[0], x[1], r0, max(r1, r0 + 4), s - long / 2, s + long / 2, k, taper), scale=130.)
        for t in np.linspace(.06, .72, 17):  # rungs
            put('Dark', t, .02, .98, 31, 31 + 25 * (1 - t) + 6, 5)
        for d in (.12, .5, .86):  # rails, in short straight pieces
            for t in np.linspace(.03, .74, 26):
                put('Dark', t, d - .04, d + .04, 38 + 20 * (1 - t), 45 + 20 * (1 - t), 26)
        for _ in range(95):
            t = rng.uniform(.03, .7) ** 1.1
            d = rng.uniform(.05, .8)
            put('Works' if rng.random() < .75 else 'Pale', t, d, d + rng.uniform(.06, .3), 30, 34 + rng.uniform(4, 30) * (1 - .8 * t), rng.uniform(5, 26), rng.uniform(0, 1.5))
        # the spines: two rows of ribs, of which one runs on to a point
        for x, first, last, wide in ((49, 318, 470, 6.5), (37.5, 300, 628, 8.5)):
            s = np.arange(first, last, 7.6)
            for n, at in enumerate(s):
                f = 1 - .78 * max((at - 430) / (last - 430), 0) if last > 500 else 1 - .3 * n / len(s)
                r = np.interp(at, [300, 360, 450, 560, 630], [186, 197, 202, 205, 209])
                c = x + (4.5 if at > 540 else 0) * min((at - 540) / 40, 1)
                b = sorted(((c - wide * f) * side, (c + wide * f) * side))
                parts.add('Pale', block(b[0], b[1], r - 9 * f, r + 9 * f, at, at + 2.2, k), scale=100.)
                b = sorted(((c - wide * f * .72) * side, (c + wide * f * .72) * side))
                parts.add('Dark', block(b[0], b[1], r - 6.5 * f, r + 6.5 * f, at + 2.2, at + 7.6, k), scale=100.)


# ---- the axis, the ring with its drums, the reactor -------------------------------------------------------------------

def turned(points, steps=48):  # a body turned about the axis from (r, s)
    p = np.array(points, float)
    way = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    tri, uv = lathe(np.stack([p[:, 0], MIDDLE - p[:, 1]], 1), steps, way / 300)
    turn = max(np.round(p[:, 0].max() * 2 * np.pi / 300), 1) / 4
    return tri, uv * [turn, 1]


def hub(parts):
    for k in range(4):
        parts.add('Works', block(-62, 62, 0, 62, 112, 134, k), scale=130.)
        parts.add('Plates', block(-64, 64, 56, 64, 105, 114, k))
        parts.add('Plates', block(-64, 64, 56, 64, 131, 138, k))
        for x in (-60, -30, 0, 30, 60):
            parts.add('Dark', block(x - 3, x + 3, 60, 65, 113, 132, k))
        parts.add('Plates', block(-13, 13, 74, 97, 108, 150, k, 1.5))
        parts.add('Dark', block(-8, 8, 79, 92, 104, 108, k))
        parts.add('Works', block(-26, 26, 34, 66, 140, 292, k, 4), scale=130.)
    tri, uv = turned([(0, 112), (52, 112), (55, 122), (60, 140), (63, 150), (63, 226), (55, 240), (55, 296), (44, 318), (40, 368), (28, 384)])
    parts.add('Works', tri, uv * 2.4)
    for s in (156, 178, 200, 222, 252, 270, 290):
        r = 65 if s < 230 else 57.5
        parts.add('Pale', *turned([(r - 4, s - 2), (r, s - 2), (r, s + 2), (r - 4, s + 2)]))


def ring(parts):
    def bend(a, b, c, d, n=22):
        t = np.linspace(0, 1, n)[:, None]
        return (1 - t) ** 3 * a + 3 * (1 - t) ** 2 * t * b + 3 * (1 - t) * t ** 2 * c + t ** 3 * d
    q = bend(*np.array([(39, 190), (33, 84), (84, 33), (190, 39)], float))
    turn = lambda p, k: np.stack([p[:, 0] * np.cos(np.pi / 2 * k) + p[:, 1] * np.sin(np.pi / 2 * k), p[:, 1] * np.cos(np.pi / 2 * k) - p[:, 0] * np.sin(np.pi / 2 * k)], 1)
    for k in range(4):
        p = turn(q, k)
        way = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
        level = lambda f, s: np.stack([p[:, 0] * f, np.full(len(p), MIDDLE - s), p[:, 1] * f], 1)
        rows = [(.97, 1137), (1, 1140), (1, 1168), (.985, 1170), (.985, 1229), (1, 1231), (1, 1259), (.97, 1262)]
        parts.add('Plates', *sheet(np.stack([level(*r) for r in rows]), np.stack([np.stack([way / 400, np.full(len(p), r[1] / 400)], 1) for r in rows])))
        r = np.concatenate([p * .97, turn(q[:1], k + 1) * .97])
        for s in (1137, 1262):
            tri = np.stack([np.zeros((len(r) - 1, 2)), r[:-1], r[1:]], 1)
            flat = np.stack([tri[..., 0], np.full(tri.shape[:2], MIDDLE - s), tri[..., 1]], -1)
            parts.add('Plates', flat, tri / 400)
            parts.add('Dark', block(-20, 20, 70, 74, min(s, s + 2 * np.sign(s - 1200)), max(s, s + 2 * np.sign(s - 1200)), k))
        drum(parts, k)


def drum(parts, k):  # half round outside, flat inside, slightly leaning in towards the reactor
    a = np.linspace(-1, 1, 33) * np.pi / 2
    broken = k in WRECKED
    top = 1090 if broken else 1055

    def at(s, grow=0., b=a):
        f = (s - 1055) / 303
        inner, outer, half = 185 - 11 * f, 247 - 30 * f, 41 - 10 * f
        return place((half + grow) * np.sin(b), inner + (outer + grow - inner) * np.cos(b) ** .85, s, k)

    s = np.linspace(top, 1358, 12)
    u = np.broadcast_to(a / np.pi * .45, (12, 33))
    parts.add('Plates', *sheet(np.stack([at(v) for v in s]), np.stack([u, np.broadcast_to(s[:, None] / 400, u.shape)], -1)))
    for v, way in ((top, 1), (1358, -1)):
        e = at(v)
        rim = e.mean(0) + (e - e.mean(0)) * .82
        deep = rim + [0, -7 * way, 0]
        mid = np.broadcast_to(deep.mean(0), deep.shape)
        g = np.stack([e, rim, deep, mid])
        parts.add('Plates', *sheet(g, np.stack([g[..., 0], g[..., 2]], -1) / 400))
    i = np.stack([at(v)[[0, -1]] for v in s])
    parts.add('Plates', *sheet(i, np.stack([np.stack([[0, .2]] * 12).reshape(12, 2), np.stack([s / 400] * 2, 1)], -1)))
    if not broken:
        parts.add('Works', block(-24, 24, 180, 184.5, 1064, 1128, k), scale=130.)
    parts.add('Works', block(-18, 18, 172, 178, 1276, 1340, k), scale=130.)
    for v in np.linspace(1068, 1346, 12):  # ribs
        if v < top + 4:
            continue
        parts.add('Rib', *sheet(np.stack([at(v - 2.4, 0), at(v - 1.8, 3.6), at(v + 1.8, 3.6), at(v + 2.4, 0)]), np.stack([np.stack([a, a * 0 + j * .1], 1) for j in range(4)])))
    if broken:
        b = np.linspace(-1, 1, 61) * np.pi / 2
        for seed, grow, low, high in ((51, -4, 1040, 1074), (57, -15, 1028, 1066), (63, -26, 1034, 1070)):
            tip = ragged(seed + k, 61, low, high)
            rows = []
            for t in np.linspace(0, 1, 14):
                line = 1100 + (tip - 1100) * t
                g = np.stack([at(v, grow, b[j:j + 1])[0] for j, v in enumerate(line)])
                rows.append(g)
            parts.add('Ember', *sheet(np.stack(rows), np.stack([np.stack([b * .3 + seed * .1, np.full(61, t * .6)], 1) for t in np.linspace(0, 1, 14)])))
        for j in range(2):
            x = np.linspace(-34, 34, 24)
            tip = ragged(71 + k + 5 * j, 24, 1036, 1076)
            ss = 1100 + (tip - 1100)[None] * np.linspace(0, 1, 8)[:, None]
            parts.add('Ember', *sheet(place(np.broadcast_to(x, ss.shape), 190. + 16 * j, ss, k), np.stack([np.broadcast_to(x, ss.shape) / 90, ss / 120], -1)))


CENTRE, BOWL = 1742.0, 130.0  # the reactor's bowl: its middle and radius
SLOT, SLOT_TOP = 38.0, 1645.0  # half a slot's width, and where the slots begin


def reactor(parts):
    first = np.arccos((CENTRE - SLOT_TOP) / BOWL)
    last = np.arccos((CENTRE - 1727) / BOWL)

    def at(t, a, r):
        return np.stack(np.broadcast_arrays(r * np.sin(t) * np.sin(a), MIDDLE - CENTRE + r * np.cos(t), r * np.sin(t) * np.cos(a)), -1)

    round_ = np.linspace(0, 2 * np.pi, 97)
    thin = BOWL - 7
    for r, skin in ((BOWL, 'Bowl'), (thin, 'Glowing')):
        t = np.linspace(.2, first, 10)
        g = at(t[:, None], round_[None], r)
        parts.add(skin, *sheet(g, np.stack(np.broadcast_arrays(round_[None] * .6, t[:, None] * .5), -1)))
    for k in range(4):
        t = np.linspace(first, last, 18)
        lo = np.arcsin(SLOT / (BOWL * np.sin(t)))
        v = np.linspace(0, 1, 19)
        a = lo[:, None] + (np.pi / 2 - 2 * lo[:, None]) * v[None] + k * np.pi / 2
        for r, skin in ((BOWL, 'Bowl'), (thin, 'Glowing')):
            parts.add(skin, *sheet(at(t[:, None], a, r), np.stack([a * .6, np.broadcast_to(t[:, None] * .5, a.shape)], -1)))
        for j in (0, -1):  # the petal's sides and its lower edge
            parts.add('Plates', *sheet(np.stack([at(t, a[:, j], r) for r in (BOWL, thin)], 1), np.stack([np.stack([t, t * 0 + f], 1) for f in (0, .02)], 1)))
        parts.add('Rib', *sheet(np.stack([at(t[-1:], a[-1], r) for r in (BOWL, thin)], 1), np.stack([np.stack([v, v * 0 + f], 1) for f in (0, .02)], 1)))
        c = np.linspace(-lo[0], lo[0], 9) + k * np.pi / 2
        parts.add('Plates', *sheet(np.stack([at(first, c, r) for r in (BOWL, thin)], 1), np.stack([np.stack([c, c * 0 + f], 1) for f in (0, .02)], 1)))
    parts.add('Plates', *turned([(20, 1596), (30, 1597), (42, 1603), (44, 1610), (44, 1622), (36, 1626)]))
    parts.add('Works', *turned([(30, 1618), (41, 1640), (41, 1668), (33, 1676), (30, 1730), (36, 1734), (36, 1746), (27, 1750), (0, 1750)]))


def axis(parts):
    parts.add('Rod', *turned([(28, 380), (28, 684)], 40))
    parts.add('Rod', *turned([(28, 696), (28, 1128)], 40))
    parts.add('Plates', *turned([(27, 676), (32, 678), (32, 701), (27, 703)], 40))
    parts.add('Pale', *turned([(27, 1122), (33, 1124), (33, 1130), (40, 1134), (40, 1138)], 40))
    parts.add('Works', *turned([(40, 1261), (37, 1264), (37, 1352), (31, 1360), (24, 1361)], 40))
    for s in (1276, 1298, 1320, 1342):
        parts.add('Pale', *turned([(36, s - 2), (39, s - 2), (39, s + 2), (36, s + 2)], 40))
    parts.add('Rod', *turned([(24, 1360), (21, 1600)], 40))


# ---- the paint --------------------------------------------------------------------------------------------------------

def paint_shell(burnt):  # u round the shell, v along the arm
    w, h = 1024, 4096
    p = Paint(w, h, (122, 134, 110), 12, False)
    X, Y = w / 118, h / LENGTH  # points in a metre
    p.plates(0, w, 0, h, (20 * X, 46 * X), (16 * Y, 34 * Y), .055, .84, 2)
    p.plates(0, w, 0, h, (6 * X, 18 * X), (5 * Y, 14 * Y), .035, .88)
    p.ribs(0, w, 0, h, 500, .75, 3)
    p.windows(.12 * w, .88 * w, 40 * Y, h - 90 * Y, (2.9 * X, 7.4 * Y), (.9 * X, 1.3 * Y), home=.055, crowd=.22, dim=.35)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    mx, my = xx / X, yy / Y
    for i, at in enumerate(np.arange(58, LENGTH - 95, 46)):  # the round fields, in two rows
        cx = 118 * (.265 if i % 2 else .735)
        j0, j1 = int((at - 34) * Y), int((at + 34) * Y)
        part = np.s_[j0:j1]
        d = np.hypot(mx[part] - cx, my[part] - at)
        disc = np.clip((21.5 - d) * 3, 0, 1)[..., None]
        lines = (.62 + .55 * ((my[part] % 4.2) < 1.4))[..., None]
        p.base[part] = p.base[part] * (1 - disc) + np.array([50, 53, 45], np.float32) * lines * disc
        p.glow[part] *= 1 - disc
        p.high[part] = np.where(disc[..., 0] > .5, -4, p.high[part])
        rim = np.clip(1.2 - np.abs(np.hypot(mx[part] - cx - 3, my[part] - at - 4) - 24.5) * 1.6, 0, 1)[..., None] * .75
        p.base[part] = p.base[part] * (1 - rim) + np.array([168, 150, 74], np.float32) * rim
    a = way_of(732) * Y
    p.box(0, w, a, a + 8 * Y, colour=(92, 84, 150), high=1)
    p.box(0, w, a + 11 * Y, a + 12.5 * Y, colour=(92, 84, 150))
    p.box(0, w, h - 16 * Y, h, tone=.8)
    p.weather(.05, .05)
    if burnt:
        n = nd.gaussian_filter(p.rng.normal(0, 1, (h // 8, w // 8)), 5)
        n = nd.zoom(n / n.std(), 8, order=1)
        hot = np.clip((my - way_of(560) + n * 12) / 135, 0, 1)
        hot[my > way_of(694)] = 1
        char = np.clip((my - way_of(684) + n * 7) / 14, 0, 1)
        p.base *= (1 - .45 * hot)[..., None]
        p.base *= (1 - .75 * char)[..., None]
        p.glow *= (1 - hot)[..., None]
        fine = nd.gaussian_filter(p.rng.normal(0, 1, (h // 2, w // 2)), 2.2)
        fine = nd.zoom(fine / fine.std(), 2, order=1)
        crack = np.clip(1 - np.abs(fine) * 5, 0, 1) * char
        for c, (soft, hard) in enumerate(((190, 220), (74, 84), (20, 14))):
            p.glow[..., c] += soft * hot ** 1.7 * (.75 + .25 * np.clip(fine * .5 + .5, 0, 1)) * (1 - .8 * char) + hard * crack
    return p


def paint_works():  # dark machinery, 130 m wide
    p = Paint(1024, 1024, (74, 76, 76), 21)
    p.plates(0, 1024, 0, 1024, (30, 130), (24, 90), .22, .5, 3)
    for _ in range(420):
        x, y, a, b = p.rng.uniform(0, 1024), p.rng.uniform(0, 1024), p.rng.uniform(6, 70), p.rng.uniform(4, 40)
        p.box(x, x + a, y, y + b, tone=p.rng.uniform(.55, 1.6), high=p.rng.uniform(-6, 8))
    for _ in range(40):  # pipes
        y, x, b = p.rng.uniform(0, 1024), p.rng.uniform(0, 1024), p.rng.uniform(200, 800)
        for j, tone in enumerate((.6, 1.1, 1.5, 1.1, .6)):
            p.box(x, x + b, y + j * 2, y + j * 2 + 2, colour=np.array([96, 97, 95]) * tone, high=(2, 6, 8, 6, 2)[j])
    p.windows(0, 1024, 0, 1024, (17, 26), (5, 5), home=.045, dim=.4)
    p.weather(.08, .06)
    return p


def paint_plates(colour, seed, wide=1., cabins=.02):  # 400 m wide
    p = Paint(2048, 2048, colour, seed)
    p.plates(0, 2048, 0, 2048, (90 * wide, 260 * wide), (70, 170), .055, .85, 3)
    p.plates(0, 2048, 0, 2048, (26 * wide, 90 * wide), (22, 70), .04, .88, 2)
    p.ribs(0, 2048, 0, 2048, 700, .75, 3)
    if cabins:
        p.windows(0, 2048, 0, 2048, (15, 40), (5, 7), home=cabins, crowd=.2, dim=.35)
    p.weather(.05, .05)
    return p


def paint_ember():  # 120 m along: glowing ribs and plates between darker, burnt ones
    p = Paint(1024, 1024, (40, 24, 16), 33)
    n = sum(nd.gaussian_filter(p.rng.normal(0, 1, (1024, 1024)), s, mode='wrap') * s for s in (4, 11, 34))
    n = (n - n.min()) / (n.max() - n.min())
    heat = np.clip(.62 + .85 * (n - .42), .12, 1.1)
    for step, tone, thick in ((64, .80, 3), (256, .55, 6)):
        for x in range(0, 1024, step):
            heat[:, x:x + thick] *= tone
        for y in range(0, 1024, step * 2):
            heat[y:y + thick] *= tone
    p.glow[..., 0] = np.clip(heat * 255, 0, 255)
    p.glow[..., 1] = np.clip(heat ** 1.4 * 118, 0, 160)
    p.glow[..., 2] = np.clip(heat ** 2.4 * 34, 0, 60)
    p.high[:] = n * 14
    return p


def station(out):
    m = Model()
    skin = {'Shell': m.painted('Shell', paint_shell(False), 'Windows_Shell'), 'Shell_burnt': m.painted('Shell_burnt', paint_shell(True), 'Windows_Burnt'),
            'Works': m.painted('Works', paint_works(), 'Windows_Works'), 'Plates': m.painted('Plates', paint_plates((142, 140, 122), 3), 'Windows_Plates'),
            'Lining': m.painted('Lining', paint_plates((138, 118, 98), 5, 1, 0), 'Windows_Lining'), 'Rod': m.painted('Rod', paint_plates((112, 112, 98), 8, .7, .012), 'Windows_Rod'),
            'Bowl': m.painted('Bowl', paint_plates((112, 126, 104), 9, .8, 0), 'Windows_Bowl'), 'Ember': m.painted('Ember', paint_ember(), 'Ember'),
            'Glowing': m.plain('Glowing', (.34, .30, .24), (.10, .035, .008), 'Reactor'),
            'Dark': m.plain('Dark', (.055, .058, .058)), 'Pale': m.plain('Pale', (.33, .33, .30)), 'Rib': m.plain('Rib', (.62, .62, .55), (.05, .05, .042), 'Ribs')}
    for material in m.materials:
        material['doubleSided'] = True
    parts = Parts()
    hub(parts)
    axis(parts)
    ring(parts)
    reactor(parts)
    for k in range(4):
        arm(parts, k)
    m.mesh('Station', parts.list(skin))
    m.save(out, 'Mertens-Station', 'Made for OpenAFU', 'build_mertens.py')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit('python build_mertens.py <out.glb>')
    station(sys.argv[1])
