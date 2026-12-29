# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the glass dome of the film finale2 from close by, and the man in it, from scratch. Needs numpy, scipy and Pillow.
# By Scavanger (https://github.com/Scavanger).
#
#   python build_glass_dome.py dome <folder>     set.glb, clouds.glb, mist.glb and glass.glb
#   python build_glass_dome.py figure <folder>   cinematic.glb and shadow.glb
#
# Metres, with the picture's axes: x to the right, y up, z towards the viewer. The dome's middle is the origin. The film's camera
# never leaves its place here, so light, streaks and reflections are painted for that one view, and most of it needs no lamps.
# P() finds the point behind a place in the film's picture (320 x 200) at the moment when the camera has come to rest.
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd
from scipy.interpolate import PchipInterpolator
from scipy.spatial.transform import Rotation
from build_spacedock import Model, jpeg
import io

R = 1.7                      # the dome
F, CX, CY = 386.6, 122.0, 145.0   # the film's lens; the dome's middle in the picture
RP = 119.0                   # its radius there
FAR = R * np.sqrt(1 + (F / RP) ** 2)
RISE, ROLL, DROP = np.radians(33.0), np.radians(4.5), .40     # the floor: how far it leans to the viewer, its roll, how deep it lies
UP = np.array([np.sin(ROLL) * np.cos(RISE), np.cos(ROLL) * np.cos(RISE), np.sin(RISE)])
SIDE = np.cross(UP, (0, 0, 1.)); SIDE /= np.linalg.norm(SIDE)
BACK = np.cross(UP, SIDE)
if BACK[2] > 0:
    SIDE, BACK = -SIDE, -BACK
EDGE = np.sqrt(R * R - DROP * DROP)


def seen(p):  # a point's place in the film's picture
    p = np.asarray(p, float)
    z = FAR - p[..., 2]
    return np.stack([160 + ((CX - 160) / F * FAR + p[..., 0]) / z * F, 100 + ((CY - 100) / F * FAR - p[..., 1]) / z * F], -1)


def P(x, y, z=0.):
    d = FAR - z
    return np.array([(x - 160) / F * d - (CX - 160) / F * FAR, -(y - 100) / F * d + (CY - 100) / F * FAR, z])


def light(c):  # what the screen shows (0 to 255) as the texture that gives it, tone curve and all
    c = np.clip(np.asarray(c, float) / 255, 0, .93) ** 2.2
    a, b = 2.43 * c - 2.51, .59 * c - .03
    v = (-b - np.sqrt(b * b - 4 * a * .14 * c)) / (2 * a)
    return 255 * np.clip(v, 0, 1) ** (1 / 2.2)


def smooth(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise(rng, h, w, sy, sx, wrap=True):
    n = nd.gaussian_filter(rng.normal(0, 1, (h, w)).astype(np.float32), (sy, sx), mode=('nearest', 'wrap' if wrap else 'nearest'))
    return (n - n.mean()) / n.std()


def picture(rgb, alpha=None):
    im = np.dstack([rgb, 255 * alpha]) if alpha is not None else rgb
    out = io.BytesIO()
    Image.fromarray(im.clip(0, 255).astype('u1')).save(out, 'PNG', optimize=True)
    return out.getvalue(), 'image/png'


class Set(Model):
    extensions = ['KHR_materials_unlit']

    def glowing(self, name, pic, clear=False, double=True):  # shows its picture as it is
        m = {'name': name, 'doubleSided': double, 'extensions': {'KHR_materials_unlit': {}},
             'pbrMetallicRoughness': {'baseColorTexture': self.picture(pic), 'metallicFactor': 0, 'roughnessFactor': 1}}
        if clear:
            m['alphaMode'] = 'BLEND'
        self.materials.append(m)
        return len(self.materials) - 1

    def sheet(self, p, uv, material, name, flip=False, facing=None):  # a grid of points; facing: only what looks so far towards the viewer
        q = lambda a: np.concatenate([np.stack([a[:-1, :-1], a[1:, :-1], a[1:, 1:]], 2).reshape(-1, 3, a.shape[-1]),
                                      np.stack([a[:-1, :-1], a[1:, 1:], a[:-1, 1:]], 2).reshape(-1, 3, a.shape[-1])])
        t, u = q(p), q(uv)
        if facing:
            mid = t.mean(1)
            to = np.array([0, 0, FAR]) - mid
            k = (mid * to).sum(1) / np.linalg.norm(mid, axis=1) / np.linalg.norm(to, axis=1)
            t, u = t[(k >= facing[0]) & (k <= facing[1])], u[(k >= facing[0]) & (k <= facing[1])]
        self.mesh(name, [(t[:, ::-1] if flip else t, u[:, ::-1] if flip else u, material)])


def mix(c, d, k):
    return c + (np.array(d, np.float32) - c) * np.clip(k, 0, 1)[..., None]


def paint_floor(n=2048):
    rng = np.random.default_rng(3)
    v, u = np.mgrid[0:n, 0:n] / (n - 1) * 2 - 1
    p = np.multiply.outer(u * EDGE, SIDE) + np.multiply.outer(v * EDGE, BACK) - UP * DROP
    s = seen(p)
    x, y = s[..., 0], s[..., 1]
    # streaks run out from the light at the far side
    gx, gy = x - 200, (y - 108) * 1.35
    way, far = np.arctan2(gy, gx), np.hypot(gx, gy)
    table = noise(rng, 512, 4096, 60, 9), noise(rng, 512, 4096, 40, 3.2), noise(rng, 512, 4096, 90, 22)
    look = lambda t: nd.map_coordinates(t, [np.clip(far / 260, 0, 1) * 511, (way / (2 * np.pi) % 1) * 4095], order=1, mode='wrap')
    a, b, big = (look(t) for t in table)
    c = np.empty((n, n, 3), np.float32)
    c[:] = (20, 40, 46)
    c = mix(c, (24, 62, 66), smooth(a + .4 * b, .0, 1.6))
    c = mix(c, (11, 20, 30), smooth(-a - .5 * b, .1, 1.5) * .9)
    c = mix(c, (44, 36, 46), smooth(big, .3, 1.5) * .45)
    c = mix(c, (22, 56, 62), smooth(y, 150, 200) * .5)
    glow = np.exp(-((x - 186) / 34) ** 2 - ((y - 116) / 22) ** 2) + .55 * np.exp(-((x - 172) / 30) ** 2 - ((y - 146) / 32) ** 2)
    c = mix(c, (176, 158, 166), glow * (.90 + .16 * b))
    c = mix(c, (46, 116, 112), .75 * np.exp(-((x - 165 - (y - 190) * .1) / 30) ** 2) * smooth(y, 160, 192) * (.8 + .2 * a))
    c *= (1 - .55 * smooth(np.hypot(u, v), .93, 1.))[..., None]
    fine = noise(rng, n, n, 1.2, 1.2, False)
    return light(c * (1 + .03 * fine[..., None]))


def paint_skirt(w=4096, h=512):  # round it, and from the collar outwards
    rng = np.random.default_rng(5)
    c = np.empty((h, w, 3), np.float32)
    c[:] = (7, 10, 15)
    c *= 1 + .25 * noise(rng, h, w, 6, 30)[..., None]
    y = np.mgrid[0:h, 0:w][0] / h
    step = w // 24
    for i in range(24):
        x = i * step + step // 2
        for a, b, wide, col in ((.30, .97, 5, (96, 150, 156)),):
            c[int(a * h):int(b * h), x - wide:x + wide] = np.array(col) * .9
            c[int(a * h):int(b * h), x - 1:x + 2] = (170, 205, 205)
        for a0, a1, k in ((.36, .60, 7), (.66, .92, 9)):  # slats between the struts
            for j in range(k):
                x0 = x + int(step * (.16 + .68 * (j + .5) / k))
                if rng.random() < .85:
                    c[int(a0 * h):int(a1 * h), x0 - 3:x0 + 2] = np.array((110, 140, 146)) * rng.uniform(.25, 1.25)
        for j in range(5):  # blue rungs on the inner drum
            x0 = x + int(step * (.1 + .8 * j / 5))
            c[int(.04 * h):int(.25 * h), x0 - 7:x0 + 7] = np.array((40, 66, 110)) * rng.uniform(.5, 1.5)
    c[(y > .255) & (y < .275)] = (60, 84, 100)
    c[y > .985] = (70, 96, 90)
    return light(c)


def paint_collar(w=4096, h=128):
    rng = np.random.default_rng(6)
    a = np.linspace(0, 2 * np.pi, w, endpoint=False)
    q = np.stack([np.cos(a), np.sin(a)], -1) @ np.stack([SIDE, BACK]) * EDGE * 1.03 - UP * DROP
    s = seen(q)
    lit = .12 + 1.0 * np.exp(-((s[:, 1] - 176) / 40) ** 2) * smooth(s[:, 0], 170, 238)
    c = np.outer(np.ones(h), lit)[..., None] * np.array((214, 226, 228), np.float32)
    for x in range(0, w, 32):  # blocks
        k = rng.uniform(.25, 1.1)
        c[int(h * .3):int(h * .75), x + 3:x + 29] *= k
    c[int(h * .26):int(h * .3)] *= .3
    c[int(h * .75):int(h * .8)] *= .3
    return light(c)


def clouds(seed, w=2048, h=1024):  # teal with dark violet curls
    rng = np.random.default_rng(seed)
    pad = noise(rng, h, w, 20, 22), noise(rng, h, w, 9, 8), noise(rng, h, w, 60, 90), noise(rng, h, w, 3, 3)
    n = pad[0] + .55 * pad[1]
    curl = np.clip(np.exp(-((n - .45) / .27) ** 2) * smooth(pad[2], -1.1, .3) + .7 * np.exp(-((n + .95) / .2) ** 2), 0, 1)
    c = np.empty((h, w, 3), np.float32)
    c[:] = (15, 47, 53)
    c = mix(c, (21, 62, 64), smooth(pad[2], -.2, 1.6))
    c = mix(c, (18, 23, 58), curl * .9)
    c = mix(c, (7, 18, 23), smooth(n - .5 * pad[2], 1.2, 1.7) * .85)
    c *= (1 + .05 * pad[3])[..., None]
    return light(c), np.clip(.80 + .10 * curl, 0, 1)


def ball(r, y0, y1, a0, a1, steps=(64, 128)):  # part of a sphere: heights over the floor's plane, angles
    t, a = np.meshgrid(np.linspace(np.arcsin(y0 / r), np.arcsin(y1 / r), steps[0]), np.linspace(a0, a1, steps[1]), indexing='ij')
    p = r * (np.cos(t) * np.cos(a))[..., None] * SIDE + r * (np.cos(t) * np.sin(a))[..., None] * BACK + r * np.sin(t)[..., None] * UP
    return p, np.stack([a / (2 * np.pi), .5 - t / np.pi], -1)


def paint_glass(n=2048):  # what the outer glass mirrors, by the place on the dome's face
    rng = np.random.default_rng(9)
    v, u = np.mgrid[0:n, 0:n] / (n - 1) * 2 - 1
    r = np.hypot(u, v)
    way = np.degrees(np.arctan2(-v, u))
    wide, fine = noise(rng, n, n, 10, 60, False), noise(rng, n, n, 30, 30, False)
    c, a = np.zeros((n, n, 3), np.float32), np.zeros((n, n), np.float32)

    def add(col, k):
        nonlocal c, a
        k = np.clip(k, 0, 1)
        c = c * (1 - k[..., None]) + np.array(col, np.float32) * k[..., None]
        a = a + (1 - a) * k
    arc = lambda r0, w: np.exp(-((r - r0) / w) ** 2)
    right = smooth(way, -25, 25) * (1 - smooth(way, 78, 125))
    add((30, 74, 80), .30 * smooth(r, .55, 1.) + .05)
    add((6, 14, 24), .75 * arc(.945, .020) * (.25 + .75 * right))      # the wall's thickness
    add((9, 18, 28), .45 * arc(.86, .016) * right * smooth(fine, -1.4, .6))
    add((124, 146, 150), .62 * arc(.905, .013) * right)
    add((150, 166, 166), .95 * arc(.984, .0085) * (.22 + .78 * right))
    add((60, 100, 112), .45 * arc(.82, .02) * smooth(way, 5, 40) * (1 - smooth(way, 70, 100)))
    # the lamp's own picture in the glass: a soft white patch up on the right
    s = np.exp(-(((way - 64) / 8.5) ** 2) - ((r - .925) / .040) ** 2)
    add((206, 206, 204), .95 * smooth(s, .15, .9))
    add((92, 124, 130), .35 * np.exp(-(((way - 62) / 26) ** 2) - ((r - .90) / .07) ** 2))
    for i in range(16):  # faint streaks along the dome
        r0, w0 = rng.uniform(.62, .98), rng.uniform(-10, 170)
        add((54, 92, 106) if i % 2 else (8, 16, 30), rng.uniform(.10, .30) * arc(r0, rng.uniform(.004, .014)) * np.exp(-((way - w0) / rng.uniform(14, 40)) ** 2))
    a *= smooth(1. - r, .0, .006)
    return light(c), a


def add_well(im):  # the light he lies beside, a widening shaft of cyan on the floor, brightest along its edges
    n = im.shape[0]
    b, s = (np.mgrid[0:n, 0:n] / (n - 1.) * 2 - 1) * EDGE
    p = s[..., None] * SIDE + b[..., None] * BACK - UP * DROP
    q = seen(p)
    v = (q[..., 1] - 139) / 67
    e = np.abs((q[..., 0] - 200 - 3 * v) * (FAR - p[..., 2]) / F / (.10 + .28 * np.clip(v, 0, 1) ** .8))
    k = noise(np.random.default_rng(8), n, n, 60, 5, False)
    c = np.empty((n, n, 3), np.float32); c[:] = (52, 122, 118)
    c = mix(c, (168, 214, 210), np.exp(-((e - .80) / .12) ** 2) * .6 + .85 * np.exp(-(v / .22) ** 2))
    c = mix(c, (14, 40, 44), smooth(k, .1, 1.6) * smooth(v, .12, .45) * .5)
    a = np.clip(.45 + .35 * np.exp(-((e - .80) / .14) ** 2) + .4 * np.exp(-(v / .25) ** 2) - .08 * k, 0, .9) * (1 - smooth(e, .80, 1.)) * (1 - smooth(v, .75, 1.)) * smooth(v, 0, .14)
    return im + (light(c) - im) * a[..., None]


def less(im, f):  # the same picture, f times smaller
    if f == 1:
        return im
    h, w = im.shape[0] // f * f, im.shape[1] // f * f
    return im[:h, :w].reshape(h // f, f, w // f, f, -1).mean((1, 3)).reshape(h // f, w // f, *im.shape[2:])


def add_set(m, f=1, dim=1., wide=True):  # floor, collar, hoops and, if wide, the lattice behind
    floor = m.glowing('Floor', jpeg(less(add_well(paint_floor()), f) * dim, 93))
    rr, aa = np.linspace(0, EDGE, 40), np.linspace(0, 2 * np.pi, 193)
    p = np.stack([np.multiply.outer(rr, np.cos(aa)), np.multiply.outer(rr, np.sin(aa))], -1)
    m.sheet(p @ np.stack([SIDE, BACK]) - UP * DROP, (p / EDGE + 1) / 2, floor, 'Floor')
    ringed = lambda r, y: np.multiply.outer(np.cos(aa), SIDE * r) + np.multiply.outer(np.sin(aa), BACK * r) + UP * y
    metal = m.glowing('Collar', jpeg(less(paint_collar(), f) * dim, 93))
    prof = [(EDGE * .985, -DROP + .012), (EDGE * 1.01, -DROP + .085), (EDGE * 1.05, -DROP + .07), (EDGE * 1.06, -DROP - .07), (EDGE * 1.03, -DROP - .12)]
    m.sheet(np.stack([ringed(*q) for q in prof]), np.stack([np.stack([aa / (2 * np.pi), 0 * aa + v], -1) for v in np.linspace(0, 1, 5)]), metal, 'Collar')
    # two hoops inside the glass, over the floor's far edge
    hoop = np.zeros((4, 64, 3), np.float32); hoop[:] = light((9, 17, 22)); hoop[1] = light((74, 104, 106))
    dark = m.glowing('Hoop', picture(hoop * dim))
    for h0, h1 in ((.055, .085), (.13, .15)):
        q = np.sqrt((R * .985) ** 2 - np.array([DROP - h0, DROP - h1]) ** 2)
        m.sheet(np.stack([ringed(q[0], -DROP + h0), ringed(q[1], -DROP + h1)]), np.stack([np.stack([aa, 0 * aa + v], -1) for v in (0., 1.)]), dark, 'Hoop')
    if not wide:
        return
    skirt = m.glowing('Skirt', jpeg(less(paint_skirt(), f) * dim, 93))
    prof = [(EDGE * 1.03, -DROP - .12, 0), (EDGE * 1.17, -DROP - .32, .25), (EDGE * 1.18, -DROP - .30, .28), (EDGE * 1.45, -DROP - .42, .62), (EDGE * 1.74, -DROP - .62, 1.)]
    m.sheet(np.stack([ringed(r, y) for r, y, _ in prof]), np.stack([np.stack([aa / (2 * np.pi), 0 * aa + v], -1) for _, _, v in prof]), skirt, 'Skirt')


def add_clouds(m, f=1, dim=1.):  # the clouds behind: seen from inside only
    p, uv = ball(R * .97, -R * .965, R * .965, 0, 2 * np.pi, (72, 145))
    c, a = clouds(21)
    m.sheet(p, uv, m.glowing('Clouds', picture(less(c, f) * dim, less(a, f)), True, False), 'Clouds', False, (-1, .25))


def add_mist(m):  # the same in front, while he cannot be seen well
    p, uv = ball(R * .97, -R * .965, R * .965, 0, 2 * np.pi, (72, 145))
    c, a = clouds(33)
    m.sheet(p * 1.01, uv, m.glowing('Mist', picture(c * .9, a), True, False), 'Mist', True, (-.05, 1))


def add_glass(m, f=1, dim=1.):  # the outer glass: the half that faces the viewer
    eye = P(160, 100, 0) + [0, 0, FAR]
    z = eye / np.linalg.norm(eye)
    x = np.cross((0, 1, 0), z); x /= np.linalg.norm(x)
    y = np.cross(z, x)
    rim = np.arccos(R / FAR)  # as far round as can be seen
    t, a = np.meshgrid(np.linspace(0, 1, 60) * rim, np.linspace(0, 2 * np.pi, 145), indexing='ij')
    q = R * (np.sin(t) * np.cos(a))[..., None] * x + R * (np.sin(t) * np.sin(a))[..., None] * y + R * np.cos(t)[..., None] * z
    k = np.sin(t) / (np.linalg.norm(eye) - R * np.cos(t)); k /= k.max()
    c, al = paint_glass()
    m.sheet(q, np.stack([.5 + .5 * k * np.cos(a), .5 - .5 * k * np.sin(a)], -1), m.glowing('Glass', picture(less(c, f) * dim, less(al, f)), True), 'Glass')


def dome(folder):
    for file, add, name in (('set', add_set, 'Glass-Dome'), ('clouds', add_clouds, 'Glass-Dome-Clouds'), ('mist', add_mist, 'Glass-Dome-Mist'), ('glass', add_glass, 'Glass-Dome-Glass')):
        m = Set()
        add(m)
        m.save(folder + '/%s.glb' % file, name, 'Made for OpenAFU', 'build_glass_dome.py')


# ---- the man ----------------------------------------------------------------------------------------------------------
# He lies on his face with his arms spread, draws his hands in and pushes his upper body up; from the hips down he stays on the floor.
# A uniform in burgundy with black shoulders, and a bald crown. He is modelled lying flat: +x towards his head, +y up, +z his right, metres;
# his hips are the origin and the floor is y = 0. Every part turns about one joint. Time 0 is picture 188 of the film, 15 a second.

LEATHER, SOLE = (.022, .022, .026), (.075, .075, .080)
RED, BLACK, TROUSERS, SKIN, HAIR = (.13, .008, .016), (.008, .009, .012), (.010, .012, .017), (.42, .22, .16), (.07, .05, .04)


FIRST, LAST = 188, 306
ALONG = np.array([.834, .552])  # on the floor (SIDE, BACK), towards his head
HIPS = np.array([.84, .35])
BACKBONE = [(.03, .115), (.23, .125), (.50, .150)]  # small of the back, ribs, neck
SHOULDER, UPPER, FORE = np.array([.455, .125, .185]), .305, .270
curve = lambda *k: PchipInterpolator([a for a, *_ in k], [b if len(b) > 1 else b[0] for _, *b in k])
LIFT = curve((188, 0, 2, 2), (236, 1, 3, 4), (246, 5, 10, 14), (274, 9, 18, 24), (284, 16, 32, 42), (294, 24, 47, 60), (304, 28, 55, 68), (306, 28, 55, 68))  # degrees: loins, chest, head
PALM = {-1: curve((188, .30, .69), (222, .30, .68), (236, .24, .58), (246, .16, .46), (306, .12, .46)),  # his left hand on the floor: along, and out to the side
        1: curve((188, .30, .60), (222, .31, .59), (236, .42, .42), (246, .49, .33), (306, .48, .30))}  # his right one stays inside the glass


def cone(q, a, b, ra, rb):  # distance to a rod with round ends
    a, b = np.asarray(a, np.float32), np.asarray(b, np.float32)
    ab = b - a
    t = np.clip(((q - a) @ ab) / (ab @ ab), 0, 1)
    return np.linalg.norm(q - a - t[..., None] * ab, axis=-1) - (ra + (rb - ra) * t)


def egg(q, c, axes, r):
    v = (q - np.asarray(c, np.float32)) @ np.asarray(axes, np.float32).T / np.asarray(r, np.float32)
    n = np.linalg.norm(v, axis=-1)
    return (n - 1) * min(r)


def join(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def skin_over(field, lo, hi, step):  # surface nets: triangles round what field() has inside
    n = np.ceil((np.array(hi) - lo) / step).astype(int) + 1
    q = np.stack(np.meshgrid(*[lo[i] + step * np.arange(n[i], dtype=np.float32) for i in range(3)], indexing='ij'), -1).astype(np.float32)
    d = field(q)
    s = d < 0
    corners = np.array([(i, j, k) for i in (0, 1) for j in (0, 1) for k in (0, 1)])
    c = lambda a, o: a[o[0]:n[0] - 1 + o[0], o[1]:n[1] - 1 + o[1], o[2]:n[2] - 1 + o[2]]
    inside = sum(c(s, o).astype(int) for o in corners)
    cell = np.argwhere((inside > 0) & (inside < 8))
    total, weight = np.zeros((len(cell), 3)), np.zeros(len(cell))
    for i, a in enumerate(corners):
        for b in corners[i + 1:]:
            if np.abs(a - b).sum() != 1:
                continue
            da, db = d[tuple((cell + a).T)], d[tuple((cell + b).T)]
            on = (da < 0) != (db < 0)
            t = np.where(on, da / np.where(on, da - db, 1), 0)
            total += on[:, None] * (a + t[:, None] * (b - a)); weight += on
    points = np.array(lo) + (cell + total / weight[:, None]) * step
    index = np.full(n, -1); index[tuple(cell.T)] = np.arange(len(cell))
    tri = []
    for ax in range(3):
        u, v = np.eye(3, dtype=int)[(ax + 1) % 3], np.eye(3, dtype=int)[(ax + 2) % 3]
        e = np.eye(3, dtype=int)[ax]
        m = n - 1
        g = np.argwhere(s[:n[0] - e[0], :n[1] - e[1], :n[2] - e[2]] != s[e[0]:, e[1]:, e[2]:])
        g = g[(g @ u > 0) & (g @ v > 0)]
        f = [index[tuple((g - o).T)] for o in (0 * u, u, u + v, v)]
        ok = np.all([x >= 0 for x in f], 0)
        f, first = [x[ok] for x in f], s[tuple(g[ok].T)]
        for a, b, c_ in ((0, 1, 2), (0, 2, 3)):
            t = np.stack([f[a], f[b], f[c_]], 1)
            tri.append(np.where(first[:, None], t, t[:, ::-1]))
    tri = np.concatenate(tri)
    e = step * .5
    g = np.stack([field(points.astype(np.float32) + e * o) - field(points.astype(np.float32) - e * o) for o in np.eye(3, dtype=np.float32)], -1)
    return points, g / (np.linalg.norm(g, axis=1, keepdims=True) + 1e-9), tri


def broad(q, a, b, ra, rb, k):  # a rod k times as broad (z) as it is high
    s = np.array([1, 1, 1 / k], np.float32)
    return cone(q * s, np.array(a) * s, np.array(b) * s, ra, rb)


KNEE, HEM, ANKLE = .40, .705, .745  # along the leg from the hip


def leg_axes(s):  # s: -1 his left, 1 his right leg; along it, across it to the outside, and the foot's own axes: toes and sole
    a = np.radians(20 if s < 0 else 19)
    along, out = np.array([-np.cos(a), 0, s * np.sin(a)]), np.array([np.sin(a), 0, s * np.cos(a)])
    b = np.radians(28)  # the foot lies on its side, the toes turned out
    return along, out, out * np.cos(b) + along * np.sin(b), along * np.cos(b) - out * np.sin(b)


def leg_place(s, x, y):  # a point on the middle line of a leg
    return leg_axes(s)[0] * x + np.array([0, y, s * .085])


def slab(q, half, r):  # a box with round edges about the origin
    d = np.abs(q) - (np.array(half, np.float32) - r)
    return np.linalg.norm(np.maximum(d, 0), axis=-1) + np.minimum(d.max(-1), 0) - r


def shoe(q, s, sole):  # the upper part of a boot, or its sole and heel
    _, _, toes, down = leg_axes(s)
    f = np.stack([toes, down, (0, 1, 0)], 1).astype(np.float32)
    v = (q - leg_place(s, ANKLE, .058).astype(np.float32)) @ f  # towards the toes, towards the sole, up
    if sole:
        long = v - np.array([.062, .083, 0], np.float32)
        narrow = 1 - .22 * smooth(v[..., 0], .02, -.06) - .30 * smooth(v[..., 0], .13, .20)
        d = slab(long * np.stack([np.ones_like(narrow), np.ones_like(narrow), 1 / narrow], -1), (.138, .011, .046), .009)
        return np.minimum(d, slab(v - np.array([-.040, .098, 0], np.float32), (.034, .017, .036), .008))
    d = join(cone(v, (.0, -.075, 0), (-.012, .030, 0), .047, .047), cone(v, (-.022, .040, 0), (.055, .046, 0), .043, .042), .03)
    d = join(d, cone(v * np.array([1, 1.25, 1], np.float32), (.05, .055, 0), (.150, .068, 0), .043, .034), .03)
    return np.maximum(d, v[..., 1] - .078)  # flat where the sole begins


def legs(q):
    d = broad(q, (-.03, .112, 0), (.07, .120, 0), .098, .098, 1.55)
    for s in (-1, 1):
        at = lambda x, y: leg_place(s, x, y)
        d = join(d, egg(q, at(.03, .140), np.eye(3), (.115, .076, .086)), .05)  # buttock
        limb = np.minimum(cone(q, at(.04, .102), at(KNEE, .070), .092, .066), cone(q, at(KNEE, .070), at(HEM, .066), .066, .056))  # one even taper
        d = join(d, np.maximum(limb, (q - at(HEM + .012, 0).astype(np.float32)) @ leg_axes(s)[0].astype(np.float32)), .05)
        d = np.minimum(d, np.minimum(shoe(q, s, False), shoe(q, s, True)))
    return d


def leg_colours(v):
    v = v.astype(np.float32)
    top, sole = [np.min([shoe(v, s, k) for s in (-1, 1)], 0) for k in (False, True)]
    cloth = np.min([np.abs(np.minimum(cone(v, leg_place(s, .04, .102), leg_place(s, KNEE, .070), .092, .066), cone(v, leg_place(s, KNEE, .070), leg_place(s, HEM, .066), .066, .056))) for s in (-1, 1)], 0)
    boot = (np.abs(top) < .004) & (cloth > np.abs(top) + .002) & (v[:, 0] < -.5)
    return [TROUSERS, (LEATHER, boot.astype(np.float32)), (SOLE, (np.abs(sole) < .004) * (np.abs(sole) <= np.abs(top) + .001)), (RED, smooth(v[:, 0], .055, .065))]


def loins(q):
    return broad(q, (.00, .115, 0), (.25, .125, 0), .095, .100, 1.5)


def chest(q):
    d = broad(q, (.23, .125, 0), (.40, .130, 0), .102, .108, 1.55)
    d = join(d, broad(q, (.40, .135, 0), (.475, .145, 0), .100, .075, 1.75), .05)          # shoulder blades
    for s in (-1, 1):
        d = join(d, egg(q, SHOULDER * [1, 1, s] - [.005, 0, s * .012], np.eye(3), (.072, .066, .066)), .04)
    return join(d, cone(q, (.45, .150, 0), (.535, .150, 0), .070, .058), .04)


def head(q):  # face down, the crown towards +x
    c, axes = np.array([.655, .150, 0]), np.array([(0, -1, 0), (1, 0, 0), (0, 0, 1)], float)  # face, crown, ear
    f, u = axes[0], axes[1]
    d = egg(q, c + u * .022 - f * .012, axes, (.094, .092, .074))
    d = join(d, egg(q, c - u * .045 + f * .030, axes, (.062, .066, .056)), .03)
    d = join(d, egg(q, c - u * .022 + f * .092, axes, (.014, .024, .012)), .012)
    d = join(d, cone(q, (.505, .150, 0), c - u * .05 - f * .01, .055, .051), .02)
    for s in (-1, 1):
        d = join(d, egg(q, c - u * .012 - f * .006 + np.array([0, 0, s * .075]), axes, (.018, .030, .010)), .008)
    return d


def upper_arm(q):  # from the shoulder along +x
    return join(cone(q, (0, 0, 0), (.13, 0, 0), .061, .054), cone(q, (.13, 0, 0), (UPPER, 0, 0), .054, .044), .02)


def forearm(q):
    return join(cone(q, (0, 0, 0), (.08, 0, 0), .044, .047), cone(q, (.08, 0, 0), (FORE - .01, 0, 0), .047, .031), .02)


def palm(q):  # flat, the fingers along +x, the thumb towards -z; the wrist is the origin
    d = broad(q, (.0, .0, 0), (.075, -.012, 0), .022, .016, 2.1)
    for i in range(4):
        z = .034 - .0225 * i
        long = (.062, .078, .084, .074)[i]
        d = join(d, cone(q, (.085, -.014, z), (.085 + long, -.020, z * 1.25), .0105, .0080), .008)
    return join(d, cone(q, (.03, -.010, -.034), (.085, -.020, -.072), .0135, .0095), .012)


def coloured(points, rule):
    c = np.empty((len(points), 3), np.float32); c[:] = rule[0]
    for col, k in rule[1:]:
        c += (np.array(col, np.float32) - c) * np.clip(k, 0, 1)[:, None]
    return c


def tilt(d):  # about +z: raises what lies towards +x
    return Rotation.from_euler('z', d, degrees=True)


def pose(k):  # every part's turn and place at picture k
    a, b, c = LIFT(k)
    at = lambda i: np.array([*BACKBONE[i], 0.])
    out = {'Legs': (tilt(0), np.zeros(3))}
    p0 = at(0)
    p1 = p0 + tilt(a).apply(at(1) - at(0))
    p2 = p1 + tilt(b).apply(at(2) - at(1))
    out['Loins'], out['Chest'], out['Head'] = (tilt(a), p0), (tilt(b), p1), (tilt(c), p2)
    for s, n in ((-1, '_L'), (1, '_R')):
        S = p1 + tilt(b).apply(SHOULDER * [1, 1, s] - at(1))
        x, side = PALM[s](k)
        point = Rotation.from_euler('y', -s * np.interp(k, [222, 246], [58, 14]), degrees=True)  # the fingers: outwards, then ahead
        flat = np.interp(k, [188, 246], [.030, .038])
        W = np.array([x, flat, s * side])
        d = W - S
        far = np.linalg.norm(d)
        if far > UPPER + FORE - .002:
            W = S + d * (UPPER + FORE - .002) / far
            W[1] = flat
            d = W - S
            far = min(np.linalg.norm(d), UPPER + FORE - .001)
        u = d / np.linalg.norm(d)
        along = (far ** 2 + UPPER ** 2 - FORE ** 2) / (2 * far)
        pole = np.array([-.55, 1., s * .35])  # the elbows stick up and back
        pole -= u * (pole @ u)
        E = S + u * along + pole / np.linalg.norm(pole) * np.sqrt(max(UPPER ** 2 - along ** 2, 0))
        E[1] = max(E[1], .05)

        def aim(v):
            v = v / np.linalg.norm(v)
            z = np.cross(v, (0, 1, 0)); z /= np.linalg.norm(z) + 1e-9
            return Rotation.from_matrix(np.stack([v, np.cross(z, v), z], 1))
        out['Upper' + n], out['Fore' + n], out['Hand' + n] = (aim(E - S), S), (aim(W - E), E), (point, W)
    return out


def figure(folder):
    place = lambda v: v[0] * SIDE + v[1] * BACK
    x = place(ALONG); x /= np.linalg.norm(x)
    root = Rotation.from_matrix(np.stack([x, UP, np.cross(x, UP)], 1))
    ground = place(HIPS) - UP * (DROP - .004)
    joint = lambda i: np.array([*BACKBONE[i], 0.])
    build = {}  # part: points, normals, triangles, colours; the joint is the origin

    def part(name, field, lo, hi, step, pivot, rule):
        v, n, t = skin_over(field, np.array(lo), np.array(hi), step)
        build[name] = (v - pivot, n, t, coloured(v, rule(v)))
        print(name, len(t), 'triangles')
    part('Legs', legs, (-1.05, -.02, -.66), (.22, .28, .66), .0056, np.zeros(3),
         leg_colours)
    part('Loins', loins, (-.16, -.02, -.20), (.38, .26, .20), .0075, joint(0), lambda v: [RED, (TROUSERS, 1 - smooth(v[:, 0], .055, .065))])
    part('Chest', chest, (.08, -.02, -.30), (.63, .28, .30), .0070, joint(1),
         lambda v: [RED, (BLACK, smooth(v[:, 0] + .25 * np.abs(v[:, 2]) * 0, .375, .383)), (RED, smooth(v[:, 0], .545, .550))])

    def face(v):
        q = v - [.675, .150, 0]
        r = q / np.linalg.norm(q, axis=1, keepdims=True)
        up, front = r[:, 0], -r[:, 1]
        grain = np.sin(v[:, 0] * 900 + v[:, 2] * 700) * .03
        fringe = smooth(.02 + grain - up, -.03, .05) * smooth(.25 + grain - front, -.05, .05) * smooth(q[:, 0], -.095, -.08) * (1 - smooth(np.abs(q[:, 2]), .076, .080))
        return [SKIN, (HAIR, fringe * .6), (BLACK, smooth(-q[:, 0], .122, .126))]
    part('Head', head, (.42, -.02, -.12), (.80, .30, .12), .0045, joint(2), face)
    for n, s in (('_L', -1), ('_R', 1)):
        part('Upper' + n, upper_arm, (-.09, -.09, -.09), (.38, .09, .09), .0055, np.zeros(3), lambda v: [RED, (BLACK, 1 - smooth(v[:, 0], .045, .052))])
        part('Fore' + n, forearm, (-.07, -.07, -.07), (.33, .07, .07), .0050, np.zeros(3), lambda v: [RED, (BLACK, smooth(v[:, 0], .238, .241) * (1 - smooth(v[:, 0], .250, .253)))])
        part('Hand' + n, lambda q: palm(q * np.array([1, 1, s], np.float32)), (-.05, -.06, -.12), (.21, .05, .12), .0035, np.zeros(3), lambda v: [SKIN, (RED, 1 - smooth(v[:, 0], -.012, -.008))])
    ks = np.arange(FIRST, LAST + 1)
    poses = [pose(k) for k in ks]
    for file in ('cinematic', 'shadow'):
        m = Set()
        if file == 'shadow':
            m.materials.append({'name': 'Shadow', 'doubleSided': True, 'extensions': {'KHR_materials_unlit': {}}, 'pbrMetallicRoughness': {'baseColorFactor': [.006, .016, .022, 1], 'metallicFactor': 0, 'roughnessFactor': 1}})
        else:
            for name, rough in (('Cloth', .72), ('Skin', .48)):
                m.materials.append({'name': name, 'pbrMetallicRoughness': {'baseColorFactor': [1, 1, 1, 1], 'metallicFactor': 0, 'roughnessFactor': rough}})
        clock = m.accessor(((ks - FIRST) / 15).astype(np.float32), 'SCALAR', min=[0.], max=[float((LAST - FIRST) / 15)])
        anim = {'name': 'Push_Up', 'channels': [], 'samplers': []}
        kids = []
        for name, (v, n, t, col) in build.items():
            w = v.astype(np.float32)
            a = {'POSITION': m.accessor(w, 'VEC3', min=w.min(0).tolist(), max=w.max(0).tolist()), 'NORMAL': m.accessor(n.astype(np.float32), 'VEC3')}
            if file == 'cinematic':
                a['COLOR_0'] = m.accessor(np.c_[col, np.ones(len(col))].astype(np.float32), 'VEC4')
            m.meshes.append({'name': name, 'primitives': [{'attributes': a, 'indices': m.accessor(t.ravel().astype(np.uint32), 'SCALAR'), 'material': 1 if file == 'cinematic' and name[:4] in ('Head', 'Hand') else 0}]})
            m.nodes.append({'name': name, 'mesh': len(m.meshes) - 1})
            node = len(m.nodes) - 1
            kids.append(node)
            q = np.array([p[name][0].as_quat() for p in poses])
            for i in range(1, len(q)):
                if q[i] @ q[i - 1] < 0:
                    q[i] = -q[i]
            for path_, values, kind in (('rotation', q, 'VEC4'), ('translation', [p[name][1] for p in poses], 'VEC3')):
                anim['samplers'].append({'input': clock, 'output': m.accessor(np.array(values, np.float32), kind), 'interpolation': 'LINEAR'})
                anim['channels'].append({'sampler': len(anim['samplers']) - 1, 'target': {'node': node, 'path': path_}})
        top = {'children': kids}
        if file == 'shadow':  # laid on the floor, away from the light behind him: a shear, written as turn, scale, turn
            to = root.inv().apply(-BACK * 1.5 + SIDE * .10)
            U, S, V = np.linalg.svd(np.array([(1, to[0], 0), (0, .006, 0), (0, to[2], 1)]))
            if np.linalg.det(U) < 0:
                U, V = U * [1, 1, -1], (V.T * [1, 1, -1]).T
            m.nodes.append({'name': 'Turn', 'children': kids, 'rotation': Rotation.from_matrix(V).as_quat().tolist()})
            m.nodes.append({'name': 'Flat', 'children': [len(m.nodes) - 1], 'rotation': Rotation.from_matrix(U).as_quat().tolist(), 'scale': S.tolist()})
            top = {'children': [len(m.nodes) - 1]}
        m.nodes.append({'name': 'Man', **top, 'rotation': root.as_quat().tolist(), 'translation': ground.tolist()})
        m.animations.append(anim)
        save(m, folder + '/%s.glb' % file, 'Dome-Figure', [len(m.nodes) - 1])


def save(m, path, name, roots):  # as Model.save, but with the nodes' own order kept
    n = len(m.nodes)
    keep, m.nodes = m.nodes, list(m.nodes)
    whole = m.nodes
    m.nodes = whole + [{'name': 'LOD0', 'children': roots}, {'name': name, 'children': [n]}]
    import json, struct
    m.blob += b'\0' * (-len(m.blob) % 4)
    j = {'asset': {'version': '2.0', 'generator': 'OpenAFU tools/assets/build_glass_dome.py', 'copyright': 'Made for OpenAFU'}, 'scene': 0, 'scenes': [{'nodes': [n + 1]}],
         'nodes': m.nodes, 'meshes': m.meshes, 'materials': m.materials, 'accessors': m.accessors, 'bufferViews': m.views, 'animations': m.animations,
         'buffers': [{'byteLength': len(m.blob)}], 'extensionsUsed': m.extensions}
    if m.images:
        j.update({'images': m.images, 'textures': m.textures, 'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}]})
    s = json.dumps(j, separators=(',', ':')).encode()
    s += b' ' * (-len(s) % 4)
    with open(path, 'wb') as f:
        f.write(b'glTF' + struct.pack('<II', 2, 28 + len(s) + len(m.blob)) + struct.pack('<I', len(s)) + b'JSON' + s + struct.pack('<I', len(m.blob)) + b'BIN\0' + m.blob)
    print(path, '%.1f MB' % ((28 + len(s) + len(m.blob)) / 1e6))


if __name__ == '__main__':
    if len(sys.argv) != 3 or sys.argv[1] not in ('dome', 'figure'):
        sys.exit('python build_glass_dome.py dome|figure <folder>')
    {'dome': dome, 'figure': figure}[sys.argv[1]](sys.argv[2])
