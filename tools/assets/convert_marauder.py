# SPDX-License-Identifier: GPL-3.0-or-later
# Converts "Ferengi Marauder" by Crusty Bread (Sketchfab, CC BY 4.0) into OpenAFU's cinematic model.
# Needs numpy, scipy and Pillow.
#
#   python -I convert_marauder.py <folder with marauder.obj> <folder with the four pictures> <out cinematic.glb>
import io, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image
from scipy import ndimage as nd
from build_spacedock import Model, jpeg, png

LENGTH = 366.0
MIDDLE = np.array([0, .74, .09])


def mesh(path):
    v, vt, vn, tri = [], [], [], {}
    skin = None
    for line in open(path):
        w = line.split()
        if not w:
            continue
        if w[0] == 'v':
            v.append([float(x) for x in w[1:4]])
        elif w[0] == 'vt':
            vt.append([float(x) for x in w[1:3]])
        elif w[0] == 'vn':
            vn.append([float(x) for x in w[1:4]])
        elif w[0] == 'usemtl':
            skin = w[1]
        elif w[0] == 'f':
            c = [[int(x) - 1 for x in p.split('/')] for p in w[1:]]
            for i in range(1, len(c) - 1):
                tri.setdefault(skin, []).append([c[0], c[i], c[i + 1]])
    v, vt, vn = np.array(v), np.array(vt), np.array(vn)
    v = (v - MIDDLE) * (LENGTH / (v[:, 2].max() - v[:, 2].min()))
    return {k: (v[t[..., 0]], np.stack([vt[t[..., 1], 0], 1 - vt[t[..., 1], 1]], -1), vn[t[..., 2]]) for k, t in ((k, np.array(t)) for k, t in tri.items())}


def main(source, pictures, out):
    skins = mesh(os.path.join(source, 'marauder.obj'))
    for k, (p, uv, n) in skins.items():
        print(k, len(p), 'triangles', p.reshape(-1, 3).min(0).round(1), p.reshape(-1, 3).max(0).round(1), uv.min().round(3), uv.max().round(3))
    load = lambda name, size: np.asarray(Image.open(os.path.join(pictures, 'marauder%s.png' % name)).convert('RGB').resize((size, size), Image.LANCZOS), np.float32)
    base, light, normal = load('textures', 4096), load('lights', 4096), load('normal', 2048)
    m = Model()
    # the picture in the game: orange brown rather than red, its drive marks dull orange, grey panels, blue grey claws
    lit = light.max(2, keepdims=True) / 255
    mark = (base[..., 1] > 110) & (base[..., 2] < 200) & (base[..., 0] > 150)
    rows, cols = (np.arange(4096) / 4096 * 768 for _ in range(2))
    rows, cols = rows[:, None], np.minimum(cols, 767 - cols)[None]
    grown = lambda part: nd.gaussian_filter(nd.binary_dilation(mark & part, iterations=8).astype(np.float32), 1.2)[..., None]
    head, yellow, under = grown(rows < 55), grown((rows > 160) & (rows < 294) & (cols < 105)), grown(rows > 575)
    base = base * (1 - head) + np.array([84, 32, 3]) * head  # the original has no marks on its bow
    light = light * (1 - head)
    lit = lit * (1 - head)
    grey = base.mean(2, keepdims=True)
    hull = (base * np.array([1.62, 2.35, 2.6]) + np.array([16, 7, 2]))
    base = hull * (1 - yellow) + np.array([176, 92, 34]) * yellow
    spot = lambda a, b, c, d: (slice(int(b / 768 * 4096), int(d / 768 * 4096)), slice(int(a / 768 * 4096), int(c / 768 * 4096)))
    for x in (54, 637):
        for y in (72, 460):
            q = spot(x, y, x + 78, y + 66)
            base[q] = np.array([104, 104, 132]) * (.55 + 1.5 * grey[q] / 40).clip(0, 1.5)
    for x in (162, 525):
        q = spot(x, 211, x + 82, 234)
        dark = (grey[q] < 20) & (lit[q] < .1)
        base[q] = np.where(dark, np.array([72, 56, 44]) * (.8 + grey[q] / 60), base[q])
    white = np.where(lit > .10, light, 0) * (1 - yellow) * (1 - .5 * under)
    glow = white * 2.0 + np.array([120, 52, 14]) * yellow * .55
    rough = np.zeros((64, 64, 3), np.float32) + [0, 150, 30]
    pic = {'base': m.picture(jpeg(base, 90)), 'normal': m.picture(jpeg(normal, 92)), 'glow': m.picture(jpeg(glow, 88)), 'rough': m.picture(jpeg(rough, 90))}
    names = {}
    for k in skins:
        m.materials.append({'name': 'Hull', 'normalTexture': pic['normal'], 'emissiveTexture': pic['glow'], 'emissiveFactor': [1, 1, 1], 'extras': {'afu_emission': 'Windows'},
                            'pbrMetallicRoughness': {'baseColorTexture': pic['base'], 'metallicRoughnessTexture': pic['rough']}})
        names[k] = len(m.materials) - 1
    prims = []
    for k, (p, uv, n) in skins.items():
        a = np.concatenate([p, n, uv], 2).reshape(-1, 8).astype(np.float32)
        one, index = np.unique(a, axis=0, return_inverse=True)
        prims.append({'attributes': {'POSITION': m.accessor(one[:, :3], 'VEC3', min=one[:, :3].min(0).tolist(), max=one[:, :3].max(0).tolist()),
                                     'NORMAL': m.accessor(one[:, 3:6], 'VEC3'), 'TEXCOORD_0': m.accessor(one[:, 6:], 'VEC2')},
                      'indices': m.accessor(index.ravel().astype(np.uint32), 'SCALAR'), 'material': names[k]})
    m.meshes.append({'name': 'Marauder', 'primitives': prims})
    m.nodes.append({'name': 'Marauder', 'mesh': 0})
    m.save(out, 'Ferengi-Marauder', '"Ferengi Marauder" by Crusty Bread (Sketchfab), CC BY 4.0, adapted for OpenAFU.', 'convert_marauder.py')


if __name__ == '__main__':
    main(*sys.argv[1:4])
