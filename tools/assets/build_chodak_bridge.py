# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the Chodak bridge of the film chodesc: Brodnack behind the dreadnought's window, and the hall he stands in.
# Needs numpy, scipy and Pillow.
#
#   python build_chodak_bridge.py <cinematic.glb>
#
# The display on the glass is kept from the model that is there already; everything else is made anew.
# Built in centimetres and written in metres: the glass is z = 0, outside is +z, the hall lies at -z.
import json
import struct
import sys
import numpy as np
from scipy import ndimage as nd
from scipy.interpolate import PchipInterpolator
from build_mertens import box_map
from build_spacedock import Model, Paint, creased, jpeg, lathe

WINDOW = (-130, 62, -47, 43)  # the opening in the display
LEFT, RIGHT, FLOOR, ROOF, BACK = -1100, 420, -180, 330, -1300
AXIS = (LEFT + RIGHT) / 2


class Room(Model):
    def mesh(self, name, parts, parent=None, **node):  # parts: (triangles, uv, material[, normals]), in centimetres
        prims = []
        for tri, uv, material, *normal in parts:
            v = np.concatenate([tri / 100, normal[0] if normal else creased(tri), uv], 2).reshape(-1, 8).astype(np.float32)
            one, index = np.unique(v, axis=0, return_inverse=True)
            a = {'POSITION': self.accessor(one[:, :3], 'VEC3', min=one[:, :3].min(0).tolist(), max=one[:, :3].max(0).tolist()),
                 'NORMAL': self.accessor(one[:, 3:6], 'VEC3'), 'TEXCOORD_0': self.accessor(one[:, 6:], 'VEC2')}
            prims.append({'attributes': a, 'indices': self.accessor(index.ravel().astype(np.uint32), 'SCALAR'), 'material': material})
            print(self.materials[material]['name'], len(tri), 'triangles')
        self.meshes.append({'name': name, 'primitives': prims})
        self.nodes.append({'name': name, 'mesh': len(self.meshes) - 1, **node})

    def lit(self, name, paint, fill, tint=(1, 1, 1)):  # the hall's own light lies in the paint
        paint.glow = paint.base * 1.
        i = self.painted(name, paint, 'Hall')
        self.materials[i]['emissiveFactor'] = [fill * t for t in tint]
        self.materials[i]['doubleSided'] = True
        return i


def old_display(path):  # triangles in cm, uv and picture of the display that is there
    b = open(path, 'rb').read()
    n = struct.unpack('<I', b[12:16])[0]
    j, blob = json.loads(b[20:20 + n]), b[28 + n:]

    def raw(view):
        v = j['bufferViews'][view]
        return blob[v.get('byteOffset', 0):][:v['byteLength']]

    def read(i):
        a = j['accessors'][i]
        t, c = {5126: 'f4', 5125: 'u4', 5123: 'u2'}[a['componentType']], {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3}[a['type']]
        return np.frombuffer(raw(a['bufferView']), t, c * a['count'], a.get('byteOffset', 0)).reshape(-1, c)

    for m in j['meshes']:
        for p in m['primitives']:
            mat = j['materials'][p['material']]
            if mat['name'] == 'EM_Display':
                k = read(p['indices']).ravel()
                im = j['images'][j['textures'][mat['emissiveTexture']['index']]['source']]
                return (read(p['attributes']['POSITION'])[k].reshape(-1, 3, 3) * 100., read(p['attributes']['TEXCOORD_0'])[k].reshape(-1, 3, 2),
                        (raw(im['bufferView']), im['mimeType']))
    sys.exit('no EM_Display in ' + path)


# ---- Brodnack ---------------------------------------------------------------------------------------------------------
# His face is drawn on a sheet: X from the middle, Y down from above the crown, .11 cm to a point.

POINT, TOP, CROWN, FOOT = .11, 47.0, 42, 2105
SIDE = PchipInterpolator([42, 47, 60, 100, 150, 200, 250, 300, 400, 500, 600, 680, 760, 932, 1300, 2105],
                         [0, 26, 56, 112, 160, 203, 238, 268, 325, 366, 398, 424, 447, 462, 474, 540])
EYE = (116, 437, 50, 103, np.radians(27))  # middle, half width and length, lean


def smooth(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def around(t):  # t from -1 to 1 all the way round, most of it for the face
    return np.pi * (.45 * t + .55 * t ** 3)


def down(v):  # v from 0 to 1, most of it for the head
    return np.where(v < .7, CROWN + 908 * (v / .7) ** 1.15, 950 + (FOOT - 950) * (v - .7) / .3)


def eye(X, Y):  # across and along the eye, 1 on its rim
    x, y, w, h, lean = EYE
    dx, up = np.abs(X) - x, y - Y
    b = (dx * np.sin(lean) + up * np.cos(lean)) / h
    a = (dx * np.cos(lean) - up * np.sin(lean)) / w + .16 * (b * b - .4)
    return a, b


def mouth(X):
    return 652 + 26 * (np.abs(X) / 150) ** 2.4


def relief(X, Y, front):  # how far the skin stands out, cm
    x = np.abs(X)
    a, b = eye(X, Y)
    r = np.hypot(a, b)
    h = -3.0 * (1 - smooth(r, .8, 1.2)) + 1.9 * np.exp(-((r - 1.33) / .15) ** 2) * (.65 + .35 * np.clip(b, -1, 1))
    inner = smooth(-a, -.2, .6) * smooth(b, -.9, .1)
    h += .55 * np.cos((r - 1.33) * 2 * np.pi / .25) * np.exp(-((r - 1.85) / .4) ** 2) * inner
    h += 2.6 * np.exp(-(x / 30) ** 2) * smooth(Y, 290, 590) * (1 - smooth(Y, 612, 640))
    h += 1.1 * np.exp(-((x - 27) / 13) ** 2 - ((Y - 607) / 20) ** 2) - 1.8 * np.exp(-(x / 8) ** 2 - ((Y - 618) / 17) ** 2)
    m, wide = Y - mouth(X), 1 - smooth(x, 132, 172)
    h += wide * (-2.0 * np.exp(-(m / 7) ** 2) + 1.0 * np.exp(-((m + 24) / 14) ** 2) + 1.9 * np.exp(-((m - 24) / 15) ** 2))
    h += 1.4 * np.exp(-((x - 205) / 60) ** 2 - ((Y - 610) / 70) ** 2) - 1.3 * np.exp(-(x / 70) ** 2 - ((Y - 765) / 45) ** 2)
    h += .9 * np.exp(-((x - 172) / 12) ** 2 - ((Y - 690) / 45) ** 2) + 1.2 * np.exp(-(x / 150) ** 2 - ((Y - 215) / 90) ** 2)
    return h * front


def body(t, Y, plain=False):  # a point of his skin
    w, a = SIDE(Y), around(t)
    X, front = w * np.sin(a), smooth(np.cos(a), .2, .55)
    h = 0 if plain else relief(X, Y, front)
    fold = 0 if plain else np.sin(a * 9 + 2 * np.sin(a * 4)) * 1.5 * smooth(Y, 900, 1500)
    return np.stack([(X * POINT) + (h * .25 + fold) * np.sin(a), TOP - (Y - CROWN) * POINT, w * POINT * .8 * np.cos(a) + (h + fold) * np.cos(a)], -1)


def grid(p, uv):  # triangles, uv and soft normals of a sheet of points
    n = np.cross(np.gradient(p, axis=0), np.gradient(p, axis=1))
    n /= np.linalg.norm(n, axis=2, keepdims=True) + 1e-12
    out = [np.concatenate([np.stack([q[:-1, :-1], q[1:, :-1], q[1:, 1:]], 2).reshape(-1, 3, q.shape[-1]),
                           np.stack([q[:-1, :-1], q[1:, 1:], q[:-1, 1:]], 2).reshape(-1, 3, q.shape[-1])]) for q in (p, uv, n)]
    return out


def figure(across, tall):
    t, v = np.meshgrid(np.linspace(-1, 1, across), np.linspace(.0005, 1, tall))
    skin = grid(body(t, down(v)), np.stack([(t + 1) / 2, v], -1))
    eyes = []
    x, y, w, h, lean = EYE
    n = max(across // 8, 12)
    for side in (-1, 1):
        r, f = np.meshgrid(np.linspace(.001, 1.1, n // 2), np.linspace(0, 2 * np.pi, n * 2))
        a, b = r * np.cos(f), r * np.sin(f)
        s = (a - .16 * (b * b - .4)) * w
        X = side * (x + s * np.cos(lean) + b * h * np.sin(lean))
        Y = y - (b * h * np.cos(lean) - s * np.sin(lean))
        half = SIDE(Y)
        z = half * POINT * .8 * np.sqrt(1 - (X / half) ** 2) - 2.6 + 3.3 * np.sqrt(np.clip(1.22 - r * r, 0, None))
        p = np.stack([X * POINT, TOP - (Y - CROWN) * POINT, z], -1)
        tri, uv, normal = grid(p if side > 0 else p[::-1], np.stack([a * .45 + .5, .5 - b * .45], -1)[::side])
        if normal[..., 2].mean() < 0:
            tri, uv, normal = tri[:, ::-1], uv[:, ::-1], -normal[:, ::-1]
        eyes.append((tri, uv, normal))
    return skin, [np.concatenate(q) for q in zip(*eyes)]


def cloud(rng, shape, size):  # soft noise of deviation 1
    n = nd.gaussian_filter(rng.normal(0, 1, shape).astype(np.float32), size, mode=('nearest', 'wrap'))
    return (n - n.mean()) / n.std()


def paint_skin():
    p = Paint(4096, 2048, (0, 0, 0), 12)
    rng, shape = p.rng, (2048, 4096)
    t, v = np.meshgrid(np.linspace(-1, 1, 4096), np.linspace(0, 1, 2048))
    Y = down(v)
    X = SIDE(Y) * np.sin(around(t))
    front = smooth(np.cos(around(t)), .1, .5)
    x = np.abs(X)

    def mix(c, k):
        p.base[:] += (np.array(c, np.float32) - p.base) * np.clip(k, 0, 1)[..., None].astype(np.float32)

    big, mid = cloud(rng, shape, (60, 110)), cloud(rng, shape, (14, 28))
    fine = cloud(rng, shape, (3, 6))
    net = np.exp(-(cloud(rng, shape, (13, 28)) / .12) ** 2)
    web = np.exp(-(cloud(rng, shape, (6, 13)) / .13) ** 2)
    hue = smooth(big, -.6, .6)[..., None]
    p.base[:] = np.array((20, 58, 112)) * (1 - hue) + np.array((44, 54, 128)) * hue
    p.base *= (1 + .16 * mid + .05 * fine)[..., None]
    veins = (np.array((92, 158, 214)) * (1 - hue) + np.array((146, 130, 222)) * hue)
    k = np.clip(net * .75 + web * .45, 0, .85) * smooth(mid + big * .5, -1.3, .8)
    p.base += (veins - p.base) * k[..., None]
    mix((92, 96, 118), .5 * front * np.exp(-((Y - 90) / 45) ** 2) * smooth(mid, -.5, 1))
    # the ochre of the brow runs out in rays, and down between the eyes
    way = np.arctan2(x, 330 - Y)
    rays = np.sin(way * 46 + mid * .9) * .5 + .5
    far = np.hypot(x / 1.12, (Y - 235) / .82)
    brow = 1 - smooth(far + (rays - .5) * 75 + mid * 9, 88, 205)
    mix((226, 178, 88), brow * .95 * front * (1 - smooth(Y, 300, 420) * smooth(x, 25, 70)))
    bridge = np.exp(-(x / (34 + 22 * smooth(Y, 430, 620))) ** 2) * smooth(Y, 280, 380) * (1 - smooth(Y, 600, 660))
    mix((228, 176, 108), bridge * front)
    face = np.exp(-(x / 175) ** 4) * smooth(Y + mid * 10, 500, 580) * (1 - smooth(Y + mid * 13 + x * .12, 672, 745))
    mix((212, 164, 152), face * .9 * front)
    mix((168, 160, 166), np.exp(-((x - 165) / 45) ** 2 - ((Y - 655) / 60) ** 2) * .6 * front * smooth(mid, -1, 1))
    a, b = eye(X, Y)
    r = np.hypot(a, b)
    lines = np.cos((r - 1.33) * 2 * np.pi / .25) * np.exp(-((r - 1.85) / .4) ** 2) * smooth(-a, -.2, .6) * smooth(b, -.9, .1)
    p.base *= (1 + .5 * np.clip(lines, -1, .3) * front)[..., None]
    mix((84, 96, 122), np.exp(-((r - 1.33) / .17) ** 2) * .85 * front)
    mix((10, 14, 30), (1 - smooth(r, 1.04, 1.2)) * front)
    m, wide = Y - mouth(X), 1 - smooth(x, 135, 168)
    mix((214, 176, 166), np.exp(-((m - 24) / 15) ** 2) * wide * front * .85)
    mix((14, 18, 44), np.exp(-(m / 7) ** 2) * wide * front)
    mix((26, 34, 82), np.exp(-(x / 9) ** 2 - ((Y - 618) / 18) ** 2) * front)
    mix((8, 18, 40), np.exp(-(x / 62) ** 2 - ((Y - 768) / 42) ** 2) * .85 * front)
    mix((20, 26, 48), smooth(Y, 1000, 1300) * .75)
    p.base[:] = np.clip(p.base, 3, 235)
    p.high[:] = k * 1.6 + fine * .16 + mid * .9 + lines * 1.2
    p.shine[:] = np.clip(118 + mid * 14 - k * 20, 70, 190)
    return p


def paint_eyes():
    p = Paint(512, 512, (60, 8, 4), 4, False)
    y, x = np.mgrid[0:512, 0:512] / 255.5 - 1
    r = np.hypot(x, y) / .9
    n = cloud(p.rng, (512, 512), 5) * .5 + cloud(p.rng, (512, 512), 16) * .5
    hot = np.clip(1.05 - np.hypot(x * 1.2 + .1, y * .8 + .1) + n * .10, 0, 1)
    edge = 1 - smooth(r, .82, 1.04)
    p.glow[..., 0] = (120 + 135 * smooth(hot, 0, .6)) * (.12 + .88 * edge)
    p.glow[..., 1] = (14 + 138 * hot ** 1.4) * edge
    p.glow[..., 2] = (8 + 100 * hot ** 2.4) * edge
    p.shine[:] = 60
    return p


# ---- the hall ---------------------------------------------------------------------------------------------------------

def brick(x0, x1, y0, y1, z0, z1):
    c = np.array([(x, y, z) for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))], float)
    return hexa(c)


def hexa(c):  # eight corners: a back face and a front face, each anticlockwise seen from the front
    f = [(4, 5, 6, 7), (3, 2, 1, 0), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    return np.array([t for a, b, d, e in f for t in ((c[a], c[b], c[d]), (c[a], c[d], c[e]))])


def girder(points, thick, z0, z1):  # a bent beam in a plane of constant z
    p, out = np.array(points, float), []
    d = np.gradient(p, axis=0)
    n = np.stack([-d[:, 1], d[:, 0]], 1) / np.linalg.norm(d, axis=1, keepdims=True) * thick / 2
    for i in range(len(p) - 1):
        ring = [p[i] - n[i], p[i + 1] - n[i + 1], p[i + 1] + n[i + 1], p[i] + n[i]]
        out.append(hexa(np.array([(*q, z) for z in (z0, z1) for q in ring])))
    return np.concatenate(out)


def turned(tri, yaw, x, y, z):
    a = np.radians(yaw)
    r = np.array([(np.cos(a), 0, -np.sin(a)), (0, 1, 0), (np.sin(a), 0, np.cos(a))])
    return tri @ r + [x, y, z]


def sheet_of(corners):  # one picture on four corners: lower left, lower right, upper right, upper left
    a, b, c, d = np.array(corners, float)
    return np.array([(a, b, c), (a, c, d)]), np.array([((0, 1), (1, 1), (1, 0)), ((0, 1), (1, 0), (0, 0))], float)


def glyph(p, x, y, s, colour):  # a sign of Chodak writing: strokes on a grid of three by four
    q = max(s // 7, 1)
    for _ in range(p.rng.integers(3, 6)):
        i, j = p.rng.integers(0, 3), p.rng.integers(0, 4)
        if p.rng.random() < .5:
            p.box(x + i * s / 3, x + i * s / 3 + q, y + j * s / 4, y + min(j + 2, 4) * s / 4, glow=colour)
        else:
            p.box(x, x + 2 * s / 3 + q, y + j * s / 4, y + j * s / 4 + q, glow=colour)


def paint_screen(w, h, seed, great=False):
    p = Paint(w, h, (3, 5, 5), seed, False)
    green, gold = np.array((40, 190, 110)), np.array((255, 165, 30))
    s = h // 16
    for x in range(s, w - s, int(s * 1.1)):
        if p.rng.random() < .85:
            glyph(p, x, s * .6, s * .85, gold * p.rng.uniform(.4, 1))
            glyph(p, x, h - s * 1.5, s * .85, gold * p.rng.uniform(.4, 1))
    edge = w // 5
    for x0 in (s, w - edge):
        for y in range(2 * s, h - 2 * s, max(s // 3, 3)):
            p.box(x0, x0 + edge - s, y, y + max(s // 12, 1), glow=green * p.rng.uniform(.35, .9))
        y = p.rng.uniform(3, 9) * s
        p.box(x0, x0 + edge - s, y, y + s, glow=green * .9)
    if great:  # a chart of the way ahead: rings, a course and a planet's disc
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        d = np.hypot(xx - w * .5, (yy - h * .5) * 1.7)
        for r in (.10, .19, .28):
            p.glow += np.exp(-((d - r * w) / (w / 700)) ** 2)[..., None] * green * .8
        q = np.hypot(xx - w * .44, yy - h * .55) / (h * .17)
        p.glow += (np.clip(1 - q * q, 0, 1) ** .5 * (.55 + .45 * np.clip((w * .5 - xx) / (h * .2), -1, 1)))[..., None] * np.array((60, 170, 70))
        line = np.abs(yy - (h * .75 - (xx - w * .25) * .5 * h / w))
        p.glow += (np.exp(-(line / (h / 300)) ** 2) * (xx > w * .25) * (xx < w * .75))[..., None] * gold
    else:
        for i in range(5):
            y = (3 + i * 2.1) * s
            p.box(edge + s, edge + s + p.rng.uniform(.2, .55) * w, y, y + s, glow=(gold if i % 2 else green) * p.rng.uniform(.5, 1))
    p.glow = np.clip(p.glow, 0, 255)
    return p


def paint_metal(colour, seed):
    p = Paint(1024, 1024, colour, seed)
    for x in range(0, 1024, 256):  # tall panels with a deep joint, and a band across them
        p.box(x, x + 256, 0, 1024, tone=1 + p.rng.normal(0, .05))
        p.box(x, x + 9, 0, 1024, tone=.35, high=-5)
        p.box(x + 9, x + 13, 0, 1024, tone=1.4)
    for y in (0, 330, 700):
        p.box(0, 1024, y, y + 8, tone=.4, high=-5)
        p.box(0, 1024, y + 8, y + 11, tone=1.35)
    for i in range(9):  # hatches
        x, y = p.rng.integers(0, 4) * 256 + 50, p.rng.uniform(40, 900)
        p.box(x, x + 160, y, y + p.rng.uniform(24, 90), tone=p.rng.uniform(.72, .9), high=-3)
    p.weather(.06, .035)
    p.shine[:] = 140
    return p


def paint_floor(lamps):  # seen from above; it carries the pools of light below the lamps
    w, h = 2048, 2048
    p = paint_metal((62, 68, 72), 21)
    base = np.tile(p.base, (2, 2, 1))[:h, :w]
    p = Paint(w, h, (0, 0, 0), 22, False)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    X, Z = LEFT + (RIGHT - LEFT) * xx / w, BACK * (1 - yy / h)
    light = np.full((h, w), .35, np.float32)
    for z in lamps:
        light += .8 * np.exp(-((Z - z) / 75) ** 2 - ((X - AXIS) / 420) ** 2)
    light += .5 * np.exp(-((Z - BACK) / 160) ** 2 - ((X - AXIS) / 330) ** 2)
    p.base[:] = base * light[..., None]
    return p


def hall(m, skin, eyes_of):
    lamps = [-230, -490, -750, -1010]
    near = m.lit('Girder', paint_metal((124, 130, 132), 31), .22, (.9, 1, 1.05))
    deep = m.lit('Wall', paint_metal((66, 74, 78), 32), .20, (.8, 1, 1.1))
    floor = m.lit('Floor', paint_floor(lamps), .42, (.9, 1, 1.05))
    dark = m.plain('Dark', (.03, .033, .036))
    lamp = m.plain('Lamps', (.5, .5, .5), (.5, .64, .72), 'Lamps')
    screens = [m.painted('Screen%d' % i, paint_screen(1024, 512, 50 + i), 'Screens') for i in range(3)]
    great = m.painted('Great_screen', paint_screen(2048, 1024, 60, True), 'Screens')
    of = {}

    def add(material, tri, uv=None, normal=None):
        of.setdefault(material, []).append((tri, box_map(tri, 260.) if uv is None else uv, creased(tri) if normal is None else normal))

    # the window's reveal
    x0, x1, y0, y1 = WINDOW
    for b in ((x0 - 14, x0, y0 - 14, y1 + 14), (x1, x1 + 14, y0 - 14, y1 + 14), (x0, x1, y0 - 14, y0), (x0, x1, y1, y1 + 14)):
        add(near, brick(*b, -9, -.2))
    # shell: floor, roof, side walls and the far wall
    add(floor, *sheet_of([(LEFT, FLOOR, 0), (RIGHT, FLOOR, 0), (RIGHT, FLOOR, BACK), (LEFT, FLOOR, BACK)]))
    add(deep, brick(LEFT, RIGHT, ROOF, ROOF + 20, BACK, -10))
    add(deep, brick(LEFT - 20, LEFT, FLOOR, ROOF, BACK, -10))
    add(deep, brick(RIGHT, RIGHT + 20, FLOOR, ROOF, BACK, -10))
    add(deep, brick(LEFT, RIGHT, FLOOR, ROOF, BACK - 20, BACK))
    # girders that span the hall, a lamp below each and struts between them
    for z in lamps:
        half = [(-760, FLOOR), (-735, 60), (-640, 190), (-430, 262), (0, 285)]
        span = [(AXIS + x, y) for x, y in half] + [(AXIS - x, y) for x, y in half[-2::-1]]
        add(near, girder(span, 46, z - 20, z + 20))
        add(near, girder([(x, y + (14 if y > 0 else 0)) for x, y in span], 26, z - 32, z + 32))
        for x in (-330, -110, 110, 330):
            add(lamp, brick(AXIS + x - 80, AXIS + x + 80, 243 - abs(x) * .035, 249 - abs(x) * .035, z - 9, z + 9))
        for x in (-700, 690):
            add(lamp, brick(AXIS + x, AXIS + x + 10, -90, 40, z + 20, z + 23))
    for x in (-560, -220, 220, 560):
        add(near, brick(AXIS + x - 12, AXIS + x + 12, 268 - abs(x) * .1, 292 - abs(x) * .1, BACK, -120))
    # the great screen on the far wall, framed, with narrow ones beside it
    add(near, brick(AXIS - 330, AXIS + 330, -92, 212, BACK, BACK + 14))
    add(great, *sheet_of([(AXIS - 308, -74, BACK + 16), (AXIS + 308, -74, BACK + 16), (AXIS + 308, 194, BACK + 16), (AXIS - 308, 194, BACK + 16)]))
    for i, x in enumerate((-560, 430)):
        add(near, brick(AXIS + x - 10, AXIS + x + 140, -60, 170, BACK, BACK + 12))
        add(screens[i], *sheet_of([(AXIS + x, -50, BACK + 14), (AXIS + x + 130, -50, BACK + 14), (AXIS + x + 130, 160, BACK + 14), (AXIS + x, 160, BACK + 14)]))
    # stations along both walls
    for i, z in enumerate((-360, -620, -880, -1140)):
        for side, x in ((1, LEFT), (-1, RIGHT)):
            add(deep, brick(*sorted((x, x + side * 95)), FLOOR, -95, z - 95, z + 95))
            a = [(x + side * 92, -92, z + 85), (x + side * 92, -92, z - 85), (x + side * 40, -45, z - 85), (x + side * 40, -45, z + 85)]
            b = [(x + side * 6, -20, z + 85), (x + side * 6, -20, z - 85), (x + side * 6, 95, z - 85), (x + side * 6, 95, z + 85)]
            for n, q in enumerate((a, b)):
                add(screens[(i + n) % 3], *sheet_of(q if side > 0 else [q[1], q[0], q[3], q[2]]))
    # the raised deck in the middle, its rail, and desks that stand free
    disc = lathe(np.array([(0, 34), (250, 34), (262, 26), (262, 0)], float), 72)[0]
    add(near, disc + [AXIS, FLOOR, -820])
    ring = lathe(np.array([(266, 20), (268, 20), (268, 14), (266, 14)], float), 72)[0]
    add(lamp, ring + [AXIS, FLOOR, -820])
    desk = np.concatenate([brick(-85, 85, 0, 62, -26, 26), brick(-95, 95, 62, 70, -34, 34)])
    slope = sheet_of([(-86, 71, 32), (86, 71, 32), (86, 104, -26), (-86, 104, -26)])
    back = hexa(np.array([(-90, 68, -34), (90, 68, -34), (90, 106, -34), (-90, 106, -34), (-90, 68, 34), (90, 68, 34), (90, 104, -28), (-90, 104, -28)], float))
    crew, crew_eyes = eyes_of
    people = []
    for i, (x, z, yaw, lift) in enumerate(((-455, -560, 205, 0), (-190, -640, 160, 0), (AXIS, -800, 182, 34), (-700, -760, 235, 0))):
        for t in (desk, back):
            t = turned(t, yaw, x, FLOOR + lift, z)
            add(deep, t, box_map(t, 110.))
        add(screens[i % 3], turned(slope[0], yaw, x, FLOOR + lift, z), slope[1])
        a = np.radians(yaw)
        people.append((x + np.sin(a) * 95, FLOOR + lift, z + np.cos(a) * 95, yaw + 180 + (18, -25, 0, 30)[i]))
    foot = crew[0][..., 1].min()
    for i, (x, y, z, yaw) in enumerate(people):
        for material, (tri, uv, normal) in zip((skin[0], skin[1][i]), (crew, crew_eyes)):
            add(material, turned((tri - [0, foot, 0]) * .86, yaw, x, y, z), uv, turned(normal, yaw, 0, 0, 0))
    return [(*[np.concatenate(q) for q in zip(*[(t, u) for t, u, _ in v])], k, np.concatenate([n for _, _, n in v])) for k, v in of.items()], dark


def build(path):
    tri, uv, picture = old_display(path)
    m = Room()
    m.materials.append({'name': 'EM_Display', 'emissiveTexture': m.picture(picture), 'emissiveFactor': [1, 1, 1],
                        'extensions': {'KHR_materials_emissive_strength': {'emissiveStrength': 1.7}},
                        'pbrMetallicRoughness': {'baseColorFactor': [.004, .005, .006, 1], 'metallicFactor': 0, 'roughnessFactor': 1}})
    m.extensions = ['KHR_materials_emissive_strength']
    skin = m.painted('Skin', paint_skin(), 'Skin_light')
    m.materials[skin]['emissiveFactor'] = [.05, .055, .06]
    m.materials[skin]['emissiveTexture'] = m.materials[skin]['pbrMetallicRoughness']['baseColorTexture']
    eyes = m.painted('Eyes', paint_eyes(), 'Eyes')
    body_, eyes_ = figure(440, 460)
    crew = []
    for i in range(4):  # everyone blinks in his own time
        m.materials.append({**m.materials[eyes], 'name': 'Eyes_Crew_%d' % (i + 1), 'extras': {'afu_emission': 'Eyes_Crew_%d' % (i + 1)}})
        crew.append(len(m.materials) - 1)
    parts, dark = hall(m, (skin, crew), figure(72, 90))
    at = np.array([2., 0, -86])
    parts += [(tri, uv, 0), (body_[0] + at, body_[1], skin, body_[2]), (eyes_[0] + at, eyes_[1], eyes, eyes_[2])]
    m.mesh('Bridge', parts)
    m.save(path, 'Chodak-Bridge', 'Made for OpenAFU', 'build_chodak_bridge.py')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit('python build_chodak_bridge.py <cinematic.glb>')
    build(sys.argv[1])
