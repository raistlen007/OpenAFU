# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the Klingon Vor'cha-class cruiser of the viewscreen (vwklingn.spr) from scratch. Needs numpy, scipy and Pillow.
#
#   python build_vorcha.py <out cinematic.glb>
#
# Metres: x to port, y up, z to the bow. The proportions were measured from the marks that the game's own picture shows
# on both sides of the ship. Port is made, and starboard is its mirror image.
import sys
import numpy as np
from scipy import ndimage as nd
from scipy.spatial import ConvexHull
from build_spacedock import Model, Paint, lathe
from build_mertens import Parts, box_map
from build_relay import box

rng = np.random.default_rng(1991)
half = Parts()   # is mirrored
whole = Parts()  # stands on the middle line


def convex(points):
    p = np.asarray(points, float)
    h = ConvexHull(p, qhull_options='QJ')
    tri, mid = p[h.simplices], p[h.vertices].mean(0)
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    turn = (n * (tri.mean(1) - mid)).sum(1) < 0
    tri[turn] = tri[turn, ::-1]
    return tri[np.linalg.norm(n, axis=1) > 1e-5]


def both(points):  # with the mirrored points: for bodies on the middle line
    p = np.asarray(points, float)
    return np.concatenate([p, p * [-1, 1, 1]])


def chain(parts, skin, stations):  # convex pieces from station to station
    for a, b in zip(stations[:-1], stations[1:]):
        parts.add(skin, convex(np.concatenate([a, b])))


class Side:  # a four-cornered face: a (left low), b (right low), c (right high), d (left high), seen from outside
    def __init__(self, a, b, c, d):
        self.q = np.array([a, b, c, d], float)
        n = np.cross(self.q[1] - self.q[0], self.q[3] - self.q[0]) + np.cross(self.q[2] - self.q[1], self.q[3] - self.q[2])
        self.n = n / np.linalg.norm(n)
        self.w = (np.linalg.norm(self.q[1] - self.q[0]) + np.linalg.norm(self.q[2] - self.q[3])) / 2
        self.h = (np.linalg.norm(self.q[3] - self.q[0]) + np.linalg.norm(self.q[2] - self.q[1])) / 2

    def at(self, u, v, up=0.):
        a, b, c, d = self.q
        return a * (1 - u) * (1 - v) + b * u * (1 - v) + c * u * v + d * (1 - u) * v + self.n * up

    def plate(self, parts, skin, u0, u1, v0, v1, up, low=-.25, taper=.12):  # a raised piece with sloping edges
        du, dv = min(taper / self.w, (u1 - u0) * .3), min(taper / self.h, (v1 - v0) * .3)
        lo = [self.at(u, v, low) for u, v in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))]
        hi = [self.at(u, v, up) for u, v in ((u0 + du, v0 + dv), (u1 - du, v0 + dv), (u1 - du, v1 - dv), (u0 + du, v1 - dv))]
        parts.add(skin, convex(lo + hi))

    def plates(self, parts, wide, tall, up=(.10, .45), gap=.10, gone=.08, skins=('Hull', 'Hull', 'Hull_b'), edge=0.):  # rows of uneven plates
        wide, tall, up = np.array(wide) * 1.75, np.array(tall) * 1.55, np.array(up) * .62
        v = edge / self.h
        while v < 1 - 1e-3 - edge / self.h:
            h = min(rng.uniform(*tall) / self.h, 1 - edge / self.h - v)
            u = edge / self.w
            while u < 1 - 1e-3 - edge / self.w:
                w = min(rng.uniform(*wide) / self.w, 1 - edge / self.w - u)
                if rng.random() > gone and w * self.w > .5 and h * self.h > .4:
                    self.plate(parts, skins[rng.integers(len(skins))], u + gap / self.w / 2, u + w - gap / self.w / 2, v + gap / self.h / 2, v + h - gap / self.h / 2, rng.uniform(*up))
                u += w
            v += h

    def works(self, parts, count, size=(.5, 2.5), up=(.3, 1.3), u=(0, 1), v=(0, 1), skins=('Works', 'Hull', 'Hull_b')):  # machinery
        for _ in range(count):
            w, h = rng.uniform(*size, 2) * rng.choice([.4, .8, 1.3], 2)
            w, h = min(w / self.w, u[1] - u[0]), min(h / self.h, v[1] - v[0])
            a, b = rng.uniform(u[0], u[1] - w), rng.uniform(v[0], v[1] - h)
            self.plate(parts, skins[rng.integers(len(skins))], a, a + w, b, b + h, rng.uniform(*up), taper=.08)

    def ribs(self, parts, count, wide, up, skin='Hull', v=(0, 1), u=(0, 1)):
        for k in range(count):
            m = u[0] + (u[1] - u[0]) * (k + .5) / count
            self.plate(parts, skin, m - wide / self.w / 2, m + wide / self.w / 2, v[0], v[1], up)

    def windows(self, parts, spots, size=(.75, .45), skin='Window', up=.30):  # up: clear of a dark plate under them (.12)
        for u, v in spots:
            self.plate(parts, skin, u - size[0] / self.w / 2, u + size[0] / self.w / 2, v - size[1] / self.h / 2, v + size[1] / self.h / 2, up, taper=.02)


# ---- the bow: a head with two prongs, guns, and the yellow deflector between them ------------------------------------

def head():
    # by station: inner top, ridge, widest place of the side, lower edge, inner bottom (x, y)
    rows = [(124, (0, 13), (18, 10), (33, 1), (27, -9), (0, -9)), (138, (0, 12), (25, 9.5), (39, -1), (32, -12), (0, -13)),
            (155, (0, 9), (32, 8.6), (40.8, -4.4), (34, -16), (0, -17)), (168, (0, 4), (30, 5.6), (40.2, -8), (34, -18.5), (0, -20)),
            (180, (0, -2), (27.8, 2.8), (38.6, -11), (33, -20.5), (0, -23))]
    front = [(180, (10, -1.4), (27.8, 2.8), (38.6, -11), (33, -20.5), (10, -21)), (197, (11.5, -5), (25, -1.4), (35, -13.8), (31, -22), (12, -22.5)),
             (217, (13.8, -8.5), (22, -5.8), (30.2, -16.5), (27, -22), (15, -22.5))]
    three = lambda row: np.array([(x, y, row[0]) for x, y in row[1:]])
    chain(half, 'Hull', [three(r) for r in rows])
    chain(half, 'Hull', [three(r) for r in front])
    whole.add('Dark', box((-10.4, -20, 176), (10.4, -3, 181.5), .4))
    for a, b in list(zip(rows[:-1], rows[1:])) + list(zip(front[:-1], front[1:])):
        a, b = three(a), three(b)
        side = Side(a[2], b[2], b[1], a[1]) if np.cross(b[2] - a[2], a[1] - a[2])[0] > 0 else Side(b[2], a[2], a[1], b[1])
        side.plates(half, (3, 9), (3.4, 6.5), (.10, .40), skins=('Hull', 'Hull', 'Hull_b'))
        side.works(half, 7, (.8, 2.4), (.4, .9), v=(.05, .45))
        for w in rng.random(3):  # dark slots with red in them
            side.plate(half, 'Dark', w * .85, w * .85 + 2.6 / side.w, .50, .50 + .8 / side.h, .5)
        low = Side(b[2], a[2], a[3], b[3])
        low = low if low.n[1] < 0 else Side(a[2], b[2], b[3], a[3])
        low.works(half, 26, (1.2, 4.5), (.4, 1.7))
    # the top: three fields of plates with dark gutters between, and a bright rail along the ridge
    path = [three(r) for r in rows[1:]] + [three(r) for r in front[1:]]
    for a, b in zip(path[:-1], path[1:]):
        inner = lambda p: p[0] if p[0][0] > 1 else p[0] + (p[1] - p[0]) * .36
        q = Side(inner(b), b[1], a[1], inner(a))
        q = q if q.n[1] > 0 else Side(b[1], inner(b), inner(a), a[1])
        q.plates(half, (4, 9), (4, 8), (.12, .5), gap=.55, skins=('Hull', 'Hull_b', 'Hull_c'))
        q.ribs(half, 2, .30, .75, 'Pale', v=(.08, .92), u=(.1, .8))
        r = np.array([a[1], b[1]])
        half.add('Pale', convex(np.concatenate([r + d for d in ((-.9, .2, 0), (.5, .1, 0), (-.7, .85, 0), (.1, .85, 0))])))
    # inner walls, with machinery
    a, b = three(front[0]), three(front[-1])
    Side(a[4], b[4], b[0], a[0]).works(half, 46, (1, 4), (.3, 1.3))
    # the guns: a block and two barrels on each prong
    half.add('Works', box((14.4, -20.5, 214), (26.4, -8.2, 223), .7))
    for x, l in ((17.2, 243), (23.8, 238)):
        half.add('Hull', box((x - 2.1, -16.2, 220), (x + 2.1, -8.8, 231), .6))
        half.add('Hull_b', box((x - 1.4, -15, 230), (x + 1.4, -10.6, l - 3), .4))
        half.add('Hull', box((x - 1.9, -15.8, l - 7), (x - .6, -9.8, l), .3))
        half.add('Hull', box((x + .6, -15.8, l - 7), (x + 1.9, -9.8, l), .3))
        half.add('Dark', box((x - .6, -14.4, l - 6), (x + .6, -11, l - 1), .1))
    s = Side((14.4, -20.5, 223), (26.4, -20.5, 223), (26.4, -8.2, 223), (14.4, -8.2, 223))
    s.works(half, 18, (.6, 2), (.4, 2))
    # the step under the bridge, what lies in the gap, and the yellow lamp
    whole.add('Hull', convex(both([(10.5, -.6, 181), (10.5, -5.4, 184), (11, 3, 168), (11, -6, 168)])))
    s = Side((-10.3, -5.2, 184.05), (10.3, -5.2, 184.05), (10.3, -.8, 181.15), (-10.3, -.8, 181.15))
    s.plates(whole, (3, 6), (2, 2.4), (.1, .4), gap=.4)
    s = Side((-10, -19, 181.6), (10, -19, 181.6), (10, -6, 181.6), (-10, -6, 181.6))
    s.works(whole, 34, (1, 5), (.4, 3), skins=('Works', 'Works', 'Hull_c'))
    whole.add('Hull_c', box((-10.8, -24, 166), (10.8, -21.4, 189), .5))
    whole.add('Deflector', convex(both([(10.2, -21.4, 189.4), (9.0, -23.6, 190), (10.2, -18.6, 187), (9.4, -18.2, 183), (8, -23.6, 184)])))
    # the bridge, with three windows
    whole.add('Hull', convex(both([(8.4, 12.4, 177), (9.4, 14.4, 171), (9.8, 15.6, 142), (12.5, 5.2, 180), (16.5, 4.6, 170), (17.5, 7, 138), (13.6, 9.6, 171)])))
    f = Side((-11, 5.6, 179.7), (11, 5.6, 179.7), (8.2, 12, 177.1), (-8.2, 12, 177.1))
    f.plate(whole, 'Dark', .04, .96, .10, .86, .12)
    f.windows(whole, ((.29, .52), (.50, .52), (.73, .52)), (2.1, 1.5))
    t = Side((-8.6, 14.5, 170.6), (8.6, 14.5, 170.6), (9.2, 15.7, 142.5), (-9.2, 15.7, 142.5))
    t.plate(whole, 'Hull_b', .02, .98, .02, .10, .5)
    t.plate(whole, 'Dark', .10, .38, .14, .27, .2)
    t.plate(whole, 'Dark', .48, .92, .14, .27, .2)
    t.plates(whole, (3, 6), (4, 7), (.2, .6), gap=.4, edge=0.4)
    for u in (.14, .2, .56, .8):
        t.plate(whole, 'Pale', u, u + .05, .15, .24, .5)
    # the two lamps at the ridge's corners
    lamp = lathe([(1.15 * np.cos(a), 1.15 * np.sin(a)) for a in np.radians(np.linspace(90, -40, 8))], 16)[0] + [32.2, 9.6, 156]
    whole.add('NavLight_Red', lamp)
    whole.add('NavLight_Amber', lamp[:, ::-1] * [-1, 1, 1])


# ---- the neck and the main hull -------------------------------------------------------------------------------------

def body():
    rows = [(132, (0, 12), (10, 12), (22, 8.4), (17, -8), (0, -8)), (112, (0, 17), (10, 17), (19.5, 14), (16, -8), (0, -8)), (95, (0, 24), (15, 24), (19.5, 20), (12, -2), (0, -4)),
            (60, (0, 26), (31, 26), (33.5, 17), (17, 3), (0, 1)), (30, (0, 26), (36, 26), (46, 16), (25, 7), (0, 4)), (0, (0, 26), (40, 26), (58, 14.5), (36, 8), (0, 5)),
            (-42, (0, 26), (42, 25), (70, 14.5), (44, 7), (0, 3)), (-112, (0, 19), (42, 18), (68, 13), (44, 3), (0, 0)), (-175, (0, 24), (34, 22), (44, 12), (34, 3), (0, 2)),
            (-222, (0, 18), (22, 16), (27, 10), (20, 1), (0, 1))]
    three = lambda row: np.array([(x, y, row[0]) for x, y in row[1:]])
    path = [three(r) for r in rows]
    for a, b in zip(path[:-1], path[1:]):
        whole.add('Hull', convex(np.concatenate([both(a), both(b)])))
    for k, (a, b) in enumerate(zip(path[:-1], path[1:])):
        s = Side(b[3], a[3], a[2], b[2])
        s.plates(half, (6, 14), (4, 9), (.05, .22), gap=.16, gone=.25)
        if k > 6:
            Side(b[2], a[2], a[1], b[1]).plates(half, (5, 11), (4, 8), (.1, .5))
    # the yellow slot over the neck
    whole.add('Hull_c', convex(both([(13.5, 11, 128.5), (13.5, 9, 131), (9, 17.6, 119), (9, 17.8, 112), (14, 11, 112)])))
    s = Side((-12.2, 11.2, 128.8), (12.2, 11.2, 128.8), (8.4, 17.1, 119.9), (-8.4, 17.1, 119.9))
    s.plate(whole, 'Deflector', .05, .95, .12, .90, .5, taper=.5)
    # the well behind the wing roots, full of machinery
    for z in (-60, -84, -104):
        s = Side((22, 20, z), (62, 16, z), (62, 17, z - 20), (22, 21, z - 20))
        s.works(half, 30, (1.5, 6), (.5, 3.5), skins=('Works', 'Works', 'Hull_c'))
    for x in (39, 50):  # two pipes that run down to the front
        half.add('Hull', convex(np.concatenate([np.array([(x, 24.8, -98), (x + 5, 21, -66), (x + 5.4, 17, -62)])[k] + rng.normal(0, .01, (6, 3)) + np.array([(-.6, 0, 0), (.6, 0, 0), (0, .6, 0), (0, -.6, 0), (0, 0, .6), (0, 0, -.6)]) for k in range(2)])))
        half.add('Hull', box((x + 4.4, 15, -67), (x + 5.8, 22, -65.4), .2))


def deck():  # the block with the windows, the small house on it, and the turret behind
    whole.add('Hull_c', convex(both([(33.6, 31.2, 105), (34.6, 30, 104.6), (34.8, 23.6, 105), (37.5, 31.4, 84), (38, 23.6, 84), (37, 31.6, 30), (38, 23.6, 30), (30, 23.6, 106.5), (28, 31.6, 106)])))
    f = Side((-30, 23.7, 106.6), (30, 23.7, 106.6), (28, 31.5, 106.1), (-28, 31.5, 106.1))
    f.plate(whole, 'Hull_c', .0, 1, .90, 1.0, .5)
    f.plate(whole, 'Hull_c', .0, 1, .0, .10, .5)
    f.works(whole, 26, (1, 5), (.05, .2), skins=('Hull_c',))
    row = lambda *s: [((x - 201) / 97, (122.5 - y + (x - 250) * .03) / 11.4) for x, y in s]
    f.windows(whole, row((205.5, 111.5), (210, 109.7), (215.3, 117.6), (225, 112.6), (248.3, 113.6), (251.3, 113.6), (274.5, 114.5), (280, 116.7), (284, 114.7), (284, 121.4), (291.5, 114.6), (295, 114.6), (295.4, 116.7)), (1.35, .8))
    f.windows(whole, row((219, 113), (244.5, 113), (258, 114)), (1.8, 1.5))
    for s in (1, -1):
        w = Side((34.7 * s, 23.6, 105), (38 * s, 23.6, 84), (37.5 * s, 31.4, 84), (34.2 * s, 31, 105)) if s > 0 else Side((-38, 23.6, 84), (-34.7, 23.6, 105), (-34.2, 31, 105), (-37.5, 31.4, 84))
        w.windows(whole, ((.2, .6), (.34, .6), (.7, .35)), (1.3, .8))
    for z0, z1 in ((104.5, 88), (88, 66), (66, 44), (44, 30)):
        t = Side((3, 31.6, z0), (33, 31.4, z0), (36.5, 31.5, z1), (3, 31.6, z1))
        t.plates(half, (4, 10), (4, 9), (.15, .7), gap=.45)
    # the small house, with lit windows in front
    whole.add('Hull', convex(both([(8.6, 37.4, 62), (10.2, 37.0, 44), (6.5, 31, 80), (10.6, 31, 74), (13, 31, 44), (10.2, 34.5, 66)])))
    f = Side((-6.2, 31.3, 79.4), (6.2, 31.3, 79.4), (8.2, 37.1, 62.7), (-8.2, 37.1, 62.7))
    f.plates(whole, (2.5, 5), (3, 5), (.1, .4), gap=.35)
    whole.add('Hull_c', box((-7.4, 30.8, 74), (7.4, 33.6, 83), .5))
    s = Side((-7, 31, 83), (7, 31, 83), (7, 33.4, 83), (-7, 33.4, 83))
    s.windows(whole, ((.46, .5), (.62, .5)), (2.0, 1.2))
    # the turret: a wedge with ribbed sides
    top = [(20.5, 39.6, -32), (24, 40, -66), (17, 38.4, 4), (2.0, 36.6, 26)]
    low = [(29, 29, -4), (31, 28, -66), (22.5, 27.6, 22), (3.0, 27.2, 41)]
    whole.add('Hull', convex(both(top + low)))
    for a, b in ((2, 3), (0, 2), (1, 0)):
        s = Side(np.array(low[b], float), np.array(low[a], float), np.array(top[a], float), np.array(top[b], float))
        n = max(int(s.w / 3.1), 2)
        s.ribs(half, n, 1.7, .40, 'Hull', v=(.03, .90))
        s.plate(half, 'Hull_b', 0, 1, .90, 1.0, .6)
    s = Side((0, 36.6, 25.8), (16.4, 38.4, 4.4), (19.8, 39.6, -31), (0, 39.6, -31))
    s.plates(half, (4, 8), (4, 8), (.15, .6), gap=.6)
    s.ribs(half, 2, .6, 1.0, 'Pale', v=(.1, .55), u=(.2, .8))
    for z in (-34, -44, -54):
        whole.add('Hull_b', box((-20, 39, z - 3), (20, 41, z + 3), .5))


# ---- the crest on its foot ------------------------------------------------------------------------------------------

def crest():
    whole.add('Hull', convex(both([(17.5, 47, -92), (12, 46, -78), (4, 45, -73), (17, 47, -112), (9.5, 30, -80), (4, 29, -75), (10, 30, -112)])))
    f = [np.array(p, float) for p in ((3.2, 29.6, -74.8), (9.5, 30, -80), (13, 46.4, -80), (3.6, 45.4, -73.2))]
    Side(*f).ribs(half, 4, 1.4, .5)
    Side((9.5, 30, -80), (10, 30, -112), (17.3, 47, -110), (12.6, 46.4, -80)).ribs(half, 7, 2.2, .5)
    # sections along the arm: front top, front low, rear top, rear low
    rows = [((0, 54.8, -68), (0, 41, -70.5), (0, 57.6, -106), (0, 45, -110)), ((13, 55.6, -78), (13, 43.4, -80), (11, 58.6, -118), (11, 47, -120)),
            ((23.5, 57.6, -91), (23.5, 46.4, -93), (18, 61.2, -130), (18, 50, -131)), ((31.5, 58, -103.5), (32, 49.4, -104.5), (26, 62.4, -136), (26, 52, -136)),
            ((36, 56, -113), (36.2, 51.6, -113), (32.5, 59.6, -137), (32.5, 53, -137))]
    rows = [np.array(r, float) for r in rows]
    chain(half, 'Hull', rows)
    for a, b, n in zip(rows[:-1], rows[1:], (5, 5, 4, 2)):
        s = Side(a[1], b[1], b[0], a[0])
        s.ribs(half, n, s.w / n * .62, .55, v=(.02, .97))
        t = Side(a[0], b[0], b[2], a[2])
        t.plates(half, (3, 6), (5, 10), (.15, .5), gap=.4)
        Side(b[1], a[1], a[3], b[3]).works(half, 8, (1.5, 4), (.3, .9))
    whole.add('Hull_c', box((-9.4, 55, -128), (9.4, 62.4, -100), .9))
    whole.add('Hull', box((-9.8, 61.6, -127), (9.8, 63, -99.6), .4))
    whole.add('Pale', box((8.2, 55.5, -101), (10, 62.6, -99), .3))
    whole.add('Pale', box((-10, 55.5, -101), (-8.2, 62.6, -99), .3))
    Side((-8, 56, -100), (8, 56, -100), (8, 61.6, -100), (-8, 61.6, -100)).works(whole, 12, (1, 3), (.2, .7), skins=('Works',))


# ---- the wings, the engines and the housings at their roots ----------------------------------------------------------

def wing():
    # front top, front low, rear top, rear low
    rows = [((31, 29.6, 62), (31, 16.6, 62), (31, 28, -40), (31, 12, -42)), ((45, 28.2, 28), (45, 16.4, 30), (46, 28, -42), (46, 12, -44)),
            ((61, 26.6, 2), (59, 14.6, 1), (62, 27.6, -44), (62, 13, -46))]
    rows = [np.array(r, float) for r in rows]
    out = [((61, 26.6, 2), (59, 14.6, 1), (62.5, 29.2, -128), (62, 14.5, -132)), ((80, 24.6, -20), (80, 15, -20), (85, 23.8, -140), (84, 14, -143)),
           ((103, 21.2, -45), (103, 14.2, -45), (103, 18.2, -150), (102, 10.5, -152)), ((127.6, 13.6, -70), (125.6, 9.4, -70), (125, 10.6, -160), (122, 5, -162))]
    out = [np.array(r, float) for r in out]
    end = np.array([(155, -5.8, -58), (150, -10.5, -59), (155, -7, -158), (149, -12.5, -158)], float)
    chain(half, 'Hull', rows)
    chain(half, 'Hull', out + [end])
    for k, (a, b) in enumerate(list(zip(rows[:-1], rows[1:])) + list(zip(out[:-1], out[1:])) + [(out[-1], end)]):
        t = Side(a[0], b[0], b[2], a[2])
        t.plates(half, (6, 13), (7, 16), (.10, .40), gap=.30, gone=.12)
        for _ in range(3 if k > 1 else 1):  # thin dark slots along the ship
            u, v = rng.uniform(.08, .85), rng.uniform(.04, .3)
            t.plate(half, 'Dark', u, u + .9 / t.w, v, v + rng.uniform(5, 10) / t.h, .55)
        for w in range(4 if k > 1 else 0):  # tiles stand up along the back
            u = (w + rng.uniform(.0, .2)) / 4
            t.plate(half, 'Hull_b', u, u + .19, rng.uniform(.62, .75), .99, rng.uniform(.8, 1.9), taper=.5)
        f = Side(a[1], b[1], b[0], a[0])
        if k in (2, 3, 4):  # the front edge: dark, with dull red panels
            f.plate(half, 'Dark', 0, 1, .10, .74, .9, low=-1)
            for u in np.arange(.06, .9, .3):
                f.plate(half, 'Grille', u, u + .26, .18, .66, 1.9)
            f.plate(half, 'Hull', 0, 1, .74, 1.0, 1.6, low=-1)
            f.plate(half, 'Hull', 0, 1, .0, .10, 1.4, low=-1)
        elif k > 4:
            f.plate(half, 'Hull_c', .03, .97, .1, .8, .3)
            f.works(half, 10, (.8, 3), (.2, .8))
        else:
            f.plates(half, (6, 12), (3.5, 7), (.05, .2), gap=.16)
        Side(b[1], a[1], a[3], b[3]).plates(half, (7, 14), (9, 18), (.1, .6), gap=.4, skins=('Hull_c', 'Hull'))
    a, b = out[0], out[1]
    f = Side(a[1], b[1], b[0], a[0])
    f.windows(half, ((.35, .9),), (1.6, .6))
    # strips of light on the elbow's edge
    f = Side(out[2][1], out[3][1], out[3][0], out[2][0])
    f.windows(half, ((.52, .4), (.60, .4)), (1.5, .7))


def engine():
    along, out = np.array([.733, -.680, 0]), np.array([.680, .733, 0])
    mid = np.array([163.2, -15.2, 0])

    def at(s, t, z):
        return mid + along * s + out * t + np.array([0, 0, z])

    def ring(z, a, b, cut=2.6):  # an oblong with its corners cut off
        return np.array([at(s, t, z) for s, t in ((a, b - cut), (a - cut, b), (-a + cut, b), (-a, b - cut), (-a, -b + cut), (-a + cut, -b), (a - cut, -b), (a, -b + cut))])
    chain(half, 'Hull', [ring(-60, 15.2, 5.6) , ring(-74, 14.4, 5.0), ring(-150, 13.0, 4.6), ring(-166, 10, 3.4)])
    chain(half, 'Hull_c', [ring(-47, 14.2, 5.2), ring(-60, 14.8, 6.0)])
    for z0, z1 in ((-60, -90), (-90, -120), (-120, -150)):
        o = Side(at(-11, 5.0, z0), at(11, 5.0, z0), at(11, 4.8, z1), at(-11, 4.8, z1))
        o = o if o.n @ out > 0 else Side(o.q[1], o.q[0], o.q[3], o.q[2])
        o.plates(half, (4, 9), (6, 12), (.2, .9), gap=.35)
        i = Side(at(12, -5.0, z0), at(-12, -5.0, z0), at(-12, -4.8, z1), at(12, -4.8, z1))
        i = i if i.n @ out < 0 else Side(i.q[1], i.q[0], i.q[3], i.q[2])
        i.works(half, 60, (1.5, 7), (.5, 3.0), skins=('Hull', 'Hull_b', 'Hull', 'Works'))
        i.plate(half, 'Bussard_Glow', .14, .20, .1, .9, 1.4)
    # the outer edge runs forward over the lamp like an eyelid
    half.add('Hull', convex([at(s, t, z) for s, t, z in ((-15, 7.0, -58), (15.2, 6.4, -58), (-10, 7.6, -47), (15.6, 6.2, -40), (15.6, 4.6, -40), (-10, 5.8, -47), (-15, 5.4, -58), (15.2, 4.4, -58))]))
    # the red lamp and the red pieces at both ends
    a = np.linspace(0, 2 * np.pi, 41)
    rows = []
    for t in np.radians(np.linspace(0, 90, 13)):
        c = np.cos(t) ** .55
        rows.append(np.array([at(8.9 * c * np.sign(np.cos(q)) * abs(np.cos(q)) ** .72, 5.3 * c * np.sign(np.sin(q)) * abs(np.sin(q)) ** .72, -47.5 + 8.4 * np.sin(t)) for q in a]))
    tri = []
    for p, q in zip(rows[:-1], rows[1:]):
        tri += [np.stack([p[:-1], p[1:], q[1:]], 1), np.stack([p[:-1], q[1:], q[:-1]], 1)]
    tri = np.concatenate(tri)
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    tri = tri[np.linalg.norm(n, axis=1) > 1e-6]
    if np.cross(tri[0, 1] - tri[0, 0], tri[0, 2] - tri[0, 0]) @ (tri[0].mean(0) - at(0, 0, -47)) < 0:
        tri = tri[:, ::-1]
    half.add('Bussard', tri)
    for s0, s1 in ((-14.6, -11.2), (13.0, 17.4)):
        half.add('Bussard_Rim', convex([at(s, t, z) for s in (s0, s1) for t in (-4.8, 4.4) for z in (-56, -41.5 if abs(s) < 13.1 or s == s0 and s0 < 0 else -46)]))
    half.add('Bussard_Rim', convex([at(s, t, z) for s in (-8, 13) for t in (-6.3, -5.4) for z in (-56, -43.5)]))
    half.add('Works', convex([at(s, t, z) for s in (9.6, 13.2) for t in (-4.4, 4.6) for z in (-56, -44)]))


def housing():  # the intakes at the wings' roots: a sloping frame round a grille
    f = np.array([(19.5, 33.6, -101), (31.5, 33.0, -101), (62.5, 18.2, -101), (63, 30.4, -107), (33, 43, -107), (19.5, 42.8, -107)], float)
    back = f + [-2, -6, -66]
    half.add('Hull', convex(np.concatenate([f, back])))
    p = Side(f[1], f[2], f[3], f[4])
    p.plate(half, 'Hull', 0, 1, 0, .16, 1.5)
    p.plate(half, 'Hull', 0, 1, .86, 1, 1.5)
    p.plate(half, 'Hull', 0, .13, 0, 1, 1.5)
    p.plate(half, 'Hull', .88, 1, 0, 1, 1.5)
    p.plate(half, 'Slate', .13, .88, .16, .86, .3)
    p.ribs(half, 22, .35, .55, 'Slate', v=(.17, .85), u=(.14, .87))
    q = Side(f[0], f[1], f[4], f[5])
    q.plates(half, (5, 7), (2.4, 4), (.2, .8), gap=.4)
    Side(f[4], f[3], back[3], back[4]).plates(half, (6, 12), (9, 16), (.2, .8), gap=.4)
    Side(f[5], f[4], back[4], back[5]).plates(half, (6, 12), (9, 16), (.2, .8), gap=.4)


# ---- paint ----------------------------------------------------------------------------------------------------------

def paint(colour, seed, size=1024):
    p = Paint(size, size, colour, seed)
    p.plates(0, size, 0, size, (160, 420), (120, 300), .035, .84, 2)
    p.plates(0, size, 0, size, (50, 190), (44, 130), .014, .95, 1)
    p.ribs(0, size, 0, size, 26, .84, 2)
    for _ in range(34):  # small hatches
        x, y, w, h = p.rng.integers(0, size), p.rng.integers(0, size), p.rng.integers(6, 34), p.rng.integers(4, 18)
        p.box(x, x + w, y, y + h, tone=p.rng.uniform(.72, 1.12), high=p.rng.choice([-2, 2]))
    p.weather(.055, .05)
    p.shine[:] = 138 + nd.gaussian_filter(p.rng.normal(0, 1, (size, size)), 9, mode='wrap') * 160
    p.shine = p.shine.clip(95, 190).astype(np.float32)
    return p


def main(path):
    head()
    body()
    deck()
    crest()
    wing()
    engine()
    housing()
    parts = Parts()
    scale = {'Hull': 60., 'Hull_b': 60., 'Hull_c': 60., 'Works': 30.}
    for skin, pieces in half.of.items():
        for k, (tri, _) in enumerate(pieces):
            uv = box_map(tri, scale.get(skin, 20.)) + (k * .377) % 1
            parts.add(skin, tri, uv)
            parts.add(skin, tri[:, ::-1] * [-1, 1, 1], uv[:, ::-1])
    for skin, pieces in whole.of.items():
        for k, (tri, _) in enumerate(pieces):
            parts.add(skin, tri, box_map(tri, scale.get(skin, 20.)) + (k * .291) % 1)
    m = Model()
    skins = {'Hull': m.painted('Hull', paint((128, 158, 156), 1), 'Lamps'), 'Hull_b': m.painted('Hull_b', paint((142, 172, 170), 2), 'Lamps'),
             'Hull_c': m.painted('Hull_c', paint((84, 114, 122), 3), 'Lamps'), 'Works': m.painted('Works', paint((62, 82, 86), 4), 'Lamps'),
             'Pale': m.plain('Pale', (.42, .52, .51)), 'Dark': m.plain('Dark', (.012, .017, .018), rough=.75), 'Slate': m.plain('Slate', (.10, .16, .19), rough=.5),
             'Grille': m.plain('Grille', (.065, .026, .020), rough=.7),
             'Window': m.plain('Window', (.3, .3, .28), (1, .97, .88), 'Windows'), 'Deflector': m.plain('Deflector', (.35, .2, .03), (1, .50, .055), 'Deflector', .4),
             'Bussard': m.plain('Bussard', (.42, .030, .012), (.62, .035, .008), 'Bussard', .28), 'Bussard_Rim': m.plain('Bussard_Rim', (.42, .028, .010), (.42, .024, .006), 'Bussard', .45),
             'Bussard_Glow': m.plain('Bussard_Glow', (.3, .02, .01), (.7, .05, .02), 'Bussard', .4),
             'NavLight_Red': m.plain('NavLight_Red', (.3, .06, .04), (1, .22, .10), 'NavLight_Red'), 'NavLight_Amber': m.plain('NavLight_Amber', (.3, .2, .08), (1, .62, .22), 'NavLight_Amber')}
    m.mesh('Vorcha', parts.list(skins))
    m.save(path, 'Klingon-Vorcha', 'Made for OpenAFU from formulas (no pictures or models of others).', 'build_vorcha.py')


if __name__ == '__main__':
    main(sys.argv[1])
