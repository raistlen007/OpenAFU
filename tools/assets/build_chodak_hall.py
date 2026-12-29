# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the hall of the film finale2 in which a Chodak comes out of the liquid, and the Chodak himself: the figure of
# build_chodak_bridge.py in green, with arms. Needs numpy, scipy and Pillow.
# By Scavanger (https://github.com/Scavanger); the Chodak's face, the blink and the colours of the hall were changed after the film.
#
#   python build_chodak_hall.py <folder>     figure.glb, shadow.glb, hall.glb, liquid.glb, floor.glb and shade.glb
#
# Metres, +y up, he looks along +z and his middle on the floor is the origin. The engine has no mirrors: the scene draws figure and hall a second
# time upside down below the floor, which is see-through. While the liquid sinks, only what is above it may show, so his body is cut into
# slices that the animation "Rise" lets appear one after the other. It also moves the arms. It runs from picture 637 of the film to 820, 15 a second.
import sys
import numpy as np
from scipy import ndimage as nd
from scipy.interpolate import PchipInterpolator
import build_chodak_bridge as bridge
bridge.EYE = (128, 474, 41, 76, np.radians(33))  # smaller, lower and more aslant than those of the one on the bridge
bridge.mouth = lambda X: 654 + 62 * (np.abs(X) / 215) ** 4  # a scowl: level, with its ends drawn down
from build_chodak_bridge import CROWN, EYE, POINT, SIDE, TOP as HEAD, around, body, cloud, eye, figure as whole, mouth, paint_eyes, smooth
from build_glass_dome import Set, cone, egg, join, light, mix, noise, picture, skin_over
from build_spacedock import Paint, jpeg

FIRST, LAST = 637, 820
TALL, BASE, STRETCH = 1.30, 1117, 1.1  # his height, where the sheet of his skin is cut off, how much longer he is than on the bridge
TOP = 47.0
BLINK = PchipInterpolator([637, 771.5, 772, 773, 774, 775, 776.5, 791.5, 793, 794, 795, 796, 797, 798.5, 820], [0, 0, .22, .52, .70, .86, 1, 1, .86, .68, .48, .30, .15, 0, 0])  # how far his eyes are closed
STOUT = 1.09  # how much broader he is
SMALLER = [.80, .82, 1]  # the eyes, against those on the bridge
LIDS = 20  # shapes of the lids between open and closed
LEVEL = PchipInterpolator([637, 655, 662, 672, 680, 690, 700, 720, 745, 820], [1.03, 1.02, .84, .37, .22, .14, .11, .06, .02, .015])  # of the liquid
HANDS = {-1: PchipInterpolator([655, 672, 680, 690, 700, 710, 720, 732, 745, 756, 768, 775, 782, 788, 794, 798, 802, 806, 820], [(-.62, .12), (-0.74, 0.33), (-0.92, 0.17), (-1.01, 0.17), (-1.18, 0.33), (-1.29, 0.41), (-1.32, 0.51), (-1.35, 0.61), (-1.21, 0.62), (-1.17, 0.60), (-1.21, 0.59), (-1.24, 0.55), (-1.26, 0.46), (-1.29, 0.42), (-1.31, 0.41), (-1.33, 0.41), (-1.35, 0.42), (-1.38, 0.44), (-1.40, 0.44)]),
         1: PchipInterpolator([655, 672, 680, 690, 700, 710, 720, 732, 745, 756, 768, 775, 782, 788, 794, 798, 802, 806, 820], [(.58, .12), (0.66, 0.33), (0.75, 0.24), (0.96, 0.17), (1.04, 0.31), (1.09, 0.38), (1.12, 0.49), (1.21, 0.66), (1.25, 0.78), (1.27, 0.84), (1.28, 0.88), (1.32, 0.88), (1.35, 0.86), (1.37, 0.83), (1.37, 0.81), (1.38, 0.80), (1.39, 0.80), (1.40, 0.79), (1.42, 0.79)])}


def metres(p):
    return np.stack([p[..., 0] * STOUT / 100, TALL + (p[..., 1] - TOP) * STRETCH / 100, p[..., 2] / 100], -1)


def paint_green():
    p = Paint(4096, 2048, (0, 0, 0), 12)
    rng, shape = p.rng, (2048, 4096)
    t, Y = np.meshgrid(np.linspace(-1, 1, 4096), np.linspace(CROWN, BASE, 2048))
    X = SIDE(Y) * np.sin(around(t))
    front = smooth(np.cos(around(t)), .1, .5)
    x = np.abs(X)

    def on(c, k):
        p.base[:] += (np.array(c, np.float32) - p.base) * np.clip(k, 0, 1)[..., None].astype(np.float32)
    big, mid, fine = cloud(rng, shape, (90, 110)), cloud(rng, shape, (22, 28)), cloud(rng, shape, (4, 6))
    net = np.exp(-(cloud(rng, shape, (22, 26)) / .14) ** 2)
    web = np.exp(-(cloud(rng, shape, (9, 12)) / .16) ** 2)
    p.base[:] = (46, 84, 52)
    on((112, 190, 124), smooth(mid + .6 * big + .25 * fine, -.3, 1.6) * .85)  # blotches
    p.base *= (1 + .16 * mid + .06 * fine)[..., None]
    k = np.clip(net * .7 + web * .5, 0, .9)
    on((22, 40, 26), k * smooth(mid - big * .4, -1.4, .6) * .55)
    # yellow about the eyes and down the cheeks, brightest from beside the nose to the corners of the mouth
    a, b = eye(X, Y)
    r = np.hypot(a, b)
    reach = 175 + 95 * smooth(Y, 480, 620)  # the yellow spreads sideways over the cheeks
    face = np.exp(-((x - 120) / reach) ** 4 - ((Y - 500) / 175) ** 4) * front
    on((172, 166, 70), face * (.80 + .30 * mid))
    on((240, 226, 116), face * smooth(mid + .6 * fine, -.3, 1.1) * .85)
    along, off = ((x - 70) * .86 + (Y - 572) * .5) / 200, (x - 70) * -.5 + (Y - 572) * .86  # the cheek's ridge
    ridge = np.exp(-((off + 4) / (32 + 16 * along)) ** 2) * smooth(along, -.12, .06) * (1 - smooth(along, .72, 1.1)) * front
    on((250, 238, 156), ridge * (1.0 + .22 * mid))
    lines = np.cos((r - 1.33) * 2 * np.pi / .42 + mid * .8) * np.exp(-((r - 1.75) / .5) ** 2) * (.35 + .65 * smooth(b, -.5, .5))
    p.base *= (1 + .95 * np.clip(lines, -1, .25) * front)[..., None]
    # the crown and a broad stripe down the nose are nearly black
    on((26, 34, 24), (1 - smooth(Y + mid * 34 + 60 * np.cos(way(t) * 7), 130, 330)) * .92)
    on((26, 28, 22), np.exp(-(x / (50 + 22 * np.exp(-((Y - 520) / 60) ** 2))) ** 4) * front * .95)
    on((66, 66, 50), np.exp(-(x / 20) ** 2) * front * smooth(Y, 300, 420) * (1 - smooth(Y, 590, 640)) * .7)
    on((12, 15, 10), (1 - smooth(r, 1.0, 1.26)) * front)
    # below the mouth the skin is dim; the lip is a pale line between two dark ones, over the dark front
    on((44, 62, 40), smooth(Y, 640, 760) * .6)
    m = Y - mouth(X)
    wide = 1 - smooth(x, 208, 232)
    on((16, 18, 12), np.exp(-((m + 33) / 7) ** 2) * wide * front * smooth(x, 20, 60) * .85)
    on((236, 228, 170), np.exp(-((m + 16) / 9) ** 2) * wide * front * (.45 + .55 * smooth(x, 40, 100)))
    edge = 226 + 34 * smooth(Y, 690, 1000) + mid * 4
    # the front there is only dimmer than the sides and runs out into them; what darkens it is the shadow of the mouth (shade() below)
    soft = smooth(m, -5, 3) * (1 - smooth(x + mid * 26 + big * 14, edge - 95, edge + 55)) * front
    on((88, 106, 68), soft * (.62 + .22 * mid + .10 * fine))  # (it faces neither of the lights: painted lighter it comes out dimmer all the same)
    on((14, 17, 11), np.exp(-((m - 3) / 7) ** 2) * wide * front * .9)  # the crease under the lip
    on((20, 32, 22), smooth(Y, 800, 1080) * (.75 - .35 * soft))
    p.base[:] = np.clip(p.base, 3, 238)
    p.high[:] = (k * 1.1 + fine * .25 + mid * 1.2) * (1 - .25 * soft) + lines * 1.6
    p.shine[:] = np.clip(128 + mid * 14 - k * 20 + 45 * soft, 70, 225)
    return p


def way(t):
    return around(t)


def yellow_eyes():
    p = paint_eyes()
    y, x = np.mgrid[0:512, 0:512] / 255.5 - 1
    hot = np.exp(-((x + .15) / .55) ** 2 - ((y + .15) / .62) ** 2)
    p.glow[..., 1] = p.glow[..., 1] * .7 + (45 + 120 * hot) * (p.glow[..., 0] / 255)
    p.glow[..., 2] = p.glow[..., 2] * .5 + 60 * hot ** 2 * (p.glow[..., 0] / 255)
    return p


def paint_lid():  # the folded skin that slides over the eye: across, and from under the brow (top) to its edge
    p = Paint(512, 256, (92, 104, 58), 9, False)
    y, x = np.mgrid[0:256, 0:512].astype(np.float32)
    x, y = x / 511 * 2 - 1, y / 255
    n, m = cloud(p.rng, (256, 512), 7), cloud(p.rng, (256, 512), (4, 30))
    folds = np.cos((y + .05 * x * x + .012 * m) * 2 * np.pi * 5.5)
    p.base *= (1 + .10 * n + .20 * folds * (1 - .55 * y))[..., None]
    ridge = np.clip(folds, 0, 1) ** 3 * (1 - smooth(y, .30, .62)) * (.8 + .2 * m)
    p.base += (np.array((214, 200, 108), np.float32) - p.base) * np.clip(ridge * .75, 0, 1)[..., None]
    p.base *= (1 - .45 * smooth(y, .45, .93))[..., None]
    p.base += (np.array((14, 16, 11), np.float32) - p.base) * smooth(y, .95, .985)[..., None]  # the edge
    p.base[:] = np.clip(p.base, 3, 238)
    p.high[:] = folds * 2.2 + n * .5
    p.shine[:] = 125
    return p


def lid(closed, side):  # one eyelid, in cm like the eyes of figure() and moved like them: it lies closely over the ball
    x, y, w, h, lean = EYE
    u, v = np.meshgrid(np.linspace(-1, 1, 49), np.linspace(0, 1, 25))
    a = 1.06 * np.sin(u * np.pi / 2)
    rim = 1.06 * np.cos(u * np.pi / 2)
    b = rim * (1 - 2 * closed * v)
    r2 = a * a + b * b
    s = (a - .16 * (b * b - .4)) * w
    X = side * (x + s * np.cos(lean) + b * h * np.sin(lean))
    Y = y - (b * h * np.cos(lean) - s * np.sin(lean))
    half = SIDE(Y)
    z = half * POINT * .8 * np.sqrt(1 - (X / half) ** 2) - 2.6 + 3.3 * np.sqrt(np.clip(1.22 - r2, 0, None)) + .55 + .25 * smooth(v, .75, .92) * (1 - smooth(v, .96, 1.))
    p = np.stack([X * POINT, HEAD - (Y - CROWN) * POINT, z], -1)
    uv = np.stack([u / 2 + .5, 1 - (1 - v) * max(closed, .12)], -1)  # the skin comes out from under the brow, its edge first
    tri, uv, n = grid(p, uv)
    if n[..., 2].mean() < 0:
        tri, uv, n = tri[:, ::-1], uv[:, ::-1], -n[:, ::-1]
    return tri, uv, n


def paint_arm():
    p = Paint(1024, 512, (96, 92, 50), 5)
    n, m = cloud(p.rng, (512, 1024), 8), cloud(p.rng, (512, 1024), (5, 24))
    p.base *= (1 + .18 * n)[..., None]
    p.base += (np.array((34, 38, 24), np.float32) - p.base) * (np.exp(-(m / .3) ** 2) * .7)[..., None]
    p.high[:] = m * 1.2 + n
    p.shine[:] = 130
    return p


def rod(length, r0, r1, knobs, seed, steps=40, sides=28):  # along +x, uneven like a branch
    rng = np.random.default_rng(seed)
    u = np.linspace(0, 1, steps)
    r = r0 + (r1 - r0) * u
    for at, wide, high in knobs:
        r = r + high * np.exp(-((u - at) / wide) ** 2)
    r = r * np.sqrt(np.clip(1 - np.maximum(0, (np.abs(u - .5) - .44) / .06) ** 2, 0, 1)) + 1e-4
    f = np.linspace(0, 2 * np.pi, sides + 1)
    bend = .008 * np.sin(u * np.pi * 2 + rng.uniform(0, 6))
    x = np.repeat((u * (length + .06) - .03)[:, None], sides + 1, 1)  # the round ends reach into one another
    wob = 1 + .10 * np.sin(f * 2 + u[:, None] * 5) + .06 * np.sin(f * 3 - u[:, None] * 9)
    return np.stack([x, r[:, None] * wob * np.cos(f) + bend[:, None], r[:, None] * wob * np.sin(f)], -1), np.stack([x * 3, np.repeat((f / 6.2832)[None], steps, 0)], -1)


def hand():  # palm upwards, the fingers' claws curl up round the ball that floats above it; +x points away from him
    v = lambda *p: np.array(p, float)

    def field(q):
        d = egg(q, v(.055, 0, 0), np.eye(3), (.062, .022, .045))
        d = join(d, cone(q, v(-.02, 0, 0), v(.03, 0, 0), .026, .028), .02)
        for a, long in ((-62, .8), (-24, 1.), (12, 1.05), (46, .95), (150, .7)):
            c = np.array([np.cos(np.radians(a)), 0, np.sin(np.radians(a))])
            p0 = v(.055, 0, 0) + c * [.045, 0, .036]
            p1 = p0 + (c * .045 + [0, .012, 0]) * long
            p2 = p1 + (c * .022 + [0, .040, 0]) * long
            p3 = p2 + (-c * .008 + [0, .036, 0]) * long
            d = join(d, cone(q, p0, p1, .013, .011), .01)
            d = join(d, cone(q, p1, p2, .011, .0085), .006)
            d = join(d, cone(q, p2, p3, .008, .002), .003)
        return d
    p, n, t = skin_over(field, np.array([-.06, -.05, -.13]), np.array([.19, .13, .13]), .0042)
    return p[t], np.stack([p[..., 0] * 3, p[..., 2] * 3], -1)[t], n[t]


def turn(x, up):  # the quaternion that brings +x to x and +y close to up
    x = x / np.linalg.norm(x)
    z = np.cross(x, up); z /= np.linalg.norm(z)
    from scipy.spatial.transform import Rotation
    return Rotation.from_matrix(np.stack([x, np.cross(z, x), z], 1)).as_quat()


class Figure(Set):
    def part(self, name, tri, uv, normal, material, **node):
        v = np.concatenate([tri, normal, uv], 2).reshape(-1, 8).astype(np.float32)
        one, index = np.unique(v, axis=0, return_inverse=True)
        a = {'POSITION': self.accessor(one[:, :3], 'VEC3', min=one[:, :3].min(0).tolist(), max=one[:, :3].max(0).tolist()),
             'NORMAL': self.accessor(one[:, 3:6], 'VEC3'), 'TEXCOORD_0': self.accessor(one[:, 6:], 'VEC2')}
        self.meshes.append({'name': name, 'primitives': [{'attributes': a, 'indices': self.accessor(index.ravel().astype(np.uint32), 'SCALAR'), 'material': material}]})
        self.nodes.append({'name': name, 'mesh': len(self.meshes) - 1, **node})
        return len(self.nodes) - 1


def grid(p, uv):
    n = np.cross(np.gradient(p, axis=0), np.gradient(p, axis=1))
    n /= np.linalg.norm(n, axis=2, keepdims=True) + 1e-12
    q = lambda a: np.concatenate([np.stack([a[:-1, :-1], a[1:, :-1], a[1:, 1:]], 2).reshape(-1, 3, a.shape[-1]), np.stack([a[:-1, :-1], a[1:, 1:], a[:-1, 1:]], 2).reshape(-1, 3, a.shape[-1])])
    return q(p), q(uv), q(n)


def figure(path, shadow=False):
    m = Figure()
    ks = np.arange(FIRST, LAST + 1)
    clock = m.accessor(((ks - FIRST) / 15).astype(np.float32), 'SCALAR', min=[0.], max=[float((LAST - FIRST) / 15)])
    anim = {'name': 'Rise', 'channels': [], 'samplers': []}

    def lit(i):
        m.materials[i]['emissiveFactor'] = [.10, .11, .10]
        m.materials[i]['emissiveTexture'] = m.materials[i]['pbrMetallicRoughness']['baseColorTexture']
        m.materials[i]['doubleSided'] = True

    def move(node, path_, values, how='LINEAR', time=clock):
        a = np.array(values, np.float32)
        anim['samplers'].append({'input': time, 'output': m.accessor(a, {3: 'VEC3', 4: 'VEC4'}[a.shape[1]]), 'interpolation': how})
        anim['channels'].append({'sampler': len(anim['samplers']) - 1, 'target': {'node': node, 'path': path_}})
    if shadow:
        skin = arm = len(m.materials)
        m.materials.append({'name': 'Shadow', 'doubleSided': True, 'extensions': {'KHR_materials_unlit': {}}, 'pbrMetallicRoughness': {'baseColorFactor': [.055, .012, .022, 1], 'metallicFactor': 0, 'roughnessFactor': 1}})
    else:
        skin, eyes, arm = m.painted('Skin', paint_green(), 'Skin_light'), m.painted('Eyes', yellow_eyes(), 'Eyes'), m.painted('Arms', paint_arm(), 'Arm_light')
        for i in (skin, arm):
            lit(i)
        across, tall, slices = 280, 391, 65
        t, Y = np.meshgrid(np.linspace(-1, 1, across), np.linspace(CROWN + .5, BASE, tall))
        p = metres(body(t, np.minimum(Y, 899) * 0 + Y))
        uv = np.stack([(t + 1) / 2, (Y - CROWN) / (BASE - CROWN)], -1)
        tri, tuv, n = grid(p, uv)
        row = np.concatenate([np.repeat(np.arange(tall - 1), across - 1)] * 2)
        for i in range(slices):
            k = row // 6 == i
            foot = tri[k][..., 1].min()
            node = m.part('Slice_%02d' % i, tri[k], tuv[k], n[k], skin)
            move(node, 'scale', [[1, 1, 1] if LEVEL(f) < foot + .012 else [0, 0, 0] for f in ks], 'STEP')
        _, (tri, tuv, n) = whole(440, 40)
        middles = {}
        for s in (-1, 1):  # smaller than on the bridge, and yellow: the sheet's hot middle fills them
            k = np.sign(tri[..., 0].mean(1)) == s
            mid = middles[s] = tri[k].reshape(-1, 3).mean(0)
            tri[k] = (tri[k] - mid) * SMALLER + mid + [0, 0, .25]
        tri = metres(tri)
        node = m.part('Eyes', tri, tuv, n / np.linalg.norm(n, axis=2, keepdims=True), eyes)
        low = tri[..., 1].min()
        move(node, 'scale', [[1, 1, 1] if LEVEL(f) < low + .06 else [0, 0, 0] for f in ks], 'STEP')
        # He blinks once, slowly. The engine moves whole parts only: the lids are there in many shapes, of which one shows at a time.
        skin = m.painted('Lids', paint_lid(), 'Skin_light')
        lit(skin)
        fine = np.arange(FIRST, LAST, 1 / 12)
        at = np.round(BLINK(fine) * LIDS).astype(int)
        for i in range(1, LIDS + 1):
            parts = []
            for s in (-1, 1):
                t, u, n = lid(i / LIDS, s)
                parts.append((metres((t - middles[s]) * SMALLER + middles[s] + [0, 0, .25]), u, n))
            node = m.part('Lids_%02d' % i, *(np.concatenate(q) for q in zip(*parts)), skin)
            on = at == i
            turns = np.r_[0, np.nonzero(np.diff(on))[0] + 1]
            time = m.accessor(((fine[turns] - FIRST) / 15).astype(np.float32), 'SCALAR', min=[0.], max=[float((fine[turns[-1]] - FIRST) / 15)])
            move(node, 'scale', [[1, 1, 1] if k else [0, 0, 0] for k in on[turns]], 'STEP', time)
    long = .46
    for side in (-1, 1):
        parts = []
        for name, r0, r1, knobs, seed in (('Upper', .056, .036, ((.5, .2, .006), (.97, .08, .008)), 1), ('Fore', .040, .024, ((.12, .1, .006), (.6, .2, .005)), 2)):
            p, uv = rod(long, r0, r1, knobs, seed + side)
            parts.append((name, *grid(p, uv)))
        parts.append(('Hand', *hand()))
        nodes = []
        for name, tri, uv, n in parts:
            if (n * np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])[:, None]).sum() < 0:
                n = -n if name != 'Hand' else n
            nodes.append(m.part(name + ('_L' if side < 0 else '_R'), tri, uv, n, arm))
        T, Q, L = [[], [], []], [[], [], []], []
        for f in ks:
            x, y = HANDS[side](max(f, 655))
            S, H = np.array([side * .44, .47, -.02]), np.array([x - side * .05, y, .06])
            d = H - S
            far = np.linalg.norm(d)
            reach = min(long, far * (.60 - .092 * smooth(np.float64(f), 690, 718)))  # nearly straight in the end
            bend = smooth(np.float64(f), 695, 722)  # the elbow points up at first and hangs in the end
            pole = np.array([side * .5, 1., -.2]) * (1 - bend) + np.array([0, -1., -.3]) * bend
            u = d / np.linalg.norm(d)
            pole = pole - u * (pole @ u)
            E = S + u * far / 2 + pole / np.linalg.norm(pole) * np.sqrt(max(reach ** 2 - far ** 2 / 4, 0))
            L.append(np.linalg.norm(E - S) / long)
            up = np.array([0, 1., 0])
            out = np.array([side * 1., (H - E)[1] / reach * .5, .12])
            for i, (at, q) in enumerate(((S, turn(E - S, up)), (E, turn(H - E, up)), (H, turn(out, up)))):
                T[i].append(at)
                Q[i].append(q if not Q[i] or np.dot(q, Q[i][-1]) > 0 else -q)
        for i, node in enumerate(nodes):
            move(node, 'translation', T[i]); move(node, 'rotation', Q[i]); move(node, 'scale', [[1 if i == 2 else l, 1, 1] if LEVEL(f) < .46 else [0, 0, 0] for f, l in zip(ks, L)], 'STEP')
    m.animations.append(anim)
    m.save(path, 'Chodak-Hall-Figure', 'Made for OpenAFU', 'build_chodak_hall.py')


# ---- the hall ---------------------------------------------------------------------------------------------------------

WALL, HIGH, REACH = 9.0, 7.0, np.radians(125)


LAYERS = 36  # of the shadow under his mouth
CAST = PchipInterpolator([0, .3, .7, 1], [676, 685, 700, 723])  # the picture in which each comes, first to last


def shade(path):  # The shadow that his upper lip throws down his front once the balls of light are above it: thin dark layers close to the
    # skin that come one after the other, each a little longer and wider than the one before, so that it creeps down and deepens as the hands rise.
    side, n = 6, 384
    rng = np.random.default_rng(31)
    high, wide = 1075, 330  # it ends at this row of the skin's sheet and this far from the middle
    y, x = np.mgrid[0:n, 0:n] / (n - 1)
    X, Y = (x * 2 - 1) * wide, 640 + y * (high - 640)
    rough, spots = noise(rng, n, n, 7, 9, False), noise(rng, n, n, 2.2, 2.8, False)
    rough = rough + .7 * spots
    pic = np.zeros((side * n, side * n, 4), np.float32)
    m = Figure()
    ks = np.arange(FIRST, LAST + 1)
    clock = m.accessor(((ks - FIRST) / 15).astype(np.float32), 'SCALAR', min=[0.], max=[float((LAST - FIRST) / 15)])
    anim = {'name': 'Rise', 'channels': [], 'samplers': []}
    layers = []
    for i in range(LAYERS):
        u = i / (LAYERS - 1)
        k = float(CAST(u))
        long = 90 + 420 * u ** .8  # from the lip down
        reach = 165 + 62 * u + 38 * smooth(Y, 700, 1000) * u  # the light comes from both sides: it is narrower there where they reach round
        fade = 60 - 38 * u
        a = smooth(Y - mouth(X), -4, 5 + 6 * u) * (1 - smooth(np.abs(X) + rough * (15 - 8 * u) + 26 * (1 - smooth(Y - mouth(X), 0, 40)), reach - fade, reach + fade))
        a *= 1 - smooth(Y - mouth(X) + rough * 12, long * .35, long)
        floor = TALL + (HEAD - (Y - CROWN) * POINT - TOP) * STRETCH / 100  # its height there: nothing of it may lie in the liquid
        a *= smooth(floor, LEVEL(k) + .01, LEVEL(k) + .05)
        r, c = divmod(i, side)
        pic[r * n:r * n + n, c * n:c * n + n, 3] = np.clip(a, 0, 1) * (.060 + .024 * u) * 255 * (1 - .3 * smooth(Y, 800, 1050))
        layers.append((k, r, c))
    pic[..., :3] = (7, 11, 9)
    skin = m.glowing('Shade', picture(pic[..., :3], pic[..., 3] / 255), clear=True)
    s, v = np.meshgrid(np.linspace(0, 1, 29), np.linspace(0, 1, 29))
    v = v ** 1.7  # closer rows about the lip
    Y = 640 + v * (high - 640)
    t = np.linspace(-1, 1, 4001)
    at = np.empty_like(Y)
    for j in range(29):  # where round him X is (s * 2 - 1) * wide, on the front
        w, a = SIDE(Y[j, 0]), around(t)
        front = np.cos(a) > 0
        at[j] = np.interp(np.clip((s[j] * 2 - 1) * wide, -w * .98, w * .98), w * np.sin(a[front]), t[front])
    skin_at = metres(body(at, Y))
    for i, (k, r, c) in enumerate(layers):
        out = skin_at + np.stack([0 * s, 0 * s, .007 + 0 * s + i * .0001], -1)
        edge = 1.5 / n
        uv = np.stack([(c + edge + s * (1 - 2 * edge)) / side, (r + edge + v * (1 - 2 * edge)) / side], -1)
        node = m.part('Shade_%02d' % i, *grid(out, uv), skin)
        a = np.array([[1, 1, 1] if f >= k else [0, 0, 0] for f in ks], np.float32)
        anim['samplers'].append({'input': clock, 'output': m.accessor(a, 'VEC3'), 'interpolation': 'STEP'})
        anim['channels'].append({'sampler': i, 'target': {'node': node, 'path': 'scale'}})
    m.animations.append(anim)
    m.save(path, 'Chodak-Hall-Shade', 'Made for OpenAFU', 'build_chodak_hall.py')


def paint_wall(w=4096, h=1536):  # across: -REACH to REACH seen from the middle (0 is behind him); down from HIGH
    rng = np.random.default_rng(17)
    y = HIGH * (1 - np.mgrid[0:h, 0:w][0] / h)
    a = np.degrees(-REACH + 2 * REACH * np.mgrid[0:h, 0:w][1] / w)
    big, mid, small = noise(rng, h, w, 190, 80), noise(rng, h, w, 80, 34), noise(rng, h, w, 32, 16)
    c = np.empty((h, w, 3), np.float32)
    c[:] = (164, 130, 164)
    c = mix(c, (232, 150, 198), smooth(big + .5 * mid + .2 * small, .0, 1.3))
    c = mix(c, (84, 78, 100), smooth(-big + .7 * mid + .25 * small, -.1, 1.4))
    c = mix(c, (212, 160, 236), smooth(mid - .3 * big, .5, 1.9))
    c = mix(c, (214, 122, 124), smooth(small * .4 + mid + big * .3, 1.0, 2.2) * .7)
    c *= (1 + .035 * small)[..., None]
    glow = np.zeros((h, w), np.float32)
    for at, up, wide, tall in ((24, 2.05, 8, .85), (-41, 2.3, 11, 1.2), (-8, 3.6, 9, .8), (-70, 2.2, 9, 1.1), (62, 2.6, 12, 1.2)):  # lamps behind the mist
        d = np.sqrt(((a - at) / wide) ** 2 + ((y - up) / tall) ** 2) + .08 * mid
        c = mix(c, (255, 236, 255), (1 - smooth(d, .15, 1.25)) * .85)
        glow = np.maximum(glow, (1 - smooth(d, .05, .8)) * .55)
    haze = 1 - smooth(y + .16 * mid + .08 * small, .15, .95)
    c = mix(c, (96, 68, 88), haze)
    c = mix(c, (94, 56, 68), (1 - smooth(y + .12 * mid, .0, .5)) * .8)
    return light(c), np.repeat(glow[..., None] * 200, 3, 2)


def paint_hoop(n=256):
    rng = np.random.default_rng(2)
    v = np.mgrid[0:n, 0:4 * n][0] / n
    k = noise(rng, n, 4 * n, 6, 60)
    c = np.empty((n, 4 * n, 3), np.float32)
    c[:] = (104, 84, 104)
    c = mix(c, (196, 172, 196), smooth(v, .50, .53) * (1 - smooth(v, .93, .97)))
    c = mix(c, (112, 84, 110), (1 - smooth(v, .0, .08)) * .7)
    c *= (1 + .05 * k)[..., None]
    a = np.where(v < .5, .42, .52)
    return light(c), a


def hoop(m, material, bottom, wide, tall, yaw, name):  # a hanging loop, flat, its lowest point at bottom
    t = np.linspace(0, 2 * np.pi, 161)
    rows = []
    for s in (1.0, .60):
        rows.append(np.stack([wide * s * np.sin(t), tall - (tall - wide * (1 - s)) * np.cos(t), 0 * t], -1))
    p = np.stack([rows[0] + (rows[1] - rows[0]) * k for k in np.linspace(0, 1, 9)])
    c, s = np.cos(np.radians(yaw)), np.sin(np.radians(yaw))
    p = p @ np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]]) + bottom
    m.sheet(p, np.stack(np.meshgrid(t / (2 * np.pi), np.linspace(0, 1, 9)), -1), material, name)


def hall(path):
    m = Set()
    paint, lamps = paint_wall()
    wall = m.glowing('Wall', jpeg(paint, 92))
    m.materials[wall].update({'emissiveTexture': m.picture(jpeg(lamps[::4, ::4], 90)), 'emissiveFactor': [1, .92, 1], 'extras': {'afu_emission': 'Lamps'}})
    a, y = np.meshgrid(np.linspace(-REACH, REACH, 181), np.linspace(HIGH, 0, 12))
    m.sheet(np.stack([WALL * np.sin(a), y, -WALL * np.cos(a)], -1), np.stack([(a / REACH + 1) / 2, 1 - y / HIGH], -1), wall, 'Wall')
    band = m.glowing('Hoop', picture(*paint_hoop()), True)
    for i, (at, wide, tall, yaw) in enumerate(HOOPS):
        hoop(m, band, np.array(at), wide, tall, yaw, 'Hoop_%d' % i)
    m.save(path, 'Chodak-Hall', 'Made for OpenAFU', 'build_chodak_hall.py')


HOOPS = [((-1.1, 1.2, -6.8), 1.05, 2.3, 8), ((5.0, 1.1, -6.4), 1.15, 2.3, -30), ((-4.7, .50, -3.2), .95, 1.9, 38), ((-7.4, .7, -1.5), 1.0, 2.0, 70), ((8.2, .4, -2.0), 1.0, 2.2, -70)]


def disc(m, material, r, middle, name, rings=24):
    rr, aa = np.meshgrid(np.linspace(0, 1, rings) * r, np.linspace(0, 2 * np.pi, 129), indexing='ij')
    x, z = rr * np.cos(aa), rr * np.sin(aa)
    m.sheet(np.stack([x + middle[0], 0 * x, z + middle[1]], -1), np.stack([x / r / 2 + .5, z / r / 2 + .5], -1), material, name)


def liquid(path, n=2048):
    rng = np.random.default_rng(8)
    z, x = (np.mgrid[0:n, 0:n] / (n - 1) * 2 - 1) * 9
    far = np.hypot(x, z)
    c = np.empty((n, n, 3), np.float32)
    c[:] = (66, 50, 68)
    big, mid = noise(rng, n, n, 60, 110, False), noise(rng, n, n, 4, 26, False)
    c = mix(c, (44, 37, 50), smooth(big, 0, 1.5))
    c = mix(c, (100, 78, 126), smooth(-big, .5, 1.8) * .7)
    c = mix(c, (92, 58, 68), smooth(far, 2.4, 4.2))
    c = mix(c, (126, 66, 70), smooth(noise(rng, n, n, 90, 150, False), .6, 1.8) * .6)
    waves = np.sin(far * 30 + mid * 1.1) * np.exp(-((far - .9) / .8) ** 2)
    c *= (1 + .10 * waves + .06 * mid)[..., None]
    a = np.clip(.80 + .05 * waves + .17 * smooth(far, 1.9, 3.2), 0, .985)
    m = Set()
    disc(m, m.glowing('Liquid', picture(light(c), a), True), 9.3, (0, 0), 'Liquid', 40)
    m.save(path, 'Chodak-Hall-Liquid', 'Made for OpenAFU', 'build_chodak_hall.py')


def floor(path, n=1536):  # a polished platform that comes to light when the liquid is gone
    rng = np.random.default_rng(9)
    z, x = np.mgrid[0:n, 0:n] / (n - 1) * 2 - 1
    r = np.hypot(x, z)
    big, mid = noise(rng, n, n, 90, 120, False), noise(rng, n, n, 30, 40, False)
    c = np.empty((n, n, 3), np.float32)
    c[:] = (182, 144, 114)
    c = mix(c, (192, 122, 102), smooth(big, 0, 1.6))
    c = mix(c, (150, 138, 116), smooth(-big, .3, 1.6))
    c = mix(c, (238, 200, 158), smooth(r, .72, .97) * .55)
    c *= (1 + .02 * mid)[..., None]
    a = (.40 + .34 * smooth(r, .55, 1.)) * (1 - smooth(r, .97, 1.))
    m = Set()
    disc(m, m.glowing('Floor', picture(light(c), a), True), 2.15, (0, 1.30), 'Floor')
    m.save(path, 'Chodak-Hall-Floor', 'Made for OpenAFU', 'build_chodak_hall.py')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit('python build_chodak_hall.py <folder>')
    out = sys.argv[1]
    figure(out + '/figure.glb'); figure(out + '/shadow.glb', True); hall(out + '/hall.glb'); liquid(out + '/liquid.glb'); floor(out + '/floor.glb'); shade(out + '/shade.glb')
