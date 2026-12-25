# SPDX-License-Identifier: GPL-3.0-or-later
# Usage: python paint_entd.py <texture folder> <in.glb> <out.glb>   (needs numpy, scipy, Pillow)
# Repaints the detailed Enterprise-D (2026-12-25). <texture folder> holds the pictures of Chris Kuhn's "Big D"
# (Blend Swap #81407); <in.glb> is the conversion as it was before (cinematic.glb at commit 54801fc).
#  - Hull: his two paints the right way round (the first conversion had light and dark swapped, with dark outlines).
#  - Cabins: some two in five lit, in groups.
#  - Registry on the pylons and under the saucer: redrawn in the show's wide letters, after photos of the filming models.
import io, json, struct, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
Image.MAX_IMAGE_PIXELS = None
SRC, INP, OUT = sys.argv[1:4]

d = open(INP, 'rb').read()
assert d[:4] == b'glTF'
n = struct.unpack_from('<I', d, 12)[0]
j = json.loads(d[20:20 + n])
body = bytearray(d[28 + n:])

def view(i):
    v = j['bufferViews'][i]
    o = v.get('byteOffset', 0)
    return bytes(body[o:o + v['byteLength']])

def accessor(i, components, dtype='<f4'):
    """A writable window on the file's own data."""
    a = j['accessors'][i]
    v = j['bufferViews'][a['bufferView']]
    size = np.dtype(dtype).itemsize
    return np.ndarray((a['count'], components), dtype, body, v.get('byteOffset', 0) + a.get('byteOffset', 0),
                      (v.get('byteStride', size * components), size))

SIZE = Image.open(io.BytesIO(view(j['images'][0]['bufferView']))).size[0]
def png(a):
    im = Image.fromarray(a)
    if im.size[0] != SIZE: im = im.resize((SIZE, SIZE), Image.BOX)
    b = io.BytesIO()
    im.save(b, 'PNG', compress_level=6)
    return b.getvalue()
def alpha(name): return np.asarray(Image.open(f'{SRC}/{name}.png').getchannel('A'))
def srgb(c): return np.where(c <= .0031308, c * 12.92, 1.055 * np.maximum(c, 1e-9) ** (1 / 2.4) - .055) * 255
new = {}

# ---- hull and cabins ----
LIGHT = np.array([.445, .49, .50])  # Kuhn's two paints (linear); the mask's 1 is the lighter one
DARK = np.array([.37, .41, .415])
def hull(name, mask, windows):
    m = (np.minimum(alpha(mask), 170) * 1.5).astype(np.uint8)
    w = alpha(windows)
    N = len(m)
    rng = np.random.default_rng(1701 + N + len(name))
    stain = nd.zoom(nd.gaussian_filter(rng.random((64, 64)), 1.2), N / 64, order=1)[:N, :N]
    s = (stain * 255).astype(np.uint8).astype(np.float32)
    s = ((s - s.mean()) / s.std()).clip(-2, 2)
    shade = (1 + .012 * s) * (1 - .90 * (w / 255.).astype(np.float32))
    ramp = np.clip(srgb(np.outer(np.arange(256) / 255, LIGHT - DARK) + DARK), 0, 255).astype(np.float32)
    paint = np.empty((N, N, 3), np.uint8)
    for c in range(3): paint[..., c] = (ramp[:, c][m] * shade + .5).clip(0, 255).astype(np.uint8)
    new[name + 'Hull'] = png(paint)
    label, count = nd.label(w > 50)
    cy, cx = np.array(nd.center_of_mass(np.ones_like(label), label, np.arange(1, count + 1))).T
    g = nd.gaussian_filter(rng.random((160, 160)), 1.6)
    g = (g - g.mean()) / g.std()
    v = g[(cy / N * 159).astype(int), (cx / N * 159).astype(int)] + rng.normal(0, .7, count)
    lit = v > np.quantile(v, .58)
    tints = np.array([[255, 240, 214], [236, 242, 255], [255, 226, 184]])
    col = tints[rng.choice(3, count, p=[.5, .35, .15])] * rng.uniform(.6, 1, count)[:, None] * lit[:, None]
    glow = np.vstack([[0, 0, 0], col]).astype(np.uint8)[label].astype(np.float32) * (w / 255.).astype(np.float32)[..., None]
    new[name + 'Cabins'] = png(glow.astype(np.uint8))
hull('Upper', 'SaucerUpperDiff_Spec', 'SaucerUpperWindows')
hull('Lower', 'SaucerLowerDiff_Spec', 'SaucerLowerWindows')
hull('Drive', 'EHull_DiffSpec', 'EHull_Windows')
for m in j['materials']:
    if m['name'] in ('Hull_Upper', 'Hull_Lower', 'Hull_Drive'):
        m['pbrMetallicRoughness'].update(metallicFactor=0.0, roughnessFactor=.62)

# ---- registry ----
def lettering(text, H, gap):
    """The show's wide, rounded letters, H pixels high: strokes, each letter W times as wide as high."""
    st = H * .21
    h = st / 2
    W = {'N': 1.45, 'C': 1.35, '1': .42, '7': 1.25, '0': 1.4, '-': .55, '.': .24, 'D': 1.4}
    im = Image.new('L', (int((sum(W[c] for c in text) + gap * (len(text) - 1)) * H) + 4, int(H) + 4))
    dr = ImageDraw.Draw(im)
    x, y0, y1, r = 2., 2, 2 + H, H * .26
    for c in text:
        w = W[c] * H
        a, b = x, x + w
        if c in '0D':
            dr.rounded_rectangle((a, y0, b, y1), r, fill=255, corners=(c == '0', True, True, c == '0'))
            dr.rounded_rectangle((a + st, y0 + st, b - st, y1 - st), r * .35, fill=0)
        elif c == 'C':
            dr.rounded_rectangle((a, y0, b, y1), r, fill=255)
            dr.rounded_rectangle((a + st, y0 + st, b - st, y1 - st), r * .35, fill=0)
            dr.rectangle((b - st - 1, y0 + H * .36, b, y1 - H * .36), fill=0)
        elif c == 'N':
            dr.rectangle((a, y0, a + st, y1), fill=255)
            dr.rectangle((b - st, y0, b, y1), fill=255)
            dr.polygon([(a, y0), (a + st * 1.5, y0), (b, y1), (b - st * 1.5, y1)], fill=255)
        elif c == '1':
            dr.rectangle((b - st, y0, b, y1), fill=255)
            dr.rectangle((a, y0, b, y0 + st * .8), fill=255)
        elif c == '7':
            dr.rectangle((a, y0, b, y0 + st), fill=255)
            dr.polygon([(b - st * 1.3, y0 + st * .9), (b, y0 + st * .9), (b - w * .45, y1), (b - w * .45 - st * 1.2, y1)], fill=255)
        elif c == '-': dr.rectangle((a, y0 + H * .5 - h, b, y0 + H * .5 + h), fill=255)
        elif c == '.': dr.rectangle((a, y0 + H * .5 - h, a + st * 1.1, y0 + H * .5 + h), fill=255)
        x = b + gap * H
    return np.asarray(im)

prim = next(p for m in j['meshes'] for p in m['primitives'] if j['materials'][p['material']]['name'] == 'Registry')
raw = accessor(prim['attributes']['POSITION'], 3)
uv = accessor(prim['attributes']['TEXCOORD_0'], 2)
index = accessor(prim['indices'], 1, {5123: '<u2', 5125: '<u4'}[j['accessors'][prim['indices']]['componentType']]).reshape(-1, 3)
shift = next(k for k in j['nodes'] if k['name'] == 'Enterprise-D')['translation']  # (the node also turns the ship round)
P = raw.astype(np.float32) * np.array([-1, 1, -1], np.float32) + np.array(shift, np.float32)  # metres: +X port, +Y up, +Z the bow
T, X = uv[index] * 4096, P[index]
marks = np.asarray(Image.open(f'{SRC}/Decals_Etc.png').convert('RGBA')).copy()

# Pylons: size, place, colour and slant from the side photo of the 6-foot model. The letters lean towards the bow on
# both sides, so each side gets a picture of its own, in empty parts of the texture at 16 texels a metre.
LENGTH, HEIGHT, BOW, LEAN, DENSITY, NAVY = 22.5, 2.15, -193.5, .42, 16, (24, 28, 72)
PLACE = {-1: (520, 2795), 1: (520, 2915)}  # starboard, port
pylon = (np.abs(P[:, 0]) > 124) & (P[:, 1] < -41) & (P[:, 1] > -48) & (uv[:, 0] * 4096 > 3500) & (uv[:, 0] * 4096 < 3570)
marks[740:1180, 3420:3660, 3] = 0  # the old number
text = lettering('NCC-1701.D', 200, .14)
pad = int(200 * LEAN) + 4
text = np.pad(text, ((0, 0), (pad, pad)))
for side, (x0, y0) in PLACE.items():
    w, h, S = 980, 100, 4  # S: samples a texel
    area = marks[y0:y0 + h, x0:x0 + w]
    assert area[..., 3].max() == 0
    yy, xx = np.mgrid[0:h * S, 0:w * S].astype(np.float32)
    along = (xx + .5) / S / DENSITY
    z = -251 + along if side < 0 else -184.5 - along
    v = (-44.5 + HEIGHT / 2 - (-41.7 - (yy + .5) / S / DENSITY)) / HEIGHT
    u = (z - (BOW - LENGTH)) / LENGTH if side < 0 else (BOW - z) / LENGTH
    u = u + (v - .5) * LEAN * HEIGHT / LENGTH * (1 if side < 0 else -1)
    ink = nd.map_coordinates(text / 255., [v * 200 + 2, pad + u * (text.shape[1] - 2 * pad)], order=1, cval=0)
    area[..., :3] = NAVY
    area[..., 3] = (ink.reshape(h, S, w, S).mean((1, 3)) * 255 + .5).astype(np.uint8)

# Under the saucer: along the old number's arc.
text = lettering('NCC-1701.D', 200, .24)
soft = nd.gaussian_filter(text / 255., 2.5)
LENGTH, RADIUS, CENTRE = 62., 118., 111.
HEIGHT = LENGTH * text.shape[0] / text.shape[1]
c = T.mean(1)
sel = (c[:, 0] > 3280) & (c[:, 0] < 3640) & (c[:, 1] > 1480) & (c[:, 1] < 2820) & (X[..., 1].max(1) < 10)
marks[1497:2804, 3306:3622, 3] = 0
for t, p in zip(T[sel], X[sel]):
    a, b = np.floor(t.min(0)).astype(int), np.ceil(t.max(0)).astype(int) + 1
    yy, xx = np.mgrid[a[1]:b[1], a[0]:b[0]]
    M = np.array([t[1] - t[0], t[2] - t[0]]).T
    if abs(np.linalg.det(M)) < 1e-6: continue
    k = (np.stack([xx + .5, yy + .5], -1) - t[0]) @ np.linalg.inv(M).T
    at = p[0] + k[..., :1] * (p[1] - p[0]) + k[..., 1:] * (p[2] - p[0])
    u = .5 + np.arctan2(at[..., 0], at[..., 2] - CENTRE) * RADIUS / LENGTH
    v = (RADIUS + HEIGHT / 2 - np.hypot(at[..., 0], at[..., 2] - CENTRE)) / HEIGHT
    ok = (k[..., 0] >= -.02) & (k[..., 1] >= -.02) & (k.sum(-1) <= 1.02) & (u >= 0) & (u < 1) & (v >= 0) & (v < 1)
    ok &= (yy >= 0) & (yy < 4096) & (xx >= 0) & (xx < 4096)
    ink = nd.map_coordinates(soft, [(v * text.shape[0]).clip(0, text.shape[0] - 1), (u * text.shape[1]).clip(0, text.shape[1] - 1)], order=1)
    marks[yy[ok], xx[ok], :3] = (22, 24, 34)
    marks[yy[ok], xx[ok], 3] = np.maximum(marks[yy[ok], xx[ok], 3], ink[ok] * 255)
new['Markings'] = png(marks)

for side, (x0, y0) in PLACE.items():
    k = pylon & (np.sign(P[:, 0]) == side)
    uv[k, 0] = (x0 + (P[k, 2] + 251 if side < 0 else -184.5 - P[k, 2]) * DENSITY) / 4096
    uv[k, 1] = (y0 + (-41.7 - P[k, 1]) * DENSITY) / 4096
    raw[k, 0] -= side * .3  # clear of the curved hull

# ---- write ----
names = {im['bufferView']: im['name'] for im in j['images']}
buf = bytearray()
for i, v in enumerate(j['bufferViews']):
    b = new.get(names.get(i)) or view(i)
    buf += b'\0' * (-len(buf) % 4)
    v['byteOffset'], v['byteLength'] = len(buf), len(b)
    buf += b
buf += b'\0' * (-len(buf) % 4)
j['buffers'] = [{'byteLength': len(buf)}]
js = json.dumps(j, separators=(',', ':')).encode()
js += b' ' * (-len(js) % 4)
open(OUT, 'wb').write(b'glTF' + struct.pack('<II', 2, 28 + len(js) + len(buf)) + struct.pack('<I', len(js)) + b'JSON' + js +
                      struct.pack('<I', len(buf)) + b'BIN\0' + buf)
