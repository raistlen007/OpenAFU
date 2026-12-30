# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the Garidian life pod of the viewscreen (vwwonk.spr) from scratch: three pods side by side, each a smooth
# tan dome with an aerial over a cone with a red lamp at its tip. Needs numpy, scipy and Pillow.
#
#   python build_life_pod.py <out cinematic.glb>
#
# The plan is in points of the game's own picture, enlarged: y along the pods (lamp at 0, aerials up), 494 to METRES.
import sys
import numpy as np
from scipy import ndimage as nd
from build_spacedock import Model, Paint, lathe
from build_mertens import Parts
from build_relay import box

METRES = 10 / 494
APART = 248 / np.sqrt(3) + 2  # from the middle to each pod's axis
TOP, RIM = 494., 262.
STEPS = 96


def dome():  # from the aerial's foot over the widest place to the rim, and in under it
    t = np.linspace(0, 1, 40)
    y = TOP - (TOP - RIM) * t
    r = 124 * np.where(t < .66, (1 - (1 - np.minimum(t / .66, 1)) ** 2.15) ** .56, 1 - .30 * np.maximum(t - .66, 0) ** 1.7)
    pts = list(zip(r, y))
    pts[0] = (0, TOP)
    e = r[-1]
    return np.array(pts + [(e - 1.5, RIM - 4), (e - 6, RIM - 7), (e - 12, RIM - 8), (92, RIM - 4)])


def cone():  # a collar, a waist, and a cone that bulges a little
    t = np.linspace(0, 1, 26)
    body = [(16 + 70 * (1 - s) ** .86 + 7 * np.sin(np.pi * s), 224 - 212 * s) for s in t]
    return np.array([(92, RIM + 6), (92, 246), (88, 243), (88, 236), (80, 233), (80, 228), *body, (13.5, 8.5), (9, 7)])


def ways(p):
    w = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    return w / w[-1]


def skin(seed, w, h, dark):
    p = Paint(w, h, (198, 180, 150) if not dark else (186, 158, 134), seed)
    p.shine[:] = 122
    if dark:
        p.plates(0, w, h * .20, h, (w / 9, w / 6), (h * .16, h * .30), .035, .72, 2)
        p.box(0, w, 0, h * .06, tone=.45)  # the collar in the dome's shade
        for k in range(24):
            p.box(w * (k + .2) / 24, w * (k + .62) / 24, h * .02, h * .075, tone=.6, high=-3)
        for y in (.20, .97):
            p.box(0, w, h * y, h * y + 4, tone=.55, high=-2)
    else:
        p.plates(0, w, h * .10, h * .90, (w / 8, w / 5), (h * .17, h * .28), .028, .76, 2)
        for y in (.10, .86):
            p.box(0, w, h * y, h * y + 3, tone=.6, high=-2)
        p.box(0, w, h * .885, h, tone=.90, high=1)  # the rim
        # a hatch, and small ports round the shoulder
        x, a, b = w * .13, w * .055, h * .15
        p.box(x - a, x + a, h * .55, h * .55 + b, tone=.66, high=-3)
        p.box(x - a + 5, x + a - 5, h * .55 + 5, h * .55 + b - 5, tone=1.5, high=1)
        p.box(x + a * .55, x + a * .75, h * .60, h * .64, tone=.5, high=-2)
        for k in range(12):
            c = w * (k + .5) / 12
            p.box(c - 5, c + 5, h * .905, h * .93, tone=.45, high=-3)
    # soft mottling: it looks grown as much as built
    n = nd.gaussian_filter(p.rng.normal(0, 1, (h // 4, w // 4)), 7, mode=('nearest', 'wrap'))
    n = np.kron(n / n.std(), np.ones((4, 4)))
    p.base *= (1 + .035 * nd.uniform_filter(n, 5))[..., None]
    p.weather(.045, .05)
    return p


def main(path):
    parts = Parts()
    for k in range(3):
        a = np.radians((0, -120, 120)[k])
        at = np.array([np.sin(a), 0, np.cos(a)]) * APART
        turn = a + np.radians((8, 40, -31)[k])
        c, s = np.cos(turn), np.sin(turn)
        rot = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])

        def put(name, points, steps=STEPS, uvs=True):
            tri, uv = lathe(points, steps, ways(points) if uvs else None)
            uv = uv * [.25, 1]
            parts.add(name, tri @ rot.T + at, uv)
        put('Dome', dome())
        put('Cone', cone())
        # the aerial: a foot, then three ever thinner lengths
        put('Metal', np.array([(0, 676), (1.3, 676), (1.7, 620), (2.6, 619), (3.0, 560), (4.2, 559), (4.8, 512), (8, 510), (8.6, 500), (13, 497), (15, 488)]), 20)
        put('Lamp_%d' % (k + 1), np.array([(11 * np.cos(t), -2 + 12 * np.sin(t)) for t in np.radians(np.linspace(75, -90, 12))]), 24)
    for a in np.radians((60, 180, 300)):  # clamps where two pods touch
        c, s = np.cos(a), np.sin(a)
        rot = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
        for y in (300, 214):
            parts.add('Works', box((-16 if y > 250 else -46, y - 9, 62), (16 if y > 250 else 46, y + 9, 84), 3) @ rot.T, scale=200.)
    parts.add('Works', lathe(np.array([(0, 282), (34, 282), (38, 276), (38, 196), (30, 188), (0, 188)]), 32)[0], scale=200.)
    m = Model()
    skins = {'Dome': m.painted('Dome', skin(1, 2048, 1024, False), 'Lamps'), 'Cone': m.painted('Cone', skin(2, 1024, 1024, True), 'Lamps'),
             'Metal': m.plain('Metal', (.42, .41, .43), rough=.4), 'Works': m.plain('Works', (.10, .085, .07), rough=.7)}
    for k in (1, 2, 3):
        skins['Lamp_%d' % k] = m.plain('Lamp_%d' % k, (.16, .02, .02), (1, .035, .03), 'Lamp_%d' % k, .35)
    m.mesh('Life_Pod', [(t * METRES, u, s) for t, u, s in parts.list(skins)])
    m.save(path, 'Garidian-Life-Pod', 'Made for OpenAFU from formulas (no pictures or models of others).', 'build_life_pod.py')


if __name__ == '__main__':
    main(sys.argv[1])
