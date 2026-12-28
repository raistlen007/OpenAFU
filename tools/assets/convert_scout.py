# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the Garidian scout from "Star Trek Romulan Scout Ship" by Dazza (Printables, CC BY 4.0). Needs numpy, scipy and Pillow.
#
#   python convert_scout.py <scout.stl> <out cinematic.glb>
#
# The source is a model for 3D printing: one closed skin without colours or a map. This gives it soft normals with
# hard edges, a map, light and shade in its corners (vertex colours), the paint of OpenAFU's own Garidian scout and
# glowing engines. It is flattened and shortened to the film ship's proportions, and gets the thin bow over the
# neck and the two prongs under the tail which the film ship has. Places below are in the STL's own units.
import io, json, struct, sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd
from scipy.sparse import coo_matrix

SIZE = 4096
PX = 80                                # map points per metre
WIDTH = 40.2                           # metres
SHAPE = np.array([1, .65, .78])        # height and length against the width, fitted to the films
MID = np.array([0, 0, -1.2])           # metres: the middle of the length, prongs included
NACELLE = 35.1                         # the nacelles' middle, sideways
L_CHART = int(WIDTH / 2 * PX) + 26     # where the second chart of the map begins
STAR = -.25                            # metres: the middle of the painted star along the ship
RAYS = [(11.8, 1.35), (13.4, -.8), (13.5, -3.3), (12.8, -5.7), (11.4, -8.0), (9.0, -9.9), (6.1, -11.0)]  # metres from there to the rays' tips


def read_stl(path):  # -> triangles: x port, y up, z forward, the middle of the bounds at 0
    b = open(path, 'rb').read()
    t = np.frombuffer(b, np.dtype([('n', '<f4', 3), ('v', '<f4', (3, 3)), ('a', '<u2')]), struct.unpack_from('<I', b, 80)[0], 84)['v']
    v = t.reshape(-1, 3).astype(float)
    return ((t - (v.min(0) + v.max(0)) / 2)[..., [0, 2, 1]] * [1, 1, -1]).astype(float)


def beam(a, b, wa, wb):  # a bar with four sides from a to b; w: half width and half height at each end
    a, b = np.array(a, float), np.array(b, float)
    d = (b - a) / np.linalg.norm(b - a)
    side = np.cross([0, 1, 0], d)
    side = side / np.linalg.norm(side) if np.linalg.norm(side) > .1 else np.array([1., 0, 0])
    up = np.cross(d, side)
    ring = [[p + side * s * w[0] + up * u * w[1] for s, u in ((1, 1), (-1, 1), (-1, -1), (1, -1))] for p, w in ((a, wa), (b, wb))]
    f = [[ring[0][0], ring[0][2], ring[0][1]], [ring[0][0], ring[0][3], ring[0][2]], [ring[1][0], ring[1][1], ring[1][2]], [ring[1][0], ring[1][2], ring[1][3]]]
    for i in range(4):
        k = (i + 1) % 4
        f += [[ring[0][i], ring[0][k], ring[1][k]], [ring[0][i], ring[1][k], ring[1][i]]]
    f = np.array(f)
    m = (a + b) / 2
    n = np.cross(f[:, 1] - f[:, 0], f[:, 2] - f[:, 0])
    turn = ((f.mean(1) - m) * n).sum(1) < 0
    f[turn] = f[turn][:, ::-1]
    return f


def extras():
    bow = [(0, 5.2, 27), (0, 7.3, 24.6), (0, 7.3, 13.6), (0, 3.2, 12.8)]
    out = [beam(p, q, (.24, .3), (.24, .3)) for p, q in zip(bow, bow[1:])]
    for s in (1, -1):
        out.append(beam((s * 1.9, -3.6, -22), (s * 2.6, -4.6, -49.5), (.7, 1.3), (.45, .55)))
    return np.concatenate(out)


def face_normals(t):
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    a = np.linalg.norm(n, axis=1)
    return n / np.maximum(a, 1e-12)[:, None], a / 2


def soft_normals(t, n, area, crease=38):  # per corner: the faces round it that turn by less than the crease
    _, ids = np.unique(np.round(t.reshape(-1, 3) * 2e4).astype(np.int64), axis=0, return_inverse=True)
    ids = ids.ravel()
    faces = np.repeat(np.arange(len(t)), 3)
    at = coo_matrix((np.ones(len(ids)), (np.arange(len(ids)), ids)), shape=(len(ids), ids.max() + 1)).tocsr()
    pairs = (at @ at.T).tocoo()
    f, g = faces[pairs.row], faces[pairs.col]
    ok = (n[f] * n[g]).sum(1) > np.cos(np.radians(crease))
    out = np.zeros((len(ids), 3))
    np.add.at(out, pairs.row[ok], n[g[ok]] * area[g[ok]][:, None])
    return (out / np.maximum(np.linalg.norm(out, axis=1), 1e-12)[:, None]).reshape(-1, 3, 3), ids


def openness(t, n, area, places, normals, looks=160, cell=.09):  # 0..1: how much of the sky each place sees
    rng = np.random.default_rng(4)
    pick = rng.choice(len(t), 1500000, p=area / area.sum())
    r = np.sqrt(rng.random(len(pick)))[:, None]
    q = rng.random(len(pick))[:, None]
    cloud = t[pick, 0] * (1 - r) + t[pick, 1] * r * (1 - q) + t[pick, 2] * r * q
    k = np.arange(looks) + .5
    phi, c = np.pi * (1 + 5 ** .5) * k, 1 - 2 * k / looks
    s = np.sqrt(1 - c * c)
    seen, all_ = np.zeros(len(places)), np.zeros(len(places))
    for d in np.stack([np.cos(phi) * s, c, np.sin(phi) * s], 1):
        u = np.cross(d, [0, 1, 0] if abs(d[1]) < .9 else [1, 0, 0])
        u /= np.linalg.norm(u)
        w = np.cross(d, u)
        grid = lambda p: ((p @ np.stack([u, w], 1)) / cell + 400).astype(int)
        c0, c1 = grid(cloud), grid(places + normals * .06)
        top = np.full((800, 800), -1e9)
        np.maximum.at(top, (c0[:, 0], c0[:, 1]), cloud @ d)
        weight = np.maximum(normals @ d, 0)
        seen += weight * (top[c1[:, 0], c1[:, 1]] < (places + normals * .06) @ d + .12)
        all_ += weight
    return seen / np.maximum(all_, 1e-9)


# The map: the ship seen from six sides. Both halves of the ship share it. Each chart: place (m) -> map points.
def charts(t, n):
    m = t.mean(1)
    a = np.abs(n)
    out = np.abs(m[:, 0]) * np.sign(m[:, 0]) * n[:, 0] > 0
    x, y, z = np.abs(t[..., 0]), t[..., 1], t[..., 2]
    L, H, B = 20.1 * PX, 2.55, 39.6 * PX  # half the width, half the height, the length
    top, side = a[:, 1] > .5, a[:, 0] >= a[:, 2]
    nacelle = np.abs(m[:, 0]) > 17.0
    kind = np.select([top & (n[:, 1] > 0), top, side & nacelle & out, side & nacelle, side, n[:, 2] > 0], range(6), 6)
    zv, yv = (19.8 - z) * PX, (H - y) * PX
    where = [(x * PX + 6, zv + 6), (x * PX + L + 26, zv + 6), (yv + 2 * L + 40, zv + 6), (yv + 2 * L + 2 * H * PX + 40 - 16, zv + 6),
             (zv + 6, yv + B + 24), (x * PX + 6, yv + B + 2 * H * PX + 34), (x * PX + L + 26, yv + B + 2 * H * PX + 34)]
    uv = np.zeros(t.shape[:2] + (2,))
    for i, (u, v) in enumerate(where):
        uv[kind == i] = np.stack([u, v], -1)[kind == i]
    depth = np.select([kind == i for i in range(7)], [t[..., 1].T, -t[..., 1].T, x.T, -x.T, x.T, z.T, -z.T]).T
    return kind, uv, depth


def place_map(t, uv, depth, kind):
    at, near = np.zeros((SIZE, SIZE, 3), np.float32), np.full((SIZE, SIZE), -1e9, np.float32)
    chart = np.full((SIZE, SIZE), -1, np.int8)
    for tri, q, d, k in zip(t, uv - .5, depth, kind):
        x0, y0 = np.maximum(np.floor(q.min(0)).astype(int), 0)
        x1, y1 = np.minimum(np.ceil(q.max(0)).astype(int) + 1, SIZE)
        a, b, c = q
        area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(area) < 1e-9 or x1 <= x0 or y1 <= y0:
            continue
        y, x = np.mgrid[y0:y1, x0:x1]
        u = ((x - a[0]) * (c[1] - a[1]) - (y - a[1]) * (c[0] - a[0])) / area
        v = ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / area
        e = d[0] + u * (d[1] - d[0]) + v * (d[2] - d[0])
        m = (u >= -.01) & (v >= -.01) & (u + v <= 1.01) & (e > near[y0:y1, x0:x1])
        near[y0:y1, x0:x1][m] = e[m]
        chart[y0:y1, x0:x1][m] = k
        at[y0:y1, x0:x1][m] = tri[0] + u[m][:, None] * (tri[1] - tri[0]) + v[m][:, None] * (tri[2] - tri[0])
    i = nd.distance_transform_edt(chart < 0, return_distances=False, return_indices=True)
    return at[i[0], i[1]], near, chart, chart[i[0], i[1]]


def soft(v, width):  # 0..1 across an edge
    return np.clip(v / width + .5, 0, 1)


def noise(shape, grain, seed):
    r = np.random.default_rng(seed).random((shape[0] // grain + 3, shape[1] // grain + 3)).astype(np.float32)
    return nd.zoom(r, grain, order=3)[:shape[0], :shape[1]]


def plates(a, b, w, h, seed):  # a wall of plates of uneven length: their shade and the distance to the next seam
    row = np.floor(b / h).astype(int)
    shift = np.random.default_rng(seed).random(4096)
    pos = a / w + shift[row % 4096] * 7
    col = np.floor(pos).astype(int)
    shade = np.random.default_rng(seed + 1).random((256, 256))[row % 256, col % 256]
    fa, fb = pos - col, b / h - row
    return shade.astype(np.float32), np.minimum(np.minimum(fa, 1 - fa) * w, np.minimum(fb, 1 - fb) * h).astype(np.float32)


def main():
    if len(sys.argv) != 3:
        sys.exit('python convert_scout.py <scout.stl> <out.glb>')
    raw = read_stl(sys.argv[1])
    skin = len(raw)
    raw = np.concatenate([raw, extras()])
    scale = WIDTH / np.ptp(raw[:skin].reshape(-1, 3)[:, 0]) * SHAPE
    t = raw * scale - MID
    print('metres', t.reshape(-1, 3).min(0).round(2), t.reshape(-1, 3).max(0).round(2))
    n, area = face_normals(t)
    keep = area > 1e-9
    raw, t, n, area = raw[keep], t[keep], n[keep], area[keep]
    corner, _ = soft_normals(t, n, area)
    open_ = openness(t, n, area, t.reshape(-1, 3), corner.reshape(-1, 3)).reshape(-1, 3)
    print('openness', np.percentile(open_, [1, 25, 50, 90]).round(2))

    kind, uv, depth = charts(t, n)
    m, first = np.abs(raw.mean(1)), raw.mean(1)
    # the engines' front: the core between the nacelle's two jaws
    core = (np.abs(m[:, 0] - NACELLE) < 2.8) & (first[:, 1] > -3) & (first[:, 1] < .8) & (first[:, 2] > 18.6) & (first[:, 2] < 24.5)
    core &= ~((first[:, 1] > .05) & (n[:, 1] > .1)) & ~((first[:, 1] < -2.4) & (n[:, 1] < -.1))     # (not the jaws' outer skin)
    core &= ~((np.abs(raw[..., 0]).max(1) > 37.35) & (np.abs(n[:, 0]) > .8))
    patch = np.stack([(np.abs(raw[..., 0]) - NACELLE) * 30 + SIZE - 110, SIZE - 60 - raw[..., 1] * 30 - 40], -1)
    uv[core] = patch[core]
    # the added parts have a corner of the map of their own: the bow plain, the prongs by the height on them
    added = np.arange(len(keep))[keep] >= skin
    rod = added & (first[:, 2] > 0)
    prong = added & ~rod
    uv[rod] = (np.stack([raw[..., 2] * 4 + 3300, raw[..., 1] * 4 + raw[..., 0] * 8 + SIZE - 100], -1))[rod]
    uv[prong] = (np.stack([3500 - (raw[..., 2] + 22) * 11, SIZE - 80 - (raw[..., 1] + 3.6 - (raw[..., 2] + 22) / 27.5) * 40], -1))[prong]
    core_ = core
    core = core | added
    at, near, chart, wide = place_map(t[~core], uv[~core], depth[~core], kind[~core])
    p = (at + MID) / scale
    x, y, z = np.abs(p[..., 0]), p[..., 1], p[..., 2]
    top, under = wide == 0, wide == 1

    # grooves and recesses: what lies below its surroundings, chart by chart
    low = np.zeros((SIZE, SIZE), np.float32)
    for k in range(7):
        here = chart == k
        rows, cols = np.nonzero(here.any(1))[0], np.nonzero(here.any(0))[0]
        box = np.s_[rows[0]:rows[-1] + 1, cols[0]:cols[-1] + 1]
        h = np.where(here[box], near[box], near[box][here[box]].min())
        low[box] = np.where(here[box], nd.grey_closing(h, size=(33, 33)) - h, 0)
    groove = np.clip((low - .012) / .05, 0, 1)

    beige, tan, slate = np.array([140, 128, 105.]), np.array([174, 149, 101.]), np.array([66, 65, 64.])
    wine = np.array([95, 18, 30.])
    body = x < 32.4
    xm, zm = np.abs(at[..., 0]), at[..., 2]   # metres
    hull = np.isin(wide, (0, 1, 4))

    # the wine-red star round the back's middle, on both sides of the ship: thin rays that run out over the wings
    r = soft(1.35 - np.hypot(xm, (zm - STAR) * .8), .06)
    for tx, tz in RAYS:
        l = np.hypot(tx, tz)
        along, across = (xm * tx + (zm - STAR) * tz) / l, np.abs(xm * tz - (zm - STAR) * tx) / l
        r = np.maximum(r, soft(.33 * (1 - along / l) - across, .05) * (along > 0) * (along < l))
    red = r * hull * body
    # the stripe along the middle: from the windows over the neck into the star and out along the crest
    red = np.maximum(red, (top | (wide == 4) & (y > 3)) * soft(np.interp(zm, [-16, -11, -4.6, -1.6, .4, 3, 14], [0, .24, .36, 1.1, .95, .42, .36]) - xm, .05) * (zm > -16) * soft(14.0 - zm, .1))
    red = np.maximum(red, under * soft(np.interp(zm, [-19, -5, -1.6, .4, 3, 6], [.55, .8, 1.2, 1.1, .5, .42]) - xm, .05) * (zm < 6))
    red = np.maximum(red, under * soft(.15 - xm, .04) * (zm > 7.4) * soft(14.6 - zm, .1))
    # the head: a field with round corners before the windows, a thin line on each side
    field = np.hypot(np.maximum(xm - .34, 0), np.maximum(np.abs(zm - 17.6) - .85, 0))
    red = np.maximum(red, top * soft(.24 - field, .06))
    fx, fz = xm - 2.55, zm - 14.2
    along, across = (fx * 1.9 + fz * .85) / 2.08, np.abs(fx * .85 - fz * 1.9) / 2.08
    red = np.maximum(red, np.isin(wide, (0, 4, 5)) * soft(.05 - across, .04) * (along > 0) * (along < 2.9))
    # the nacelles' backs
    red = np.maximum(red, (x > 32.4) * (y > 2.95) * (z > -19) * (z < 21))
    # small chips in the red
    chips = nd.gaussian_filter((np.random.default_rng(31).random((SIZE, SIZE)) < .00035).astype(np.float32), 1.3) * 11
    red = (red * (1 - .55 * chips.clip(0, 1))).clip(0, 1)[..., None]

    # sand-coloured edges: along the wings, round the head, at the nacelles' tips
    edge = np.zeros((SIZE, SIZE), np.float32)
    for k in (0, 1):
        here = nd.binary_closing(chart == k, iterations=6)
        wing = here & (x > 10.8) & (x < 32.0)
        rows = np.arange(SIZE)[:, None]
        cols = wing.any(0)
        first_row, last_row = np.where(cols, wing.argmax(0), 0), np.where(cols, SIZE - 1 - wing[::-1].argmax(0), 0)
        edge = np.maximum(edge, wing * soft(.42 * PX - (rows - first_row), 3))
        edge = np.maximum(edge, wing * soft(.17 * PX - (last_row - rows), 3))
        head = here & (zm > 9.2) & (xm < 7)
        far = nd.distance_transform_edt(nd.binary_fill_holes(head) | (np.arange(SIZE) < 8 + (L_CHART if k else 0)) | (zm <= 9.2) & here)
        edge = np.maximum(edge, head * soft(.20 * PX - far, 3) * (zm > 9.6) * (xm > .8))
    edge = np.maximum(edge, (x > 32.4) * soft(zm - 11.2, .06))

    ribs = (np.isin(wide, (5, 6)) & (x > 9) & body & (y > -3.2) & (y < .4))
    base = np.where(ribs[..., None], beige * .62, beige)
    edge = np.maximum(edge, (wide == 5) & (x > 10.8) & body & (z > 0) & ~ribs)
    base = base + (tan - base) * edge[..., None]
    neck = (z > 13.2) & (z < 15.9) & (x < 6)
    base = np.where(neck[..., None], slate, base)

    # the glowing panel on the nacelle's outer side: the outline its groove has
    ez = np.maximum(np.abs(z - 4.15) - (13.75 - 1.45), 0)
    ey = np.maximum(np.abs(y + 1.4) - .02, 0)
    outside = np.hypot(ez, ey) - 1.4
    side = wide == 2
    panel = side * soft(-outside, .06)
    base = np.where((side & (outside < 1.0) & (np.abs(y + 1.4) < 2.4))[..., None], slate * .75, base)

    # plates, wear, dirt in the grooves
    a = np.where(np.isin(wide, (0, 1, 5, 6)), x, z) * scale[0]
    b = np.where(np.isin(wide, (0, 1)), z * scale[2], y * scale[1])
    shade, seam = plates(a, b, 2.6, 1.15, 11)
    fine, seam2 = plates(a + 3, b + 5, .85, .38, 23)
    wear = noise((SIZE, SIZE), 128, 5) * .6 + noise((SIZE, SIZE), 24, 6) * .4
    line = np.clip(1 - seam / .022, 0, 1)
    detail = (1 + (shade - .5) * .07 + (fine - .5) * .035 + (wear - .5) * .16) * (1 - line * .10) * (1 - groove * .55)
    base = (base + (wine - base) * red) * detail[..., None]

    # lamps
    glow = np.zeros_like(base)
    bars = .86 + .14 * np.cos(y * 7.0)
    grid = np.abs((z + 100) % 2.3 - 1.15) > 1.09
    colour = np.where(grid[..., None], np.array([30, 176, 140.]), np.array([20, 232, 224.]) * bars[..., None])
    glow += colour * panel[..., None]
    base = base * (1 - panel[..., None]) + np.array([8, 60, 60.]) * panel[..., None]
    here = np.nonzero(top & (x < 6) & (z > 29) & (z < 37.5))      # (the front window is wider than a groove)
    box = np.s_[here[0].min():here[0].max() + 1, here[1].min():here[1].max() + 1]
    deep = np.zeros_like(low)
    deep[box] = nd.grey_closing(near[box].clip(-9), size=(95, 95)) - near[box]
    lit = top & (x < 5.2) & (z > 29.8) & (z < 36.2) & (deep > .13)
    lit = nd.binary_opening(lit, iterations=7)
    window = nd.gaussian_filter(lit.astype(np.float32), 1.2)[..., None]
    glow = np.maximum(glow, window * np.array([214, 255, 214.]) * (.75 + .25 * wear[..., None]))
    base = base * (1 - window * .6)
    print('windows', int(lit.sum()), 'points')
    # cabin windows: two rows on the head's sides, one on the tail's; some are lit, unevenly, the others are dark panes
    rng = np.random.default_rng(21)
    for y0, z0, z1, x0 in ((1.3, 15.8, 29.4, 6.5), (-1.5, 14.8, 30.4, 6.5), (-.7, -43.0, -30.5, 2.6)):
        step = 1.55
        cell = np.floor((z - z0) / step).astype(int)
        number = int((z1 - z0) / step)
        inside = (wide == 4) & (near > -1e8) & (x > x0) & (x < 11) & (cell >= 0) & (cell < number)
        shape = soft(.42 - np.abs((z - z0) / step % 1 - .5) * step, .1) * soft(.36 - np.abs(y - y0), .12) * inside
        there = rng.random(number) < .85                          # (gaps in the row)
        home = there & (rng.random(number) + .35 * np.sin(np.arange(number) * 1.1 + y0) > .52)
        tint = np.array([[255, 222, 170], [255, 238, 208], [226, 236, 255]])[rng.choice(3, number, p=[.55, .33, .12])]
        tint = tint * (rng.uniform(.5, 1, number) * home)[:, None]
        cell = cell.clip(0, number - 1)
        shape = (shape * there[cell])[..., None]
        base = base * (1 - shape) + (np.array([26, 27, 30.]) + tint[cell] * .25) * shape
        glow = np.maximum(glow, tint[cell] * shape)
        print('cabins', int(there.sum()), 'lit', int(home.sum()))
    base[SIZE - 170:, 3260:3440] = wine
    rows = np.arange(SIZE - 170, SIZE) + .5
    base[SIZE - 170:, 3440:SIZE - 200] = (beige * .8 + (wine - beige * .8) * soft(rows - (SIZE - 66), 4)[:, None])[:, None]
    glow[SIZE - 170:, 3260:SIZE - 200] = 0
    heart = np.s_[SIZE - 170:SIZE, SIZE - 200:SIZE]
    rows = (SIZE - 100 - (np.arange(SIZE - 170, SIZE) + .5)) / 30
    open_part = (soft(rows + 2.35, .07) * soft(.02 - rows, .07))[:, None, None]
    glow[heart] = np.array([24, 236, 255.]) * (.72 + .28 * np.cos((rows + 1.2) * 1.2))[:, None, None] * open_part
    base[heart] = np.array([8, 60, 64.]) * open_part + beige * .9 * (1 - open_part)

    # relief of the seams, roughness
    height = -np.clip(1 - seam / .03, 0, 1) * .8 - np.clip(1 - seam2 / .02, 0, 1) * .25 + shade * .25
    height = nd.gaussian_filter(height * (panel < .5), .8)
    height[SIZE - 175:, 3250:] = 0
    gy, gx = np.gradient(height)
    normal = np.stack([-gx * .8, gy * .8, np.ones_like(gx)], -1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    rough = np.stack([np.zeros_like(shade), (.60 + (shade - .5) * .16 + (wear - .5) * .18 + groove * .15).clip(.3, .95) * 255, np.full_like(shade, 34)], -1)

    def picture(a, form, size=SIZE, quality=91):
        im, out = Image.fromarray(a.clip(0, 255).astype('u1')), io.BytesIO()
        if size != SIZE:
            im = im.resize((size, size), Image.LANCZOS)
        im.save(out, form, **({'quality': quality, 'subsampling': 0} if form == 'JPEG' else {'optimize': True}))
        return out.getvalue(), 'image/' + form.lower()

    pictures = [picture(base, 'JPEG'), picture(normal * 127.5 + 127.5, 'JPEG', 2048), picture(rough, 'JPEG', 2048), picture(glow, 'PNG', 2048)]

    zz, yy = raw[..., 2], raw[..., 1]
    plate = (kind == 2) & (zz.max(1) > -9.8) & (zz.min(1) < 18.1) & (yy.max(1) > -3) & (yy.min(1) < .2) & ~core
    core = core_
    port = first[:, 0] > 0
    groups = {'Hull': ~plate & ~core, 'EM_Nacelle_P': plate & port, 'EM_Nacelle_S': plate & ~port, 'EM_Bussard_P': core & port, 'EM_Bussard_S': core & ~port}
    tone = np.repeat((.30 + .70 * open_.clip(0, 1) ** 1.2)[..., None], 3, 2)
    tone[core_] = 1

    blob, views, accessors, prims, materials = b'', [], [], [], []

    def store(data):
        nonlocal blob
        blob += b'\0' * (-len(blob) % 4)
        views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(data)})
        blob += data
        return len(views) - 1

    def accessor(a, form, **more):
        accessors.append({'bufferView': store(a.tobytes()), 'componentType': 5126 if a.dtype == np.float32 else 5125,
                          'count': len(a), 'type': form, **more})
        return len(accessors) - 1

    for name, pick in groups.items():
        all_v = np.concatenate([t[pick], corner[pick], uv[pick] / SIZE, tone[pick]], 2).reshape(-1, 11).astype(np.float32).round(5)
        one, index = np.unique(all_v, axis=0, return_inverse=True)
        attributes = {'POSITION': accessor(one[:, :3], 'VEC3', min=one[:, :3].min(0).tolist(), max=one[:, :3].max(0).tolist()),
                      'NORMAL': accessor(one[:, 3:6], 'VEC3'), 'TEXCOORD_0': accessor(one[:, 6:8], 'VEC2'), 'COLOR_0': accessor(one[:, 8:], 'VEC3')}
        prims.append({'attributes': attributes, 'indices': accessor(index.ravel().astype(np.uint32), 'SCALAR'), 'material': len(materials)})
        material = {'name': name, 'normalTexture': {'index': 1}, 'emissiveTexture': {'index': 3}, 'emissiveFactor': [1, 1, 1],
                    'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicRoughnessTexture': {'index': 2}}}
        if name == 'Hull':
            material['extras'] = {'afu_emission': 'Windows_Hull'}
        materials.append(material)
        print(name, int(pick.sum()), 'triangles')
    images = [{'bufferView': store(d), 'mimeType': form} for d, form in pictures]
    print('pictures', [len(d) for d, _ in pictures])
    blob += b'\0' * (-len(blob) % 4)
    j = {'asset': {'version': '2.0', 'generator': 'OpenAFU tools/assets/convert_scout.py',
                   'copyright': 'Star Trek Romulan Scout Ship by Dazza (@Dazza_2028729), CC BY 4.0; adapted for OpenAFU'},
         'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'name': 'Garidian-Scout', 'children': [1]}, {'name': 'LOD0', 'mesh': 0}],
         'meshes': [{'name': 'Scout', 'primitives': prims}], 'materials': materials, 'images': images,
         'textures': [{'source': i, 'sampler': 0} for i in range(4)],
         'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 33071, 'wrapT': 33071}],
         'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
    s = json.dumps(j, separators=(',', ':')).encode()
    s += b' ' * (-len(s) % 4)
    with open(sys.argv[2], 'wb') as f:
        f.write(b'glTF' + struct.pack('<II', 2, 28 + len(s) + len(blob)) + struct.pack('<I', len(s)) + b'JSON' + s)
        f.write(struct.pack('<I', len(blob)) + b'BIN\0' + blob)


if __name__ == '__main__':
    main()
