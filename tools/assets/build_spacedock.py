# SPDX-License-Identifier: GPL-3.0-or-later
# By Scavanger (https://github.com/Scavanger), from pull request 28.
# Makes the three models of the starbase film (basarriv), all from scratch. Needs numpy, scipy and Pillow.
#
#   python build_spacedock.py station <out cinematic.glb>
#   python build_spacedock.py gate <out cinematic.glb>
#   python build_spacedock.py shuttle <out cinematic.glb>
#
# station: the whole starbase, turned from the outline that was measured in the film, with its aerials and pods. Its map
# is painted here: plating, and windows that are lit one by one like those of the ships.
# gate: the roof around the spacedock doors as the film's second shot shows it close up, with two sliding doors and the
# hall behind them. Its plan is in widths of the doorway: x to the right, y up the slope, z out.
# shuttle: the small craft that crosses the hall; the film shows only a few dark points, so its shape is our own.
import io, json, struct, sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd

METRES = 47.0  # a unit of the station's plan
GATE = 1000.0  # the doorway's width
LAMPS = np.array([[255, 222, 170], [255, 238, 208], [226, 236, 255]], np.float32)


class Paint:  # colour, light, height (points deep) and roughness on a map; x may wrap round
    def __init__(self, w, h, colour, seed, wrap=True):
        self.w, self.h, self.wrap = w, h, wrap
        self.rng = np.random.default_rng(seed)
        self.base = np.empty((h, w, 3), np.float32)
        self.base[:] = colour
        self.glow = np.zeros((h, w, 3), np.float32)
        self.high = np.zeros((h, w), np.float32)
        self.shine = np.full((h, w), 165, np.float32)
        self.lamps = LAMPS

    def spans(self, x0, x1):
        x0, x1 = int(round(x0)), max(int(round(x1)), int(round(x0)) + 1)
        if not self.wrap:
            return [slice(max(x0, 0), min(x1, self.w))] if x1 > 0 and x0 < self.w else []
        if x1 - x0 >= self.w:
            return [slice(0, self.w)]
        x1 -= x0 // self.w * self.w
        x0 %= self.w
        return [slice(x0, min(x1, self.w))] + ([slice(0, x1 - self.w)] if x1 > self.w else [])

    def box(self, x0, x1, y0, y1, colour=None, tone=None, high=None, glow=None, shine=None):
        y0, y1 = max(int(round(y0)), 0), min(max(int(round(y1)), int(round(y0)) + 1), self.h)
        if y1 <= y0:
            return
        for s in self.spans(x0, x1):
            if colour is not None:
                self.base[y0:y1, s] = colour
            if tone is not None:
                self.base[y0:y1, s] *= tone
            if high is not None:
                self.high[y0:y1, s] = high
            if glow is not None:
                self.glow[y0:y1, s] = glow
            if shine is not None:
                self.shine[y0:y1, s] = shine

    def plates(self, x0, x1, y0, y1, wide, tall, spread=.07, groove=.8, seam=1):  # rows of plates of uneven size
        y = y0
        while y < y1:
            h = min(self.rng.uniform(*tall), y1 - y)
            x = x0
            while x < x1:
                w = min(self.rng.uniform(*wide), x1 - x)
                self.box(x, x + w, y, y + h, tone=1 + self.rng.normal(0, spread))
                self.box(x, x + seam, y, y + h, tone=groove, high=-1.5)
                x += w
            self.box(x0, x1, y, y + seam, tone=groove, high=-1.5)
            y += h

    def ribs(self, x0, x1, y0, y1, count, tone=.72, width=2):  # upright lines
        for x in self.rng.uniform(x0, x1, count):
            a, b = np.sort(self.rng.uniform(y0, y1, 2))
            self.box(x, x + self.rng.uniform(1, width), a, b, tone=self.rng.uniform(tone, .95), high=-1)

    def windows(self, x0, x1, y0, y1, step, size, home=.6, bright=1., crowd=.25, dim=.45):  # some lit, some dark
        nx, ny = max(int((x1 - x0) / step[0] + .01), 1), max(int((y1 - y0) / step[1] + .01), 1)
        luck = self.rng.random((ny, nx)) + nd.gaussian_filter(self.rng.normal(0, 1, (ny, nx)), (.6, 1.6)) * crowd * 2.4
        for j in range(ny):
            for i in range(nx):
                x, y = x0 + (i + .5) * step[0] - size[0] / 2, y0 + (j + .5) * step[1] - size[1] / 2
                if luck[j, i] < home:
                    c = self.lamps[self.rng.choice(3, p=[.5, .33, .17])] * self.rng.uniform(dim, 1) * bright
                    self.box(x, x + size[0], y, y + size[1], colour=c * .3 + 20, high=-1, glow=c, shine=60)
                else:
                    self.box(x, x + size[0], y, y + size[1], colour=(26, 29, 30), high=-1, shine=60)

    def weather(self, amount=.05, streak=.05):  # stains, and streaks that run down
        n = self.rng.normal(0, 1, (self.h // 8, self.w // 8)).astype(np.float32)
        mode = ('nearest', 'wrap')
        big, run = nd.gaussian_filter(n, 14, mode=mode), nd.gaussian_filter(n, (22, .7), mode=mode)
        n = 1 + amount * big / big.std() + streak * run / run.std()
        n = np.array(Image.fromarray(n).resize((self.w, self.h), Image.BICUBIC))
        fine = 1 + self.rng.normal(0, .018, (self.h, self.w)).astype(np.float32)
        self.base *= (n * fine)[..., None]

    def pictures(self, bump=1.3):
        h = nd.gaussian_filter(self.high, .6, mode=('nearest', 'wrap' if self.wrap else 'nearest')) * bump
        dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / 2
        dy = np.gradient(h, axis=0)
        n = np.stack([-dx, dy, np.ones_like(h)], -1)
        n = (n / np.linalg.norm(n, axis=2, keepdims=True) * .5 + .5) * 255
        rough = np.stack([np.zeros_like(h), self.shine, np.full_like(h, 25)], -1)
        small = (max(self.w // 2, 1), max(self.h // 2, 1))
        return {'base': jpeg(self.base, 90), 'normal': jpeg(n, 92, small), 'rough': jpeg(rough, 88, small), 'glow': png(self.glow)}


def image(a, size=None):
    im = Image.fromarray(a.clip(0, 255).astype('u1'))
    return im.resize(size, Image.LANCZOS) if size else im


def jpeg(a, quality, size=None):
    out = io.BytesIO()
    image(a, size).save(out, 'JPEG', quality=quality, subsampling=0)
    return out.getvalue(), 'image/jpeg'


def png(a):  # few colours are enough for lamps, and keep the file small
    out = io.BytesIO()
    image(np.round(a / 8) * 8).save(out, 'PNG', optimize=True)
    return out.getvalue(), 'image/png'


def creased(tri, angle=38):  # normals: smooth across edges flatter than this
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    unit = n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-12)
    _, key = np.unique(np.round(tri.reshape(-1, 3), 2), axis=0, return_inverse=True)
    key = key.ravel()
    order = np.argsort(key, kind='stable')
    ends = np.r_[np.nonzero(np.diff(key[order]))[0] + 1, len(order)]
    out, a, limit = np.empty((len(key), 3)), 0, np.cos(np.radians(angle))
    for b in ends:
        c = order[a:b]
        f = c // 3
        near = unit[f] @ unit[f].T > limit
        out[c] = near @ n[f]
        a = b
    return (out / (np.linalg.norm(out, axis=1, keepdims=True) + 1e-12)).reshape(-1, 3, 3)


class Model:
    def __init__(self):
        self.blob, self.views, self.accessors, self.meshes, self.materials = b'', [], [], [], []
        self.images, self.textures, self.nodes, self.animations = [], [], [], []

    def store(self, data):
        self.blob += b'\0' * (-len(self.blob) % 4)
        self.views.append({'buffer': 0, 'byteOffset': len(self.blob), 'byteLength': len(data)})
        self.blob += data
        return len(self.views) - 1

    def accessor(self, a, kind, **more):
        self.accessors.append({'bufferView': self.store(a.tobytes()), 'componentType': 5126 if a.dtype == np.float32 else 5125,
                               'count': len(a), 'type': kind, **more})
        return len(self.accessors) - 1

    def picture(self, data):
        self.images.append({'bufferView': self.store(data[0]), 'mimeType': data[1]})
        self.textures.append({'source': len(self.images) - 1, 'sampler': 0})
        return {'index': len(self.textures) - 1}

    def painted(self, name, paint, group):
        p = {k: self.picture(v) for k, v in paint.pictures().items()}
        self.materials.append({'name': name, 'normalTexture': p['normal'], 'emissiveTexture': p['glow'],
                               'emissiveFactor': [1, 1, 1], 'extras': {'afu_emission': group},
                               'pbrMetallicRoughness': {'baseColorTexture': p['base'], 'metallicRoughnessTexture': p['rough']}})
        return len(self.materials) - 1

    def shining(self, name, paint, group, share=.86):  # lit evenly from within: the paint is the light
        self.materials.append({'name': name, 'doubleSided': True, 'emissiveTexture': self.picture(jpeg(np.maximum(paint.glow, paint.base * share), 92)),
                               'emissiveFactor': [1, 1, 1], 'extras': {'afu_emission': group},
                               'pbrMetallicRoughness': {'baseColorFactor': [.03, .035, .035, 1], 'metallicFactor': 0, 'roughnessFactor': .8}})
        return len(self.materials) - 1

    def plain(self, name, colour, glow=None, group=None, rough=.65):
        m = {'name': name, 'doubleSided': True, 'pbrMetallicRoughness': {'baseColorFactor': [*colour, 1], 'metallicFactor': .1, 'roughnessFactor': rough}}
        if glow:
            m['emissiveFactor'] = [min(c, 1) for c in glow]
        if group:
            m['extras'] = {'afu_emission': group}
        self.materials.append(m)
        return len(self.materials) - 1

    def mesh(self, name, parts, parent=None, **node):  # parts: (triangles, uv, material)
        prims = []
        for tri, uv, material in parts:
            v = np.concatenate([tri, creased(tri), uv], 2).reshape(-1, 8).astype(np.float32)
            one, index = np.unique(v, axis=0, return_inverse=True)
            a = {'POSITION': self.accessor(one[:, :3], 'VEC3', min=one[:, :3].min(0).tolist(), max=one[:, :3].max(0).tolist()),
                 'NORMAL': self.accessor(one[:, 3:6], 'VEC3'), 'TEXCOORD_0': self.accessor(one[:, 6:], 'VEC2')}
            prims.append({'attributes': a, 'indices': self.accessor(index.ravel().astype(np.uint32), 'SCALAR'), 'material': material})
            print(name, self.materials[material]['name'], len(tri), 'triangles')
        self.meshes.append({'name': name, 'primitives': prims})
        self.nodes.append({'name': name, 'mesh': len(self.meshes) - 1, **node})
        return len(self.nodes) - 1

    def save(self, path, name, credit, maker='build_spacedock.py'):
        lod = len(self.nodes)
        self.nodes += [{'name': 'LOD0', 'children': list(range(lod))}, {'name': name, 'children': [lod]}]
        self.blob += b'\0' * (-len(self.blob) % 4)
        j = {'asset': {'version': '2.0', 'generator': 'OpenAFU tools/assets/' + maker, 'copyright': credit},
             'scene': 0, 'scenes': [{'nodes': [lod + 1]}], 'nodes': self.nodes, 'meshes': self.meshes, 'materials': self.materials,
             'images': self.images, 'textures': self.textures, 'accessors': self.accessors, 'bufferViews': self.views,
             'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}], 'buffers': [{'byteLength': len(self.blob)}]}
        if self.animations:
            j['animations'] = self.animations
        if getattr(self, 'extensions', None):
            j['extensionsUsed'] = self.extensions
        s = json.dumps(j, separators=(',', ':')).encode()
        s += b' ' * (-len(s) % 4)
        with open(path, 'wb') as f:
            f.write(b'glTF' + struct.pack('<II', 2, 28 + len(s) + len(self.blob)) + struct.pack('<I', len(s)) + b'JSON' + s)
            f.write(struct.pack('<I', len(self.blob)) + b'BIN\0' + self.blob)
        print(path, '%.1f MB' % ((28 + len(s) + len(self.blob)) / 1e6))


# ---- the station ------------------------------------------------------------------------------------------------------

# the outline of the film's station, from the top down: radius and height
KINK, RIM = np.array([74.6, 56.2]), np.array([97.5, 5.6])
BULGE = [KINK + (RIM - KINK) * t + np.array([.911, .412]) * 14 * t * (1 - t) for t in np.linspace(0, 1, 9)]
BALL = [(52.4 * np.cos(a), -182.5 + 52.4 * np.sin(a)) for a in np.radians(np.linspace(49.5, -68, 26))]
OUTLINE = np.array([(0, 209), (43.5, 208.6), (45.5, 205), (45.5, 200.8), (65.1, 200.5), (174.1, 159.9), (183.3, 148), (178, 144.5), (117.9, 143.7), (51.5, 108.9),
                    (51.3, 74.5), *BULGE, (88, -6), (43.1, -17), (45.2, -94.7), (36.7, -104.8), *BALL, (14, -234), (0, -236)], float)
WAY = np.r_[0, np.cumsum(np.linalg.norm(np.diff(OUTLINE, axis=0), axis=1))] - 5.5  # the way along it (the roof's edge is at 182.2)
MAPS = {'Roof': (36, 200.5, 4096, 2048), 'Body': (195, 522, 4096, 4096), 'Stem': (512, 776, 2048, 4096)}  # way from, to; size
PARTS = {'Roof': (1, 6), 'Body': (6, 19), 'Stem': (19, len(OUTLINE) - 1)}  # stretches of the outline


def lathe(points, steps=256, ways=None, name=None):  # uv: a quarter of the way round is one map wide, down it follows the outline
    a = np.linspace(0, 2 * np.pi, steps + 1)
    ring = np.stack([np.sin(a), 0 * a, np.cos(a)], 1)
    lo, hi = MAPS[name][:2] if name else (0, 1)
    ways = [0] * len(points) if ways is None else ways
    tri, uv = [], []
    for (r0, y0), (r1, y1), w0, w1 in zip(points[:-1], points[1:], ways[:-1], ways[1:]):
        p, q = ring * r0 + [0, y0, 0], ring * r1 + [0, y1, 0]
        s, t = (np.stack([a / (np.pi / 2), 0 * a + (w - lo) / (hi - lo)], 1) for w in (w0, w1))
        tri += [np.stack([p[:-1], q[:-1], q[1:]], 1), np.stack([p[:-1], q[1:], p[1:]], 1)]
        uv += [np.stack([s[:-1], t[:-1], t[1:]], 1), np.stack([s[:-1], t[1:], s[1:]], 1)]
    tri, uv = np.concatenate(tri), np.concatenate(uv)
    size = np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1)
    return tri[size > 1e-7], uv[size > 1e-7]


def ellipsoid(x, y, z, r, h, steps=40):
    t = np.radians(np.linspace(90, -90, 17))
    return lathe(np.stack([r * np.cos(t), h * np.sin(t)], 1), steps)[0] + [x, y, z]


def mast(x, z, y, tall, thick, up=1):  # an aerial in three steps
    p = np.array([(0, 1), (.10, .999), (.16, .62), (.42, .60), (.5, .34), (.85, .32), (1, 0)]) * [thick, tall]
    return (lathe(p, 14)[0] if up > 0 else lathe(p[::-1] * [1, -1], 14)[0]) + [x, y, z]


def paint_station(name):
    lo, hi, w, h = MAPS[name]
    p = Paint(w, h, (128, 140, 133), {'Roof': 3, 'Body': 5, 'Stem': 8}[name])
    X, Y = w / 90, h / (hi - lo)

    def box(d0, d1, s0, s1, **k):
        p.box(d0 * X, d1 * X, (s0 - lo) * Y, (s1 - lo) * Y, **k)

    def row(d0, d1, s0, s1, step, size, **k):  # windows, by degrees and way
        p.windows(d0 * X, d1 * X, (s0 - lo) * Y, (s1 - lo) * Y, (step[0] * X, step[1] * Y), (max(size[0] * X, 2), max(size[1] * Y, 2)), **k)

    def groups(s0, s1, step, size, part, wide=(3, 11), **k):  # a broken row all the way round
        d = p.rng.uniform(0, 3)
        while d < 89:
            e = min(d + p.rng.uniform(*wide), 90)
            if p.rng.random() < part:
                row(d, e, s0, s1, step, size, **k)
            d = e + p.rng.uniform(.8, 3)

    p.plates(0, w, 0, h, (w / 60, w / 14), (h / 90, h / 30), .035, .86)
    p.plates(0, w, 0, h, (w / 200, w / 50), (h / 260, h / 90), .025, .93)
    p.weather(.04, .045)
    if name == 'Roof':
        box(0, 90, 36, 46.6, tone=1.35)
        groups(42.6, 44.6, (1.5, 2), (.8, .9), .8, home=.7)
        for s in (46.7, 57):
            box(0, 90, s, s + .7, tone=.6, high=-3)
        for s in (84, 107, 134, 147, 178):
            box(0, 90, s, s + .7, tone=.62, high=-3)
        for d in np.arange(0, 90, 11.25):
            box(d + 4, d + 4.25, 76, 104, tone=.6, high=-3)
        p.base *= np.array([.80, .80, .81], np.float32)
        for s, tall, part in ((111.5, 4, .45), (121.5, 3, .5), (127, 4.4, .65), (138, 6.6, .6), (151.5, 7.5, .55), (162, 3.4, .5), (171, 3.6, .6), (97, 2, .3)):
            groups(s, s + tall, (.5, 1.9 if tall > 5 else tall / 2), (.28, .8), part, (3, 9), home=.72)
        groups(88, 178, (1.4, 5.5), (.2, .45), .8, (6, 16), home=.13, dim=.2, bright=.7)  # single cabins
        for d in (20,):  # the doors, a pair to each quarter
            box(d - 1.2, d + 7, 147, 179.5, tone=.8, high=0, glow=0)
            box(d, d + 5.8, 149.5, 177.5, colour=(38, 34, 32), high=-6, glow=0, shine=190)
            for x in (d + .3, d + 3.1):
                box(x + 1.4, x + 2.4, 152.5, 167, colour=(84, 44, 24), high=-5)
                box(x + .2, x + 2.4, 152.5, 156, colour=(84, 44, 24), high=-5)
            box(d + 2.84, d + 2.96, 150, 177, colour=(14, 14, 14), high=-8)
            box(d - .2, d - .04, 149, 178, colour=(150, 163, 150), high=2, glow=(46, 54, 45))
        box(0, 90, 181.3, 182.4, tone=.7, high=-2)
        box(0, 90, 182.4, 198.5, tone=1.25)
        p.ribs(0, w, (182.5 - lo) * Y, (197 - lo) * Y, 420, .6, 3)
        groups(189.6, 193.2, (.38, 1.8), (.24, .85), .96, (4, 13), home=.88, crowd=.12)
        groups(184, 187, (.9, 1.5), (.18, .45), .5, home=.2, dim=.2)
    if name == 'Body':
        box(0, 90, 203, 263, tone=.8)
        box(0, 90, 232, 262, tone=.4, high=-5)
        for d in np.arange(0, 90, 7.5):  # girders across the groove
            box(d, d + .5, 232, 262, tone=1.6, high=0)
        for s in (212, 219, 227):
            box(0, 90, s, s + .8, tone=.6, high=-3)
        groups(214.5, 217.5, (.6, 1.5), (.33, .8), .5, home=.6)
        for s in (283, 306, 315, 316.5):
            box(0, 90, s, s + .7, tone=.7, high=-2)
        groups(267.6, 271, (.75, 3.4), (.5, 1.6), .6, (1.6, 6), home=.8)
        groups(275, 334, (1.8, 4.2), (.28, .5), .7, (6, 15), home=.1, dim=.2, bright=.7)
        for d in (11, 33, 56, 78):  # struts
            box(d, d + .45, 268, 292, tone=1.3, high=4)
            box(d + .45, d + .8, 268, 292, tone=.5)
        box(0, 90, 338.7, 373, tone=1.08)
        p.ribs(0, w, (339 - lo) * Y, (373 - lo) * Y, 260, .7, 3)
        groups(353.4, 356.8, (.72, 1.7), (.45, .95), .95, (6, 16), home=.82, crowd=.12)
        for d in (40, 85):
            for s in (342.5, 360):
                row(d, d + 4, s, s + 7.5, (1.35, 2.5), (.95, 1.3), home=.9, dim=.75)
                row(d + 6, d + 10, s, s + 7.5, (1.35, 2.5), (.95, 1.3), home=.9, dim=.75)
        box(0, 90, 373.1, 384.6, colour=(80, 95, 101), high=-2)  # the blue band
        p.plates(0, w, (373.4 - lo) * Y, (384 - lo) * Y, (w / 40, w / 16), (4 * Y, 6 * Y), .05, .8)
        p.ribs(0, w, (385 - lo) * Y, (428 - lo) * Y, 420, .72, 3)
        groups(403, 408.6, (.68, 1.9), (.42, 1.05), .95, (5, 14), home=.80, crowd=.15)
        groups(430, 432.8, (1.25, 2.8), (.75, 1.35), .85, (4, 13), home=.88, crowd=.1, dim=.6)
        groups(412, 427, (1.3, 2.5), (.2, .45), .6, (5, 14), home=.12, dim=.2, bright=.7)
        for i in range(3):  # small hangars
            d = 15.5 + i * 30
            box(d, d + 15, 435, 448.5, colour=(82, 88, 84), high=-5)
            for s in range(436, 448, 3):
                box(d + .5, d + 14.5, s, s + .5, tone=.6, high=-6)
                row(d + .8, d + 14, s + .9, s + 2.3, (.6, 1.4), (.34, .5), home=.28, dim=.35)
            box(d + 5, d + 10, 438.5, 445.5, colour=(104, 110, 106), high=-3)
            row(d + 5.6, d + 9.4, 440.5, 443.5, (.9, 1.5), (.55, .8), home=.8)
            box(d - .3, d + 15.3, 434.4, 435, tone=1.2, high=2)
        groups(452.6, 455.6, (1.25, 3), (.75, 1.35), .8, (4, 12), home=.85, crowd=.1, dim=.6)
        box(0, 90, 458.2, 522, tone=.9)
        for s in (459, 466, 474):
            box(0, 90, s, s + .7, tone=.6, high=-3)
    if name == 'Stem':
        p.ribs(0, w, (520 - lo) * Y, (597 - lo) * Y, 160, .7, 3)
        for s, tall, part in ((526, 2.8, .9), (544.5, 5.5, .85), (553, 3, .5), (558.5, 3.6, .55), (577, 5.2, .92), (587, 2, .4)):
            groups(s, s + tall, (.9, 1.7), (.58, .95), part, (6, 20), home=.68)
        groups(530, 595, (1.8, 4), (.35, .5), .7, (8, 20), home=.12, dim=.2, bright=.7)
        for d, s in ((3, 536), (43, 536), (49, 570), (71, 556)):
            box(d, d + 2.2, s, s + 6, tone=.45, high=-4)
        box(0, 90, 594, 595.2, tone=.6, high=-4)
        box(0, 90, 598, 667, colour=(80, 93, 100))
        p.plates(0, w, (598 - lo) * Y, (667 - lo) * Y, (w / 30, w / 9), (5 * Y, 12 * Y), .05, .85)
        groups(624.6, 627.4, (1.1, 1.4), (.7, .8), .9, (8, 24), home=.7)
        groups(612, 660, (2.2, 5), (.4, .55), .6, (8, 20), home=.12, dim=.25, bright=.7)
        groups(668.5, 672, (1.0, 1.7), (.62, .9), .9, (8, 24), home=.75)
        box(0, 90, 696, 698, colour=(52, 56, 62), high=-4)
        groups(700, 735, (2, 4.6), (.4, .55), .6, (8, 20), home=.14, dim=.3)
    return p


def station(out):
    m = Model()
    skin = {n: m.painted('Hull_' + n, paint_station(n), 'Windows_' + n) for n in MAPS}
    metal = m.plain('Fittings', (.27, .31, .29))
    lamp = m.plain('EM_Beacon', (.8, .8, .7), (1, .97, .85))
    parts = []
    for n, (a, b) in PARTS.items():
        tri, uv = lathe(OUTLINE[a:b + 1], 256, WAY[a:b + 1], n)
        parts.append((tri * METRES, uv, skin[n]))
    rng = np.random.default_rng(4)
    things, lamps = [lathe(OUTLINE[:2], 96)[0], ellipsoid(0, 208, 0, 13, 9)], []
    for k in range(4):  # four groups of aerials with a dome between each two
        a = np.radians(45 + 90 * k)
        things.append(ellipsoid(27 * np.sin(a + np.pi / 4), 208, 27 * np.cos(a + np.pi / 4), 8.5, 5.5))
        for i in range(5):
            x, z = 25 * np.sin(a) + rng.normal(0, 5), 25 * np.cos(a) + rng.normal(0, 5)
            tall = 62 * rng.uniform(.5, 1) ** 1.6
            things.append(mast(x, z, 208, tall, rng.uniform(1.4, 3)))
            if tall > 40:
                lamps.append(ellipsoid(x, 208 + tall, z, .55, .55, 10))
    for k in range(6):  # pods under the dome's rim
        a = np.radians(19 + 60 * k)
        things.append(ellipsoid(80 * np.sin(a), -9, 80 * np.cos(a), 10, 8))
    for i in range(9):  # aerials at the lower end
        x, z = rng.normal(0, 8, 2)
        tall = rng.uniform(24, 52)
        things.append(mast(x, z, -232, tall, rng.uniform(1, 2.6), -1))
        if tall > 40:
            lamps.append(ellipsoid(x, -232 - tall, z, .6, .6, 10))
    for tri, material in ((np.concatenate(things), metal), (np.concatenate(lamps), lamp)):
        parts.append((tri * METRES, np.zeros((*tri.shape[:2], 2)), material))
    m.mesh('Station', parts)
    m.save(out, 'Spacedock', 'Made for OpenAFU')


# ---- the gate ---------------------------------------------------------------------------------------------------------

SLOPE = np.radians(24.3)
IN, UP = np.array([0, np.cos(SLOPE), -np.sin(SLOPE)]), np.array([0, np.sin(SLOPE), np.cos(SLOPE)])  # level, and upright
NEAR = (-1.1, 2.1, -1.7, 1.5)  # the part of the roof that is painted finely: x, y
# the lamps on the beam run towards the gate from both sides: place, and which of the five turns lights it
RUNNING = [(-.58 + .1055 * n, (2 + n) % 5) for n in range(-4, 8)] + [(1.06 + .1037 * n, (2 - n) % 5) for n in range(-2, 10)]


def quad(a, b, c, d, uv=((0, 1), (1, 1), (1, 0), (0, 0))):  # anticlockwise from the lower left
    p, t = np.array([a, b, c, d], float) * GATE, np.array(uv, float)
    return p[[[0, 1, 2], [0, 2, 3]]], t[[[0, 1, 2], [0, 2, 3]]]


def flat(x0, x1, y0, y1, z, area=None):
    u0, u1, v0, v1 = area or (x0, x1, y0, y1)
    uv = [((x - u0) / (u1 - u0), (v1 - y) / (v1 - v0)) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
    return quad((x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z), uv)


def block(x0, x1, y0, y1, z0, z1, area=None):  # without a back
    f = [flat(x0, x1, y0, y1, z1, area)]
    front = f[0][1]
    for a, b in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
        t, uv = quad((*a, z0), (*b, z0), (*b, z1), (*a, z1))
        f.append((t, np.broadcast_to(front.reshape(-1, 2).mean(0) * 0 + front[0, 0], uv.shape)))
    return joined(f)


def joined(f):
    return np.concatenate([t for t, _ in f]), np.concatenate([u for _, u in f])


def paint_roof():
    n = 4096
    x0, x1, y0, y1 = NEAR
    k = n / (x1 - x0)
    p = Paint(n, n, (98, 106, 101), 12, False)

    def at(a, b, c, d):
        return (a - x0) * k, (b - x0) * k, (y1 - d) * k, (y1 - c) * k

    def panel(a, b, c, d, tone=1., high=3, fine=True):
        q = at(a, b, c, d)
        p.box(q[0] - 7, q[1] + 7, q[2] - 7, q[3] + 7, tone=.45, high=-6)
        p.box(*q, colour=np.array([98, 106, 101]) * tone, high=high)
        if fine:
            p.plates(*q, (50, 190), (30, 110), .035, .85, 2)
        p.box(q[0], q[1], q[2], q[2] + 3, tone=1.25)
        p.box(q[0], q[0] + 3, q[2], q[3], tone=1.15)

    def cabins(a, b, c, d, home=.45, step=(.0215, .031), size=(.0105, .0165), **more):
        q = at(a, b, c, d)
        p.windows(*q, (step[0] * k, step[1] * k), (size[0] * k, size[1] * k), home=home, **more)

    p.plates(0, n, 0, n, (120, 420), (80, 300), .05, .7, 3)
    for a, b, c, d in ((0, .22, .14, 1.10), (.80, 1.03, .16, 1.12), (-.74, -.22, .12, .5), (1.23, 1.77, .17, .55)):  # full of cabins
        panel(a, b, c, d, 1.28, 6)
        cabins(a + .012, b - .012, c + .02, d - .02, .47)
    for a, b, c, d in ((.26, .345, .01, .37), (.375, .63, .01, .37), (.66, .775, .01, .37), (-.185, -.06, .12, .5), (.26, .775, .84, 1.15), (.3, .75, 1.18, 1.38),
                       (-1.08, -.08, .79, 1.35), (1.08, 2.08, .59, .75), (1.08, 2.08, .84, 1.42), (-1.08, -.78, .12, .5), (1.8, 2.08, .17, .55), (1.08, 1.2, .17, .55)):
        panel(a, b, c, d, 1.02)
        cabins(a + .02, b - .02, c + .03, d - .03, .17, crowd=.4)
    for a, b, c, d in ((.27, .33, .03, .36), (.69, .75, .03, .36), (-.155, -.09, .14, .48)):
        cabins(a, b, c, d, .7)
    panel(.26, .775, .60, .75)
    panel(.26, .775, .475, .57, .9)
    cabins(.28, .76, .49, .555, .62)
    for a, b, c, d in ((.26, .775, .385, .455), (.26, .775, .765, .825), (1.08, 2.1, .765, .825), (-1.1, -.08, .70, .765), (.0, 1.05, 1.40, 1.45)):
        p.box(*at(a, b, c, d), colour=(38, 40, 44), high=-10)
    panel(-1.08, -.08, .53, .68)
    # below the beam: plain plates with fine upright dashes, and a few cabins further out
    for a, b, tone in ((-.40, -.02, .92), (1.035, 1.42, 1.12)):
        panel(a, b, -1.72, -.09, tone)
        q = at(a + .01, b - .01, -1.7, -.1)
        for _ in range(330):
            x, y = p.rng.uniform(q[0], q[1]), p.rng.uniform(q[2], q[3])
            p.box(x, x + p.rng.uniform(2, 4), y, y + p.rng.uniform(20, 190), tone=.72, high=-1)
    for a, b in ((-1.08, -.45), (1.46, 2.08)):
        panel(a, b, -1.72, -.09)
        for x in p.rng.uniform(a + .04, b - .05, 6):
            cabins(x, x + .022, -1.6, -.12, .3, crowd=.3)
    # the rust-red beam with its lamps
    for a, b, c, d in ((-1.1, .225, -.06, .105), (.80, 2.1, -.06, .135)):
        q = at(a, b, c, d)
        p.box(q[0], q[1], q[2] - 8, q[3] + 8, tone=.4, high=-6)
        p.box(*q, colour=(88, 50, 44), high=14)
        p.plates(*q, (90, 330), (60, 130), .05, .75, 2)
        p.box(q[0], q[1], q[2], q[2] + 5, tone=1.4)
    for x in (*(x for x, _ in RUNNING), .49):
        q = at(x - .016, x + .016, -.004, .012)
        p.box(q[0] - 5, q[1] + 5, q[2] - 5, q[3] + 5, colour=(30, 28, 28), high=16)
    p.box(*q, colour=(230, 230, 200), high=18, glow=(255, 246, 214))  # the one in the middle is always lit
    p.box(*at(.225, .80, -.03, .0), colour=(34, 34, 36), high=-4)
    p.weather(.045, .03)
    return p


def paint_far():  # the roof further away: the same kind of panels, on a map that repeats
    n = 2048
    p = Paint(n, n, (98, 106, 101), 21)
    p.plates(0, n, 0, n, (200, 700), (90, 260), .05, .55, 4)
    y = 0
    while y < n - 60:
        h = p.rng.uniform(90, 330)
        x = 0
        while x < n - 80:
            w = p.rng.uniform(110, 520)
            kind = p.rng.random()
            a, b, c, d = x + 6, min(x + w, n) - 6, y + 6, min(y + h, n) - 6
            tone = 1.25 if kind < .28 else p.rng.uniform(.85, 1.08)
            p.box(a - 6, b + 6, c - 6, d + 6, tone=.45, high=-4)
            p.box(a, b, c, d, colour=np.array([98, 106, 101]) * tone, high=2)
            p.plates(a, b, c, d, (25, 90), (18, 60), .035, .85)
            if kind < .72:
                p.windows(a + 8, b - 8, c + 8, d - 8, (13.5, 20), (6.5, 10), home=.34 if kind < .28 else .09, crowd=.4)
            x += w
        if p.rng.random() < .4:
            p.box(0, n, y + h, y + h + 34, colour=(40, 42, 46), high=-6)
            h += 34
        y += h
    p.weather(.05, .03)
    return p


DOOR = (0, .5, -2.3, 0)


def paint_door():
    w, h = 1024, 4096
    k, v = w / .5, h / 2.3
    p = Paint(w, h, (92, 90, 90), 31, False)
    p.plates(0, w, 0, 1.34 * v, (150, 420), (120, 420), .04, .72, 3)
    yy, xx = np.mgrid[0:h, 0:w]
    x, y = xx / k, -yy / v
    # the rust-coloured hook: a foot aslant, a bar across the top and a long leg
    slant = (x - .02) * .24 - (y + .42) * -.18  # 0 along the foot's upper edge
    foot = (x > .012) & (x < .30) & (y < -.18) & (y < -.42 + (x - .02) * 1.33) & (y > -.52 + (x - .13) * 1.46) & (y > -.42 - (x - .02) * .9)
    bar = (x > .20) & (x < .46) & (y < -.18) & (y > -.33)
    leg = (x > .30) & (x < .46) & (y < -.18) & (y > -1.06)
    rust = foot | bar | leg
    edge = nd.binary_dilation(rust, iterations=5) & ~rust
    p.base[rust] = p.base[rust] * np.array([1.02, .55, .24], np.float32)
    p.high[rust] = 6
    p.base[edge] *= .45
    p.box(0, w, 1.18 * v, 1.36 * v, colour=(86, 85, 86), high=5)
    for a in (.055, .42):  # three lamps in a row
        for i in range(3):
            q = (a + i * .0215) * k
            p.box(q - 3, q + .0165 * k + 3, 1.231 * v, 1.253 * v, colour=(30, 30, 28), high=2)
            p.box(q, q + .0165 * k, 1.234 * v, 1.250 * v, colour=(230, 230, 180), glow=(250, 246, 176), high=4)
    p.box(0, w, 1.36 * v, 1.49 * v, colour=(58, 50, 50), high=-4)
    p.box(0, w, 1.49 * v, h, colour=(46, 42, 42), high=-10)
    for q in np.arange(0, .5, .036):  # ribs along the sill
        p.box(q * k, (q + .023) * k, 1.49 * v, h, colour=(84, 80, 78), high=8)
        p.box(q * k, q * k + 4, 1.49 * v, h, tone=1.3)
    for q, t in ((0, 1.35), (w - 14, .55)):
        p.box(q, q + 14, 0, h, tone=t, high=3)
    p.box(0, w, 0, 26, tone=.6)
    p.weather(.05, .04)
    return p


# The hall is our own, after the spacedocks of the films: a great column in the middle with a collar, four wings and long
# piers for the ships, and a round wall with galleries. Its light is worked out here and painted in, so it shines evenly.
HALL = (.417, 4.83, -1.57, 2.655)  # the column's axis: x, way in, the floor's height; radius of the ring in the floor
WALL = 4.77  # the round wall's radius
COLUMN = [(1.08, -1.57), (1.08, -1.49), (.82, -1.45), (.82, -1.30), (.70, -1.27), (.62, -1.20), (.62, .16), (.66, .19), (.78, .22), (.78, .33), (.74, .36),
          (.74, .64), (.80, .67), (.80, .72), (.72, .75), (.72, .95), (1.1, 1.35), (1.7, 1.65)]  # radius and height
BOWL = [(2.70, -1.57), (2.76, -1.50), (3.35, -1.30), (3.38, -1.24), (4.1, -.86), (4.14, -.79), (4.66, -.50), (4.66, -.40), (4.77, -.40), (4.77, -.02), (4.60, .0),
        (4.60, .07), (4.77, .09), (4.77, .50), (4.66, .51), (4.66, .56), (4.77, .57), (4.77, 1.05), (4.62, 1.07), (4.62, 1.15), (4.77, 1.17), (4.77, 1.7)]
# wings and piers: way round (0 is towards the gate, degrees to the right), from and to which radius, half width, top, and the underside at the root and at the end
WINGS = [(45, .5, 1.25, .17, .06, -1.02, -.42), (-45, .5, 1.25, .17, .06, -1.02, -.42), (135, .5, 1.25, .17, .06, -1.02, -.42), (-135, .5, 1.25, .17, .06, -1.02, -.42)]
PIERS = [(5, .5, 2.75, .055, -.90, -1.24, -.985)]
# the control room at the pier's end, the tubes to the ships, and a tower on the column: x from, to; way in from, to; height from, to; place on the map
CRATES = [(.585, .735, 2.02, 2.20, -1.0, -.83, .1), (.70, .80, 2.42, 2.45, -.925, -.90, .5), (.50, .62, 2.52, 2.545, -.925, -.90, .7)]
RED = [(.592, 2.015, -.845, .004), (.728, 2.015, -.845, .004), (.592, 2.015, -.985, .004), (.728, 2.015, -.985, .004)]
HAZE = np.array([74, 96, 92], np.float32)
COOL = np.array([[214, 240, 255], [255, 238, 208], [120, 206, 255]], np.float32)


def way_along(points):
    return np.r_[0, np.cumsum(np.linalg.norm(np.diff(np.array(points, float), axis=0), axis=1))]


class Plan:  # paints a map in kilometres: x along, y down
    def __init__(self, w, h, wide, tall, colour, seed, wrap=True, rising=False):  # rising: y runs upwards on the model
        self.rising = rising
        self.p, self.kx, self.ky, self.wide, self.tall = Paint(w, h, colour, seed, wrap), w / wide, h / tall, wide, tall
        self.p.lamps = COOL
        self.rng = self.p.rng

    def box(self, x0, x1, y0, y1, **k):
        self.p.box(x0 * self.kx, x1 * self.kx, y0 * self.ky, y1 * self.ky, **k)

    def plates(self, y0, y1, wide, tall, spread, groove, seam=2):
        self.p.plates(0, self.p.w, y0 * self.ky, y1 * self.ky, [a * self.kx for a in wide], [a * self.ky for a in tall], spread, groove, seam)

    def panels(self, y0, y1, count, wide, tall):  # plates that stand out or lie deeper, with finer plates on them
        for _ in range(count):
            a, b = self.rng.uniform(*wide), self.rng.uniform(*tall)
            x, y = self.rng.uniform(0, self.wide), self.rng.uniform(y0, max(y1 - b, y0 + .001))
            up = self.rng.random() < .6
            e, f = 2 / self.kx, 2 / self.ky
            self.box(x - e, x + a + e, y - f, y + b + f, tone=.6, high=-3)
            self.box(x, x + a, y, y + b, tone=1.9 if up else 1.35, high=3 if up else -4)
            q = x * self.kx, (x + a) * self.kx, y * self.ky, (y + b) * self.ky
            for z in np.arange(q[0] + 9, q[1] - 4, self.rng.uniform(12, 40)):
                self.p.box(z, z + 1, q[2], q[3], tone=.8)

    def rows(self, y, part, home, wide=(.08, .4), step=(.0125, .0135), size=(.0072, .0062), lines=1, bright=1.):  # a broken row of windows
        x = self.rng.uniform(0, .1)
        while x < self.wide - .04:
            e = min(x + self.rng.uniform(*wide), self.wide)
            if self.rng.random() < part:
                self.p.windows(x * self.kx, e * self.kx, y * self.ky, (y + lines * step[1]) * self.ky, (step[0] * self.kx, step[1] * self.ky),
                               (max(size[0] * self.kx, 2), max(size[1] * self.ky, 2)), home=home, crowd=.3, dim=.5, bright=bright)
            x = e + self.rng.uniform(.02, .12)

    def strip(self, x0, x1, y0, y1, light):  # a long lamp
        self.box(x0 - .004, x1 + .004, y0 - .004, y1 + .004, tone=.5, high=-2)
        self.box(x0, x1, y0, y1, colour=np.array(light) * .4, glow=light)

    def port(self, x, y, a, b, light=(150, 225, 235)):  # a dock's mouth: a frame, darkness, and lamps within
        at = (lambda c, d: (y + b - d, y + b - c)) if self.rising else (lambda c, d: (y + c, y + d))
        self.box(x - .022, x + a + .022, y - .022, y + b + .022, tone=1.7, high=5)
        self.box(x, x + a, y, y + b, colour=(16, 22, 24), high=-12, glow=0)
        for z in np.arange(x + .012, x + a - .012, .03):
            self.box(z, z + .012, *at(.008, .014), colour=light, glow=light)
        self.box(x + .01, x + a - .01, *at(b * .72, b * .78), colour=(40, 58, 60), glow=(26, 44, 46))

    def lit(self, light, haze):  # light: rows, or rows and columns, times three colours
        p = self.p
        p.weather(.07, .06)
        h = nd.gaussian_filter(p.high, .8, mode=('nearest', 'wrap' if p.wrap else 'nearest'))
        relief = np.clip(1 + (-.13 if self.rising else .13) * np.gradient(h, axis=0) + .07 * np.gradient(h, axis=1), .55, 1.6)
        p.base = calm(p.base * relief[..., None] * light)
        p.base = p.base * (1 - haze) + HAZE * haze + p.glow * (1 - .5 * haze)
        p.glow[:] = 0
        return p


def calm(a):  # the station's own grey green, a little darker than the lamps would make it
    grey = a.mean(-1, keepdims=True)
    return (grey + (a - grey) * .55) * .60


def light_rows(plan, *knots):  # brightness by the way down, softly between the given places
    y = (np.arange(plan.p.h) + .5) / plan.ky
    at, value = np.array([k[0] for k in knots]), np.array([k[1] for k in knots], np.float32)
    return np.stack([np.interp(y, at, value[:, i]) for i in range(3)], -1)[:, None].astype(np.float32)


def paint_column():  # half the way round is one map
    way = way_along(COLUMN)
    s = Plan(4096, 4096, np.pi * .62, way[-1], (104, 122, 118), 61, rising=True)
    W = way
    s.plates(0, W[-1], (.10, .42), (.05, .16), .07, .62, 3)
    s.plates(0, W[-1], (.025, .11), (.012, .05), .045, .86, 1)
    s.panels(W[5], W[6], 150, (.03, .16), (.012, .07))
    s.panels(W[10], W[11], 40, (.03, .16), (.012, .05))
    for i, count in ((0, 26), (1, 60), (2, 46), (3, 40), (4, 30), (7, 40), (8, 40), (12, 20)):  # the foot and the collars
        s.panels(W[i] + .008, W[i + 1] - .008, count, (.03, .15), (.012, min(.05, (W[i + 1] - W[i]) * .4)))
        for x in np.arange(0, s.wide, s.wide / 32):
            s.box(x, x + .006, W[i] + .006, W[i + 1] - .006, tone=.5, high=-5)
            s.box(x + .006, x + .010, W[i] + .006, W[i + 1] - .006, tone=1.3, high=2)
    for i, part in ((0, .8), (2, .7), (8, .8), (12, .7)):
        for y in ((W[i] + .02, W[i + 1] - .03) if W[i + 1] - W[i] < .09 else (W[i] + .02, W[i] + .042, W[i + 1] - .05, W[i + 1] - .028)):
            s.rows(y, part, .6, (.08, .4), (.0115, .0125), (.0062, .0058))
    s.p.ribs(0, 4096, W[5] * s.ky, W[6] * s.ky, 420, .72, 3)
    for y in np.arange(W[5] + .12, W[6] - .05, .17):  # decks
        s.box(0, s.wide, y, y + .008, tone=.45, high=-6)
        s.box(0, s.wide, y + .008, y + .013, tone=1.35, high=2)
    for y in np.arange(W[5] + .03, W[6] - .03, .0282):
        s.rows(y, .62, s.rng.choice([.2, .45, .75]), (.05, .32))
    for y in np.arange(W[10] + .03, W[11] - .02, .034):
        s.rows(y, .7, .6)
    for i in range(1, len(W) - 1):  # the collars' edges, and lamps along them
        s.box(0, s.wide, W[i] - .004, W[i] + .004, tone=1.4)
    for a, b in ((2, 3), (8, 9), (12, 13)):
        y = (W[a] + W[b]) / 2
        for x in np.arange(0, s.wide - .01, s.wide / 48):
            s.strip(x + .006, x + .030, y - .006, y + .006, (214, 246, 255) if a != 8 else (120, 214, 255))
    for x, y in ((.12, .20), (.55, .52), (.98, .24), (1.42, .66), (1.72, .36)):
        s.port(x, W[5] + y, .12, .055)
    for _ in range(13):  # big bright rooms
        x, y = s.rng.uniform(0, s.wide - .1), s.rng.uniform(W[5] + .05, W[6] - .05)
        s.strip(x, x + s.rng.uniform(.03, .075), y, y + .012, (96, 190, 255) if s.rng.random() < .75 else (255, 190, 110))
    light = light_rows(s, (0, (1.1, 1.6, 1.6)), (W[2], (.9, 1.35, 1.35)), (W[4], (.75, 1.1, 1.1)), (W[5], (1.0, 1.5, 1.5)), (W[5] + .35, (.66, .95, .95)), (W[5] + .85, (.52, .72, .72)),
                       (W[6] - .16, (.46, .64, .64)), (W[6], (.20, .28, .28)), (W[7], (.26, .36, .36)), (W[8], (1.0, 1.35, 1.35)), (W[11], (.6, .85, .85)), (W[12], (.35, .5, .5)), (W[13], (1, 1.35, 1.35)), (W[-1], (.5, .7, .7)))
    x = np.arange(4096) / 4096 * 2 * np.pi
    return s.lit(light * (1 + .10 * np.sin(x * 2 + 1) + .06 * np.sin(x * 5))[None, :, None].astype(np.float32), .16)


BOWL_WIDE = 5.0


def paint_wall():  # the bowl round the floor and the wall above it, 5 km of the way round
    way = way_along(BOWL)
    s = Plan(4096, 4096, BOWL_WIDE, way[-1], (104, 124, 119), 41, rising=True)
    W = way
    s.plates(0, W[-1], (.12, .6), (.06, .2), .08, .62, 3)
    s.plates(0, W[-1], (.03, .16), (.016, .06), .05, .86, 1)
    s.panels(W[8], W[-1], 330, (.04, .26), (.02, .09))
    s.panels(W[3], W[6], 160, (.05, .25), (.03, .10))
    for x in np.arange(0, 1, 1 / 150):  # ribs that rise from the floor, with a lamp at the foot of every third
        a = x * s.wide
        s.box(a, a + .015, W[1] + .02, W[2] - .02, tone=1.7, high=8)
        s.box(a + .015, a + .024, W[1] + .02, W[2] - .02, tone=.45, high=-4)
    for x in np.arange(0, 50):
        s.strip(x * .1 + .02, x * .1 + .035, W[1] + .02, W[1] + .04, (226, 248, 255))
    for x in np.arange(0, s.wide, s.wide / 24):  # girders up the wall
        s.box(x, x + .03, W[8], W[-1], tone=1.5, high=9)
        s.box(x + .03, x + .043, W[8], W[-1], tone=.5)
        s.box(x + .004, x + .02, W[4], W[6], tone=1.4, high=7)
    for y in np.arange(W[4] + .05, W[6] - .03, .075):
        s.rows(y, .5, .55, (.1, .5))
    for a, b in ((8, 9), (12, 13), (16, 17), (20, 21)):
        for y in np.arange(W[a] + .035, W[b] - .02, .036):
            s.rows(y, .62, s.rng.choice([.25, .5, .8]), (.08, .6))
    for a in (6, 10, 14, 18):  # the galleries' edges shine
        s.box(0, s.wide, W[a] + .006, W[a + 1] - .006, colour=(120, 170, 160), high=2)
        s.rows((W[a] + W[a + 1]) / 2 - .009, .96, .9, (.3, .9), (.017, .018), (.011, .010), bright=1.)
    for x in (.35, 1.05, 1.9, 2.6, 3.3, 4.2):  # framed gates
        s.port(x, W[12] + .13, .24, .15)
    for x in (.8, 2.3, 3.8):
        s.port(x, W[16] + .16, .30, .13)
    for _ in range(26):
        x, y = s.rng.uniform(0, s.wide - .2), s.rng.uniform(W[8] + .03, W[-1] - .03)
        s.strip(x, x + s.rng.uniform(.05, .16), y, y + .014, (110, 200, 255) if s.rng.random() < .8 else (255, 190, 110))
    light = light_rows(s, (0, (1, 1.45, 1.45)), (W[2], (.62, .9, .9)), (W[4], (.5, .74, .72)), (W[6] - .1, (.62, .92, .88)), (W[8], (1.35, 1.95, 1.8)), (W[8] + .16, (1.2, 1.75, 1.62)), (W[9], (.75, 1.08, 1.02)),
                       (W[11], (.95, 1.35, 1.25)), (W[12], (.5, .72, .7)), (W[13], (.7, 1.0, .95)), (W[14], (.36, .52, .5)), (W[16], (.7, 1.0, .95)), (W[17], (.4, .56, .55)), (W[-1], (.35, .5, .5)))
    x = np.arange(4096) / 4096 * 2 * np.pi
    pools = 1 + .16 * np.sin(x * 3 + .6) + .08 * np.sin(x * 7 + 2)
    return s.lit(light * pools[None, :, None].astype(np.float32), .30)


def paint_block():  # wings and piers: 2 km along, 1.2 km down from the top edge
    s = Plan(4096, 2048, 2, 1.2, (108, 124, 120), 71)
    s.plates(0, 1.2, (.08, .3), (.04, .13), .07, .62, 3)
    s.plates(0, 1.2, (.02, .09), (.012, .04), .045, .86, 1)
    s.panels(.05, 1.2, 190, (.03, .15), (.015, .06))
    for x in np.arange(0, 2, .125):
        s.box(x, x + .010, .03, 1.2, tone=1.5, high=6)
        s.box(x + .010, x + .016, .03, 1.2, tone=.55)
    s.box(0, 2, 0, .012, tone=1.7, high=5)
    for x in np.arange(0, 2, .0625):
        s.strip(x + .008, x + .050, .020, .028, (150, 226, 255))
    for y in np.arange(.045, 1.15, .0265):
        s.rows(y, .6, s.rng.choice([.3, .5, .8]), (.04, .22), (.0115, .0125), (.0066, .0056))
    for x, y in ((.18, .20), (.52, .34), (.84, .17), (1.2, .42), (1.6, .24)):
        s.port(x, y, .09, .05)
    light = light_rows(s, (0, (1.15, 1.6, 1.6)), (.05, (.85, 1.2, 1.2)), (.4, (.55, .8, .8)), (1.2, (.5, .75, .78)))
    return s.lit(light, .10)


def paint_floor():  # seen from above, the column's axis in the middle; 5.5 km wide
    n, wide = 4096, 5.5
    p = Paint(n, n, (96, 114, 110), 51, False)
    yy, xx = np.mgrid[0:n, 0:n]
    x, y = (xx + .5) / n * wide - wide / 2, wide / 2 - (yy + .5) / n * wide
    r, a = np.hypot(x, y), np.arctan2(x, y)
    turn = a / (2 * np.pi) + .5
    for step, spread, first in ((.16, .10, 5), (.045, .06, 9)):  # plates in rings, coarse and fine
        edges = np.arange(0, 4.2, step) + p.rng.uniform(0, step * .5, len(np.arange(0, 4.2, step)))
        ring = np.searchsorted(edges, r)
        count = np.maximum((edges / step * first).astype(int), 6)[np.minimum(ring, len(edges) - 1)]
        cell = turn * count + ring * .37
        luck = p.rng.normal(0, spread, 65536).astype(np.float32)[(ring * 977 + np.floor(cell).astype(int)) % 65536]
        gap = np.minimum(cell % 1, 1 - cell % 1) / count * 2 * np.pi * r
        low = np.abs(r - edges[np.maximum(ring - 1, 0)])
        p.base *= (1 + luck)[..., None]
        p.high += luck * 14
        seam = (gap < .0018) | (low < .0022)
        p.base[seam] *= .68
        p.high[seam] -= 3
    disc = (r > 1.1) & (r < 1.5)  # the shining ring round the column's foot, of blue tiles
    k, part = r / .05, turn * 200
    luck = p.rng.random(8192)[(np.floor(k) * 71 + np.floor(part)).astype(int) % 8192]
    p.base[disc] *= np.array([.95, 1.12, 1.25], np.float32)
    p.base[disc & (k % 1 > .22) & (part % 1 > .22) & (luck < .5)] *= np.array([.6, .82, .98], np.float32)
    for q, m, c in ((1.52, 180, (222, 236, 190)), (2.1, 120, (150, 226, 255)), (2.56, 300, (222, 236, 190))):  # rings of lamps
        lamps = (np.abs(r - q) < .010) & ((turn * m) % 1 < .5)
        p.base[lamps] = np.array(c) * .3
        p.glow[lamps] = c
    for t in np.radians(np.arange(0, 360, 30)):  # guide lights that lead outwards
        off, on = np.abs(x * np.cos(t) - y * np.sin(t)), x * np.sin(t) + y * np.cos(t)
        lane = (on > 1.6) & (on < 2.5)
        p.base[lane & (off < .05)] *= .72
        dots = lane & (np.abs(off - .042) < .006) & (on % .06 < .03)
        p.glow[dots] = (120, 214, 255)
    luck = p.rng.random((420, 420))  # hatches and small lights
    i, j = ((x + wide / 2) / wide * 420).astype(int).clip(0, 419), ((y + wide / 2) / wide * 420).astype(int).clip(0, 419)
    fx, fy = (x + wide / 2) / wide * 420 % 1, (y + wide / 2) / wide * 420 % 1
    p.base[(luck[j, i] < .05) & (fx > .2) & (fy > .2)] *= .6
    p.glow[(luck[j, i] > .975) & (np.abs(fx - .5) < .3) & (np.abs(fy - .5) < .16) & (r > 1.6)] = (226, 240, 230)
    groove = np.abs(r - HALL[3]) < .042
    p.base[groove] *= .5
    p.high[groove] -= 8
    p.weather(.08, .02)
    h = nd.gaussian_filter(p.high, .8)
    relief = np.clip(1 + .13 * np.gradient(h, axis=0) + .07 * np.gradient(h, axis=1), .6, 1.5)
    light = np.interp(r, [1.0, 1.2, 1.5, 2.0, 2.6, 2.8], [1.75, 1.7, 1.3, .92, .74, .7]).astype(np.float32)
    p.base = p.base * (relief * light)[..., None] * np.array([.80, 1, .98], np.float32) * .54 + HAZE * .14 + p.glow
    p.glow[:] = 0
    return p


def gate(out):
    m = Model()
    roof = m.painted('Roof', paint_roof(), 'Windows_Roof')
    far = m.painted('Roof_Far', paint_far(), 'Windows_Far')
    leaf = m.painted('Door', paint_door(), 'Lights_Door')
    wall = m.shining('Hall_Wall', paint_wall(), 'Hall_Wall', 1)
    floor = m.shining('Hall_Floor', paint_floor(), 'Hall_Floor', 1)
    dark = m.plain('Frame', (.035, .036, .04))
    edge = m.plain('Hall_Rail', (.05, .06, .06), (.075, .105, .098), 'Hall_Rail')
    strip = m.plain('EM_Strip', (.4, .45, .4), (.13, .16, .13))
    lamp = m.plain('EM_Rail', (.8, .8, .7), (1, .97, .8))
    zero = lambda f: (f[0], np.zeros_like(f[1]))
    turns = [m.plain('EM_Beam_%d' % i, (.2, .2, .18), (1, .94, .70), 'Beam_%d' % i) for i in range(5)]

    x0, x1, y0, y1 = NEAR
    near = [flat(x0, 0, y0, y1, 0, NEAR), flat(1, x1, y0, y1, 0, NEAR), flat(0, 1, 0, y1, 0, NEAR)]
    tile = (-.9, 2.3, 1.5, 4.7)
    rest = [flat(-12, 13, y1, 14, 0, tile), flat(-12, x0, -5, y1, 0, tile), flat(x1, 13, -5, y1, 0, tile), flat(x0, 0, -5, y0, 0, tile), flat(1, x1, -5, y0, 0, tile)]
    deep = -.022
    frame = [quad((0, 0, 0), (0, -5, 0), (0, -5, deep), (0, 0, deep)), quad((1, -5, 0), (1, 0, 0), (1, 0, deep), (1, -5, deep)),
             quad((1, 0, 0), (0, 0, 0), (0, 0, deep), (1, 0, deep)), block(1, 1.028, -5, 0, 0, .004)]
    m.mesh('Roof', [(*joined(near), roof), (*joined(rest), far), (*zero(joined(frame)), dark), (*zero(block(-.0045, .0045, -5, -.062, 0, .007)), strip),
                    *((*zero(joined([block(x - .016, x + .016, -.004, .012, 0, .003) for x, i in RUNNING if i == g])), turns[g]) for g in range(5))])

    doors = []
    for side, x in (('L', 0), ('R', .5)):  # each door stands at its closed place; the scene slides it by animation
        f = block(0, .5, -2.3, 0, -.05, 0, DOOR)
        doors.append(m.mesh('Door_' + side, [(*f, leaf)], translation=[x * GATE, 0, deep * GATE]))
    times = np.arange(0, 1.0001, .125).astype(np.float32)
    clock = m.accessor(times, 'SCALAR', min=[0.], max=[1.])
    channels, samplers = [], []
    for node, x, way in ((doors[0], 0, -1), (doors[1], .5, 1)):  # one second is the whole way, evenly
        t = np.stack([(x + way * times * .5) * GATE, 0 * times, 0 * times + deep * GATE], 1).astype(np.float32)
        samplers.append({'input': clock, 'output': m.accessor(t, 'VEC3'), 'interpolation': 'LINEAR'})
        channels.append({'sampler': len(samplers) - 1, 'target': {'node': node, 'path': 'translation'}})
    m.animations.append({'name': 'Doors_Open', 'channels': channels, 'samplers': samplers})

    # the hall, turned round the column's axis
    cx, cd, cu, _ = HALL
    foot = lambda x, d, u: np.array([x, 0, 0]) + IN * d + UP * u
    round_ = lambda r, t, u: foot(cx + r * np.sin(t), cd - r * np.cos(t), u)  # t: 0 is towards the gate

    def turned(points, t0, t1, steps, wide, at):  # wide: how far round a map goes, at: at this radius
        way, f = way_along(points), []
        ts = np.linspace(t0, t1, steps + 1)
        for (r0, u0), (r1, u1), a, b in zip(points[:-1], points[1:], way[:-1] / way[-1], way[1:] / way[-1]):
            for s, t in zip(ts[:-1], ts[1:]):
                f.append(quad(round_(r0, s, u0), round_(r0, t, u0), round_(r1, t, u1), round_(r1, s, u1), [(s * at / wide, a), (t * at / wide, a), (t * at / wide, b), (s * at / wide, b)]))
        return joined(f)

    drum = m.shining('Hall_Column', paint_column(), 'Hall_Column', 1)
    block_ = m.shining('Hall_Block', paint_block(), 'Hall_Block', 1)

    def shade(material, name, k):  # the same paint in less light
        m.materials.append({**m.materials[material], 'name': name, 'emissiveFactor': [k, k, k]})
        return len(m.materials) - 1
    dim, dusk = shade(block_, 'Hall_Block_Side', .74), shade(block_, 'Hall_Block_Under', .42)
    plate = [quad(*[foot(cx + a, cd + b, cu) for a, b in ((-2.75, -2.75), (2.75, -2.75), (2.75, 2.75), (-2.75, 2.75))], ((0, 1), (1, 1), (1, 0), (0, 0)))]
    m.mesh('Hall', [(*joined(plate), floor), (*turned(BOWL, np.radians(75), np.radians(285), 84, BOWL_WIDE, WALL), wall)])
    m.mesh('Column', [(*turned(COLUMN, -np.pi, np.pi, 96, np.pi * .62, .62), drum)])

    bright, side, under = [], [], []
    for n, (deg, r0, r1, half, top, low0, low1) in enumerate((*WINGS, *PIERS)):
        t = np.radians(deg)
        out_, across = np.array([np.sin(t), -np.cos(t)]), np.array([np.cos(t), np.sin(t)])
        g = lambda r, s, u: foot(cx + out_[0] * r + across[0] * s * half, cd + out_[1] * r + across[1] * s * half, u)
        o = n * .31
        v = lambda u: (top - u) / 1.2
        for s, where in ((-1, bright), (1, side)):  # the long sides
            where.append(quad(g(r0, s, low0), g(r1, s, low1), g(r1, s, top), g(r0, s, top), [(o, v(low0)), (o + (r1 - r0) / 2, v(low1)), (o + (r1 - r0) / 2, 0), (o, 0)]))
        bright.append(quad(g(r1, -1, low1), g(r1, 1, low1), g(r1, 1, top), g(r1, -1, top), [(o, v(low1)), (o + half, v(low1)), (o + half, 0), (o, 0)]))
        bright.append(quad(g(r1, -1, top), g(r1, 1, top), g(r0, 1, top), g(r0, -1, top), [(o, .30), (o, .30 + 2 * half / 1.2), (o + (r1 - r0) / 2, .30 + 2 * half / 1.2), (o + (r1 - r0) / 2, .30)]))
        under.append(quad(g(r0, -1, low0), g(r0, 1, low0), g(r1, 1, low1), g(r1, -1, low1), [(o, .6), (o, .6 + 2 * half / 1.2), (o + (r1 - r0) / 2, .6 + 2 * half / 1.2), (o + (r1 - r0) / 2, .6)]))
    # a control room at the pier's end, and the tubes to the ships at their berths
    def crate(x0, x1, d0, d1, u0, u1, o):
        for f, where in ((quad(foot(x0, d0, u0), foot(x1, d0, u0), foot(x1, d0, u1), foot(x0, d0, u1), [(o, (u1 - u0) / 1.2), (o + (x1 - x0) / 2, (u1 - u0) / 1.2), (o + (x1 - x0) / 2, 0), (o, 0)]), bright),
                         (quad(foot(x0, d1, u0), foot(x0, d0, u0), foot(x0, d0, u1), foot(x0, d1, u1), [(o, (u1 - u0) / 1.2), (o + (d1 - d0) / 2, (u1 - u0) / 1.2), (o + (d1 - d0) / 2, 0), (o, 0)]), side),
                         (quad(foot(x1, d0, u0), foot(x1, d1, u0), foot(x1, d1, u1), foot(x1, d0, u1), [(o, (u1 - u0) / 1.2), (o + (d1 - d0) / 2, (u1 - u0) / 1.2), (o + (d1 - d0) / 2, 0), (o, 0)]), side),
                         (quad(foot(x0, d0, u1), foot(x1, d0, u1), foot(x1, d1, u1), foot(x0, d1, u1), [(o, .5), (o + (x1 - x0) / 2, .5), (o + (x1 - x0) / 2, .5 - (d1 - d0) / 1.2), (o, .5 - (d1 - d0) / 1.2)]), bright)):
            where.append(f)
    for box in CRATES:
        crate(*box)
    m.mesh('Docks', [(*joined(bright), block_), (*joined(side), dim), (*joined(under), dusk)])
    red = m.plain('EM_Pier', (.4, .1, .05), (1, .16, .08), 'Pier')
    tiny = lambda x, d, u, s: quad(foot(x - s, d, u - s * .6), foot(x + s, d, u - s * .6), foot(x + s, d, u + s * .6), foot(x - s, d, u + s * .6))

    # the near edge of a deck that lies higher and further forward: its height was measured from its shift in the film
    d, u = 1.99, -1.32
    deck = [quad(foot(-4, d, u - 1.1), foot(5, d, u - 1.1), foot(5, d, u), foot(-4, d, u), ((0, .95), (4.5, .95), (4.5, .035), (0, .035)))]
    rail = [quad(foot(-4, d - .01, u - .035), foot(5, d - .01, u - .035), foot(5, d - .01, u + .012), foot(-4, d - .01, u + .012))]
    lamps = []
    for x in (-.62, -.4, -.2, .1, .33, .52, .74, .84, .95, 1.05, 1.36, 1.7):
        a = d - .015
        lamps.append(quad(foot(x, a, u - .018), foot(x + .05, a, u - .018), foot(x + .05, a, u + .002), foot(x, a, u + .002)))
    m.mesh('Deck', [(*joined(deck), dim), (*zero(joined(rail)), edge), (*zero(joined(lamps)), lamp), (*zero(joined([tiny(*q) for q in RED])), red)])
    m.save(out, 'Spacedock-Gate', 'Made for OpenAFU')


# ---- the shuttle ------------------------------------------------------------------------------------------------------

def loft(rings):  # a skin over rings of as many points each, closed at both ends; bow (+z) last
    r = np.array(rings, float)
    a, b = r[:-1], r[1:]
    a1, b1 = np.roll(a, -1, 1), np.roll(b, -1, 1)
    tri = [np.stack([a, a1, b1], 2).reshape(-1, 3, 3), np.stack([a, b1, b], 2).reshape(-1, 3, 3)]
    for ring, turn in ((r[0], -1), (r[-1], 1)):
        mid = np.broadcast_to(ring.mean(0), ring.shape)
        tri.append(np.stack([mid, ring, np.roll(ring, -1, 0)][::1], 1)[:, ::turn])
    tri = np.concatenate(tri)
    return tri[np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1) > 1e-7]


def bar(z, wide, low, high, x=0, cut=.3):  # a ring: a box with its edges cut off
    c = cut * min(wide, (high - low) / 2)
    return [(x + a, b, z) for a, b in ((wide, low + c), (wide, high - c), (wide - c, high), (c - wide, high), (-wide, high - c), (-wide, low + c), (c - wide, low), (wide - c, low))]


def shuttle(out):  # 24 m long, bow along +z, seen from afar only
    m = Model()
    hull, dark, glass = m.plain('Hull', (.045, .049, .06)), m.plain('Trim', (.018, .02, .026)), m.plain('Glass', (.01, .012, .016), rough=.15)
    cabin, blue = m.plain('EM_Cabin', (.5, .45, .4), (.9, .74, .5), 'Windows_Cabin'), m.plain('EM_Nacelle', (.1, .2, .4), (.18, .42, 1), 'Nacelle_P')
    red = m.plain('EM_Impulse', (.4, .1, .05), (1, .28, .12), 'Impulse_Main')
    body = loft([bar(-10, 3.1, -1.2, 2.2), bar(-9, 3.6, -1.6, 2.7), bar(3, 3.6, -1.6, 2.7), bar(6.5, 3.1, -1.5, 2.0), bar(10.6, 2.2, -1.2, .1), bar(12, 1.5, -.9, -.3)])
    pack = loft([bar(-8.6, 1.9, 2.5, 3.4), bar(-8, 2.2, 2.5, 3.8), bar(-1, 2.2, 2.5, 3.8), bar(1.2, 1.7, 2.5, 2.9)])
    parts = {hull: [body], dark: [pack], glass: [], cabin: [], blue: [], red: []}
    box = lambda x, y, z, a, b, c: loft([bar(z - c, a, y - b, y + b, x, .1), bar(z + c, a, y - b, y + b, x, .1)])
    for s in (-1, 1):
        x = 5.4 * s
        parts[hull].append(loft([bar(-11.6, .7, -2.3, -1.0, x), bar(-11, 1.05, -2.6, -.7, x), bar(3.6, 1.05, -2.6, -.7, x), bar(5.2, .6, -2.2, -1.1, x)]))
        parts[dark].append(box(4 * s, -1.2, -4, 1.0, .22, 4.2))
        parts[blue].append(box(x + 1.02 * s, -1.65, -4, .08, .26, 6))
        parts[red].append(box(1.7 * s, .5, -10.02, .8, .35, .08))
        for z in (-6, -3.9, -1.8, .3):
            parts[cabin].append(box(3.58 * s, 1.2, z, .06, .3, .55))
        parts[glass].append(np.array([[(.12 * s, 1.88, 6.95), (2.5 * s, 1.72, 6.95), (1.9 * s, .52, 9.65)], [(.12 * s, 1.88, 6.95), (1.9 * s, .52, 9.65), (.12 * s, .62, 9.65)]], float))
    m.mesh('Shuttle', [(t, np.zeros((*t.shape[:2], 2)), k) for k, t in ((k, np.concatenate(v)) for k, v in parts.items())])
    m.save(out, 'Dock-Shuttle', 'Made for OpenAFU')


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] in ('station', 'gate', 'shuttle'):
        {'station': station, 'gate': gate, 'shuttle': shuttle}[sys.argv[1]](sys.argv[2])
    else:
        sys.exit('python build_spacedock.py station|gate|shuttle <out.glb>')
