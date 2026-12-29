# SPDX-License-Identifier: GPL-3.0-or-later
# By Scavanger (https://github.com/Scavanger), from pull request 28.
# Makes the other ships of the starbase film (basarriv). Needs numpy, scipy, Pillow and Blender's Python module (bpy).
#
#   python convert_dock_ships.py excelsior <folder of Fed_TMP_ExcelsiorRefit.obj> <out cinematic.glb>
#   python convert_dock_ships.py miranda <folder of Fed_TNG_Lantree.obj> <out cinematic.glb>
#   python convert_dock_ships.py type6 <folder of type6.fbx> <out cinematic.glb>
#   python convert_dock_ships.py galaxy <Enterprise-D/tactical.glb> <out cinematic.glb>
#   python convert_dock_ships.py nebula <Enterprise-D/tactical.glb> <out cinematic.glb>
#
# The sources are the "Excelsior Refit" and the "Miranda Class" by Major Stress and the "Type 6 shuttle" by octave767
# (Sketchfab, CC BY 4.0) and "Big D" by Chris Kuhn (Blend Swap, CC BY-NC-SA 3.0). The hulls get the grey of the
# Enterprise and new names, and the maps are as small as the film allows. The Nebula class is put together from the
# parts of the Galaxy class: the drive section shorter and close under the saucer, the engines lower, a pod on top.
import io, json, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from build_spacedock import LAMPS, Model, creased, loft, Paint

Image.MAX_IMAGE_PIXELS = None
CUT = .2  # corners cut off
ROUND = [(0, CUT), (CUT, 0), (1 - CUT, 0), (1, CUT), (1, 1 - CUT), (1 - CUT, 1), (CUT, 1), (0, 1 - CUT), (0, CUT)]
LETTERS = {  # a wide, square lettering: the width, and strokes from the upper left (0, 0) to the lower right (1, 1)
    'U': (1, [[(0, 0), (0, 1 - CUT), (CUT, 1), (1 - CUT, 1), (1, 1 - CUT), (1, 0)]]),
    'S': (1, [[(.94, 0), (CUT, 0), (0, CUT), (0, .38), (.12, .5), (.88, .5), (1, .62), (1, 1 - CUT), (1 - CUT, 1), (.06, 1)]]),
    'B': (1, [[(0, 0), (1 - CUT, 0), (1, CUT), (1, .38), (.88, .5), (0, .5)], [(.88, .5), (1, .62), (1, 1 - CUT), (1 - CUT, 1), (0, 1), (0, 0)]]),
    'E': (.95, [[(1, 0), (0, 0), (0, 1), (1, 1)], [(0, .5), (.95, .5)]]),
    'R': (1, [[(0, 1), (0, 0), (1 - CUT, 0), (1, CUT), (1, .42), (1 - CUT, .58), (0, .58)], [(.62, .58), (1, 1)]]),
    'L': (.9, [[(0, 0), (0, 1), (1, 1)]]),
    'I': (0, [[(0, 0), (0, 1)]]),
    'N': (1, [[(0, 1), (0, 0), (1, 1), (1, 0)]]),
    'C': (1, [[(1, CUT * .8), (1 - CUT * .8, 0), (CUT, 0), (0, CUT), (0, 1 - CUT), (CUT, 1), (1 - CUT * .8, 1), (1, 1 - CUT * .8)]]),
    'T': (1, [[(0, 0), (1, 0)], [(.5, 0), (.5, 1)]]),
    'A': (1.05, [[(0, 1), (.5, 0), (1, 1)], [(.22, .66), (.78, .66)]]),
    '1': (.28, [[(0, 0), (1, 0), (1, 1)]]),
    '2': (1, [[(.06, 0), (1 - CUT, 0), (1, CUT), (1, .38), (.88, .5), (.12, .5), (0, .62), (0, 1), (1, 1)]]),
    '3': (1, [[(.06, 0), (1 - CUT, 0), (1, CUT), (1, .38), (.88, .5), (.35, .5)], [(.88, .5), (1, .62), (1, 1 - CUT), (1 - CUT, 1), (.06, 1)]]),
    '4': (1, [[(.76, 1), (.76, 0), (0, .7), (1, .7)]]),
    '8': (1, [ROUND, [(0, .5), (1, .5)]]),
    '9': (1, [[(.06, 1), (1 - CUT, 1), (1, 1 - CUT), (1, CUT), (1 - CUT, 0), (CUT, 0), (0, CUT), (0, .42), (CUT, .56), (1, .56)]]),
    '-': (.3, [[(0, .52), (1, .52)]]),
    '.': (0, [[(0, 1), (0, 1)]]),
}


def lettering(text, high=200, wide=1.3, stroke=.23):  # white on black, with a margin of a quarter of the height
    pen, edge = high * stroke, high // 4
    x, lines = 0, []
    for c in text:
        if c == ' ':
            x += high * .75
            continue
        w, strokes = LETTERS[c]
        w *= wide * high * (1 - stroke)
        lines += [[(edge + pen / 2 + x + a * w, edge + pen / 2 + b * (high - pen)) for a, b in s] for s in strokes]
        x += w + pen + high * .2
    im = Image.new('L', (int(x - high * .2) + 2 * edge, high + 2 * edge))
    d = ImageDraw.Draw(im)
    for s in lines:
        d.line(s, 255, int(pen))
        for a, b in s:
            d.rectangle([a - pen / 2, b - pen / 2, a + pen / 2, b + pen / 2] if s[0] == s[-1] or (a, b) in (s[0], s[-1]) else [a - pen * .42, b - pen * .42, a + pen * .42, b + pen * .42], fill=255)
    return np.array(im, np.float32) / 255


def lay(base, mask, y0, x0, line):  # black letters, with a red line around them if there is room for one
    part = base[y0:y0 + mask.shape[0], x0:x0 + mask.shape[1]]
    if line:
        near = np.clip(nd.maximum_filter(mask, 2 * (2 * line) + 1) - nd.maximum_filter(mask, 2 * line + 1), 0, 1)[..., None]
        part += (np.array([168, 28, 30], np.float32) - part) * near
    part += (np.array([14, 14, 16], np.float32) - part) * mask[..., None]


def write_flat(base, text, box, back=False):  # box: x0, y0, x1, y1 of the letters themselves
    t = lettering(text)
    x0, y0, x1, y1 = box
    k = (y1 - y0) / 200
    k = min(k, (x1 - x0) / (t.shape[1] - 100))
    w, h = int(t.shape[1] * k), int(t.shape[0] * k)
    m = np.array(Image.fromarray((t * 255).astype('u1')).resize((w, h), Image.LANCZOS), np.float32) / 255
    if back:
        m = m[:, ::-1]
    lay(base, m, int((y0 + y1 - h) / 2), int((x0 + x1 - w) / 2), 0)


def write_round(base, text, centre, radius, high, line, below):  # along a circle; below: the letters' feet point outwards
    t = lettering(text)
    k = 200 / high
    r = int(radius + high)
    x0, y0 = int(centre[0]) - r, int(centre[1]) - r
    yy, xx = np.mgrid[0:2 * r, 0:2 * r]
    dx, dy = xx + x0 - centre[0], yy + y0 - centre[1]
    far = np.hypot(dx, dy)
    along = np.arctan2(dx, dy if below else -dy) * radius
    down = (far - radius) if below else (radius - far)
    m = nd.map_coordinates(t, [t.shape[0] / 2 + down * k, t.shape[1] / 2 + along * k], order=1, cval=0).astype(np.float32)
    lay(base, m, y0, x0, line)


def wipe(base, *areas):  # take old markings off: x0, y0, x1, y1 or centre, radii and half an angle
    for a in areas:
        if len(a) == 4:
            x0, y0, x1, y1 = a
            inside = np.ones((y1 - y0, x1 - x0), bool)
        else:
            cx, cy, r0, r1, half, below = a
            x0, y0, x1, y1 = int(cx - r1), int(cy - r1), int(cx + r1), int(cy + r1)
            yy, xx = np.mgrid[y0:y1, x0:x1]
            far = np.hypot(xx - cx, yy - cy)
            inside = (far > r0) & (far < r1) & (np.abs(np.arctan2(xx - cx, (yy - cy) if below else (cy - yy))) < np.radians(half))
        part = base[y0:y1, x0:x1]
        old = (part.min(2) < 196) & inside
        old = nd.binary_dilation(old, iterations=5) & inside
        i = nd.distance_transform_edt(old, return_distances=False, return_indices=True)
        new = nd.gaussian_filter(part[i[0], i[1]], (3, 3, 0))
        part[old] = new[old]


def pack(a, size, quality=90):
    im = Image.fromarray(np.clip(a, 0, 255).astype('u1'))
    if im.size != (size, size):
        im = im.resize((size, size * im.height // im.width), Image.LANCZOS)
    out = io.BytesIO()
    im.save(out, 'JPEG', quality=quality, subsampling=0)
    return out.getvalue(), 'image/jpeg'


def read(path):
    return np.array(Image.open(path).convert('RGB'), np.float32)


def cabins(glow, seed):  # white windows become warm or cool, each by itself, and some stay dark
    grey = (glow.max(2) > 60) & (glow.max(2) - glow.min(2) < 40)
    rooms, count = nd.label(nd.binary_dilation(grey, iterations=1))
    rng = np.random.default_rng(seed)
    tint = LAMPS[rng.choice(3, count, p=[.5, .35, .15])] / 255 * (rng.uniform(.55, 1, count) * (rng.random(count) < .75))[:, None]
    tint = np.concatenate([np.ones((1, 3)), tint]).astype(np.float32)
    print('windows', count)
    return glow * tint[rooms]


def surface(m, name, group, base, norm, spec, glow, sizes, tone):  # sizes: paint, relief, shine, light
    shine = spec.mean(2) / 255
    rough = np.stack([0 * shine, (.74 - .3 * shine) * 255, 0 * shine + 25], 2)
    p = {'name': name, 'doubleSided': True, 'extras': {'afu_emission': group}, 'emissiveFactor': [1, 1, 1],
         'emissiveTexture': m.picture(pack(glow, sizes[3])),
         'pbrMetallicRoughness': {'baseColorTexture': m.picture(pack(base * np.array(tone, np.float32), sizes[0], 92)), 'metallicRoughnessTexture': m.picture(pack(rough, sizes[2]))}}
    if norm is not None:
        p['normalTexture'] = m.picture(pack(norm, sizes[1], 93))
    m.materials.append(p)
    return len(m.materials) - 1


def relief(high, strong=.10):  # the Miranda's grey height maps, as the map of slopes that glTF wants
    h = nd.gaussian_filter(high.mean(2), 1)
    n = np.stack([-np.gradient(h, axis=1) * strong, np.gradient(h, axis=0) * strong, np.ones_like(h)], 2)
    return (n / np.linalg.norm(n, axis=2, keepdims=True) * .5 + .5) * 255


def read_obj(path):  # by material: corners' places and map places, with +y up and the bow along +z
    v, t, groups, now = [], [], {}, None
    for line in open(path, encoding='utf-8', errors='replace'):
        w = line.split()
        if not w:
            continue
        if w[0] == 'v':
            v.append([float(x) for x in w[1:4]])
        elif w[0] == 'vt':
            t.append([float(x) for x in w[1:3]])
        elif w[0] == 'usemtl':
            now = groups.setdefault(w[1], [])
        elif w[0] == 'f':
            c = [[int(i) for i in x.split('/')[:2]] for x in w[1:]]
            c = [(a - 1 if a > 0 else len(v) + a, b - 1 if b > 0 else len(t) + b) for a, b in c]
            now += [[c[0], c[i], c[i + 1]] for i in range(1, len(c) - 1)]
    v, t = np.array(v), np.array(t)
    out = {}
    for k, f in groups.items():
        f = np.array(f)
        p, uv = v[f[..., 0]], t[f[..., 1]].copy()
        uv[..., 1] = 1 - uv[..., 1]
        out[k] = np.stack([p[..., 0], p[..., 2], -p[..., 1]], 2), uv
    return out


def excelsior(folder, out):
    m, f = Model(), folder + '/Fed_TMP_ExcelsiorRefit_%d_%s.png'
    parts = read_obj(folder + '/Fed_TMP_ExcelsiorRefit.obj')
    made = []
    for i in range(1, 5):
        base = read(f % (i, 'DIFF'))
        if i == 1:
            top = (2048, 2255)
            wipe(base, (*top, 825, 910, 32, True), (*top, 1070, 1240, 37, True))
            write_round(base, 'U.S.S. BERLIN', top, 868, 54, 0, True)
            write_round(base, 'NCC-14232', top, 1156, 104, 6, True)
        elif i == 2:
            low = (2048, 2115)
            wipe(base, (*low, 890, 1030, 28.5, False))
            write_round(base, 'NCC-14232', low, 955, 66, 4, False)
        elif i == 4:
            wipe(base, (930, 990, 1300, 1045), (930, 1112, 1300, 1168), (3530, 2670, 3730, 2710))
            write_flat(base, 'NCC-14232', (948, 1001, 1286, 1026))
            write_flat(base, 'NCC-14232', (948, 1123, 1286, 1148), True)
            write_flat(base, 'BERLIN', (3558, 2686, 3702, 2700))
            for box in ((1310, 1360, 1830, 1376), (860, 2424, 1410, 2440)):  # the small print between the stripes
                part = base[box[1]:box[3], box[0]:box[2]]
                part[part.max(2) < 150] = 236
        k = 'ExcelsiorRefit_%d' % i
        mat = surface(m, 'Hull_%d' % i, 'Windows_%d' % i, base, read(f % (i, 'NORM')), read(f % (i, 'SPEC')), cabins(read(f % (i, 'GLOW')), i), (2048, 2048, 512, 2048), (.66, .68, .70))
        made.append((*parts[k], mat))
    red = read(folder + '/Fed_TMP_Excelsior_Thruster_DIFF.png')
    made.append((*parts['ExcelsiorRefit_Eng'], surface(m, 'EM_Impulse_Main', 'Impulse_Main', red * .4, None, red * 0, red * (red[..., :1] > 1.5 * red[..., 1:2]), (256, 256, 128, 256), (1, 1, 1))))
    m.mesh('Excelsior', made)
    m.save(out, 'Excelsior-Class', '"Excelsior Refit USS Enterprise NCC-1701-B" by Major Stress, CC BY 4.0; changed for OpenAFU', 'convert_dock_ships.py')


def miranda(folder, out):
    m, f = Model(), folder + '/Fed_TNG_Lantree_%s_%s.png'
    parts = read_obj(folder + '/Fed_TNG_Lantree.obj')
    made = []
    for i in range(1, 4):
        base = read(f % (i, 'DIFF'))
        if i == 1:
            top = (2048, 2391)
            wipe(base, (*top, 585, 685, 47, True), (*top, 895, 1095, 52, True))
            write_round(base, 'U.S.S. TRIAL', top, 632, 54, 0, True)
            write_round(base, 'NCC-1948', top, 995, 125, 7, True)
        elif i == 2:
            low = (1653, 1733)
            wipe(base, (*low, 725, 865, 42, False), (1470, 2215, 1840, 2300))
            write_round(base, 'NCC-1948', low, 794, 78, 5, False)
        else:
            wipe(base, (3310, 810, 3620, 880), (1270, 1110, 1620, 1220), (2210, 1130, 2540, 1240), (3015, 1130, 3345, 1240))
            for x0, x1, y0, y1, turned in ((3323, 3614, 815, 850, False), (1296, 1586, 1114, 1149, False), (2229, 2522, 1150, 1185, True), (3030, 3327, 1152, 1187, True)):
                write_flat(base, 'NCC-1948', (x0, y0, x1, y1), turned)
            for box in ((1540, 2000, 1840, 2040), (2385, 2235, 2680, 2280), (3068, 2398, 3365, 2442), (1535, 2523, 1835, 2566)):  # the small print between the stripes
                part = base[box[1]:box[3], box[0]:box[2]]
                part[part.max(2) < 150] = 236
        made.append((*parts['Lantree%d' % i], surface(m, 'Hull_%d' % i, 'Windows_%d' % i, base, relief(read(f % (i, 'NORM'))), read(f % (i, 'SPEC')), cabins(read(f % (i, 'GLOW')), i), (2048, 1024, 512, 2048), (.62, .645, .67))))
    red = read(f % ('Impulse', 'GLOW'))
    made.append((*parts['LantreeEng'], surface(m, 'EM_Impulse_Main', 'Impulse_Main', red * .4, None, red * 0, red, (256, 256, 128, 256), (1, 1, 1))))
    m.mesh('Miranda', made)
    m.save(out, 'Miranda-Class', '"Miranda Class ( Miranda II Lantree Variant)" by Major Stress, CC BY 4.0; changed for OpenAFU', 'convert_dock_ships.py')


def type6(folder, out):
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=os.path.abspath(folder + '/type6.fbx'))
    ob = next(o for o in bpy.data.objects if o.type == 'MESH')
    mesh = ob.data
    mesh.calc_loop_triangles()
    at = np.array([ob.matrix_world @ v.co for v in mesh.vertices])
    q = np.array([d.uv for d in mesh.uv_layers[0].data])
    a = np.array([list(t.vertices) for t in mesh.loop_triangles])
    b = np.array([list(t.loops) for t in mesh.loop_triangles])
    p, uv = at[a], q[b].astype(float)
    p, uv[..., 1] = np.stack([p[..., 0], p[..., 2], -p[..., 1]], 2), 1 - uv[..., 1]
    m = Model()
    f = folder + '/type6_%s.dds'
    mat = surface(m, 'Hull', 'Windows_Hull', read(f % 'base'), read(f % 'norm'), read(f % 'spec'), read(f % 'illum'), (2048, 2048, 1024, 1024), (.70, .715, .73))
    m.mesh('Shuttle', [(p, uv, mat)])
    m.save(out, 'Type-6-Shuttle', '"Star Trek - Type 6 shuttle" by octave767, CC BY 4.0; changed for OpenAFU', 'convert_dock_ships.py')


SAUCER = ('Hull_Upper', 'Hull_Lower', 'Phaser_Saucer_Top', 'Phaser_Saucer_Bottom', 'Saucer_Escape_Pods', 'Saucer_Transporters', 'Saucer_Array_Frame', 'Rim_Windows', 'Mirrored_Deck',
          'Nav_Port', 'Nav_Starboard', 'Impulse_Port', 'Impulse_Starboard')
ENGINES = ('Bussard_Port', 'Bussard_Starboard', 'Warp_Port', 'Warp_Starboard', 'Mirrored_Coil_Grille')


def as_nebula(name, p, faces):  # where a point of the Galaxy class (bow along -z) goes
    if name in SAUCER:
        return p
    x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
    if name == 'Hull_Drive':  # the engines are pieces of their own
        one, i = np.unique(p.round(2), axis=0, return_inverse=True)
        f = i.ravel()[faces]
        pairs = coo_matrix((np.ones(2 * len(f)), (np.r_[f[:, 0], f[:, 1]], np.r_[f[:, 1], f[:, 2]])), shape=(len(one),) * 2)
        piece = connected_components(pairs, directed=False)[1]
        inner = np.full(piece.max() + 1, 1e9)
        np.minimum.at(inner, piece, np.abs(one[:, 0]))
        engine = inner[piece][i.ravel()] > 96
    elif name.startswith(('Engineering', 'Phaser')):
        engine = np.zeros(len(p), bool)
    else:
        engine = np.ones(len(p), bool) if name in ENGINES else (x > 96) & (z > 60) & (y > -24)
    under = np.interp(z, [-90, -60, -30, 0, 45], [9, 15, 22, 29, 30])  # the saucer's underside
    still = name.startswith(('Mirrored', 'Beacon', 'Nav')) & ((z < -85) | (z < 60) & (y > under - 3))
    arm = (x > 66) & (z > 165) & ~engine
    q = p.copy()
    # the drive section moves up until the saucer rests on it: the neck vanishes inside the saucer
    q[:, 1] = np.where(engine, y - 32, np.where(y < -2, y + 24, np.minimum(22 + (y + 2) * .13, 28)))
    q[:, 2] = np.where(engine, z - 190, (z + 10) * .87 - 110)
    if name == 'Hull_Drive':  # the old arms fold into the hull's side
        q[arm, 0] = np.sign(p[arm, 0]) * np.minimum(np.interp(z[arm], [165, 225, 291], [66, 43, 26]), x[arm])
        q[arm, 1] = -12 + (y[arm] + 35) * .3
    else:
        q[arm] = 0, -20, 40
    q[still] = p[still]
    return q


def outward(tri):  # a closed body whose faces look out
    return tri if np.einsum('ij,ij->i', np.cross(tri[:, 0], tri[:, 1]), tri[:, 2]).sum() > 0 else tri[:, ::-1]


def nebula_parts():  # what the Galaxy class does not have: the pod, its strut, the shoulder that carries it and the engines' arms
    rim = np.array([(30, -24), (42, -19), (101, 86), (99, 101), (84, 116), (30, 121), (22, 133)], float)
    rim = np.concatenate([rim, rim[::-1] * [-1, 1]])
    mid = np.array([0, 58.])
    level = lambda s, y: [((a - mid)[0] * s, y, (a - mid)[1] * s + mid[1]) for a in rim]
    body = [outward(loft([level(.62, 63), level(.86, 66), level(1, 72), level(1, 79), level(.95, 84), level(.90, 85.5)]))]
    slab = lambda rows: outward(loft([[(w, y, a + 5), (w, y, b - 5), (w * .6, y, b), (-w * .6, y, b), (-w, y, b - 5), (-w, y, a + 5), (-w * .6, y, a), (w * .6, y, a)] for y, w, a, b in rows]))
    body.append(slab([(-6, 34, 44, 146), (22, 27, 46, 138), (50, 14, 42, 129), (68, 15, 36, 126)]))  # the strut
    body.append(slab([(84, 17, -16, 127), (91, 15, -12, 124), (94, 11, -6, 118)]))  # the pod's spine
    body.append(outward(loft([[(w, low, z), (w, high - 5, z), (w - 6, high, z), (6 - w, high, z), (-w, high - 5, z), (-w, low, z)]
                              for z, w, low, high in ((-30, 40, 8, 30), (20, 52, -2, 34), (62, 50, -6, 32), (112, 40, -10, 20), (142, 26, -12, 6))])))  # the shoulder
    way = [(36, 15), (66, 16), (88, 13), (103, 5), (112, -7), (116, -20), (117, -28)]
    for side in (1, -1):
        rings = []
        for k, (x, y) in enumerate(way):
            a, b = np.array(way[max(k - 1, 0)], float), np.array(way[min(k + 1, len(way) - 1)], float)
            t = (b - a) / np.linalg.norm(b - a)
            n, lead, trail = np.array([-t[1], t[0]]), 14 + k * 1.5, 104 - k * 1.5
            rings.append([(side * (x + n[0] * h), y + n[1] * h, z) for h, z in ((0, lead), (4.5, lead + 14), (4.5, trail - 18), (0, trail), (-4.5, trail - 18), (-4.5, lead + 14))])
        body.append(outward(loft(rings)))
    dark = []  # the pod's sensor fields: dark strips on both sides of the spine
    edge = lambda z: np.interp(z, [-20, 86, 101], [38, 92, 90])
    for side in (1, -1):
        for a0, a1 in ((-12, 24), (27, 63), (66, 103)):
            for k in range(5):
                u, v = k / 5 + .012, (k + 1) / 5 - .012
                at = lambda s, z: (side * (20 + (edge(z) - 5 - 20) * s), 86.0, z)
                c = [at(u, a0), at(v, a0), at(v, a1), at(u, a1)]
                dark.append(np.array([[c[0], c[1], c[2]], [c[0], c[2], c[3]]], float))
    dark = np.concatenate(dark)
    down = np.cross(dark[:, 1] - dark[:, 0], dark[:, 2] - dark[:, 0])[:, 1] < 0
    dark[down] = dark[down][:, ::-1]
    return np.concatenate(body), dark


def plating():  # the paint of these parts: plates in the hull's grey, with a few lit cabins. 120 m wide
    p = Paint(1024, 1024, (146, 153, 160), 91)
    p.plates(0, 1024, 0, 1024, (90, 260), (60, 150), .03, .86, 2)
    p.plates(0, 1024, 0, 1024, (30, 100), (20, 60), .018, .95)
    for y in range(40, 1024, 128):
        x = p.rng.uniform(0, 200)
        while x < 900:
            e = x + p.rng.uniform(90, 260)
            p.windows(x, min(e, 1020), y, y + 24, (26, 24), (13, 9), home=.45)
            x = e + p.rng.uniform(80, 260)
    p.weather(.02, .02)
    return p


def nebula(source, out):
    galaxy(source, out, True)


def galaxy(source, out, rebuilt=False):  # the Enterprise's combat model without her name and number, with smaller maps
    d = open(source, 'rb').read()
    n = struct.unpack('<I', d[12:16])[0]
    j, body = json.loads(d[20:20 + n]), bytearray(d[28 + n:])
    if rebuilt:
        def numbers(i, kind, width):
            a = j['accessors'][i]
            v = j['bufferViews'][a['bufferView']]
            assert v.get('byteStride', 4 * width) == 4 * width
            return np.frombuffer(body, kind, a['count'] * width, v.get('byteOffset', 0) + a.get('byteOffset', 0)).reshape(-1, width)

        for x in j['meshes']:
            for p in x['primitives']:
                a = j['accessors'][p['attributes']['POSITION']]
                kind = {5125: np.uint32, 5123: np.uint16}[j['accessors'][p['indices']]['componentType']]
                faces = np.frombuffer(body, kind, j['accessors'][p['indices']]['count'], j['bufferViews'][j['accessors'][p['indices']]['bufferView']].get('byteOffset', 0) + j['accessors'][p['indices']].get('byteOffset', 0))
                at = numbers(p['attributes']['POSITION'], np.float32, 3)
                at[:] = as_nebula(x['name'], at.astype(float), faces.reshape(-1, 3).astype(int))
                a.update(min=at.min(0).tolist(), max=at.max(0).tolist())
    drop = {i for i, x in enumerate(j['nodes']) if x.get('name') in ('Registry_and_Insignia', 'Attachments') or x.get('name', '').startswith('AP_')}
    keep = [i for i in range(len(j['nodes'])) if i not in drop]
    new = {a: b for b, a in enumerate(keep)}
    j['nodes'] = [j['nodes'][i] for i in keep]
    for x in j['nodes']:
        if 'children' in x:
            x['children'] = [new[c] for c in x['children'] if c in new]
    j['scenes'] = [{**s, 'nodes': [new[i] for i in s['nodes']]} for s in j['scenes']]
    raw = lambda v: body[v.get('byteOffset', 0):v.get('byteOffset', 0) + v['byteLength']]
    blob, views = b'', []

    def store(data, old):
        nonlocal blob
        blob += b'\0' * (-len(blob) % 4)
        views.append({**{k: v for k, v in old.items() if k not in ('byteOffset', 'byteLength')}, 'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(data)})
        blob += data
        return len(views) - 1

    moved, used = {}, set()
    for x in j['nodes']:
        if 'mesh' in x:
            for p in j['meshes'][x['mesh']]['primitives']:
                used |= {p['indices'], *p['attributes'].values()}
    shown = {j['nodes'][i]['mesh'] for i in range(len(j['nodes'])) if 'mesh' in j['nodes'][i]}
    order = sorted(shown)
    j['meshes'] = [j['meshes'][i] for i in order]
    for x in j['nodes']:
        if 'mesh' in x:
            x['mesh'] = order.index(x['mesh'])
    ids = sorted(used)
    for i in ids:
        v = j['accessors'][i]['bufferView']
        if v not in moved:
            moved[v] = store(raw(j['bufferViews'][v]), j['bufferViews'][v])
    j['accessors'] = [{**j['accessors'][i], 'bufferView': moved[j['accessors'][i]['bufferView']]} for i in ids]
    for x in j['meshes']:
        for p in x['primitives']:
            p['indices'] = ids.index(p['indices'])
            p['attributes'] = {k: ids.index(v) for k, v in p['attributes'].items()}
    for im in j['images']:
        a = np.array(Image.open(io.BytesIO(raw(j['bufferViews'][im['bufferView']]))).convert('RGB'))
        size = 4 if im['name'] in ('Markings',) else min(a.shape[1], 512 if 'Panel' in im['name'] or 'Finish' in im['name'] else 1024)
        data, kind = pack(a, size, 92)
        im.update(bufferView=store(data, {}), mimeType=kind)
    if rebuilt:
        paint = plating()

        def texture(a, quality):
            data, kind = pack(a, 1024, quality)
            j['images'].append({'name': 'Plating', 'bufferView': store(data, {}), 'mimeType': kind})
            j['textures'].append({'source': len(j['images']) - 1, 'sampler': 0})
            return {'index': len(j['textures']) - 1}

        grey = {'name': 'Plating', 'doubleSided': True, 'emissiveTexture': texture(paint.glow, 90), 'emissiveFactor': [1, 1, 1], 'extras': {'afu_emission': 'Windows_Pod'},
                'pbrMetallicRoughness': {'baseColorTexture': texture(paint.base, 92), 'metallicFactor': .1, 'roughnessFactor': .6}}
        black = {'name': 'Sensors', 'doubleSided': True, 'pbrMetallicRoughness': {'baseColorFactor': [.022, .026, .034, 1], 'metallicFactor': .2, 'roughnessFactor': .4}}
        for name, tri, material in zip(('Pod_and_Arms', 'Pod_Sensors'), nebula_parts(), (grey, black)):
            corner = creased(tri, 30)
            flat = np.abs(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])).argmax(1)  # the map is laid on from the side that a face looks to
            uv = np.stack([np.where(flat[:, None] == 0, tri[..., 2], tri[..., 0]), np.where(flat[:, None] == 1, tri[..., 2], -tri[..., 1])], 2) / 120
            at, corner, uv = (a.reshape(-1, a.shape[-1]).astype(np.float32) for a in (tri, corner, uv))
            k = len(j['accessors'])
            j['accessors'] += [{'bufferView': store(at.tobytes(), {}), 'componentType': 5126, 'count': len(at), 'type': 'VEC3', 'min': at.min(0).tolist(), 'max': at.max(0).tolist()},
                               {'bufferView': store(corner.tobytes(), {}), 'componentType': 5126, 'count': len(at), 'type': 'VEC3'},
                               {'bufferView': store(uv.tobytes(), {}), 'componentType': 5126, 'count': len(at), 'type': 'VEC2'},
                               {'bufferView': store(np.arange(len(at), dtype=np.uint32).tobytes(), {}), 'componentType': 5125, 'count': len(at), 'type': 'SCALAR'}]
            j['materials'].append(material)
            j['meshes'].append({'name': name, 'primitives': [{'attributes': {'POSITION': k, 'NORMAL': k + 1, 'TEXCOORD_0': k + 2}, 'indices': k + 3, 'material': len(j['materials']) - 1}]})
            j['nodes'].append({'name': name, 'mesh': len(j['meshes']) - 1})
            next(x for x in j['nodes'] if x.get('name') == 'Enterprise_D')['children'].append(len(j['nodes']) - 1)
    for x in j['nodes']:
        x['name'] = x.get('name', '').replace('Enterprise', 'Nebula' if rebuilt else 'Galaxy')
    j['bufferViews'] = views
    blob += b'\0' * (-len(blob) % 4)
    j['buffers'] = [{'byteLength': len(blob)}]
    j['asset'] = {'version': '2.0', 'generator': 'OpenAFU tools/assets/convert_dock_ships.py', 'copyright': '"Big D" by Chris Kuhn, CC BY-NC-SA 3.0; changed for OpenAFU'}
    s = json.dumps(j, separators=(',', ':')).encode()
    s += b' ' * (-len(s) % 4)
    with open(out, 'wb') as f:
        f.write(b'glTF' + struct.pack('<II', 2, 28 + len(s) + len(blob)) + struct.pack('<I', len(s)) + b'JSON' + s + struct.pack('<I', len(blob)) + b'BIN\0' + blob)
    print(out, '%.1f MB' % ((28 + len(s) + len(blob)) / 1e6))


if __name__ == '__main__':
    made = {'excelsior': excelsior, 'miranda': miranda, 'type6': type6, 'galaxy': galaxy, 'nebula': nebula}
    if len(sys.argv) != 4 or sys.argv[1] not in made:
        sys.exit('python convert_dock_ships.py excelsior|miranda|type6|galaxy|nebula <source> <out.glb>')
    made[sys.argv[1]](sys.argv[2], sys.argv[3])
