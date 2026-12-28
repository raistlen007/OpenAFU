# SPDX-License-Identifier: GPL-3.0-or-later
# Finds the camera of an original film shot in which one of our models stands in for the ship, so that a scene in
# Enhancements/Cinematics can follow the film. Needs numpy, scipy and Pillow.
#
#   openafu-cutscenes <film> --dump film.rgb
#   python match_camera.py film.rgb <model>/cinematic.glb marks.json out.json [check.png]
#
# marks.json (write it by hand, one per shot; keep it, the pictures and the check picture out of the repository):
#   {"first": 14, "last": 318, "step": 4,           the film pictures to follow, counted from 0
#    "points": {"bridge": [1.1, 58, 142.6], ...},   places on the model, in metres
#    "pictures": {"110": {"bridge": [111.5, 85], ...}, ...},   where they are in some pictures (x, y; at least four each)
#    "red": ["starboard bussard", "port bussard"],  optional: two of the points that are red lights, found by their colour
#    "red_from": 50}                                 the first picture in which they show
#
# From every marked picture the outline of the model is matched to the film, picture by picture, both ways. Where two
# ways meet, the better match counts. One smooth curve is then laid through the shot. out.json holds the keys for
# camera.position and camera.orientation (ease "spline", fov 29.01, frame 1.6). The model is taken to stand still.
import json, struct, sys, warnings
import numpy as np
from PIL import Image
from scipy import ndimage as nd
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

W, H, FPS = 320, 200, 15
F = 100 / np.tan(np.radians(29.01 / 2))


def triangles(path):
    d = open(path, 'rb').read()
    n = struct.unpack_from('<I', d, 12)[0]
    j, b = json.loads(d[20:20 + n]), d[28 + n:]
    types = {5121: 'u1', 5123: '<u2', 5125: '<u4', 5126: '<f4'}

    def read(i, width):
        a = j['accessors'][i]
        v = j['bufferViews'][a['bufferView']]
        t = np.dtype(types[a['componentType']])
        at, gap = v.get('byteOffset', 0) + a.get('byteOffset', 0), v.get('byteStride', 0) or t.itemsize * width
        flat = np.frombuffer(b, t, offset=at, count=(gap * (a['count'] - 1)) // t.itemsize + width)
        return np.lib.stride_tricks.as_strided(flat, (a['count'], width), (gap, t.itemsize)).copy()

    out = []

    def walk(i, m):
        n = j['nodes'][i]
        if n.get('name', '').startswith('LOD') and n['name'] != 'LOD0':
            return
        k = np.eye(4)
        if 'matrix' in n:
            k = np.array(n['matrix']).reshape(4, 4).T
        else:
            k[:3, :3] = Rotation.from_quat(n.get('rotation', [0, 0, 0, 1])).as_matrix() * np.array(n.get('scale', [1, 1, 1]))
            k[:3, 3] = n.get('translation', [0, 0, 0])
        m = m @ k
        if 'mesh' in n:
            for p in j['meshes'][n['mesh']]['primitives']:
                v = read(p['attributes']['POSITION'], 3) @ m[:3, :3].T + m[:3, 3]
                out.append(v[read(p['indices'], 1).ravel().astype(int).reshape(-1, 3)])
        for c in n.get('children', []):
            walk(c, m)

    for i in j['scenes'][j.get('scene', 0)]['nodes']:
        walk(i, np.eye(4))
    return np.concatenate(out)


def spread(t, n):  # n points, evenly over the surface
    rng = np.random.default_rng(1)
    a = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1)
    k, u = rng.choice(len(t), n, p=a / a.sum()), rng.random((n, 2))
    u = np.where(u.sum(1, keepdims=True) > 1, 1 - u, u)
    return t[k, 0] + u[:, :1] * (t[k, 1] - t[k, 0]) + u[:, 1:] * (t[k, 2] - t[k, 0])


# A pose: the turn from the world to the camera (a rotation vector; x right, y down, z forward) and the shift after it.
def project(x, p):
    y = Rotation.from_rotvec(p[:3]).apply(x) + p[3:]
    z = np.maximum(y[:, 2], 1)
    return np.stack([W / 2 + F * y[:, 0] / z, H / 2 + F * y[:, 1] / z], 1)


def eye(p):
    r = Rotation.from_rotvec(p[:3])
    return r, -r.inv().apply(p[3:])


def pose(r, c):
    return np.r_[r.as_rotvec(), r.apply(-c)]


class Matcher:
    def __init__(self, film, model, marks):
        self.film = film
        self.surface = spread(triangles(model), 130000)
        self.points = {k: np.array(v, float) for k, v in marks['points'].items()}
        self.marks = {int(k): v for k, v in marks['pictures'].items()}
        self.red = [self.points[k] for k in marks.get('red', [])]
        self.red_from = marks.get('red_from', 0)
        y, x = np.mgrid[0:H, 0:W]
        self.x, self.y = x / 160 - 1, y / 100 - 1

    def outline(self, p):
        q = np.floor(project(self.surface, p)).astype(int)
        q = q[(q[:, 0] >= 0) & (q[:, 0] < W) & (q[:, 1] >= 0) & (q[:, 1] < H)]
        m = np.zeros((H, W), bool)
        m[q[:, 1], q[:, 0]] = True
        return nd.binary_closing(m, np.ones((3, 3)), iterations=2)

    def reds(self, k):
        if len(self.red) != 2 or k < self.red_from:
            return None
        im = self.film[k]
        m = (im[..., 0] > 95) & (im[..., 1] < im[..., 0] * .5) & (im[..., 2] < im[..., 0] * .6)
        l, n = nd.label(nd.binary_dilation(m, iterations=2))
        spots = sorted([(m[l == i].sum(), nd.center_of_mass(m, l, i)) for i in range(1, n + 1)], reverse=True)[:2]
        if len(spots) < 2 or spots[1][0] < 4:
            return None
        return np.array([(c[1] + .5, c[0] + .5) for _, c in spots])

    def red_error(self, p, r):
        a = project(np.array(self.red), p)
        return min(a - r, a - r[::-1], key=lambda e: (e * e).sum()).ravel()

    # How much each point looks like the ship: colours learnt from the picture itself, inside and outside the outline.
    def likeness(self, k, m, margin):
        im = nd.gaussian_filter(self.film[k], (1, 1, 0)) / 60
        s = im.sum(2) + .15
        ch = [im[..., 0] / s, im[..., 2] / s, np.minimum(s, 4), np.log(s)]
        f = [np.ones_like(s)] + ch + [a * b for i, a in enumerate(ch) for b in ch[i:]]
        f += [self.x, self.y, self.x * self.y, self.x ** 2, self.y ** 2] + [c * self.x for c in ch] + [c * self.y for c in ch]
        f = np.stack([v.ravel() for v in f], 1)
        inside = nd.binary_erosion(m, iterations=margin, border_value=1).ravel()
        outside = ~nd.binary_dilation(m, iterations=margin + 1).ravel()
        w = inside / max(inside.sum(), 1) + outside / max(outside.sum(), 1)
        g = f * w[:, None]
        c = np.linalg.solve(f.T @ g + 1e-7 * np.eye(f.shape[1]), g.T @ np.where(inside, 1., -1.))
        return nd.gaussian_filter(nd.median_filter(np.clip((f @ c).reshape(H, W) * 1.25 + .5, 0, 1), 5), 1.2)

    def refine(self, k, p):
        r, unit, cost = self.reds(k), np.array([.01, .01, .01, 6, 6, 12]), 0
        for margin in (7, 4):
            m = self.outline(p)
            if m.sum() < 60:
                return p, np.inf
            goal = self.likeness(k, m, margin)
            near = nd.binary_dilation(m, iterations=9) & ~nd.binary_erosion(m, iterations=9, border_value=1)
            near = nd.gaussian_filter(near.astype(float), 1)

            def error(u):
                d = (nd.gaussian_filter(self.outline(p + u * unit).astype(float), 1.2) - goal) * near
                e = [d[::2, ::2].ravel(), d[1::2, 1::2].ravel()]
                if r is not None:
                    e.append(self.red_error(p + u * unit, r) * 2)
                return np.concatenate(e)

            u, cost = descend(error)
            p = p + u * unit
        return p, cost

    def start(self, k):
        names = list(self.marks[k])
        x, goal = np.array([self.points[n] for n in names]), np.array([self.marks[k][n] for n in names], float)
        rng = np.random.default_rng(3)
        tries = []
        for _ in range(60):
            r = Rotation.random(random_state=rng)
            q = np.r_[r.as_rotvec(), np.array([0, 0, 1000]) - r.apply(x.mean(0))]
            s = least_squares(lambda p: (project(x, p) - goal).ravel(), q)
            if (Rotation.from_rotvec(s.x[:3]).apply(x) + s.x[3:])[:, 2].min() > 1:
                tries.append(s)
        s = min(tries, key=lambda s: s.cost)
        print('picture %d: marks met within %.1f points' % (k, np.sqrt(2 * s.cost / len(x))))
        return s.x


def descend(error):  # Gauss-Newton with wide differences: the outline moves in whole points
    u = np.zeros(6)
    r = error(u)
    c, damp = r @ r, .02
    for _ in range(9):
        j = np.stack([(error(u + e) - error(u - e)) / .7 for e in np.eye(6) * .35], 1)
        h, g, better, done = j.T @ j, j.T @ r, False, False
        for _ in range(5):
            d = -np.linalg.solve(h + damp * np.diag(np.diag(h) + 1e-3), g)
            d *= min(1, 3 / max(np.abs(d).max(), 1e-9))
            r2 = error(u + d)
            if r2 @ r2 < c:
                done, better = c - r2 @ r2 < c * 2e-3, True
                u, r, c, damp = u + d, r2, r2 @ r2, damp * .3
                break
            damp *= 5
        if not better or done:
            break
    return u, c


def smooth(at, v, first, n, stiff):  # the least change of the change of speed; strays count less
    s = np.diff(np.eye(n), 3, axis=0)
    b = np.zeros((len(at), n))
    b[np.arange(len(at)), np.array(at) - first] = 1
    w = np.ones(len(at))
    for _ in range(6):
        g = b.T * w
        x = np.linalg.solve(g @ b + stiff * s.T @ s + 1e-12 * np.eye(n), g @ v)
        r = np.linalg.norm(v - b @ x, axis=1)
        w = 1 / np.maximum(1, r / (3 * np.median(r) + 1e-9))
    return x, r


def main():
    if len(sys.argv) < 5:
        sys.exit('python match_camera.py film.rgb model.glb marks.json out.json [check.png]')
    marks = json.load(open(sys.argv[3], encoding='utf-8'))
    film = np.fromfile(sys.argv[1], np.uint8).reshape(-1, H, W, 3).astype(float)
    first, last, step = marks['first'], marks['last'], marks.get('step', 4)
    m = Matcher(film, sys.argv[2], marks)
    known = sorted(m.marks)
    found = {}

    def follow(ks, p):
        before = []
        for k in ks:
            guess = p
            if len(before) > 1:  # keep moving
                (r1, c1), (r0, c0) = eye(before[-1]), eye(before[-2])
                guess = pose(Rotation.from_rotvec((r1 * r0.inv()).as_rotvec()) * r1, 2 * c1 - c0)
            p, cost = m.refine(k, guess)
            if not np.isfinite(cost):
                break
            before.append(p)
            if k not in found or cost < found[k][1]:
                found[k] = (p, cost)

    for i, k in enumerate(known):
        p = m.start(k)
        follow(range(k, (known[i + 1] if i + 1 < len(known) else last) + 1, step), p)
        follow(range(k, (known[i - 1] if i else first) - 1, -step), p)

    ks = sorted(found)
    turns = np.array([eye(found[k][0])[0].inv().as_quat() for k in ks])
    for i in range(1, len(ks)):
        if turns[i] @ turns[i - 1] < 0:
            turns[i] *= -1
    n = last - first + 1
    place, r1 = smooth(ks, np.array([eye(found[k][0])[1] for k in ks]), first, n, 4e5)
    turn, r2 = smooth(ks, turns, first, n, 2e5)
    turn /= np.linalg.norm(turn, axis=1, keepdims=True)
    print('off the curve: %.1f m (at most %.1f), %.2f degrees (at most %.2f)' %
          (np.median(r1), r1.max(), np.degrees(2 * np.median(r2)), np.degrees(2 * r2.max())))

    # the engine's camera has +Y up and +X to its left
    flip = Rotation.from_quat([0, 0, 1, 0])
    out = {'position': [], 'orientation': []}
    for k in range(first, last + 1, 2):
        t = round((k + .5) / FPS, 4)
        out['position'].append([t, [round(float(v), 3) for v in place[k - first]]])
        out['orientation'].append([t, [round(float(v), 7) for v in (Rotation.from_quat(turn[k - first]) * flip).as_quat()]])
    json.dump(out, open(sys.argv[4], 'w'))

    if len(sys.argv) > 5:  # the outline over some pictures
        tiles = []
        for k in np.linspace(first, last, 16).astype(int):
            o = m.outline(pose(Rotation.from_quat(turn[k - first]).inv(), place[k - first]))
            im = film[k] * 1.3
            im[o ^ nd.binary_erosion(o)] = [0, 255, 0]
            tiles.append(im.clip(0, 255).astype('u1'))
        Image.fromarray(np.concatenate([np.concatenate(tiles[i:i + 4], 1) for i in range(0, 16, 4)], 0)).save(sys.argv[5])


if __name__ == '__main__':
    warnings.simplefilter('ignore', RuntimeWarning)
    main()
